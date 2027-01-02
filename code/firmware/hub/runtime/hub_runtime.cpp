// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module H05 Hub rules adapter
// @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// RoutineService is the stateful shell around the pure RulesCore. start_window replaces configuration and
// resets the caller-owned routine state. It is the natural owner for future persisted window checkpoints,
// but the current code has no autonomous timer, calendar scheduler or prompt/grace coordinator.

#include "hub_runtime.hpp"
#include "hub_checkpoint_codec.hpp"
#include "lifecycle/configuration/config_service.hpp"
#include "gs/logging.hpp"

#include <algorithm>
#include <charconv>
#include <limits>

#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
#include "esp_log.h"
#include "esp_timer.h"
#endif

namespace gs::hub {
namespace {
EpochSeconds timezone_offset(const std::string& timezone) {
    return timezone == "Asia/Kolkata" ? 19800 : 0;
}
std::uint64_t local_day_at(EpochSeconds utc, const std::string& timezone) {
    if (utc <= 0 || utc > std::numeric_limits<EpochSeconds>::max() - 172800)
        return 0;
    return static_cast<std::uint64_t>((utc + timezone_offset(timezone)) / 86400);
}
EpochSeconds next_local_midnight(std::uint64_t day, const std::string& timezone) {
    return static_cast<EpochSeconds>(day + 1) * 86400 - timezone_offset(timezone);
}
bool same_morning_policy(const ActivityRuleConfig& left, const ActivityRuleConfig& right) {
    if (left.morning_sequence_enabled != right.morning_sequence_enabled ||
        left.morning_start_minute != right.morning_start_minute ||
        left.morning_end_minute != right.morning_end_minute ||
        left.morning_sequence_window_seconds != right.morning_sequence_window_seconds ||
        left.morning_sequence_strict_order != right.morning_sequence_strict_order ||
        left.morning_bedroom_location != right.morning_bedroom_location ||
        left.morning_bathroom_location != right.morning_bathroom_location ||
        left.morning_kitchen_location != right.morning_kitchen_location ||
        left.morning_steps.size() != right.morning_steps.size()) return false;
    for (std::size_t i = 0; i < left.morning_steps.size(); ++i) {
        const auto& a = left.morning_steps[i];
        const auto& b = right.morning_steps[i];
        if (a.location != b.location || a.enabled != b.enabled || a.required != b.required)
            return false;
    }
    return true;
}

bool same_activity_config(const ActivityRuleConfig& left, const ActivityRuleConfig& right) {
    return same_morning_policy(left, right) &&
        left.quiet_hours_enabled == right.quiet_hours_enabled &&
        left.quiet_start_minute == right.quiet_start_minute &&
        left.quiet_end_minute == right.quiet_end_minute &&
        left.door_open_timeout_seconds == right.door_open_timeout_seconds &&
        left.daytime_inactivity_enabled == right.daytime_inactivity_enabled &&
        left.daytime_start_minute == right.daytime_start_minute &&
        left.daytime_end_minute == right.daytime_end_minute &&
        left.daytime_inactivity_seconds == right.daytime_inactivity_seconds &&
        left.night_activity_enabled == right.night_activity_enabled &&
        left.night_start_minute == right.night_start_minute &&
        left.night_end_minute == right.night_end_minute &&
        left.night_bathroom_location == right.night_bathroom_location &&
        left.night_bathroom_visit_threshold == right.night_bathroom_visit_threshold &&
        left.night_common_location == right.night_common_location &&
        left.night_common_visit_threshold == right.night_common_visit_threshold &&
        left.night_visit_merge_seconds == right.night_visit_merge_seconds &&
        left.post_door_inactivity_enabled == right.post_door_inactivity_enabled &&
        left.post_door_inactivity_seconds == right.post_door_inactivity_seconds;
}

void reset_morning_progress(ActivityRuleState& state) {
    state.morning_started = false;
    state.morning_bathroom_seen = false;
    state.morning_kitchen_seen = false;
    state.morning_completed = false;
    state.morning_started_at.reset();
    state.morning_seen_locations.clear();
}

bool parse_unsigned(const std::string& text, std::size_t begin, std::size_t end,
                    std::uint64_t& value) {
    if (begin >= end) return false;
    const auto parsed = std::from_chars(text.data() + begin, text.data() + end, value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + end;
}

bool parse_identity_event_key(const std::string& text, EventKey& key) {
    if (text.empty()) return false;
    if (text[0] != 'p') {
        const auto last = text.rfind(':');
        if (last == std::string::npos || last == 0) return false;
        const auto prior = text.rfind(':', last - 1U);
        if (prior == std::string::npos || prior == 0) return false;
        std::uint64_t session = 0, sequence = 0;
        if (!parse_unsigned(text, prior + 1U, last, session) ||
            !parse_unsigned(text, last + 1U, text.size(), sequence)) return false;
        key = EventKey{text.substr(0, prior), session, sequence};
        return key.str() == text;
    }
    const auto physical_colon = text.find(':', 1U);
    std::uint64_t physical_size = 0;
    if (physical_colon == std::string::npos ||
        !parse_unsigned(text, 1U, physical_colon, physical_size) ||
        physical_size > text.size() - physical_colon - 1U) return false;
    const auto physical_begin = physical_colon + 1U;
    const auto source_marker = physical_begin + static_cast<std::size_t>(physical_size);
    if (source_marker >= text.size() || text[source_marker] != 'n') return false;
    const auto source_colon = text.find(':', source_marker + 1U);
    std::uint64_t source_size = 0;
    if (source_colon == std::string::npos ||
        !parse_unsigned(text, source_marker + 1U, source_colon, source_size) ||
        source_size > text.size() - source_colon - 1U) return false;
    const auto source_begin = source_colon + 1U;
    const auto session_marker = source_begin + static_cast<std::size_t>(source_size);
    if (session_marker >= text.size() || text[session_marker] != 's') return false;
    const auto sequence_marker = text.find('q', session_marker + 1U);
    std::uint64_t session = 0, sequence = 0;
    if (sequence_marker == std::string::npos ||
        !parse_unsigned(text, session_marker + 1U, sequence_marker, session) ||
        !parse_unsigned(text, sequence_marker + 1U, text.size(), sequence)) return false;
    key = EventKey{text.substr(source_begin, static_cast<std::size_t>(source_size)),
        session, sequence,
        text.substr(physical_begin, static_cast<std::size_t>(physical_size))};
    return key.str() == text;
}

EpochSeconds continuous_coverage_start_bound(const SensingEvidenceReport& report) {
    if (report.state != SensingState::Covered || report.confirmed_at <= 0 ||
        report.confirmed_ms < report.continuous_since_ms) return 0;
    // confirmed_at is already the conservative latest UTC bound for the
    // report's confirmed source time. Subtracting whole elapsed seconds only
    // rounds the interval start later, so it cannot overstate coverage.
    const auto elapsed_seconds =
        (report.confirmed_ms - report.continuous_since_ms) / 1000U;
    if (elapsed_seconds >= static_cast<std::uint64_t>(report.confirmed_at)) return 0;
    return report.confirmed_at - static_cast<EpochSeconds>(elapsed_seconds);
}
}

HubRuntime::HubRuntime(std::size_t ingest_capacity, std::size_t journal_capacity)
    : ingest_(ingest_capacity), journal_(journal_capacity), coverage_(NodeProtocolPolicy::coverage_after_seconds) {
    GS_TRACE(gs::log::Category::Hub, "H00", "HubRuntime.enter", "-");}

HubRuntime::HubRuntime(std::size_t ingest_capacity, JournalEventBackend& backend)
    : ingest_(ingest_capacity), journal_(0), coverage_(NodeProtocolPolicy::coverage_after_seconds) {
    GS_TRACE(gs::log::Category::Hub, "H00", "HubRuntime.scalable_storage.enter", "-");
    (void)journal_.attach_backend(backend);
}

void HubRuntime::authorize_node(const std::string& node_id, std::uint64_t session_id, bool required_for_routine) {
    GS_TRACE(gs::log::Category::Hub, "H00", "authorize_node.enter", "-");
    coverage_.source_generation_started(node_id, session_id);
    node_health_.erase(node_id);
    last_authenticated_contact_ms_.erase(node_id);
    cloud_contacts_.erase(node_id);
    peers_.authorize(node_id, session_id);
    if (required_for_routine) coverage_.require_node(node_id);
    if (journal_replayed_) (void)checkpoint_state();
}

void HubRuntime::revoke_node(const std::string& node_id) {
    peers_.revoke(node_id);
    ingest_.discard_source(node_id);
    coverage_.forget_node(node_id);
    power_telemetry_.erase(node_id);
    node_health_.erase(node_id);
    last_authenticated_contact_ms_.erase(node_id);
    cloud_contacts_.erase(node_id);
    node_offline_timeouts_.erase(node_id);
    for (auto it = ingress_identity_owners_.begin(); it != ingress_identity_owners_.end();) {
        if (it->second.source_id == node_id) it = ingress_identity_owners_.erase(it);
        else ++it;
    }
    if (journal_replayed_) (void)checkpoint_state();
}

bool HubRuntime::observe_authenticated_health(
    const NodeHealthSnapshot& health, const std::string& authenticated_node_id,
    std::uint64_t transport_session, std::uint64_t now_monotonic_ms,
    EpochSeconds trusted_contact_at) {
    if (!valid_node_health(health) || health.node_id != authenticated_node_id ||
        health.session_id != transport_session || now_monotonic_ms == 0 ||
        !peers_.accepts_health(authenticated_node_id, transport_session)) return false;
    const auto found = node_health_.find(authenticated_node_id);
    if (found != node_health_.end() &&
        (health.health_sequence <= found->second.snapshot.health_sequence ||
         now_monotonic_ms < found->second.last_seen_monotonic_ms)) return false;
    if (health.sensing_evidence) {
        const auto prior = coverage_.sensor_evidence(authenticated_node_id);
        if (prior && (transport_session < prior->source_generation ||
            (transport_session == prior->source_generation &&
             health.health_sequence <= prior->report_sequence))) return false;
    }
    if (!observe_authenticated_contact(authenticated_node_id, transport_session,
                                       now_monotonic_ms, trusted_contact_at,
                                       CloudContactKind::NodeHealth)) return false;
    if (health.sensing_evidence) {
        const auto& report = *health.sensing_evidence;
        SensorCoverageEvidence evidence;
        evidence.source_generation = transport_session;
        evidence.report_sequence = health.health_sequence;
        evidence.state = report.state == SensingState::Covered ? SensorCoverageEvidenceState::Covered :
            report.state == SensingState::Fault ? SensorCoverageEvidenceState::Fault :
            SensorCoverageEvidenceState::Unknown;
        evidence.reason = report.state == SensingState::Covered ? SensorCoverageReason::QualifiedSensing :
            report.state == SensingState::Fault ? SensorCoverageReason::SensorFault :
            report.reason == SensingReason::Restart ? SensorCoverageReason::SourceRestart :
            SensorCoverageReason::ObservationGap;
        evidence.confirmed_at = report.confirmed_at;
        evidence.valid_until = report.valid_until;
        evidence.last_good_continuous_since_at =
            continuous_coverage_start_bound(report);
        if (evidence.state == SensorCoverageEvidenceState::Covered &&
            evidence.last_good_continuous_since_at == 0) {
            // Local sensing can be covered without an absolute interval. Keep
            // that status, but do not let incomplete UTC bounds qualify an
            // absence window.
            evidence.confirmed_at = 0;
            evidence.valid_until = 0;
        }
        // Absolute-time-unknown status stays distinct from local sensing state;
        // it cannot qualify absolute-time absence via contact/receipt substitution.
        if (!observe_authenticated_sensor_evidence(authenticated_node_id, transport_session, evidence))
            return false;
    }
    // The compact C8 ACK trace deliberately omits unrelated health counters.
    // It refreshes the authenticated contact lease but cannot overwrite the
    // last complete NodeHealth snapshot used by operational status views.
    if (health.schema != NodeHealthSnapshot::c8_ack_wait_trace_schema_version &&
        health.schema != NodeHealthSnapshot::sensing_evidence_schema_version)
        node_health_[authenticated_node_id] = {health, now_monotonic_ms};
    return true;
}

bool HubRuntime::observe_authenticated_contact(const std::string& node_id,
                                                std::uint64_t transport_session,
                                                std::uint64_t now_monotonic_ms, EpochSeconds trusted_contact_at,
                                                std::optional<CloudContactKind> cloud_contact_kind) {
    // The optional UTC value timestamps verified contact only. It is never a
    // sensing-coverage confirmation and cannot make absence eligible.
    (void)trusted_contact_at;
    if (now_monotonic_ms == 0 ||
        !peers_.accepts_health(node_id, transport_session)) return false;
    const auto found = last_authenticated_contact_ms_.find(node_id);
    if (found != last_authenticated_contact_ms_.end() &&
        now_monotonic_ms < found->second) return false;
    last_authenticated_contact_ms_[node_id] = now_monotonic_ms;
    if (cloud_contact_kind) {
        constexpr auto max_revision = static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max());
        auto found_cloud = cloud_contacts_.find(node_id);
        const auto prior_revision = found_cloud == cloud_contacts_.end()
            ? 0U : found_cloud->second.source_revision;
        if (prior_revision < max_revision) {
            cloud_contacts_[node_id] = AuthenticatedCloudContact{
                transport_session, now_monotonic_ms, prior_revision + 1U,
                *cloud_contact_kind};
        } else {
            // Exhaustion is fail closed for cloud freshness. Local liveness is
            // still updated above and no event/ACK behavior is affected.
            cloud_contacts_.erase(node_id);
        }
    }
    return true;
}

bool HubRuntime::observe_authenticated_sensor_evidence(
    const std::string& node_id, std::uint64_t transport_session,
    const SensorCoverageEvidence& evidence) {
    if (node_id.empty() || transport_session == 0 ||
        evidence.source_generation != transport_session ||
        !peers_.accepts_health(node_id, transport_session)) return false;
    return coverage_.observe_sensor_evidence(node_id, evidence);
}

std::optional<AuthenticatedNodeHealth> HubRuntime::node_health(
    const std::string& node_id) const {
    const auto found = node_health_.find(node_id);
    if (found == node_health_.end()) return std::nullopt;
    return found->second;
}

std::optional<AuthenticatedCloudContact> HubRuntime::cloud_contact(
    const std::string& node_id) const {
    const auto found = cloud_contacts_.find(node_id);
    if (found == cloud_contacts_.end() || found->second.session_id == 0 ||
        found->second.source_revision == 0 ||
        !peers_.accepts_health(node_id, found->second.session_id)) return std::nullopt;
    return found->second;
}

bool HubRuntime::cloud_contact_online(const std::string& node_id,
                                      std::uint64_t now_monotonic_ms) const {
    const auto contact = cloud_contact(node_id);
    const auto profile = node_offline_timeouts_.find(node_id);
    if (!contact || !node_profile_known(node_id) || now_monotonic_ms < contact->received_monotonic_ms)
        return false;
    const auto timeout = profile == node_offline_timeouts_.end()
        ? NodeProtocolPolicy::offline_after_seconds : *profile->second;
    return now_monotonic_ms - contact->received_monotonic_ms <=
        static_cast<std::uint64_t>(timeout) * 1000U;
}

void HubRuntime::set_node_offline_timeout(const std::string& node_id, std::optional<std::uint32_t> seconds) {
    node_offline_timeouts_[node_id] = seconds;
}
bool HubRuntime::node_profile_known(const std::string& node_id) const {
    const auto profile = node_offline_timeouts_.find(node_id);
    return profile == node_offline_timeouts_.end() || profile->second.has_value();
}
std::optional<std::uint32_t> HubRuntime::node_offline_timeout_seconds(
    const std::string& node_id) const {
    const auto profile = node_offline_timeouts_.find(node_id);
    if (profile == node_offline_timeouts_.end())
        return NodeProtocolPolicy::offline_after_seconds;
    return profile->second;
}

bool HubRuntime::node_online(const std::string& node_id,
                             std::uint64_t now_monotonic_ms) const {
    const auto profile = node_offline_timeouts_.find(node_id);
    if (!node_profile_known(node_id)) return false;
    const auto timeout = profile == node_offline_timeouts_.end()
        ? NodeProtocolPolicy::offline_after_seconds : *profile->second;
    const auto found = last_authenticated_contact_ms_.find(node_id);
    return found != last_authenticated_contact_ms_.end() &&
           now_monotonic_ms >= found->second &&
           now_monotonic_ms - found->second <=
               static_cast<std::uint64_t>(timeout) * 1000U;
}

// @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
// The selected routine identity and its evidence are checkpointed together.
bool HubRuntime::start_window(const RoutineConfig& config, HomeMode mode) {
    // Authenticated Homes must select the trusted local-day identity path;
    // this legacy unscoped entry point cannot mint additional windows.
    if (applied_morning_schedule_ || activity_authority_binding_) return false;
    GS_TRACE(gs::log::Category::Hub, "H00", "start_window.enter", "-");
    const bool applied = routine_.start_window(config, mode);
    if (journal_replayed_ && !checkpoint_state()) return false;
    return applied;
}

bool HubRuntime::start_daily_morning_window(const RoutineConfig& config,
        HomeMode mode, const CloudAuthorityBinding& authority,
        std::uint64_t local_day, EpochSeconds trusted_utc) {
    if (checkpoint_fault_ || !activity_authority_binding_ ||
        !(*activity_authority_binding_ == authority) ||
        activity_config_version_ == 0 || activity_timezone_.empty() ||
        local_day == 0 || config.start_at <= 0 ||
        config.end_at <= config.start_at ||
        config.grace_end_at < config.end_at ||
        local_day_at(trusted_utc, activity_timezone_) != local_day ||
        local_day < policy_day_floor_ ||
        static_cast<std::uint8_t>(mode) >
            static_cast<std::uint8_t>(HomeMode::Privacy)) return false;
    const auto prefix = std::string("morning-check:") +
        std::to_string(authority.home_id.size()) + ":" + authority.home_id + ":" +
        std::to_string(authority.hub_device_id.size()) + ":" +
        authority.hub_device_id + ":" +
        std::to_string(authority.ownership_epoch) + ":";
    const auto& selected = routine_.state().window_id;
    RoutineConfig candidate = config;
    bool same_day = false;
    if (!selected.empty()) {
        if (routine_.config().window_id != selected ||
            selected.compare(0, prefix.size(), prefix) != 0) return false;
        const auto day_end = selected.find(':', prefix.size());
        std::uint64_t selected_day = 0;
        std::uint64_t selected_version = 0;
        if (day_end == std::string::npos ||
            !parse_unsigned(selected, prefix.size(), day_end, selected_day) ||
            !parse_unsigned(selected, day_end + 1U, selected.size(),
                            selected_version) ||
            selected_day == 0 || selected_version == 0 ||
            selected_version > activity_config_version_ ||
            selected_day > local_day) return false;
        same_day = selected_day == local_day;
    }
    if (!same_day && !selected.empty()) {
        // Do not replace an unfinished logical window with the next daily
        // identity. Resolve its one due concern first, or preserve its state
        // when time, coverage, or durable publication is unavailable.
        if (trusted_utc < routine_.config().grace_end_at) return false;
        const auto previous = deadline(trusted_utc, true, &authority);
        if (checkpoint_fault_ || previous.reason == "rule_publication_backpressure") return false;
    }
    candidate.window_id = same_day ? selected :
        prefix + std::to_string(local_day) + ":" +
            std::to_string(activity_config_version_);
    // The decision key adds "missing-morning:" (16 bytes). Its existing
    // maximum is 256 bytes; reject oversized authority fields before state
    // mutation or checkpoint publication.
    if (candidate.window_id.size() > 240U) return false;
    if (applied_morning_schedule_) {
        const auto& schedule = *applied_morning_schedule_;
        if (local_day_at(trusted_utc, activity_timezone_) != local_day ||
            local_day < policy_day_floor_ || (!same_day && trusted_utc < morning_next_utc_) || local_day >
            static_cast<std::uint64_t>(std::numeric_limits<EpochSeconds>::max() / 86400 - 2))
            return false;
        const auto offset = activity_timezone_ == "Asia/Kolkata" ? 19800 : 0;
        const auto midnight = static_cast<EpochSeconds>(local_day) * 86400 - offset;
        if (!schedule.enabled || candidate.start_at != midnight + schedule.start_at ||
            candidate.end_at != midnight + schedule.end_at ||
            candidate.grace_end_at != midnight + schedule.grace_end_at ||
            candidate.qualifying_locations != schedule.qualifying_locations || !candidate.enabled)
            return false;
        const bool applied = routine_.start_window(candidate, mode);
        if (applied) {
            policy_day_floor_ = local_day;
            if (!same_day) morning_next_utc_ = next_local_midnight(local_day, activity_timezone_);
        }
        return (!journal_replayed_ || checkpoint_state()) && applied;
    }
    const bool applied = routine_.start_window(candidate, mode);
    if (applied) {
        policy_day_floor_ = local_day;
        morning_next_utc_ = next_local_midnight(local_day, activity_timezone_);
    }
    if (journal_replayed_ && !checkpoint_state()) return false;
    return applied;
}

bool HubRuntime::durable_admission_open() const {
    if (runtime_state_ && !runtime_state_->healthy()) return false;
    {
        const std::lock_guard<std::mutex> lock(replay_gate_mutex_);
        if (checkpoint_fault_ || replay_fence_fault_) return false;
        if (durability_owner_ == nullptr) return true;
        const auto* recovered = durability_owner_->recovery_state();
        if (recovered != nullptr && recovered->checkpoint.report_snapshot &&
            !replay_fence_ready_) return false;
        if (replay_fence_ready_ && (recovered == nullptr ||
            !recovered->checkpoint.report_snapshot ||
            recovered->checkpoint.report_snapshot->bank != replay_reference_.bank ||
            recovered->checkpoint.report_snapshot->generation != replay_reference_.generation ||
            recovered->checkpoint.report_snapshot->digest != replay_reference_.digest)) return false;
        const auto epoch = durability_owner_->epoch();
        if (durability_owner_->state() != durable::DurabilityOwnerState::Ready ||
            !epoch.has_value() || *epoch == 0 ||
            durability_owner_->durable_store() == nullptr ||
            durability_owner_->retirement_repository() == nullptr) return false;
    }
    return journal_.persistent();
}

bool HubRuntime::bind_replay_fence(const durable::RetirementSnapshot& snapshot,
        std::uint32_t storage_epoch,
        const durable::RetirementSnapshotReference& reference,
        storage::DurableEventOutbox& outbox) {
    return bind_replay_fence_diagnostic(snapshot, storage_epoch, reference, outbox) ==
           ReplayFenceBindResult::Bound;
}

ReplayFenceBindResult HubRuntime::bind_replay_fence_diagnostic(
        const durable::RetirementSnapshot& snapshot,
        std::uint32_t storage_epoch,
        const durable::RetirementSnapshotReference& reference,
        storage::DurableEventOutbox& outbox) {
    const auto fail = [this](ReplayFenceBindResult result) {
        const std::lock_guard<std::mutex> lock(replay_gate_mutex_);
        replay_fence_fault_ = true;
        replay_fence_ready_ = false;
        return result;
    };
    if (!reference.valid()) return fail(ReplayFenceBindResult::InvalidReference);
    if (storage_epoch == 0) return fail(ReplayFenceBindResult::InvalidEpoch);
    if (snapshot.storage_epoch != storage_epoch)
        return fail(ReplayFenceBindResult::SnapshotEpochMismatch);
    if (snapshot.generation == 0)
        return fail(ReplayFenceBindResult::SnapshotGenerationMissing);
    if (snapshot.generation != reference.generation)
        return fail(ReplayFenceBindResult::SnapshotGenerationMismatch);
    if (!outbox.replay_fence_matches(storage_epoch, reference))
        return fail(ReplayFenceBindResult::OutboxFenceMismatch);

    const auto* selected_recovery=durability_owner_ ? durability_owner_->recovery_state() : nullptr;
    if (durability_owner_ != nullptr) {
        if (selected_recovery == nullptr || !selected_recovery->checkpoint.report_snapshot)
            return fail(ReplayFenceBindResult::SelectedCheckpointMissing);
        if (selected_recovery->checkpoint.report_snapshot->bank != reference.bank ||
            selected_recovery->checkpoint.report_snapshot->generation != reference.generation ||
            selected_recovery->checkpoint.report_snapshot->digest != reference.digest)
            return fail(ReplayFenceBindResult::SelectedCheckpointMismatch);
    }
    if (runtime_state_ != nullptr && runtime_state_->semantic_identity_compaction_active()) {
        auto selected_lifecycle_lock=runtime_state_->lock_lifecycle();
        security::Key32 manifest_digest{};
        if (!runtime_state_->compaction_authority_matches(storage_epoch,reference.generation,
                reference.bank,reference.digest) ||
            !outbox.semantic_retirement_checkpoint_digest(manifest_digest) ||
            !runtime_state_->semantic_identity_roots_match(manifest_digest))
            return fail(ReplayFenceBindResult::SelectedCheckpointMismatch);
    }

    // Reclamation callbacks may hold the outbox lock. Do not acquire it from
    // inside the replay gate.
    std::unique_lock<std::mutex> lock(replay_gate_mutex_);
    const auto* recovered = selected_recovery;
    if (durability_owner_ != nullptr) {
        if (recovered == nullptr || !recovered->checkpoint.report_snapshot) {
            lock.unlock();
            return fail(ReplayFenceBindResult::SelectedCheckpointMissing);
        }
        if (recovered->checkpoint.report_snapshot->bank != reference.bank ||
            recovered->checkpoint.report_snapshot->generation != reference.generation ||
            recovered->checkpoint.report_snapshot->digest != reference.digest) {
            lock.unlock();
            return fail(ReplayFenceBindResult::SelectedCheckpointMismatch);
        }
    }
    replay_snapshot_ = snapshot;
    replay_reference_ = reference;
    replay_epoch_ = storage_epoch;
    replay_fence_ready_ = true;
    replay_fence_fault_ = false;
    return ReplayFenceBindResult::Bound;
}

ReplayFenceReconcileResult HubRuntime::reconcile_selected_replay_fence(
        const durable::RecoveryState& selected_state,
        durable::RetirementSnapshotRepository& repository,
        storage::RuntimeStateStore& runtime_state,
        std::uint32_t storage_epoch,
        storage::DurableEventOutbox& outbox) {
    ReplayFenceReconcileResult result;
    if (!selected_state.checkpoint.report_snapshot) {
        result.stage = ReplayFenceReconcileStage::SnapshotReferenceMissing;
        return result;
    }

    const auto& reference = *selected_state.checkpoint.report_snapshot;
    durable::RetirementSnapshot snapshot;
    if (!repository.load(reference, snapshot)) {
        result.stage = ReplayFenceReconcileStage::SnapshotReload;
        return result;
    }

    security::Bytes reducer_checkpoint;
    std::uint64_t checkpoint_boundary = 0;
    bool checkpoint_found = false;
    if (!runtime_state.load_checkpoint(reducer_checkpoint, checkpoint_boundary,
                                       checkpoint_found)) {
        result.stage = ReplayFenceReconcileStage::ReducerCheckpointReload;
        return result;
    }
    if (!checkpoint_found) {
        result.stage = ReplayFenceReconcileStage::ReducerCheckpointMissing;
        return result;
    }

    result.publication = outbox.publish_replay_fence_diagnostic(
        storage_epoch, reference, checkpoint_boundary);
    if (result.publication != storage::ReplayFencePublishResult::Published &&
        result.publication != storage::ReplayFencePublishResult::AlreadyPublished) {
        result.stage = ReplayFenceReconcileStage::OutboxPublication;
        return result;
    }

    result.binding = bind_replay_fence_diagnostic(snapshot, storage_epoch,
                                                   reference, outbox);
    if (result.binding != ReplayFenceBindResult::Bound)
        result.stage = ReplayFenceReconcileStage::RuntimeBinding;
    return result;
}

ReplayFenceReconcileResult HubRuntime::reconcile_replay_fence(
        durable::DurableStore& durable_store,
        durable::RetirementSnapshotRepository& repository,
        storage::RuntimeStateStore& runtime_state,
        std::uint32_t storage_epoch,
        storage::DurableEventOutbox& outbox) {
    durable::RecoveryState selected_state;
    if (durability_owner_) {
        const std::lock_guard<std::mutex> lock(replay_gate_mutex_);
        if (durability_owner_->durable_store() != &durable_store ||
            durability_owner_->epoch() != storage_epoch) {
            replay_fence_fault_ = true;
            return {ReplayFenceReconcileStage::DependenciesUnavailable};
        }
        if (!durability_owner_->refresh_recovery_state()) {
            replay_fence_fault_ = true;
            return {ReplayFenceReconcileStage::SelectedStateReload};
        }
        const auto* selected = durability_owner_->recovery_state();
        if (!selected) {
            replay_fence_fault_ = true;
            return {ReplayFenceReconcileStage::SelectedStateReload};
        }
        selected_state = *selected;
    } else if (!durable_store.recover(selected_state)) {
        replay_fence_fault_ = true;
        ReplayFenceReconcileResult result;
        result.stage = ReplayFenceReconcileStage::SelectedStateReload;
        return result;
    }
    return reconcile_selected_replay_fence(selected_state, repository,
                                           runtime_state, storage_epoch, outbox);
}

const char* replay_fence_bind_result_name(ReplayFenceBindResult result) {
    switch (result) {
        case ReplayFenceBindResult::Bound: return "BOUND";
        case ReplayFenceBindResult::InvalidReference: return "INVALID_REFERENCE";
        case ReplayFenceBindResult::InvalidEpoch: return "INVALID_EPOCH";
        case ReplayFenceBindResult::SnapshotEpochMismatch: return "SNAPSHOT_EPOCH_MISMATCH";
        case ReplayFenceBindResult::SnapshotGenerationMissing: return "SNAPSHOT_GENERATION_MISSING";
        case ReplayFenceBindResult::SnapshotGenerationMismatch: return "SNAPSHOT_GENERATION_MISMATCH";
        case ReplayFenceBindResult::OutboxFenceMismatch: return "OUTBOX_FENCE_MISMATCH";
        case ReplayFenceBindResult::SelectedCheckpointMissing: return "SELECTED_CHECKPOINT_MISSING";
        case ReplayFenceBindResult::SelectedCheckpointMismatch: return "SELECTED_CHECKPOINT_MISMATCH";
    }
    return "UNKNOWN";
}

const char* replay_fence_reconcile_stage_id(ReplayFenceReconcileStage stage) {
    switch (stage) {
        case ReplayFenceReconcileStage::Ready: return "RPF00";
        case ReplayFenceReconcileStage::SelectedStateReload: return "RPF01";
        case ReplayFenceReconcileStage::SnapshotReferenceMissing: return "RPF02";
        case ReplayFenceReconcileStage::SnapshotReload: return "RPF03";
        case ReplayFenceReconcileStage::ReducerCheckpointReload: return "RPF04";
        case ReplayFenceReconcileStage::ReducerCheckpointMissing: return "RPF05";
        case ReplayFenceReconcileStage::OutboxPublication: return "RPF06";
        case ReplayFenceReconcileStage::RuntimeBinding: return "RPF07";
        case ReplayFenceReconcileStage::DependenciesUnavailable: return "RPF08";
    }
    return "RPF99";
}

IdentityRetirementEligibility HubRuntime::identity_retirement_eligibility(
        const DomainEvent& event, std::uint8_t enrollment_slot,
        std::uint32_t enrollment_generation,
        const std::array<std::uint8_t, 32>& owner_binding_digest) {
    bool found = false, payload_matches = false;
    std::uint64_t ordinal = 0;
    std::optional<std::uint16_t> minute;
    storage::IdentityOwnerEvidence persisted_owner;
    security::Key32 persisted_digest{};
    if (runtime_state_ == nullptr ||
        !runtime_state_->lookup_identity(event, ordinal, minute, found, payload_matches,
            &persisted_owner, &persisted_digest) || !found || !payload_matches ||
        !persisted_owner.authenticated() || persisted_owner.enrollment_slot != enrollment_slot ||
        persisted_owner.enrollment_generation != enrollment_generation ||
        persisted_owner.binding_digest != owner_binding_digest) {
        return IdentityRetirementEligibility::NotEligible;
    }
    storage::IdentityCompactionRecord record;
    record.event_key = event.key.str();
    record.original_ordinal = ordinal;
    record.local_minute = minute;
    record.payload_digest = persisted_digest;
    record.owner = persisted_owner;
    return identity_record_retirement_eligibility(record);
}

IdentityRetirementEligibility HubRuntime::identity_record_retirement_eligibility(
        const storage::IdentityCompactionRecord& record) {
    const bool semantic=runtime_state_ && runtime_state_->semantic_selection_active();
    if (semantic) {
        EventKey key;
        security::Key32 manifest_digest{};
        if (!parse_identity_event_key(record.event_key,key) || journal_.contains(key) ||
            !journal_.semantic_body_retired_through(record.original_ordinal) ||
            !journal_.semantic_retirement_checkpoint_digest(manifest_digest) ||
            !record.decision_authority.bound() ||
            (activity_authority_binding_ &&
             (record.decision_authority.home_id!=activity_authority_binding_->home_id ||
              record.decision_authority.hub_device_id!=activity_authority_binding_->hub_device_id ||
              record.decision_authority.ownership_epoch!=activity_authority_binding_->ownership_epoch)))
            return IdentityRetirementEligibility::NotEligible;
    }
    if (activity_state_.independent_doors &&
        (record.event_key == activity_state_.last_activity_event_id ||
         std::any_of(activity_state_.door_episodes.begin(),activity_state_.door_episodes.end(),
             [&](const DoorEpisode& door) { return door.anchor_event_id==record.event_key ||
                 door.opening_event_id==record.event_key || door.last_event_id==record.event_key; }) ||
         has_pending_hub_rule_decision_for_source(record.event_key)))
        return IdentityRetirementEligibility::NotEligible;
    EventKey key;
    if (!durable_admission_open() || !replay_fence_ready_ || runtime_state_ == nullptr ||
        record.original_ordinal == 0 || record.original_ordinal > applied_boundary_ ||
        !record.owner.authenticated() ||
        std::all_of(record.payload_digest.begin(), record.payload_digest.end(),
                    [](std::uint8_t b) { return b == 0; }) ||
        !parse_identity_event_key(record.event_key, key) || key.source_id.empty() ||
        key.session_id == 0 || key.sequence == 0 ||
        (!semantic && !journal_.cloud_completed(key) &&
         (journal_.contains(key) ||
          record.original_ordinal > journal_.absent_body_retirement_boundary())) ||
        record.owner.enrollment_slot>=durable::kMaxRetirementNodes)
        return IdentityRetirementEligibility::NotEligible;
    const bool slot_occupied=(replay_snapshot_.occupancy_mask&
        (1U<<record.owner.enrollment_slot))!=0;
    const auto& current_owner=replay_snapshot_.nodes[record.owner.enrollment_slot];
    if (semantic && slot_occupied &&
        current_owner.enrollment_generation>record.owner.enrollment_generation)
        return IdentityRetirementEligibility::EligibleAfterEnrollmentSupersession;
    if (!slot_occupied || current_owner.enrollment_generation!=record.owner.enrollment_generation ||
        current_owner.binding_digest!=record.owner.binding_digest ||
        !retirement_proves_node_durable_retirement(replay_snapshot_,
            record.owner.enrollment_slot,record.owner.enrollment_generation,
            key.session_id,key.sequence)) return IdentityRetirementEligibility::NotEligible;
    return IdentityRetirementEligibility::EligibleWithDurableReplayFence;
}

bool HubRuntime::plan_identity_compaction(storage::IdentityCompactionRetainedVisitor visitor,
        void* visitor_context, storage::IdentityCompactionPlan& plan) {
    plan = {};
    if (!durable_admission_open() || !replay_fence_ready_ || runtime_state_ == nullptr ||
        visitor == nullptr) return false;
    const auto fence_reference = replay_reference_;
    const auto fence_epoch = replay_epoch_;
    struct PlanContext {
        HubRuntime* runtime;
        storage::IdentityCompactionRetainedVisitor visitor;
        void* visitor_context;
    } context{this, visitor, visitor_context};
    auto classifier = [](void* context, const storage::IdentityCompactionRecord& record) {
        auto* plan_context = static_cast<PlanContext*>(context);
        if (!record.owner.authenticated()) return storage::IdentityCompactionDisposition::Retain;
        EventKey key;
        if (!parse_identity_event_key(record.event_key, key))
            return storage::IdentityCompactionDisposition::Blocked;
        if (plan_context->runtime->journal_.contains(key))
            return storage::IdentityCompactionDisposition::Retain;
        const auto eligibility=plan_context->runtime->identity_record_retirement_eligibility(record);
        if (eligibility==IdentityRetirementEligibility::EligibleWithDurableReplayFence)
            return storage::IdentityCompactionDisposition::Fenced;
        if (eligibility==IdentityRetirementEligibility::EligibleAfterEnrollmentSupersession)
            return storage::IdentityCompactionDisposition::Revoked;
        return storage::IdentityCompactionDisposition::Retain;
    };
    auto visit = [](void* context, const storage::IdentityCompactionRecord& record) {
        auto* plan_context = static_cast<PlanContext*>(context);
        return plan_context->visitor(plan_context->visitor_context, record);
    };
    auto classify_existing_fence=[](void* context,
            const storage::IdentityReplayFenceSummary& fence) {
        auto* runtime=static_cast<HubRuntime*>(context);
        if (fence.enrollment_slot==0xff) return storage::IdentityReplayFenceDisposition::Retain;
        if (fence.enrollment_slot>=durable::kMaxRetirementNodes ||
            fence.enrollment_generation==0 ||
            std::all_of(fence.owner_binding_digest.begin(),fence.owner_binding_digest.end(),
                [](std::uint8_t value){return value==0;}))
            return storage::IdentityReplayFenceDisposition::Invalid;
        if ((runtime->replay_snapshot_.occupancy_mask&(1U<<fence.enrollment_slot))==0)
            return storage::IdentityReplayFenceDisposition::Retain;
        if (runtime->replay_snapshot_.nodes[fence.enrollment_slot].enrollment_generation>
                fence.enrollment_generation)
            return storage::IdentityReplayFenceDisposition::Superseded;
        const auto& current=runtime->replay_snapshot_.nodes[fence.enrollment_slot];
        if (current.enrollment_generation!=fence.enrollment_generation ||
            current.binding_digest!=fence.owner_binding_digest)
            return storage::IdentityReplayFenceDisposition::Invalid;
        return storage::IdentityReplayFenceDisposition::Retain;
    };
    const bool planned = runtime_state_->plan_identity_compaction(
        classifier, visit, &context, plan,classify_existing_fence,this);
    if (!planned || !durable_admission_open() || !replay_fence_ready_ ||
        replay_epoch_ != fence_epoch || replay_reference_.bank != fence_reference.bank ||
        replay_reference_.generation != fence_reference.generation ||
        replay_reference_.digest != fence_reference.digest) {
        plan.complete = false;
        if (plan.blocked_records == 0) ++plan.blocked_records;
        return false;
    }
    return true;
}

bool HubRuntime::compact_identity_generation(std::uint32_t safety_reserve_bytes,
        storage::IdentityCompactionPlan& plan) {
#if defined(ESP_PLATFORM) && (!defined(CONFIG_GS_IDENTITY_COMPACTION_ENABLED) || \
                              !CONFIG_GS_IDENTITY_COMPACTION_ENABLED)
    (void)safety_reserve_bytes;(void)plan;
    return false;
#endif
    plan={};
    if(!durable_admission_open() || !replay_fence_ready_ || runtime_state_==nullptr)
        return false;
    auto selected_lifecycle_lock=runtime_state_->lock_lifecycle();
    const auto reference=replay_reference_;
    const auto epoch=replay_epoch_;
    struct Context { HubRuntime* runtime; durable::RetirementSnapshotReference reference;
                     std::uint64_t epoch; } context{this,reference,epoch};
    const auto still_current=[](void* opaque) {
        const auto& current=*static_cast<Context*>(opaque);
        return current.runtime->durable_admission_open() &&
            current.runtime->replay_fence_ready_ && current.runtime->replay_epoch_==current.epoch &&
            current.runtime->replay_reference_.bank==current.reference.bank &&
            current.runtime->replay_reference_.generation==current.reference.generation &&
            current.runtime->replay_reference_.digest==current.reference.digest;
    };
    const auto classify=[](void* opaque,const storage::IdentityCompactionRecord& record) {
        auto& runtime=*static_cast<Context*>(opaque)->runtime;
        if(!record.owner.authenticated())return storage::IdentityCompactionDisposition::Retain;
        EventKey key;
        if(!parse_identity_event_key(record.event_key,key))
            return storage::IdentityCompactionDisposition::Blocked;
        // A retained body still participates in outbox replay and must keep its
        // exact identity row even when the backend and Node have completed.
        if(runtime.journal_.contains(key))return storage::IdentityCompactionDisposition::Retain;
        const auto eligibility=runtime.identity_record_retirement_eligibility(record);
        if (eligibility==IdentityRetirementEligibility::EligibleAfterEnrollmentSupersession)
            return storage::IdentityCompactionDisposition::Revoked;
        return eligibility==IdentityRetirementEligibility::EligibleWithDurableReplayFence
            ? storage::IdentityCompactionDisposition::Fenced
            : storage::IdentityCompactionDisposition::Retain;
    };
    const auto classify_fence=[](void* opaque,
            const storage::IdentityReplayFenceSummary& fence) {
        auto& runtime=*static_cast<Context*>(opaque)->runtime;
        if (fence.enrollment_slot==0xff)
            return storage::IdentityReplayFenceDisposition::Retain;
        if (fence.enrollment_slot>=durable::kMaxRetirementNodes ||
            fence.enrollment_generation==0 ||
            std::all_of(fence.owner_binding_digest.begin(),fence.owner_binding_digest.end(),
                [](std::uint8_t value){return value==0;}))
            return storage::IdentityReplayFenceDisposition::Invalid;
        if ((runtime.replay_snapshot_.occupancy_mask&(1U<<fence.enrollment_slot))==0)
            return storage::IdentityReplayFenceDisposition::Retain;
        if (runtime.replay_snapshot_.nodes[fence.enrollment_slot].enrollment_generation>
                fence.enrollment_generation)
            return storage::IdentityReplayFenceDisposition::Superseded;
        const auto& current=runtime.replay_snapshot_.nodes[fence.enrollment_slot];
        if (current.enrollment_generation!=fence.enrollment_generation ||
            current.binding_digest!=fence.owner_binding_digest)
            return storage::IdentityReplayFenceDisposition::Invalid;
        return storage::IdentityReplayFenceDisposition::Retain;
    };
    security::Bytes authority{'R','F',1};
    const auto epoch_wide=static_cast<std::uint64_t>(epoch);
    for(unsigned i=0;i<8;++i)authority.push_back(static_cast<std::uint8_t>(epoch_wide>>(i*8U)));
    for(unsigned i=0;i<8;++i)authority.push_back(
        static_cast<std::uint8_t>(reference.generation>>(i*8U)));
    authority.push_back(reference.bank);
    authority.insert(authority.end(),reference.digest.begin(),reference.digest.end());
    security::Key32 semantic_manifest_digest{};
    const bool semantic=runtime_state_->semantic_selection_active();
    if (semantic && !journal_.semantic_retirement_checkpoint_digest(semantic_manifest_digest))
        return false;
    const bool compacted=runtime_state_->compact_identity(classify,&context,authority,epoch,
        reference.generation,reference.bank,reference.digest,still_current,&context,
        safety_reserve_bytes,plan,semantic?&semantic_manifest_digest:nullptr,
        classify_fence,&context);
    return compacted && (!semantic ||
        runtime_state_->semantic_identity_roots_match(semantic_manifest_digest));
}

