#pragma once

#include "firmware/common/security/association_persistence.hpp"
#include "firmware/node/runtime/node_runtime.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace gs::node {

// Bounded metadata codec reused inside the journal's authenticated encrypted
// root extension. No inventory rows are accepted by these metadata helpers.
bool encode_node_recovery_metadata(const NodeRuntimeRecoveryState&, security::Bytes&);
bool decode_node_recovery_metadata(const security::Bytes&, NodeRuntimeRecoveryState&);

// Exact bounded row codec shared by snapshot and flash inventory. Authority
// authentication belongs to the enclosing selected record, not this codec.
bool encode_node_inventory_row(const DomainEvent&, security::Bytes&);
bool decode_node_inventory_row(const security::Bytes&, const std::string&, DomainEvent&);

enum class NodeRecoverySaveStatus { Committed, RetryableIo, IntegrityFailure, Rejected };

enum class NodeRecoveryLoadStatus { Missing, Ready, Corrupt, IoError };

// Version 3 keeps every retained business event inside the radio retry set.
// Version 4 stores retained inventory independently so a bounded radio window
// can be refilled without truncating accepted EventKeys. Version 5 adds a
// bounded activity checkpoint; version 6 binds its monotonic values to their
// source boot session. Version 7 carries first-Motion association and immutable
// optional aggregation-policy values. V4-V7 remain candidates; deployed v3
// stays the default.
enum class NodeRecoveryFormat : std::uint8_t {
    LegacyCoupledV3 = 3,
    IndependentInventoryV4 = 4,
    IndependentInventoryActivityV5 = 5,
    IndependentInventoryActivityProvenanceV6 = 6,
    IndependentInventoryActivityBindingV7 = 7,
};

struct NodeRecoveryLoad {
    NodeRecoveryLoadStatus status{NodeRecoveryLoadStatus::Missing};
    std::uint64_t generation{0};
    std::optional<NodeRuntimeRecoveryState> state;
    std::uint8_t format_version{0};
};

// The owner must commit a new snapshot before exposing a newly accepted event
// to radio, and after retiring an ACK. The legacy v3 writer remains default;
// v4 is an opt-in authenticated retained-inventory / bounded-TX-window
// candidate. A failed commit leaves the earlier snapshot in place and must be
// treated as a storage fault. Physical power-cut behavior remains separate.
class NodeRecoveryRepository {
public:
    NodeRecoveryRepository(security::CommissioningCrypto& crypto,
                           security::SecurityBlobStore& store,
                           const security::Key32& protected_wrapping_key,
                           std::string home_id, std::string hub_id,
                           std::string node_id,
                           NodeRecoveryFormat format = NodeRecoveryFormat::LegacyCoupledV3);
    ~NodeRecoveryRepository();
    NodeRecoveryRepository(const NodeRecoveryRepository&) = delete;
    NodeRecoveryRepository& operator=(const NodeRecoveryRepository&) = delete;

    NodeRecoveryLoad load();
    bool save(const NodeRuntimeRecoveryState& state);
    NodeRecoverySaveStatus last_save_status() const { return last_save_status_; }
    // Rebind an already authenticated snapshot to a newly commissioned Hub
    // in the same Home. The caller must have decrypted the prior snapshot
    // with the prior Hub binding and preserved its ciphertext before calling.
    bool rebind_from_authenticated_previous(
        const NodeRuntimeRecoveryState& state, std::uint64_t previous_generation,
        const security::Bytes& previous_ciphertext,
        const std::string& previous_home_id, const std::string& previous_hub_id);
    // Explicit GS-117 development-fixture path. The caller must authenticate
    // and retain the previous snapshot, prove it contains only disposable
    // TEST_ONLY motion records, and pass its exact ciphertext. This writes an
    // empty checkpoint under the newly commissioned Home without erasing NVS.
    bool initialize_after_gs117_fixture_data_retirement(
        const NodeRuntimeRecoveryState& retired_state,
        const NodeRuntimeRecoveryState& fresh_state,
        std::uint64_t previous_generation,
        const security::Bytes& previous_ciphertext,
        const std::string& previous_home_id,
        const std::string& previous_hub_id);

private:
    // At most one bounded snapshot. Resolve it before accepting a changed
    // publication after an uncertain storage response.
    std::optional<NodeRuntimeRecoveryState> uncertain_publication_;
    bool save_once(const NodeRuntimeRecoveryState& state);
    NodeRecoverySaveStatus last_save_status_{NodeRecoverySaveStatus::Rejected};
    bool valid(const NodeRuntimeRecoveryState& state) const;
    security::CommissioningCrypto& crypto_;
    security::SecurityBlobStore& store_;
    security::Key32 wrapping_key_{};
    std::string home_id_;
    std::string hub_id_;
    std::string node_id_;
    NodeRecoveryFormat format_;
};

}  // namespace gs::node
