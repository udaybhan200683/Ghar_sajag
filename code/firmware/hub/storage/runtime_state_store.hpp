#pragma once
#include "storage/lifecycle_capacity.hpp"
#include "firmware/common/security/commissioning_crypto.hpp"
#include "gs/domain.hpp"
#include <array>
#include <mutex>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gs::hub { class HubRuntime; struct HubRuleDecisionIntent; struct HubRuleDecisionReceipt; struct CloudAuthorityBinding; }
namespace gs::hub::storage {
class DurableEventOutbox;
struct RetirementAuthorization;
struct BodyCompactionStats;
enum class ReclaimResult : std::uint8_t;
enum class IntentStreamKind : std::uint8_t { Context = 1, Full = 2, Compact = 3, Completed = 4 };
struct IntentStreamReference {
    std::uint8_t bank{0};
    std::uint32_t bytes{0};
    std::uint64_t records{0};
    security::Key32 digest{};
    bool operator==(const IntentStreamReference& other) const {
        return bank == other.bank && bytes == other.bytes && records == other.records && digest == other.digest;
    }
};
struct IntentStreamFrame {
    IntentStreamKind kind;
    security::Bytes plaintext;
};
class RuleIntentStream;
class RuleIntentLedger;
struct IntentStreamLimits {
    std::uint32_t maximum_bytes{0};
    std::uint32_t protected_bytes{0};
};
enum class IntentSelectionFailure : std::uint8_t {
    None,
    Preconditions,
    AdditionLedger,
    Capacity,
    CapacityStreamLimit,
    CapacityCompletionReserve,
    CapacityOrdinaryReserve,
    CapacityProtectedReserve,
    AppendPreparation,
    FrameAppend,
    SelectionEncoding,
    SelectionPublication,
    LedgerAdvance,
    AccountingMismatch
};
enum class IntentAdmissionFailure : std::uint8_t {
    None,
    InvalidObligation,
    StreamLimit,
    CompletionReserve,
    OrdinaryReserve,
    ProtectedReserve,
    SharedCapacity
};
struct IdentityOwnerEvidence {
    std::uint8_t enrollment_slot{0xff};
    std::uint32_t enrollment_generation{0};
    std::array<std::uint8_t, 32> binding_digest{};
    bool authenticated() const;
};
// Authenticated per-event context used to reproduce Hub-owned rule decisions
// when a committed event is replayed after interruption. It is sealed in the
// same identity row as the event digest; replay cannot rebind old work to a
// later Home or use a newer clock value.
struct IdentityDecisionAuthorityContext {
    std::string home_id;
    std::string hub_device_id;
    std::uint64_t ownership_epoch{0};
    EpochSeconds decided_at_utc{0};
    bool bound() const {
        return !home_id.empty() && !hub_device_id.empty() &&
               ownership_epoch != 0 && decided_at_utc > 0;
    }
    bool empty() const {
        return home_id.empty() && hub_device_id.empty() &&
               ownership_epoch == 0 && decided_at_utc == 0;
    }
};
// Bounded context dictionary reconstructed from authenticated GIC3 rows.
// Decision time remains independently bound in each identity record.
struct IdentityAuthorityContextEntry {
    std::uint8_t id{0};
    std::string source_id;
    std::string physical_device_id;
    std::uint64_t origin_session{0};
    IdentityOwnerEvidence owner{};
    std::string home_id;
    std::string hub_device_id;
    std::uint64_t ownership_epoch{0};
};
// Versioned evidence reconstructed from the authenticated selected identity and
// checkpoint. The identity digest remains available independently of the body.
struct SemanticInputProof {
    std::uint32_t version{1};
    std::uint64_t event_ordinal{0};
    std::uint64_t checkpoint_boundary{0};
    std::string canonical_event_key;
    IdentityOwnerEvidence owner;
    IdentityDecisionAuthorityContext authority;
    std::optional<std::uint16_t> local_minute;
    security::Key32 payload_digest{};
    security::Key32 checkpoint_digest{};
};
#ifndef ESP_PLATFORM
// Host-only versioned semantic-completion evidence. It is derived only from
// the selected authenticated identity, reducer checkpoint and intent root; it
// cannot authorize a backend COMMITTED receipt or production retirement.
struct HostSemanticLocalCompletionProof {
    std::uint32_t version{1};
    std::string selected_decision_id;
    bool selected_decision_completed{false};
    std::uint64_t event_ordinal{0};
    std::string canonical_event_key;
    std::uint64_t checkpoint_boundary{0};
    IdentityOwnerEvidence node_owner{};
    IdentityDecisionAuthorityContext decision_authority{};
    security::Key32 input_payload_digest{};
    security::Key32 selected_decision_payload_digest{};
    security::Key32 selected_checkpoint_digest{};
    std::optional<IntentStreamReference> selected_intents;
    security::Key32 proof_digest{};
};
#endif
struct IdentityCompactionRecord {
    std::string event_key;
    std::uint64_t original_ordinal{0};
    std::uint32_t encoded_bytes{0};
    std::optional<std::uint16_t> local_minute;
    security::Key32 payload_digest{};
    IdentityOwnerEvidence owner{};
    IdentityDecisionAuthorityContext decision_authority{};
    std::uint16_t authority_encoded_bytes{0};
};
struct IdentityReplayFenceSummary {
    std::string physical_device_id;
    std::string source_id;
    std::uint64_t origin_session{0};
    std::uint64_t durable_admission_highwater{0};
    std::uint8_t enrollment_slot{0xff};
    std::uint32_t enrollment_generation{0};
    std::array<std::uint8_t,32> owner_binding_digest{};
};
enum class IdentityCompactionDisposition : std::uint8_t { Retain, Fenced, Revoked, Blocked };
enum class IdentityReplayFenceDisposition : std::uint8_t { Retain, Superseded, Invalid };
struct IdentityCompactionPlan {
    std::uint64_t source_records{0};
    std::uint32_t source_bytes{0};
    std::uint64_t retained_records{0};
    std::uint64_t fenced_records{0};
    std::uint64_t revoked_records{0};
    std::uint64_t blocked_records{0};
    std::uint32_t candidate_record_bytes{0};
    // During planning this is the record-only lower bound. A compaction run
    // raises it to candidate bytes plus the enforced free-space reserve.
    std::uint32_t minimum_temporary_bytes{0};
    std::uint32_t temporary_safety_reserve_bytes{0};
    std::uint32_t semantic_root_bytes{0};
    // Authenticated fingerprints of the exact source head and ordered future
    // retained-row stream. These are planning evidence, not publication roots.
    security::Key32 source_head_digest{};
    security::Key32 candidate_digest{};
    std::array<IdentityReplayFenceSummary, 10> replay_fences{};
    std::uint8_t replay_fence_count{0};
    std::uint8_t authority_context_count{0};
    std::uint64_t authority_context_references{0};
    std::uint64_t authority_context_saved_bytes{0};
    bool complete{false};
};
using IdentityCompactionClassifier = IdentityCompactionDisposition (*)(
    void*, const IdentityCompactionRecord&);
using IdentityCompactionRetainedVisitor = bool (*)(
    void*, const IdentityCompactionRecord&);
using IdentityReplayFenceClassifier = IdentityReplayFenceDisposition (*)(
    void*, const IdentityReplayFenceSummary&);
using IdentityCompactionAuthorityValidator = bool (*)(void*);
// All files belong to the SAME serialized LittleFS writer as the event log.
// replace is atomic old-or-new with a durability barrier; append_sync may tear.
class RuntimeStateFiles {
public:
    virtual ~RuntimeStateFiles() = default;
    virtual bool state_size(const char* name, bool& found, std::uint32_t& size) = 0;
    virtual bool state_read(const char* name, std::uint32_t offset,
                           std::uint8_t* out, std::size_t size) = 0;
    virtual bool state_append_sync(const char* name, const security::Bytes& data) = 0;
    virtual bool state_replace(const char* name, const security::Bytes& data) = 0;
    virtual bool state_truncate(const char* name, std::uint32_t size) = 0;
    // Identity generation staging primitives. Capacity is filesystem free
    // space from the backing adapter, not a logical quota estimate.
    virtual bool state_capacity(std::uint64_t& total, std::uint64_t& used) = 0;
    virtual bool state_remove(const char* name) = 0;
    virtual bool state_sync(const char* name) = 0;
};

class RuntimeStateStore {
public:
    static constexpr std::size_t maximum_checkpoint_bytes = 64U * 1024U;
    // Candidate byte budget, not an identity expiration/event-count policy.
    // The former 1 MiB cap rejected the modeled six-node compound HIGH
    // envelope at 5,284 events while ordinary events were preserving the
    // protected identity reserve. The 1.5 MiB value is the current bounded
    // candidate quota, not a qualified 6,550-event maximum: the max-field
    // HubRuntime fixture measures 285 B per row, so 6,550 inputs plus 32
    // source-backed carry-in identities require 1,875,870 B. Keep this
    // product quota until a separately qualified format/layout decision.
    static constexpr std::uint32_t maximum_identity_bytes = 1536U * 1024U;
    static constexpr std::uint32_t minimum_compaction_safety_reserve_bytes = 16U * 1024U;
    RuntimeStateStore(RuntimeStateFiles&, security::CommissioningCrypto&, const security::Key32&,
                      bool semantic_candidate_allowed = false);
    ~RuntimeStateStore();
    // The argument is the outbox publication high-water mark, not the count of
    // physical bodies currently retained. A durable reducer checkpoint may
    // cover bodies that a later lifecycle phase safely retires.
    using InitialEmptyValidator = bool (*)(void*);
    bool recover(std::uint64_t published_event_highwater,
                 InitialEmptyValidator = nullptr, void* context = nullptr);
    // Exclusive startup inspection. Never truncates or cleans source files.
    // Only the exact dense, fully checkpointed selected inventory is supported.
    bool prepare_overlap_inventory(std::uint64_t published_event_highwater);
    bool overlap_inventory_current();
    // Read-only exact selected native initial inventory; no tail truncation or
    // candidate cleanup. Null event proves empty, otherwise exactly identity 1.
    bool inspect_initial(const DomainEvent*, security::Bytes& checkpoint,
                         bool& checkpoint_found, IdentityOwnerEvidence&);
    bool load_checkpoint(security::Bytes&, std::uint64_t& boundary, bool& found);
    bool save_checkpoint(const security::Bytes&, std::uint64_t boundary);
    // Candidate stream publication: append authenticated frames and select
    // their exact prefix in the same encrypted application checkpoint.
    // Production callers remain legacy until semantic and reader qualification.
    bool enable_rule_intent_stream(const security::Bytes&, std::uint64_t boundary,
        const std::vector<HubRuleDecisionIntent>&, IntentStreamLimits,
        bool semantic_candidate = false);
    bool save_checkpoint_with_rule_intents(const security::Bytes&, std::uint64_t boundary,
        const std::vector<HubRuleDecisionIntent>&);
    bool complete_rule_intent(const security::Bytes&, std::uint64_t boundary,
                              const HubRuleDecisionReceipt&,
                              IntentSelectionFailure* failure = nullptr);
    bool rule_intent_admission_workspace(const std::vector<HubRuleDecisionIntent>&,
        std::uint64_t& workspace, std::uint64_t& protected_consumed,
        std::uint8_t* failed_shared_charge = nullptr,
        IntentAdmissionFailure* failure = nullptr);
    bool lookup_rule_intent(const std::string&, HubRuleDecisionIntent&, bool& found, bool& completed);
    bool match_rule_intent(const HubRuleDecisionIntent&, bool& found, bool& exact, bool& completed);
    // Copy-on-write stream compaction. The old selected bank remains intact
    // until the reducer checkpoint selects and verifies the replacement.
    bool compact_rule_intent_stream();
    bool pending_rule_intents(std::size_t, std::vector<HubRuleDecisionIntent>&);
    bool has_pending_rule_intent_source(const std::string&, bool& pending);
    // Works on both target and host, including observations with no outputs.
    bool semantic_input_proof(const std::string& event_key, SemanticInputProof&);
    bool semantic_selection_active() const;

