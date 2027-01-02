// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module H05 Hub rules adapter
// @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// RoutineService is the stateful shell around the pure RulesCore. start_window replaces configuration and
// resets the caller-owned routine state. It is the natural owner for future persisted window checkpoints,
// but the current code has no autonomous timer, calendar scheduler or prompt/grace coordinator.

#pragma once

#include "event_processing/coverage/coverage.hpp"
#include "gs/domain.hpp"
#include "gs/protocol.hpp"
#include "event_processing/ingest/ingest.hpp"
#include "routines/routine_service.hpp"
#include "storage/journal.hpp"
#include "storage/hub_durability_owner.hpp"
#include "gs/rules.hpp"
#include "storage/runtime_state_store.hpp"
#include "storage/node_retirement_snapshot.hpp"
#include "storage/durable_event_outbox.hpp"
#include "cloud_sync/cloud_sync.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace gs::hub {

enum class AdmissionRefusalStage : std::uint8_t {
    None,
    IntentCapacity,
    ReducerCheckpointPreview,
    IdentityWorkspace,
    WorkspaceOverflow,
    OutboxWorkspace,
    CheckpointSelection
};

struct ProcessResult {
    EventKey key;
    AckClass ack{AckClass::Rejected};
    bool state_changed{false};
    std::vector<RuleSignalDecision> rule_signals;
    // Local diagnostic for durable admission refusals. It is not part of the
    // wire ACK and does not alter the authenticated EventKey contract.
    AdmissionRefusalStage refusal_stage{AdmissionRefusalStage::None};
    storage::IntentSelectionFailure intent_selection_failure{storage::IntentSelectionFailure::None};
    storage::IntentAdmissionFailure intent_admission_failure{storage::IntentAdmissionFailure::None};
};

struct AuthenticatedNodeHealth {
    NodeHealthSnapshot snapshot;
    std::uint64_t last_seen_monotonic_ms{0};
};

enum class CloudContactKind : std::uint8_t { NodeHealth, AuthenticatedEvent };
struct AuthenticatedCloudContact {
    std::uint64_t session_id{0};
    std::uint64_t received_monotonic_ms{0};
    std::uint64_t source_revision{0};
    CloudContactKind kind{CloudContactKind::NodeHealth};
};

enum class IdentityRetirementEligibility : std::uint8_t {
    NotEligible,
    EligibleWithDurableReplayFence,
    EligibleAfterEnrollmentSupersession
};

enum class ReplayFenceBindResult : std::uint8_t {
    Bound,
    InvalidReference,
    InvalidEpoch,
    SnapshotEpochMismatch,
    SnapshotGenerationMissing,
    SnapshotGenerationMismatch,
    OutboxFenceMismatch,
    SelectedCheckpointMissing,
    SelectedCheckpointMismatch
};

enum class ReplayFenceReconcileStage : std::uint8_t {
    Ready,
    SelectedStateReload,
    SnapshotReferenceMissing,
    SnapshotReload,
    ReducerCheckpointReload,
    ReducerCheckpointMissing,
    OutboxPublication,
    RuntimeBinding,
    DependenciesUnavailable
};

struct ReplayFenceReconcileResult {
    ReplayFenceReconcileStage stage{ReplayFenceReconcileStage::Ready};
    storage::ReplayFencePublishResult publication{storage::ReplayFencePublishResult::Published};
    ReplayFenceBindResult binding{ReplayFenceBindResult::Bound};
    bool succeeded() const { return stage == ReplayFenceReconcileStage::Ready; }
};

const char* replay_fence_bind_result_name(ReplayFenceBindResult result);
const char* replay_fence_reconcile_stage_id(ReplayFenceReconcileStage stage);

