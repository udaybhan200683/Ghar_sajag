#include "firmware/common/security/target_wrapping_key.hpp"

#include "nvs.h"
#include "sdkconfig.h"

#include <algorithm>

#ifndef GS_HIL_COMMISSIONING
#define GS_HIL_COMMISSIONING 0
#endif
#ifndef GS_BAT_C8_FIXTURE_SECURITY
#define GS_BAT_C8_FIXTURE_SECURITY 0
#endif
#ifndef GS40_TEST_ONLY_CLOUDSYNC_BUILD
#define GS40_TEST_ONLY_CLOUDSYNC_BUILD 0
#endif

namespace gs::security {

bool load_or_create_target_wrapping_key(CommissioningCrypto& crypto, Key32& out) {
    return load_or_create_target_wrapping_key_with_result(crypto, out) !=
           PersistentKeyLoadResult::Error;
}

PersistentKeyLoadResult load_or_create_target_wrapping_key_with_result(
        CommissioningCrypto& crypto, Key32& out) {
    out.fill(0);
#if GS_BAT_C8_FIXTURE_SECURITY || GS40_TEST_ONLY_CLOUDSYNC_BUILD
    // Physical qualification and GS40 TEST_ONLY reuse enrolled keys read-only.
    nvs_handle_t handle = 0;
    if (nvs_open("gs_security", NVS_READONLY, &handle) != ESP_OK)
        return PersistentKeyLoadResult::Error;
    std::size_t length = out.size();
    const auto read = nvs_get_blob(handle, "wrap_key", out.data(), &length);
    nvs_close(handle);
    if (read == ESP_OK && length == out.size() &&
        !std::all_of(out.begin(), out.end(), [](std::uint8_t byte) { return byte == 0; }))
        return PersistentKeyLoadResult::Existing;
    crypto.secure_zero(out.data(), out.size());
    return PersistentKeyLoadResult::Error;
#else
// Default and legacy HIL path: retain the existing protected or test-key behavior.
#if !GS_HIL_BUILD && !GS_HIL_CONTROL && !GS_HIL_COMMISSIONING
#if !defined(CONFIG_SECURE_BOOT) || !defined(CONFIG_SECURE_FLASH_ENC_ENABLED)
    return PersistentKeyLoadResult::Error;
#endif
#endif
    nvs_handle_t handle = 0;
    if (nvs_open("gs_security", NVS_READWRITE, &handle) != ESP_OK) return PersistentKeyLoadResult::Error;
    std::size_t length = out.size();
    const auto read = nvs_get_blob(handle, "wrap_key", out.data(), &length);
    if (read == ESP_OK) {
        nvs_close(handle);
        if (length == out.size() &&
            !std::all_of(out.begin(), out.end(), [](std::uint8_t byte) { return byte == 0; }))
            return PersistentKeyLoadResult::Existing;
        crypto.secure_zero(out.data(), out.size());
        return PersistentKeyLoadResult::Error;
    }
    if (read != ESP_ERR_NVS_NOT_FOUND ||
        !crypto.random_bytes(out.data(), out.size()) ||
        nvs_set_blob(handle, "wrap_key", out.data(), out.size()) != ESP_OK ||
        nvs_commit(handle) != ESP_OK) {
        nvs_close(handle);
        crypto.secure_zero(out.data(), out.size());
        return PersistentKeyLoadResult::Error;
    }
    nvs_close(handle);
    nvs_handle_t verify = 0;
    if (nvs_open("gs_security", NVS_READONLY, &verify) != ESP_OK) {
        crypto.secure_zero(out.data(), out.size());
        return PersistentKeyLoadResult::Error;
    }
    Key32 checked{};
    length = checked.size();
    const bool committed = nvs_get_blob(verify, "wrap_key", checked.data(),
                                        &length) == ESP_OK &&
                           length == out.size() &&
                           crypto.constant_time_equal(out.data(), checked.data(), out.size());
    nvs_close(verify);
    crypto.secure_zero(checked.data(), checked.size());
    if (!committed) crypto.secure_zero(out.data(), out.size());
    return committed ? PersistentKeyLoadResult::Created : PersistentKeyLoadResult::Error;
#endif
}

bool load_target_installer_code(CommissioningCrypto& crypto, Key32& out) {
    out.fill(0);
#if !GS_HIL_BUILD && !GS_HIL_CONTROL && !GS_HIL_COMMISSIONING && !GS_BAT_C8_FIXTURE_SECURITY && !GS40_TEST_ONLY_CLOUDSYNC_BUILD
#if !defined(CONFIG_SECURE_BOOT) || !defined(CONFIG_SECURE_FLASH_ENC_ENABLED)
    return false;
#endif
#endif
    nvs_handle_t handle = 0;
#if GS_BAT_C8_FIXTURE_SECURITY || GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (nvs_open("gs_factory", NVS_READONLY, &handle) != ESP_OK) return false;
#else
    if (nvs_open("gs_factory", NVS_READWRITE, &handle) != ESP_OK) return false;
#endif
    std::size_t length = out.size();
    const auto read = nvs_get_blob(handle, "install_code", out.data(), &length);
    if (read == ESP_OK) {
        nvs_close(handle);
        if (length == out.size() &&
            !std::all_of(out.begin(), out.end(), [](std::uint8_t byte) { return byte == 0; }))
            return true;
        crypto.secure_zero(out.data(), out.size());
        return false;
    }
#if GS_HIL_BUILD || GS_HIL_CONTROL || GS_HIL_COMMISSIONING
    if (read == ESP_ERR_NVS_NOT_FOUND &&
        crypto.random_bytes(out.data(), out.size()) &&
        nvs_set_blob(handle, "install_code", out.data(), out.size()) == ESP_OK &&
        nvs_commit(handle) == ESP_OK) {
        nvs_close(handle);
        nvs_handle_t verify = 0;
        if (nvs_open("gs_factory", NVS_READONLY, &verify) != ESP_OK) {
            crypto.secure_zero(out.data(), out.size());
            return false;
        }
        Key32 checked{};
        length = checked.size();
        const bool saved = nvs_get_blob(verify, "install_code", checked.data(),
                                        &length) == ESP_OK && length == checked.size() &&
                           crypto.constant_time_equal(out.data(), checked.data(), out.size());
        nvs_close(verify);
        crypto.secure_zero(checked.data(), checked.size());
        if (!saved) crypto.secure_zero(out.data(), out.size());
        return saved;
    }
#else
    // No production generation: an unrecorded code could not match the QR.
    (void)crypto;
#endif
    nvs_close(handle);
    crypto.secure_zero(out.data(), out.size());
    return false;
}

}  // namespace gs::security
