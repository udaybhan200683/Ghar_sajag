#include "firmware/node/storage/activity_checkpoint_schedule.hpp"
#include "firmware/node/target/esp32c3/node_runtime_adapter.hpp"

#include "firmware/common/transport/data_plane_codec.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include "firmware/common/connectivity/esp_idf_india_wifi_country.hpp"
#include "firmware/common/connectivity/india_wifi_profile.hpp"
#include "firmware/common/security/psa_commissioning_crypto.hpp"
#include "firmware/common/security/target_identity_signer.hpp"
#include "firmware/common/security/target_wrapping_key.hpp"
#include "firmware/node/runtime/node_runtime.hpp"
#include "power/power.hpp"
#include "gs/node_health_config.hpp"
#include "power/session_recovery_policy.hpp"
#include "firmware/node/target/esp32c3/node_security_link.hpp"
#include "firmware/node/target/esp32c3/physical_wake_capability.hpp"
#include "firmware/node/target/esp32c3/node_target_config.hpp"
#include "firmware/node/target/esp32c3/nvs_session_provider.hpp"
#if GS_GS68_NODE_OBSERVER
#include "firmware/node/target/esp32c3/gs68_node_observer.hpp"
#endif
#include "sensing/sensing.hpp"

#include "driver/gpio.h"
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_ota_ops.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace gs::node::target {
namespace {

constexpr char kTag[] = "gs_node_runtime";
constexpr UBaseType_t kAckQueueDepth = 8U;
constexpr UBaseType_t kControlQueueDepth = 8U;
constexpr UBaseType_t kSecurityQueueDepth = 8U;
constexpr UBaseType_t kSendQueueDepth = 4U;
#if CONFIG_PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP
constexpr bool kGpioWakeSupported = false;
#else
constexpr bool kGpioWakeSupported = true;
#endif
constexpr Milliseconds kSendCallbackTimeoutMs = 1000;
constexpr Milliseconds kAuthenticatedHubContactTimeoutMs =
    SessionRecoveryPolicy::contact_timeout_ms;
constexpr Milliseconds kInitialAmbiguityWindowMs =
    SessionRecoveryPolicy::initial_ambiguity_window_ms;

[[maybe_unused]] Milliseconds rejoin_retry_delay(unsigned attempt, std::uint64_t session) {
    return SessionRecoveryPolicy::retry_delay(attempt, session);
}
#if GS_HIL_BUILD
constexpr Milliseconds kHealthIntervalMs = 60000;  // Keep the qualified raw HIL cadence.
#else
constexpr Milliseconds kHealthIntervalMs =
    static_cast<Milliseconds>(deployment::policy.heartbeat_seconds) * 1000;
#endif
#if GS_HIL_CONTROL
#define GS_NODE_PROGRESS_LOG ESP_LOGI
#else
#define GS_NODE_PROGRESS_LOG ESP_LOGD
#endif

// Evidence-only instrumentation in the already isolated TEST_ONLY profile.
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
#define GS117_SEND_DIAGNOSTICS 1
#else
#define GS117_SEND_DIAGNOSTICS 0
#endif
struct SendResult {
    bool accepted_by_radio{false};
#if GS117_SEND_DIAGNOSTICS
    bool callback_peer_known{false};
    std::array<std::uint8_t, 6> callback_peer{};
    std::int64_t callback_us{0};
    std::uint32_t callback_sequence{0};
#endif
};
#if GS117_SEND_DIAGNOSTICS
static_assert(sizeof(SendResult) <= 32, "TEST_ONLY callback evidence must stay bounded");
std::atomic<std::uint32_t> g_security_callback_sequence{0};
std::uint64_t g_diag_boot_session{0};  // Set before owner start, never written by callbacks.
bool g_diag_prior_callback_timeout{false};  // Owner-only evidence, never a send decision.
#endif

StaticQueue_t g_ack_queue_state{};
StaticQueue_t g_control_queue_state{};
StaticQueue_t g_security_queue_state{};
StaticQueue_t g_security_send_queue_state{};
StaticQueue_t g_send_queue_state{};
#if !GS_HIL_BUILD
StaticQueue_t g_fota_ack_queue_state{};
alignas(AuthenticatedFotaAck) std::array<std::uint8_t, 4U * sizeof(AuthenticatedFotaAck)> g_fota_ack_storage{};
QueueHandle_t g_fota_ack_queue = nullptr;
#endif
alignas(ReceivedFrame) std::array<std::uint8_t, kAckQueueDepth * sizeof(ReceivedFrame)> g_ack_storage{};
alignas(ReceivedFrame) std::array<std::uint8_t, kControlQueueDepth * sizeof(ReceivedFrame)> g_control_storage{};
alignas(ReceivedFrame) std::array<std::uint8_t, kSecurityQueueDepth * sizeof(ReceivedFrame)> g_security_storage{};
alignas(SendResult) std::array<std::uint8_t, sizeof(SendResult)> g_security_send_storage{};
alignas(SendResult) std::array<std::uint8_t, kSendQueueDepth * sizeof(SendResult)> g_send_storage{};
QueueHandle_t g_ack_queue = nullptr;
QueueHandle_t g_control_queue = nullptr;
QueueHandle_t g_security_queue = nullptr;
QueueHandle_t g_security_send_queue = nullptr;
QueueHandle_t g_send_queue = nullptr;
std::uint64_t g_session_id = 0;
std::atomic<std::uint32_t> g_ack_queue_drops{0};
std::atomic<std::uint32_t> g_control_queue_drops{0};
std::atomic<std::uint32_t> g_send_queue_drops{0};
std::atomic<std::uint32_t> g_fota_timeouts{0};
std::atomic<bool> g_control_plane_active{false};
std::atomic<bool> g_security_phase{true};
std::atomic<bool> g_ota_owner_started{false};
std::atomic<bool> g_ota_recovery_ready{false};
std::atomic<bool> g_ota_sensing_ready{false};
std::atomic<bool> g_ota_post_sensing_radio_confirmed{false};
std::atomic<std::uint32_t> g_ota_post_sensing_runtime_ticks{0};
std::atomic<bool> g_wifi_active{false};
std::atomic<bool> g_esp_now_active{false};
std::atomic<std::uint8_t> g_radio_channel{
    gs::connectivity::IndiaWifiProfileV1::first_2ghz_channel};
// These values are also emitted by the production status path; HIL-only
// discovery counters remain guarded below.
std::atomic<std::uint32_t> g_hil_last_hub_channel{0};
std::atomic<std::uint8_t> g_hil_requested_channel{
    gs::connectivity::IndiaWifiProfileV1::first_2ghz_channel};
std::atomic<std::int32_t> g_hil_channel_set_result{ESP_OK};
#if GS_HIL_CONTROL
std::atomic<std::uint32_t> g_hil_diagnostic_boot_id{0};
std::atomic<std::uint32_t> g_hil_motion_pending{0};
std::atomic<Milliseconds> g_hil_episode_deadline_ms{-1};
std::atomic<bool> g_hil_summary_pending{false};
std::atomic<bool> g_hil_force_health{false};
std::atomic<bool> g_hil_gs117_reassociation_requested{false};
std::atomic<bool> g_hil_gs117_fresh_commissioning_requested{false};
std::atomic<std::uint32_t> g_hil_retained{0};
std::atomic<unsigned> g_hil_motion_blocks{1};
std::atomic<std::uint32_t> g_hil_radio_pending{0};
std::atomic<std::uint32_t> g_hil_radio_capacity{0};
std::atomic<std::uint32_t> g_hil_retained_capacity{0};
std::atomic<std::uint32_t> g_hil_discovery_next_channel{0};
std::atomic<std::uint32_t> g_hil_discovery_hello_selections{0};
std::atomic<std::uint32_t> g_hil_discovery_sweeps{0};
std::atomic<std::int64_t> g_hil_next_rejoin_attempt_ms{-1};
std::atomic<std::uint32_t> g_hil_rejoin_retry_stage{0};
std::atomic<std::uint32_t> g_hil_event_results{0};
std::atomic<std::uint32_t> g_hil_event_retries{0};
std::atomic<std::uint32_t> g_hil_durable_acks{0};
std::atomic<std::uint32_t> g_hil_matched_health_acks{0};
std::atomic<Milliseconds> g_hil_last_hub_contact_ms{-1};
std::atomic<std::uint32_t> g_hil_in_flight{0};
std::atomic<std::uint32_t> g_hil_runtime_live{0};
std::atomic<std::uint32_t> g_hil_sensing_live{0};
#endif

Milliseconds monotonic_ms() {
    return static_cast<Milliseconds>(esp_timer_get_time() / 1000);
}

esp_err_t set_node_radio_channel(std::uint8_t channel) {
    if (!gs::connectivity::IndiaWifiProfileV1::allows_channel(channel))
        return ESP_ERR_INVALID_ARG;
    g_hil_requested_channel.store(channel, std::memory_order_relaxed);
    const auto result = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    g_hil_channel_set_result.store(static_cast<std::int32_t>(result), std::memory_order_relaxed);
    if (result == ESP_OK) g_radio_channel.store(channel, std::memory_order_release);
    return result;
}

#if GS_HIL_BUILD
bool from_qualified_hub(const std::uint8_t* mac) {
    return mac != nullptr &&
           std::memcmp(mac, kQualifiedHubMac.data(), kQualifiedHubMac.size()) == 0;
}
#endif

void receive_callback(const esp_now_recv_info_t* info, const std::uint8_t* data,
                      int length) {
    if (info == nullptr || data == nullptr ||
        length <= 0 || static_cast<std::size_t>(length) > kTargetEspNowPayloadMax) {
        return;
    }

    const bool security_wire = length >= 3 && data[0] == 0x47 &&
                               data[1] == 0x53 && data[2] == 1;
    const bool secured_runtime = length >= 3 && data[0] == 0x47 &&
                                 data[1] == 0x53 && data[2] == 2;
    QueueHandle_t destination = nullptr;
    if (security_wire) {
        destination = g_security_queue;
    } else if (secured_runtime) {
        destination = g_ack_queue;
    }
#if GS_HIL_BUILD
    else if (transport::classify_frame(data, static_cast<std::size_t>(length)) ==
                 transport::FrameClass::NodeAck &&
               from_qualified_hub(info->src_addr)) {
        destination = g_ack_queue;
    }
    else if (transport::classify_frame(data, static_cast<std::size_t>(length)) ==
                 transport::FrameClass::ControlFota &&
               from_qualified_hub(info->src_addr)) {
        destination = g_control_queue;
    }
#endif
    else {
        return;
    }
    if (destination == nullptr) return;

    ReceivedFrame envelope;
    std::memcpy(envelope.source_mac.data(), info->src_addr, envelope.source_mac.size());
    envelope.size = static_cast<std::uint16_t>(length);
    if (info->rx_ctrl != nullptr) {
        envelope.transport_rssi = info->rx_ctrl->rssi;
        envelope.channel = info->rx_ctrl->channel;
    }
    std::memcpy(envelope.bytes.data(), data, envelope.size);
    if (xQueueSend(destination, &envelope, 0) != pdTRUE) {
        if (destination == g_ack_queue) {
            g_ack_queue_drops.fetch_add(1U, std::memory_order_relaxed);
        } else {
            g_control_queue_drops.fetch_add(1U, std::memory_order_relaxed);
        }
    }
}

#if ESP_IDF_VERSION_MAJOR >= 6
void send_callback(const esp_now_send_info_t* info, esp_now_send_status_t status) {
#else
void send_callback(const std::uint8_t* mac, esp_now_send_status_t status) {
#endif
    // FOTA ACK sends use the same peer and produce indistinguishable MAC
    // callbacks. They belong to the control-plane worker, not NodeRuntime.
    if (g_security_phase.load(std::memory_order_acquire)) {
        if (g_security_send_queue != nullptr) {
            SendResult result{status == ESP_NOW_SEND_SUCCESS};
#if GS117_SEND_DIAGNOSTICS
#if ESP_IDF_VERSION_MAJOR >= 6
            const auto* peer = info == nullptr ? nullptr : info->des_addr;
#else
            const auto* peer = mac;
#endif
            result.callback_peer_known = peer != nullptr;
            if (peer != nullptr)
                std::memcpy(result.callback_peer.data(), peer, result.callback_peer.size());
            result.callback_us = esp_timer_get_time();
            result.callback_sequence = g_security_callback_sequence.fetch_add(
                1U, std::memory_order_relaxed) + 1U;
#elif ESP_IDF_VERSION_MAJOR >= 6
            (void)info;
#else
            (void)mac;
#endif
            // Bounded copy only: no logging, allocation, parsing or blocking here.
            (void)xQueueOverwrite(g_security_send_queue, &result);
        }
        return;
    }
    if (g_send_queue == nullptr ||
        g_control_plane_active.load(std::memory_order_acquire)) return;
    const SendResult result{status == ESP_NOW_SEND_SUCCESS};
    if (xQueueSend(g_send_queue, &result, 0) != pdTRUE) {
        g_send_queue_drops.fetch_add(1U, std::memory_order_relaxed);
    }
}

esp_err_t initialize_gpio() {
    gpio_config_t led{};
    led.pin_bit_mask = 1ULL << kLedGpio;
    led.mode = GPIO_MODE_OUTPUT;
    led.pull_up_en = GPIO_PULLUP_DISABLE;
    led.pull_down_en = GPIO_PULLDOWN_DISABLE;
    led.intr_type = GPIO_INTR_DISABLE;
    esp_err_t result = gpio_config(&led);
    if (result != ESP_OK) return result;
    result = gpio_set_level(static_cast<gpio_num_t>(kLedGpio), kLedActiveLow ? 1 : 0);
    if (result != ESP_OK) return result;

    gpio_config_t pir{};
    pir.pin_bit_mask = 1ULL << kPirGpio;
    pir.mode = GPIO_MODE_INPUT;
    pir.pull_up_en = GPIO_PULLUP_DISABLE;
    pir.pull_down_en = GPIO_PULLDOWN_ENABLE;
    pir.intr_type = GPIO_INTR_DISABLE;
    return gpio_config(&pir);
}

esp_err_t initialize_wifi() {
    esp_err_t result = esp_netif_init();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    result = esp_event_loop_create_default();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    if ((result = esp_wifi_init(&config)) != ESP_OK) return result;
    if ((result = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return result;
    if ((result = gs::connectivity::configure_india_wifi_country()) != ESP_OK) {
        ESP_LOGE(kTag, "India Wi-Fi regulatory profile activation failed: %s",
                 esp_err_to_name(result));
        return result;
    }
    if ((result = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return result;
    if ((result = esp_wifi_start()) != ESP_OK) return result;
    g_wifi_active.store(true, std::memory_order_release);
    if ((result = esp_wifi_set_ps(WIFI_PS_NONE)) != ESP_OK) return result;
    if ((result = set_node_radio_channel(
            gs::connectivity::IndiaWifiProfileV1::first_2ghz_channel)) != ESP_OK)
        return result;
    if ((result = esp_wifi_set_max_tx_power(kTxPowerQuarterDbm)) != ESP_OK) return result;

    std::array<std::uint8_t, 6> actual_mac{};
    if ((result = esp_wifi_get_mac(WIFI_IF_STA, actual_mac.data())) != ESP_OK) return result;
    // Keep the qualified R&D-board identity guard in physical-wake images
    // without enabling the unrelated UART command task.
    #if GS_HIL_CONTROL || GS_BAT_C8_PHYSICAL_WAKE
    if (actual_mac != kQualifiedNodeMac) {
        ESP_LOGE(kTag, "STA MAC does not match qualified C3");
        return ESP_ERR_INVALID_STATE;
    }
    #endif
    return ESP_OK;
}

esp_err_t ensure_peer(const std::array<std::uint8_t, 6>& mac) {
    if (esp_now_is_peer_exist(mac.data())) return ESP_OK;
    esp_now_peer_info_t peer{};
    std::memcpy(peer.peer_addr, mac.data(), mac.size());
    peer.channel = 0;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;  // Application AEAD protects runtime after rejoin.
    const auto result = esp_now_add_peer(&peer);
    return result == ESP_ERR_ESPNOW_EXIST ? ESP_OK : result;
}

esp_err_t initialize_esp_now() {
    esp_err_t result = esp_now_init();
    if (result != ESP_OK) return result;
    if ((result = esp_now_register_recv_cb(receive_callback)) != ESP_OK ||
        (result = esp_now_register_send_cb(send_callback)) != ESP_OK) {
        (void)esp_now_deinit();
        return result;
    }

    #if GS_HIL_BUILD
    result = ensure_peer(kQualifiedHubMac);
    #endif
    if (result != ESP_OK) {
        (void)esp_now_deinit();
        return result;
    }
    g_esp_now_active.store(true, std::memory_order_release);
    return result;
}

[[maybe_unused]] bool queued_owner_work() {
    return (g_ack_queue != nullptr && uxQueueMessagesWaiting(g_ack_queue) != 0U) ||
        (g_control_queue != nullptr && uxQueueMessagesWaiting(g_control_queue) != 0U) ||
        (g_security_queue != nullptr && uxQueueMessagesWaiting(g_security_queue) != 0U) ||
        (g_send_queue != nullptr && uxQueueMessagesWaiting(g_send_queue) != 0U)
#if !GS_HIL_BUILD
        || (g_fota_ack_queue != nullptr && uxQueueMessagesWaiting(g_fota_ack_queue) != 0U)
#endif
        ;
}

#if CONFIG_PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP
[[maybe_unused]] esp_err_t configure_gpio_wake() {
    return ESP_ERR_NOT_SUPPORTED;
}
#else
[[maybe_unused]] esp_err_t configure_gpio_wake() {
    esp_err_t result = gpio_wakeup_enable(static_cast<gpio_num_t>(kPirGpio),
                                          GPIO_INTR_HIGH_LEVEL);
    if (result != ESP_OK) return result;
    return esp_sleep_enable_gpio_wakeup();
}
#endif

[[maybe_unused]] void clear_sleep_wake_sources() {
    (void)gpio_wakeup_disable(static_cast<gpio_num_t>(kPirGpio));
    (void)esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
}

[[maybe_unused]] esp_err_t stop_radio_for_light_sleep(
    const std::array<std::uint8_t, 6>& application_peer) {
    if (!g_wifi_active.load(std::memory_order_acquire) ||
        !g_esp_now_active.load(std::memory_order_acquire)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = esp_now_deinit();
    if (result != ESP_OK) return result;
    g_esp_now_active.store(false, std::memory_order_release);
    result = esp_wifi_stop();
    if (result != ESP_OK) {
        // Restore the ESP-NOW callback/peer owner if Wi-Fi did not stop.
        auto restore = initialize_esp_now();
#if !GS_HIL_BUILD
        if (restore == ESP_OK) restore = ensure_peer(application_peer);
#else
        (void)application_peer;
#endif
        if (restore != ESP_OK)
            ESP_LOGE(kTag, "ESP-NOW restore failed after Wi-Fi stop rejection");
        return result;
    }
    g_wifi_active.store(false, std::memory_order_release);
    return ESP_OK;
}

[[maybe_unused]] esp_err_t restore_radio_after_light_sleep(
    const std::array<std::uint8_t, 6>& application_peer) {
    esp_err_t result = ESP_OK;
    if (!g_wifi_active.load(std::memory_order_acquire)) {
        result = esp_wifi_start();
        if (result != ESP_OK) return result;
        g_wifi_active.store(true, std::memory_order_release);
    }
    if ((result = esp_wifi_set_ps(WIFI_PS_NONE)) != ESP_OK) return result;
    if ((result = set_node_radio_channel(
            g_radio_channel.load(std::memory_order_acquire))) != ESP_OK)
        return result;
    if ((result = esp_wifi_set_max_tx_power(kTxPowerQuarterDbm)) != ESP_OK) return result;
    if (!g_esp_now_active.load(std::memory_order_acquire)) {
        if ((result = initialize_esp_now()) != ESP_OK) return result;
    }
    #if !GS_HIL_BUILD
    result = ensure_peer(application_peer);
    #else
    (void)application_peer;
    #endif
    return result;
}

struct LightSleepReturn {
    esp_err_t error{ESP_FAIL};
    std::uint32_t wake_causes{0};
    bool entered{false};
};

[[maybe_unused]] LightSleepReturn enter_light_sleep(Milliseconds requested_ms,
                                   Milliseconds deadline_ms,
                                   const std::array<std::uint8_t, 6>& application_peer,
                                   LightSleepTelemetry& sleep_telemetry,
                                   C8PhysicalSleepTraceRecorder* c8_trace,
                                   C8AckWaitTraceRecorder* c8_ack_trace,
                                   bool ack_wait_active) {
    LightSleepReturn outcome;
    outcome.error = configure_gpio_wake();
    if (outcome.error != ESP_OK) {
        clear_sleep_wake_sources();
        return outcome;
    }
    outcome.error = stop_radio_for_light_sleep(application_peer);
    if (outcome.error != ESP_OK) {
        clear_sleep_wake_sources();
        return outcome;
    }
    // The level check closes the configuration/entry race. If motion arrived,
    // resume the radio and let the next owner iteration sample GPIO4 normally.
    const bool gpio_high_after_radio_stop =
        gpio_get_level(static_cast<gpio_num_t>(kPirGpio)) != 0;
    if (queued_owner_work() ||
        g_control_plane_active.load(std::memory_order_acquire) ||
        gpio_high_after_radio_stop) {
        if (c8_trace != nullptr)
            c8_trace->note_entry_race_aborted_by_gpio_high(gpio_high_after_radio_stop);
        clear_sleep_wake_sources();
        outcome.error = restore_radio_after_light_sleep(application_peer);
        return outcome;
    }
    const auto now_ms = static_cast<Milliseconds>(esp_timer_get_time() / 1000);
    const auto safe_ms = deadline_ms - now_ms - kLightSleepDeadlineMarginMs;
    const auto actual_ms = std::min({requested_ms, safe_ms, kLightSleepMaximumMs});
    if (actual_ms < kLightSleepMinimumMs) {
        clear_sleep_wake_sources();
        outcome.error = restore_radio_after_light_sleep(application_peer);
        return outcome;
    }
    const auto duration_us = static_cast<std::uint64_t>(actual_ms) * 1000ULL;
    outcome.error = esp_sleep_enable_timer_wakeup(duration_us);
    if (outcome.error != ESP_OK) {
        clear_sleep_wake_sources();
        (void)restore_radio_after_light_sleep(application_peer);
        return outcome;
    }
    // Recheck level after the final deadline calculation. A high level causes
    // immediate wake by design, then the ordinary owner sample admits Motion.
    const bool gpio_high_after_timer_arm =
        gpio_get_level(static_cast<gpio_num_t>(kPirGpio)) != 0;
    if (gpio_high_after_timer_arm || queued_owner_work() ||
        g_control_plane_active.load(std::memory_order_acquire)) {
        if (c8_trace != nullptr)
            c8_trace->note_entry_race_aborted_by_gpio_high(gpio_high_after_timer_arm);
        clear_sleep_wake_sources();
        outcome.error = restore_radio_after_light_sleep(application_peer);
        return outcome;
    }
    const bool gpio_high_at_entry =
        gpio_get_level(static_cast<gpio_num_t>(kPirGpio)) != 0;
    if (gpio_high_at_entry) {
        if (c8_trace != nullptr)
            c8_trace->note_entry_race_aborted_by_gpio_high(true);
        clear_sleep_wake_sources();
        outcome.error = restore_radio_after_light_sleep(application_peer);
        return outcome;
    }
    if (c8_trace != nullptr) c8_trace->note_sleep_entry(gpio_high_at_entry);
    ESP_LOGI(kTag, "BAT_SLEEP_ENTER requested_ms=%lld armed_ms=%lld gpio4=1 timer=1",
             static_cast<long long>(requested_ms), static_cast<long long>(actual_ms));
    sleep_telemetry.record_sleep_attempt(requested_ms);
    const auto entry_us = esp_timer_get_time();
    outcome.error = esp_light_sleep_start();
    const auto return_us = esp_timer_get_time();
    outcome.entered = outcome.error == ESP_OK;
    if (outcome.entered && c8_ack_trace != nullptr)
        c8_ack_trace->note_sleep_entry(entry_us / 1000, ack_wait_active);
    if (outcome.entered) outcome.wake_causes = esp_sleep_get_wakeup_causes();
    const bool gpio_wake = (outcome.wake_causes & (1U << ESP_SLEEP_WAKEUP_GPIO)) != 0U;
    const bool timer_wake = (outcome.wake_causes & (1U << ESP_SLEEP_WAKEUP_TIMER)) != 0U;
    const auto elapsed_ms = return_us >= entry_us ? (return_us - entry_us) / 1000 : -1;
    sleep_telemetry.record_sleep_return(outcome.entered, gpio_wake, timer_wake,
                                        elapsed_ms);
    const bool gpio_high_at_wake =
        gpio_get_level(static_cast<gpio_num_t>(kPirGpio)) != 0;
    ESP_LOGI(kTag, "BAT_SLEEP_WAKE result=%s cause=%s raw=0x%lx requested_ms=%lld armed_ms=%lld elapsed_ms=%lld gpio4=%d",
             esp_err_to_name(outcome.error),
             light_sleep_wake_name(classify_light_sleep_wake(gpio_wake, timer_wake)),
             static_cast<unsigned long>(outcome.wake_causes),
             static_cast<long long>(requested_ms), static_cast<long long>(actual_ms),
             static_cast<long long>(elapsed_ms), gpio_high_at_wake);
    clear_sleep_wake_sources();
    const auto radio_result = restore_radio_after_light_sleep(application_peer);
    if (c8_trace != nullptr && outcome.entered)
        c8_trace->note_wake(gpio_high_at_wake, radio_result == ESP_OK ? 1U : 2U);
    if (outcome.entered && c8_ack_trace != nullptr)
        c8_ack_trace->note_wake(return_us / 1000,
            static_cast<std::uint8_t>(classify_light_sleep_wake(gpio_wake, timer_wake)),
            radio_result == ESP_OK ? 1U : 2U);
    ESP_LOGI(kTag, "BAT_SLEEP_RESTORE radio=%s wifi=%d esp_now=%d owner=RESUMED",
             esp_err_to_name(radio_result),
             g_wifi_active.load(std::memory_order_acquire),
             g_esp_now_active.load(std::memory_order_acquire));
    if (outcome.error == ESP_OK && radio_result != ESP_OK) outcome.error = radio_result;
    return outcome;
}

#if !GS_HIL_BUILD
bool send_security_message(const NodeSecurityLink::Outbound& outbound,
                           bool wait_for_callback = true,
                           bool* submitted_to_radio = nullptr) {
    if (submitted_to_radio != nullptr) *submitted_to_radio = false;
    security::wire::Message message = outbound.message;
    std::vector<security::wire::Packet> packets;
    std::uint32_t transaction = esp_random();
    if (transaction == 0) transaction = 1;
#if GS117_SEND_DIAGNOSTICS
    const auto started_us = esp_timer_get_time();
    const auto requested_channel = g_radio_channel.load(std::memory_order_acquire);
    std::uint8_t actual_channel = 0;
    wifi_second_chan_t secondary{};
    const auto channel_read = esp_wifi_get_channel(&actual_channel, &secondary);
    bool existing_peer = false;
    bool peer_add_attempted = false;
    esp_err_t peer_add_result = ESP_OK;
    esp_err_t submission_result = ESP_OK;
    bool submitted = false;
    bool callback_seen = false;
    SendResult callback{};
    std::int64_t submission_us = 0;
    std::size_t packet_index = 0;
    unsigned pending_before_reset = 0;
    const auto finish = [&](bool result, const char* stage, esp_err_t error) {
        esp_now_peer_info_t peer{};
        const auto peer_read = esp_now_get_peer(outbound.destination.data(), &peer);
        // ESP-IDF's callback has no application transaction identifier. Even a
        // same-peer callback in this time window is NOT proven to belong to tx.
        const char* correlation = !callback_seen ? "none" :
            !callback.callback_peer_known ? "peer_unknown" :
            callback.callback_peer != outbound.destination ? "wrong_peer" :
            callback.callback_us < submission_us ? "before_submit" :
            g_diag_prior_callback_timeout ? "ambiguous_after_timeout" :
            "same_peer_window_no_txid";
        ESP_LOGI(kTag,
            "GS117_DEV_TX boot_session=%llu session=%llu kind=%u tx=%u packet=%u/%u "
            "peer=%02x%02x%02x%02x%02x%02x requested_ch=%u actual_ch=%u channel_read=%s "
            "existing_peer=%d peer_add_attempted=%d peer_add=%s peer_add_code=0x%x peer_read=%s peer_ch=%u peer_if=%u peer_encrypt=%d "
            "submitted=%d submit=%s submit_code=0x%x cb_seen=%d cb_ok=%d cb_seq=%u cb_peer=%02x%02x%02x%02x%02x%02x "
            "submit_us=%lld cb_us=%lld correlation=%s pending_before_reset=%u "
            "stage=%s error=%s error_code=0x%x elapsed_us=%lld",
            static_cast<unsigned long long>(g_diag_boot_session),
            static_cast<unsigned long long>(g_session_id), static_cast<unsigned>(message.kind),
            static_cast<unsigned>(transaction), static_cast<unsigned>(packet_index),
            static_cast<unsigned>(packets.size()),
            outbound.destination[0], outbound.destination[1], outbound.destination[2],
            outbound.destination[3], outbound.destination[4], outbound.destination[5],
            static_cast<unsigned>(requested_channel), static_cast<unsigned>(actual_channel),
            esp_err_to_name(channel_read), existing_peer, peer_add_attempted,
            esp_err_to_name(peer_add_result), static_cast<unsigned>(peer_add_result), esp_err_to_name(peer_read),
            static_cast<unsigned>(peer.channel), static_cast<unsigned>(peer.ifidx), peer.encrypt,
            submitted, esp_err_to_name(submission_result), static_cast<unsigned>(submission_result),
            callback_seen, callback.accepted_by_radio,
            static_cast<unsigned>(callback.callback_sequence),
            callback.callback_peer[0], callback.callback_peer[1], callback.callback_peer[2],
            callback.callback_peer[3], callback.callback_peer[4], callback.callback_peer[5],
            static_cast<long long>(submission_us), static_cast<long long>(callback.callback_us),
            correlation, pending_before_reset, stage, esp_err_to_name(error), static_cast<unsigned>(error),
            static_cast<long long>(esp_timer_get_time() - started_us));
        return result;
    };
#else
    const auto finish = [](bool result, const char*, esp_err_t) { return result; };
#endif
    if (!security::wire::fragment(message, transaction, packets))
        return finish(false, "wire_fragment", ESP_ERR_INVALID_SIZE);
    // Preserve the nonblocking in-service path and the original retry policy.
    if (!wait_for_callback && packets.size() != 1U)
        return finish(false, "nonwaiting_fragment_count", ESP_ERR_INVALID_SIZE);
    const bool peer_exists = esp_now_is_peer_exist(outbound.destination.data());
#if GS117_SEND_DIAGNOSTICS
    existing_peer = peer_exists;
#endif
    if (!peer_exists) {
        esp_now_peer_info_t peer{};
        std::memcpy(peer.peer_addr, outbound.destination.data(), outbound.destination.size());
        peer.channel = 0;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        const auto added = esp_now_add_peer(&peer);
#if GS117_SEND_DIAGNOSTICS
        peer_add_attempted = true;
        peer_add_result = added;
#endif
        if (added != ESP_OK) return finish(false, "peer_add", added);
    }
    for (const auto& packet : packets) {
#if GS117_SEND_DIAGNOSTICS
        ++packet_index;
        pending_before_reset += uxQueueMessagesWaiting(g_security_send_queue);
        callback_seen = false;
        callback = {};
#endif
        (void)xQueueReset(g_security_send_queue);
#if GS117_SEND_DIAGNOSTICS
        submission_us = esp_timer_get_time();
#endif
        const auto sent = esp_now_send(outbound.destination.data(), packet.bytes.data(), packet.size);
#if GS117_SEND_DIAGNOSTICS
        submission_result = sent;
        submitted = sent == ESP_OK;
#endif
        if (sent != ESP_OK) return finish(false, "esp_now_submit", sent);
        if (submitted_to_radio != nullptr) *submitted_to_radio = true;
        if (!wait_for_callback) continue;
        SendResult result;
        const bool received = xQueueReceive(g_security_send_queue, &result,
                          pdMS_TO_TICKS(kSendCallbackTimeoutMs)) == pdTRUE;
#if GS117_SEND_DIAGNOSTICS
        callback_seen = received;
        if (received) callback = result;
        else g_diag_prior_callback_timeout = true;
#endif
        if (!received) return finish(false, "callback_timeout", ESP_ERR_TIMEOUT);
        if (!result.accepted_by_radio) return finish(false, "callback_negative", ESP_FAIL);
    }
    return finish(true, wait_for_callback ? "callback_positive" : "submitted_only", ESP_OK);
}

bool send_rejoin_message(const NodeSecurityLink::Outbound& outbound,
                         gs::connectivity::IndiaWifiChannelDiscovery& discovery,
                         bool wait_for_callback = true,
                         bool* submitted_to_radio = nullptr) {
    if (submitted_to_radio != nullptr) *submitted_to_radio = false;
    std::optional<std::uint8_t> channel;
    if (outbound.message.kind == security::wire::Kind::RejoinHello) {
        channel = discovery.next_rejoin_hello_channel();
    } else if (outbound.message.kind == security::wire::Kind::RejoinFinal) {
        channel = discovery.current_channel();
    }
    if (channel) {
        const auto changed = gs::connectivity::IndiaWifiProfileV1::allows_channel(*channel)
            ? set_node_radio_channel(*channel) : ESP_ERR_INVALID_ARG;
        if (changed != ESP_OK) {
#if GS117_SEND_DIAGNOSTICS
            ESP_LOGI(kTag, "GS117_DEV_TX boot_session=%llu session=%llu kind=%u requested_ch=%u stage=channel_set error=%s error_code=0x%x",
                static_cast<unsigned long long>(g_diag_boot_session),
                static_cast<unsigned long long>(g_session_id),
                static_cast<unsigned>(outbound.message.kind), static_cast<unsigned>(*channel),
                esp_err_to_name(changed), static_cast<unsigned>(changed));
#endif
            return false;
        }
    }
    const bool delivered = send_security_message(outbound, wait_for_callback, submitted_to_radio);
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
    const char* outcome = !delivered ? "send_not_accepted" :
        wait_for_callback ? "mac_callback_positive" : "submitted_only";
    ESP_LOGI(kTag, "GS117_DEV_REJOIN kind=%u channel=%u outcome=%s challenge_pinned=%d",
             static_cast<unsigned>(outbound.message.kind),
             static_cast<unsigned>(g_radio_channel.load(std::memory_order_acquire)),
             outcome, discovery.candidate_pinned());
#endif
    return delivered;
}
#endif

void owner_task(void*) {
    gs::node::PersistenceRecoverySchedule persistence_recovery;
    std::optional<EventKey> deferred_admission_diagnostic;
#if !GS_HIL_BUILD
    std::optional<EventKey> deferred_durable_ack;
#endif
    ESP_LOGI(kTag, "GS40 config=%s heartbeat=%u offline=%u", deployment::sha256,
             deployment::policy.heartbeat_seconds, deployment::policy.offline_seconds);
    PowerPolicy power_policy;
#if !GS_HIL_BUILD
    ActivityEpisode activity_episode;
    Milliseconds next_summary_attempt_ms = 0;
#if GS_HIL_CONTROL
    std::optional<Milliseconds> hil_repeat_ms;
    std::uint64_t hil_repeat_omitted = 0;
#endif
#endif
    NodeLedPolicy led_policy;
    EnergyCounters energy;
    LightSleepTelemetry sleep_telemetry;
#if GS_BAT_C8_PHYSICAL_WAKE
    C8PhysicalSleepTraceRecorder c8_physical_sleep_trace;
    bool c8_physical_trace_report_pending = false;
#endif
#if GS_BAT_C8_ACK_TRACE
    auto boot_generation = esp_random();
    if (boot_generation == 0U) boot_generation = 1U;
    C8AckWaitTraceRecorder c8_ack_wait_trace(kNodeId, boot_generation);
    ESP_LOGI(kTag, "GS114_ACK_WAIT_TRACE_SCHEMA=1 boot_generation=%u",
             static_cast<unsigned>(boot_generation));
#endif
    AckListeningWindow ack_listening;
    energy.boot_count = 1;
    const auto boot_reset = esp_reset_reason();
    if (boot_reset == ESP_RST_BROWNOUT) energy.brownout_count = 1;
    if (boot_reset == ESP_RST_PANIC || boot_reset == ESP_RST_TASK_WDT ||
        boot_reset == ESP_RST_INT_WDT || boot_reset == ESP_RST_WDT ||
        boot_reset == ESP_RST_BROWNOUT) energy.unexpected_resets = 1;
#if !GS_HIL_BUILD
    gs::connectivity::IndiaWifiChannelDiscovery channel_discovery;
    NodeSecurityLink security_link;
    std::array<std::uint8_t, 6> physical_mac{};
    if (esp_wifi_get_mac(WIFI_IF_STA, physical_mac.data()) != ESP_OK ||
        !security_link.initialize(physical_mac, g_session_id, monotonic_ms())) {
        ESP_LOGE(kTag, "Node security bootstrap failed closed");
        vTaskDelete(nullptr);
        return;
    }
    auto last_outbound = security_link.initial_message();
    const bool rejoining_existing_association = last_outbound.has_value();
    if (last_outbound)
        (void)send_rejoin_message(*last_outbound, channel_discovery);
    Milliseconds rejoin_started_ms = monotonic_ms();
    Milliseconds final_started_ms = -1;
    Milliseconds ambiguity_window_ms = kInitialAmbiguityWindowMs;
    Milliseconds no_challenge_window_ms = kInitialAmbiguityWindowMs;
    unsigned final_transmissions = 0;
    unsigned security_retry_stage = 0;
    Milliseconds next_security_retry_ms = monotonic_ms() +
        rejoin_retry_delay(security_retry_stage++, security_link.session());
    while (!security_link.ready()) {
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
        if (hil_take_gs117_reassociation_request()) {
            const auto status = security_link.begin_gs117_test_reassociation(
                "hub-e072a1d38d34", monotonic_ms());
            if (status == Gs117ReassociationStatus::Ready) {
                last_outbound.reset();
                final_started_ms = -1;
                final_transmissions = 0;
                ESP_LOGW(kTag,
                         "GS117_TEST_ONLY_REASSOCIATION started target=hub-e072a1d38d34 prior_binding_preserved=1");
            } else {
                ESP_LOGW(kTag,
                         "GS117_TEST_ONLY_REASSOCIATION rejected reason=%s active_binding=unchanged recovery_snapshot=preserved_or_unchanged",
                         gs117_reassociation_status_name(status));
            }
        }
        if (hil_take_gs117_fresh_commissioning_request()) {
            const auto status = security_link.begin_gs117_test_fresh_commissioning(
                "hub-e072a1d38d34", monotonic_ms());
            if (status == Gs117FreshCommissioningStatus::Ready) {
                last_outbound.reset();
                final_started_ms = -1;
                final_transmissions = 0;
                ESP_LOGW(kTag,
                         "GS117_TEST_ONLY_FRESH_COMMISSIONING started target=hub-e072a1d38d34 prior_association_backed_up=1 event_data=TEST_ONLY_ONLY");
            } else {
                ESP_LOGW(kTag,
                         "GS117_TEST_ONLY_FRESH_COMMISSIONING rejected reason=%s active_binding=unchanged_or_unpaired_tombstone_recoverable=1",
                         gs117_fresh_commissioning_status_name(status));
            }
        }
#endif
        if (security_link.faulted()) {
            ESP_LOGE(kTag, "Node security owner faulted; runtime admission disabled");
            vTaskDelete(nullptr);
            return;
        }
        ReceivedFrame frame;
        if (xQueueReceive(g_security_queue, &frame, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (!gs::connectivity::IndiaWifiProfileV1::allows_channel(frame.channel))
                continue;
            const auto response = security_link.accept(frame.source_mac,
                frame.bytes.data(), frame.size, monotonic_ms());
            if (response) {
                if (response->message.kind == security::wire::Kind::RejoinFinal &&
                    (!channel_discovery.pin_authenticated_challenge(frame.channel) ||
                     set_node_radio_channel(frame.channel) != ESP_OK)) {
                    ESP_LOGE(kTag, "Authenticated rejoin channel could not be retained");
                    vTaskDelete(nullptr);
                    return;
                }
                last_outbound = response;
                bool submitted = false;
                (void)send_rejoin_message(*response, channel_discovery, true, &submitted);
                if (response->message.kind == security::wire::Kind::RejoinHello)
                    rejoin_started_ms = monotonic_ms();
                if (submitted &&
                    response->message.kind == security::wire::Kind::RejoinFinal) {
                    if (final_started_ms < 0) final_started_ms = monotonic_ms();
                    ++final_transmissions;
                }
                security_retry_stage = 0;
                next_security_retry_ms = monotonic_ms() +
                    rejoin_retry_delay(security_retry_stage++, security_link.session());
            }
        }
        const Milliseconds security_now = monotonic_ms();
        if (last_outbound && SessionRecoveryPolicy::may_fallback(
                security_link.pinned_v2(), security_link.challenge_seen(),
                security_link.rejoin_version(), security_now - rejoin_started_ms)) {
            if (const auto fallback = security_link.fallback_to_v1()) {
                last_outbound = fallback;
                (void)send_rejoin_message(*fallback, channel_discovery);
                rejoin_started_ms = security_now;
                security_retry_stage = 0;
                next_security_retry_ms = security_now +
                    rejoin_retry_delay(security_retry_stage++, security_link.session());
            }
        }
        // A Hub reboot may leave the Node running with the same session the
        // Hub has already committed. The Hub correctly rejects that replayed
        // session before issuing a challenge, so the final-message ambiguity
        // path below can never advance it. After the existing bounded
        // no-challenge window, advance the durable Node session and retry the
        // normal authenticated Hello. The window grows exponentially while
        // the Hub is unreachable, bounding NVS writes. This does not relax Hub replay
        // protection or replace the enrolled identity/key.
        if (last_outbound &&
            last_outbound->message.kind == security::wire::Kind::RejoinHello &&
            SessionRecoveryPolicy::no_challenge_expired(
                security_now, rejoin_started_ms, security_link.challenge_seen(),
                no_challenge_window_ms)) {
            const auto previous_session = security_link.session();
            const auto next_session = allocate_nvs_session_id();
            channel_discovery.begin_rejoin();
            if (!next_session || !security_link.start_rejoin(
                    *next_session, security_link.rejoin_version())) {
                ESP_LOGE(kTag, "Rejoin session refresh failed closed");
                vTaskDelete(nullptr);
                return;
            }
            g_session_id = *next_session;
            last_outbound = security_link.initial_message();
            if (!last_outbound) {
                ESP_LOGE(kTag, "Rejoin session refresh produced no authenticated Hello");
                vTaskDelete(nullptr);
                return;
            }
            ESP_LOGW(kTag,
                     "No authenticated rejoin challenge; advancing durable session old=%llu new=%llu",
                     static_cast<unsigned long long>(previous_session),
                     static_cast<unsigned long long>(*next_session));
            (void)send_rejoin_message(*last_outbound, channel_discovery);
            rejoin_started_ms = security_now;
            final_started_ms = -1;
            final_transmissions = 0;
            security_retry_stage = 0;
            next_security_retry_ms = security_now +
                rejoin_retry_delay(security_retry_stage++, security_link.session());
            no_challenge_window_ms = SessionRecoveryPolicy::next_ambiguity_window(
                no_challenge_window_ms);
        }
        if (SessionRecoveryPolicy::ambiguity_expired(
                security_now, final_started_ms, final_transmissions,
                ambiguity_window_ms)) {
            const auto next_session = allocate_nvs_session_id();
            channel_discovery.begin_rejoin();
            if (!next_session || !security_link.start_rejoin(*next_session)) {
                ESP_LOGE(kTag, "Rejoin session allocation failed closed");
                vTaskDelete(nullptr);
                return;
            }
            g_session_id = *next_session;
            last_outbound = security_link.initial_message();
            if (last_outbound)
                (void)send_rejoin_message(*last_outbound, channel_discovery);
            ambiguity_window_ms = SessionRecoveryPolicy::next_ambiguity_window(
                ambiguity_window_ms);
            rejoin_started_ms = security_now;
            final_started_ms = -1;
            final_transmissions = 0;
            security_retry_stage = 0;
            next_security_retry_ms = security_now +
                rejoin_retry_delay(security_retry_stage++, security_link.session());
        }
        if (last_outbound && monotonic_ms() >= next_security_retry_ms) {
            bool submitted = false;
            (void)send_rejoin_message(*last_outbound, channel_discovery, true, &submitted);
            if (submitted &&
                last_outbound->message.kind == security::wire::Kind::RejoinFinal)
                ++final_transmissions;
            next_security_retry_ms = monotonic_ms() +
                rejoin_retry_delay(security_retry_stage++, security_link.session());
        }
#if GS_HIL_CONTROL
        g_hil_discovery_next_channel.store(channel_discovery.next_channel(),
                                           std::memory_order_release);
        g_hil_discovery_hello_selections.store(channel_discovery.hello_attempts(),
                                               std::memory_order_release);
        g_hil_discovery_sweeps.store(channel_discovery.completed_sweeps(),
                                     std::memory_order_release);
        g_hil_next_rejoin_attempt_ms.store(next_security_retry_ms,
                                           std::memory_order_release);
        g_hil_rejoin_retry_stage.store(security_retry_stage, std::memory_order_release);
#endif
    }
    if (!channel_discovery.complete_authenticated_session(
            g_radio_channel.load(std::memory_order_acquire))) {
        ESP_LOGE(kTag, "Authenticated session has no permitted radio channel");
        vTaskDelete(nullptr);
        return;
    }
    g_hil_last_hub_channel.store(channel_discovery.last_authenticated_channel(),
                                 std::memory_order_release);
    if (rejoining_existing_association) energy.authenticated_rejoins = 1;
    g_security_phase.store(false, std::memory_order_release);
    const Milliseconds initial_authenticated_contact_ms = monotonic_ms();
#if GS_C3_FLASH_JOURNAL_CANDIDATE
    if (!security_link.prepare_flash_inventory()) {
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        if (!security_link.persistence_retryable() || !security_link.flash_inventory()) {
#endif
            ESP_LOGE(kTag,"Flash inventory unavailable or incompatible; refusing admission");
            vTaskDelete(nullptr); return;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        }
        // Keep the existing inventory object and key lifecycle. restore_recovery
        // retries the unreadable authenticated state through the owner schedule.
#endif
    }
    NodeRuntime runtime(security_link.binding()->logical_id,g_session_id,1024,16,
        NodeInventoryMode::FlashJournalCandidate,security_link.flash_inventory());
#elif GS_C3_INDEPENDENT_TX_WINDOW_CANDIDATE || GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
    NodeRuntime runtime(security_link.binding()->logical_id, g_session_id, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
#else
    NodeRuntime runtime(security_link.binding()->logical_id, g_session_id);
#endif
#else
    g_security_phase.store(false, std::memory_order_release);
    NodeRuntime runtime(kNodeId, g_session_id);
#endif
#if !GS_HIL_BUILD
    // Restore retained identities only after the new boot session has been
    // authenticated. A corrupt or unreadable record must not start sensing.
    bool recovery_loaded = security_link.restore_recovery(runtime, monotonic_ms());
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
    if (!recovery_loaded && security_link.persistence_retryable())
        persistence_recovery.defer(monotonic_ms());
#endif
    if (!recovery_loaded && !persistence_recovery.pending()) {
        ESP_LOGE(kTag, "Node recovery restore rejected; refusing event admission");
        vTaskDelete(nullptr);
        return;
    }
    gs::activity::ActivityCapabilities activity_capabilities;
    activity_capabilities.source_id = security_link.binding()->logical_id;
    activity_capabilities.sensor_semantics =
        gs::activity::SensorSemantics::QualifiedPirMotion;
    activity_capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
    activity_capabilities.timestamp_semantics =
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    activity_capabilities.timestamp_resolution_ms = 1;
    activity_capabilities.coverage = gs::activity::CoverageCapability::Unavailable;
    activity_capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
    if (!activity_episode.initialize(std::move(activity_capabilities))) {
        ESP_LOGE(kTag, "Portable activity profile does not match authenticated Node runtime");
        vTaskDelete(nullptr);
        return;
    }
    activity_episode.set_source_generation(runtime.session_generation());
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
    if (recovery_loaded && runtime.activity_episode_checkpoint() &&
        !activity_episode.restore_after_restart(*runtime.activity_episode_checkpoint())) {
        ESP_LOGE(kTag, "Authenticated activity checkpoint is malformed; refusing admission");
        vTaskDelete(nullptr);
        return;
    }
    if (recovery_loaded) runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
#endif
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
    gs::node::ActivityCheckpointSchedule checkpoint_schedule(GS_C3_ACTIVITY_CHECKPOINT_INTERVAL_MS);
    std::uint64_t last_completed_health_sequence = 0;
    std::uint64_t activity_policy_transport_session = 0;
    bool activity_policy_checkpoint_pending = false;
    std::optional<transport::NodeActivityPolicyConfig>
        pending_activity_policy_confirmation;
    const auto acknowledge_durable_activity_policy = [&]() {
        if (!pending_activity_policy_confirmation || activity_policy_checkpoint_pending ||
            !security_link.ready() ||
            pending_activity_policy_confirmation->node_session_id !=
                runtime.session_generation() ||
            activity_policy_transport_session != security_link.session()) return false;
        const auto applied = activity_episode.policy();
        const auto& requested = pending_activity_policy_confirmation->policy;
        if (!applied || applied->version != requested.version ||
            applied->night_visit_merge_seconds != requested.night_visit_merge_seconds)
            return false;
        const transport::NodeActivityPolicyAck ack{
            pending_activity_policy_confirmation->node_session_id,
            pending_activity_policy_confirmation->health_sequence,
            requested};
        const auto encoded = transport::encode_node_activity_policy_ack(ack);
        security::SecureFrame protected_ack;
        if (!encoded || !security_link.frames()->seal(
                security::RuntimeDirection::Uplink, encoded.frame, protected_ack))
            return false;
        const auto sent = esp_now_send(security_link.hub_mac().data(),
                                       protected_ack.bytes.data(), protected_ack.size);
        if (sent == ESP_OK) pending_activity_policy_confirmation.reset();
        return sent == ESP_OK;
    };
#endif
    const auto persist_activity_recovery = [&]() {
        g_ota_recovery_ready.store(false, std::memory_order_release);
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        const auto outcome = gs::node::recover_activity_checkpoint(
            security_link, runtime, activity_episode, recovery_loaded,
            checkpoint_schedule, persistence_recovery, [] { return monotonic_ms(); });
        const bool ok = outcome == gs::node::ActivityRecoveryAttempt::Committed;
        if (outcome == gs::node::ActivityRecoveryAttempt::Rejected) {
            // Clear the earlier retry gate so the caller takes its terminal
            // fail-closed path even if the link's last error was retryable I/O.
            persistence_recovery.halt();
        }
#else
        const bool ok = recovery_loaded && security_link.persist_recovery(runtime);
#endif
        g_ota_recovery_ready.store(ok, std::memory_order_release);
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        if (ok && activity_policy_checkpoint_pending) {
            activity_policy_checkpoint_pending = false;
            if (pending_activity_policy_confirmation) {
                activity_policy_transport_session = security_link.session();
                (void)acknowledge_durable_activity_policy();
            }
        }
#endif
        return ok;
    };
    if (recovery_loaded && !persist_activity_recovery()) {
        ESP_LOGE(kTag, "Node recovery boot generation commit failed; deferring retryable I/O, rejecting integrity failure");
        if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
        return; }
    }
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
    bool pending_activity_checkpoint_persisted = activity_episode.pending().has_value();
#endif
    transport::NodeRetirementReportV1 active_retirement_report{};
    transport::RetirementFragmentSet active_retirement_fragments{};
    std::uint64_t prepared_retirement_generation = 0;
    std::uint64_t acknowledged_retirement_generation = 0;
    std::uint64_t retirement_transport_session = security_link.session();
    std::uint8_t next_retirement_fragment = 0;
    Milliseconds next_retirement_retry_ms = 0;
    bool retirement_fragment_in_flight = false;
#endif
#if GS_HIL_BUILD
    g_ota_recovery_ready.store(true, std::memory_order_release);
#endif
    g_ota_owner_started.store(true, std::memory_order_release);
    QualifiedInput pir(EventKind::Motion, std::nullopt, kPirDebounceMs,
                       kPirMinimumRetriggerMs);
    PirNoiseMonitor pir_noise;
    // Existing startup delay qualifies stabilization. These additional bounds
    // are disabled until explicitly characterized/selected for the candidate.
    SensingEvidencePolicy sensing_policy;
    if (GS_C3_SENSING_SAMPLE_GAP_MS > 0 && GS_C3_SENSING_VALIDITY_MS > 0) {
        sensing_policy = {0, GS_C3_SENSING_SAMPLE_GAP_MS, GS_C3_SENSING_VALIDITY_MS};
    }
    SensingEvidenceProducer sensing_evidence(sensing_policy);
    std::optional<EventKey> in_flight;
    bool health_in_flight = false;
    Milliseconds sent_at_ms = 0;
#if !GS_HIL_BUILD
    Milliseconds last_authenticated_contact_ms = initial_authenticated_contact_ms;
    Milliseconds first_event_attempt_ms = -1;
    unsigned completed_event_attempts = 0;
    std::optional<std::uint64_t> outstanding_health_sequence;
    Milliseconds time_request_sent_ms = 0;
    std::optional<NodeSecurityLink::Outbound> rejoin_outbound;
    Milliseconds rejoin_candidate_started_ms = -1;
    Milliseconds rejoin_final_started_ms = -1;
    Milliseconds rejoin_next_attempt_ms = -1;
    Milliseconds rejoin_ambiguity_window_ms = kInitialAmbiguityWindowMs;
    Milliseconds rejoin_no_challenge_window_ms = kInitialAmbiguityWindowMs;
    unsigned rejoin_final_transmissions = 0;
    unsigned rejoin_retry_stage = 0;
    Milliseconds security_callback_settle_until_ms = -1;
    bool radio_restore_pending = false;
    const auto send_rejoin = [&](const NodeSecurityLink::Outbound& outbound) {
        if (radio_restore_pending) return false;
        // A complete initial handshake retry opportunity protects reception
        // and the existing MAC callback bound. Lost responses use the original
        // rejoin state machine, including its ambiguity/session safeguards.
        const bool sent = send_rejoin_message(outbound, channel_discovery, false);
        ack_listening.require_until(monotonic_ms() +
            rejoin_retry_delay(0, security_link.session()));
        return sent;
    };
#endif
#if GS_HIL_BUILD
    Milliseconds led_off_at_ms = 0;
#else
    bool led_was_on = false;
#endif
    NodeHealthCadence health_cadence(kHealthIntervalMs,
        initial_node_health_deadline(monotonic_ms(), kHealthIntervalMs,
                                     GS_HIL_CONTROL, GS_BAT_C8_PHYSICAL_WAKE));
    std::uint64_t health_sequence = 1;
    std::uint32_t raw_pir_edges = 0;
    std::uint32_t accepted_pir = 0;
    std::uint32_t rejected_pir = 0;
    std::uint32_t sensing_liveness = 0;
    std::uint32_t runtime_liveness = 0;
    std::uint32_t send_attempts = 0;
    std::uint32_t mac_success_count = 0;
    std::uint32_t mac_failure_count = 0;
    bool previous_raw_pir = false;
    bool raw_initialized = false;
    Milliseconds pir_low_since_ms = -1;
    bool previous_maintenance = false;
    NodeBreadcrumb breadcrumb = NodeBreadcrumb::Boot;
    NodeHealthError last_error = NodeHealthError::None;
    const std::uint32_t reset_reason = static_cast<std::uint32_t>(esp_reset_reason());

    ESP_LOGI(kTag, "NodeRuntime owner started session=%llu channel=%u tx_power_qdbm=%d",
             static_cast<unsigned long long>(g_session_id),
             static_cast<unsigned>(g_radio_channel.load(std::memory_order_acquire)),
             kTxPowerQuarterDbm);
    vTaskDelay(pdMS_TO_TICKS(kPirStabilizationMs));
    ESP_LOGI(kTag, "PIR ready on GPIO%d", kPirGpio);
    g_ota_sensing_ready.store(true, std::memory_order_release);
#if !GS_HIL_BUILD
    led_policy.trigger(LedSignal::Ready, monotonic_ms());
#endif
    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state{};
    const bool ota_pending_verify = running != nullptr &&
        esp_ota_get_state_partition(running, &ota_state) == ESP_OK &&
        ota_state == ESP_OTA_IMG_PENDING_VERIFY;
    if (ota_pending_verify) {
        // A pending image needs fresh post-sensing radio evidence. Ordinary
        // boots keep the configured health interval.
        health_cadence.schedule_now(monotonic_ms());
    }

    for (;;) {
#if !GS_HIL_BUILD
        if (radio_restore_pending || !g_wifi_active.load(std::memory_order_acquire) ||
            !g_esp_now_active.load(std::memory_order_acquire)) {
            const auto radio_recovery = restore_radio_after_light_sleep(
                security_link.hub_mac());
            radio_restore_pending = radio_recovery != ESP_OK;
            if (radio_restore_pending) {
                // Fail awake and keep sampling/admitting PIR while RF recovery
                // is retried. A resume failure must not stall sensing.
                ESP_LOGW(kTag, "Radio resume pending error=%s",
                         esp_err_to_name(radio_recovery));
            }
        }
#endif
        const Milliseconds now = monotonic_ms();
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE && !GS_HIL_BUILD
        if (activity_policy_transport_session != 0 &&
            activity_policy_transport_session != security_link.session())
            activity_policy_transport_session = 0;
        if (pending_activity_policy_confirmation &&
            pending_activity_policy_confirmation->node_session_id !=
                runtime.session_generation())
            pending_activity_policy_confirmation.reset();
#endif
#if !GS_HIL_BUILD
        if (persistence_recovery.due(now)) {
            if (persist_activity_recovery()) {
                if (!persistence_recovery.pending()) energy.record_recovery_commit();
                ESP_LOGI(kTag, "Activity persistence recovered automatically");
                if (deferred_admission_diagnostic) {
#if GS_GS68_NODE_OBSERVER
                    gs::node::target::gs68::publish_event_admitted(
                        *deferred_admission_diagnostic, security_link.binding()->device_id.c_str());
#endif
                    ESP_LOGI(kTag, "Deferred durable admission recovered session=%llu seq=%llu",
                        static_cast<unsigned long long>(deferred_admission_diagnostic->session_id),
                        static_cast<unsigned long long>(deferred_admission_diagnostic->sequence));
                    deferred_admission_diagnostic.reset();
                }
                if (deferred_durable_ack) {
#if GS_GS68_NODE_OBSERVER
                    gs::node::target::gs68::publish_hub_ack(*deferred_durable_ack,
                        security_link.binding()->device_id.c_str(), AckClass::Durable,
                        true, true, true, true);
#endif
#if GS_BAT_C8_ACK_TRACE
                    c8_ack_wait_trace.note_durable_ack(*deferred_durable_ack,
                        AckClass::Durable, true, true, now);
#endif
                    led_policy.trigger(LedSignal::Delivery, now);
                    breadcrumb = NodeBreadcrumb::EventRetired;
                    ESP_LOGI(kTag, "Deferred durable retirement recovered session=%llu seq=%llu",
                        static_cast<unsigned long long>(deferred_durable_ack->session_id),
                        static_cast<unsigned long long>(deferred_durable_ack->sequence));
                    deferred_durable_ack.reset();
                }
            } else if (!persistence_recovery.pending()) {
                ESP_LOGE(kTag, "Activity persistence integrity/contract failure; refusing mutation");
                vTaskDelete(nullptr);
                return;
            }
        }
#endif
#if !GS_HIL_BUILD
        if (security_link.ready() && security_callback_settle_until_ms >= 0 &&
            now >= security_callback_settle_until_ms) {
            xQueueReset(g_security_send_queue);
            xQueueReset(g_send_queue);
            g_security_phase.store(false, std::memory_order_release);
            security_callback_settle_until_ms = -1;
        }
        if (!security_link.ready()) {
            ReceivedFrame security_frame;
            while (xQueueReceive(g_security_queue, &security_frame, 0) == pdTRUE) {
                if (!gs::connectivity::IndiaWifiProfileV1::allows_channel(
                        security_frame.channel)) continue;
                const auto response = security_link.accept(security_frame.source_mac,
                    security_frame.bytes.data(), security_frame.size,
                    static_cast<std::uint64_t>(now));
                if (response) {
                    if (response->message.kind == security::wire::Kind::RejoinFinal &&
                        !channel_discovery.pin_authenticated_challenge(
                            security_frame.channel)) {
                        ESP_LOGE(kTag, "Authenticated rejoin channel could not be retained");
                        vTaskDelete(nullptr);
                        return;
                    }
                    if (response->message.kind == security::wire::Kind::RejoinFinal) {
                        const auto channel_result =
                            set_node_radio_channel(security_frame.channel);
                        if (channel_result != ESP_OK) {
                            // Keep the sensing owner alive. send_rejoin_message
                            // retries this same authenticated channel on the
                            // existing bounded session schedule; pending Events
                            // remain durable while the radio is unavailable.
                            ESP_LOGW(kTag, "Authenticated rejoin channel retune pending error=%s",
                                     esp_err_to_name(channel_result));
                        }
                    }
                    rejoin_outbound = response;
                    const bool submitted = send_rejoin(*response);
                    if (submitted &&
                        response->message.kind == security::wire::Kind::RejoinFinal) {
                        if (rejoin_final_started_ms < 0) rejoin_final_started_ms = now;
                        ++rejoin_final_transmissions;
                    }
                    rejoin_retry_stage = 0;
                    rejoin_next_attempt_ms = now +
                        rejoin_retry_delay(rejoin_retry_stage++, security_link.session());
                }
            }
            if (security_link.faulted()) {
                ESP_LOGE(kTag, "Node rejoin failed closed");
                vTaskDelete(nullptr);
                return;
            }
            if (security_link.ready()) {
                if (!channel_discovery.complete_authenticated_session(
                        g_radio_channel.load(std::memory_order_acquire))) {
                    ESP_LOGE(kTag, "Authenticated session has no permitted radio channel");
                    vTaskDelete(nullptr);
                    return;
                }
                g_hil_last_hub_channel.store(channel_discovery.last_authenticated_channel(),
                                             std::memory_order_release);
                g_session_id = security_link.session();
                security_callback_settle_until_ms = now + kSendCallbackTimeoutMs;
                last_authenticated_contact_ms = now;
                first_event_attempt_ms = -1;
                completed_event_attempts = 0;
                outstanding_health_sequence.reset();
                rejoin_outbound.reset();
                rejoin_ambiguity_window_ms = kInitialAmbiguityWindowMs;
                rejoin_no_challenge_window_ms = kInitialAmbiguityWindowMs;
                health_cadence.observe_authenticated_contact(now);
                runtime.set_outage_profile(false, now);
                ack_listening.authenticated_progress();
                ++energy.authenticated_rejoins;
            } else {
                if (rejoin_outbound && SessionRecoveryPolicy::may_fallback(
                        security_link.pinned_v2(), security_link.challenge_seen(),
                        security_link.rejoin_version(),
                        now - rejoin_candidate_started_ms)) {
                    if (const auto fallback = security_link.fallback_to_v1()) {
                        rejoin_outbound = fallback;
                        (void)send_rejoin(*fallback);
                        rejoin_candidate_started_ms = now;
                        rejoin_retry_stage = 0;
                        rejoin_next_attempt_ms = now +
                            rejoin_retry_delay(rejoin_retry_stage++, security_link.session());
                    }
                }
                if (rejoin_outbound &&
                    rejoin_outbound->message.kind == security::wire::Kind::RejoinHello &&
                    SessionRecoveryPolicy::no_challenge_expired(
                        now, rejoin_candidate_started_ms,
                        security_link.challenge_seen(),
                        rejoin_no_challenge_window_ms)) {
                    const auto candidate = allocate_nvs_session_id();
                    channel_discovery.begin_rejoin();
                    if (!candidate || !security_link.start_rejoin(
                            *candidate, security_link.rejoin_version())) {
                        ESP_LOGE(kTag,
                                 "No-challenge session recovery failed closed");
                        vTaskDelete(nullptr);
                        return;
                    }
                    g_session_id = *candidate;
                    rejoin_outbound = security_link.initial_message();
                    if (!rejoin_outbound) {
                        ESP_LOGE(kTag,
                                 "No-challenge recovery produced no authenticated Hello");
                        vTaskDelete(nullptr);
                        return;
                    }
                    (void)send_rejoin(*rejoin_outbound);
                    ESP_LOGW(kTag,
                             "No authenticated rejoin challenge; advancing durable session session=%llu next_window_ms=%lld",
                             static_cast<unsigned long long>(*candidate),
                             static_cast<long long>(
                                 SessionRecoveryPolicy::next_ambiguity_window(
                                     rejoin_no_challenge_window_ms)));
                    rejoin_candidate_started_ms = now;
                    rejoin_final_started_ms = -1;
                    rejoin_final_transmissions = 0;
                    rejoin_retry_stage = 0;
                    rejoin_next_attempt_ms = now +
                        rejoin_retry_delay(rejoin_retry_stage++,
                                           security_link.session());
                    rejoin_no_challenge_window_ms =
                        SessionRecoveryPolicy::next_ambiguity_window(
                            rejoin_no_challenge_window_ms);
                } else if (SessionRecoveryPolicy::ambiguity_expired(
                        now, rejoin_final_started_ms, rejoin_final_transmissions,
                        rejoin_ambiguity_window_ms)) {
                    const auto candidate = allocate_nvs_session_id();
                    channel_discovery.begin_rejoin();
                    if (!candidate || !security_link.start_rejoin(*candidate)) {
                        ESP_LOGE(kTag, "Rejoin candidate allocation failed closed");
                        vTaskDelete(nullptr);
                        return;
                    }
                    g_session_id = *candidate;
                    rejoin_outbound = security_link.initial_message();
                    if (rejoin_outbound) (void)send_rejoin(*rejoin_outbound);
                    rejoin_ambiguity_window_ms =
                        SessionRecoveryPolicy::next_ambiguity_window(
                            rejoin_ambiguity_window_ms);
                    rejoin_candidate_started_ms = now;
                    rejoin_final_started_ms = -1;
                    rejoin_final_transmissions = 0;
                    rejoin_retry_stage = 0;
                    rejoin_next_attempt_ms = now +
                        rejoin_retry_delay(rejoin_retry_stage++, security_link.session());
                } else if (rejoin_outbound && now >= rejoin_next_attempt_ms) {
                    const bool submitted = send_rejoin(*rejoin_outbound);
                    if (submitted &&
                        rejoin_outbound->message.kind == security::wire::Kind::RejoinFinal)
                        ++rejoin_final_transmissions;
                    rejoin_next_attempt_ms = now +
                        rejoin_retry_delay(rejoin_retry_stage++, security_link.session());
                }
            }
        }
#endif
        energy.awake_ms = static_cast<std::uint64_t>(now) -
            sleep_telemetry.total_light_sleep_ms;
#if !GS_HIL_BUILD
        // Security callbacks are not application completion. Drain them only
        // in the owner; the receive budget also protects the callback timeout.
        SendResult security_send_result;
        while (xQueueReceive(g_security_send_queue, &security_send_result, 0) == pdTRUE) {
#if GS117_SEND_DIAGNOSTICS
            ESP_LOGI(kTag, "GS117_DEV_CALLBACK boot_session=%llu session=%llu cb_seq=%u cb_us=%lld cb_ok=%d peer_known=%d peer=%02x%02x%02x%02x%02x%02x correlation=unattributed_no_txid",
                static_cast<unsigned long long>(g_diag_boot_session),
                static_cast<unsigned long long>(g_session_id),
                static_cast<unsigned>(security_send_result.callback_sequence),
                static_cast<long long>(security_send_result.callback_us),
                security_send_result.accepted_by_radio, security_send_result.callback_peer_known,
                security_send_result.callback_peer[0], security_send_result.callback_peer[1],
                security_send_result.callback_peer[2], security_send_result.callback_peer[3],
                security_send_result.callback_peer[4], security_send_result.callback_peer[5]);
#endif
        }
#endif
        const auto ack_drops = g_ack_queue_drops.exchange(0U, std::memory_order_relaxed);
        ++sensing_liveness;
        ++runtime_liveness;
        const auto control_drops = g_control_queue_drops.exchange(0U, std::memory_order_relaxed);
        const auto send_drops = g_send_queue_drops.exchange(0U, std::memory_order_relaxed);
        const auto fota_timeouts = g_fota_timeouts.exchange(0U, std::memory_order_relaxed);
        if (ack_drops != 0U || control_drops != 0U || send_drops != 0U) {
            ESP_LOGW(kTag, "Callback queue drops ACK=%u CONTROL=%u SEND=%u",
                     static_cast<unsigned>(ack_drops), static_cast<unsigned>(control_drops),
                     static_cast<unsigned>(send_drops));
            if (ack_drops != 0U) last_error = NodeHealthError::AckQueueDrop;
            else if (control_drops != 0U) last_error = NodeHealthError::ControlQueueDrop;
            else last_error = NodeHealthError::SendQueueDrop;
        }
        if (fota_timeouts != 0U) {
            last_error = NodeHealthError::FotaTimeout;
        }
#if !GS_HIL_BUILD
        runtime.begin_authenticated_time_session(security_link.session());
#endif
        ReceivedFrame ack_frame;
        while (xQueueReceive(g_ack_queue, &ack_frame, 0) == pdTRUE) {
#if !GS_HIL_BUILD
            if (!security_link.ready() || persistence_recovery.pending()) continue;
            if (ack_frame.source_mac != security_link.hub_mac()) continue;
            security::SecureFrame protected_ack;
            protected_ack.size = ack_frame.size;
            std::copy_n(ack_frame.bytes.data(), ack_frame.size,
                        protected_ack.bytes.data());
            transport::EncodedFrame verified_ack;
            if (!security_link.frames()->open(security::RuntimeDirection::Downlink,
                                              protected_ack, verified_ack)) {
                ESP_LOGW(kTag, "Rejected unauthenticated or replayed ACK");
                continue;
            }
            if (verified_ack.size >= 2 && verified_ack.bytes[0] == 'G' &&
                verified_ack.bytes[1] == 'F') {
                const auto decoded_fota = gs::fota::secure_wire::decode(
                    verified_ack.bytes.data(), verified_ack.size);
                if (!decoded_fota || decoded_fota.message.type ==
                                     gs::fota::secure_wire::Type::Ack) {
                    ESP_LOGW(kTag, "Rejected malformed protected FOTA control");
                    continue;
                }
                ReceivedFrame verified_control;
                verified_control.source_mac = ack_frame.source_mac;
                verified_control.authenticated_session = security_link.frames()->session();
                verified_control.size = verified_ack.size;
                std::copy_n(verified_ack.bytes.data(), verified_ack.size,
                            verified_control.bytes.data());
                if (xQueueSend(g_control_queue, &verified_control, 0) != pdTRUE)
                    g_control_queue_drops.fetch_add(1U, std::memory_order_relaxed);
                else {
                    last_authenticated_contact_ms = now;
                }
                continue;
            }
            if (transport::classify_frame(verified_ack.bytes.data(), verified_ack.size) ==
                    transport::FrameClass::NodeTimeAnchor) {
                const auto anchor = transport::decode_node_time_anchor(
                    verified_ack.bytes.data(), verified_ack.size);
                if (anchor) {
                    (void)runtime.observe_hub_time_anchor(*anchor.value,
                        security_link.frames()->session(), time_request_sent_ms,
                        static_cast<Milliseconds>(esp_timer_get_time() / 1000));
                }
                continue;
            }
            if (transport::classify_frame(verified_ack.bytes.data(),
                                          verified_ack.size) ==
                    transport::FrameClass::NodeHealthAck) {
                const auto health_ack = transport::decode_node_health_ack(
                    verified_ack.bytes.data(), verified_ack.size);
                if (health_ack && SessionRecoveryPolicy::health_ack_matches(
                        security_link.health_ack_supported(),
                        outstanding_health_sequence, *health_ack.value)) {
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                    last_completed_health_sequence = *health_ack.value;
#endif
                    outstanding_health_sequence.reset();
#if GS_HIL_CONTROL
                    g_hil_matched_health_acks.fetch_add(1U, std::memory_order_relaxed);
#endif
                    health_cadence.observe_authenticated_contact(now);
                    last_authenticated_contact_ms = now;
                }
                continue;
            }
            if (transport::classify_frame(verified_ack.bytes.data(),
                                          verified_ack.size) ==
                    transport::FrameClass::NodeActivityPolicy) {
                const auto update = transport::decode_node_activity_policy(
                    verified_ack.bytes.data(), verified_ack.size);
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                const bool health_bound = update &&
                    update.value->node_session_id == runtime.session_generation() &&
                    ((outstanding_health_sequence &&
                      *outstanding_health_sequence == update.value->health_sequence) ||
                     last_completed_health_sequence == update.value->health_sequence);
                if (health_bound && security_link.activity_policy_supported()) {
                    const auto prior = activity_episode.policy();
                    const bool new_peer_session = activity_policy_transport_session == 0 ||
                        activity_policy_transport_session != security_link.session();
                    const bool episode_open =
                        activity_episode.checkpoint().started_ms >= 0;
                    const bool changed = !prior || prior->version != update.value->policy.version ||
                        prior->night_visit_merge_seconds !=
                            update.value->policy.night_visit_merge_seconds;
                    if (activity_episode.set_policy(update.value->policy,
                                                    new_peer_session)) {
                        if (changed || (new_peer_session && episode_open) ||
                            activity_policy_checkpoint_pending) {
                            // Do not aggregate under a policy until its exact
                            // snapshot/boundary is durable. Raw fallback remains
                            // lossless while the existing bounded retry recovers.
                            activity_policy_transport_session = 0;
                            pending_activity_policy_confirmation = *update.value;
                            activity_policy_checkpoint_pending = true;
                            runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
                            if (!persist_activity_recovery()) {
                                ESP_LOGW(kTag, "Authenticated visit policy is waiting for durable recovery commit");
                            }
                        } else {
                            activity_policy_transport_session = security_link.session();
                            pending_activity_policy_confirmation = *update.value;
                            (void)acknowledge_durable_activity_policy();
                        }
                    } else if (pending_activity_policy_confirmation &&
                        (pending_activity_policy_confirmation->policy.version !=
                             update.value->policy.version ||
                         pending_activity_policy_confirmation->policy.night_visit_merge_seconds !=
                             update.value->policy.night_visit_merge_seconds)) {
                        // A newer Hub policy can be deferred by an older
                        // pending episode summary. Never confirm that older
                        // policy as the current Hub configuration.
                        pending_activity_policy_confirmation.reset();
                    }
                }
#else
                (void)update;
#endif
                continue;
            }
            const auto control_class = transport::classify_frame(
                verified_ack.bytes.data(), verified_ack.size);
            if (control_class == transport::FrameClass::HubStorageEpoch) {
                const auto epoch = transport::decode_hub_storage_epoch(
                    verified_ack.bytes.data(), verified_ack.size);
                if (!epoch || epoch.value.value() == 0) continue;
                const auto prior_epoch = runtime.recovery_metadata().retirement_epoch;
                if (!runtime.set_retirement_epoch(*epoch.value)) {
                    ESP_LOGW(kTag, "Rejected stale or invalid authenticated Hub epoch");
                    continue;
                }
                if (prior_epoch != *epoch.value) {
                    if (!persist_activity_recovery()) {
                        ESP_LOGE(kTag, "Hub epoch persistence failed; stopping owner");
                        if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                        return; }
                    }
                    acknowledged_retirement_generation = 0;
                    next_retirement_retry_ms = now;
                }
                last_authenticated_contact_ms = now;
                continue;
            }
            if (control_class == transport::FrameClass::NodeRetirementAck) {
                transport::NodeRetirementAckV1 report_ack;
                if (!transport::decode_node_retirement_ack(
                        verified_ack.bytes.data(), verified_ack.size, report_ack))
                    continue;
                const auto current = runtime.recovery_metadata();
                if (report_ack.epoch == current.retirement_epoch &&
                    report_ack.generation == prepared_retirement_generation &&
                    report_ack.generation == current.report_generation &&
                    report_ack.report_hmac == active_retirement_fragments.report_hmac) {
                    acknowledged_retirement_generation = report_ack.generation;
                    next_retirement_fragment = 0;
                    last_authenticated_contact_ms = now;
                }
                continue;
            }
            const auto decoded = transport::decode_node_ack(
                verified_ack.bytes.data(), verified_ack.size);
#else
            if (!from_qualified_hub(ack_frame.source_mac.data())) continue;
            const auto decoded = transport::decode_node_ack(
                ack_frame.bytes.data(), ack_frame.size);
#endif
            if (!decoded) {
                ESP_LOGW(kTag, "Rejected malformed ACK error=%d", static_cast<int>(decoded.error));
                continue;
            }
            const EventKey key{decoded.value->node_id, decoded.value->session_id,
                               decoded.value->sequence_number};
#if !GS_HIL_BUILD
            const auto pending_before = runtime.pending();
            const auto retained_before = runtime.persisted();
            const auto report_state_before = runtime.pending_generation();
#endif
#if !GS_HIL_BUILD
            const bool matched_pending = runtime.has_pending_key(key);
#endif
            const bool retired = runtime.acknowledge(key, decoded.value->ack_type, now);
#if !GS_HIL_BUILD
            if (matched_pending) {
                health_cadence.observe_authenticated_contact(now);
                last_authenticated_contact_ms = now;
            }
#endif
            if (retired) {
#if !GS_HIL_BUILD
                first_event_attempt_ms = -1;
                completed_event_attempts = 0;
#endif
                ack_listening.authenticated_progress(runtime.pending() == 0);
                power_policy.observe_authenticated_contact();
                runtime.set_outage_profile(false, now);
            }
#if !GS_HIL_BUILD
            if ((runtime.pending_generation() != report_state_before ||
                 runtime.pending() != pending_before ||
                 runtime.persisted() != retained_before) &&
                !persist_activity_recovery()) {
                ESP_LOGE(kTag, "Node recovery ACK retirement commit failed; deferring retryable I/O, rejecting integrity failure");
                if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                return; }
            }
            if (runtime.pending_generation() != report_state_before ||
                runtime.pending() != pending_before ||
                runtime.persisted() != retained_before)
                if (!persistence_recovery.pending()) energy.record_recovery_commit();
#endif
#if GS_GS68_NODE_OBSERVER
            const auto* observed_binding = security_link.binding();
            gs::node::target::gs68::publish_hub_ack(
                key, observed_binding == nullptr ? nullptr : observed_binding->device_id.c_str(),
                decoded.value->ack_type, true, matched_pending, retired && !persistence_recovery.pending(),
                !persistence_recovery.pending() && matched_pending && retired && decoded.value->ack_type == AckClass::Durable);
#endif
#if !GS_HIL_BUILD
            if (retired && matched_pending && decoded.value->ack_type == AckClass::Durable &&
                    persistence_recovery.pending())
                deferred_durable_ack = key;
#endif
#if GS_BAT_C8_ACK_TRACE
            if (!persistence_recovery.pending())
                c8_ack_wait_trace.note_durable_ack(key, decoded.value->ack_type,
                    true, retired, now);
#endif
#if !GS_HIL_BUILD
            if (retired && !persistence_recovery.pending())
                led_policy.trigger(LedSignal::Delivery, now);
#endif
            breadcrumb = (retired && !persistence_recovery.pending()) ? NodeBreadcrumb::EventRetired : NodeBreadcrumb::AppAck;
            GS_NODE_PROGRESS_LOG(kTag, "Application ACK session=%llu seq=%llu class=%d retired=%d",
                     static_cast<unsigned long long>(key.session_id),
                     static_cast<unsigned long long>(key.sequence),
                     static_cast<int>(decoded.value->ack_type), retired && !persistence_recovery.pending());
        }

#if !GS_HIL_BUILD
        AuthenticatedFotaAck fota_ack;
        while (xQueueReceive(g_fota_ack_queue, &fota_ack, 0) == pdTRUE) {
            // A failed transfer may have left an ACK queued before the OTA
            // worker cleared maintenance. Do not let its MAC callback be
            // mistaken for a normal NodeRuntime send after resumption.
            if (radio_restore_pending || !g_control_plane_active.load(std::memory_order_acquire) ||
                !security_link.ready() ||
                security_link.frames()->session() != fota_ack.authenticated_session ||
                fota_ack.message.type != gs::fota::secure_wire::Type::Ack) continue;
            const auto encoded = gs::fota::secure_wire::encode(fota_ack.message);
            security::SecureFrame protected_fota_ack;
            if (!encoded || !security_link.frames()->seal(
                    security::RuntimeDirection::Uplink, encoded.frame,
                    protected_fota_ack)) continue;
            if (esp_now_send(security_link.hub_mac().data(),
                             protected_fota_ack.bytes.data(),
                             protected_fota_ack.size) != ESP_OK) {
                ESP_LOGW(kTag, "Authenticated FOTA ACK send rejected");
            }
        }
#endif

        SendResult send_result;
        while (xQueueReceive(g_send_queue, &send_result, 0) == pdTRUE) {
            if (send_result.accepted_by_radio) ++mac_success_count;
            else ++mac_failure_count;
#if GS_BAT_C8_ACK_TRACE
            if (in_flight)
                c8_ack_wait_trace.note_mac_result(*in_flight,
                                                  send_result.accepted_by_radio, now);
#endif
            if (in_flight) {
                if (runtime.has_pending_key(*in_flight)) {
#if !GS_HIL_BUILD
                    ++completed_event_attempts;
#endif
                    power_policy.observe_unacknowledged_attempt();
                    if (power_policy.consecutive_unacknowledged() >= 3)
                        runtime.set_outage_profile(true, now);
                }
                runtime.transport_result(*in_flight, send_result.accepted_by_radio, now);
                breadcrumb = send_result.accepted_by_radio
                    ? NodeBreadcrumb::WaitAppAck : NodeBreadcrumb::RetryBackoff;
                GS_NODE_PROGRESS_LOG(kTag, "MAC result session=%llu seq=%llu accepted=%d",
                         static_cast<unsigned long long>(in_flight->session_id),
                         static_cast<unsigned long long>(in_flight->sequence),
                         send_result.accepted_by_radio);
                if (runtime.has_pending_key(*in_flight))
                    ack_listening.application_transport_completed(now, send_result.accepted_by_radio);
                else ack_listening.transport_completed(now);
                in_flight.reset();
#if !GS_HIL_BUILD
            } else if (retirement_fragment_in_flight) {
                retirement_fragment_in_flight = false;
                ack_listening.transport_completed(now);
                if (send_result.accepted_by_radio) {
                    ++next_retirement_fragment;
                    if (next_retirement_fragment >= active_retirement_fragments.count)
                        next_retirement_retry_ms = now + 5000;
                } else {
                    next_retirement_fragment = 0;
                    next_retirement_retry_ms = now + 1000;
                }
#endif
            } else if (health_in_flight) {
                if (send_result.accepted_by_radio && !persistence_recovery.pending() &&
                    g_ota_sensing_ready.load(std::memory_order_acquire)) {
                    g_ota_post_sensing_radio_confirmed.store(true,
                                                             std::memory_order_release);
                    if (ota_pending_verify)
                        health_cadence.observe_health_attempt(now);
                }
                health_in_flight = false;
                ack_listening.transport_completed(now);
            }
        }
        if (in_flight && now - sent_at_ms >= kSendCallbackTimeoutMs) {
            if (runtime.has_pending_key(*in_flight)) {
#if !GS_HIL_BUILD
                ++completed_event_attempts;
#endif
                power_policy.observe_unacknowledged_attempt();
                if (power_policy.consecutive_unacknowledged() >= 3)
                    runtime.set_outage_profile(true, now);
            }
            runtime.transport_result(*in_flight, false, now);
#if GS_BAT_C8_ACK_TRACE
            c8_ack_wait_trace.note_mac_result(*in_flight, false, now);
#endif
            ESP_LOGW(kTag, "MAC callback timeout session=%llu seq=%llu",
                     static_cast<unsigned long long>(in_flight->session_id),
                     static_cast<unsigned long long>(in_flight->sequence));
            in_flight.reset();
            ack_listening.application_transport_completed(now, false);
            ++mac_failure_count;
            breadcrumb = NodeBreadcrumb::RetryBackoff;
            last_error = NodeHealthError::MacCallbackTimeout;
#if !GS_HIL_BUILD
        } else if (retirement_fragment_in_flight &&
                   now - sent_at_ms >= kSendCallbackTimeoutMs) {
            retirement_fragment_in_flight = false;
            ack_listening.transport_completed(now);
            next_retirement_fragment = 0;
            next_retirement_retry_ms = now + 1000;
            ++mac_failure_count;
#endif
        } else if (health_in_flight && now - sent_at_ms >= kSendCallbackTimeoutMs) {
            health_in_flight = false;
            ack_listening.transport_completed(now);
            ++mac_failure_count;
            last_error = NodeHealthError::MacCallbackTimeout;
        }

#if !GS_HIL_BUILD
        if (runtime.pending() == 0) {
            first_event_attempt_ms = -1;
            completed_event_attempts = 0;
        }
        const bool idle_contact_expired = !persistence_recovery.pending() && security_link.ready() &&
            SessionRecoveryPolicy::idle_expired(
                security_link.health_ack_supported(), now,
                last_authenticated_contact_ms);
        const bool active_contact_expired = !persistence_recovery.pending() && security_link.ready() &&
            SessionRecoveryPolicy::active_expired(now, first_event_attempt_ms,
                completed_event_attempts, last_authenticated_contact_ms);
        if (idle_contact_expired || active_contact_expired) {
            ESP_LOGW(kTag, "Authenticated Hub contact expired; rejoining reason=%s session=%llu attempts=%u health_ack=%d",
                     active_contact_expired ? "pending_event" : "idle_health",
                     static_cast<unsigned long long>(security_link.session()),
                     completed_event_attempts, security_link.health_ack_supported());
            if (in_flight) {
                runtime.transport_result(*in_flight, false, now);
                in_flight.reset();
            }
            health_in_flight = false;
            outstanding_health_sequence.reset();
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
            last_completed_health_sequence = 0;
#endif
            const auto candidate = allocate_nvs_session_id();
            channel_discovery.begin_rejoin();
            if (!candidate || !security_link.start_rejoin(*candidate)) {
                ESP_LOGE(kTag, "Session recovery allocation failed closed");
                vTaskDelete(nullptr);
                return;
            }
            g_session_id = *candidate;
            g_security_phase.store(true, std::memory_order_release);
#if GS_BAT_C8_ACK_TRACE
            c8_ack_wait_trace.note_session_replaced(now);
#endif
            ack_listening.session_replaced();
            xQueueReset(g_ack_queue);
            xQueueReset(g_send_queue);
            rejoin_outbound = security_link.initial_message();
            if (rejoin_outbound) (void)send_rejoin(*rejoin_outbound);
            rejoin_candidate_started_ms = now;
            rejoin_final_started_ms = -1;
            rejoin_final_transmissions = 0;
            rejoin_retry_stage = 0;
            rejoin_no_challenge_window_ms = kInitialAmbiguityWindowMs;
            rejoin_next_attempt_ms = now +
                rejoin_retry_delay(rejoin_retry_stage++, security_link.session());
            first_event_attempt_ms = -1;
            completed_event_attempts = 0;
        }
#endif

        const bool maintenance = g_control_plane_active.load(std::memory_order_acquire);
#if !GS_HIL_BUILD
        activity_episode.poll(now, runtime.outage_profile());
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
#endif
#if GS_HIL_CONTROL
        g_hil_episode_deadline_ms.store(activity_episode.next_deadline_ms(),
                                   std::memory_order_release);
        g_hil_summary_pending.store(activity_episode.pending().has_value(),
                                    std::memory_order_release);
#endif
#endif
        if (maintenance != previous_maintenance) {
            breadcrumb = maintenance ? NodeBreadcrumb::FotaPause : NodeBreadcrumb::FotaResume;
            previous_maintenance = maintenance;
        }
        const bool raw_pir = gpio_get_level(static_cast<gpio_num_t>(kPirGpio)) != 0;
#if GS_BAT_C8_PHYSICAL_WAKE
        c8_physical_sleep_trace.observe_gpio_level(raw_pir, now);
#endif
        if (!raw_initialized) {
            previous_raw_pir = raw_pir;
            raw_initialized = true;
            pir_low_since_ms = raw_pir ? -1 : now;
        } else if (raw_pir != previous_raw_pir) {
            previous_raw_pir = raw_pir;
            pir_low_since_ms = raw_pir ? -1 : now;
            ++raw_pir_edges;
            breadcrumb = NodeBreadcrumb::PirRaw;
#if GS_BAT_C8_PHYSICAL_WAKE
            if (!raw_pir) c8_physical_trace_report_pending = true;
#endif
        }
        auto sensed = pir.sample(raw_pir, now);
        // Noise/stuck-HIGH diagnostics alone are not a qualified sensor fault.
        // Admission loss breaks absence coverage even if GPIO sensing continues.
        if (sensing_evidence.configured())
            sensing_evidence.sample(now, (!maintenance && !persistence_recovery.pending()), false, runtime.gap_marker_required());
#if GS_HIL_CONTROL && !GS_HIL_BUILD
        // Diagnostic timestamp at the sensing boundary, not at the later
        // log write, durable ACK, or portal stage update.
        const bool physical_motion_sampled = sensed && *sensed == EventKind::Motion;
        Milliseconds motion_accepted_ms = physical_motion_sampled ? monotonic_ms() : 0;
#endif
        if (pir_noise.observe(raw_pir, sensed.has_value(), now)) {
            const auto& noise = pir_noise.snapshot();
            ESP_LOGW(kTag, "PIR diagnostic rapid_edges=%u noisy_windows=%u stuck_high=%d",
                     static_cast<unsigned>(noise.rapid_edges),
                     static_cast<unsigned>(noise.noisy_windows), noise.stuck_high);
#if !GS_HIL_BUILD
            led_policy.trigger(LedSignal::Fault, now);
#endif
        }
#if GS_HIL_CONTROL
        auto pending = g_hil_motion_pending.load(std::memory_order_acquire);
        while (pending != 0U &&
               !g_hil_motion_pending.compare_exchange_weak(
                   pending, pending - 1U, std::memory_order_acq_rel)) {}
        if (pending != 0U) {
#if !GS_HIL_BUILD
            // Recheck in the owner at consumption. The earlier status
            // snapshot is advisory and can become stale.
            const bool eligible = security_link.ready() &&
                !g_security_phase.load(std::memory_order_acquire) &&
                !radio_restore_pending && (!maintenance && !persistence_recovery.pending()) && runtime.can_admit_motion();
#else
            const bool eligible = (!maintenance && !persistence_recovery.pending());
#endif
            if (eligible) {
                sensed = EventKind::Motion;
#if !GS_HIL_BUILD
                if (!physical_motion_sampled) motion_accepted_ms = monotonic_ms();
#endif
                ESP_LOGI(kTag, "HIL_MOTION outcome=consumed");
            } else {
                pending = 0;
                ESP_LOGI(kTag, "HIL_MOTION outcome=rejected");
            }
        }
#endif
        if (sensed) {
            ++accepted_pir;
            breadcrumb = NodeBreadcrumb::PirAccepted;
            // Legacy raw HIL retains its qualified-PIR indicator. Production
            // indicates application delivery, not sensing alone.
#if GS_HIL_BUILD
            (void)gpio_set_level(static_cast<gpio_num_t>(kLedGpio),
                                 kLedActiveLow ? 0 : 1);
            led_off_at_ms = now + 200;
#endif
            if ((!maintenance && !persistence_recovery.pending())) {
#if !GS_HIL_BUILD
                const auto& motion_room = security_link.binding()->room;
                const gs::activity::ActivityObservation observation{
                    security_link.binding()->logical_id, motion_room,
                    gs::activity::ObservationKind::QualifiedMotion,
                    gs::activity::ObservationMode::QualifiedRaw,
                    now, now, std::nullopt, CoverageState::Unknown};
                bool standalone_policy_fallback = false;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                standalone_policy_fallback = activity_policy_transport_session == 0 ||
                    activity_policy_transport_session != security_link.session();
#endif
                auto episode_disposition = *sensed == EventKind::Motion
                    ? activity_episode.observe(observation, runtime.outage_profile(),
                                               standalone_policy_fallback)
                    : gs::activity::ObservationDisposition::RejectedObservationKind;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
#endif
                if (*sensed == EventKind::Motion &&
                    episode_disposition != gs::activity::ObservationDisposition::FirstEventRequired &&
                    episode_disposition != gs::activity::ObservationDisposition::RepeatAggregated) {
                    ESP_LOGW(kTag, "Activity observation bypassed aggregation disposition=%u; preserving standalone event",
                             static_cast<unsigned>(episode_disposition));
                }
                if (*sensed == EventKind::Motion &&
                    episode_disposition ==
                        gs::activity::ObservationDisposition::RepeatAggregated) {
#if GS_HIL_CONTROL
                    const auto omitted_before_repeat = activity_episode.omitted();
#endif
#if GS_HIL_CONTROL
                    if (pending != 0U) {
                        if (hil_repeat_ms) {
                            ESP_LOGI(kTag, "HIL_MOTION_SUMMARY correlation=ambiguous");
                            hil_repeat_ms.reset();
                        } else {
                            hil_repeat_ms = now;
                            hil_repeat_omitted = omitted_before_repeat;
                        }
                        ESP_LOGI(kTag, "HIL_MOTION outcome=aggregated stimulus_ms=%lld",
                                 static_cast<long long>(now));
                    }
#endif
                    breadcrumb = NodeBreadcrumb::PirAccepted;
                } else {
#endif
                breadcrumb = NodeBreadcrumb::EventRecordEnter;
                const auto store_full_before = runtime.stats().store_full;
#if !GS_HIL_BUILD
                const bool gap_was_required = runtime.gap_marker_required();
#endif
                std::optional<ActivityEpisodeBinding> motion_binding;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                if (*sensed == EventKind::Motion && activity_episode.policy() &&
                    activity_policy_transport_session != 0 &&
                    activity_policy_transport_session == security_link.session())
                    motion_binding = ActivityEpisodeBinding{
                        runtime.session_generation(), 0, activity_episode.policy()};
#endif
                const auto key = runtime.record(*sensed,
#if !GS_HIL_BUILD
                                                security_link.binding()->room,
#else
                                                kLocation,
#endif
                                                now, 0,
                                                24U * 60U * 60U, 0, false,
                                                SensorType::Pir, 0, std::nullopt, true,
                                                motion_binding);
                if (key) {
#if !GS_HIL_BUILD
                    if (*sensed == EventKind::Motion) {
                        if (episode_disposition ==
                                gs::activity::ObservationDisposition::FirstEventRequired &&
                            !(GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                                ? activity_episode.confirm_first_after_durable_admission(
                                    observation, runtime.outage_profile(), *key,
                                    motion_binding ? motion_binding->policy
                                                   : activity_episode.policy())
                                : activity_episode.confirm_first_after_durable_admission(
                                      observation, runtime.outage_profile()))) {
                            ESP_LOGE(kTag, "Durable motion did not match pending portable episode input");
                            vTaskDelete(nullptr);
                            return;
                        }
                    }
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                    runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
#endif
                    // Commit the event, its retry identity, and the latest
                    // bounded episode checkpoint before any ESP-NOW send.
                    if (!persist_activity_recovery()) {
                        ESP_LOGE(kTag, "Node recovery event commit failed; deferring retryable I/O, rejecting integrity failure");
                        if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                        return; }
                    }
                    if (persistence_recovery.pending()) deferred_admission_diagnostic = *key;
                    if (!persistence_recovery.pending()) energy.record_recovery_commit();
#if GS_GS68_NODE_OBSERVER
                    if (!persistence_recovery.pending()) gs::node::target::gs68::publish_event_admitted(
                        *key, security_link.binding()->device_id.c_str());
#endif
#endif
#if GS_HIL_CONTROL
#if !GS_HIL_BUILD
                    // Report only a successfully persisted standalone motion.
                    // Do not claim a real PIR origin when both sources were
                    // consumed in the same owner iteration. No wire change.
                    if (!persistence_recovery.pending() && *sensed == EventKind::Motion) {
                        const char* origin = pending != 0U
                            ? (physical_motion_sampled ? "AMBIGUOUS" : "HIL_INJECTED")
                            : "PHYSICAL_PIR";
                        ESP_LOGI(kTag, "GS117_DEV_MOTION_ACCEPTED boot_id=%08x physical_device_id=%s logical_node_id=%s origin_session_id=%llu event_sequence=%llu source=%s accepted_ms=%lld",
                                 static_cast<unsigned>(g_hil_diagnostic_boot_id.load(std::memory_order_acquire)),
                                 security_link.binding()->device_id.c_str(), key->source_id.c_str(),
                                 static_cast<unsigned long long>(key->session_id),
                                 static_cast<unsigned long long>(key->sequence), origin,
                                 static_cast<long long>(motion_accepted_ms));
                    }
#endif
                    if (!persistence_recovery.pending() && pending != 0U)
                        ESP_LOGI(kTag, "HIL_MOTION outcome=standalone session=%llu seq=%llu",
                                 static_cast<unsigned long long>(key->session_id),
                                 static_cast<unsigned long long>(key->sequence));
#endif
                    if (!persistence_recovery.pending()) breadcrumb = NodeBreadcrumb::EventRecordOk;
                    if (!persistence_recovery.pending()) GS_NODE_PROGRESS_LOG(kTag, "PIR -> NodeRuntime session=%llu seq=%llu",
                             static_cast<unsigned long long>(key->session_id),
                             static_cast<unsigned long long>(key->sequence));
                } else {
#if GS_HIL_CONTROL
                    if (pending != 0U) ESP_LOGI(kTag, "HIL_MOTION outcome=rejected");
#endif
                    ++rejected_pir;
                    const bool store_full = runtime.stats().store_full != store_full_before;
                    breadcrumb = store_full ? NodeBreadcrumb::StoreFull
                                            : NodeBreadcrumb::EventRecordRejected;
                    last_error = store_full ? NodeHealthError::StoreFull
                                            : NodeHealthError::TxQueueFull;
#if !GS_HIL_BUILD
                    if (!gap_was_required && runtime.gap_marker_required() &&
                        !persist_activity_recovery()) {
                        ESP_LOGE(kTag, "Node recovery gap commit failed; deferring retryable I/O, rejecting integrity failure");
                        if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                        return; }
                    }
                    if (!gap_was_required && runtime.gap_marker_required())
                        if (!persistence_recovery.pending()) energy.record_recovery_commit();
#endif
                }
#if !GS_HIL_BUILD
                }
#endif
            } else {
                ++rejected_pir;
            }
        }
#if !GS_HIL_BUILD
        // Attempt durable admission for every closed summary, including in
        // the default v3 outage path. V3 still couples retained rows to TX,
        // so a full window refuses the summary and persists its existing gap
        // marker; suppressing the attempt would leave that known refusal only
        // in volatile ActivityEpisode state. The v4 journal can additionally
        // retain it behind a full TX window, but does not change this owner.
        bool policy_summary_ready = true;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        if (activity_episode.pending() && activity_episode.pending()->policy)
            policy_summary_ready = activity_policy_transport_session != 0 &&
                activity_policy_transport_session == security_link.session();
#endif
        if ((!maintenance && !persistence_recovery.pending()) && now >= next_summary_attempt_ms &&
            activity_episode.pending() && policy_summary_ready) {
            const auto summary = *activity_episode.pending();
            const bool gap_before_summary = runtime.gap_marker_required();
            bool versioned_wire_ready = false;
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
            versioned_wire_ready = activity_policy_transport_session != 0 &&
                activity_policy_transport_session == security_link.session();
#endif
            const std::optional<ActivityEpisodeBinding> summary_binding =
                // The authenticated current-session policy response also
                // establishes schema-4 support. A legacy Hub continues to
                // receive only legacy-compatible unbound summaries.
                summary.source_generation != 0 && versioned_wire_ready
                    ? std::optional<ActivityEpisodeBinding>{ActivityEpisodeBinding{
                          summary.source_generation, summary.first_motion_sequence,
                          summary.policy}}
                    : std::nullopt;
            const bool current_source_time =
                summary.source_generation == runtime.session_generation();
            const auto key = runtime.record(EventKind::MotionSummary, summary.room,
                current_source_time ? summary.aggregate.last_ms : 0, 0,
                24U * 60U * 60U, 0, false,
                SensorType::Pir, 0, summary.aggregate,
                current_source_time, summary_binding);
            if (key) {
                activity_episode.summary_committed();
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
#endif
                if (!persist_activity_recovery()) {
                    ESP_LOGE(kTag, "Node recovery summary commit failed; deferring retryable I/O, rejecting integrity failure");
                    if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                    return; }
                }
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                pending_activity_checkpoint_persisted = false;
#endif
                if (persistence_recovery.pending()) deferred_admission_diagnostic = *key;
                if (!persistence_recovery.pending()) energy.record_recovery_commit();
#if GS_GS68_NODE_OBSERVER
                if (!persistence_recovery.pending()) gs::node::target::gs68::publish_event_admitted(
                    *key, security_link.binding()->device_id.c_str());
#endif
#if GS_HIL_CONTROL
                if (!persistence_recovery.pending() && hil_repeat_ms && summary.aggregate.first_ms <= *hil_repeat_ms &&
                    summary.aggregate.last_ms >= *hil_repeat_ms) {
                    if (activity_episode.omitted() == hil_repeat_omitted)
                        ESP_LOGI(kTag, "HIL_MOTION_SUMMARY stimulus_ms=%lld session=%llu seq=%llu",
                                 static_cast<long long>(*hil_repeat_ms),
                                 static_cast<unsigned long long>(key->session_id),
                                 static_cast<unsigned long long>(key->sequence));
                    hil_repeat_ms.reset();
                }
#endif
                if (!persistence_recovery.pending()) ESP_LOGD(kTag, "Motion summary committed count=%u coalesced=%llu omitted=%llu",
                         static_cast<unsigned>(summary.aggregate.additional_count),
                         static_cast<unsigned long long>(activity_episode.coalesced()),
                         static_cast<unsigned long long>(activity_episode.omitted()));
            } else {
#if GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
                runtime.set_activity_episode_checkpoint(activity_episode.checkpoint());
                const bool checkpoint_commit_needed =
                    !pending_activity_checkpoint_persisted ||
                    (!gap_before_summary && runtime.gap_marker_required());
                if (checkpoint_commit_needed) {
                    if (!persist_activity_recovery()) {
                        ESP_LOGE(kTag,"Node recovery summary checkpoint commit failed; deferring retryable I/O, rejecting integrity failure");
                        if (!persistence_recovery.pending()) { vTaskDelete(nullptr); return; }
                    }
                    pending_activity_checkpoint_persisted = true;
                    if (!persistence_recovery.pending()) energy.record_recovery_commit();
                }
#else
                if (!gap_before_summary && runtime.gap_marker_required() &&
                    !persist_activity_recovery()) {
                    ESP_LOGE(kTag,"Node recovery summary gap commit failed; deferring retryable I/O, rejecting integrity failure");
                    if (!persistence_recovery.pending()) { vTaskDelete(nullptr); return; }
                }
#endif
                next_summary_attempt_ms = now + 60000;
            }
        }
#endif
#if GS_HIL_BUILD
        if (led_off_at_ms != 0 && now >= led_off_at_ms) {
            (void)gpio_set_level(static_cast<gpio_num_t>(kLedGpio), kLedActiveLow ? 1 : 0);
            led_off_at_ms = 0;
        }
#else
        const bool led_on = led_policy.on(now);
        if (led_on != led_was_on) {
            (void)gpio_set_level(static_cast<gpio_num_t>(kLedGpio),
                                 kLedActiveLow ? !led_on : led_on);
            led_was_on = led_on;
        }
#endif

        const bool boot_health_probe = ota_pending_verify &&
            !g_ota_post_sensing_radio_confirmed.load(std::memory_order_acquire);
        const auto application_deadline = runtime.next_retry_deadline();
        const bool application_due = application_deadline && *application_deadline <= now;
#if GS_HIL_BUILD
        // Preserve Phase-1 raw HIL's periodic health evidence during outages.
        const bool suppress_for_pending = false;
        const bool suppress_for_outage = false;
#else
        // With negotiated health ACKs, use the existing cadence in gaps
        // between application attempts to check authenticated reachability.
        const bool suppress_stalled_health =
            !security_link.health_ack_supported() && !boot_health_probe;
        const bool suppress_for_pending = runtime.pending() != 0 && suppress_stalled_health;
        const bool suppress_for_outage = runtime.outage_profile() && suppress_stalled_health;
#endif
#if GS_BAT_C8_PHYSICAL_WAKE
#if GS_BAT_C8_ACK_TRACE
        // ACK diagnostics ride only on the already-scheduled health cadence.
        // They never make health due or alter a sleep decision.
        const bool c8_ack_trace_report_due = c8_ack_wait_trace.report_ready();
        const bool c8_physical_trace_due = false;
#else
        const bool c8_physical_trace_due = c8_physical_trace_report_pending &&
            runtime.pending() == 0 && !runtime.outage_profile() && (!maintenance && !persistence_recovery.pending());
#endif
#endif
        if (!in_flight && !health_in_flight && (!maintenance && !persistence_recovery.pending()) && !application_due &&
#if !GS_HIL_BUILD
            security_link.ready() && !radio_restore_pending &&
            !retirement_fragment_in_flight &&
            !g_security_phase.load(std::memory_order_acquire) &&
#endif
            (health_cadence.due(now, application_due,
                                suppress_for_pending, suppress_for_outage,
                                maintenance)
#if GS_BAT_C8_PHYSICAL_WAKE
             || c8_physical_trace_due
#endif
#if GS_HIL_CONTROL && !GS_BAT_C8_PHYSICAL_WAKE
             || g_hil_force_health.load(std::memory_order_acquire)
#endif
            )) {
#if GS_HIL_CONTROL && !GS_BAT_C8_PHYSICAL_WAKE
            g_hil_force_health.store(false, std::memory_order_release);
#endif
            const auto& stats = runtime.stats();
            const auto& radio_stats = runtime.radio_stats();
            const auto oldest = runtime.oldest_pending_key();
            NodeHealthSnapshot health;
#if GS_BAT_C8_PHYSICAL_WAKE
            health.schema = NodeHealthSnapshot::c8_physical_trace_schema_version;
#endif
#if GS_BAT_C8_ACK_TRACE
            if (c8_ack_trace_report_due)
                health.schema = NodeHealthSnapshot::c8_ack_wait_trace_schema_version;
#endif
#if !GS_HIL_BUILD
            health.node_id = security_link.binding()->logical_id;
#else
            health.node_id = kNodeId;
#endif
            health.session_id = g_session_id;
            health.health_sequence = health_sequence++;
            health.uptime_ms = static_cast<std::uint64_t>(now);
            health.reset_reason = reset_reason;
            health.raw_pir_level = raw_pir;
            health.raw_pir_edges = raw_pir_edges;
            health.accepted_pir = accepted_pir;
            health.rejected_pir = rejected_pir;
            health.store_full = stats.store_full;
            health.dropped_motion = stats.dropped_motion;
            health.priority_rejected = stats.priority_rejected;
            health.sensing_liveness = sensing_liveness;
            health.runtime_liveness = runtime_liveness;
            health.last_breadcrumb = breadcrumb;
            health.retained_count = static_cast<std::uint16_t>(runtime.persisted());
            health.oldest_sequence = oldest ? oldest->sequence : 0U;
            health.radio_in_flight = false;
            health.tx_attempts = send_attempts;
            health.mac_success = mac_success_count;
            health.mac_failure = mac_failure_count;
            health.durable_acks = stats.durable_acks;
            health.volatile_acks = stats.volatile_acks;
            health.retries = radio_stats.retries;
            health.periodic_backoff_entries = radio_stats.periodic_backoff_entries;
            health.last_error = runtime.gap_marker_required() && last_error == NodeHealthError::None
                ? NodeHealthError::StoreFull : last_error;
            health.free_heap = esp_get_free_heap_size();
            health.minimum_free_heap = esp_get_minimum_free_heap_size();
            health.maintenance_active = maintenance;
            health.light_sleep_entry_count = sleep_telemetry.light_sleep_entry_count;
            health.timer_wake_count = sleep_telemetry.timer_wake_count;
            health.gpio_wake_count = sleep_telemetry.gpio_wake_count;
            health.other_wake_count = sleep_telemetry.other_wake_count;
            health.last_wake_cause =
                static_cast<NodeHealthSnapshot::SleepWakeCause>(
                    sleep_telemetry.last_wake_cause);
            health.last_sleep_requested_ms = sleep_telemetry.last_sleep_requested_ms;
            health.last_sleep_elapsed_ms = sleep_telemetry.last_sleep_elapsed_ms;
#if GS_BAT_C8_PHYSICAL_WAKE
#if GS_BAT_C8_ACK_TRACE
            if (c8_ack_trace_report_due)
                health.c8_ack_wait_trace = c8_ack_wait_trace.snapshot();
            else
                health.c8_physical_sleep_trace = c8_physical_sleep_trace.snapshot(now);
#else
            health.c8_physical_sleep_trace = c8_physical_sleep_trace.snapshot(now);
#endif
#endif
            ESP_LOGI(kTag,
                     "Power counters awake_ms=%llu loops=%llu pir=%llu app_tx=%llu "
                     "mac_attempt=%llu retry=%llu health=%llu rejoin=%llu "
                     "recovery_commit=%llu queue_hwm=%u unexpected_reset=%llu",
                     static_cast<unsigned long long>(energy.awake_ms),
                     static_cast<unsigned long long>(energy.sensing_loops),
                     static_cast<unsigned long long>(energy.qualified_pir),
                     static_cast<unsigned long long>(energy.application_tx_attempts),
                     static_cast<unsigned long long>(energy.mac_send_attempts),
                     static_cast<unsigned long long>(energy.radio_retries),
                     static_cast<unsigned long long>(energy.heartbeat_count),
                     static_cast<unsigned long long>(energy.authenticated_rejoins),
                     static_cast<unsigned long long>(energy.recovery_nvs_commits),
                     static_cast<unsigned>(energy.queue_high_water),
                     static_cast<unsigned long long>(energy.unexpected_resets));
            if (sensing_evidence.configured())
                sensing_evidence.sample(now, (!maintenance && !persistence_recovery.pending()), false, runtime.gap_marker_required());
            if (sensing_evidence.configured() && (health.health_sequence % 2U) == 0U &&
                !health.c8_physical_sleep_trace && !health.c8_ack_wait_trace) {
                auto report = sensing_evidence.report();
                if (report.state == SensingState::Covered) {
                    const auto confirmation = runtime.source_occurrence(
                        static_cast<Milliseconds>(report.confirmed_ms));
                    const auto expiry = runtime.source_occurrence(
                        static_cast<Milliseconds>(report.valid_until_ms));
                    if (confirmation && expiry &&
                        confirmation->occurred_at <= std::numeric_limits<EpochSeconds>::max() - confirmation->uncertainty_s &&
                        expiry->occurred_at > expiry->uncertainty_s &&
                        expiry->occurred_at - expiry->uncertainty_s >=
                            confirmation->occurred_at + confirmation->uncertainty_s) {
                        report.confirmed_at = confirmation->occurred_at + confirmation->uncertainty_s;
                        report.valid_until = expiry->occurred_at - expiry->uncertainty_s;
                    }
                }
                health.schema = NodeHealthSnapshot::sensing_evidence_schema_version;
                health.uptime_ms = report.confirmed_ms;
                health.sensing_evidence = report;
            }
            const auto encoded = transport::encode_node_health(health);
#if GS_BAT_C8_PHYSICAL_WAKE
            if (c8_physical_trace_due
#if GS_BAT_C8_ACK_TRACE
                || c8_ack_trace_report_due
#endif
                ) c8_physical_trace_report_pending = false;
#endif
            health_cadence.observe_health_attempt(now,
                boot_health_probe ? 60000 : -1);
            if (encoded) {
#if !GS_HIL_BUILD
                security::SecureFrame protected_health;
                if (!security_link.frames()->seal(security::RuntimeDirection::Uplink,
                                                  encoded.frame, protected_health)) {
                    last_error = NodeHealthError::EncodeFailed;
                    continue;
                }
                ++send_attempts;
                const esp_err_t sent = esp_now_send(security_link.hub_mac().data(),
                                                    protected_health.bytes.data(),
                                                    protected_health.size);
#else
                ++send_attempts;
                const esp_err_t sent = esp_now_send(kQualifiedHubMac.data(),
                                                    encoded.frame.bytes.data(),
                                                    encoded.frame.size);
#endif
                energy.record_mac_attempt(false, sent == ESP_OK);
                if (sent == ESP_OK) {
                    ++energy.heartbeat_count;
                    health_in_flight = true;
                    sent_at_ms = now;
#if !GS_HIL_BUILD
                    if (security_link.health_ack_supported())
                        outstanding_health_sequence = health.health_sequence;
                    runtime.begin_authenticated_time_session(security_link.session());
                    runtime.begin_health_time_exchange(health.health_sequence, now);
                    time_request_sent_ms = now;
#endif
                }
            }
        }

#if !GS_HIL_BUILD
        if (security_link.ready() && !radio_restore_pending &&
            !g_security_phase.load(std::memory_order_acquire) &&
            !in_flight && !health_in_flight &&
            !retirement_fragment_in_flight && (!maintenance && !persistence_recovery.pending()) &&
            runtime.retirement_population() <= 32 &&
            !g_control_plane_active.load(std::memory_order_acquire)) {
            const auto recovery = runtime.recovery_snapshot();
            if (recovery.retirement_epoch != 0 &&
                recovery.report_generation != prepared_retirement_generation) {
                transport::NodeRetirementReportV1 report;
                transport::RetirementFragmentSet fragments;
                if (transport::make_retirement_report(recovery, report) &&
                    security_link.fragment_retirement_report(report, fragments)) {
                    active_retirement_report = report;
                    active_retirement_fragments = fragments;
                    prepared_retirement_generation = report.generation;
                    acknowledged_retirement_generation = 0;
                    next_retirement_fragment = 0;
                    next_retirement_retry_ms = now;
                } else {
                    ESP_LOGE(kTag, "Unable to build bounded Node retirement report");
                }
            }
            if (security_link.session() != retirement_transport_session) {
                retirement_transport_session = security_link.session();
                acknowledged_retirement_generation = 0;
                next_retirement_fragment = 0;
                next_retirement_retry_ms = now;
            }
            if (prepared_retirement_generation != 0 &&
                acknowledged_retirement_generation != prepared_retirement_generation) {
                if (next_retirement_fragment >= active_retirement_fragments.count) {
                    if (now >= next_retirement_retry_ms) {
                        next_retirement_fragment = 0;
                        next_retirement_retry_ms = now;
                    }
                }
                if (next_retirement_fragment < active_retirement_fragments.count &&
                    now >= next_retirement_retry_ms) {
                    security::SecureFrame protected_fragment;
                    const auto& fragment = active_retirement_fragments.frames[
                        next_retirement_fragment];
                    if (security_link.frames()->seal(security::RuntimeDirection::Uplink,
                                                     fragment, protected_fragment)) {
                        const auto sent = esp_now_send(security_link.hub_mac().data(),
                            protected_fragment.bytes.data(), protected_fragment.size);
                        if (sent == ESP_OK) {
                            retirement_fragment_in_flight = true;
                            sent_at_ms = now;
                        } else {
                            next_retirement_fragment = 0;
                            next_retirement_retry_ms = now + 1000;
                        }
                    } else {
                        next_retirement_fragment = 0;
                        next_retirement_retry_ms = now + 1000;
                    }
                }
            }
        }

#endif
        if (!in_flight && !health_in_flight && (!maintenance && !persistence_recovery.pending())
#if !GS_HIL_BUILD
            && !retirement_fragment_in_flight && security_link.ready() && !radio_restore_pending &&
            !g_security_phase.load(std::memory_order_acquire)
#endif
            ) {
            auto message = runtime.next_message(now);
            if (message) {
                breadcrumb = NodeBreadcrumb::TxPrepare;
                const EventKey key{message->node_id, message->session_id,
                                   message->sequence_number};
                // Existing optional power carrier; no new health or event wire schema.
                if (now >= health_cadence.next_due_ms()) message->power = energy.telemetry();
                auto encoded = transport::encode_node_message(*message);
                if (!encoded && message->power) {
                    // Optional diagnostics must never block a critical/large event.
                    message->power.reset();
                    encoded = transport::encode_node_message(*message);
                }
                if (!encoded) {
                    ESP_LOGE(kTag, "NodeMessage encode failed error=%d", static_cast<int>(encoded.error));
                    runtime.transport_result(key, false, now);
                    last_error = NodeHealthError::EncodeFailed;
                    breadcrumb = NodeBreadcrumb::RetryBackoff;
                } else {
#if !GS_HIL_BUILD
                    security::SecureFrame protected_message;
                    if (!security_link.frames()->seal(security::RuntimeDirection::Uplink,
                                                      encoded.frame, protected_message)) {
                        runtime.transport_result(key, false, now);
                        if (first_event_attempt_ms < 0) first_event_attempt_ms = now;
                        ++completed_event_attempts;
                        last_error = NodeHealthError::EncodeFailed;
                        breadcrumb = NodeBreadcrumb::RetryBackoff;
                        ESP_LOGW(kTag, "NodeMessage sealing failed session=%llu seq=%llu",
                                 static_cast<unsigned long long>(key.session_id),
                                 static_cast<unsigned long long>(key.sequence));
                    } else {
                        ++send_attempts;
#if GS_GS68_NODE_OBSERVER
                        gs::node::target::gs68::publish_transmission_attempt(
                            key, security_link.binding()->device_id.c_str());
#endif
                        if (first_event_attempt_ms < 0) first_event_attempt_ms = now;
                        const esp_err_t sent = esp_now_send(security_link.hub_mac().data(),
                                                            protected_message.bytes.data(),
                                                            protected_message.size);
#else
                        ++send_attempts;
                        const esp_err_t sent = esp_now_send(kQualifiedHubMac.data(),
                                                            encoded.frame.bytes.data(),
                                                            encoded.frame.size);
#endif
                        energy.record_mac_attempt(true, sent == ESP_OK);
                        if (sent == ESP_OK) {
                            in_flight = key;
                            sent_at_ms = now;
                            breadcrumb = NodeBreadcrumb::WaitMac;
                            GS_NODE_PROGRESS_LOG(kTag, "NodeMessage sent session=%llu seq=%llu bytes=%u",
                                     static_cast<unsigned long long>(key.session_id),
                                     static_cast<unsigned long long>(key.sequence),
                                     static_cast<unsigned>(encoded.frame.size));
                        } else {
                            runtime.transport_result(key, false, now);
#if GS_BAT_C8_ACK_TRACE
                            c8_ack_wait_trace.note_mac_result(key, false, now);
#endif
#if !GS_HIL_BUILD
                            ++completed_event_attempts;
#endif
                            ack_listening.application_transport_completed(now, false);
                            last_error = NodeHealthError::SendRejected;
                            breadcrumb = NodeBreadcrumb::RetryBackoff;
                            ESP_LOGW(kTag, "esp_now_send failed error=%s", esp_err_to_name(sent));
                        }
#if !GS_HIL_BUILD
                    }
#endif
                }
            }
        }

#if GS_HIL_CONTROL
        g_hil_event_results.store(runtime.radio_stats().transport_results, std::memory_order_relaxed);
        g_hil_event_retries.store(runtime.radio_stats().retries, std::memory_order_relaxed);
        if (!persistence_recovery.pending())
            g_hil_durable_acks.store(runtime.stats().durable_acks, std::memory_order_relaxed);
#if !GS_HIL_BUILD
        g_hil_last_hub_contact_ms.store(last_authenticated_contact_ms, std::memory_order_relaxed);
#endif
        auto motion_blocks = runtime.motion_admission_blocks();
#if !GS_HIL_BUILD
        if (!security_link.ready()) motion_blocks |= NodeRuntime::AuthenticationNotReady;
        if (g_security_phase.load(std::memory_order_acquire)) motion_blocks |= NodeRuntime::SecurityPhaseActive;
        if (radio_restore_pending) motion_blocks |= NodeRuntime::RadioRestorePending;
        if (maintenance) motion_blocks |= NodeRuntime::MaintenanceActive;
        // Candidate diagnostic bit: unavailable durable storage, independent
        // of authenticated radio readiness and FOTA maintenance.
        if (persistence_recovery.pending() || !recovery_loaded) motion_blocks |= 1U << 8;
#else
        motion_blocks |= 1U << 0;
#endif
        g_hil_motion_blocks.store(motion_blocks, std::memory_order_release);
        g_hil_retained.store(static_cast<std::uint32_t>(runtime.persisted()),
                             std::memory_order_release);
        g_hil_radio_pending.store(static_cast<std::uint32_t>(runtime.pending()),
                                  std::memory_order_release);
        g_hil_radio_capacity.store(static_cast<std::uint32_t>(runtime.radio_capacity()),
                                   std::memory_order_release);
        g_hil_retained_capacity.store(static_cast<std::uint32_t>(runtime.retained_capacity()),
                                      std::memory_order_release);
#if !GS_HIL_BUILD
        g_hil_discovery_next_channel.store(channel_discovery.next_channel(),
                                           std::memory_order_release);
        g_hil_discovery_hello_selections.store(channel_discovery.hello_attempts(),
                                               std::memory_order_release);
        g_hil_discovery_sweeps.store(channel_discovery.completed_sweeps(),
                                     std::memory_order_release);
        g_hil_next_rejoin_attempt_ms.store(rejoin_outbound ? rejoin_next_attempt_ms : -1,
                                          std::memory_order_release);
        g_hil_rejoin_retry_stage.store(rejoin_retry_stage, std::memory_order_release);
#endif
        g_hil_in_flight.store(in_flight ? 1U : 0U, std::memory_order_release);
        g_hil_runtime_live.store(runtime_liveness, std::memory_order_release);
        g_hil_sensing_live.store(sensing_liveness, std::memory_order_release);
#endif
#if GS_GS68_NODE_OBSERVER
        const auto* observer_binding = security_link.binding();
        const auto oldest_observed_key = runtime.oldest_pending_key();
        gs::node::target::gs68::publish_runtime_state(
            observer_binding == nullptr ? nullptr : observer_binding->logical_id.c_str(),
            observer_binding == nullptr ? nullptr : observer_binding->hub_id.c_str(),
            observer_binding == nullptr ? nullptr : observer_binding->device_id.c_str(),
            g_session_id, reset_reason, security_link.ready(), runtime.outage_profile(),
            static_cast<std::uint32_t>(runtime.persisted()),
            static_cast<std::uint32_t>(runtime.pending()), runtime.radio_stats().retries,
            oldest_observed_key ? &*oldest_observed_key : nullptr);
#endif

        energy.radio_retries = runtime.radio_stats().retries;
        energy.observe_pending(static_cast<std::uint32_t>(runtime.pending()));
        const auto retry_due = runtime.next_retry_deadline();
        PowerObservation power_input;
        power_input.now_ms = now;
        power_input.next_retry_ms = retry_due.value_or(-1);
        power_input.next_health_ms =
            (!suppress_for_pending && !suppress_for_outage && (!maintenance && !persistence_recovery.pending())) ||
                boot_health_probe
                ? health_cadence.next_due_ms() : -1;
#if !GS_HIL_BUILD
        power_input.authenticated = security_link.ready();
#else
        power_input.authenticated = true;
#endif
        power_input.sensor_ready = g_ota_sensing_ready.load(std::memory_order_acquire);
        power_input.sensor_safe = !raw_pir;
        // Keep physical qualification distinct from BAT-C8A's software wake path.
        power_input.wake_proven = false;
        power_input.persistence_clean = true;  // Required commit failures stop this owner.
        power_input.maintenance = maintenance;
        power_input.radio_in_flight = in_flight.has_value() || health_in_flight;
        power_input.ack_wait = runtime.pending() != 0;
        power_input.due_work = retry_due && *retry_due <= now;
        power_input.pending_work = runtime.pending() != 0;
        power_input.qualified_motion = sensed.has_value();
        const auto power_decision = power_policy.evaluate(power_input);
        (void)power_decision;  // Diagnostic-only until a later validated power wave.
        energy.record_sensing_loop(static_cast<std::uint64_t>(
            std::max<Milliseconds>(0, monotonic_ms() - now)), sensed.has_value());

        g_ota_post_sensing_runtime_ticks.fetch_add(1U, std::memory_order_relaxed);

        bool returned_from_light_sleep = false;
#if !GS_HIL_BUILD
        const Milliseconds sleep_now = monotonic_ms();
        const bool sleep_health_suppressed = !security_link.ready() ||
            suppress_for_pending || suppress_for_outage || maintenance;
        const Milliseconds sleep_health_deadline =
            !sleep_health_suppressed || boot_health_probe
                ? health_cadence.next_due_ms() : -1;
        const auto sleep_retry_deadline = runtime.next_retry_deadline();
        const bool pir_low_stable = !raw_pir && pir_low_since_ms >= 0 &&
            sleep_now >= pir_low_since_ms &&
            sleep_now - pir_low_since_ms >= static_cast<Milliseconds>(kPirDebounceMs);
        const auto queued_callback_work = queued_owner_work();
        const bool fota_boot_health_active = ota_pending_verify &&
            !g_ota_post_sensing_radio_confirmed.load(std::memory_order_acquire);
        LightSleepObservation sleep_observation;
        sleep_observation.now_ms = sleep_now;
        sleep_observation.next_health_ms = security_link.ready()
            ? sleep_health_deadline : -1;
        sleep_observation.next_retry_ms = security_link.ready()
            ? sleep_retry_deadline.value_or(-1) : -1;
        sleep_observation.next_maintenance_ms = activity_episode.next_deadline_ms();
        sleep_observation.next_security_ms = security_link.ready()
            ? (security_link.health_ack_supported()
                ? last_authenticated_contact_ms + kAuthenticatedHubContactTimeoutMs : -1)
            : rejoin_next_attempt_ms;
        // Preserve active recovery, fallback and ambiguity deadlines as well
        // as idle contact. Sleep cannot postpone the existing session policy.
        const auto consider_security = [&](Milliseconds deadline) {
            if (deadline >= 0 && (sleep_observation.next_security_ms < 0 ||
                deadline < sleep_observation.next_security_ms))
                sleep_observation.next_security_ms = deadline;
        };
        if (security_link.ready()) {
            const auto active_deadline = SessionRecoveryPolicy::active_deadline(first_event_attempt_ms,
                completed_event_attempts, last_authenticated_contact_ms);
            if (active_deadline) consider_security(*active_deadline);
            consider_security(security_callback_settle_until_ms);
            if (prepared_retirement_generation != 0 &&
                acknowledged_retirement_generation != prepared_retirement_generation)
                sleep_observation.next_radio_ms = next_retirement_retry_ms;
        } else {
            if (!security_link.pinned_v2() && !security_link.challenge_seen() &&
                security_link.rejoin_version() == 2)
                consider_security(rejoin_candidate_started_ms + SessionRecoveryPolicy::v2_fallback_ms);
            if (rejoin_outbound &&
                rejoin_outbound->message.kind == security::wire::Kind::RejoinHello &&
                !security_link.challenge_seen())
                consider_security(rejoin_candidate_started_ms +
                                  rejoin_no_challenge_window_ms);
            if (rejoin_final_started_ms >= 0 && rejoin_final_transmissions >= 4)
                consider_security(rejoin_final_started_ms + rejoin_ambiguity_window_ms);
        }
        sleep_observation.authenticated = security_link.ready();
        sleep_observation.rejoin_active =
            g_security_phase.load(std::memory_order_acquire) || !security_link.ready();
        sleep_observation.rejoin_backoff = !security_link.ready() &&
            rejoin_next_attempt_ms > sleep_now && !ack_listening.active(sleep_now);
        sleep_observation.product_ready =
            g_ota_sensing_ready.load(std::memory_order_acquire);
        sleep_observation.event_in_flight = in_flight.has_value() || health_in_flight ||
            retirement_fragment_in_flight;
        sleep_observation.retry_due = !persistence_recovery.pending() && security_link.ready() && sleep_retry_deadline &&
            *sleep_retry_deadline <= sleep_now;
        // A selected, persisted coverage-gap flag is historical fault state,
        // not unfinished flash work. Every failed synchronous persistence
        // above stops the owner before this sleep decision. Retaining that
        // flag must not keep a full/offline Node awake indefinitely.
        sleep_observation.recovery_work = false;
#if !GS_HIL_BUILD
        observe_summary_admission(sleep_observation,
            !persistence_recovery.pending() && activity_episode.pending().has_value(),
            next_summary_attempt_ms);
#endif
#if !GS_HIL_BUILD && GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE
        checkpoint_schedule.observe(activity_episode.checkpoint(), now);
        if (!persistence_recovery.pending() && checkpoint_schedule.due(now)) {
            const auto age = checkpoint_schedule.oldest_uncommitted_age(now);
            if (!persist_activity_recovery()) {
                ESP_LOGE(kTag, "Activity checkpoint persistence failed age_ms=%lld; retry pending if recoverable", static_cast<long long>(age));
                if (!persistence_recovery.pending()) { vTaskDelete(nullptr);
                return; }
            }
            if (!persistence_recovery.pending()) energy.record_recovery_commit();
        }
        const auto checkpoint_deadline = persistence_recovery.pending() ? persistence_recovery.deadline() : checkpoint_schedule.deadline();
        if (checkpoint_deadline >= 0 && (sleep_observation.next_maintenance_ms < 0 ||
            checkpoint_deadline < sleep_observation.next_maintenance_ms))
            sleep_observation.next_maintenance_ms = checkpoint_deadline;
#endif
        sleep_observation.persistence_clean = true;
        sleep_observation.fota_active = maintenance ||
            g_control_plane_active.load(std::memory_order_acquire);
        sleep_observation.boot_health_active = fota_boot_health_active;
        sleep_observation.maintenance_active = maintenance;
        sleep_observation.health_due = security_link.ready() && (health_cadence.due(
            sleep_now, application_due, suppress_for_pending,
            suppress_for_outage, maintenance) || fota_boot_health_active
#if GS_BAT_C8_PHYSICAL_WAKE
            || c8_physical_trace_due
#endif
            );
        sleep_observation.security_due = !security_link.ready() &&
            rejoin_next_attempt_ms <= sleep_now;
        sleep_observation.pir_high = raw_pir;
        sleep_observation.pir_low_stable = pir_low_stable;
        sleep_observation.debounce_safe = pir.safe_for_sleep(sleep_now);
        // GPIO4 was configured at startup; actual wake arming and timer setup
        // are checked by enter_light_sleep before the real IDF sleep call.
        // Existing HIL-control images remain awake unless explicitly built
        // for physical BAT-C8 qualification on a wake-capable target.
        sleep_observation.wake_source_ready =
            physical_wake_permitted(GS_HIL_BUILD, GS_HIL_CONTROL,
                                    GS_BAT_C8_PHYSICAL_WAKE) &&
            kGpioWakeSupported &&
            g_ota_sensing_ready.load(std::memory_order_acquire);
        sleep_observation.runtime_state_known = g_ota_owner_started.load(
                std::memory_order_acquire) && g_wifi_active.load(std::memory_order_acquire) &&
            g_esp_now_active.load(std::memory_order_acquire) && !radio_restore_pending &&
            g_ack_queue != nullptr &&
            g_control_queue != nullptr && g_security_queue != nullptr &&
            g_send_queue != nullptr && sleep_now >= 0;
        sleep_observation.other_owner_work = queued_callback_work ||
            led_policy.active(sleep_now);
        sleep_observation.outage_active = security_link.ready() && runtime.outage_profile();
        observe_retained_delivery(sleep_observation, ack_listening,
            !persistence_recovery.pending() && runtime.pending() != 0,
            !persistence_recovery.pending() && runtime.persisted() != 0);
        if (persistence_recovery.pending()) {
            observe_persistence_retry(sleep_observation, persistence_recovery.deadline());
        }
        const auto sleep_decision = evaluate_light_sleep(sleep_observation);
#if GS_BAT_C8_ACK_TRACE
        const auto ack_trace_key = in_flight
            ? in_flight : runtime.oldest_pending_key();
        c8_ack_wait_trace.note_sleep_decision(
            sleep_observation.ack_wait,
            ack_trace_key ? &*ack_trace_key : nullptr,
            sleep_decision, sleep_now);
#endif
#if GS_BAT_C8_PHYSICAL_WAKE
        c8_physical_sleep_trace.note_sleep_inhibited_by_gpio_high(
            (sleep_decision.inhibitors & LightSleepInhibitPirHigh) != 0U);
#endif
        if (sleep_decision.eligible) {
            ESP_LOGI(kTag, "BAT_SLEEP_DECISION state=%d eligible=1 inhibitors=0x%lx requested_ms=%lld deadline_ms=%lld deadline=%s pir_low_stable=%d debounce_safe=%d gpio4=%d pending=%d in_flight=%d ack_wait=%d recovery=%d queues=%d",
                     static_cast<int>(power_decision.state),
                     static_cast<unsigned long>(sleep_decision.inhibitors),
                     static_cast<long long>(sleep_decision.requested_sleep_ms),
                     static_cast<long long>(sleep_decision.earliest_deadline_ms),
                     light_sleep_deadline_name(sleep_observation, sleep_decision.earliest_deadline_ms),
                     sleep_observation.pir_low_stable, sleep_observation.debounce_safe,
                     sleep_observation.pir_high, sleep_observation.pending_tx,
                     sleep_observation.event_in_flight, sleep_observation.ack_wait,
                     sleep_observation.recovery_work, queued_callback_work);
            const auto outcome = enter_light_sleep(sleep_decision.requested_sleep_ms,
                                                    sleep_decision.earliest_deadline_ms,
                                                    security_link.hub_mac(),
                                                    sleep_telemetry,
#if GS_BAT_C8_PHYSICAL_WAKE
                                                    &c8_physical_sleep_trace,
#else
                                                    nullptr,
#endif
#if GS_BAT_C8_ACK_TRACE
                                                    &c8_ack_wait_trace,
                                                    sleep_observation.ack_wait);
#else
                                                    nullptr, false);
#endif
            // Until GPIO capture through sleep is independently qualified,
            // conservatively break coverage; never wake solely to repair it.
            if (sensing_evidence.configured())
                sensing_evidence.sleep_completed(sleep_now, monotonic_ms(), false);
            radio_restore_pending = outcome.error != ESP_OK;
#if GS_BAT_C8_PHYSICAL_WAKE
            if (outcome.entered)
                c8_physical_sleep_trace.note_owner_resumed(true);
#endif
            if (outcome.entered && outcome.error == ESP_OK) {
                returned_from_light_sleep = true;
                // The next owner iteration samples GPIO4 through QualifiedInput.
            } else if (outcome.error != ESP_OK) {
                ESP_LOGW(kTag, "Light sleep stayed awake error=%s",
                         esp_err_to_name(outcome.error));
            }
        }
#endif

        if (!returned_from_light_sleep) vTaskDelay(pdMS_TO_TICKS(kPirPollMs));
    }
}

}  // namespace

QueueHandle_t control_plane_queue() {
    return g_control_queue;
}

#if !GS_HIL_BUILD
bool submit_authenticated_fota_ack(const AuthenticatedFotaAck& ack) {
    return g_fota_ack_queue != nullptr && ack.authenticated_session != 0 &&
           ack.message.type == gs::fota::secure_wire::Type::Ack &&
           xQueueSend(g_fota_ack_queue, &ack, 0) == pdTRUE;
}
#endif

void set_control_plane_active(bool active) {
    g_control_plane_active.store(active, std::memory_order_release);
}

void report_control_plane_timeout() {
    g_fota_timeouts.fetch_add(1U, std::memory_order_relaxed);
}

fota::BootHealthObservation ota_boot_health_observation() {
    return {g_ota_owner_started.load(std::memory_order_acquire) &&
            g_ota_recovery_ready.load(std::memory_order_acquire),
            g_ota_sensing_ready.load(std::memory_order_acquire),
            g_ota_post_sensing_radio_confirmed.load(std::memory_order_acquire),
            g_control_plane_active.load(std::memory_order_acquire),
            g_ota_post_sensing_runtime_ticks.load(std::memory_order_acquire),
            esp_get_minimum_free_heap_size()};
}

#if GS_HIL_CONTROL
void hil_inject_motion() {
    g_hil_motion_pending.fetch_add(1U, std::memory_order_release);
}

void hil_request_health() {
    g_hil_force_health.store(true, std::memory_order_release);
}

void hil_request_gs117_reassociation() {
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
    g_hil_gs117_reassociation_requested.store(true, std::memory_order_release);
#endif
}

bool hil_take_gs117_reassociation_request() {
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
    return g_hil_gs117_reassociation_requested.exchange(
        false, std::memory_order_acq_rel);
#else
    return false;
#endif
}

void hil_request_gs117_fresh_commissioning() {
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
    g_hil_gs117_fresh_commissioning_requested.store(true, std::memory_order_release);
#endif
}

bool hil_take_gs117_fresh_commissioning_request() {
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
    return g_hil_gs117_fresh_commissioning_requested.exchange(
        false, std::memory_order_acq_rel);
#else
    return false;
#endif
}

void hil_log_state() {
    const esp_partition_t* running_partition = esp_ota_get_running_partition();
    std::uint8_t actual_channel = 0;
    std::uint8_t device_mac[6]{};
    const auto device_mac_result = esp_read_mac(device_mac, ESP_MAC_WIFI_STA);
    wifi_second_chan_t secondary_channel{};
    const auto actual_channel_result = esp_wifi_get_channel(&actual_channel, &secondary_channel);
    const auto episode_deadline = g_hil_episode_deadline_ms.load(std::memory_order_acquire);
    const auto remaining = std::max<Milliseconds>(0, episode_deadline - monotonic_ms());
    ESP_LOGI(kTag,
             "GS117_DEV_RUNTIME role=c3 identity_read=%s device_mac=%02x%02x%02x%02x%02x%02x boot_id=%08x firmware=%s uptime_ms=%llu reset_reason=%d session=%llu",
             esp_err_to_name(device_mac_result), device_mac[0], device_mac[1], device_mac[2],
             device_mac[3], device_mac[4], device_mac[5],
             static_cast<unsigned>(g_hil_diagnostic_boot_id.load(std::memory_order_acquire)),
             esp_app_get_description()->version,
             static_cast<unsigned long long>(esp_timer_get_time() / 1000),
             static_cast<int>(esp_reset_reason()),
             static_cast<unsigned long long>(g_session_id));
    ESP_LOGI(kTag,
             "HIL_STATE role=c3 session=%llu retained=%u in_flight=%u sensing_live=%u runtime_live=%u pending_inject=%u episode_active=%d episode_remaining_ms=%lld summary_pending=%d heap=%u min_heap=%u ota_slot=%s power_mode=%s hil_build=%d hil_control=%d physical_wake=%d",
             static_cast<unsigned long long>(g_session_id),
             static_cast<unsigned>(g_hil_retained.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_in_flight.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_sensing_live.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_runtime_live.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_motion_pending.load(std::memory_order_acquire)),
             remaining > 0, static_cast<long long>(remaining),
             g_hil_summary_pending.load(std::memory_order_acquire),
             static_cast<unsigned>(esp_get_free_heap_size()),
             static_cast<unsigned>(esp_get_minimum_free_heap_size()),
             running_partition == nullptr ? "unknown" : running_partition->label,
#if GS_HIL_CONTROL && !GS_HIL_BUILD && !GS_BAT_C8_PHYSICAL_WAKE
             "HIL_AWAKE_TEST_ONLY",
#elif GS_BAT_C8_PHYSICAL_WAKE
             "BAT_C8_PHYSICAL_WAKE_QUALIFICATION",
#else
             "SLEEP_ENABLED",
#endif
             GS_HIL_BUILD, GS_HIL_CONTROL, GS_BAT_C8_PHYSICAL_WAKE);
    const auto motion_blocks = g_hil_motion_blocks.load(std::memory_order_acquire);
    const auto radio_capacity = g_hil_radio_capacity.load(std::memory_order_acquire);
    const auto radio_pending = g_hil_radio_pending.load(std::memory_order_acquire);
    const auto reserved = std::min<std::uint32_t>(4U, radio_capacity / 4U);
    const auto motion_limit = radio_capacity >= reserved ? radio_capacity - reserved : 0U;
    const auto motion_slots = radio_pending >= motion_limit ? 0U : motion_limit - radio_pending;
    const auto retained = g_hil_retained.load(std::memory_order_acquire);
    const auto retained_capacity = g_hil_retained_capacity.load(std::memory_order_acquire);
    const auto next_attempt = g_hil_next_rejoin_attempt_ms.load(std::memory_order_acquire);
    const auto now_ms = monotonic_ms();
    const auto next_attempt_in = next_attempt < 0 ? -1 : std::max<Milliseconds>(0, next_attempt - now_ms);
    ESP_LOGI(kTag, "GS117_DEV_PROGRESS role=c3 session=%llu requested_channel=%u actual_channel=%u channel_read=%s last_authenticated_hub_channel=%u discovery_next_channel=%u hello_selections=%u completed_sweeps=%u rejoin_retry_stage=%u next_rejoin_in_ms=%lld channel_set_error=0x%x security_phase=%d motion_admissible=%d admission_blocks=0x%02x auth_ready=%d security_phase_active=%d radio_restore_pending=%d maintenance=%d radio_capacity_blocked=%d store_capacity_blocked=%d identity_blocked=%d radio_pending=%u radio_capacity=%u priority_reserved=%u motion_slots=%u retained=%u retained_capacity=%u event_results=%u event_retries=%u durable_acks=%u health_acks=%u last_hub_contact_ms=%lld",
             static_cast<unsigned long long>(g_session_id),
             static_cast<unsigned>(g_hil_requested_channel.load(std::memory_order_acquire)),
             static_cast<unsigned>(actual_channel), esp_err_to_name(actual_channel_result),
             static_cast<unsigned>(g_hil_last_hub_channel.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_discovery_next_channel.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_discovery_hello_selections.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_discovery_sweeps.load(std::memory_order_acquire)),
             static_cast<unsigned>(g_hil_rejoin_retry_stage.load(std::memory_order_acquire)),
             static_cast<long long>(next_attempt_in),
             static_cast<unsigned>(g_hil_channel_set_result.load(std::memory_order_acquire)),
             g_security_phase.load(std::memory_order_relaxed),
             motion_blocks == 0, motion_blocks,
             (motion_blocks & NodeRuntime::AuthenticationNotReady) == 0,
             (motion_blocks & NodeRuntime::SecurityPhaseActive) != 0,
             (motion_blocks & NodeRuntime::RadioRestorePending) != 0,
             (motion_blocks & NodeRuntime::MaintenanceActive) != 0,
             (motion_blocks & NodeRuntime::RadioCapacity) != 0,
             (motion_blocks & NodeRuntime::StoreCapacity) != 0,
             (motion_blocks & NodeRuntime::IdentityOrGeneration) != 0,
             static_cast<unsigned>(radio_pending), static_cast<unsigned>(radio_capacity),
             static_cast<unsigned>(reserved), static_cast<unsigned>(motion_slots),
             static_cast<unsigned>(retained), static_cast<unsigned>(retained_capacity),
             static_cast<unsigned>(g_hil_event_results.load(std::memory_order_relaxed)),
             static_cast<unsigned>(g_hil_event_retries.load(std::memory_order_relaxed)),
             static_cast<unsigned>(g_hil_durable_acks.load(std::memory_order_relaxed)),
             static_cast<unsigned>(g_hil_matched_health_acks.load(std::memory_order_relaxed)),
             static_cast<long long>(g_hil_last_hub_contact_ms.load(std::memory_order_relaxed)));
}

void hil_log_test_qr() {
    // Development-only provisioning evidence. A production QR is issued by
    // manufacturing and must never expose the device private signing key.
    static security::TargetIdentitySigner identity("node", 0x7001);
    static bool identity_ready = identity.initialize();
    if (!identity_ready) {
        ESP_LOGE(kTag, "HIL_ERROR command=GET_TEST_QR reason=identity_unavailable");
        return;
    }
    security::PsaCommissioningCrypto crypto(identity);
    security::P256PublicKey public_key{};
    security::Key32 code{};
    std::array<std::uint8_t, 6> mac{};
    if (!crypto.ready() || !identity.public_key("node", public_key) ||
        !security::load_target_installer_code(crypto, code) ||
        esp_wifi_get_mac(WIFI_IF_STA, mac.data()) != ESP_OK) {
        crypto.secure_zero(code.data(), code.size());
        ESP_LOGE(kTag, "HIL_ERROR command=GET_TEST_QR reason=provisioning_unavailable");
        return;
    }
    char key_hex[public_key.size() * 2 + 1]{};
    char code_hex[code.size() * 2 + 1]{};
    constexpr char hex[] = "0123456789abcdef";
    for (std::size_t i = 0; i < public_key.size(); ++i) {
        key_hex[2 * i] = hex[public_key[i] >> 4];
        key_hex[2 * i + 1] = hex[public_key[i] & 0x0f];
    }
    for (std::size_t i = 0; i < code.size(); ++i) {
        code_hex[2 * i] = hex[code[i] >> 4];
        code_hex[2 * i + 1] = hex[code[i] & 0x0f];
    }
    ESP_LOGI(kTag,
             "HIL_TEST_QR profile=TEST_ONLY device_id=c3-%02x%02x%02x%02x%02x%02x public_key=%s",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], key_hex);
    ESP_LOGI(kTag,
             "HIL_TEST_CODE profile=TEST_ONLY device_id=c3-%02x%02x%02x%02x%02x%02x installer_code=%s",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], code_hex);
    crypto.secure_zero(code.data(), code.size());
    std::memset(code_hex, 0, sizeof(code_hex));
    ESP_LOGI(kTag, "HIL_OK command=GET_TEST_QR");
}
#endif