class HubRuntime {
public:
    HubRuntime(std::size_t ingest_capacity = 32, std::size_t journal_capacity = 1024);
    // Production scalable-storage constructor. The journal has no physical
    // record count; its bounded durable backend owns capacity accounting.
    HubRuntime(std::size_t ingest_capacity, JournalEventBackend& backend);
    // Bind the production runtime to the owner recovered during target boot.
    // While bound, event ingress and processing remain closed unless the owner
    // currently exposes a Ready state and a nonzero authoritative epoch.
    void bind_durability_owner(durable::HubDurabilityOwner& owner) {
        durability_owner_ = &owner;
    }
    bool durable_admission_open() const;
    std::optional<std::uint32_t> authoritative_storage_epoch() const;
    void authorize_node(const std::string& node_id, std::uint64_t session_id, bool required_for_routine);
    void revoke_node(const std::string& node_id);
    // The caller must first verify AEAD and physical-to-logical registry
    // mapping. Monotonic time tracks liveness without inventing epoch time.
    // Optional caller-verified UTC refreshes present coverage, never activity
    // or historical coverage. Zero preserves UNKNOWN when trusted UTC is absent.
    bool observe_authenticated_health(const NodeHealthSnapshot& health,
                                      const std::string& authenticated_node_id,
                                      std::uint64_t transport_session,
                                      std::uint64_t now_monotonic_ms,
                                      EpochSeconds trusted_contact_at = 0);
    // Called only after exact-node, current-session authentication by the
    // security owner. Rejoin and admitted control traffic can refresh the
    // same monotonic lease without inventing a NodeHealth packet.
    bool observe_authenticated_contact(const std::string& node_id,
                                       std::uint64_t transport_session,
                                       std::uint64_t now_monotonic_ms, EpochSeconds trusted_contact_at = 0,
                                       std::optional<CloudContactKind> cloud_contact_kind = std::nullopt);
    // Called only after an authenticated, current-source status report has
    // supplied explicit sensing coverage evidence. Contact/health receipt and
    // positive event receipt do not establish no-motion coverage.
    bool observe_authenticated_sensor_evidence(
        const std::string& node_id, std::uint64_t transport_session,
        const SensorCoverageEvidence& evidence);
    CoverageState sensor_coverage(EpochSeconds now) const {
        return coverage_.current(now);
    }
    std::vector<std::string> sensor_coverage_reasons(EpochSeconds now) const {
        return coverage_.reasons(now);
    }
    std::optional<SensorCoverageEvidence> sensor_coverage_evidence(
        const std::string& node_id) const {
        return coverage_.sensor_evidence(node_id);
    }
    std::optional<AuthenticatedNodeHealth> node_health(const std::string& node_id) const;
    // Only authenticated NodeHealth and admitted application events are exported
    // to CloudSync. Authenticated control traffic can still renew local liveness.
    std::optional<AuthenticatedCloudContact> cloud_contact(const std::string& node_id) const;
    bool cloud_contact_online(const std::string& node_id,
                              std::uint64_t now_monotonic_ms) const;
    // Trusted deployment profile, never selected by uplink payload.
    void set_node_offline_timeout(const std::string& node_id, std::optional<std::uint32_t> seconds);
    bool node_profile_known(const std::string& node_id) const;
    std::optional<std::uint32_t> node_offline_timeout_seconds(
        const std::string& node_id) const;
    bool node_online(const std::string& node_id, std::uint64_t now_monotonic_ms) const;
    // @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
    // Replace the active window state; production must persist the transition and define mid-window
    // configuration policy.
    bool start_window(const RoutineConfig& config, HomeMode mode);
    // The trusted-time owner supplies the local day for the applied Home
    // timezone. The selected checkpoint identity binds Home/Hub/epoch, day
    // and the policy version that opened this single Morning-Check episode.
    // Later same-day policy retries preserve the selected configuration.
    bool start_daily_morning_window(const RoutineConfig& config, HomeMode mode,
                                    const CloudAuthorityBinding& authority,
                                    std::uint64_t local_day,
                                    EpochSeconds trusted_utc = 0);
    bool radio_callback(const DomainEvent& event);
    // Physical transport adapters validate/decode NodeMessage then enter the same generic event path.
    bool radio_message_callback(const NodeMessage& message, EpochSeconds hub_received_at);
    // Call only after current-session AEAD verification and physical-to-logical
    // registry admission. Preserves an older retained event key across reboot.
    bool authenticated_radio_message_callback(const NodeMessage& message,
                                              const std::string& authenticated_node_id,
                                              const std::string& authenticated_device_id,
                                              std::uint64_t transport_session,
                                              EpochSeconds hub_received_at,
                                              std::uint64_t now_monotonic_ms = 0,
                                              std::uint8_t enrollment_slot = 0xff,
                                              std::uint32_t enrollment_generation = 0,
                                              std::array<std::uint8_t, 32> owner_binding_digest = {});
    // @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
    // Consume one admitted event, apply privacy policy, commit and update the reducer.
    // A duplicate journal identity does not repeat reducer effects.
    std::optional<ProcessResult> run_state_once(
        std::optional<std::uint16_t> local_minute = std::nullopt,
        const CloudAuthorityBinding* decision_authority = nullptr);
    // Returns the original authenticated enrollment generation from the
    // encrypted identity ledger for this exact persisted event body.
    bool cloud_event_enrollment_generation(const DomainEvent& event,
                                           std::uint32_t& generation) const;
    // @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
    // Evaluate absence only with explicit clock and coverage state; full prompt/grace orchestration is
    // still G06.
    IncidentDecision deadline(EpochSeconds now, bool clock_trusted,
                              const CloudAuthorityBinding* decision_authority = nullptr);
    void configure_activity_rules(const ActivityRuleConfig& config);
    // Apply the signed Home activity policy and mode as one checkpointed
    // runtime update. Used by TEST_ONLY bootstrap; production callers still
    // require the approved Home-configuration storage/provider.
    bool configure_home_activity(const ActivityRuleConfig& config, HomeMode mode);
    // Authority-bound form used by authenticated target configuration. A
    // Home/epoch change starts a fresh reducer domain; pending decisions keep
    // their original binding and are never reassigned.
    bool configure_home_activity(const ActivityRuleConfig& config, HomeMode mode,
                                 const CloudAuthorityBinding& authority);
    // TEST_ONLY authenticated configuration transport supplies a monotonically
    // increasing repository version. The value is checkpointed with the
    // complete rule policy before the caller can acknowledge it upstream.
    bool configure_home_activity(const ActivityRuleConfig& config, HomeMode mode,
                                 const CloudAuthorityBinding& authority,
                                 std::uint32_t version);
    // Complete authenticated household policy including its trusted timezone.
    // The timezone is checkpointed with the version so timer evaluation after
    // restart uses the last applied policy rather than bootstrap defaults.
    bool configure_home_activity(const ActivityRuleConfig& config, HomeMode mode,
                                 const CloudAuthorityBinding& authority,
                                 std::uint32_t version,
                                 const std::string& timezone);
    // Candidate checkpoint policy path. The trusted-time owner supplies UTC.
    // Production configuration remains on the
    // legacy path until the extended checkpoint reader is qualified.
    bool apply_daily_home_policy(const HomeConfig&, const CloudAuthorityBinding&,
                                 EpochSeconds trusted_utc);
    bool has_home_activity_configuration(const CloudAuthorityBinding& authority) const;
    bool home_activity_configuration_matches(const ActivityRuleConfig& config,
        HomeMode mode, const CloudAuthorityBinding& authority,
        std::uint32_t version) const;
    bool home_activity_configuration_matches(const ActivityRuleConfig& config,
        HomeMode mode, const CloudAuthorityBinding& authority,
        std::uint32_t version, const std::string& timezone) const;
    std::uint32_t applied_home_configuration_version() const {
        return activity_config_version_;
    }
    std::optional<ActivityPolicyBinding> applied_c3_activity_policy() const {
        if (!activity_rules_configured_ || activity_config_version_ == 0 ||
            activity_config_.night_visit_merge_seconds < 1 ||
            activity_config_.night_visit_merge_seconds > 86400) return std::nullopt;
        return ActivityPolicyBinding{activity_config_version_,
            static_cast<std::uint32_t>(activity_config_.night_visit_merge_seconds)};
    }
    const std::string& applied_home_timezone() const { return activity_timezone_; }
    void set_mode(HomeMode mode);
    void start_activity_monitor(EpochSeconds at);
    std::vector<RuleSignalDecision> activity_timers(
        EpochSeconds now, std::uint16_t local_minute, bool clock_trusted = true,
        const CloudAuthorityBinding* decision_authority = nullptr);
    std::vector<HubRuleDecisionIntent> pending_hub_rule_decisions(
        std::size_t limit = 8) const;
    // Empty source keys are timer-only obligations. A populated key is an
    // exact previously accepted event whose backend COMMITTED receipt must
    // exist before CloudSync may publish the dependent decision.
    bool rule_decision_source_committed(const std::string& canonical_event_key) const;
    // True while an unresolved selected decision still depends on the exact
    // source event. Reclamation must retain that event's authenticated COMMITTED
    // evidence until the dependent decision has its own durable completion.
    bool has_pending_hub_rule_decision_for_source(const std::string& canonical_event_key) const;
    bool acknowledge_hub_rule_decision(const HubRuleDecisionReceipt& receipt);
#ifndef ESP_PLATFORM
    // Host-only candidate proof derived from the exact currently selected
    // reducer/intent state. It does not complete a backend receipt or retire
    // production event bodies.
    bool host_semantic_local_completion_proof(
        const HubRuleDecisionIntent& selected_intent,
        storage::HostSemanticLocalCompletionProof&) const;
#endif
    // Host qualification entry point for the candidate stream. The maintained
    // target composition retains the legacy writer until reader eligibility.
    bool enable_rule_intent_stream(storage::IntentStreamLimits, bool semantic_candidate = false);
    storage::ReclaimResult compact_semantic_input_bodies(storage::DurableEventOutbox&,
        const CloudAuthorityBinding&, storage::BodyCompactionStats&, std::uint32_t safety_reserve_bytes=0);
    const ActivityRuleState& activity_state() const { return activity_state_; }
    std::optional<NodePowerTelemetry> latest_power_telemetry(const std::string& node_id) const {
        const auto it = power_telemetry_.find(node_id);
        return it == power_telemetry_.end() ? std::nullopt : std::optional<NodePowerTelemetry>{it->second};
    }
    HubJournal& journal() { return journal_; }
    // Rebuild event-derived state once after attaching a persistent journal,
    // before processing any new event. It emits no rule signals.
    bool restore_from_journal();
    using InitialEnrollmentResolver = bool (*)(void*, const DomainEvent&,
                                               storage::IdentityOwnerEvidence&);
    // Serialized owner startup only. Does not open ingress or replace replay:
    // caller still reconciles the selected fence and restores the journal.
    bool recover_native_outbox(storage::DurableEventOutbox&,
                               InitialEnrollmentResolver, void* owner_context,
                               storage::RuntimeStateFiles* recovery_archive = nullptr);
    // Bind before replay. Registry authentication remains a separate authority.
    void bind_runtime_state(storage::RuntimeStateStore& store) { runtime_state_ = &store; }
    bool bind_replay_fence(const durable::RetirementSnapshot& snapshot,
                           std::uint32_t storage_epoch,
                           const durable::RetirementSnapshotReference& reference,
                           storage::DurableEventOutbox& outbox);
    ReplayFenceBindResult bind_replay_fence_diagnostic(
                           const durable::RetirementSnapshot& snapshot,
                           std::uint32_t storage_epoch,
                           const durable::RetirementSnapshotReference& reference,
                           storage::DurableEventOutbox& outbox);
    // Production helper for the authenticated Node-retirement report path.
    // The selected state has already been recovered by DurableStore; this
    // method performs the same ordered snapshot/checkpoint reload, LittleFS
    // witness publication/readback and runtime bind, returning one safe stage.
    ReplayFenceReconcileResult reconcile_selected_replay_fence(
                           const durable::RecoveryState& selected_state,
                           durable::RetirementSnapshotRepository& repository,
                           storage::RuntimeStateStore& runtime_state,
                           std::uint32_t storage_epoch,
                           storage::DurableEventOutbox& outbox);
    ReplayFenceReconcileResult reconcile_replay_fence(
                           durable::DurableStore& durable_store,
                           durable::RetirementSnapshotRepository& repository,
                           storage::RuntimeStateStore& runtime_state,
                           std::uint32_t storage_epoch,
                           storage::DurableEventOutbox& outbox);
    IdentityRetirementEligibility identity_retirement_eligibility(
        const DomainEvent&, std::uint8_t enrollment_slot,
        std::uint32_t enrollment_generation,
        const std::array<std::uint8_t, 32>& owner_binding_digest);
    // Read-only P2-A3a plan. Retained rows are visited in source order; this
    // does not write a candidate or alter the active identity authority.
    bool plan_identity_compaction(storage::IdentityCompactionRetainedVisitor,
                                  void* visitor_context,
                                  storage::IdentityCompactionPlan&);
    bool compact_identity_generation(std::uint32_t safety_reserve_bytes,
                                     storage::IdentityCompactionPlan&);
    bool checkpoint_state();

