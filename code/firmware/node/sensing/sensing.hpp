// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module N01 Node sensing
// @requirements F05, F09
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// The constructor selects motion or reed semantics. sample is called with a raw level and elapsed
// milliseconds. Keep GPIO inversion and electrical pull configuration in the adapter. Do not read a PIR
// high level at boot as a newly observed person. The debounce clock and sensor warm-up are different
// responsibilities.

#pragma once

#include "gs/domain.hpp"
#include "gs/protocol.hpp"

#include <optional>

namespace gs::node {

struct SensingEvidencePolicy {
    std::optional<Milliseconds> stabilization_ms;
    std::optional<Milliseconds> maximum_sample_gap_ms;
    std::optional<Milliseconds> report_validity_ms;
};
// One owner, no timers/writes/network. A qualified electrical sensing path is
// not proof of optical coverage, occupancy or personal safety.
class SensingEvidenceProducer {
public:
    explicit SensingEvidenceProducer(SensingEvidencePolicy policy = {}) : policy_(policy) {}
    bool configured() const;
    void sample(Milliseconds now, bool ready, bool explicit_fault, bool observation_gap);
    void sleep_completed(Milliseconds entered, Milliseconds woke, bool capture_preserved);
    SensingEvidenceReport report() const { return report_; }
private:
    SensingEvidencePolicy policy_;
    SensingEvidenceReport report_;
    Milliseconds last_sample_{-1};
    Milliseconds ready_since_{-1};
};

class QualifiedInput {
public:
    QualifiedInput(EventKind active_kind, std::optional<EventKind> inactive_kind,
                   Milliseconds debounce_ms, Milliseconds minimum_retrigger_ms);

    // @requirements F05, F09
    // Qualify an electrical transition using debounce/retrigger clocks; the GPIO adapter supplies polarity
    // and warm-up handling.
    std::optional<EventKind> sample(bool raw_level, Milliseconds now_ms);
    bool stable_level() const { return stable_level_; }
    // Sleep only after the input has qualified low and the existing minimum-
    // retrigger window has elapsed.
    bool safe_for_sleep(Milliseconds now_ms) const;

private:
    EventKind active_kind_;
    std::optional<EventKind> inactive_kind_;
    Milliseconds debounce_ms_;
    Milliseconds minimum_retrigger_ms_;
    bool initialized_{false};
    bool raw_level_{false};
    bool stable_level_{false};
    Milliseconds raw_since_ms_{0};
    Milliseconds last_emit_ms_{-1};
};

}  // namespace gs::node
