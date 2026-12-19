#include "firmware/hub/storage/legacy_transition.hpp"

#include <cassert>
#include <iostream>

using namespace gs::hub::storage;

int main() {
    constexpr char pin[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    TransitionImage running{TransitionImageState::Confirmed, true, {}};
    running.digest.fill(0xbb);
    TransitionImage peer{TransitionImageState::Confirmed, true, {}};

    const auto check = [&](LegacyTransitionBoot expected) {
        unsigned starts = 0;
        for (unsigned boot = 0; boot < 2; ++boot) {
            assert(start_after_legacy_transition(pin, running, peer, [&] { ++starts; }) == expected);
        }
        assert(starts == (expected == LegacyTransitionBoot::CompatiblePair ? 2U : 0U));
    };

    check(LegacyTransitionBoot::RecoveryOnly);
    peer.digest = running.digest;
    check(LegacyTransitionBoot::CompatiblePair);
    peer.verified = false;
    check(LegacyTransitionBoot::RecoveryOnly);
    peer.verified = true;
    running.verified = false;
    check(LegacyTransitionBoot::RecoveryOnly);
    running.verified = true;

    // Exercise both the external Engineering updater and signed trial states.
    peer.state = running.state = TransitionImageState::EngineeringSelected;
    check(LegacyTransitionBoot::CompatiblePair);
    peer.state = TransitionImageState::Unknown;
    check(LegacyTransitionBoot::RecoveryOnly);
    peer.state = TransitionImageState::Trial;
    check(LegacyTransitionBoot::RecoveryOnly);
    running.state = TransitionImageState::Trial;
    peer.state = TransitionImageState::Confirmed;
    check(LegacyTransitionBoot::CompatiblePair);
    peer.state = TransitionImageState::Failed;
    check(LegacyTransitionBoot::RecoveryOnly);
    running.state = TransitionImageState::Confirmed;
    check(LegacyTransitionBoot::CompatiblePair);

    peer.digest.fill(0xaa);
    check(LegacyTransitionBoot::CompatiblePair);
    for (auto& byte : peer.digest) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            byte ^= 1U << bit;
            check(LegacyTransitionBoot::RecoveryOnly);
            byte ^= 1U << bit;
        }
    }

    // Stale positive or failed selector state cannot admit different bytes.
    peer.digest.fill(0xcc);
    for (const auto state : {TransitionImageState::Confirmed, TransitionImageState::Failed,
                             TransitionImageState::EngineeringSelected}) {
        peer.state = state;
        check(LegacyTransitionBoot::RecoveryOnly);
    }
    constexpr TransitionImageState states[] = {
        TransitionImageState::Unknown, TransitionImageState::Trial,
        TransitionImageState::Confirmed, TransitionImageState::EngineeringSelected,
        TransitionImageState::Failed
    };
    // Rows are running state and columns are peer state in the order above.
    constexpr bool allowed[5][5] = {
        {false, false, false, false, false},
        {false, false, true, true, false},
        {false, false, true, true, true},
        {false, false, true, true, true},
        {false, false, false, false, false}
    };
    unsigned combinations = 0;
    running.digest.fill(0xbb);
    for (unsigned row = 0; row < 5; ++row) {
        running.state = states[row];
        for (unsigned column = 0; column < 5; ++column) {
            peer.state = states[column];
            for (const bool running_verified : {false, true}) {
                running.verified = running_verified;
                for (const bool peer_verified : {false, true}) {
                    peer.verified = peer_verified;
                    for (const std::uint8_t value : {0xaa, 0xbb, 0xcc}) {
                        peer.digest.fill(value);
                        const bool ready = running_verified && peer_verified &&
                                           value != 0xcc && allowed[row][column];
                        check(ready ? LegacyTransitionBoot::CompatiblePair :
                                      LegacyTransitionBoot::RecoveryOnly);
                        ++combinations;
                    }
                }
            }
        }
    }
    std::cout << "GS117 legacy transition boot policy PASS combinations="
              << combinations << "\n";
}