std::optional<std::uint32_t> HubRuntime::authoritative_storage_epoch() const {
    if (!durable_admission_open() || durability_owner_ == nullptr) return std::nullopt;
    return durability_owner_->epoch();
}

bool HubRuntime::radio_callback(const DomainEvent& event) {
    GS_TRACE(gs::log::Category::Hub, "H00", "radio_callback.enter", "-");
    if (!durable_admission_open() || replay_fence_ready_) return false;
    return ingest_.callback_copy(event, peers_);
}

bool HubRuntime::radio_message_callback(const NodeMessage& message, EpochSeconds hub_received_at) {
    if (!durable_admission_open()) return false;
    if (!valid_node_message(message)) {
        GS_ERROR(gs::log::Category::Hub, "H00", "wire_message.rejected", "invalid_node_message");
        return false;
    }
    const bool accepted = radio_callback(domain_event_from_node_message(message, hub_received_at));
    if (accepted && message.power.has_value()) {
        power_telemetry_[message.node_id] = *message.power;
    }
    return accepted;
}

bool HubRuntime::authenticated_radio_message_callback(
    const NodeMessage& message, const std::string& authenticated_node_id,
    const std::string& authenticated_device_id, std::uint64_t transport_session,
    EpochSeconds hub_received_at, std::uint64_t now_monotonic_ms,
    std::uint8_t enrollment_slot, std::uint32_t enrollment_generation,
    std::array<std::uint8_t, 32> owner_binding_digest) {
    if (!durable_admission_open()) return false;
    if (!valid_node_message(message) || message.node_id != authenticated_node_id ||
        authenticated_device_id.empty()) {
        GS_ERROR(gs::log::Category::Hub, "H00", "wire_message.rejected",
                 "invalid_authenticated_node_message");
        return false;
    }
    auto event = domain_event_from_node_message(message, hub_received_at);
    event.key.physical_device_id = authenticated_device_id;
    const bool report_owner_matches = replay_fence_ready_ &&
        enrollment_slot < durable::kMaxRetirementNodes && enrollment_generation != 0 &&
        (replay_snapshot_.occupancy_mask & (1U << enrollment_slot)) != 0 &&
        replay_snapshot_.nodes[enrollment_slot].enrollment_generation == enrollment_generation &&
        replay_snapshot_.nodes[enrollment_slot].binding_digest == owner_binding_digest;
    if (replay_fence_ready_ && (enrollment_slot >= durable::kMaxRetirementNodes ||
        enrollment_generation == 0 || std::all_of(owner_binding_digest.begin(),
            owner_binding_digest.end(), [](std::uint8_t b) { return b == 0; }))) return false;
    // The selected Node report is also the owner boundary for a reclaimed
    // source slot. Do not admit observations from a superseded enrollment.
    if (replay_fence_ready_ && !report_owner_matches) return false;
    if (runtime_state_ != nullptr) {
        bool semantic_replay=false;
        if (!runtime_state_->semantic_replay_fence_rejects(event.key,enrollment_slot,
                enrollment_generation,owner_binding_digest,semantic_replay)) {
            replay_fence_fault_=true;
            return false;
        }
        if (semantic_replay) return false;
    }
    if (report_owner_matches && retirement_proves_node_durable_retirement(
            replay_snapshot_, enrollment_slot, enrollment_generation,
            event.key.session_id, event.key.sequence)) {
        bool found = false, payload_matches = false;
        std::uint64_t ordinal = 0;
        std::optional<std::uint16_t> minute;
        if (!runtime_state_ || !runtime_state_->lookup_identity(event, ordinal, minute,
                found, payload_matches)) {
            replay_fence_fault_ = true;
            return false;
        }
        // Retained exact identities preserve ordinary duplicate and conflict
        // behavior. Once a body/identity is ever reclaimed, the fence remains
        // authoritative and rejects this stale key before new admission.
        if (!found) return false;
    }
    const bool accepted = ingest_.callback_copy_authenticated(
        event, peers_,
        authenticated_node_id, transport_session);
    if (accepted && enrollment_generation != 0 && enrollment_slot < durable::kMaxRetirementNodes &&
        std::any_of(owner_binding_digest.begin(), owner_binding_digest.end(),
                    [](std::uint8_t b) { return b != 0; })) {
        storage::IdentityOwnerEvidence owner;
        owner.enrollment_slot = enrollment_slot;
        owner.enrollment_generation = enrollment_generation;
        owner.binding_digest = owner_binding_digest;
        ingress_identity_owners_[event.key.str()] = {event.key.source_id, owner};
    }
    if (accepted && now_monotonic_ms != 0)
        (void)observe_authenticated_contact(authenticated_node_id,
                                            transport_session, now_monotonic_ms, 0,
                                            CloudContactKind::AuthenticatedEvent);
    if (accepted && message.power.has_value())
        power_telemetry_[message.node_id] = *message.power;
    return accepted;
}

