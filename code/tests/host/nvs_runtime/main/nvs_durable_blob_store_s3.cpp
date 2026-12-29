// Compile the maintained adapter through its S3 partition-selection branch
// while ESP-IDF's Linux target supplies the host NVS implementation.
#define CONFIG_IDF_TARGET_ESP32S3 1
#include "firmware/hub/target/esp32/nvs_durable_blob_store.cpp"
