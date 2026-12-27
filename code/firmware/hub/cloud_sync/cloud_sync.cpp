// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module H08 Hub cloud link
// @requirements F12, E02, E03, E04, E07, E10, NFR-03
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// CloudSync asks the journal for outstanding events, orders important events and applies backoff.
// Transport-level PUBACK does not complete an event. The backend acknowledgement must mean its
// transaction has committed the event and its required effects.

#include "cloud_sync/cloud_sync.hpp"
#include "gs/logging.hpp"
#include "../runtime/hub_runtime.hpp"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <limits>
#include <sstream>

#if defined(ESP_PLATFORM)
static_assert(sizeof(gs::hub::CloudEventDiagnostic) <= 256U,
              "bounded CloudSync EventKey diagnostic record exceeds target size budget");
static_assert(sizeof(gs::hub::CloudEventDiagnostic::Key) <= 160U,
              "fixed diagnostic EventKey exceeds target size budget");
static_assert(sizeof(gs::hub::CloudWorkerSideChannelResult) <= 64U,
              "NodeHealth/rule side-channel result must remain compact");
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
static_assert(sizeof(gs::hub::CloudWorkerResult) <= 1536U,
              "Engineering CloudSync result exceeds target stack size budget");
#else
static_assert(sizeof(gs::hub::CloudWorkerResult) <= 128U,
              "Release worker result must exclude verbose records");
static_assert(sizeof(gs::hub::CloudSelectionDiagnostics) <= 64U,
              "Release selector must exclude verbose records");
#endif
#endif

namespace {
std::string json_string(const std::string& value) {
    constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) {
            out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        } else out += static_cast<char>(c);
    }
    return out + '"';
}

const char* kind_name(gs::EventKind kind) {
    switch (kind) {
        case gs::EventKind::Motion: return "MOTION";
        case gs::EventKind::DoorOpen: return "DOOR_OPEN";
        case gs::EventKind::DoorClosed: return "DOOR_CLOSED";
        case gs::EventKind::OkPressed: return "OK_PRESSED";
        case gs::EventKind::CallFamily: return "CALL_FAMILY";
        case gs::EventKind::Heartbeat: return "HEARTBEAT";
        case gs::EventKind::PrivacyOn: return "PRIVACY_ON";
        case gs::EventKind::PrivacyOff: return "PRIVACY_OFF";
        case gs::EventKind::Gap: return "GAP";
        case gs::EventKind::MotionSummary: return "MOTION_SUMMARY";
    }
    return nullptr;
}

gs::Milliseconds backoff(std::size_t failures) {
    const gs::Milliseconds delays[] = {1000, 5000, 30000, 120000, 300000};
    return delays[std::min(failures, static_cast<std::size_t>(4))];
}

gs::Milliseconds deadline_after(gs::Milliseconds now, gs::Milliseconds delay) {
    return now > std::numeric_limits<gs::Milliseconds>::max() - delay
        ? std::numeric_limits<gs::Milliseconds>::max() : now + delay;
}

bool batch_before(const gs::DomainEvent& left, const gs::DomainEvent& right) {
    const bool left_urgent = left.kind == gs::EventKind::CallFamily;
    const bool right_urgent = right.kind == gs::EventKind::CallFamily;
    if (left_urgent != right_urgent) return left_urgent;
    return left.occurred_at < right.occurred_at;
}

#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
bool diagnostic_key_within_bounds(const gs::EventKey& key) {
    // Hub enrollment and event identity contracts cap both identifiers at 64
    // bytes. Avoid diagnostic string allocations for malformed/oversized keys.
    const auto safe = [](const std::string& id) {
        return id.size() <= gs::hub::CloudEventDiagnostic::Key::kIdentifierCapacity &&
            std::all_of(id.begin(), id.end(), [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                    (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == ':';
            });
    };
    return safe(key.source_id) && safe(key.physical_device_id);
}
#endif
}  // namespace

namespace gs::hub {

HubRuleDecisionReply CloudBackendTransport::submit_hub_rule_decision(
    const CloudAuthorityBinding&, const HubRuleDecisionRequest&) {
    return {};
}
#ifndef ESP_PLATFORM
HubRuleDecisionReply CloudBackendTransport::submit_host_semantic_hub_rule_decision(
        const CloudAuthorityBinding&, const HostSemanticHubRuleDecisionRequest&) {
    return {};
}
#endif

std::string HubRuleDecisionRequest::decision_id() const {
    if (decision.resolves_prior)
        return decision.stable_key + ":clear";
    return decision.stable_key;
}

std::string HubRuleDecisionIntent::decision_id() const {
    return HubRuleDecisionRequest{decision, decided_at, source_event_key}.decision_id();
}

CloudAuthorityBinding HubRuleDecisionIntent::origin_binding() const {
    return {origin_home_id, origin_hub_device_id, origin_ownership_epoch};
}

std::string HubRuleDecisionRequest::json_body() const {
    const char* kind = nullptr;
    switch (decision.kind) {
        case RuleSignalKind::UnexpectedDoorOpen: kind = "UNEXPECTED_DOOR_OPEN"; break;
        case RuleSignalKind::DoorLeftOpen: kind = "DOOR_LEFT_OPEN"; break;
        case RuleSignalKind::DoorClosedAfterLongOpen:
            kind = "DOOR_CLOSED_AFTER_LONG_OPEN"; break;
        case RuleSignalKind::DaytimeInactivity: kind = "DAYTIME_INACTIVITY"; break;
        case RuleSignalKind::MorningRoutineCompleted: kind = "MORNING_ROUTINE_COMPLETED"; break;
        case RuleSignalKind::UnusualNightBathroomActivity:
            kind = "UNUSUAL_NIGHT_BATHROOM_ACTIVITY"; break;
        case RuleSignalKind::UnusualNightCommonActivity:
            kind = "UNUSUAL_NIGHT_COMMON_ACTIVITY"; break;
        case RuleSignalKind::PostDoorInactivity: kind = "POST_DOOR_INACTIVITY"; break;
        case RuleSignalKind::MissingMorningActivity: kind = "MISSING_MORNING_ACTIVITY"; break;
    }
    if (!kind || !decision.create || decision.stable_key.empty() ||
        decision_id().size() > 256 || decision.reason.empty() ||
        decision.reason.size() > 96 || decided_at <= 0 ||
        decision.duration_seconds < 0 || decision.duration_seconds > 7 * 86400)
        return {};
    if (decision.resolves_prior !=
        (decision.kind == RuleSignalKind::DoorClosedAfterLongOpen)) return {};
    for (unsigned char c : decision.stable_key)
        if (c < 0x21 || c > 0x7e) return {};
    for (unsigned char c : decision.reason)
        if (c < 0x20 || c > 0x7e) return {};
    if (source_event_key.size() > 256) return {};
    std::ostringstream out;
    out << "{\"decision_version\":1,\"decision_id\":"
        << json_string(decision_id()) << ",\"kind\":" << json_string(kind)
        << ",\"tone\":\"" << (decision.tone == RuleTone::Concern ? "CONCERN" : "EXPECTED")
        << "\",\"reason\":" << json_string(decision.reason)
        << ",\"decided_at\":" << decided_at
        << ",\"duration_seconds\":" << decision.duration_seconds
        << ",\"source_event_key\":"
        << (source_event_key.empty() ? "null" : json_string(source_event_key))
        << ",\"resolves_prior_id\":"
        << (decision.resolves_prior ? json_string(decision.stable_key) : "null") << '}';
    return out.str();
}

bool NodeHealthPublication::valid() const {
    constexpr auto max_integer = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const auto safe_id = [](const std::string& value, std::size_t max) {
        if (value.empty() || value.size() > max) return false;
        for (unsigned char c : value)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == ':')) return false;
        return true;
    };
    if (!safe_id(physical_node_id, 64) || !safe_id(logical_node_id, 64) ||
        node_enrollment_generation == 0 || session_id == 0 || session_id > max_integer ||
        boot_generation == 0 || boot_generation > max_integer || source_revision == 0 ||
        source_revision > max_integer || time_readiness != HubTimeReadiness::Trusted ||
        (contact_kind != NodeHealthContactKind::NodeHealth &&
         contact_kind != NodeHealthContactKind::AuthenticatedEvent) ||
        hub_received_at <= 0 || hub_snapshot_at < hub_received_at ||
        heartbeat_seconds == 0 || heartbeat_seconds > 3600 ||
        profile_id.empty()) return false;
    if (profile_id == "configured") return heartbeat_seconds == 300 && offline_seconds == 910;
    if (profile_id == "legacy_60") return heartbeat_seconds == 60 && offline_seconds == 190;
    if (profile_id == "legacy_120") return heartbeat_seconds == 120 && offline_seconds == 310;
    return false;
}