bool HubRuntime::checkpoint_state() {
    return checkpoint_state_impl(false);
}

bool HubRuntime::checkpoint_state_impl(bool event_capacity_preflighted,
        AdmissionRefusalStage* failure_stage,
        storage::IntentSelectionFailure* intent_failure) {
    if (failure_stage) *failure_stage = AdmissionRefusalStage::CheckpointSelection;
    if (intent_failure) *intent_failure = storage::IntentSelectionFailure::None;
    if (!runtime_state_) return true;
    security::Bytes bytes;
    if (checkpoint_fault_ || !HubCheckpointCodec::encode(*this, bytes)) {
        if (failure_stage) *failure_stage = AdmissionRefusalStage::ReducerCheckpointPreview;
        checkpoint_fault_ = true;
        return false;
    }
    if (!(runtime_state_->selected_intent_reference() ?
          (event_capacity_preflighted
              ? runtime_state_->save_checkpoint_with_rule_intents_preflighted(
                    bytes, applied_boundary_, pending_rule_decisions_, intent_failure)
              : runtime_state_->save_checkpoint_with_rule_intents(
                    bytes, applied_boundary_, pending_rule_decisions_)) :
          runtime_state_->save_checkpoint(bytes, applied_boundary_))) {
        checkpoint_fault_ = true;
        return false;
    }
    if (runtime_state_->selected_intent_reference()) pending_rule_decisions_.clear();
    return true;
}