    bool verify_semantic_input_proof(const SemanticInputProof&);

#ifndef ESP_PLATFORM
    // Host-only diagnostic override for isolating temporal/runtime limits from
    // the production identity quota. It must be set before recovery and is
    // never available to target firmware.
    bool set_host_identity_limit_for_test(std::uint32_t bytes);
    // Produces a deterministic candidate proof only when the exact identity
    // and authority are selected beneath the authenticated reducer boundary.
    bool host_semantic_local_completion_proof(const HubRuleDecisionIntent& selected_intent,
        std::uint64_t expected_checkpoint_boundary, HostSemanticLocalCompletionProof&);
    bool verify_host_semantic_local_completion_proof(
        const HostSemanticLocalCompletionProof&);
#endif
    using IntentFrameVisitor = bool (*)(void*, std::uint64_t, IntentStreamKind,
                                        const security::Bytes&);
    bool visit_selected_intent_frames(IntentFrameVisitor, void*);
    std::optional<IntentStreamReference> selected_intent_reference() const;
    // Reconstructed selected-index allocation for resource qualification. This
    // excludes decoded worker batches and allocator overhead outside the index.
    std::size_t rule_intent_index_bytes() const;
    // Reserve the immediate identity/head/checkpoint workspace under the
    // existing single writer. Predictable refusal never publishes an identity.
    void bind_lifecycle_capacity(LifecycleCapacity& budget) {
        lifecycle_capacity_ = &budget;
        budget.identity_bytes = &bytes_;
        budget.intent_bytes = &intent_selected_bytes_;
        budget.future_intent_completion_bytes = &intent_completion_bytes_;
        budget.protected_intent_remaining_bytes = &intent_protected_remaining_bytes_;
        budget.intent_compaction_bytes = &intent_compaction_bytes_;
    }
    std::unique_lock<std::recursive_mutex> lock_lifecycle() const {
        return lifecycle_capacity_
            ? std::unique_lock<std::recursive_mutex>(lifecycle_capacity_->mutex)
            : std::unique_lock<std::recursive_mutex>();
    }
    bool admission_workspace(const DomainEvent&, std::uint64_t ordinal,
                             std::size_t checkpoint_size, std::uint64_t& bytes,
                             const IdentityDecisionAuthorityContext* = nullptr,
                             const IdentityOwnerEvidence* = nullptr);
    bool prepare_identity(const DomainEvent&, std::uint64_t ordinal,
                          std::optional<std::uint16_t> local_minute,
                          const IdentityOwnerEvidence* owner = nullptr,
                          const IdentityDecisionAuthorityContext* = nullptr);
    // Lossless binary EventKey row candidate. Automatic admission selects it
    // only under the owner-approved semantic candidate checkpoint; the legacy
    // source-COMMITTED writer remains on canonical-key rows.
    bool prepare_identity_compact_key_candidate(const DomainEvent&, std::uint64_t ordinal,
                          std::optional<std::uint16_t> local_minute,
                          const IdentityOwnerEvidence* owner = nullptr,
                          const IdentityDecisionAuthorityContext* = nullptr);
    bool identity_context(const EventKey&, std::uint64_t ordinal,
                          std::optional<std::uint16_t>& local_minute,
                          const DomainEvent* expected_event = nullptr,
                          IdentityDecisionAuthorityContext* = nullptr,
                          IdentityOwnerEvidence* owner = nullptr);
    // Finds exact retry identities independently of outbox body retention.
    // `payload_matches` is false when an authenticated key is reused with
    // different immutable event contents; callers must reject that conflict.
    bool lookup_identity(const DomainEvent&, std::uint64_t& ordinal,
                         std::optional<std::uint16_t>& local_minute,
                         bool& found, bool& payload_matches,
                         IdentityOwnerEvidence* owner = nullptr,
                         security::Key32* payload_digest = nullptr,
                         IdentityDecisionAuthorityContext* = nullptr);
    // Exact identities, no contiguous watermark across sequence gaps. Body
    // eligibility is separate; this ledger never expires evidence in Phase 1.
    bool contains_identity(const EventKey&, bool& found);
    bool verify_event_identity(const DomainEvent&, std::uint64_t ordinal);
    // Read-only streaming plan. The visitor sees retained rows in original
    // order; no identity or authority file is changed. Candidate bytes are a
    // lower bound because a future manifest/publication format is not defined.
    bool plan_identity_compaction(IdentityCompactionClassifier,
                                 IdentityCompactionRetainedVisitor,
                                 void* context, IdentityCompactionPlan&);
    bool plan_identity_compaction(IdentityCompactionClassifier,
                                 IdentityCompactionRetainedVisitor,
                                 void* context, IdentityCompactionPlan&,
                                 IdentityReplayFenceClassifier, void* fence_context);
    bool compact_identity(IdentityCompactionClassifier, void* classifier_context,
                          const security::Bytes& replay_authority,
                          std::uint64_t replay_epoch,
                          std::uint64_t replay_generation,
                          std::uint8_t replay_bank,
                          const security::Key32& replay_digest,
                          IdentityCompactionAuthorityValidator authority_current,
                          void* authority_context,
                          std::uint32_t safety_reserve_bytes,
                          IdentityCompactionPlan&,
                          const security::Key32* semantic_manifest_digest = nullptr,
                          IdentityReplayFenceClassifier classify_fence = nullptr,
                          void* fence_context = nullptr);
    bool compaction_authority_matches(std::uint64_t replay_epoch,
                                      std::uint64_t replay_generation,
                                      std::uint8_t replay_bank,
                                      const security::Key32& replay_digest) const;
    bool semantic_identity_compaction_active() const;
    bool semantic_identity_roots_match(const security::Key32& manifest_digest);
    bool semantic_replay_fence_rejects(const EventKey&, std::uint8_t enrollment_slot,
        std::uint32_t enrollment_generation,
        const std::array<std::uint8_t,32>& owner_binding_digest, bool& reject);
    // Called only after the event outbox's authenticated publication succeeds.
    bool confirm_event_publication(std::uint64_t boundary);
    bool healthy() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
        return ready_ && !faulted_;
    }
    std::size_t identities() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
        return identity_index_size_;
    }
    bool has_prepared_identity() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
        return healthy() && count_>committed_highwater_;
    }
    std::uint32_t identity_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
        return bytes_;
    }
    std::size_t checkpoint_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
        return checkpoint_bytes_;
    }