bool CloudRuntimeAuthoritySource::current_binding(CloudAuthorityBinding& binding) {
    CloudAuthorityBinding candidate;
    if (!provider_.current_binding(candidate) || candidate.home_id.empty() ||
        candidate.home_id.size() > 64 || candidate.hub_device_id.empty() ||
        candidate.hub_device_id.size() > 64 || candidate.ownership_epoch == 0) {
        clear_snapshot();
        return false;
    }
    binding = std::move(candidate);
    return true;
}

bool CloudRuntimeAuthoritySource::original_event_owned(
    const DomainEvent& event, const CloudAuthorityBinding& binding) {
    return provider_.original_event_owned(event, binding);
}

void CloudRuntimeAuthoritySource::clear_snapshot() {
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    snapshot_binding_.reset();
    snapshot_.clear();
}

bool CloudRuntimeAuthoritySource::refresh_node_health(
    const CloudAuthorityBinding& binding, const HubRuntime& runtime,
    Milliseconds now_ms) {
    CloudAuthorityBinding current;
    TrustedHubTimeSnapshot time;
    std::vector<CloudNodeEnrollment> nodes;
    if (!provider_.current_binding(current) || !(current == binding) ||
        !provider_.trusted_hub_time(now_ms, time) || !time.trusted ||
        now_ms <= 0 || time.monotonic_ms != now_ms || time.utc_now <= 0 ||
        time.boot_generation == 0 ||
        !provider_.active_nodes(binding, nodes) || nodes.size() > 10) {
        clear_snapshot();
        return false;
    }
    if (boot_generation_ != 0 && time.boot_generation < boot_generation_) {
        clear_snapshot();
        return false;
    }

    bool binding_changed = false;
    {
        std::lock_guard<std::mutex> lock(snapshot_mutex_);
        binding_changed = !snapshot_binding_ || !(*snapshot_binding_ == binding);
    }
    const bool new_boot = boot_generation_ != time.boot_generation;
    if (new_boot || binding_changed) {
        next_revision_.clear();
        round_robin_ = 0;
        last_trusted_utc_ = 0;
        boot_generation_ = time.boot_generation;
    }
    if (last_trusted_utc_ != 0 && time.utc_now < last_trusted_utc_) {
        clear_snapshot();
        return false;
    }
    last_trusted_utc_ = time.utc_now;
    const auto now_monotonic = static_cast<std::uint64_t>(now_ms);

    std::set<std::string> physical_ids;
    std::set<std::string> logical_ids;
    for (const auto& node : nodes) {
        if (node.physical_node_id.empty() || node.logical_node_id.empty() ||
            node.enrollment_generation == 0 || node.session_id == 0 ||
            !physical_ids.insert(node.physical_node_id).second ||
            !logical_ids.insert(node.logical_node_id).second) {
            clear_snapshot();
            return false;
        }
    }
    for (auto it = next_revision_.begin(); it != next_revision_.end();) {
        if (physical_ids.find(it->first) == physical_ids.end())
            it = next_revision_.erase(it);
        else
            ++it;
    }

    constexpr std::size_t kMaximumPublications = 4;
    const auto examined = nodes.size();
    std::vector<NodeHealthPublication> selected;
    selected.reserve(std::min(kMaximumPublications, nodes.size()));
    if (examined != 0) {
        const auto start = round_robin_ % examined;
        for (std::size_t offset = 0; offset < examined &&
             selected.size() < kMaximumPublications; ++offset) {
            const auto& node = nodes[(start + offset) % examined];
            const auto contact = runtime.cloud_contact(node.logical_node_id);
            if (!contact || contact->session_id != node.session_id ||
                contact->received_monotonic_ms == 0 || now_monotonic < contact->received_monotonic_ms ||
                contact->source_revision == 0) continue;
            const auto age_seconds = (now_monotonic - contact->received_monotonic_ms) / 1000U;
            if (age_seconds > static_cast<std::uint64_t>(time.utc_now)) continue;
            auto& revision = next_revision_[node.physical_node_id];
            constexpr auto max_revision = static_cast<std::uint64_t>(
                std::numeric_limits<std::int64_t>::max());
            if (revision >= max_revision) continue;
            ++revision;
            const auto received_at = time.utc_now - static_cast<EpochSeconds>(age_seconds);
            NodeHealthPublication publication{
                node.physical_node_id, node.logical_node_id,
                node.enrollment_generation, node.session_id,
                time.boot_generation, revision,
                contact->kind == CloudContactKind::NodeHealth
                    ? NodeHealthContactKind::NodeHealth
                    : NodeHealthContactKind::AuthenticatedEvent,
                node.profile_id, node.heartbeat_seconds, node.offline_seconds,
                received_at, time.utc_now, HubTimeReadiness::Trusted};
            if (publication.valid()) selected.push_back(std::move(publication));
        }
        round_robin_ = (start + std::min(kMaximumPublications, examined)) % examined;
    }
    if (!provider_.current_binding(current) || !(current == binding)) {
        clear_snapshot();
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(snapshot_mutex_);
        snapshot_binding_ = binding;
        snapshot_ = std::move(selected);
    }
    return true;
}

bool CloudRuntimeAuthoritySource::current_node_health(
    const CloudAuthorityBinding& binding, const HubRuntime& runtime,
    Milliseconds now_ms, std::vector<NodeHealthPublication>& out) {
    if (!refresh_node_health(binding, runtime, now_ms)) return false;
    return latest_node_health(binding, out);
}

bool CloudRuntimeAuthoritySource::latest_node_health(
    const CloudAuthorityBinding& binding, std::vector<NodeHealthPublication>& out) {
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    if (!snapshot_binding_ || !(*snapshot_binding_ == binding)) {
        out.clear();
        return false;
    }
    out = snapshot_;
    return true;
}

