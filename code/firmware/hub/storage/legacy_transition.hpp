#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gs::hub::storage {

using TransitionImageDigest = std::array<std::uint8_t, 32>;

enum class TransitionImageState {
    Unknown,
    Trial,
    Confirmed,
    EngineeringSelected,
    Failed
};

struct TransitionImage {
    TransitionImageState state{TransitionImageState::Unknown};
    bool verified{false};
    TransitionImageDigest digest{};
};

enum class LegacyTransitionBoot { RecoveryOnly, CompatiblePair };

inline bool matches_transition_successor(const char (&qualified)[65],
                                         const TransitionImageDigest& digest) {
    constexpr char hex[] = "0123456789abcdef";
    for (std::size_t i = 0; i < digest.size(); ++i) {
        if (qualified[2 * i] != hex[digest[i] >> 4] ||
            qualified[2 * i + 1] != hex[digest[i] & 15]) return false;
    }
    return true;
}

// This decision concerns compatibility of the actual application bytes in
// the two slots. Selector state by itself cannot identify the installed
// reader. A copy of the running transition image avoids mutual hash pins.
inline LegacyTransitionBoot legacy_transition_boot(const char (&qualified)[65],
        const TransitionImage& running, const TransitionImage& peer) {
    if (!running.verified || !peer.verified ||
        (running.digest != peer.digest && !matches_transition_successor(qualified, peer.digest)))
        return LegacyTransitionBoot::RecoveryOnly;

    const bool running_selected = running.state == TransitionImageState::Confirmed ||
                                  running.state == TransitionImageState::EngineeringSelected;
    const bool peer_selected = peer.state == TransitionImageState::Confirmed ||
                               peer.state == TransitionImageState::EngineeringSelected;
    if (peer_selected && (running_selected || running.state == TransitionImageState::Trial))
        return LegacyTransitionBoot::CompatiblePair;
    // Following rollback, the surviving image can recover the common format.
    // Failed peer bytes must still identify a qualified reader. This path
    // does not assert that another automatic rollback is available.
    if (running_selected && peer.state == TransitionImageState::Failed)
        return LegacyTransitionBoot::CompatiblePair;
    return LegacyTransitionBoot::RecoveryOnly;
}

template<class Start>
LegacyTransitionBoot start_after_legacy_transition(const char (&qualified)[65],
        const TransitionImage& running, const TransitionImage& peer, Start start) {
    const auto mode = legacy_transition_boot(qualified, running, peer);
    if (mode == LegacyTransitionBoot::CompatiblePair) start();
    return mode;
}

} // namespace gs::hub::storage
