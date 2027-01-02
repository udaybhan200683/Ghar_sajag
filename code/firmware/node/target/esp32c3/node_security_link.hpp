#pragma once

#include "firmware/common/security/association_persistence.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include "firmware/common/security/commissioning_wire.hpp"
#include "firmware/common/security/nvs_association_blob_store.hpp"
#include "firmware/common/security/psa_commissioning_crypto.hpp"
#include "firmware/common/security/runtime_frame_security.hpp"
#include "firmware/common/security/target_identity_signer.hpp"
#include "firmware/node/storage/node_recovery_persistence.hpp"
#include "firmware/node/target/esp32c3/gs117_reassociation_status.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#if GS_C3_FLASH_JOURNAL_CANDIDATE
#include "firmware/node/target/esp32c3/node_journal_partition.hpp"
#endif

namespace gs::node::target {

// The Node's target radio owner calls this service. It never trusts a MAC by
// itself: an unpaired offer needs the QR installation-code MAC and a matching
// private-key proof; a paired boot needs authenticated rejoin before traffic.
class NodeSecurityLink {
public:
    using Mac = std::array<std::uint8_t, 6>;
    struct Outbound {
        Mac destination{};
        security::wire::Message message;
    };

    NodeSecurityLink();
    ~NodeSecurityLink();
    NodeSecurityLink(const NodeSecurityLink&) = delete;
    NodeSecurityLink& operator=(const NodeSecurityLink&) = delete;

    // NVS must already be initialized and session must be durably allocated.
    // Missing association opens one bounded first-boot commissioning window.
    bool initialize(const Mac& physical_mac, std::uint64_t session,
                    std::uint64_t now_ms);
    // Narrow reassociation path for the owner-approved GS-117 physical
    // TEST_ONLY fixture. It reuses NodeCommissioning proof-of-possession and
    // never changes the stored binding until the authenticated ACK arrives.
    Gs117ReassociationStatus begin_gs117_test_reassociation(
        const std::string& expected_hub_id, std::uint64_t now_ms);
    // Owner-approved development-fixture path for a fresh TEST_ONLY pairing.
    // It preserves the encrypted prior association/recovery blobs, advances
    // the association tombstone generation, and pins commissioning to the
    // identified physical S3 and Bedroom motion role.
    Gs117FreshCommissioningStatus begin_gs117_test_fresh_commissioning(
        const std::string& expected_hub_id, std::uint64_t now_ms);
    bool commissioning() const { return phase_ == Phase::Commissioning; }
    std::optional<Outbound> initial_message();
    std::optional<Outbound> accept(const Mac& source, const std::uint8_t* packet,
                                    std::size_t length, std::uint64_t now_ms);
    bool ready() const { return phase_ == Phase::Ready; }
    bool faulted() const { return phase_ == Phase::Fault; }
    const security::CommissioningBinding* binding() const {
        return binding_ ? &*binding_ : nullptr;
    }
    const Mac& hub_mac() const { return hub_mac_; }
    security::RuntimeFrameSecurity* frames() { return frames_.get(); }
    bool health_ack_supported() const { return health_ack_supported_; }
    bool activity_policy_supported() const { return activity_policy_supported_; }
    bool pinned_v2() const { return pinned_v2_; }
    bool challenge_seen() const { return challenge_seen_; }
    std::uint8_t rejoin_version() const { return rejoin_version_; }
    std::uint64_t session() const { return session_; }
    bool start_rejoin(std::uint64_t session, std::uint8_t version = 2);
    std::optional<Outbound> fallback_to_v1();
#if GS_C3_FLASH_JOURNAL_CANDIDATE
    bool prepare_flash_inventory();
    NodeInventory* flash_inventory() { return flash_journal_.get(); }
#endif
    bool restore_recovery(node::NodeRuntime& runtime, Milliseconds now_ms);
    bool persist_recovery(node::NodeRuntime& runtime);
    bool persistence_retryable() const {
#if GS_C3_FLASH_JOURNAL_CANDIDATE
        return !faulted() && (!flash_prepared_ ? recovery_load_retryable_ :
            (flash_journal_ && flash_journal_->last_failure()==node::JournalFailure::RetryableIo));
#else
        return !faulted() && (recovery_load_retryable_ ||
            (recovery_repository_ && recovery_repository_->last_save_status() ==
                node::NodeRecoverySaveStatus::RetryableIo));
#endif
    }
    bool retirement_report_key(security::Key32& out);
    bool fragment_retirement_report(
        const transport::NodeRetirementReportV1& report,
        transport::RetirementFragmentSet& fragments);

private:
    bool recovery_load_retryable_{false};
    enum class Phase { Uninitialized, Commissioning, Rejoining, Ready, Fault };
    std::optional<Outbound> begin_rejoin();
    std::optional<Outbound> reply(const Mac& destination,
                                   const security::wire::Message& message);
    bool matching_hub(const Mac& source) const;

    security::TargetIdentitySigner identity_{"node", 0x7001};
    security::PsaCommissioningCrypto crypto_{identity_};
    security::NvsAssociationBlobStore store_;
    security::NvsPreviousAssociationBlobStore previous_store_;
    security::NvsNodeRecoveryBlobStore recovery_store_;
    security::NvsPreviousNodeRecoveryBlobStore previous_recovery_store_;
#if GS_C3_FLASH_JOURNAL_CANDIDATE
    NodeJournalPartition journal_partition_;
    security::NvsBoundedSecurityBlobStore journal_roots_{"gs_node", "journal_root",
        GS_C3_ACTIVITY_CHECKPOINT_CANDIDATE ? 1180U : 256U};
    std::unique_ptr<NodeFlashJournal> flash_journal_;
    bool flash_prepared_{false};
#endif
    security::Key32 wrapping_key_{};
    security::Key32 recovery_key_{};
    std::unique_ptr<security::AssociationRepository> repository_;
    std::unique_ptr<node::NodeRecoveryRepository> recovery_repository_;
    std::optional<security::CommissioningBinding> binding_;
    std::unique_ptr<security::NodeCommissioning> commissioning_;
    std::unique_ptr<security::NodeRejoin> rejoin_;
    std::unique_ptr<security::RuntimeFrameSecurity> frames_;
    security::wire::Assembler assembler_;
    Mac hub_mac_{};
    std::string physical_id_;
    std::uint64_t session_{0};
    std::uint8_t rejoin_version_{2};
    bool pinned_v2_{false};
    bool health_ack_supported_{false};
    bool activity_policy_supported_{false};
    bool challenge_seen_{false};
    bool test_reassociation_pending_{false};
    bool test_fresh_commissioning_pending_{false};
    std::string expected_reassociation_hub_id_;
    Phase phase_{Phase::Uninitialized};
};

}  // namespace gs::node::target