std::string NodeHealthPublication::json_body(const std::string& home_id) const {
    if (!valid() || home_id.empty() || home_id.size() > 64) return {};
    for (unsigned char c : home_id)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return {};
    std::ostringstream out;
    out << "{\"home_id\":" << json_string(home_id)
        << ",\"physical_node_id\":" << json_string(physical_node_id)
        << ",\"logical_node_id\":" << json_string(logical_node_id)
        << ",\"node_enrollment_generation\":" << node_enrollment_generation
        << ",\"session_id\":" << session_id
        << ",\"boot_generation\":" << boot_generation
        << ",\"source_revision\":" << source_revision
        << ",\"contact_kind\":" << json_string(contact_kind == NodeHealthContactKind::NodeHealth
                ? "NODE_HEALTH" : "AUTHENTICATED_EVENT")
        << ",\"profile_id\":" << json_string(profile_id)
        << ",\"heartbeat_seconds\":" << heartbeat_seconds
        << ",\"offline_seconds\":" << offline_seconds
        << ",\"hub_received_at\":" << hub_received_at
        << ",\"hub_snapshot_at\":" << hub_snapshot_at << '}';
    const auto body = out.str();
    return body.size() <= 4096 ? body : std::string{};
}

std::string BackendCommitRequest::json_body() const {
    const auto& key = event.key;
    const auto* kind = kind_name(event.kind);
    if (home_id.empty() || key.physical_device_id.empty() || key.physical_device_id.size() > 64 ||
        key.source_id.empty() || key.source_id.size() > 24 || event.location.size() > 64 ||
        key.session_id == 0 || key.session_id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        key.sequence == 0 || key.sequence > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        kind == nullptr ||
        (cloudsync_version != 1 && cloudsync_version != 2) ||
        (cloudsync_version == 2 && node_enrollment_generation == 0) ||
        (cloudsync_version == 1 && node_enrollment_generation != 0) ||
        (event.kind == EventKind::MotionSummary) != event.motion_aggregate.has_value()) return {};
    std::ostringstream out;
    out << "{";
    if (cloudsync_version == 2)
        out << "\"cloudsync_version\":2,\"node_enrollment_generation\":"
            << node_enrollment_generation << ",";
    out << "\"event_key\":{\"physical_device_id\":" << json_string(key.physical_device_id)
        << ",\"logical_node_id\":" << json_string(key.source_id)
        << ",\"origin_session_id\":" << key.session_id
        << ",\"event_sequence\":" << key.sequence
        << "},\"event_type\":" << json_string(kind)
        << ",\"occurred_at\":" << event.occurred_at
        << ",\"hub_received_at\":" << event.received_at
        << ",\"location\":" << json_string(event.location)
        << ",\"uncertainty_s\":" << event.uncertainty_s
        << ",\"is_test\":" << (event.is_test ? "true" : "false")
        << ",\"payload\":{\"sensor_type\":" << static_cast<int>(event.sensor_type)
        << ",\"battery_mv\":" << event.battery_mv
        << ",\"rssi_dbm\":" << event.rssi_dbm
        << ",\"monotonic_ms\":" << event.monotonic_ms;
    if (event.motion_aggregate) {
        const auto& aggregate = *event.motion_aggregate;
        if (!valid_motion_aggregate(aggregate)) return {};
        out << ",\"additional_count\":" << aggregate.additional_count
            << ",\"first_ms\":" << aggregate.first_ms
            << ",\"last_ms\":" << aggregate.last_ms;
    }
    out << "}}";
    return out.str();
}

CloudSync::CloudSync(HubJournal& journal) : journal_(journal) {
    GS_TRACE(gs::log::Category::Hub, "H08", "CloudSync.enter", "-");}

CloudSync::CloudSync(HubJournal& journal, HubRuntime& runtime)
    : journal_(journal), runtime_(&runtime) {
    GS_TRACE(gs::log::Category::Hub, "H08", "CloudSync.secure_provenance.enter", "-");
}

void CloudSync::set_connected(bool connected, Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Hub, "H08", "set_connected.enter", "-");
    if (connected && !connected_) {
        failures_ = 0;
        retry_after_ms_ = now_ms;
    }
    connected_ = connected;
}