bool HubRuntime::recover_native_outbox(storage::DurableEventOutbox& outbox,
        InitialEnrollmentResolver resolve, void* owner_context,
        storage::RuntimeStateFiles* recovery_archive) {
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    const auto recovery_start_us = esp_timer_get_time();
    const auto trace_recovery = [recovery_start_us](const char* stage, unsigned result) {
        ESP_LOGI("gs_hub_runtime", "GS117_DEV_NATIVE_RECOVERY stage=%s result=%u elapsed_us=%lld",
                 stage, result, static_cast<long long>(esp_timer_get_time() - recovery_start_us));
    };
#endif
    if (!runtime_state_ || !durability_owner_ || !resolve || journal_replayed_ ||
        state_applied_ || ingest_.size()!=0 ||
        durability_owner_->state()!=durable::DurabilityOwnerState::Ready) return false;
    security::Bytes initial_checkpoint; std::uint64_t initial_boundary=0; bool initial_found=false;
    const bool initial_loaded = runtime_state_->load_checkpoint(
        initial_checkpoint, initial_boundary, initial_found);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    trace_recovery("checkpoint_before_outbox", initial_loaded ? (initial_found ? 2U : 1U) : 0U);
#endif
    if (!initial_loaded ||
        (!initial_found && !outbox.initial_storage_empty())) return false;
    struct Context {
        HubRuntime& runtime; storage::DurableEventOutbox& outbox;
        InitialEnrollmentResolver resolve; void* owner_context;
        const DomainEvent* event{nullptr}; storage::IdentityOwnerEvidence owner{};
    } context{*this,outbox,resolve,owner_context,nullptr,{}};
    // A noncapturing callback shares the existing runtime, not a second reducer.
    struct Proof {
        static bool candidate(void* opaque,std::uint64_t ordinal,const std::string& key,
                const security::Bytes& payload,std::uint32_t epoch,
                const durable::ReportSnapshotReference& witness) {
            auto& c=*static_cast<Context*>(opaque);
            DomainEvent event; security::Bytes checkpoint; bool found=false;
            storage::IdentityOwnerEvidence current;
            if (ordinal!=1 || !HubJournal::decode_event_payload(payload,event) ||
                event.key.str()!=key || !c.runtime.runtime_state_->inspect_initial(
                    &event,checkpoint,found,c.owner) || !found ||
                !c.resolve(c.owner_context,event,current) || !current.authenticated() ||
                current.enrollment_slot!=c.owner.enrollment_slot ||
                current.enrollment_generation!=c.owner.enrollment_generation ||
                current.binding_digest!=c.owner.binding_digest ||
                !HubCheckpointCodec::restore(c.runtime,checkpoint)) return false;
            c.event=&event;
            const auto validator=[](void* p,const durable::RetirementSnapshot& report) {
                auto& x=*static_cast<Context*>(p);
                if (report.storage_epoch!=1 || report.legacy_binding_domain ||
                    x.owner.enrollment_slot>=report.nodes.size()) return false;
                const auto slot=x.owner.enrollment_slot;
                if ((report.occupancy_mask & (1U<<slot))!=0 &&
                    (report.nodes[slot].enrollment_generation!=x.owner.enrollment_generation ||
                     report.nodes[slot].binding_digest!=x.owner.binding_digest)) return false;
                return !durable::retirement_proves_node_durable_retirement(report,slot,
                    x.owner.enrollment_generation,x.event->key.session_id,x.event->key.sequence);
            };
            const bool valid=c.runtime.durability_owner_->verify_native_zero_history(
                validator,&c,epoch,witness);
            c.event=nullptr;
            return valid;
        }
    };
    auto recovery=outbox.recover(Proof::candidate,&context);
    // Only the exceptional, independently proved dense overlap path may
    // publish a repair. Unknown or conflicting histories stay closed.
    if (recovery==storage::OutboxRecovery::IntegrityFailure && recovery_archive &&
        initial_found && initial_boundary!=0 && !durable_admission_open()) {
        const auto* selected=durability_owner_->recovery_state();
        auto* repository=durability_owner_->retirement_repository();
        const auto epoch=durability_owner_->epoch();
        if (selected && repository && epoch && *epoch!=0 &&
            !selected->checkpoint.migration_view && !selected->checkpoint.legacy_dedupe_unverified &&
            selected->checkpoint.report_snapshot &&
            runtime_state_->prepare_overlap_inventory(initial_boundary) &&
            HubCheckpointCodec::restore(*this,initial_checkpoint)) {
            struct OverlapOwner {
                Context* boot;
                durable::RetirementSnapshotRepository* repository;
                durable::ReportSnapshotReference report;
                durable::RetirementSnapshot snapshot;
                const security::Bytes* checkpoint;
                std::uint32_t epoch;
                std::uint64_t boundary, generation, last;
                security::Key32 registry;
            } owner{&context,repository,*selected->checkpoint.report_snapshot,{},
                    &initial_checkpoint,*epoch,initial_boundary,
                    selected->checkpoint_generation,selected->last_ordinal,
                    selected->checkpoint.registry_table_digest};
            storage::DurableEventOutbox::HistoricalOverlapProof proof;
            proof.storage_epoch=owner.epoch; proof.report=owner.report;
            proof.checkpoint_boundary=owner.boundary; proof.context=&owner;
            proof.authority_current=[](void* opaque) {
                auto& o=*static_cast<OverlapOwner*>(opaque);
                auto& r=o.boot->runtime;
                if (r.durable_admission_open() || r.journal_replayed_ || r.state_applied_ ||
                    !r.runtime_state_->overlap_inventory_current() ||
                    !r.durability_owner_->refresh_recovery_state()) return false;
                const auto* s=r.durability_owner_->recovery_state();
                if (!s || s->storage_epoch!=o.epoch || s->checkpoint_generation!=o.generation ||
                    s->last_ordinal!=o.last || s->checkpoint.registry_table_digest!=o.registry ||
                    s->checkpoint.migration_view || s->checkpoint.legacy_dedupe_unverified ||
                    !s->checkpoint.report_snapshot) return false;
                const auto& ref=*s->checkpoint.report_snapshot;
                if (ref.bank!=o.report.bank || ref.generation!=o.report.generation ||
                    ref.digest!=o.report.digest || !o.repository->load(ref,o.snapshot) ||
                    o.snapshot.storage_epoch!=o.epoch || o.snapshot.legacy_binding_domain ||
                    !r.runtime_state_->compaction_authority_matches(o.epoch,ref.generation,
                                                                   ref.bank,ref.digest)) return false;
                security::Bytes checkpoint; std::uint64_t boundary=0; bool found=false;
                return r.runtime_state_->load_checkpoint(checkpoint,boundary,found) && found &&
                    boundary==o.boundary && checkpoint==*o.checkpoint;
            };
            proof.verify_obligation=[](void* opaque,std::uint64_t ordinal,
                    const std::string& key,const security::Bytes& payload,bool completed) {
                auto& o=*static_cast<OverlapOwner*>(opaque);
                DomainEvent event; storage::IdentityOwnerEvidence persisted,current;
                security::Bytes canonical;
                std::uint64_t observed=0; std::optional<std::uint16_t> minute;
                bool found=false,matches=false;
                if (!HubJournal::decode_event_payload(payload,event) || event.key.str()!=key ||
                    !HubJournal::encode_event_payload(event,canonical) || canonical!=payload ||
                    !o.boot->runtime.runtime_state_->lookup_identity(event,observed,minute,found,matches,
                                                                   &persisted) ||
                    !found || !matches || observed!=ordinal || !persisted.authenticated() ||
                    !o.boot->resolve(o.boot->owner_context,event,current) || !current.authenticated() ||
                    current.enrollment_slot!=persisted.enrollment_slot ||
                    current.enrollment_generation!=persisted.enrollment_generation ||
                    current.binding_digest!=persisted.binding_digest ||
                    persisted.enrollment_slot>=o.snapshot.nodes.size()) return false;
                const auto slot=persisted.enrollment_slot;
                const bool occupied=(o.snapshot.occupancy_mask & (1U<<slot))!=0;
                if (occupied && (o.snapshot.nodes[slot].enrollment_generation!=persisted.enrollment_generation ||
                                 o.snapshot.nodes[slot].binding_digest!=persisted.binding_digest)) return false;
                // The selected authenticated receipt supplies backend completion;
                // exact independent identity and Node retirement proof authorize
                // substitution into the existing snapshot. Pending bodies remain
                // pending even when Node has retired its local copy.
                return !completed || (occupied && durable::retirement_proves_node_durable_retirement(
                    o.snapshot,slot,persisted.enrollment_generation,event.key.session_id,event.key.sequence));
            };
            if (proof.authority_current(proof.context) &&
                outbox.repair_historical_overlap(proof,*recovery_archive))
                recovery=storage::OutboxRecovery::Ready;
        }
    }
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    trace_recovery("outbox_recover", static_cast<unsigned>(recovery));
#endif
    if ((recovery!=storage::OutboxRecovery::Ready && recovery!=storage::OutboxRecovery::Empty) ||
        !outbox.healthy()) return false;
    security::Bytes checkpoint; std::uint64_t boundary=0; bool found=false;
    const bool checkpoint_loaded = runtime_state_->load_checkpoint(checkpoint,boundary,found);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    trace_recovery("checkpoint_after_outbox", checkpoint_loaded);
#endif
    if (!checkpoint_loaded) return false;
    if (!found) {
        if (!outbox.initial_inventory_empty()) return false;
        const auto empty=[](void* opaque) {
            auto& c=*static_cast<Context*>(opaque);
            security::Bytes checkpoint; bool found=false;
            storage::IdentityOwnerEvidence unused;
            if (!c.outbox.initial_inventory_empty() ||
                !c.runtime.runtime_state_->inspect_initial(nullptr,checkpoint,found,unused) || found)
                return false;
            const auto report=[](void*,const durable::RetirementSnapshot& value) {
                return value.storage_epoch==1 && !value.legacy_binding_domain && value.occupancy_mask==0;
            };
            return c.runtime.durability_owner_->verify_native_zero_history(report,nullptr,0,{});
        };
        if (!runtime_state_->recover(0,empty,&context) ||
            !HubCheckpointCodec::encode(*this,checkpoint) ||
            !runtime_state_->save_checkpoint(checkpoint,0)) return false;
    }
    return true;
}

