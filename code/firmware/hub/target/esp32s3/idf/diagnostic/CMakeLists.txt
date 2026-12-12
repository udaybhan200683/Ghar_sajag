idf_component_register(SRCS "app_main.c" INCLUDE_DIRS "."
    PRIV_REQUIRES esp_psram esp_wifi esp_netif esp_event esp_system spi_flash esp_hw_support driver esp_driver_usb_serial_jtag)
if(GS_S3_PANIC_FIXTURE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE GS_S3_PANIC_FIXTURE=1)
endif()