std::vector<DomainEvent> CloudSync::next_batch(Milliseconds now_ms, std::size_t limit) {
    GS_TRACE(gs::log::Category::Hub, "H08", "next_batch.enter", "-");
    selection_diagnostics_ = {};
    if (journal_.storage_fault()) {
        selection_diagnostics_.reason = CloudSelectionReason::StorageFault;
        return {};
    }
    if (!connected_) {
        selection_diagnostics_.reason = CloudSelectionReason::Disconnected;
        return {};
    }
    if (now_ms < retry_after_ms_) {
        selection_diagnostics_.reason = CloudSelectionReason::GlobalRetryBackoff;
        return {};
    }
    if (limit == 0) return {};

    limit = std::min(limit, kMaximumBatch);
    // Scan durable storage without materializing the complete backlog. Keep
    // only the globally highest-priority `limit` events, preserving the old
    // urgent-first/occurred-time ordering and stable order for ties.
    struct BatchContext {
        CloudSync* sync;
        Milliseconds now_ms;
        std::size_t limit;
        std::vector<DomainEvent>* batch;
        std::optional<DomainEvent> recovery_candidate;
        std::optional<DomainEvent> fresh_candidate;
    } context{this, now_ms, limit, nullptr, {}, {}};
    std::vector<DomainEvent> batch;
    batch.reserve(limit);
    context.batch = &batch;
    const auto select = [](void* opaque, const DomainEvent& event) -> bool {
        auto& state = *static_cast<BatchContext*>(opaque);
        if (state.sync->journal_.cloud_completed(event.key)) return true;
        ++state.sync->selection_diagnostics_.pending_examined;
        const auto id = event.key.str();
        const auto retry = state.sync->event_retries_.find(id);
        if (state.sync->permanent_errors_.count(id) != 0) {
            ++state.sync->selection_diagnostics_.permanent_conflict_hints;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (state.sync->capture_diagnostics_ &&
                !state.sync->selection_diagnostics_.representative_permanent_conflict &&
                diagnostic_key_within_bounds(event.key)) {
                CloudEventDiagnostic diagnostic;
                diagnostic.key.assign(event.key);
                diagnostic.event_monotonic_ms = event.monotonic_ms;
                diagnostic.reason = CloudEventDiagnosticReason::PermanentConflictHint;
                state.sync->selection_diagnostics_.representative_permanent_conflict =
                    std::move(diagnostic);
            }
#endif
            return true;
        }
        if (retry != state.sync->event_retries_.end() && state.now_ms < retry->second.deadline) {
            ++state.sync->selection_diagnostics_.retry_deferred;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (state.sync->capture_diagnostics_ &&
                !state.sync->selection_diagnostics_.representative_deferred &&
                diagnostic_key_within_bounds(event.key)) {
                CloudEventDiagnostic diagnostic;
                diagnostic.key.assign(event.key);
                diagnostic.event_monotonic_ms = event.monotonic_ms;
                diagnostic.reason = CloudEventDiagnosticReason::DeferredRetryDeadline;
                diagnostic.retry_failure_count = state.sync->retry_failure_count(event.key);
                diagnostic.retry_deadline_ms = retry->second.deadline;
                diagnostic.retry_remaining_ms = retry->second.deadline - state.now_ms;
                state.sync->selection_diagnostics_.representative_deferred =
                    std::move(diagnostic);
            }
#endif
            auto& sync = *state.sync;
            const auto& metadata = retry->second;
            const bool probe = sync.delivery_interrupted_ && state.now_ms >= sync.probe_after_ms_;
            const bool promotion = !sync.delivery_interrupted_ &&
                metadata.failure_generation < sync.recovery_generation_;
            if (sync.recovery_enabled_ && !sync.recovery_fenced_ && metadata.transient &&
                !metadata.expedited && state.now_ms >= sync.promotion_after_ms_ &&
                (probe || promotion) && event.key.physical_device_id.size() <= 64 &&
                !event.key.physical_device_id.empty()) {
                // Rotate across physical node identities. Urgency orders the
                // first selection and events within each node.
                const auto before = [&](const DomainEvent& other) {
                    const bool urgent = event.kind == EventKind::CallFamily;
                    const bool other_urgent = other.kind == EventKind::CallFamily;
                    if (sync.recovery_node_cursor_.empty() && urgent != other_urgent) return urgent;
                    const auto& node = event.key.physical_device_id;
                    const auto& other_node = other.key.physical_device_id;
                    const bool after_cursor = node > sync.recovery_node_cursor_;
                    const bool other_after = other_node > sync.recovery_node_cursor_;
                    if (after_cursor != other_after) return after_cursor;
                    if (node != other_node) return node < other_node;
                    return batch_before(event, other);
                };
                if (!state.recovery_candidate || before(*state.recovery_candidate))
                    state.recovery_candidate = event;
            }
            return true;
        }
        ++state.sync->selection_diagnostics_.eligible;
        // During an established recovery generation, preserve a chance for a
        // recent ordinary arrival when accelerated work competes with backlog.
        if (state.sync->recovery_generation_ != 0 &&
            !state.sync->event_retries_.empty() &&
            state.now_ms >= state.sync->promotion_after_ms_ &&
            !state.sync->delivery_interrupted_ && !state.sync->recovery_fenced_ &&
            retry == state.sync->event_retries_.end() && event.kind != EventKind::CallFamily &&
            (!state.fresh_candidate || event.occurred_at > state.fresh_candidate->occurred_at))
            state.fresh_candidate = event;

        auto& selected = *state.batch;
        const auto position = std::find_if(selected.begin(), selected.end(),
            [&event](const DomainEvent& current) { return batch_before(event, current); });
        const auto index = static_cast<std::size_t>(position - selected.begin());
        if (selected.size() == state.limit) {
            if (position == selected.end()) return true;
            selected.pop_back();
        }
        selected.insert(selected.begin() + index, event);
        return true;
    };
    if (!journal_.for_each_pending(select, &context)) {
        selection_diagnostics_.reason = CloudSelectionReason::StorageFault;
        return {};
    }
    if (context.recovery_candidate) {
        const bool probe = delivery_interrupted_;
        const auto& candidate = *context.recovery_candidate;
        // A probe is only available when the ordinary selector has no work.
        // A promotion can use a free slot or replace the last nonurgent slot;
        // always leave ordinary capacity when the batch limit permits it.
        const bool has_room = batch.size() < limit;
        const bool replace = limit > 1 && !batch.empty() &&
            (batch.back().kind != EventKind::CallFamily || candidate.kind == EventKind::CallFamily);
        if ((probe && batch.empty()) || (!probe && (has_room || replace))) {
            if (!has_room) batch.pop_back();
            if (!probe && context.fresh_candidate && batch.size() > 1 &&
                batch.back().kind != EventKind::CallFamily &&
                std::none_of(batch.begin(), batch.end(), [&](const DomainEvent& item) {
                    return item.key.str() == context.fresh_candidate->key.str();
                })) {
                batch.back() = std::move(*context.fresh_candidate);
            }
            const auto position = std::find_if(batch.begin(), batch.end(),
                [&](const DomainEvent& item) { return batch_before(candidate, item); });
            batch.insert(position, candidate);
            auto& retry = event_retries_.at(candidate.key.str());
            retry.expedited = true;
            recovery_node_cursor_ = candidate.key.physical_device_id;
            promotion_after_ms_ = deadline_after(now_ms, kRecoveryPromotionIntervalMs);
            if (probe) probe_after_ms_ = deadline_after(now_ms, kRecoveryProbeIntervalMs);
            selection_diagnostics_.reason = probe ? CloudSelectionReason::RecoveryProbe
                : CloudSelectionReason::AcceleratedRetry;
            return batch;
        }
    }
    if (!batch.empty())
        selection_diagnostics_.reason = CloudSelectionReason::EligibleBatch;
    else if (selection_diagnostics_.retry_deferred != 0)
        selection_diagnostics_.reason = CloudSelectionReason::DeferredByRetryDeadline;
    else if (selection_diagnostics_.permanent_conflict_hints != 0)
        selection_diagnostics_.reason = CloudSelectionReason::PermanentConflictSchedulingHint;
    else
        selection_diagnostics_.reason = CloudSelectionReason::NoEligiblePendingEvent;
    return batch;
}

std::size_t CloudSync::retry_failure_count(const EventKey& key) const {
    const auto found = event_retries_.find(key.str());
    return found == event_retries_.end() ? 0 : found->second.failures;
}

Milliseconds CloudSync::retry_deadline(const EventKey& key) const {
    const auto found = event_retries_.find(key.str());
    return found == event_retries_.end() ? 0 : found->second.deadline;
}

std::optional<BackendCommitRequest> CloudSync::request_for(const std::string& home_id,
                                                            const DomainEvent& event) const {
    if (journal_.storage_fault() || !journal_.contains(event.key) ||
        journal_.cloud_completed(event.key)) return std::nullopt;
    BackendCommitRequest request{home_id, event};
    if (runtime_ != nullptr) {
        request.cloudsync_version = 2;
        if (!runtime_->cloud_event_enrollment_generation(
                event, request.node_enrollment_generation)) return std::nullopt;
    }
    if (request.json_body().empty()) return std::nullopt;
    // The caller cannot substitute new content under an existing EventKey.
    // The original journal body is the only retry/serialization authority.
    if (!journal_.matches_event(event)) return std::nullopt;
    return request;
}

void CloudSync::make_retry_room(const std::string& id) {
    if (event_retries_.count(id) || permanent_errors_.count(id)) return;
    if (retry_entries() < kMaximumRetryEntries) return;
    // Eviction only forgets a scheduling hint. Durable pending/completion state
    // remains authoritative; retrying an evicted conflict is backend-idempotent.
    if (!event_retries_.empty()) {
        event_retries_.erase(event_retries_.begin());
    } else {
        // Once a conflict hint is evicted we cannot distinguish that key from
        // an unseen key. Disable new early eligibility for previously unknown
        // keys until restart; existing durable normal retries remain available.
        permanent_errors_.erase(permanent_errors_.begin());
        conflict_hint_evicted_ = true;
    }
}

BackendReceiptResult CloudSync::handle_backend_reply(const EventKey& requested,
                                                      const BackendCommitReply& reply,
                                                      Milliseconds now_ms) {
    const auto id = requested.str();
    if (journal_.storage_fault()) return BackendReceiptResult::StorageFault;
    if (!journal_.contains(requested)) return BackendReceiptResult::PermanentError;
    if (journal_.cloud_completed(requested)) return BackendReceiptResult::Completed;
    if (reply.authenticated_backend && reply.key.str() == id &&
        reply.status == BackendReplyStatus::Committed) {
        if (!journal_.acknowledge_cloud(requested)) return BackendReceiptResult::StorageFault;
        event_retries_.erase(id);
        permanent_errors_.erase(id);
        return BackendReceiptResult::Completed;
    }
    if (reply.authenticated_backend && reply.key.str() == id &&
        reply.status == BackendReplyStatus::Conflict) {
        event_retries_.erase(id);
        make_retry_room(id);
        permanent_errors_.insert(id);
        return BackendReceiptResult::PermanentError;
    }
    if (permanent_errors_.count(id)) return BackendReceiptResult::PermanentError;
    make_retry_room(id);
    const bool known = event_retries_.count(id) != 0;
    auto& retry = event_retries_[id];
    const auto delay = backoff(retry.failures);
    // An expedited failure cannot be expedited again until an ordinary due
    // attempt has occurred, even if another delivery proves a new generation.
    if (now_ms >= retry.deadline) retry.expedited = false;
    retry.failures = std::min(retry.failures + 1, std::size_t{4});
    retry.deadline = deadline_after(now_ms, delay);
    retry.failure_generation = recovery_generation_;
    const bool temporary = reply.status == BackendReplyStatus::NetworkFailure ||
                           reply.status == BackendReplyStatus::TransientFailure;
    retry.transient = temporary && (!conflict_hint_evicted_ || (known && retry.transient));
    if (recovery_enabled_) {
        if (temporary) {
            delivery_interrupted_ = true;
            probe_after_ms_ = deadline_after(now_ms, kRecoveryProbeIntervalMs);
        } else {
            fence_recovery();
        }
    }
    return BackendReceiptResult::RetryScheduled;
}