bool HubRuntime::restore_from_journal() {
    if (journal_replayed_ || state_applied_ || ingest_.size() != 0 || !journal_.persistent()) return false;
    bool checkpoint_needed = runtime_state_ == nullptr;
    if (runtime_state_) {
        // Fresh ledger is allowed only for a genuinely empty outbox. Existing
        // body-only installations require explicit migration, never auto-reset.
        if (!runtime_state_->recover(journal_.size()) ||
            !runtime_state_->compaction_authority_matches(
                replay_fence_ready_ ? replay_epoch_ : 0,
                replay_fence_ready_ ? replay_reference_.generation : 0,
                replay_fence_ready_ ? replay_reference_.bank : 0,
                replay_fence_ready_ ? replay_reference_.digest : security::Key32{})) {
            checkpoint_fault_=true; return false;
        }
        security::Bytes bytes; bool found=false; std::uint64_t boundary=0;
        if (!runtime_state_->load_checkpoint(bytes,boundary,found)) { checkpoint_fault_=true; return false; }
        // Native startup reconciles the selected Node report before identity
        // recovery. A compacted semantic root becomes visible only after
        // recover(), so authenticate its manifest and checkpoint anchor now
        // before restoring the reducer or admitting the next observation.
        if (runtime_state_->semantic_identity_compaction_active()) {
            security::Key32 manifest_digest{};
            if (!replay_fence_ready_ ||
                !journal_.semantic_retirement_checkpoint_digest(manifest_digest) ||
                !runtime_state_->semantic_identity_roots_match(manifest_digest)) {
                checkpoint_fault_=true;
                return false;
            }
        }
        if (found && !HubCheckpointCodec::restore(*this,bytes)) { checkpoint_fault_=true; return false; }
        if (runtime_state_->selected_intent_reference() && !pending_rule_decisions_.empty()) {
            checkpoint_fault_=true; return false;
        }
        applied_boundary_=boundary;
        checkpoint_needed = !found || boundary < journal_.size();
        if (!found && !checkpoint_state()) return false;
        // A recovered checkpoint may be anchored by a legacy semantic root
        // that has no same-ordinal successor link. If no journal observations
        // remain after its boundary, preserve the exact authenticated bytes
        // instead of re-encoding equivalent reducer state during startup.
    }
    struct ReplayContext { HubRuntime* runtime; std::uint64_t last_ordinal{0}; } context{this};
    const auto replay_event = [](void* opaque, std::uint64_t ordinal,
                                 const DomainEvent& event) -> bool {
        auto& replay = *static_cast<ReplayContext*>(opaque);
        auto& runtime = *replay.runtime;
        if (ordinal == 0 || ordinal <= replay.last_ordinal) return false;
        replay.last_ordinal = ordinal;
        std::optional<std::uint16_t> minute;
        storage::IdentityDecisionAuthorityContext decision_context;
        storage::IdentityOwnerEvidence owner;
        if (runtime.runtime_state_ &&
            !runtime.runtime_state_->identity_context(event.key,ordinal,minute,&event,
                                                       &decision_context,&owner)) return false;
        if (ordinal <= runtime.applied_boundary_) return true;
        // A checkpoint permits absence only through its own boundary. Any gap
        // after that boundary leaves an uncheckpointed reducer transition
        // unprovable, so recovery must fail closed rather than skip it.
        const auto rule_context=runtime.activity_event_context(event,&owner);
        if (ordinal != runtime.applied_boundary_ + 1U ||
            !RulesCore::activity_admission_ready(runtime.activity_state_,event,rule_context)) return false;
        auto signals = runtime.apply_committed_event(event,minute,&owner);
        CloudAuthorityBinding recovered_binding;
        const CloudAuthorityBinding* binding = nullptr;
        if (decision_context.bound()) {
            recovered_binding = {decision_context.home_id,
                decision_context.hub_device_id, decision_context.ownership_epoch};
            binding = &recovered_binding;
        }
        const auto decided_at = decision_context.bound()
            ? decision_context.decided_at_utc
            : (event.received_at > 0 ? event.received_at : event.occurred_at);
        if (!runtime.append_rule_decisions(signals, decided_at, event.key.str(), binding))
            return false;
        runtime.applied_boundary_=ordinal;
        return true; // Recovery never routes historical notification effects.
    };
    if (!journal_.for_each_with_ordinal(replay_event,&context) ||
        applied_boundary_ != journal_.size() || (checkpoint_needed && !checkpoint_state())) {
        checkpoint_fault_=true; return false;
    }
    journal_replayed_=true;
    return true;
}

std::vector<RuleSignalDecision> HubRuntime::apply_committed_event(
    const DomainEvent& event, std::optional<std::uint16_t> local_minute,
    const storage::IdentityOwnerEvidence* owner) {
    routine_.set_coverage(coverage_.current(event.received_at));
    routine_.apply(event);
    state_applied_ = true;
    if (local_minute.has_value()) {
        const RuleEvaluationContext context=activity_event_context(event,owner);
        auto applicable_config = activity_config_;
        if (event.activity_episode && event.activity_episode->policy)
            applicable_config.night_visit_merge_seconds =
                event.activity_episode->policy->night_visit_merge_seconds;
        return RulesCore::apply_activity_event(
            activity_state_, applicable_config, event, *local_minute, context);
    }
    // Preserve the source occurrence for chronology, but mark it unsuitable
    // as an inactivity anchor until an authenticated-time event re-establishes
    // the timer context.
    const bool positive_motion = event.kind == EventKind::Motion ||
        event.kind == EventKind::MotionSummary;
    const bool source_time_trusted = event.occurred_at > 0 && event.uncertainty_s == 0;
    if (positive_motion || is_activity(event.kind)) {
        if (!activity_state_.last_activity_at ||
            (source_time_trusted && event.occurred_at >= *activity_state_.last_activity_at)) {
            activity_state_.last_activity_at = event.occurred_at;
            activity_state_.last_activity_event_id = event.key.str();
        }
        // Without a selected trusted Home-time context this event cannot
        // refresh a timer anchor, even if the source timestamp is present.
        // An uncertain positive observation also makes a no-activity result
        // unsupported until trusted time is re-established.
        activity_state_.last_activity_time_trusted = false;
        if (positive_motion) {
            for (auto& door : activity_state_.door_episodes)
                if (!door.open && (!source_time_trusted ||
                    event.occurred_at >= door.anchor_at)) door.activity_seen = true;
            if (activity_state_.door_closed_at && (!source_time_trusted ||
                event.occurred_at >= *activity_state_.door_closed_at))
                activity_state_.post_door_activity_seen = true;
        }
    }
    return {};
}

RuleEvaluationContext HubRuntime::activity_event_context(
        const DomainEvent& event, const storage::IdentityOwnerEvidence* owner) const {
    RuleEvaluationContext context{routine_.state().mode,
        coverage_.current(event.received_at),true};
    if (owner!=nullptr && owner->authenticated()) {
        context.enrollment_slot=owner->enrollment_slot;
        context.enrollment_generation=owner->enrollment_generation;
        context.owner_binding_digest=owner->binding_digest;
    }
    if (!activity_state_.independent_doors || owner==nullptr || !owner->authenticated() ||
        (event.kind!=EventKind::DoorOpen && event.kind!=EventKind::DoorClosed)) return context;

    const bool owner_current=replay_fence_ready_ &&
        owner->enrollment_slot<durable::kMaxRetirementNodes &&
        (replay_snapshot_.occupancy_mask&(1U<<owner->enrollment_slot))!=0 &&
        replay_snapshot_.nodes[owner->enrollment_slot].enrollment_generation==
            owner->enrollment_generation &&
        replay_snapshot_.nodes[owner->enrollment_slot].binding_digest==owner->binding_digest;
    for (std::size_t index=0;index<activity_state_.door_episodes.size();++index) {
        const auto& door=activity_state_.door_episodes[index];
        if (door.open || (!door.activity_seen && !door.alerted &&
                activity_config_.post_door_inactivity_enabled)) continue;
        if (door.enrollment_slot==0xff || door.enrollment_generation==0) continue;
        const bool same_source=door.source_id==event.key.source_id &&
            door.physical_device_id==event.key.physical_device_id;
        const bool same_owner=same_source && door.enrollment_slot==owner->enrollment_slot &&
            door.enrollment_generation==owner->enrollment_generation &&
            door.owner_binding_digest==owner->binding_digest;
        const bool replacement=owner_current && door.enrollment_slot==owner->enrollment_slot &&
            owner->enrollment_generation>
                std::max(door.enrollment_generation,door.replaced_enrollment_generation);
        if (!same_owner && !replacement) continue;
        // A new episode of the same authenticated source may advance the
        // terminal reducer row. Its earlier accepted results independently
        // retain their source identities until exact backend completion.
        // Ownership replacement still requires the old result dependencies
        // to be resolved before reusing the physical slot.
        if (!same_owner && ((!door.opening_event_id.empty() &&
             has_pending_hub_rule_decision_for_source(door.opening_event_id)) ||
            (!door.anchor_event_id.empty() &&
             has_pending_hub_rule_decision_for_source(door.anchor_event_id)))) continue;
        context.reusable_door_slot=static_cast<std::int8_t>(index);
        break;
    }
    return context;
}

