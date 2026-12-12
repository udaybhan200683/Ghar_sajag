#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace gs::hub::target {

// The read-only status line shares USB Serial/JTAG with the authenticated
// bootstrap envelope. Recognize only this exact, bounded line before treating
// four input bytes as the binary envelope length.
constexpr bool gs40_test_only_fixture_status_prefix(
    const std::array<std::uint8_t, 4>& prefix) {
    return prefix[0] == 'F' && prefix[1] == 'I' &&
           prefix[2] == 'X' && prefix[3] == 'T';
}

constexpr bool gs40_test_only_fixture_status_tail(
    const std::array<std::uint8_t, 11>& tail) {
    constexpr std::string_view expected = "URE_STATUS\n";
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (tail[i] != static_cast<std::uint8_t>(expected[i])) return false;
    }
    return true;
}

constexpr bool gs40_test_only_fixture_status_command(
    const std::array<std::uint8_t, 4>& prefix,
    const std::array<std::uint8_t, 11>& tail) {
    return gs40_test_only_fixture_status_prefix(prefix) &&
           gs40_test_only_fixture_status_tail(tail);
}

// The authenticated fixture envelope and initialized Wi-Fi radio are local
// Hub prerequisites. A working station route and authenticated signed time
// are separate CloudSync prerequisites and must not disable local Node service.
constexpr bool gs40_test_only_local_hub_start_allowed(
    bool authenticated_config_ready, bool wifi_driver_ready) {
    return authenticated_config_ready && wifi_driver_ready;
}

constexpr bool gs40_test_only_cloud_bootstrap_ready(
    bool authenticated_config_ready, bool station_connected,
    bool authenticated_time_ready) {
    return authenticated_config_ready && station_connected && authenticated_time_ready;
}

}  // namespace gs::hub::target