void CloudSync::fence_recovery() {
    recovery_fenced_ = true;
}

void CloudSync::verified_completion() {
    recovery_fenced_ = false;
    if (!delivery_interrupted_) return;
    delivery_interrupted_ = false;
    // Saturate instead of wrapping and making old metadata appear new.
    if (recovery_generation_ != std::numeric_limits<std::uint32_t>::max())
        ++recovery_generation_;
}

std::size_t CloudSync::drive_batch(CloudBackendTransport& transport, const std::string& home_id,
                                   Milliseconds now_ms, std::size_t limit) {
    std::size_t processed = 0;
    for (const auto& event : next_batch(now_ms, limit)) {
        const auto request = request_for(home_id, event);
        if (!request) {
            event_retries_.erase(event.key.str());
            make_retry_room(event.key.str());
            permanent_errors_.insert(event.key.str());
            continue;
        }
        const auto result = handle_backend_reply(event.key, transport.submit(*request), now_ms);
        ++processed;
        if (result == BackendReceiptResult::StorageFault) break;
    }
    return processed;
}

void CloudSync::record_failure(Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Hub, "H08", "record_failure.enter", "-");
    connected_ = false;
    const Milliseconds delays[] = {1000, 5000, 30000, 120000, 300000};
    const auto index = std::min(failures_, static_cast<std::size_t>(4));
    retry_after_ms_ = now_ms > std::numeric_limits<Milliseconds>::max() - delays[index]
        ? std::numeric_limits<Milliseconds>::max() : now_ms + delays[index];
    failures_ = std::min(failures_ + 1, std::size_t{4});
}

CloudSyncWorker::CloudSyncWorker(HubJournal& journal, HubRuntime& runtime,
                                 CloudAuthoritySource& authority,
                                 CloudBackendTransport& transport)
    : journal_(journal), runtime_(runtime), sync_(journal, runtime), authority_(authority),
      transport_(transport) {
    sync_.recovery_enabled_ = true;
}

bool CloudSyncWorker::same_authority(const CloudAuthorityBinding& expected) {
    CloudAuthorityBinding current;
    if (!authority_.current_binding(current)) return false;
    if (!(current == expected)) {
        authority_changed_ = true;
        return false;
    }
    return true;
}

CloudWorkerResult CloudSyncWorker::run_once(bool network_ready, Milliseconds now_ms,
                                            std::size_t limit,
                                            bool include_live_node_health) {
    CloudWorkerResult result;
    if (journal_.storage_fault()) {
        result.state = CloudWorkerState::StorageFault;
        result.selection_reason = CloudSelectionReason::StorageFault;
        return result;
    }
    if (!network_ready) {
        sync_.set_connected(false, now_ms);
        result.state = CloudWorkerState::Offline;
        result.selection_reason = CloudSelectionReason::Disconnected;
        return result;
    }
    CloudAuthorityBinding binding;
    if (!authority_.current_binding(binding) || binding.home_id.empty() ||
        binding.hub_device_id.empty() || binding.ownership_epoch == 0) {
        sync_.set_connected(false, now_ms);
        return result;
    }
    if (authority_changed_ || (pinned_ && !(*pinned_ == binding))) {
        authority_changed_ = true;
        sync_.set_connected(false, now_ms);
        result.state = CloudWorkerState::AuthorityChanged;
        return result;
    }
    if (!pinned_) pinned_ = binding;
    sync_.set_connected(true, now_ms);
    result.state = CloudWorkerState::Ready;
    result.recovery_generation = sync_.recovery_generation();
    result.delivery_interrupted = sync_.delivery_interrupted();
    using Clock = std::chrono::steady_clock;
    const auto selection_started = Clock::now();
    const auto batch = sync_.next_batch(now_ms, limit);
    result.selection_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - selection_started).count();
    const auto& selection = sync_.selection_diagnostics();
    result.selection_reason = selection.reason;
    result.pending_examined = selection.pending_examined;
    result.eligible = selection.eligible;
    result.retry_deferred = selection.retry_deferred;
    result.permanent_conflict_hints = selection.permanent_conflict_hints;
    if (selection.reason == CloudSelectionReason::StorageFault) {
        sync_.fence_recovery();
        result.state = CloudWorkerState::StorageFault;
        return result;
    }
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
    if (selection.representative_deferred) {
        auto& diagnostic = result.event_diagnostics[result.event_diagnostic_count++];
        diagnostic = *selection.representative_deferred;
        diagnostic.selection_ms = result.selection_ms;
    }
    if (selection.representative_permanent_conflict &&
        result.event_diagnostic_count < result.event_diagnostics.size()) {
        auto& diagnostic = result.event_diagnostics[result.event_diagnostic_count++];
        diagnostic = *selection.representative_permanent_conflict;
        diagnostic.selection_ms = result.selection_ms;
    }
