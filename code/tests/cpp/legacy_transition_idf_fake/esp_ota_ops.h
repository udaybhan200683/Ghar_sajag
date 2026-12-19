#pragma once
#include <cstdint>
enum {
    ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0,
    ESP_PARTITION_SUBTYPE_APP_OTA_1, ESP_OTA_IMG_VALID,
    ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_NEW,
    ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_UNDEFINED
};
using esp_ota_img_states_t = int;
struct esp_partition_t { int subtype; unsigned address, size; };
const esp_partition_t* esp_ota_get_running_partition();
const esp_partition_t* esp_partition_find_first(int, int, const char*);
int esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t*);
int esp_partition_get_sha256(const esp_partition_t*, std::uint8_t*);
