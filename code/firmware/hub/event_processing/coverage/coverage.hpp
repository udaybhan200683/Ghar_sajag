// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module H04 Hub coverage
// @requirements F08, E01, E03
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// CoverageTracker owns contact and fault state for required nodes. Optional nodes should not invalidate
// unrelated routines. Its current/reasons methods describe the present moment; they do not reconstruct
// whether the entire morning was observable. Store interval history before making that stronger claim.

#pragma once

#include "gs/domain.hpp"
#include "gs/protocol.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gs::hub {

enum class SensorCoverageEvidenceState : std::uint8_t {
    Unknown = 0,
    Covered = 1,
    Fault = 2,
};

enum class SensorCoverageReason : std::uint8_t {
    None = 0,
    QualifiedSensing = 1,
    SensorFault = 2,
    ObservationGap = 3,
    SourceRestart = 4,
};

// Source-ordered sensing evidence. The caller supplies a confirmation time
// only after validating the source report and its clock semantics. Contact or
// event receive time is not a substitute for this evidence.
struct SensorCoverageEvidence {
    SensorCoverageEvidenceState state{SensorCoverageEvidenceState::Unknown};
    SensorCoverageReason reason{SensorCoverageReason::None};
    std::uint64_t source_generation{0};
    std::uint64_t report_sequence{0};
    EpochSeconds confirmed_at{0};
    EpochSeconds valid_until{0};
    // Latest conservative UTC bound for the start of the last qualified
    // continuous interval. Existing 0x800 checkpoints stored a later point
    // confirmation here; decoding that value remains conservative because it
    // can only shorten the interval credited to history.
    EpochSeconds last_good_continuous_since_at{0};
    EpochSeconds last_good_valid_until{0};
};

struct NodeHealth {
    EpochSeconds last_contact{0};
    std::uint16_t battery_mv{0};
    // Retained for old checkpoint decoding. New updates use ordered evidence.
    bool sensor_fault{false};
    std::optional<SensorCoverageEvidence> sensor_evidence;
};

class CoverageTracker {
public:
    // lease_seconds is retained for legacy checkpoint compatibility. Current
    // sensing eligibility uses the explicit evidence interval instead.
    explicit CoverageTracker(EpochSeconds lease_seconds = NodeProtocolPolicy::coverage_after_seconds);
    void require_node(const std::string& node_id);
    void forget_node(const std::string& node_id);
    // @requirements F08, E01, E03
    // Refresh contact telemetry only. It cannot establish sensing coverage or
    // clear a reported sensor fault.
    void observe(const std::string& node_id, EpochSeconds at, std::uint16_t battery_mv = 0);
    // Called only after current-source authentication and validation. Evidence
    // is ordered by source generation and report sequence; stale recovery
    // reports cannot replace a newer fault or unknown state.
    bool observe_sensor_evidence(const std::string& node_id,
                                 const SensorCoverageEvidence& evidence);
    // A newer durably allocated Node session fences old reports immediately.
    // Preserve known faults and last-good history while coverage waits for a
    // fresh report from the replacement source generation.
    void source_generation_started(const std::string& node_id,
                                   std::uint64_t source_generation);
    // @requirements F08, E01, E03
    // Calculate present required-node coverage; this is not full-window coverage history (G03).
    CoverageState current(EpochSeconds now) const;
    // Full-window evidence requires one authenticated continuous interval from
    // every required Node. Point status, contact and last-good history alone
    // do not qualify a window.
    bool covers_interval(EpochSeconds begin, EpochSeconds end) const;
    std::optional<EpochSeconds> continuous_since(EpochSeconds now) const;
    std::vector<std::string> reasons(EpochSeconds now) const;
    std::optional<SensorCoverageEvidence> sensor_evidence(
        const std::string& node_id) const;

private:
    friend class HubCheckpointCodec;
    EpochSeconds lease_seconds_;
    std::set<std::string> required_nodes_;
    std::map<std::string, NodeHealth> health_;
};

}  // namespace gs::hub
