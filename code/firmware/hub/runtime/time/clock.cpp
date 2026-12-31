// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module H03 Hub time
// @requirements F04, F08, E03, E06
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// Use estimate only with a monotonic value from the same continuity epoch as the anchor. A wall-time
// correction is not a reason to jump a monotonic timeout. An expired or missing anchor prevents absence
// inference until trusted time is restored; the reference is not itself a network time client.

#include "runtime/time/clock.hpp"
#include "gs/logging.hpp"

#include <algorithm>
#include <limits>

namespace gs::hub {

void TrustedClock::anchor(EpochSeconds server_time, Milliseconds monotonic_ms,
                          std::uint32_t uncertainty_s,
                          std::optional<std::uint32_t> drift_bound_ppm,
                          std::optional<Milliseconds> maximum_anchor_age_ms) {
    GS_TRACE(gs::log::Category::Hub, "H03", "anchor.enter", "-");
    if (server_time <= 0 || monotonic_ms < 0 ||
        (maximum_anchor_age_ms && *maximum_anchor_age_ms < 0)) {
        anchored_ = false;
        return;
    }
    anchored_ = true;
    anchor_time_ = server_time;
    anchor_monotonic_ms_ = monotonic_ms;
    anchor_uncertainty_s_ = uncertainty_s;
    drift_bound_ppm_ = drift_bound_ppm;
    maximum_anchor_age_ms_ = maximum_anchor_age_ms;
}

// @requirements F04, F08, E03, E06
// Advance a trusted anchor using elapsed time and uncertainty; do not treat a missing anchor as a
// valid date.
TimeEstimate TrustedClock::estimate(Milliseconds monotonic_ms) const {
    GS_TRACE(gs::log::Category::Hub, "H03", "estimate.enter", "-");
    if (!anchored_ || monotonic_ms < anchor_monotonic_ms_) return {};
    const auto elapsed_ms = static_cast<std::uint64_t>(
        monotonic_ms - anchor_monotonic_ms_);
    if (maximum_anchor_age_ms_ &&
        elapsed_ms > static_cast<std::uint64_t>(*maximum_anchor_age_ms_))
        return {0, 0, TimeTrust::Expired};
    // A mapping without both a measured drift bound and an explicit freshness
    // horizon is useful only at its authenticated anchor. Treating either
    // missing bound as an indefinitely usable mapping would overstate source
    // time after sleep, outage or restart.
    if (elapsed_ms != 0 && (!drift_bound_ppm_ || !maximum_anchor_age_ms_))
        return {};

    std::uint64_t drift_seconds = 0;
    if (drift_bound_ppm_) {
        constexpr std::uint64_t kMillisecondsPerSecond = 1000;
        constexpr std::uint64_t kPartsPerMillion = 1000000;
        const auto ppm = static_cast<std::uint64_t>(*drift_bound_ppm_);
        constexpr auto kDriftDenominator =
            kMillisecondsPerSecond * kPartsPerMillion;
        if (ppm != 0 && elapsed_ms >
                (std::numeric_limits<std::uint64_t>::max() -
                 (kDriftDenominator - 1U)) / ppm)
            return {};
        const auto numerator = elapsed_ms * ppm;
        drift_seconds = numerator / kDriftDenominator +
            (numerator % kDriftDenominator != 0 ? 1U : 0U);
    }

    const auto elapsed_seconds = elapsed_ms / 1000U;
    if (elapsed_seconds > static_cast<std::uint64_t>(
            std::numeric_limits<EpochSeconds>::max() - anchor_time_)) return {};
    const auto center = anchor_time_ + static_cast<EpochSeconds>(elapsed_seconds);
    const auto uncertainty = static_cast<std::uint64_t>(anchor_uncertainty_s_) +
        drift_seconds;
    if (uncertainty > static_cast<std::uint64_t>(
            std::numeric_limits<EpochSeconds>::max()) ||
        center < std::numeric_limits<EpochSeconds>::min() +
            static_cast<EpochSeconds>(uncertainty) ||
        center > std::numeric_limits<EpochSeconds>::max() -
            static_cast<EpochSeconds>(uncertainty)) return {};
    TimeEstimate result{center - static_cast<EpochSeconds>(uncertainty),
                        center + static_cast<EpochSeconds>(uncertainty),
                        TimeTrust::Trusted};
    return result;
}

// @requirements F04, F08, E03, E06
// Gate absence inference on time trust and maximum uncertainty, rather than the existence of any wall-
// clock value.
bool TrustedClock::valid_for_absence(Milliseconds monotonic_ms, std::uint32_t max_uncertainty_s) const {
    GS_TRACE(gs::log::Category::Hub, "H03", "valid_for_absence.enter", "-");
    const auto value = estimate(monotonic_ms);
    if (value.trust != TimeTrust::Trusted) return false;
    const auto width = static_cast<std::uint64_t>(value.latest) -
        static_cast<std::uint64_t>(value.earliest);
    return width <= 2U * static_cast<std::uint64_t>(max_uncertainty_s);
}

}  // namespace gs::hub
