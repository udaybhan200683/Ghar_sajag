#pragma once

#include "firmware/common/security/commissioning_wire.hpp"
#include "firmware/common/security/nvs_association_blob_store.hpp"
#include "firmware/common/security/psa_commissioning_crypto.hpp"
#include "firmware/common/security/runtime_frame_security.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include "firmware/common/security/target_identity_signer.hpp"
#include "firmware/hub/commissioning/registry/registry_persistence.hpp"
#include "firmware/hub/storage/journal.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace gs::hub::target {

enum class SecurityFreshness { FreshInstallation, ExistingInstallation, Ambiguous };

class HubSecurityLink {
public:
    using Mac = std::array<std::uint8_t, 6>;
    static constexpr std::size_t kInstalledCapacity = 10;
    struct ExpectedNode {
        Mac radio_mac{};
        std::string device_id;
        security::P256PublicKey public_key{};
        security::Key32 installer_code{};
        std::string logical_id;
        std::string room;
        std::string function;
    };
    struct Outbound {
        Mac destination{};
        security::wire::Message message;
    };
    struct Removal {
        RegistryResult result{RegistryResult::UnknownDevice};
        Mac radio_mac{};
        std::string logical_id;
        bool access_stopped{false};
    };
    struct ReplacedNode {
        Mac radio_mac{};
        std::string logical_id;
    };

    HubSecurityLink();
    ~HubSecurityLink();
    HubSecurityLink(const HubSecurityLink&) = delete;
    HubSecurityLink& operator=(const HubSecurityLink&) = delete;
    bool initialize(const Mac& hub_mac,
                    const std::string& signed_test_fixture_home_id = {});
    SecurityFreshness installation_freshness() const { return freshness_; }
    bool durable_storage_key(security::Key32& out);
    bool event_journal_key(security::Key32& out);
    // Exposes only the identity-table digest after an authenticated GSRG2
    // Activated record has been restored.
    bool authenticated_enrollment_table_digest(
        std::array<std::uint8_t, 32>& out) const;
    security::CommissioningCrypto& commissioning_crypto() { return crypto_; }
    // Attach the existing bounded encrypted event journal using a key derived
    // from this Hub/Home wrapping key. Failure keeps event admission closed.
    bool attach_event_journal(hub::HubJournal& journal,
                              hub::JournalSlotStore& store,
                              void (*recovery_cooperate)() = nullptr);
    std::optional<Outbound> begin_commissioning(const ExpectedNode& exact,
                                                 std::uint64_t now_ms);
    std::optional<Outbound> begin_replacement(const std::string& old_device_id,
                                               const ExpectedNode& exact,
                                               std::uint64_t now_ms);
    std::optional<Outbound> accept(const Mac& source, const std::uint8_t* packet,
                                    std::size_t length, std::uint64_t now_ms,
                                    bool existing_rejoin_only=false);
    std::optional<Mac> expire_candidate(std::uint64_t now_ms);
    std::optional<Mac> cancel_degraded_pending();
    // Called only by the Hub owner after a locally authorized service request.
    // The revocation/quarantine snapshot commits before live access is cut off.
    Removal remove_node(const std::string& device_id);
    std::optional<ReplacedNode> take_replaced_node();
    const hub::EnrolledNode* ready_node(const Mac& source) const;
    security::RuntimeFrameSecurity* frames_for(const Mac& source);
    bool health_ack_supported(const Mac& source) const;
    bool activity_policy_supported(const Mac& source) const;
    bool retirement_report_key(const Mac& source, security::Key32& out);
    bool retirement_enrollment_binding(
        const Mac& source, transport::RetirementEnrollmentBinding& out);
    // Resolve ownership only through the active persisted registry record.
    // The claimed logical ID is checked for consistency and never selects a slot.
    bool resolve_enrollment_binding(
        const std::string& physical_device_id, const std::string& claimed_logical_id,
        transport::RetirementEnrollmentBinding& out) const;
    std::vector<Mac> enrolled_macs() const;
    const std::string& home_id() const { return home_id_; }
    const std::string& hub_id() const { return hub_id_; }
    security::IdentitySigner& registered_identity_signer() { return identity_; }
    // The cloud network worker may read the terminal fault state while the
    // owner task records it. The registry and session tables remain owner-only.
    bool faulted() const { return faulted_.load(std::memory_order_acquire); }

private:
    struct PendingRejoin {
        security::CommissioningBinding binding;
        security::HubRejoin protocol;
        bool committed{false};
        PendingRejoin(security::CommissioningCrypto& crypto,
                      const security::CommissioningBinding& value,
                      std::uint64_t last_session)
            : binding(value), protocol(crypto, binding, last_session) {}
    };
    struct ActiveSession {
        hub::EnrolledNode record;
        std::unique_ptr<security::RuntimeFrameSecurity> frames;
        std::uint32_t capabilities{0};
    };
    bool persist_candidate(hub::NodeRegistry& candidate,
                            const std::vector<security::CommissioningBinding>& bindings);
    std::optional<Outbound> reply(const Mac& destination,
                                   const security::wire::Message& message);
    const security::CommissioningBinding* binding_for(const std::string& device_id) const;
    bool expected_source(const Mac& source) const;
    std::optional<Outbound> open_commissioning(const ExpectedNode& exact,
                                               std::uint64_t now_ms,
                                               const std::string& replaced_device_id);

    security::TargetIdentitySigner identity_{"hub", 0x7001};
    security::PsaCommissioningCrypto crypto_{identity_};
    security::NvsRegistryBlobStore store_;
    security::Key32 wrapping_key_{};
    security::Key32 journal_key_{};
    security::P256PublicKey hub_public_key_{};
    hub::RegistryMigrationBarrier registry_migration_{};
    std::unique_ptr<hub::HubRegistryRepository> repository_;
    std::unique_ptr<hub::NodeRegistry> registry_;
    // CloudSync resolves enrollment on a different task. Serialize that lookup
    // with owner-task publication of the registry and its matching bindings.
    mutable std::mutex enrollment_publication_mutex_;
    std::vector<security::CommissioningBinding> bindings_;
    std::unique_ptr<security::HubCommissioning> commissioning_;
    std::optional<ExpectedNode> expected_;
    std::string replacing_device_id_;
    std::optional<ReplacedNode> replaced_node_;
    std::map<Mac, security::wire::Assembler> assemblers_;
    std::map<Mac, std::unique_ptr<PendingRejoin>> rejoining_;
    std::map<Mac, ActiveSession> active_;
    std::string home_id_;
    std::string hub_id_;
    std::uint64_t pairing_deadline_ms_{0};
    std::atomic<bool> faulted_{false};
    SecurityFreshness freshness_{SecurityFreshness::Ambiguous};
};

}  // namespace gs::hub::target
