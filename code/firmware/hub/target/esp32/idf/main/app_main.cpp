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
// The canonical outbox partition table has exactly two application slots.
// Use verified image identity and bootloader state on every boot. Nothing
// from the event stores can authorize transition into ordinary operation.
bool read_rollback_digest(std::array<std::uint8_t,32>& digest) {
    const auto* running = esp_ota_get_running_partition();
    if (!running || (running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
                     running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1)) return false;
    auto other = running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0
        ? ESP_PARTITION_SUBTYPE_APP_OTA_1 : ESP_PARTITION_SUBTYPE_APP_OTA_0;
    const auto* peer = esp_partition_find_first(ESP_PARTITION_TYPE_APP, other, nullptr);
    esp_ota_img_states_t state{};
    if (!peer || esp_ota_get_state_partition(peer, &state) != ESP_OK) return false;
    if (state != ESP_OTA_IMG_VALID) {
        // After automatic rollback the failed qualified peer is ineligible.
        // Resume only from the validated surviving slot, still verifying the
        // failed peer's exact image identity below.
        if (state != ESP_OTA_IMG_INVALID && state != ESP_OTA_IMG_ABORTED) return false;
        if (esp_ota_get_state_partition(running, &state) != ESP_OK ||
            state != ESP_OTA_IMG_VALID) return false;
    }
    esp_partition_pos_t position{peer->address, peer->size};
    esp_image_metadata_t metadata{};
    if (esp_image_verify(ESP_IMAGE_VERIFY, &position, &metadata) != ESP_OK) return false;
    return esp_partition_get_sha256(peer, digest.data()) == ESP_OK;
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
    std::array<std::uint8_t,32> digest{};
    const auto mode = gs::hub::storage::start_after_legacy_transition(
        GS_F09_ROLLBACK_IMAGE_SHA256, read_rollback_digest(digest) ? &digest : nullptr, start_product);
    if (mode == gs::hub::storage::LegacyTransitionBoot::RecoveryOnly)
        ESP_LOGW(kTag, "Legacy transition recovery-only: event stores unopened");
#else
    start_product();
#endif
}
