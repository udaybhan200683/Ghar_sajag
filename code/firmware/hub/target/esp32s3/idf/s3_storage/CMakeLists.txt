set(GS_PRODUCT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../../")
get_filename_component(GS_PRODUCT_ROOT "${GS_PRODUCT_ROOT}" ABSOLUTE)

idf_component_register(
    SRCS
        "${GS_PRODUCT_ROOT}/firmware/hub/storage/durable_event_outbox.cpp"
        "${GS_PRODUCT_ROOT}/firmware/hub/storage/outbox_journal_backend.cpp"
        "${GS_PRODUCT_ROOT}/firmware/hub/target/esp32s3/littlefs_segment_store.cpp"
    INCLUDE_DIRS
        "${GS_PRODUCT_ROOT}"
        "${GS_PRODUCT_ROOT}/firmware/common/shared/include"
        "${GS_PRODUCT_ROOT}/firmware/hub"
        "${GS_PRODUCT_ROOT}/firmware/common/security"
    PRIV_REQUIRES joltwallet__littlefs esp_timer
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    GS40_TEST_ONLY_CLOUDSYNC_BUILD=$<BOOL:${GS40_TEST_ONLY_CLOUDSYNC}>
)