#endif
    std::size_t batch_index = 0;
    for (const auto& event : batch) {
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        CloudEventDiagnostic* diagnostic = nullptr;
        if (sync_.capture_diagnostics_ && batch_index == 0 && result.event_diagnostic_count < result.event_diagnostics.size() &&
            diagnostic_key_within_bounds(event.key)) {
            diagnostic = &result.event_diagnostics[result.event_diagnostic_count++];
            diagnostic->key.assign(event.key);
            diagnostic->event_monotonic_ms = event.monotonic_ms;
            diagnostic->selection_ms = result.selection_ms;
        }
#endif
        ++batch_index;
        const bool expedited = sync_.retry_deadline(event.key) > now_ms;
        // A failure earlier in the same batch invalidates a promotion. Leave
        // its durable obligation and original deadline intact.
        if (expedited && selection.reason == CloudSelectionReason::AcceleratedRetry &&
            (sync_.delivery_interrupted() || sync_.recovery_fenced_)) continue;
        if (!same_authority(binding)) {
            sync_.set_connected(false, now_ms);
            result.state = CloudWorkerState::AuthorityUnavailable;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (diagnostic) diagnostic->reason = CloudEventDiagnosticReason::OriginalOwnershipRejected;
#endif
            break;
        }
        if (!authority_.original_event_owned(event, binding)) {
            ++result.refused_original;
            sync_.fence_recovery();
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (diagnostic) {
                diagnostic->reason = CloudEventDiagnosticReason::OriginalOwnershipRejected;
                diagnostic->retry_failure_count = sync_.retry_failure_count(event.key);
                diagnostic->retry_deadline_ms = sync_.retry_deadline(event.key);
                diagnostic->retry_remaining_ms = diagnostic->retry_deadline_ms > now_ms
                    ? diagnostic->retry_deadline_ms - now_ms : 0;
            }
#endif
            continue;
        }
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        if (diagnostic) diagnostic->ownership_validated = true;
#endif
        const auto request = sync_.request_for(binding.home_id, event);
        if (!request || request->cloudsync_version != 2 ||
            request->node_enrollment_generation == 0) {
            ++result.refused_original;
            sync_.fence_recovery();
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (diagnostic) {
                diagnostic->reason = CloudEventDiagnosticReason::RequestConstructionRejected;
                diagnostic->retry_failure_count = sync_.retry_failure_count(event.key);
                diagnostic->retry_deadline_ms = sync_.retry_deadline(event.key);
                diagnostic->retry_remaining_ms = diagnostic->retry_deadline_ms > now_ms
                    ? diagnostic->retry_deadline_ms - now_ms : 0;
            }
#endif
            continue;
        }
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        if (diagnostic) diagnostic->enrollment_validated = true;
#endif
        // Recheck immediately before I/O. Backend current-epoch policy is the
        // final authority if ownership changes after this snapshot.
        const bool authority_matches = same_authority(binding);
        const bool original_owner_matches = authority_matches &&
            authority_.original_event_owned(event, binding);
        if (!original_owner_matches) {
            sync_.set_connected(false, now_ms);
            result.state = CloudWorkerState::AuthorityUnavailable;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (diagnostic) diagnostic->reason = CloudEventDiagnosticReason::OriginalOwnershipRejected;
#endif
            break;
        }
        if (expedited) {
            if (selection.reason == CloudSelectionReason::RecoveryProbe) ++result.recovery_probes;
            else ++result.accelerated_attempts;
        }
        const auto submission_started = Clock::now();
        const auto reply = transport_.submit(*request);
        const auto submission_elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - submission_started).count();
        result.submission_ms += submission_elapsed_ms;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        if (diagnostic) {
            diagnostic->submission_ms = submission_elapsed_ms;
            diagnostic->submission_attempted = true;
        }
#endif
        ++result.submitted;
        // A response arriving after transfer/revocation cannot close the old
        // Hub's local obligation even when the server committed it earlier.
        if (!same_authority(binding) ||
            !authority_.original_event_owned(event, binding)) {
            sync_.set_connected(false, now_ms);
            result.state = CloudWorkerState::AuthorityUnavailable;
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
            if (diagnostic) diagnostic->reason = CloudEventDiagnosticReason::OriginalOwnershipRejected;
#endif
            break;
        }
        const auto outcome = sync_.handle_backend_reply(event.key, reply, now_ms);
#if !defined(ESP_PLATFORM) || \
    (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        if (diagnostic) {
        diagnostic->authenticated_receipt = reply.authenticated_backend &&
            reply.key.str() == event.key.str();
        if (outcome == BackendReceiptResult::StorageFault) {
            diagnostic->reason = CloudEventDiagnosticReason::DurableCompletionFailure;
        } else if (outcome == BackendReceiptResult::Completed) {
            diagnostic->reason = CloudEventDiagnosticReason::AuthenticatedCompletion;
        } else if (reply.status == BackendReplyStatus::NetworkFailure) {
            diagnostic->reason = CloudEventDiagnosticReason::NetworkOrTransportFailure;
        } else if (reply.status == BackendReplyStatus::AuthenticationFailure) {
            diagnostic->reason = CloudEventDiagnosticReason::AuthenticationFailure;
        } else if (reply.status == BackendReplyStatus::TransientFailure) {
            diagnostic->reason = CloudEventDiagnosticReason::BackendTransientFailure;
        } else if (!diagnostic->authenticated_receipt ||
                   (reply.status != BackendReplyStatus::Conflict &&
                    reply.status != BackendReplyStatus::Committed)) {
            diagnostic->reason = CloudEventDiagnosticReason::InvalidOrMismatchedReceipt;
        } else {
            diagnostic->reason = CloudEventDiagnosticReason::PermanentConflictHint;
        }
        diagnostic->retry_failure_count = sync_.retry_failure_count(event.key);
        diagnostic->retry_deadline_ms = sync_.retry_deadline(event.key);
        diagnostic->retry_remaining_ms = diagnostic->retry_deadline_ms > now_ms
            ? diagnostic->retry_deadline_ms - now_ms : 0;
        }
#endif
        if (outcome == BackendReceiptResult::Completed) {
            ++result.completed;
            if (reply.status == BackendReplyStatus::Committed && reply.authenticated_backend &&
                reply.key.str() == event.key.str()) {
                const auto generation = sync_.recovery_generation();
                sync_.verified_completion();
                result.verified_recovery = sync_.recovery_generation() != generation || result.verified_recovery;
            }
        }
        result.recovery_generation = sync_.recovery_generation();
        result.delivery_interrupted = sync_.delivery_interrupted();
        if (outcome == BackendReceiptResult::StorageFault) {
            sync_.fence_recovery();
            result.state = CloudWorkerState::StorageFault;
            break;
        }
    }
    // Current NodeHealth state is an additive CloudSync side channel. It is
    // supplied only by the trusted identity/time/profile adapter and has no
    // interaction with journal events, EventKeys, ACKs or Node retirement.
    std::vector<NodeHealthPublication> node_health;
    if (include_live_node_health && same_authority(binding) && authority_.current_node_health(
            binding, runtime_, now_ms, node_health)) {
        if (node_health.size() <= 4) {
            for (const auto& publication : node_health) {
                if (!publication.valid() || !same_authority(binding)) continue;
                const auto health_reply = transport_.submit_node_health(binding, publication);
                ++result.node_health_submitted;
                if (health_reply.status == NodeHealthReplyStatus::Accepted)
                    ++result.node_health_accepted;
                if (!same_authority(binding)) {
                    sync_.set_connected(false, now_ms);
                    result.state = CloudWorkerState::AuthorityUnavailable;
                    break;
                }
            }
        }
    }
    return result;
}

bool CloudSyncWorker::refresh_node_health_snapshot(Milliseconds now_ms) {
    CloudAuthorityBinding binding;
    if (!authority_.current_binding(binding) || binding.home_id.empty() ||
        binding.hub_device_id.empty() || binding.ownership_epoch == 0) return false;
    return authority_.refresh_node_health(binding, runtime_, now_ms);
}

