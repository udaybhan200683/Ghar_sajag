#include "firmware/hub/storage/legacy_transition.hpp"
#include <cassert>
using namespace gs::hub::storage;
int main() {
    constexpr char pin[]="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    std::array<std::uint8_t,32> peer{};
    peer.fill(0xaa);
    assert(legacy_transition_boot(pin,nullptr)==LegacyTransitionBoot::RecoveryOnly);
    assert(legacy_transition_boot(pin,&peer)==LegacyTransitionBoot::CompatiblePair);
    for (auto& byte : peer) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            byte ^= 1U << bit;
            assert(legacy_transition_boot(pin,&peer)==LegacyTransitionBoot::RecoveryOnly);
            byte ^= 1U << bit;
        }
    }
}
