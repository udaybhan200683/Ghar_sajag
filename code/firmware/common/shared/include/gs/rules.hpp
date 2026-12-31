// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module S02 Deterministic rules core
// @requirements F04, F05, F06, F08, F09, F10, E06, NFR-01
// The core consumes DomainEvent values only. It has no GPIO, radio, storage, network or UI dependency.

#pragma once

#include "gs/domain.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gs {

enum class RuleSignalKind {
    UnexpectedDoorOpen,
    DoorLeftOpen,
    DoorClosedAfterLongOpen,
    DaytimeInactivity,
    MorningRoutineCompleted,
    UnusualNightBathroomActivity,
    UnusualNightCommonActivity,
    PostDoorInactivity,
    MissingMorningActivity
};

enum class RuleTone { Expected, Concern };

struct DoorEpisode {
    std::string source_id;
    std::string physical_device_id;
    // Keep the original opening and current timer anchor independently: a
    // close resolution can remain outstanding after the post-door anchor moves.
    std::string opening_event_id;
    std::string anchor_event_id;
    std::string last_event_id;
    EpochSeconds anchor_at{0};
    // Timer eligibility is separate from the selected incident: an open/close
    // observation with unknown source time remains recoverable without letting
    // an epoch-zero anchor fire a continued-open or post-door deadline.
    bool timer_anchor_trusted{false};
    EpochSeconds observed_at{0};
    std::uint64_t last_origin_session{0};
    std::uint64_t last_sequence{0};
    std::uint8_t enrollment_slot{0xff};
    std::uint32_t enrollment_generation{0};
    std::uint32_t replaced_enrollment_generation{0};
    std::array<std::uint8_t,32> owner_binding_digest{};
    bool open{false};
    bool alerted{false};
    // True for activity proved after the close, or while positive activity
    // exists whose source-time order cannot safely establish absence.
    bool activity_seen{false};
};

struct ActivityRuleState {
    // Anchor used when the monitoring period begins before any activity has been observed. This lets
    // the inactivity rule detect "no activity at all for X hours" without depending on a GPIO event.
    std::optional<EpochSeconds> monitoring_started_at;
    std::optional<EpochSeconds> last_activity_at;
    // Timestamp may be preserved for chronology when it is not based on
    // authenticated Hub time. Timer-driven inactivity must ignore it until a
    // trusted observation re-establishes the anchor.
    bool last_activity_time_trusted{true};
    std::string last_activity_event_id;
    std::optional<EpochSeconds> door_opened_at;
    std::string door_open_event_id;
    bool door_left_open_alerted{false};
    bool inactivity_alerted{false};

    // Configurable household routine state.
    bool morning_started{false};
    bool morning_bathroom_seen{false};
    bool morning_kitchen_seen{false};
    bool morning_completed{false};
    std::optional<EpochSeconds> morning_started_at;
    // Locations accepted for the current generic sequence, persisted with the
    // Hub checkpoint so a reboot cannot lose partial required-step progress.
    std::vector<std::string> morning_seen_locations;

    std::uint16_t night_bathroom_visits{0};
    std::uint16_t night_common_visits{0};
    std::optional<EpochSeconds> last_night_bathroom_at;
    std::optional<EpochSeconds> last_night_common_at;
    bool night_bathroom_alerted{false};
    bool night_common_alerted{false};
    bool night_window_active{false};

    std::optional<EpochSeconds> door_closed_at;
    // A positive motion observation after close, or an observation with
    // unresolved order, makes a post-door no-activity conclusion ineligible.
    bool post_door_activity_seen{false};
    bool post_door_inactivity_alerted{false};

    // Selected only by the semantic candidate checkpoint.
    bool independent_doors{false};
    static constexpr std::size_t maximum_door_sources = 10;
    std::vector<DoorEpisode> door_episodes;
    // Round-robin cursors are selected in the same authenticated checkpoint as
    // their timer latches. A newly due/reused slot cannot continually jump the
    // older due sources in its class.
    std::uint8_t next_open_timer_slot{0};
    std::uint8_t next_post_door_timer_slot{0};
    std::optional<EpochSeconds> last_indoor_motion_at;
};

struct RuleEvaluationContext {
    HomeMode mode{HomeMode::Home};
    CoverageState coverage{CoverageState::Covered};
    bool clock_trusted{true};
    std::uint8_t enrollment_slot{0xff};
    std::uint32_t enrollment_generation{0};
    std::array<std::uint8_t,32> owner_binding_digest{};
    std::int8_t reusable_door_slot{-1};
};

struct RuleSignalDecision {
    RuleSignalKind kind{RuleSignalKind::DaytimeInactivity};
    RuleTone tone{RuleTone::Concern};
    std::string stable_key;
    std::string reason;
    EpochSeconds duration_seconds{0};
    bool create{false};
    bool resolves_prior{false};
};

class RulesCore {
public:
    // One activity event can emit one morning completion and two independent
    // night threshold decisions. A timer pass can emit three independently
    // anchored decisions. Runtime admission relies on this bounded batch.
    static constexpr std::size_t maximum_decisions_per_call = 3;
    static bool activity_admission_ready(const ActivityRuleState&, const DomainEvent&,
                                         RuleEvaluationContext = {});

    static bool event_overlaps_window(const DomainEvent& event, const RoutineConfig& config);
    static void apply_event(RoutineState& state, const RoutineConfig& config, const DomainEvent& event);
    static IncidentDecision evaluate_deadline(
        RoutineState& state,
        const RoutineConfig& config,
        EpochSeconds now,
        bool clock_trusted);

    // Start/restart the observation anchor without inventing a sensor event. The hub calls this when
    // monitoring becomes eligible (for example after boot/config/coverage establishment).
    static void start_activity_monitor(ActivityRuleState& state, EpochSeconds at);

    // Generic activity policy used by simulation and, later, ESP32-backed hub adapters. local_minute is
    // supplied by the trusted-time adapter so the pure rule engine does not own a timezone library.
    static std::vector<RuleSignalDecision> apply_activity_event(
        ActivityRuleState& state,
        const ActivityRuleConfig& config,
        const DomainEvent& event,
        std::uint16_t local_minute,
        RuleEvaluationContext context = {});

    // Timer-driven checks for a door left open and daytime inactivity. Callers persist/route returned
    // decisions; the core only owns deterministic state transitions.
    static std::vector<RuleSignalDecision> evaluate_activity_timers(
        ActivityRuleState& state,
        const ActivityRuleConfig& config,
        EpochSeconds now,
        std::uint16_t local_minute,
        RuleEvaluationContext context = {},
        std::optional<EpochSeconds> continuous_coverage_since = std::nullopt);

    static bool minute_in_window(std::uint16_t minute, std::uint16_t start, std::uint16_t end);
};

}  // namespace gs
