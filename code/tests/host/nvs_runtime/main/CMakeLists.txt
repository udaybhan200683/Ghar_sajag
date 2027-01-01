get_filename_component(REPOSITORY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../" REALPATH)
set(LITTLEFS_DIR
    "${REPOSITORY_ROOT}/code/firmware/hub/target/esp32s3/idf/managed_components/joltwallet__littlefs/src/littlefs")

idf_component_register(
    SRCS
        "test_nvs_runtime.cpp"
        "${REPOSITORY_ROOT}/code/firmware/node/storage/node_flash_journal.cpp"
        "${REPOSITORY_ROOT}/code/firmware/node/storage/node_recovery_persistence.cpp"
        "${REPOSITORY_ROOT}/code/firmware/node/runtime/node_runtime.cpp"
        "${REPOSITORY_ROOT}/code/firmware/node/storage/node_store.cpp"
        "${REPOSITORY_ROOT}/code/firmware/node/communication/radio/node_radio.cpp"
        "nvs_durable_blob_store_s3.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/target/esp32/nvs_durable_key_codec.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/durable_event_outbox.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/outbox_journal_backend.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/shared/src/rules.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/shared/src/logging.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/transport/data_plane_codec.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/transport/node_retirement_protocol.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/transport/session_id.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/event_processing/ingest/ingest.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/commissioning/registry/node_registry.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/commissioning/registry/registry_persistence.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/journal.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/hub_durability_owner.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/durable_journal_slot_store.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/runtime/time/clock.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/event_processing/coverage/coverage.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/routines/routine_service.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/runtime/ui/resident_ui.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/lifecycle/configuration/config_service.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/cloud_sync/cloud_sync.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/runtime/hub_runtime.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/runtime/hub_checkpoint_codec.cpp"
        "${REPOSITORY_ROOT}/code/firmware/hub/storage/runtime_state_store.cpp"
        "${REPOSITORY_ROOT}/code/firmware/common/security/security.cpp"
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
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    GS148_REAL_LITTLEFS
    # Exercise the opt-in identity-deletion API in this isolated Linux fixture.
    # The canonical target Kconfig default remains disabled in production.
    CONFIG_GS_IDENTITY_COMPACTION_ENABLED=1)
target_link_libraries(${COMPONENT_LIB} PRIVATE Catch2WithMain crypto)

if(GS148_NVS_SANITIZE)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${COMPONENT_LIB} INTERFACE -fsanitize=address,undefined)
endif()