CloudWorkerSideChannelResult CloudSyncWorker::run_node_health_once(bool network_ready,
                                                                    Milliseconds now_ms) {
    CloudWorkerSideChannelResult result;
    if (!network_ready) {
        result.state = CloudWorkerState::Offline;
        return result;
    }
    CloudAuthorityBinding binding;
    if (!authority_.current_binding(binding) || binding.home_id.empty() ||
        binding.hub_device_id.empty() || binding.ownership_epoch == 0) {
        result.state = CloudWorkerState::AuthorityUnavailable;
        return result;
    }
    if (node_health_authority_changed_ ||
        (node_health_pinned_ && !(*node_health_pinned_ == binding))) {
        node_health_authority_changed_ = true;
        result.state = CloudWorkerState::AuthorityChanged;
        return result;
    }
    if (!node_health_pinned_) node_health_pinned_ = binding;
    result.state = CloudWorkerState::Ready;

    std::vector<NodeHealthPublication> publications;
    if (!authority_.latest_node_health(binding, publications)) return result;
    if (publications.size() > 4) return result;

    const auto still_current = [&]() {
        CloudAuthorityBinding current;
        if (!authority_.current_binding(current)) return false;
        if (!(current == binding)) {
            node_health_authority_changed_ = true;
            return false;
        }
        return true;
    };
    constexpr Milliseconds delays[] = {1000, 5000, 30000, 120000, 300000};
    for (const auto& publication : publications) {
        if (!publication.valid() || !still_current()) {
            if (node_health_authority_changed_) result.state = CloudWorkerState::AuthorityChanged;
            continue;
        }
        const auto accepted = node_health_accepted_revisions_.find(
            publication.physical_node_id);
        if (accepted != node_health_accepted_revisions_.end() &&
            accepted->second.first == publication.boot_generation &&
            accepted->second.second >= publication.source_revision) continue;
        auto& retry = node_health_retries_[publication.physical_node_id];
        if (now_ms < retry.retry_after_ms) continue;
        const auto reply = transport_.submit_node_health(binding, publication);
        ++result.node_health_submitted;
        if (reply.status == NodeHealthReplyStatus::Accepted) {
            ++result.node_health_accepted;
            node_health_retries_.erase(publication.physical_node_id);
            node_health_accepted_revisions_[publication.physical_node_id] = {
                publication.boot_generation, publication.source_revision};
        } else {
            const auto delay = delays[std::min(retry.failures, std::size(delays) - 1U)];
            if (retry.failures < std::size(delays) - 1U) ++retry.failures;
            retry.retry_after_ms = now_ms > std::numeric_limits<Milliseconds>::max() - delay
                ? std::numeric_limits<Milliseconds>::max() : now_ms + delay;
        }
        if (!still_current()) {
            result.state = node_health_authority_changed_
                ? CloudWorkerState::AuthorityChanged
                : CloudWorkerState::AuthorityUnavailable;
            break;
        }
    }
    while (node_health_retries_.size() > 10)
        node_health_retries_.erase(node_health_retries_.begin());
    while (node_health_accepted_revisions_.size() > 10)
        node_health_accepted_revisions_.erase(node_health_accepted_revisions_.begin());
    return result;
}

bool CloudSyncWorker::refresh_hub_rule_decision_snapshot() {
    // This method is called by the Hub owner. It is the only path that reads
    // the runtime's checkpoint-backed decision queue.
    auto pending = runtime_.pending_hub_rule_decisions(32);
#ifndef ESP_PLATFORM
    std::map<std::string,
        std::shared_ptr<const storage::HostSemanticLocalCompletionProof>> source_proofs;
    for (const auto& intent : pending) {
        const auto id=intent.decision_id();
        if (id.empty() || source_proofs.count(id)) continue;
        storage::HostSemanticLocalCompletionProof proof;
        if (!runtime_.host_semantic_local_completion_proof(intent,proof) ||
            proof.selected_decision_id!=id || proof.selected_decision_completed ||
            proof.canonical_event_key != intent.source_event_key ||
            proof.decision_authority.home_id != intent.origin_home_id ||
            proof.decision_authority.hub_device_id != intent.origin_hub_device_id ||
            proof.decision_authority.ownership_epoch != intent.origin_ownership_epoch) continue;
        source_proofs.emplace(id,
            std::make_shared<const storage::HostSemanticLocalCompletionProof>(std::move(proof)));
    }
#endif
    std::lock_guard<std::mutex> lock(rule_decision_mutex_);
    std::set<std::string> still_pending;
    for (const auto& intent : pending) still_pending.insert(intent.decision_id());
    for (auto it = rule_decision_receipts_waiting_owner_.begin();
         it != rule_decision_receipts_waiting_owner_.end();) {
        if (still_pending.find(*it) == still_pending.end()) {
            rule_decision_retries_.erase(*it);
            it = rule_decision_receipts_waiting_owner_.erase(it);
        } else {
            ++it;
        }
    }
    rule_decision_snapshot_ = std::move(pending);
#ifndef ESP_PLATFORM
    host_semantic_decision_proofs_ = std::move(source_proofs);
#endif
    return true;
}

CloudWorkerSideChannelResult CloudSyncWorker::run_hub_rule_decision_once(
        bool network_ready, Milliseconds now_ms, std::size_t limit) {
    CloudWorkerSideChannelResult result;
    if (!network_ready) {
        result.state = CloudWorkerState::Offline;
        return result;
    }
    CloudAuthorityBinding binding;
    if (!authority_.current_binding(binding) || binding.home_id.empty() ||
        binding.hub_device_id.empty() || binding.ownership_epoch == 0) {
        result.state = CloudWorkerState::AuthorityUnavailable;
        return result;
    }
    std::vector<HubRuleDecisionIntent> snapshot;
    {
        std::lock_guard<std::mutex> lock(rule_decision_mutex_);
        if (rule_decision_authority_changed_ ||
            (rule_decision_pinned_ && !(*rule_decision_pinned_ == binding))) {
            rule_decision_authority_changed_ = true;
            result.state = CloudWorkerState::AuthorityChanged;
            return result;
        }
        if (!rule_decision_pinned_) rule_decision_pinned_ = binding;
        snapshot = rule_decision_snapshot_;
    }
    result.state = CloudWorkerState::Ready;
    constexpr Milliseconds delays[] = {1000, 5000, 30000, 120000, 300000};
    std::size_t attempted = 0;
    for (const auto& intent : snapshot) {
        if (attempted >= std::min<std::size_t>(limit, 8)) break;
        if (!intent.origin_bound() || !(intent.origin_binding() == binding)) {
            ++result.refused_original;
            continue;
        }
        const std::string id = intent.decision_id();
        if (id.empty() || intent.decision_id().size() > 256) {
            ++result.refused_original;
            continue;
        }
        HubRuleDecisionRequest request{intent.decision, intent.decided_at,
                                       intent.source_event_key};
        if (request.decision_id() != id || request.json_body().empty()) {
            ++result.refused_original;
            continue;
        }
        if (!runtime_.rule_decision_source_committed(intent.source_event_key)) {
            ++result.waiting_for_source_commit;
            continue;
        }
        HealthRetry retry;
        {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            if (rule_decision_receipts_waiting_owner_.count(id) != 0) continue;
            const auto found = rule_decision_retries_.find(id);
            if (found != rule_decision_retries_.end()) retry = found->second;
        }
        if (now_ms < retry.retry_after_ms) continue;

        CloudAuthorityBinding before;
        if (!authority_.current_binding(before) || !(before == binding)) {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            rule_decision_authority_changed_ = true;
            result.state = before.home_id.empty() ? CloudWorkerState::AuthorityUnavailable
                                                   : CloudWorkerState::AuthorityChanged;
            break;
        }
        const auto reply = transport_.submit_hub_rule_decision(binding, request);
        ++attempted;
        ++result.submitted;
        CloudAuthorityBinding after;
        if (!authority_.current_binding(after) || !(after == binding)) {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            rule_decision_authority_changed_ = true;
            result.state = after.home_id.empty() ? CloudWorkerState::AuthorityUnavailable
                                                  : CloudWorkerState::AuthorityChanged;
            break;
        }
        if (reply.status == HubRuleDecisionReplyStatus::Committed) {
            HubRuleDecisionReceipt receipt{id, binding.home_id, binding.hub_device_id,
                                           binding.ownership_epoch};
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            if (rule_decision_receipts_waiting_owner_.insert(id).second)
                rule_decision_receipts_.push_back(std::move(receipt));
            rule_decision_retries_.erase(id);
            ++result.completed;
            continue;
        }
        if (reply.status == HubRuleDecisionReplyStatus::AuthenticationFailure) {
            // An authentication response never becomes local completion. The
            // bounded durable item stays pending and authority must recover.
            ++result.refused_original;
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            auto& state = rule_decision_retries_[id];
            const auto delay = delays[std::min(state.failures,
                                                std::size(delays) - 1U)];
            if (state.failures < std::size(delays) - 1U) ++state.failures;
            state.retry_after_ms = now_ms >
                std::numeric_limits<Milliseconds>::max() - delay
                ? std::numeric_limits<Milliseconds>::max() : now_ms + delay;
        }
        if (reply.status == HubRuleDecisionReplyStatus::Conflict)
            ++result.refused_original;
    }
    return result;
}

