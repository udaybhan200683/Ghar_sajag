// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module N01 Node sensing
// @requirements F05, F09
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// The constructor selects motion or reed semantics. sample is called with a raw level and elapsed
// milliseconds. Keep GPIO inversion and electrical pull configuration in the adapter. Do not read a PIR
// high level at boot as a newly observed person. The debounce clock and sensor warm-up are different
// responsibilities.

#include "sensing/sensing.hpp"
#include "gs/logging.hpp"
#include <limits>

namespace gs::node {

bool SensingEvidenceProducer::configured() const {
    return policy_.stabilization_ms && *policy_.stabilization_ms >= 0 &&
        policy_.maximum_sample_gap_ms && *policy_.maximum_sample_gap_ms > 0 &&
        policy_.report_validity_ms && *policy_.report_validity_ms > 0;
}
void SensingEvidenceProducer::sample(Milliseconds now, bool ready, bool fault, bool gap) {
    if (now < 0) return;
    const bool discontinuity = last_sample_ >= 0 && now < last_sample_;
    const bool missed = configured() && last_sample_ >= 0 && !discontinuity &&
        now - last_sample_ > *policy_.maximum_sample_gap_ms;
    const bool prior_fault = report_.state == SensingState::Fault;
    last_sample_ = now;
    report_.confirmed_ms = static_cast<std::uint64_t>(now);
    report_.valid_until_ms = report_.confirmed_ms;
    report_.confirmed_at = report_.valid_until = 0;
    if (fault) {
        ready_since_ = -1;
        report_.state = SensingState::Fault;
        report_.reason = SensingReason::SensorFault;
    } else if (!configured() || !ready || gap || missed || discontinuity) {
        ready_since_ = -1;
        report_.state = prior_fault ? SensingState::Fault : SensingState::Unknown;
        report_.reason = prior_fault ? SensingReason::SensorFault :
            discontinuity ? SensingReason::ClockDiscontinuity :
            (gap || missed) ? SensingReason::ObservationGap :
            !configured() ? SensingReason::Unconfigured : SensingReason::Stabilizing;
    } else {
        if (ready_since_ < 0) ready_since_ = now;
        report_.continuous_since_ms = static_cast<std::uint64_t>(ready_since_);
        if (now - ready_since_ < *policy_.stabilization_ms) {
            report_.state = prior_fault ? SensingState::Fault : SensingState::Unknown;
            report_.reason = prior_fault ? SensingReason::SensorFault : SensingReason::Stabilizing;
        } else if (now <= std::numeric_limits<Milliseconds>::max() - *policy_.report_validity_ms) {
            report_.state = SensingState::Covered;
            report_.reason = SensingReason::Qualified;
            report_.valid_until_ms = static_cast<std::uint64_t>(now + *policy_.report_validity_ms);
        } else {
            report_.state = SensingState::Unknown;
            report_.reason = SensingReason::ClockDiscontinuity;
        }
    }
    if (report_.state != SensingState::Covered) report_.continuous_since_ms = report_.confirmed_ms;
}
void SensingEvidenceProducer::sleep_completed(Milliseconds entered, Milliseconds woke,
                                             bool capture_preserved) {
    if (entered < 0 || woke < entered || last_sample_ < 0 || entered < last_sample_ ||
        !capture_preserved || (configured() && entered - last_sample_ > *policy_.maximum_sample_gap_ms)) {
        sample(woke, false, false, true);
        return;
    }
    // The platform asserts continuous powered input capture over this interval;
    // sleep itself is not a sample gap. Wake still requires the next real sample.
    last_sample_ = woke;
}

QualifiedInput::QualifiedInput(EventKind active_kind, std::optional<EventKind> inactive_kind,
                               Milliseconds debounce_ms, Milliseconds minimum_retrigger_ms)
    : active_kind_(active_kind),
      inactive_kind_(inactive_kind),
      debounce_ms_(debounce_ms),
      minimum_retrigger_ms_(minimum_retrigger_ms) {
    GS_TRACE(gs::log::Category::Node, "N01", "QualifiedInput.enter", "-");}

// @requirements F05, F09
// Qualify an electrical transition using debounce/retrigger clocks; the GPIO adapter supplies polarity
// and warm-up handling.
std::optional<EventKind> QualifiedInput::sample(bool raw_level, Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Node, "N01", "sample.enter", "-");
    if (!initialized_) {
        initialized_ = true;
        raw_level_ = raw_level;
        stable_level_ = raw_level;
        raw_since_ms_ = now_ms;
        return std::nullopt;
    }
    if (raw_level != raw_level_) {
        raw_level_ = raw_level;
        raw_since_ms_ = now_ms;
        return std::nullopt;
    }
    if (raw_level_ == stable_level_ || now_ms - raw_since_ms_ < debounce_ms_) return std::nullopt;

    stable_level_ = raw_level_;
    if (last_emit_ms_ >= 0 && now_ms - last_emit_ms_ < minimum_retrigger_ms_) return std::nullopt;
    if (stable_level_) {
        last_emit_ms_ = now_ms;
        return active_kind_;
    }
    if (inactive_kind_) {
        last_emit_ms_ = now_ms;
        return inactive_kind_;
    }
    return std::nullopt;
}

bool QualifiedInput::safe_for_sleep(Milliseconds now_ms) const {
    if (now_ms < 0 || !initialized_ || raw_level_ || stable_level_) return false;
    if (now_ms < raw_since_ms_ || now_ms - raw_since_ms_ < debounce_ms_) return false;
    return last_emit_ms_ < 0 ||
           (now_ms >= last_emit_ms_ && now_ms - last_emit_ms_ >= minimum_retrigger_ms_);
}

}  // namespace gs::node