// @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
// Consume one admitted event, apply privacy policy, commit and update the reducer.
// Duplicate journal identities receive an ACK without repeating reducer effects.
std::optional<ProcessResult> HubRuntime::run_state_once(
        std::optional<std::uint16_t> local_minute,
        const CloudAuthorityBinding* decision_authority) {
    GS_TRACE(gs::log::Category::Hub, "H00", "run_state_once.enter", "-");
    if (!durable_admission_open()) return std::nullopt;
    // Target rule state is scoped to the signed Home/epoch configuration that
    // initialized it. A missing or changed authority disables time-dependent
    // interpretation; raw Node events can still be durably admitted.
    if (activity_authority_binding_ && local_minute &&
        (decision_authority == nullptr ||
         !(*decision_authority == *activity_authority_binding_))) {
        local_minute.reset();
        decision_authority = nullptr;
    }
    auto event = ingest_.pop();
    if (!event) return std::nullopt;
    storage::IdentityOwnerEvidence ingress_owner;
    const auto owner_it = ingress_identity_owners_.find(event->key.str());
    if (owner_it != ingress_identity_owners_.end()) {
        ingress_owner = owner_it->second.evidence;
        ingress_identity_owners_.erase(owner_it);
    }
    storage::IdentityOwnerEvidence event_owner=ingress_owner;
    // Hub receipt time is observation metadata, not a Node-authored field.
    // Keep the original durable timestamp across authenticated retries. All
    // Node payload fields still pass the exact identity digest check below.
    // No missing/reclaimed body is reconstructed or authorized by this step.
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    const auto receipt_start_us = esp_timer_get_time();
#endif
    const bool restore_receipt = ingress_owner.authenticated() && journal_.contains(event->key);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    const auto receipt_lookup_us = esp_timer_get_time() - receipt_start_us;
    std::int64_t receipt_scan_us = 0;
#endif
    if (restore_receipt) {
        struct OriginalReceipt { DomainEvent* incoming; bool found{false}; } receipt{&*event};
        const bool scanned = journal_.for_each([](void* opaque, const DomainEvent& stored) {
                auto& receipt = *static_cast<OriginalReceipt*>(opaque);
                if (stored.key.str() == receipt.incoming->key.str()) {
                    receipt.incoming->received_at = stored.received_at;
                    receipt.found = true;
                }
                return true;
            }, &receipt);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        receipt_scan_us = esp_timer_get_time() - receipt_start_us - receipt_lookup_us;
#endif
        if (!scanned || !receipt.found) {
            return ProcessResult{event->key, AckClass::Rejected, false, {}};
        }
    }
    const bool passive = is_passive_sensor_event(event->kind);
    // Identity selection happened after the original admission policy check.
    // Finish that owned native first transaction, even if configuration changed
    // while it was pending. Fresh passive evidence keeps the privacy policy;
    // reducer interpretation remains suppressed by the current mode.
    const auto* native = durability_owner_ ? durability_owner_->recovery_state() : nullptr;
    const bool initial_prepared = runtime_state_ && runtime_state_->has_prepared_identity() &&
        journal_.size()==0 && native && native->storage_epoch==1 &&
        native->checkpoint.fresh_registry_domain && native->checkpoint.registry_owner_domain;
    if (routine_.state().mode == HomeMode::Privacy && passive && !initial_prepared) {
        return ProcessResult{event->key, AckClass::DiscardedPolicy, false, {}};
    }
    bool duplicate = false;
    bool identity_already_prepared = false;
    std::vector<HubRuleDecisionIntent> preflighted_intents;
    auto lifecycle_lock = runtime_state_ ? runtime_state_->lock_lifecycle()
        : std::unique_lock<std::recursive_mutex>();

    CloudAuthorityBinding replay_binding;
    if (runtime_state_) {
        bool identity_found = false, payload_matches = false;
        std::uint64_t identity_ordinal = 0;
        std::optional<std::uint16_t> original_minute;
        storage::IdentityDecisionAuthorityContext original_decision_context;
        storage::IdentityOwnerEvidence prepared_owner;
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        const auto identity_start_us = esp_timer_get_time();
#endif
        if (!runtime_state_->lookup_identity(*event, identity_ordinal,
                original_minute, identity_found, payload_matches,&prepared_owner,
                nullptr, &original_decision_context)) {
            checkpoint_fault_ = true;
            return ProcessResult{event->key, AckClass::Rejected, false, {}};
        }
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        const auto identity_us = esp_timer_get_time() - identity_start_us;
#endif
        duplicate = journal_.contains(event->key);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        const auto contains_us = esp_timer_get_time() - identity_start_us - identity_us;
        if (receipt_lookup_us + receipt_scan_us + identity_us + contains_us >= 250000) {
            ESP_LOGI("gs_hub_runtime",
                     "GS117_DEV_ADMISSION event_id=%s receipt_lookup_us=%lld receipt_scan_us=%lld "
                     "identity_us=%lld contains_us=%lld identity_found=%d body_present=%d payload_match=%d",
                     event->key.str().c_str(), static_cast<long long>(receipt_lookup_us),
                     static_cast<long long>(receipt_scan_us), static_cast<long long>(identity_us),
                     static_cast<long long>(contains_us), identity_found, duplicate, payload_matches);
        }
#endif
        if (!identity_found && runtime_state_->has_prepared_identity())
            return ProcessResult{event->key,AckClass::Rejected,false,{}};
        if (identity_found) {
            if (!payload_matches) {
                return ProcessResult{event->key, AckClass::Rejected, false, {}};
            }
            // Exact identities remain durable after their backend-synchronized
            // bodies have been reclaimed. A retry for an identity covered by
            // the durable reducer checkpoint is acknowledged without replaying
            // business effects. A missing body beyond that boundary is corrupt.
            if (duplicate || identity_ordinal <= applied_boundary_)
                return ProcessResult{event->key, AckClass::Durable, false, {}};
            if (identity_ordinal != journal_.size() + 1U) {
                checkpoint_fault_ = true;
                return ProcessResult{event->key, AckClass::Rejected, false, {}};
            }
            if (prepared_owner.authenticated() &&
                (!ingress_owner.authenticated() ||
                 prepared_owner.enrollment_slot!=ingress_owner.enrollment_slot ||
                 prepared_owner.enrollment_generation!=ingress_owner.enrollment_generation ||
                 prepared_owner.binding_digest!=ingress_owner.binding_digest))
                return ProcessResult{event->key,AckClass::Rejected,false,{}};
            if (prepared_owner.authenticated()) event_owner=prepared_owner;
            // A prepared identity can outlive a failed/unpublished event head.
            // Continue the same transaction so the outbox can finish publication.
            // Its original local-time context is part of the durable identity
            // row; a retry may arrive after the Hub's clock context changed.
            local_minute = original_minute;
            if (original_decision_context.bound()) {
                // A prepared event can only recreate its original publication
                // under the exact authority captured before its first commit.
                replay_binding = {original_decision_context.home_id,
                    original_decision_context.hub_device_id,
                    original_decision_context.ownership_epoch};
                decision_authority = &replay_binding;
            } else {
                decision_authority = nullptr;
            }
            identity_already_prepared = true;
        }
        // The single owner holds admission serialized through all writes below.
        // Check exact next reducer bounds, both indexes and complete immediate
        // workspace before publishing a new identity. Uncertain I/O still uses
        // the existing exact prepared retry; no identity abort/deletion is added.
        {
            security::Bytes next_checkpoint;
            storage::IdentityDecisionAuthorityContext decision_context;
            const auto decision_time = event->received_at > 0
                ? event->received_at : event->occurred_at;
            const storage::IdentityDecisionAuthorityContext* decision_context_ptr = nullptr;
            if (decision_authority != nullptr && local_minute && decision_time > 0 &&
                !decision_authority->home_id.empty() &&
                !decision_authority->hub_device_id.empty() &&
                decision_authority->ownership_epoch != 0) {
                decision_context.home_id = decision_authority->home_id;
                decision_context.hub_device_id = decision_authority->hub_device_id;
                decision_context.ownership_epoch = decision_authority->ownership_epoch;
                decision_context.decided_at_utc = decision_time;
                decision_context_ptr = &decision_context;
            }
            std::uint64_t intent_workspace = 0;
            std::uint64_t workspace = 0;
            std::uint64_t protected_intent_consumed = 0;
            bool intent_capacity_exhausted = false;
            storage::IntentAdmissionFailure intent_admission_failure=
                storage::IntentAdmissionFailure::None;
            if (!HubCheckpointCodec::encode_after_event(*this, *event, local_minute,
                    decision_authority, next_checkpoint, &intent_workspace,
                    &intent_capacity_exhausted, &protected_intent_consumed,
                    &preflighted_intents, &intent_admission_failure,
                    event_owner.authenticated()?&event_owner:nullptr))
                return ProcessResult{event->key, AckClass::Rejected, false, {},
                    intent_capacity_exhausted ? AdmissionRefusalStage::IntentCapacity
                                              : AdmissionRefusalStage::ReducerCheckpointPreview,
                    storage::IntentSelectionFailure::None, intent_admission_failure};
            if (!runtime_state_->admission_workspace(*event, journal_.size() + 1U,
                    next_checkpoint.size(), workspace, decision_context_ptr,
                    event_owner.authenticated()?&event_owner:nullptr))
                return ProcessResult{event->key, AckClass::Rejected, false, {},
                    AdmissionRefusalStage::IdentityWorkspace};
            if (intent_workspace > UINT64_MAX - workspace)
                return ProcessResult{event->key, AckClass::Rejected, false, {},
                    AdmissionRefusalStage::WorkspaceOverflow};
            if (!journal_.admission_ready(*event, workspace + intent_workspace,
                    identity_already_prepared, protected_intent_consumed))
                return ProcessResult{event->key, AckClass::Rejected, false, {},
                    AdmissionRefusalStage::OutboxWorkspace};
        }
        storage::IdentityDecisionAuthorityContext decision_context;
        const auto decision_time = event->received_at > 0
            ? event->received_at : event->occurred_at;
        const storage::IdentityDecisionAuthorityContext* decision_context_ptr = nullptr;
        if (decision_authority != nullptr && local_minute && decision_time > 0 &&
            !decision_authority->home_id.empty() && !decision_authority->hub_device_id.empty() &&
            decision_authority->ownership_epoch != 0) {
            decision_context.home_id = decision_authority->home_id;
            decision_context.hub_device_id = decision_authority->hub_device_id;
            decision_context.ownership_epoch = decision_authority->ownership_epoch;
            decision_context.decided_at_utc = decision_time;
            decision_context_ptr = &decision_context;
        }
        if (duplicate || (!identity_already_prepared && !runtime_state_->prepare_identity(
                *event, journal_.size() + 1U, local_minute,
                ingress_owner.authenticated() ? &ingress_owner : nullptr,
                decision_context_ptr))) {
            if (duplicate) checkpoint_fault_ = true;
            return ProcessResult{event->key, AckClass::Rejected, false, {}};
        }
    } else {
        duplicate = journal_.contains(event->key);
        if (duplicate)
            return ProcessResult{event->key, AckClass::Durable, false, {}};
    }
    const auto committed = journal_.commit(*event, identity_already_prepared);
    if (committed == CommitResult::Full || committed == CommitResult::StorageFault) {
        GS_ERROR(gs::log::Category::Storage, "H00", "event.rejected",
                 committed == CommitResult::Full ? "hub_journal_full" : "hub_journal_fault");
        return ProcessResult{event->key, AckClass::Rejected, false, {}};
    }
    if (committed == CommitResult::Duplicate) {
        // A lost ACK may replay the same business event after a Node reboot.
        // Acknowledge the known identity without applying rules a second time.
        return ProcessResult{event->key, AckClass::Durable, false, {}};
    }
    if(runtime_state_ && (!runtime_state_->confirm_event_publication(journal_.size()) ||
        !runtime_state_->identity_context(event->key,journal_.size(),local_minute,&*event))) {
        checkpoint_fault_=true; return ProcessResult{event->key,AckClass::Rejected,false,{}};
    }
    auto signals = apply_committed_event(*event, local_minute,
        event_owner.authenticated()?&event_owner:nullptr);
    const auto decision_time = event->received_at > 0
        ? event->received_at : event->occurred_at;
    bool intent_capacity_exhausted = false;
    if (!append_rule_decisions(signals, decision_time, event->key.str(),
                               decision_authority, &intent_capacity_exhausted, nullptr,
                               nullptr, runtime_state_ && runtime_state_->selected_intent_reference()
                                   ? &preflighted_intents : nullptr)) {
        checkpoint_fault_ = true;
        return ProcessResult{event->key, AckClass::Rejected, false, {},
            intent_capacity_exhausted ? AdmissionRefusalStage::IntentCapacity
                                      : AdmissionRefusalStage::ReducerCheckpointPreview};
    }
    applied_boundary_=journal_.size();
    AdmissionRefusalStage checkpoint_failure=AdmissionRefusalStage::CheckpointSelection;
    storage::IntentSelectionFailure intent_selection_failure=storage::IntentSelectionFailure::None;
    if (!checkpoint_state_impl(runtime_state_ && runtime_state_->selected_intent_reference(),
                               &checkpoint_failure,&intent_selection_failure))
        return ProcessResult{event->key,AckClass::Rejected,false,{},
            checkpoint_failure,intent_selection_failure};
    return ProcessResult{event->key, AckClass::Durable, committed == CommitResult::Stored, signals};
}

bool HubRuntime::cloud_event_enrollment_generation(const DomainEvent& event,
                                                   std::uint32_t& generation) const {
    generation = 0;
    if (!runtime_state_ || !runtime_state_->healthy() || !durable_admission_open())
        return false;
    std::uint64_t ordinal = 0;
    std::optional<std::uint16_t> minute;
    bool found = false, payload_matches = false;
    storage::IdentityOwnerEvidence owner;
    if (!runtime_state_->lookup_identity(event, ordinal, minute, found,
            payload_matches, &owner) || !found || !payload_matches ||
        ordinal == 0 || !owner.authenticated()) return false;
    generation = owner.enrollment_generation;
    return generation != 0;
}

