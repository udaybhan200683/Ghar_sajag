// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module H04 Hub coverage
// @requirements F08, E01, E03
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// CoverageTracker owns contact and fault state for required nodes. Optional nodes should not invalidate
// unrelated routines. Its current/reasons methods describe the present moment; they do not reconstruct
// whether the entire morning was observable. Store interval history before making that stronger claim.

#include "event_processing/coverage/coverage.hpp"
#include "gs/logging.hpp"

#include <algorithm>

namespace gs::hub {
namespace {
const char* evidence_reason(SensorCoverageReason reason) {
    switch (reason) {
        case SensorCoverageReason::QualifiedSensing: return "qualified_sensing";
        case SensorCoverageReason::SensorFault: return "sensor_fault";
        case SensorCoverageReason::ObservationGap: return "observation_gap";
        case SensorCoverageReason::SourceRestart: return "source_restart";
        case SensorCoverageReason::None: return "unspecified";
    }
    return "invalid";
}
}

CoverageTracker::CoverageTracker(EpochSeconds lease_seconds) : lease_seconds_(lease_seconds) {
    GS_TRACE(gs::log::Category::Hub, "H04", "CoverageTracker.enter", "-");}

void CoverageTracker::require_node(const std::string& node_id) {
    GS_TRACE(gs::log::Category::Hub, "H04", "require_node.enter", "-");
    required_nodes_.insert(node_id);
}

void CoverageTracker::forget_node(const std::string& node_id) {
    required_nodes_.erase(node_id);
    health_.erase(node_id);
}

// @requirements F08, E01, E03
// Refresh contact telemetry; a heartbeat must not erase an explicit sensor fault.
void CoverageTracker::observe(const std::string& node_id, EpochSeconds at, std::uint16_t battery_mv) {
    GS_TRACE(gs::log::Category::Hub, "H04", "observe.enter", "-");
    if (at <= 0) return;
    auto& value = health_[node_id];
    if (at < value.last_contact) return;
    value.last_contact = at;
    value.battery_mv = battery_mv;
}

bool CoverageTracker::observe_sensor_evidence(
    const std::string& node_id, const SensorCoverageEvidence& evidence) {
    GS_TRACE(gs::log::Category::Hub, "H04", "observe_sensor_evidence.enter", "-");
    if (node_id.empty() || evidence.source_generation == 0 ||
        evidence.report_sequence == 0 || evidence.confirmed_at < 0 ||
        (evidence.confirmed_at == 0 && evidence.valid_until != 0) ||
        static_cast<unsigned>(evidence.state) >
            static_cast<unsigned>(SensorCoverageEvidenceState::Fault) ||
        static_cast<unsigned>(evidence.reason) >
            static_cast<unsigned>(SensorCoverageReason::SourceRestart) ||
        evidence.reason == SensorCoverageReason::None ||
        (evidence.state == SensorCoverageEvidenceState::Covered &&
         (evidence.reason != SensorCoverageReason::QualifiedSensing ||
          evidence.valid_until < evidence.confirmed_at ||
          (evidence.confirmed_at > 0 &&
           (evidence.last_good_continuous_since_at <= 0 ||
            evidence.last_good_continuous_since_at > evidence.confirmed_at)))) ||
        (evidence.state == SensorCoverageEvidenceState::Fault &&
         evidence.reason != SensorCoverageReason::SensorFault)) return false;

    auto& node = health_[node_id];
    if (node.sensor_evidence) {
        const auto& prior = *node.sensor_evidence;
        if (evidence.source_generation < prior.source_generation ||
            (evidence.source_generation == prior.source_generation &&
             evidence.report_sequence <= prior.report_sequence) ||
            (evidence.state == SensorCoverageEvidenceState::Covered &&
             evidence.confirmed_at > 0 && prior.confirmed_at > 0 &&
             evidence.confirmed_at < prior.confirmed_at)) return false;
    }

    auto accepted = evidence;
    if (accepted.state == SensorCoverageEvidenceState::Covered && accepted.confirmed_at > 0 &&
        accepted.last_good_continuous_since_at > 0) {
        accepted.last_good_valid_until = accepted.valid_until;
    } else {
        accepted.last_good_continuous_since_at = node.sensor_evidence
            ? node.sensor_evidence->last_good_continuous_since_at : 0;
        accepted.last_good_valid_until = node.sensor_evidence
            ? node.sensor_evidence->last_good_valid_until : 0;
    }
    node.sensor_fault = accepted.state == SensorCoverageEvidenceState::Fault;
    node.sensor_evidence = accepted;
    return true;
}

void CoverageTracker::source_generation_started(
    const std::string& node_id, std::uint64_t source_generation) {
    if (node_id.empty() || source_generation == 0) return;
    auto found = health_.find(node_id);
    if (found == health_.end() || !found->second.sensor_evidence ||
        source_generation <= found->second.sensor_evidence->source_generation) return;

    auto& node = found->second;
    auto& evidence = *node.sensor_evidence;
    const auto last_good_continuous_since_at = evidence.last_good_continuous_since_at;
    const auto last_good_valid_until = evidence.last_good_valid_until;
    if (evidence.state == SensorCoverageEvidenceState::Fault) {
        // A Node restart is not evidence that a previously reported sensor
        // fault was repaired. Keep the fault visible until a newer explicit
        // sensing report resolves it.
        evidence.source_generation = source_generation;
        evidence.report_sequence = 0;
        evidence.last_good_continuous_since_at = last_good_continuous_since_at;
        evidence.last_good_valid_until = last_good_valid_until;
        node.sensor_fault = true;
        return;
    }

    evidence = SensorCoverageEvidence{};
    evidence.state = SensorCoverageEvidenceState::Unknown;
    evidence.reason = SensorCoverageReason::SourceRestart;
    evidence.source_generation = source_generation;
    evidence.last_good_continuous_since_at = last_good_continuous_since_at;
    evidence.last_good_valid_until = last_good_valid_until;
    node.sensor_fault = false;
}

bool CoverageTracker::covers_interval(EpochSeconds begin, EpochSeconds end) const {
    if (begin <= 0 || end < begin || required_nodes_.empty()) return false;
    for (const auto& node_id : required_nodes_) {
        const auto found = health_.find(node_id);
        if (found == health_.end() || !found->second.sensor_evidence) return false;
        const auto& evidence = *found->second.sensor_evidence;
        if (evidence.state != SensorCoverageEvidenceState::Covered ||
            evidence.confirmed_at <= 0 || evidence.valid_until < end ||
            evidence.last_good_continuous_since_at <= 0 ||
            evidence.last_good_continuous_since_at > begin) return false;
    }
    return true;
}

std::optional<EpochSeconds> CoverageTracker::continuous_since(EpochSeconds now) const {
    if (required_nodes_.empty()) return std::nullopt;
    EpochSeconds latest_start = 0;
    for (const auto& node_id : required_nodes_) {
        const auto found = health_.find(node_id);
        if (found == health_.end() || !found->second.sensor_evidence) return std::nullopt;
        const auto& evidence = *found->second.sensor_evidence;
        if (evidence.state != SensorCoverageEvidenceState::Covered ||
            evidence.confirmed_at <= 0 || now < evidence.confirmed_at ||
            now > evidence.valid_until || evidence.last_good_continuous_since_at <= 0 ||
            evidence.last_good_continuous_since_at > evidence.confirmed_at) return std::nullopt;
        latest_start = std::max(latest_start, evidence.last_good_continuous_since_at);
    }
    return latest_start > 0 ? std::optional<EpochSeconds>(latest_start) : std::nullopt;
}

// @requirements F08, E01, E03
// Calculate present required-node coverage; this is not full-window coverage history (G03).
CoverageState CoverageTracker::current(EpochSeconds now) const {
    GS_TRACE(gs::log::Category::Hub, "H04", "current.enter", "-");
    // Explicit fault evidence is independent of link freshness. Unknown
    // contact for another required Node cannot hide it.
    for (const auto& node : required_nodes_) {
        const auto it = health_.find(node);
        if (it != health_.end() &&
            (it->second.sensor_fault ||
             (it->second.sensor_evidence &&
              it->second.sensor_evidence->state ==
                  SensorCoverageEvidenceState::Fault))) return CoverageState::Fault;
    }
    for (const auto& node : required_nodes_) {
        const auto it = health_.find(node);
        if (it == health_.end() || !it->second.sensor_evidence ||
            it->second.sensor_evidence->state != SensorCoverageEvidenceState::Covered ||
            it->second.sensor_evidence->confirmed_at <= 0 ||
            now < it->second.sensor_evidence->confirmed_at ||
            now > it->second.sensor_evidence->valid_until) {
            return CoverageState::Unknown;
        }
    }
    return CoverageState::Covered;
}

std::vector<std::string> CoverageTracker::reasons(EpochSeconds now) const {
    GS_TRACE(gs::log::Category::Hub, "H04", "reasons.enter", "-");
    std::vector<std::string> result;
    for (const auto& node : required_nodes_) {
        const auto it = health_.find(node);
        if (it != health_.end() &&
            (it->second.sensor_fault ||
             (it->second.sensor_evidence &&
              it->second.sensor_evidence->state ==
                  SensorCoverageEvidenceState::Fault))) result.push_back(node + ":sensor_fault");
        else if (it == health_.end() || !it->second.sensor_evidence)
            result.push_back(node + ":coverage_unverified");
        else if (it->second.sensor_evidence->state ==
                     SensorCoverageEvidenceState::Unknown)
            result.push_back(node + ":coverage_" +
                evidence_reason(it->second.sensor_evidence->reason));
        else if (it->second.sensor_evidence->state == SensorCoverageEvidenceState::Covered &&
                 it->second.sensor_evidence->confirmed_at == 0)
            result.push_back(node + ":coverage_time_unknown");
        else if (it->second.sensor_evidence->state ==
                     SensorCoverageEvidenceState::Covered &&
                 (now < it->second.sensor_evidence->confirmed_at ||
                  now > it->second.sensor_evidence->valid_until)) result.push_back(node + ":coverage_expired");
    }
    return result;
}

std::optional<SensorCoverageEvidence> CoverageTracker::sensor_evidence(
    const std::string& node_id) const {
    const auto found = health_.find(node_id);
    if (found == health_.end()) return std::nullopt;
    return found->second.sensor_evidence;
}

}  // namespace gs::hub
