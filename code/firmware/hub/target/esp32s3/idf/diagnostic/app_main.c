#include "esp_chip_info.h"
#include "esp_event.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_psram.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdint.h>

#if defined(GS_S3_PANIC_FIXTURE)
#include "driver/usb_serial_jtag.h"
#include "esp_mac.h"
#include <stdlib.h>
#include <string.h>

#if !CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || CONFIG_ESP_SYSTEM_PANIC_REBOOT_DELAY_SECONDS != 2 || \
    defined(CONFIG_COMPILER_CXX_EXCEPTIONS) || defined(CONFIG_ESP_COREDUMP_ENABLE)
#error "The panic fixture requires the reviewed native USB panic configuration"
#endif

static void panic_fixture(void) {
    const uint8_t fixture_mac[] = {0x7c, 0x4f, 0xad, 0xb5, 0xf2, 0xdc};
    uint8_t mac[sizeof(fixture_mac)];
    if (esp_efuse_mac_get_default(mac) != ESP_OK || memcmp(mac, fixture_mac, sizeof(mac)) != 0) {
        ESP_LOGE("gs_s3_diag", "PANIC_FIXTURE_IDENTITY_MISMATCH");
        return;
    }
    usb_serial_jtag_driver_config_t config = {.tx_buffer_size = 256, .rx_buffer_size = 256};
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) {
        ESP_LOGE("gs_s3_diag", "PANIC_FIXTURE_USB_UNAVAILABLE");
        return;
    }
    ESP_LOGI("gs_s3_diag", "PANIC_FIXTURE_READY mac=7c:4f:ad:b5:f2:dc");
    const char command[] = "GS117_FIXTURE_PANIC 7c:4f:ad:b5:f2:dc\n";
    const TickType_t start = xTaskGetTickCount();
    size_t position = 0;
    while (xTaskGetTickCount() - start < pdMS_TO_TICKS(60000)) {
        char byte;
        if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(50)) != 1) {
            continue;
        }
        if (byte != command[position++]) {
            break;
        }
        if (position == sizeof(command) - 1) {
            ESP_LOGI("gs_s3_diag", "PANIC_FIXTURE_TRIGGER");
            abort();
        }
    }
    ESP_LOGI("gs_s3_diag", "PANIC_FIXTURE_DISARMED");
    usb_serial_jtag_driver_uninstall();
}
#endif

#if !defined(GS_S3_PANIC_FIXTURE)
static void memory_log(const char *stage) {
    ESP_LOGI("gs_s3_diag", "MEMORY stage=%s internal_free=%u internal_min=%u internal_largest=%u psram_size=%u psram_free=%u",
        stage, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)esp_psram_get_size(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

#endif

void app_main(void) {
#if defined(GS_S3_PANIC_FIXTURE)
    panic_fixture();
#else
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);
    uint32_t flash = 0;
    ESP_ERROR_CHECK(esp_flash_get_size(NULL, &flash));
    ESP_ERROR_CHECK(chip.model == CHIP_ESP32S3 && flash == 16U * 1024U * 1024U
        && esp_psram_is_initialized() && esp_psram_get_size() == 8U * 1024U * 1024U
        ? ESP_OK : ESP_ERR_INVALID_STATE);
    ESP_LOGI("gs_s3_diag", "IDENTITY chip=ESP32-S3 revision=%u flash=%lu psram=%u",
        (unsigned)chip.revision, (unsigned long)flash, (unsigned)esp_psram_get_size());
    memory_log("boot");
    uint32_t *scratch = heap_caps_malloc(65536, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(scratch != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    for (unsigned i = 0; i < 65536 / sizeof(*scratch); ++i) scratch[i] = 0xa5a50000U ^ i;
    for (unsigned i = 0; i < 65536 / sizeof(*scratch); ++i)
        ESP_ERROR_CHECK(scratch[i] == (0xa5a50000U ^ i) ? ESP_OK : ESP_FAIL);
    heap_caps_free(scratch);
    ESP_LOGI("gs_s3_diag", "PSRAM_SCRATCH=PASS bytes=65536 startup_memtest=enabled");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = false;
    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI("gs_s3_diag", "WIFI_INIT=PASS mode=STA no_association no_persistent_configuration");
    ESP_ERROR_CHECK(esp_now_init());
    ESP_LOGI("gs_s3_diag", "ESPNOW_INIT=PASS no_peers no_application_transmissions");
    memory_log("radio_ready");
    for (unsigned cycle = 1; cycle <= 6; ++cycle) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        ESP_LOGI("gs_s3_diag", "ALIVE cycle=%u main_stack_min=%u", cycle,
            (unsigned)uxTaskGetStackHighWaterMark(NULL));
        memory_log("alive");
    }
    ESP_LOGI("gs_s3_diag", "DIAGNOSTIC_COMPLETE=PASS physical_R1_qualification=PENDING");
#endif
}