// @requirements F04, F05, F06, F07, F08, F09, F10, E03, E06, AI05, NFR-01
// Evaluate absence only with explicit clock and coverage state; full prompt/grace orchestration is
// still G06.
IncidentDecision HubRuntime::deadline(EpochSeconds now, bool clock_trusted,
        const CloudAuthorityBinding* decision_authority) {
    GS_TRACE(gs::log::Category::Hub, "H00", "deadline.enter", "-");
    if (activity_authority_binding_ &&
        (decision_authority == nullptr ||
         !(*decision_authority == *activity_authority_binding_))) {
        clock_trusted = false;
        decision_authority = nullptr;
    }
    auto candidate = routine_;
    const auto& window = routine_.config();
    candidate.set_coverage(coverage_.covers_interval(window.start_at, window.end_at)
        ? CoverageState::Covered : CoverageState::Unknown);
    auto decision = candidate.deadline(now, clock_trusted);
    if (decision.create) {
        const std::vector<RuleSignalDecision> publication{{
            RuleSignalKind::MissingMorningActivity, RuleTone::Concern,
            decision.stable_key, decision.reason, 0, true, false}};
        bool capacity_exhausted = false;
        if (!append_rule_decisions(publication, now, {}, decision_authority,
                                   &capacity_exhausted)) {
            decision.create = false;
            if (capacity_exhausted) {
                // No new decision was admitted. Keep its evaluation state
                // unchanged so the owner can retry after durable publication.
                decision.reason = "rule_publication_backpressure";
                return decision;
            }
            checkpoint_fault_ = true;
            return decision;
        }
    }
    routine_ = std::move(candidate);
    if (!checkpoint_state()) decision.create=false;
    return decision;
}

void HubRuntime::configure_activity_rules(const ActivityRuleConfig& config) {
    // This legacy setter is only for an unbound bootstrap. Once a Home policy
    // is authenticated, clearing its owner or resetting rule state here would
    // bypass the shared daily reset budget and durable episode identity.
    if (applied_morning_schedule_ || activity_authority_binding_) return;
    if (activity_rules_configured_ && !same_morning_policy(activity_config_, config))
        reset_morning_progress(activity_state_);
    activity_config_=config;
    activity_rules_configured_ = true;
    activity_config_version_ = 0;
    if(journal_replayed_) (void)checkpoint_state();
}
bool HubRuntime::configure_home_activity(const ActivityRuleConfig& config, HomeMode mode) {
    if (applied_morning_schedule_) return false;
    if (checkpoint_fault_ || activity_authority_binding_ || static_cast<std::uint8_t>(mode) >
            static_cast<std::uint8_t>(HomeMode::Privacy)) return false;
    // This legacy entry point has no trusted Home day. It may initialize the
    // policy and apply immediate mode controls, but a later semantic policy
    // change must use apply_daily_home_policy's shared reset budget.
    if (activity_rules_configured_ && !same_activity_config(activity_config_, config))
        return false;
    activity_config_ = config;
    activity_rules_configured_ = true;
    activity_config_version_ = 0;
    routine_.set_mode(mode);
    return !journal_replayed_ || checkpoint_state();
}
bool HubRuntime::configure_home_activity(const ActivityRuleConfig& config, HomeMode mode,
        const CloudAuthorityBinding& authority) {
    if (applied_morning_schedule_) return false;
    if (checkpoint_fault_ || static_cast<std::uint8_t>(mode) >
            static_cast<std::uint8_t>(HomeMode::Privacy) || authority.home_id.empty() ||
        authority.hub_device_id.empty() || authority.ownership_epoch == 0) return false;
    const bool authority_changed = !activity_authority_binding_ ||
        !(*activity_authority_binding_ == authority);
    if (!authority_changed && activity_rules_configured_ &&
        !same_activity_config(activity_config_, config)) return false;
    if (authority_changed) {
        const bool independent=activity_state_.independent_doors;
        activity_state_ = ActivityRuleState{};
        activity_state_.independent_doors=independent;
    }
    else if (activity_rules_configured_ && !same_morning_policy(activity_config_, config))
        reset_morning_progress(activity_state_);
    activity_authority_binding_ = authority;
    activity_config_ = config;
    activity_rules_configured_ = true;
    activity_config_version_ = 0;
    routine_.set_mode(mode);
    return !journal_replayed_ || checkpoint_state();
}
bool HubRuntime::configure_home_activity(const ActivityRuleConfig& config,
        HomeMode mode, const CloudAuthorityBinding& authority,
        std::uint32_t version) {
    if (applied_morning_schedule_) return false;
    if (version == 0 || checkpoint_fault_ ||
        static_cast<std::uint8_t>(mode) > static_cast<std::uint8_t>(HomeMode::Privacy) ||
        authority.home_id.empty() || authority.hub_device_id.empty() ||
        authority.ownership_epoch == 0) return false;
    if (version < activity_config_version_) return false;
    if (version == activity_config_version_ && activity_config_version_ != 0)
        return home_activity_configuration_matches(config, mode, authority, version);
    const bool authority_changed = !activity_authority_binding_ ||
        !(*activity_authority_binding_ == authority);
    if (!authority_changed && activity_rules_configured_ &&
        !same_activity_config(activity_config_, config)) return false;
    if (authority_changed) {
        const bool independent=activity_state_.independent_doors;
        activity_state_ = ActivityRuleState{};
        activity_state_.independent_doors=independent;
    }
    else if (activity_rules_configured_ && !same_morning_policy(activity_config_, config))
        reset_morning_progress(activity_state_);
    activity_authority_binding_ = authority;
    activity_config_ = config;
    activity_rules_configured_ = true;
    activity_config_version_ = version;
    activity_timezone_.clear();
    routine_.set_mode(mode);
    return !journal_replayed_ || checkpoint_state();
}
bool HubRuntime::configure_home_activity(const ActivityRuleConfig& config,
        HomeMode mode, const CloudAuthorityBinding& authority,
        std::uint32_t version, const std::string& timezone) {
    if (applied_morning_schedule_) return false;
    if (version == 0 || checkpoint_fault_ || timezone.empty() || timezone.size() > 64 ||
        !std::all_of(timezone.begin(), timezone.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                   (ch >= '0' && ch <= '9') || ch == '/' || ch == '_' ||
                   ch == '-' || ch == '+';
        }) || static_cast<std::uint8_t>(mode) >
            static_cast<std::uint8_t>(HomeMode::Privacy) || authority.home_id.empty() ||
        authority.hub_device_id.empty() || authority.ownership_epoch == 0) return false;
    if (version < activity_config_version_) return false;
    if (version == activity_config_version_ && activity_config_version_ != 0)
        return home_activity_configuration_matches(config, mode, authority, version, timezone);
    const bool authority_changed = !activity_authority_binding_ ||
        !(*activity_authority_binding_ == authority);
    if (!authority_changed && activity_rules_configured_ &&
        !same_activity_config(activity_config_, config)) return false;
    // A timezone-only revision changes future local-time evaluation. It does
    // not create new source evidence or rearm an already selected episode.
    if (authority_changed || (activity_rules_configured_ &&
            !same_morning_policy(activity_config_, config)))
        reset_morning_progress(activity_state_);
    activity_authority_binding_ = authority;
    activity_config_ = config;
    activity_rules_configured_ = true;
    activity_config_version_ = version;
    activity_timezone_ = timezone;
    routine_.set_mode(mode);
    return !journal_replayed_ || checkpoint_state();
}
bool HubRuntime::apply_daily_home_policy(const HomeConfig& desired,
        const CloudAuthorityBinding& authority, EpochSeconds trusted_utc) {
    ConfigService validator;
    const auto& schedule = desired.morning;
    const auto trusted_local_day = local_day_at(trusted_utc,
        activity_timezone_.empty() ? desired.timezone : activity_timezone_);
    if (checkpoint_fault_ || !trusted_local_day || !desired.version ||
        desired.home_id != authority.home_id || authority.home_id.empty() ||
        authority.home_id.size() > 64 || authority.hub_device_id.empty() ||
        authority.hub_device_id.size() > 64 || !authority.ownership_epoch ||
        (desired.timezone != "Etc/UTC" && desired.timezone != "Asia/Kolkata") ||
        static_cast<unsigned>(desired.mode) > static_cast<unsigned>(HomeMode::Privacy) ||
        !schedule.window_id.empty() || schedule.start_at < 0 ||
        schedule.end_at < 0 || schedule.end_at >= 86400 ||
        schedule.grace_end_at < 0 || schedule.grace_end_at > 172800 ||
        schedule.qualifying_locations.size() > 64 ||
        !validator.apply(desired).applied ||
        (activity_authority_binding_ && !(*activity_authority_binding_ == authority)) ||
        desired.version < activity_config_version_) return false;
    for (const auto& location : schedule.qualifying_locations)
        if (location.empty() || location.size() > 64) return false;
    const auto same_schedule = [&] {
        if (!applied_morning_schedule_) return false;
        const auto& old = *applied_morning_schedule_;
        return old.enabled == schedule.enabled && old.start_at == schedule.start_at &&
            old.end_at == schedule.end_at && old.grace_end_at == schedule.grace_end_at &&
            old.qualifying_locations == schedule.qualifying_locations;
    };
    const bool same_rules = same_activity_config(activity_config_, desired.activity_rules);
    const bool reset = !same_rules || !same_schedule() || activity_timezone_ != desired.timezone;
    if (trusted_local_day < policy_day_floor_) return false;
    if (applied_morning_schedule_ && desired.version == activity_config_version_)
        return !reset && routine_.state().mode == desired.mode;
    if (!applied_morning_schedule_ && desired.version == activity_config_version_ &&
        (!same_rules || activity_timezone_ != desired.timezone)) return false;
    if (reset && applied_morning_schedule_ &&
        (policy_reset_day_ == trusted_local_day || trusted_utc < policy_reset_next_utc_ ||
         local_day_at(trusted_utc, desired.timezone) != trusted_local_day)) {
        // Immediate resident controls remain effective while monitoring policy
        // stays selected at the prior version. No acknowledgement of the new
        // version is permitted on this path.
        if (desired.mode == HomeMode::Privacy || desired.mode == HomeMode::Away ||
            desired.mode == HomeMode::Paused) {
            routine_.set_mode(desired.mode);
            if (journal_replayed_) (void)checkpoint_state();
        }
        return false;
    }
    if (activity_rules_configured_ && !same_morning_policy(activity_config_, desired.activity_rules))
        reset_morning_progress(activity_state_);
    activity_authority_binding_ = authority;
    activity_config_ = desired.activity_rules;
    activity_rules_configured_ = true;
    activity_config_version_ = desired.version;
    if (reset) {
        policy_reset_day_ = trusted_local_day;
        policy_reset_next_utc_ = std::max(next_local_midnight(trusted_local_day,
            activity_timezone_.empty() ? desired.timezone : activity_timezone_),
            next_local_midnight(trusted_local_day, desired.timezone));
    }
    activity_timezone_ = desired.timezone;
    applied_morning_schedule_ = schedule;
    policy_day_floor_ = trusted_local_day;
    routine_.set_mode(desired.mode);
    return !journal_replayed_ || checkpoint_state();
}
bool HubRuntime::has_home_activity_configuration(
        const CloudAuthorityBinding& authority) const {
    return activity_rules_configured_ && activity_authority_binding_ &&
        *activity_authority_binding_ == authority;
}
bool HubRuntime::home_activity_configuration_matches(
        const ActivityRuleConfig& config, HomeMode mode,
        const CloudAuthorityBinding& authority, std::uint32_t version) const {
    return version > 0 && activity_config_version_ == version &&
        activity_rules_configured_ && activity_authority_binding_ &&
        *activity_authority_binding_ == authority && routine_.state().mode == mode &&
        same_activity_config(activity_config_, config);
}
bool HubRuntime::home_activity_configuration_matches(
        const ActivityRuleConfig& config, HomeMode mode,
        const CloudAuthorityBinding& authority, std::uint32_t version,
        const std::string& timezone) const {
    return !timezone.empty() && activity_timezone_ == timezone &&
        home_activity_configuration_matches(config, mode, authority, version);
}
void HubRuntime::set_mode(HomeMode mode) {
    routine_.set_mode(mode); if(journal_replayed_) (void)checkpoint_state();
}
void HubRuntime::start_activity_monitor(EpochSeconds at) {
    RulesCore::start_activity_monitor(activity_state_,at);
    if(journal_replayed_) (void)checkpoint_state();
}
std::vector<RuleSignalDecision> HubRuntime::activity_timers(EpochSeconds now,
        std::uint16_t local_minute, bool clock_trusted,
        const CloudAuthorityBinding* decision_authority) {
    if(checkpoint_fault_ || (activity_state_.independent_doors && !decision_authority)) return {};
    if (activity_authority_binding_ &&
        (decision_authority == nullptr ||
         !(*decision_authority == *activity_authority_binding_))) return {};
    const RuleEvaluationContext context{routine_.state().mode,coverage_.current(now),clock_trusted};
    auto candidate = activity_state_;
    auto signals = RulesCore::evaluate_activity_timers(candidate, activity_config_,
        now, local_minute, context, coverage_.continuous_since(now));
    bool capacity_exhausted = false;
    if (!append_rule_decisions(signals, now, {}, decision_authority,
                               &capacity_exhausted)) {
        if (capacity_exhausted) {
            GS_ERROR(gs::log::Category::Hub, "H00", "rule.timer.deferred",
                     "rule_publication_backpressure");
            return {};
        }
        checkpoint_fault_ = true;
        return {};
    }
    activity_state_ = std::move(candidate);
    if(!checkpoint_state()) return {};
    return signals;
}

