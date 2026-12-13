"""Run the ESP32 registry lookup and Final publication bodies on the host."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest


CODE = Path(__file__).resolve().parents[2]
HUB = CODE / "firmware/hub"


class RegistryConcurrencyTest(unittest.TestCase):
    def test_final_replacement_preserves_concurrent_enrollment_lookup(self):
        source = (HUB / "target/esp32/hub_security_link.cpp").read_text()
        lookup = source[source.index("bool HubSecurityLink::resolve_enrollment_binding("):
                        source.index("std::vector<HubSecurityLink::Mac> HubSecurityLink::enrolled_macs")]
        binding = source[source.index("const security::CommissioningBinding* HubSecurityLink::binding_for("):
                         source.index("bool HubSecurityLink::expected_source(")]
        final = source.split("if (message->kind == security::wire::Kind::RejoinFinal)", 1)[1]
        assignment = final.index("registry_ = std::move(candidate);")
        block = final[final.rindex("{", 0, assignment):final.index("}", assignment) + 1]
        driver = r"""
#include "firmware/hub/commissioning/registry/node_registry.hpp"
#include "firmware/common/security/commissioning_protocol.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <memory>
#include <mutex>
#include <thread>
namespace gs::hub {
struct HubSecurityLink {
    std::string home_id_ = "home", hub_id_ = "hub";
    std::unique_ptr<NodeRegistry> registry_;
    std::vector<security::CommissioningBinding> bindings_;
    mutable std::mutex enrollment_publication_mutex_;
    bool faulted() const { return false; }
    const security::CommissioningBinding* binding_for(const std::string&) const;
    bool resolve_enrollment_binding(const std::string&, const std::string&,
                                    transport::RetirementEnrollmentBinding&) const;
    void publish(std::unique_ptr<NodeRegistry> candidate) PUBLICATION
};
LOOKUP
BINDING
}
int main() {
    using namespace gs::hub;
    HubSecurityLink link;
    EnrolledNode node;
    node.device_id = "physical"; node.logical_id = "bedroom";
    node.home_id = "home"; node.hub_id = "hub";
    node.room = "bedroom"; node.function = "motion";
    node.radio_mac[0] = 1; node.p256_public_key[0] = 4;
    NodeRegistry initial("home", "hub", 10, 10);
    assert(initial.enroll(node) == RegistryResult::Accepted);
    const auto enrolled = initial.find(node.device_id);
    assert(enrolled);
    std::array<std::uint8_t, 32> digest{}; digest[0] = 42;
    assert(initial.set_enrollment_slot_digest(enrolled->enrollment_slot, digest));
    const auto snapshot = initial.snapshot();
    gs::security::CommissioningBinding binding;
    binding.device_id = node.device_id; binding.logical_id = node.logical_id;
    binding.home_id = node.home_id; binding.hub_id = node.hub_id;
    binding.device_public_key = node.p256_public_key;
    link.bindings_.push_back(binding);
    const auto replace = [&](unsigned session) {
        auto candidate = std::make_unique<NodeRegistry>("home", "hub", 10, 10);
        assert(candidate->restore(snapshot));
        assert(candidate->rejoin(node.device_id, node.radio_mac, session) ==
               RegistryResult::Accepted);
        link.publish(std::move(candidate));
    };
    replace(1);
    std::atomic<bool> done{false};
    std::atomic<unsigned> reads{0};
    std::thread reader([&] {
        do {
            gs::transport::RetirementEnrollmentBinding out;
            assert(link.resolve_enrollment_binding(node.device_id, node.logical_id, out));
            assert(out.digest == digest && out.slot == enrolled->enrollment_slot &&
                   out.generation == enrolled->enrollment_generation);
            assert(!link.resolve_enrollment_binding(node.device_id, "other-room", out));
            ++reads;
        } while (!done);
    });
    while (!reads) std::this_thread::yield();
    for (unsigned session = 2; session < 4000; ++session) replace(session);
    const auto before_last_read = reads.load();
    while (reads == before_last_read) std::this_thread::yield();
    done = true;
    reader.join();
    assert(reads > 1);
}
"""
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / "registry.cpp"
            program.write_text(driver.replace("PUBLICATION", block).replace(
                "LOOKUP", lookup).replace("BINDING", binding))
            binary = program.with_suffix("")
            subprocess.run(
                [os.environ.get("CXX", "g++"), "-std=c++17", "-pthread",
                 "-O0", "-g1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                 "-fno-pie", "-no-pie", "-I", str(CODE),
                 "-I", str(CODE / "firmware/common/shared/include"),
                 "-I", str(CODE / "firmware/node"), str(program),
                 str(HUB / "commissioning/registry/node_registry.cpp"), "-o", str(binary)],
                check=True, timeout=180,
            )
            subprocess.run([str(binary)], check=True, timeout=30,
                           env={**os.environ, "UBSAN_OPTIONS": "halt_on_error=1"})


if __name__ == "__main__":
    unittest.main()
