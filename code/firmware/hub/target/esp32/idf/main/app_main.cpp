#include "fota_sender.hpp"
#include "firmware/hub/target/esp32/hub_runtime_adapter.hpp"

#include "esp_log.h"
#ifdef GS_F09_ROLLBACK_IMAGE_SHA256
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "firmware/hub/storage/legacy_transition.hpp"
#endif

namespace {
constexpr char kTag[] = "gs_hub_product";
#ifdef GS_F09_ROLLBACK_IMAGE_SHA256
using gs::hub::storage::TransitionImage;
using gs::hub::storage::TransitionImageState;

TransitionImageState transition_image_state(const esp_partition_t* partition) {
    esp_ota_img_states_t state{};
    if (esp_ota_get_state_partition(partition, &state) != ESP_OK)
        return TransitionImageState::Unknown;
    switch (state) {
        case ESP_OTA_IMG_VALID: return TransitionImageState::Confirmed;
        case ESP_OTA_IMG_NEW:
        case ESP_OTA_IMG_PENDING_VERIFY: return TransitionImageState::Trial;
        case ESP_OTA_IMG_INVALID:
        case ESP_OTA_IMG_ABORTED: return TransitionImageState::Failed;
#if GS40_TEST_ONLY_CLOUDSYNC_BUILD
        // The existing official external Engineering updater uses the
        // SDK's undefined state. It is not signed trial confirmation.
        case ESP_OTA_IMG_UNDEFINED: return TransitionImageState::EngineeringSelected;
#endif
        default: return TransitionImageState::Unknown;
    }
}

TransitionImage observe_transition_image(const esp_partition_t* partition) {
    TransitionImage observed;
    if (!partition) return observed;
    observed.state = transition_image_state(partition);
    if (observed.state == TransitionImageState::Unknown) return observed;
    esp_partition_pos_t position{partition->address, partition->size};
    esp_image_metadata_t metadata{};
    observed.verified = esp_image_verify(ESP_IMAGE_VERIFY, &position, &metadata) == ESP_OK &&
        esp_partition_get_sha256(partition, observed.digest.data()) == ESP_OK;
    return observed;
}

// The canonical outbox partition table has exactly two application slots.
// Observe both actual images before any product owner opens its stores.
const esp_partition_t* transition_peer(const esp_partition_t* running) {
    if (!running || (running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
                     running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1)) return nullptr;
    const auto other = running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0
        ? ESP_PARTITION_SUBTYPE_APP_OTA_1 : ESP_PARTITION_SUBTYPE_APP_OTA_0;
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, other, nullptr);
}
#endif
}
#if GS_HIL_CONTROL
void start_hil_control();
#endif
#if GS_HIL_COMMISSIONING || GS_HIL_C8_ACK_HOLD || GS_HIL_SIGNED_FOTA
void start_fixture_commissioning_control();
#endif

static void start_product() {
    ESP_LOGI(kTag, "Starting HW-M1.3 ESP32 Hub product composition");
    ESP_ERROR_CHECK(gs::hub::target::start_runtime_adapter());
    ESP_ERROR_CHECK(gs::hub::target::start_fota_sender());
#if GS_HIL_CONTROL
    start_hil_control();
#endif
#if GS_HIL_COMMISSIONING || GS_HIL_C8_ACK_HOLD || GS_HIL_SIGNED_FOTA
    start_fixture_commissioning_control();
#endif
}

extern "C" void app_main() {
#ifdef GS_F09_ROLLBACK_IMAGE_SHA256
    const auto* running = esp_ota_get_running_partition();
    const auto mode = gs::hub::storage::start_after_legacy_transition(
        GS_F09_ROLLBACK_IMAGE_SHA256, observe_transition_image(running),
        observe_transition_image(transition_peer(running)), start_product);
    if (mode == gs::hub::storage::LegacyTransitionBoot::RecoveryOnly)
        ESP_LOGW(kTag, "Legacy transition recovery-only: event stores unopened");
#else
    start_product();
#endif
}