bool HubRuntime::append_rule_decisions(const std::vector<RuleSignalDecision>& signals,
        EpochSeconds decided_at, const std::string& source_event_key,
        const CloudAuthorityBinding* authority, bool* capacity_exhausted, std::uint64_t* intent_workspace,
        std::uint64_t* protected_intent_consumed,
        const std::vector<HubRuleDecisionIntent>* preflighted_intents,
        storage::IntentAdmissionFailure* intent_admission_failure) {
    if (capacity_exhausted) *capacity_exhausted = false;
    if (intent_workspace) *intent_workspace = 0;
    if (protected_intent_consumed) *protected_intent_consumed = 0;
    if (intent_admission_failure) *intent_admission_failure=storage::IntentAdmissionFailure::None;
    if (signals.empty()) return preflighted_intents == nullptr || preflighted_intents->empty();
    // Without a current authenticated publication binding, the reducer may
    // still update its checkpoint, but no cloud intent is created. The target
    // composition supplies a binding only after trusted time and authority
    // verification; an unbound decision must never acquire a later Home.
    if (authority == nullptr)
        return preflighted_intents == nullptr || preflighted_intents->empty();
    if (authority->home_id.empty() || authority->hub_device_id.empty() ||
        authority->ownership_epoch == 0) return false;
    if (decided_at <= 0 ||
        signals.size() > RulesCore::maximum_decisions_per_call ||
        pending_rule_decisions_.size() > 32)
        return false;
    // Stage one bounded evaluation batch. A failed multi-rule evaluation
    // must leave the prior complete queue intact.
    std::vector<HubRuleDecisionIntent> additions;
    const bool streamed = runtime_state_ && runtime_state_->selected_intent_reference();
    additions.reserve(signals.size());
    for (const auto& decision : signals) {
        if (!decision.create) continue;
        HubRuleDecisionIntent intent;
        intent.decision = decision;
        intent.decided_at = decided_at;
        // Event reducer outputs are tied to the event that drove this exact
        // transition. Timer decisions retain a source only when their stable
        // key names a source EventKey; a monitor-time anchor is not an event.
        intent.source_event_key = source_event_key;
        if (source_event_key.empty() && decision.kind == RuleSignalKind::DoorLeftOpen) {
            constexpr char prefix[] = "door-left-open:";
            if (decision.stable_key.compare(0, sizeof(prefix) - 1, prefix) == 0)
                intent.source_event_key = decision.stable_key.substr(sizeof(prefix) - 1);
        } else if (source_event_key.empty() && decision.kind == RuleSignalKind::DaytimeInactivity) {
            constexpr char prefix[] = "daytime-inactivity:";
            if (decision.stable_key.compare(0, sizeof(prefix) - 1, prefix) == 0) {
                const auto anchor = decision.stable_key.substr(sizeof(prefix) - 1);
                constexpr char monitor_prefix[] = "monitor:";
                if (anchor.compare(0, sizeof(monitor_prefix) - 1, monitor_prefix) != 0)
                    intent.source_event_key = anchor;
            }
        } else if (source_event_key.empty() && decision.kind == RuleSignalKind::PostDoorInactivity &&
                   activity_state_.independent_doors) {
            constexpr char prefix[] = "post-door-inactivity:";
            if (decision.stable_key.compare(0,sizeof(prefix)-1,prefix)==0)
                intent.source_event_key=decision.stable_key.substr(sizeof(prefix)-1);
        } else if (source_event_key.empty() &&
                   decision.kind == RuleSignalKind::PostDoorInactivity &&
                   !activity_state_.last_activity_event_id.empty()) {
            // RulesCore updates this anchor only for a qualifying accepted
            // activity event. When a door-close timer fires, it is therefore
            // the exact close EventKey; monitor-only timers remain unbound.
            intent.source_event_key = activity_state_.last_activity_event_id;
        }
        // Timer anchors keep their original authenticated Home/epoch even
        // when the source body will eventually be eligible for retirement.
        if (activity_state_.independent_doors && source_event_key.empty() &&
            !intent.source_event_key.empty()) {
            storage::SemanticInputProof source;
            if (!runtime_state_ || !runtime_state_->semantic_input_proof(intent.source_event_key,source) ||
                source.authority.home_id!=authority->home_id ||
                source.authority.hub_device_id!=authority->hub_device_id ||
                source.authority.ownership_epoch!=authority->ownership_epoch) return false;
        }
        intent.origin_home_id = authority->home_id;
        intent.origin_hub_device_id = authority->hub_device_id;
        intent.origin_ownership_epoch = authority->ownership_epoch;
        HubRuleDecisionRequest request{intent.decision, intent.decided_at,
                                       intent.source_event_key};
        const auto id = intent.decision_id();
        const auto body = request.json_body();
        if (id.empty() || body.empty()) return false;
        const auto matching_id = [&](const HubRuleDecisionIntent& prior) {
            return prior.decision_id() == id;
        };
        const auto existing = std::find_if(pending_rule_decisions_.begin(),
                                           pending_rule_decisions_.end(), matching_id);
        const auto staged = std::find_if(additions.begin(), additions.end(), matching_id);
        const HubRuleDecisionIntent* duplicate = existing != pending_rule_decisions_.end()
            ? &*existing : (staged != additions.end() ? &*staged : nullptr);
        if (duplicate) {
            HubRuleDecisionRequest prior{duplicate->decision, duplicate->decided_at,
                                         duplicate->source_event_key};
            if (prior.json_body() != body || !(duplicate->origin_binding() == intent.origin_binding()))
                return false;
            continue;
        }
        if (streamed) {
            bool found=false, exact=false, completed=false;
            if (!runtime_state_->match_rule_intent(intent,found,exact,completed)) return false;
            if (found) {
                if (!exact) return false;
                continue;
            }
        }
        if (!streamed && pending_rule_decisions_.size() + additions.size() >= 32) {
            if (capacity_exhausted) *capacity_exhausted = true;
            return false;
        }
        additions.push_back(std::move(intent));
    }
    if (streamed) {
        if (preflighted_intents) {
            if (additions.size() != preflighted_intents->size()) return false;
            for (std::size_t n=0;n<additions.size();++n) {
                const HubRuleDecisionRequest actual{additions[n].decision,additions[n].decided_at,
                                                    additions[n].source_event_key};
                const HubRuleDecisionRequest expected{(*preflighted_intents)[n].decision,
                    (*preflighted_intents)[n].decided_at,(*preflighted_intents)[n].source_event_key};
                if (additions[n].decision_id() != (*preflighted_intents)[n].decision_id() ||
                    actual.json_body() != expected.json_body() ||
                    !(additions[n].origin_binding() == (*preflighted_intents)[n].origin_binding()))
                    return false;
            }
        } else {
            std::uint64_t workspace=0,protected_consumed=0;
            if (!runtime_state_->rule_intent_admission_workspace(additions,workspace,protected_consumed,
                    nullptr,intent_admission_failure)) {
                if (capacity_exhausted) *capacity_exhausted=true;
                return false;
            }
            if (intent_workspace) *intent_workspace=workspace;
            if (protected_intent_consumed) *protected_intent_consumed=protected_consumed;
        }
    } else if (preflighted_intents && !preflighted_intents->empty()) {
        return false;
    }
    for (auto& intent : additions) pending_rule_decisions_.push_back(std::move(intent));
    return true;
}

std::vector<HubRuleDecisionIntent> HubRuntime::pending_hub_rule_decisions(
        std::size_t limit) const {
    if (runtime_state_ && runtime_state_->selected_intent_reference()) {
        std::vector<HubRuleDecisionIntent> result;
        if (!runtime_state_->pending_rule_intents(limit,result)) return {};
        return result;
    }
    limit = std::min<std::size_t>(limit, 32);
    const auto count = std::min(limit, pending_rule_decisions_.size());
    return {pending_rule_decisions_.begin(),
            pending_rule_decisions_.begin() + static_cast<std::ptrdiff_t>(count)};
}

bool HubRuntime::rule_decision_source_committed(
        const std::string& canonical_event_key) const {
    if (canonical_event_key.empty()) return true;
    EventKey key;
    return parse_identity_event_key(canonical_event_key, key) &&
        journal_.cloud_completed(key);
}

bool HubRuntime::has_pending_hub_rule_decision_for_source(
        const std::string& canonical_event_key) const {
    if (canonical_event_key.empty()) return false;
    if (runtime_state_ && runtime_state_->selected_intent_reference()) {
        bool pending=false;
        // A damaged or unavailable selected intent state must fail closed for
        // body retirement; it cannot authorize deletion of source evidence.
        return !runtime_state_->has_pending_rule_intent_source(canonical_event_key,pending) || pending;
    }
    return std::any_of(pending_rule_decisions_.begin(),pending_rule_decisions_.end(),
        [&](const HubRuleDecisionIntent& intent) {
            return intent.source_event_key==canonical_event_key;
        });
}

bool HubRuntime::acknowledge_hub_rule_decision(const HubRuleDecisionReceipt& receipt) {
    if (checkpoint_fault_ || receipt.decision_id.empty() || receipt.home_id.empty() ||
        receipt.hub_device_id.empty() || receipt.ownership_epoch == 0) return false;
    if (runtime_state_ && runtime_state_->selected_intent_reference()) {
        security::Bytes bytes;
        if (!HubCheckpointCodec::encode(*this,bytes)) return false;
        return runtime_state_->complete_rule_intent(bytes,applied_boundary_,receipt);
    }
    const auto found = std::find_if(pending_rule_decisions_.begin(),
        pending_rule_decisions_.end(), [&](const HubRuleDecisionIntent& intent) {
            return intent.decision_id() == receipt.decision_id && intent.origin_bound() &&
                intent.origin_home_id == receipt.home_id &&
                intent.origin_hub_device_id == receipt.hub_device_id &&
                intent.origin_ownership_epoch == receipt.ownership_epoch;
        });
    if (found == pending_rule_decisions_.end()) return false;
    pending_rule_decisions_.erase(found);
    if (!checkpoint_state()) {
        // The previous checkpoint remains authoritative. Reopen this process
        // only through recovery, which will retry the same idempotent id.
        return false;
    }
    return true;
}

#ifndef ESP_PLATFORM
bool HubRuntime::host_semantic_local_completion_proof(
        const HubRuleDecisionIntent& selected_intent,
        storage::HostSemanticLocalCompletionProof& proof) const {
    proof={};
    return !checkpoint_fault_ && runtime_state_ != nullptr &&
        runtime_state_->host_semantic_local_completion_proof(
            selected_intent,applied_boundary_,proof);
}
#endif

storage::ReclaimResult HubRuntime::compact_semantic_input_bodies(storage::DurableEventOutbox& outbox,
        const CloudAuthorityBinding& authority, storage::BodyCompactionStats& stats,
        std::uint32_t safety_reserve_bytes) {
    using namespace storage;
    stats={};
    if (!runtime_state_ || !durable_admission_open() || !journal_replayed_ ||
        !runtime_state_->semantic_selection_active() || !activity_state_.independent_doors ||
        !replay_fence_ready_ || replay_snapshot_.legacy_binding_domain ||
        (activity_authority_binding_ && !(*activity_authority_binding_==authority)))
        return ReclaimResult::InvalidAuthorization;
    struct Context {
        HubRuntime* runtime;
        DurableEventOutbox* outbox;
        std::uint32_t epoch;
        durable::RetirementSnapshotReference reference;
    } context{this,&outbox,replay_epoch_,replay_reference_};
    RetirementAuthorization auth;
    auth.checkpoint_boundary=applied_boundary_;
    auth.authenticated_report_generation=context.reference.generation;
    auth.authenticated_report_digest=context.reference.digest;
    auth.post_sync_retention_satisfied=true; // Explicit local-completion candidate only.
    auth.context=&context;
    auth.authority_current=[](void* opaque) {
        auto& c=*static_cast<Context*>(opaque);
        return c.runtime->durable_admission_open() && c.runtime->replay_fence_ready_ &&
            c.runtime->replay_epoch_==c.epoch && c.runtime->replay_reference_.generation==c.reference.generation &&
            c.runtime->replay_reference_.digest==c.reference.digest &&
            c.outbox->replay_fence_matches(c.epoch,c.reference);
    };
    auth.node_retired=[](void* opaque,std::uint64_t ordinal,const std::string& key,const security::Bytes& payload) {
        auto& c=*static_cast<Context*>(opaque);
        DomainEvent event;
        if (!HubJournal::decode_event_payload(payload,event) || event.key.str()!=key) return false;
        std::uint64_t observed=0;
        std::optional<std::uint16_t> minute;
        bool found=false,matches=false;
        IdentityOwnerEvidence owner;
        const auto& snapshot=c.runtime->replay_snapshot_;
        return c.runtime->runtime_state_->lookup_identity(event,observed,minute,found,matches,&owner) &&
            found && matches && observed==ordinal && owner.authenticated() &&
            snapshot.nodes[owner.enrollment_slot].binding_digest==owner.binding_digest &&
            durable::retirement_proves_node_durable_retirement(snapshot,owner.enrollment_slot,
                owner.enrollment_generation,event.key.session_id,event.key.sequence);
    };
    return runtime_state_->compact_semantic_input_bodies(outbox,auth,authority,stats,safety_reserve_bytes);
}

bool HubRuntime::enable_rule_intent_stream(storage::IntentStreamLimits limits, bool semantic_candidate) {
    if (!runtime_state_ || !journal_replayed_ || checkpoint_fault_ ||
        runtime_state_->selected_intent_reference()) return false;
    security::Bytes bytes;
    auto pending=std::move(pending_rule_decisions_);
    pending_rule_decisions_.clear();
    activity_state_.independent_doors=semantic_candidate;
    const bool encoded=HubCheckpointCodec::encode(*this,bytes);
    pending_rule_decisions_=std::move(pending);
    if (!encoded || !runtime_state_->enable_rule_intent_stream(bytes,applied_boundary_,
            pending_rule_decisions_,limits,semantic_candidate)) {
        activity_state_.independent_doors=false;
        return false;
    }
    pending_rule_decisions_.clear();
    return true;
}

}  // namespace gs::hub