#ifndef ESP_PLATFORM
CloudWorkerSideChannelResult CloudSyncWorker::run_host_semantic_hub_rule_decision_once(
        bool network_ready, Milliseconds now_ms, std::size_t limit) {
    CloudWorkerSideChannelResult result;
    if (!network_ready) {
        result.state=CloudWorkerState::Offline;
        return result;
    }
    CloudAuthorityBinding binding;
    if (!authority_.current_binding(binding) || binding.home_id.empty() ||
        binding.hub_device_id.empty() || binding.ownership_epoch==0) {
        result.state=CloudWorkerState::AuthorityUnavailable;
        return result;
    }
    std::vector<HubRuleDecisionIntent> snapshot;
    std::map<std::string,
        std::shared_ptr<const storage::HostSemanticLocalCompletionProof>> source_proofs;
    {
        std::lock_guard<std::mutex> lock(rule_decision_mutex_);
        if (rule_decision_authority_changed_ ||
            (rule_decision_pinned_ && !(*rule_decision_pinned_==binding))) {
            rule_decision_authority_changed_=true;
            result.state=CloudWorkerState::AuthorityChanged;
            return result;
        }
        if (!rule_decision_pinned_) rule_decision_pinned_=binding;
        snapshot=rule_decision_snapshot_;
        source_proofs=host_semantic_decision_proofs_;
    }
    result.state=CloudWorkerState::Ready;
    constexpr Milliseconds delays[]={1000,5000,30000,120000,300000};
    std::size_t attempted=0;
    for (const auto& intent : snapshot) {
        if (attempted>=std::min<std::size_t>(limit,8)) break;
        if (!intent.origin_bound() || !(intent.origin_binding()==binding)) {
            ++result.refused_original;
            continue;
        }
        const auto id=intent.decision_id();
        HubRuleDecisionRequest decision{intent.decision,intent.decided_at,
                                        intent.source_event_key};
        if (id.empty() || id.size()>256 || decision.decision_id()!=id ||
            decision.json_body().empty()) {
            ++result.refused_original;
            continue;
        }
        std::shared_ptr<const storage::HostSemanticLocalCompletionProof> proof;
        const auto found=source_proofs.find(id);
        if (found==source_proofs.end() || !found->second ||
            found->second->selected_decision_id!=id ||
            found->second->selected_decision_completed ||
            found->second->canonical_event_key!=intent.source_event_key ||
            found->second->decision_authority.home_id!=binding.home_id ||
            found->second->decision_authority.hub_device_id!=binding.hub_device_id ||
            found->second->decision_authority.ownership_epoch!=binding.ownership_epoch) {
            ++result.refused_original;
            continue;
        }
        // The proof captured by refresh_hub_rule_decision_snapshot() may be
        // stale by the time this bounded worker batch runs: another accepted
        // input can advance the selected reducer checkpoint while preserving
        // the same unresolved decision. Re-derive the local proof immediately
        // before handing the request to the transport. This touches storage
        // only for proof construction; all network work remains outside the
        // storage locks.
        storage::HostSemanticLocalCompletionProof current_proof;
        if (!runtime_.host_semantic_local_completion_proof(intent,current_proof) ||
            current_proof.selected_decision_id!=id ||
            current_proof.selected_decision_completed ||
            current_proof.canonical_event_key!=intent.source_event_key ||
            current_proof.decision_authority.home_id!=binding.home_id ||
            current_proof.decision_authority.hub_device_id!=binding.hub_device_id ||
            current_proof.decision_authority.ownership_epoch!=binding.ownership_epoch) {
            ++result.refused_original;
            continue;
        }
        proof=std::make_shared<const storage::HostSemanticLocalCompletionProof>(
            std::move(current_proof));
        HealthRetry retry;
        {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            if (rule_decision_receipts_waiting_owner_.count(id)!=0) continue;
            const auto found=rule_decision_retries_.find(id);
            if (found!=rule_decision_retries_.end()) retry=found->second;
        }
        if (now_ms<retry.retry_after_ms) continue;
        CloudAuthorityBinding before;
        if (!authority_.current_binding(before) || !(before==binding)) {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            rule_decision_authority_changed_=true;
            result.state=before.home_id.empty()?CloudWorkerState::AuthorityUnavailable
                                                 :CloudWorkerState::AuthorityChanged;
            break;
        }
        HostSemanticHubRuleDecisionRequest request;
        request.version=1;
        request.decision=std::move(decision);
        request.local_completion=std::move(proof);
        const auto reply=transport_.submit_host_semantic_hub_rule_decision(binding,request);
        ++attempted;
        ++result.submitted;
        CloudAuthorityBinding after;
        if (!authority_.current_binding(after) || !(after==binding)) {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            rule_decision_authority_changed_=true;
            result.state=after.home_id.empty()?CloudWorkerState::AuthorityUnavailable
                                               :CloudWorkerState::AuthorityChanged;
            break;
        }
        if (reply.status==HubRuleDecisionReplyStatus::Committed) {
            HubRuleDecisionReceipt receipt{id,binding.home_id,binding.hub_device_id,
                                           binding.ownership_epoch};
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            if (rule_decision_receipts_waiting_owner_.insert(id).second)
                rule_decision_receipts_.push_back(std::move(receipt));
            rule_decision_retries_.erase(id);
            ++result.completed;
            continue;
        }
        if (reply.status==HubRuleDecisionReplyStatus::AuthenticationFailure) {
            ++result.refused_original;
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(rule_decision_mutex_);
            auto& state=rule_decision_retries_[id];
            const auto delay=delays[std::min(state.failures,std::size(delays)-1U)];
            if (state.failures<std::size(delays)-1U) ++state.failures;
            state.retry_after_ms=now_ms>std::numeric_limits<Milliseconds>::max()-delay
                ? std::numeric_limits<Milliseconds>::max() : now_ms+delay;
        }
        if (reply.status==HubRuleDecisionReplyStatus::Conflict) ++result.refused_original;
    }
    return result;
}
#endif

bool CloudSyncWorker::take_hub_rule_decision_receipts(
        std::vector<HubRuleDecisionReceipt>& out) {
    std::lock_guard<std::mutex> lock(rule_decision_mutex_);
    if (rule_decision_receipts_.empty()) return false;
    out.swap(rule_decision_receipts_);
    return true;
}

void CloudSyncWorker::finish_hub_rule_decision_receipt(
        const HubRuleDecisionReceipt& receipt, bool checkpointed) {
    std::lock_guard<std::mutex> lock(rule_decision_mutex_);
    rule_decision_receipts_waiting_owner_.erase(receipt.decision_id);
    if (checkpointed) {
        rule_decision_retries_.erase(receipt.decision_id);
        return;
    }
    auto& state = rule_decision_retries_[receipt.decision_id];
    state.failures = std::max<std::size_t>(state.failures, 1U);
    state.retry_after_ms = 0;  // Retry the exact idempotent request immediately.
}

}  // namespace gs::hub