    std::size_t ingest_depth() const { return ingest_.size(); }
    std::size_t ingest_capacity() const { return ingest_.capacity(); }
    std::size_t ingest_high_water() const { return ingest_.high_water(); }
    std::size_t ingest_rejected() const { return ingest_.rejected(); }
    const RoutineState& routine_state() const { return routine_.state(); }

private:
    bool checkpoint_state_impl(bool event_capacity_preflighted,
                               AdmissionRefusalStage* failure_stage = nullptr,
                               storage::IntentSelectionFailure* intent_failure = nullptr);
    struct IngressIdentityOwner {
        std::string source_id;
        storage::IdentityOwnerEvidence evidence;
    };
    IdentityRetirementEligibility identity_record_retirement_eligibility(
        const storage::IdentityCompactionRecord&);
    RuleEvaluationContext activity_event_context(
        const DomainEvent&, const storage::IdentityOwnerEvidence*) const;
    friend class HubCheckpointCodec;
    std::vector<RuleSignalDecision> apply_committed_event(
        const DomainEvent& event, std::optional<std::uint16_t> local_minute,
        const storage::IdentityOwnerEvidence* owner = nullptr);
    bool append_rule_decisions(const std::vector<RuleSignalDecision>& signals,
                               EpochSeconds decided_at,
                               const std::string& source_event_key,
                               const CloudAuthorityBinding* authority,
                               bool* capacity_exhausted = nullptr,
                               std::uint64_t* intent_workspace = nullptr,
                               std::uint64_t* protected_intent_consumed = nullptr,
                               const std::vector<HubRuleDecisionIntent>* preflighted_intents = nullptr,
                               storage::IntentAdmissionFailure* intent_admission_failure = nullptr);
    storage::RuntimeStateStore* runtime_state_{nullptr};
    std::atomic<bool> checkpoint_fault_{false};
    mutable std::mutex replay_gate_mutex_;
    bool replay_fence_ready_{false};
    durable::RetirementSnapshot replay_snapshot_{};
    durable::RetirementSnapshotReference replay_reference_{};
    std::uint32_t replay_epoch_{0};
    std::map<std::string, IngressIdentityOwner> ingress_identity_owners_;
    std::uint64_t applied_boundary_{0};
    PeerRegistry peers_;
    IngestQueue ingest_;
    HubJournal journal_;
    CoverageTracker coverage_;
    RoutineService routine_;
    ActivityRuleConfig activity_config_{};
    ActivityRuleState activity_state_{};
    bool activity_rules_configured_{false};
    std::uint32_t activity_config_version_{0};
    std::string activity_timezone_;
    std::optional<CloudAuthorityBinding> activity_authority_binding_;
    std::optional<RoutineConfig> applied_morning_schedule_;
    std::uint64_t policy_day_floor_{0};
    std::uint64_t policy_reset_day_{0};
    EpochSeconds policy_reset_next_utc_{0};
    EpochSeconds morning_next_utc_{0};
    std::map<std::string, NodePowerTelemetry> power_telemetry_;
    std::map<std::string, AuthenticatedNodeHealth> node_health_;
    std::map<std::string, std::uint64_t> last_authenticated_contact_ms_;
    std::map<std::string, AuthenticatedCloudContact> cloud_contacts_;
    std::map<std::string, std::optional<std::uint32_t>> node_offline_timeouts_;
    std::vector<HubRuleDecisionIntent> pending_rule_decisions_;
    bool state_applied_{false};
    bool journal_replayed_{false};
    std::atomic<bool> replay_fence_fault_{false};
    durable::HubDurabilityOwner* durability_owner_{nullptr};
};

}  // namespace gs::hub