esp_err_t start_runtime_adapter() {
#if GS_HIL_CONTROL
    g_hil_diagnostic_boot_id.store(esp_random(), std::memory_order_release);
#endif
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) {
        ESP_LOGE(kTag, "NVS init failed; refusing reusable session identity: %s",
                 esp_err_to_name(result));
        return result;
    }
    const auto session = allocate_nvs_session_id();
    if (!session) {
        ESP_LOGE(kTag, "Could not durably allocate boot session");
        return ESP_FAIL;
    }
    g_session_id = *session;
#if GS117_SEND_DIAGNOSTICS
    g_diag_boot_session = *session;
#endif
#if GS_GS68_NODE_OBSERVER
    gs::node::target::gs68::publish_runtime_state(
        nullptr, nullptr, nullptr, g_session_id,
        static_cast<std::uint32_t>(esp_reset_reason()), false, false, 0, 0, 0, nullptr);
#endif

    g_ack_queue = xQueueCreateStatic(kAckQueueDepth, sizeof(ReceivedFrame),
                                     g_ack_storage.data(), &g_ack_queue_state);
    g_control_queue = xQueueCreateStatic(kControlQueueDepth, sizeof(ReceivedFrame),
                                         g_control_storage.data(), &g_control_queue_state);
    g_security_queue = xQueueCreateStatic(kSecurityQueueDepth, sizeof(ReceivedFrame),
                                          g_security_storage.data(), &g_security_queue_state);
    g_security_send_queue = xQueueCreateStatic(1U, sizeof(SendResult),
        g_security_send_storage.data(), &g_security_send_queue_state);
    g_send_queue = xQueueCreateStatic(kSendQueueDepth, sizeof(SendResult),
        g_send_storage.data(), &g_send_queue_state);
#if !GS_HIL_BUILD
    g_fota_ack_queue = xQueueCreateStatic(4U, sizeof(AuthenticatedFotaAck),
        g_fota_ack_storage.data(), &g_fota_ack_queue_state);
#endif
    if (g_ack_queue == nullptr || g_control_queue == nullptr ||
        g_security_queue == nullptr || g_security_send_queue == nullptr ||
        g_send_queue == nullptr
#if !GS_HIL_BUILD
        || g_fota_ack_queue == nullptr
#endif
        ) {
        return ESP_ERR_NO_MEM;
    }
    if ((result = initialize_gpio()) != ESP_OK) return result;
    if ((result = initialize_wifi()) != ESP_OK) return result;
    if ((result = initialize_esp_now()) != ESP_OK) return result;
    if (xTaskCreate(owner_task, "gs_node_owner", 12288, nullptr, 8, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

}  // namespace gs::node::target
