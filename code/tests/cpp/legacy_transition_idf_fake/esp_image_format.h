#pragma once
struct esp_partition_pos_t { unsigned address, size; };
struct esp_image_metadata_t {};
enum { ESP_IMAGE_VERIFY };
int esp_image_verify(int, const esp_partition_pos_t*, esp_image_metadata_t*);
