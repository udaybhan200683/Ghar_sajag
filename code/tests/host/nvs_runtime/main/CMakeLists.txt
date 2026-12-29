get_filename_component(REPOSITORY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../" REALPATH)
set(LITTLEFS_DIR
    "${REPOSITORY_ROOT}/code/firmware/hub/target/esp32s3/idf/managed_components/joltwallet__littlefs/src/littlefs")

idf_component_register(
    SRCS
        "test_nvs_runtime.cpp"
        "nvs_durable_blob_store_s3.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/target/esp32/nvs_durable_key_codec.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/durable_event_outbox.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/security/nvs_association_blob_store.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/durable_transition.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/node_retirement_snapshot.cpp"
        "${REPOSITORY_ROOT}/code/tests/support/host/security/openssl_commissioning_crypto.cpp"
        "${LITTLEFS_DIR}/lfs.c"
        "${LITTLEFS_DIR}/lfs_util.c"
    INCLUDE_DIRS
        "${REPOSITORY_ROOT}"
        "${REPOSITORY_ROOT}/code"
        "${REPOSITORY_ROOT}/code/firmware/common/shared/include"
        "${REPOSITORY_ROOT}/code/firmware/hub"
        "${REPOSITORY_ROOT}/code/firmware/hub/target/esp32"
        "${REPOSITORY_ROOT}/code/firmware/node"
        "${REPOSITORY_ROOT}/code/tests/support"
        "${LITTLEFS_DIR}"
    REQUIRES nvs_flash esp_partition
    PRIV_REQUIRES spi_flash
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
target_link_libraries(${COMPONENT_LIB} PRIVATE Catch2WithMain crypto)

if(GS148_NVS_SANITIZE)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${COMPONENT_LIB} INTERFACE -fsanitize=address,undefined)
endif()
