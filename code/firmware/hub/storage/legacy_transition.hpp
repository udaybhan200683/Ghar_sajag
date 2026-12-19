#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gs::hub::storage {

// The slot observer supplies the verified ESP application digest only when
// the other canonical OTA image is eligible or is the verified failed peer on rollback. Missing evidence keeps stores closed.
enum class LegacyTransitionBoot { RecoveryOnly, CompatiblePair };

inline LegacyTransitionBoot legacy_transition_boot(
        const char (&qualified)[65], const std::array<std::uint8_t,32>* verified_peer) {
    if (!verified_peer) return LegacyTransitionBoot::RecoveryOnly;
    constexpr char hex[] = "0123456789abcdef";
    for (std::size_t i=0; i<verified_peer->size(); ++i) {
        const auto byte=(*verified_peer)[i];
        if (qualified[2*i]!=hex[byte >> 4] || qualified[2*i+1]!=hex[byte & 15])
            return LegacyTransitionBoot::RecoveryOnly;
    }
    return LegacyTransitionBoot::CompatiblePair;
}

template<class Start>
LegacyTransitionBoot start_after_legacy_transition(
        const char (&qualified)[65], const std::array<std::uint8_t,32>* verified_peer, Start start) {
    const auto mode = legacy_transition_boot(qualified, verified_peer);
    if (mode == LegacyTransitionBoot::CompatiblePair) start();
    return mode;
}

} // namespace gs::hub::storage