private:
    std::uint32_t identity_limit_bytes() const;
    LifecycleCapacity* lifecycle_capacity_{nullptr};
#ifndef ESP_PLATFORM
    std::uint32_t host_identity_limit_bytes_{maximum_identity_bytes};
#endif

    struct IdentityIndexEntry;
    bool recover_impl(std::uint64_t, InitialEmptyValidator, void*, bool inspection);
    security::Bytes inspection_head_;
    bool inspection_only_{false};
    bool seal(std::uint8_t type, std::uint64_t ordinal, const security::Bytes&, security::Bytes&);
    bool open(std::uint8_t type, const security::Bytes&, std::uint64_t&, security::Bytes&);
    bool read_object(const char*, security::Bytes&, bool&, std::size_t maximum);
    bool read_checkpoint_object(security::Bytes&, std::uint64_t&, bool&);
    bool publish_checkpoint_object(const security::Bytes&, std::uint64_t);
    bool ensure_intent_stream();
    bool prepare_identity_impl(const DomainEvent&, std::uint64_t,
        std::optional<std::uint16_t>, const IdentityOwnerEvidence*,
        const IdentityDecisionAuthorityContext*, bool compact_key_candidate);
    bool decode_checkpoint_selection(security::Bytes&);
    bool checkpoint_matches_identity_anchor(const security::Bytes&, std::uint64_t boundary);
    bool encode_checkpoint_selection(const security::Bytes&,
        const std::optional<IntentStreamReference>&, std::uint64_t, IntentStreamLimits, security::Bytes&);
    bool save_checkpoint_with_intent_frames(const security::Bytes&, std::uint64_t,
        const std::vector<IntentStreamFrame>&, IntentStreamLimits, std::uint64_t,
        std::uint64_t, std::uint64_t, bool capacity_preflighted = false,
        IntentSelectionFailure* failure = nullptr);
    bool save_checkpoint_with_rule_intents_preflighted(const security::Bytes&, std::uint64_t,
        const std::vector<HubRuleDecisionIntent>&, IntentSelectionFailure* failure);
    bool save_checkpoint_with_rule_intents_impl(const security::Bytes&, std::uint64_t,
        const std::vector<HubRuleDecisionIntent>&, bool capacity_preflighted,
        IntentSelectionFailure* failure = nullptr);
    friend class gs::hub::HubRuntime;
    // Serialized candidate operation: verify the selected root once, then
    // classify bodies using exact retained identity rows and Node proof.
    ReclaimResult compact_semantic_input_bodies(DurableEventOutbox&,
        const RetirementAuthorization&, const CloudAuthorityBinding&, BodyCompactionStats&,
        std::uint32_t safety_reserve_bytes);
    bool intent_frame_budget(const std::vector<IntentStreamFrame>&, IntentStreamLimits,
        std::uint64_t future_completion, std::uint64_t ordinary_growth,
        std::uint64_t protected_growth, std::uint64_t& workspace,
        std::uint64_t* protected_consumed = nullptr,
        std::uint8_t* failed_shared_charge = nullptr,
        IntentAdmissionFailure* failure = nullptr,
        bool accepted_completion = false);
    void set_intent_selection(const IntentStreamReference&, std::uint64_t, IntentStreamLimits);
    std::unique_ptr<RuleIntentStream> intent_stream_;
    std::unique_ptr<RuleIntentLedger> intent_ledger_;
    bool semantic_selection_{false};
    bool semantic_progressive_reserve_{false};
    bool semantic_result_references_{false};
    bool semantic_checkpoint_lineage_{false};
    const bool semantic_candidate_allowed_;
    std::optional<IntentStreamReference> selected_intent_reference_;
    IntentStreamLimits intent_limits_{};
    std::uint32_t intent_selected_bytes_{0};
    std::uint64_t intent_completion_bytes_{0};
    std::uint64_t intent_protected_remaining_bytes_{0};
    std::uint64_t intent_compaction_bytes_{0};
    bool record_at(std::uint32_t offset, std::uint64_t expected, std::string& key,
                   std::optional<std::uint16_t>& minute, security::Bytes& frame,
                   security::Key32* event_digest = nullptr,
                   IdentityOwnerEvidence* owner = nullptr,
                   std::uint64_t* actual_ordinal = nullptr,
                   const char* file = "identity.log",
                   IdentityDecisionAuthorityContext* = nullptr,
                   std::vector<IdentityAuthorityContextEntry>* contexts = nullptr,
                   std::uint16_t* authority_encoded_bytes = nullptr);
    bool reserve_identity_index(std::size_t required);
    bool insert_identity_index(const std::string& key, std::uint64_t ordinal,
                               std::uint32_t offset);
    bool find_identity_index(const std::string& key, std::uint64_t& ordinal,
                             std::uint32_t& offset, bool& found);
    void clear_identity_index();
    bool fault() { faulted_ = true; return false; }
    // Compaction calls planning and recovery while publishing a new generation.
    // Serialize all store operations, including the CloudSync identity lookup.
    mutable std::recursive_mutex state_mutex_;
    RuntimeStateFiles& files_;
    security::CommissioningCrypto& crypto_;
    security::Key32 key_{};
    IdentityIndexEntry* identity_index_{nullptr};
    std::size_t identity_index_capacity_{0};
    std::size_t identity_index_size_{0};
    std::uint64_t count_{0};
    std::uint64_t committed_highwater_{0};
    std::uint32_t bytes_{0};
    std::uint8_t active_slot_{0};
    std::string active_identity_file_{"identity.log"};
    std::uint64_t replay_epoch_{0}, replay_generation_{0};
    std::uint8_t replay_bank_{0};
    security::Key32 replay_digest_{};
    security::Key32 compacted_plan_digest_{};
    bool semantic_identity_compaction_{false};
    bool semantic_identity_source_context_compaction_{false};
    bool semantic_identity_roots_bound_{false};
    security::Key32 semantic_manifest_digest_{};
    std::uint64_t semantic_compaction_checkpoint_boundary_{0};
    security::Key32 semantic_compaction_checkpoint_digest_{};
    std::array<IdentityReplayFenceSummary, 10> semantic_replay_fences_{};
    std::uint8_t semantic_replay_fence_count_{0};
    std::vector<IdentityAuthorityContextEntry> identity_authority_contexts_;
    bool compacted_{false};
    std::size_t checkpoint_bytes_{0};
    std::uint64_t cursor_ordinal_{0};
    std::uint32_t cursor_offset_{0};
    bool ready_{false}, faulted_{false}, key_valid_{false};
};
} // namespace gs::hub::storage
