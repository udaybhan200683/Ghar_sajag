// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module S01 Shared contracts
// @requirements F01, E02, E06, E07, NFR-08
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// Contracts are the shared vocabulary across languages. Field names and event identity require explicit
// adapters; the C++ enum spelling is not the JSON wire spelling. The current contracts check validates
// source structure, so add producer/consumer golden payload tests before relying on schema compatibility.

#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gs {

using EpochSeconds = std::int64_t;
using Milliseconds = std::int64_t;

// Current retirement-report wire contract can carry this many exact keys.
// Inventory may be larger only after a separately versioned/chunked protocol.
inline constexpr std::size_t kMaxNodeRetirementKeys = 32U;

enum class EventKind {
    Motion,
    DoorOpen,
    DoorClosed,
    OkPressed,
    CallFamily,
    Heartbeat,
    PrivacyOn,
    PrivacyOff,
    Gap,
    MotionSummary
};

enum class SensorType { Unknown, Pir, Reed, Button, Heartbeat, System };
enum class AckClass { Durable, ReceivedVolatile, DiscardedPolicy, Rejected };
enum class HomeMode { Home, Away, Paused, Visitor, Privacy };
enum class CoverageState { Covered, Unknown, Fault };
enum class IncidentKind { MissingMorningActivity, CallFamily, Connectivity, Storage };
enum class IncidentState { Open, Claimed, Acknowledged, Resolved, RouteExhausted };

struct EventKey {
    std::string source_id;
    std::uint64_t session_id{0};
    std::uint64_t sequence{0};
    // Set by authenticated Hub admission. It keeps replacement hardware
    // distinct when the same logical room and local boot counters are reused.
    std::string physical_device_id;

    EventKey() = default;
    EventKey(std::string source, std::uint64_t session, std::uint64_t seq,
             std::string physical = {})
        : source_id(std::move(source)), session_id(session), sequence(seq),
          physical_device_id(std::move(physical)) {}

    std::string str() const {
        if (physical_device_id.empty())
            return source_id + ":" + std::to_string(session_id) + ":" +
                   std::to_string(sequence);
        return "p" + std::to_string(physical_device_id.size()) + ":" +
               physical_device_id + "n" + std::to_string(source_id.size()) +
               ":" + source_id + "s" + std::to_string(session_id) +
               "q" + std::to_string(sequence);
    }

    bool operator<(const EventKey& other) const {
        if (physical_device_id != other.physical_device_id)
            return physical_device_id < other.physical_device_id;
        if (source_id != other.source_id) return source_id < other.source_id;
        if (session_id != other.session_id) return session_id < other.session_id;
        return sequence < other.sequence;
    }
};

struct DomainEvent {
    EventKey key;
    EventKind kind{EventKind::Heartbeat};
    std::string location;
    Milliseconds monotonic_ms{0};
    EpochSeconds occurred_at{0};
    EpochSeconds received_at{0};
    std::uint32_t uncertainty_s{0};
    std::uint16_t battery_mv{0};
    bool is_test{false};
    SensorType sensor_type{SensorType::Unknown};
    std::int16_t rssi_dbm{0};
    // A separate immutable business event for observations after the first
    // motion of an episode. The first motion keeps its own event identity.
    struct MotionAggregate {
        std::uint32_t additional_count{0};
        Milliseconds first_ms{0};
        Milliseconds last_ms{0};
    };
    std::optional<MotionAggregate> motion_aggregate{std::nullopt};
};

inline bool valid_motion_aggregate(const DomainEvent::MotionAggregate& value) {
    return value.additional_count > 0 && value.first_ms >= 0 &&
           value.last_ms >= value.first_ms;
}

inline bool is_ordinary_motion(EventKind kind) {
    return kind == EventKind::Motion || kind == EventKind::MotionSummary;
}

struct RoutineConfig {
    std::string window_id;
    EpochSeconds start_at{0};
    EpochSeconds end_at{0};
    EpochSeconds grace_end_at{0};
    std::set<std::string> qualifying_locations;
    bool enabled{true};
};

struct RoutineState {
    std::string window_id;
    bool activity_seen{false};
    bool explicit_ok{false};
    bool missing_incident_created{false};
    CoverageState coverage{CoverageState::Unknown};
    HomeMode mode{HomeMode::Home};
    std::vector<std::string> evidence_ids;
};

struct IncidentDecision {
    IncidentKind kind{IncidentKind::MissingMorningActivity};
    std::string stable_key;
    std::string reason;
    bool create{false};
};

struct NodeConfig {
    std::uint32_t version{0};
    std::string node_id;
    std::string location;
    bool pir_enabled{false};
    bool reed_enabled{false};
    std::uint32_t heartbeat_seconds{60};
};

// A household-selected location in the morning activity policy. Its position
// in ActivityRuleConfig::morning_steps is its configured order; optional steps
// may be absent.
struct MorningRoutineStep {
    std::string location;
    bool enabled{true};
    bool required{true};
};

// Per-household behaviour policy. These values are versioned configuration, not transport constants.
// Defaults are safe starting values for a newly provisioned home and may be changed by an authorised
// family/caregiver through Settings.
struct ActivityRuleConfig {
    // All household/person-specific values are desired configuration. Defaults only seed a new home;
    // deterministic rule decisions always consume the currently applied configuration.
    bool quiet_hours_enabled{true};
    std::uint16_t quiet_start_minute{60};
    std::uint16_t quiet_end_minute{300};
    EpochSeconds door_open_timeout_seconds{2 * 60 * 60};

    bool daytime_inactivity_enabled{true};
    std::uint16_t daytime_start_minute{8 * 60};
    std::uint16_t daytime_end_minute{21 * 60};
    EpochSeconds daytime_inactivity_seconds{3 * 60 * 60};

    bool morning_sequence_enabled{true};
    std::uint16_t morning_start_minute{6 * 60};
    std::uint16_t morning_end_minute{11 * 60};
    EpochSeconds morning_sequence_window_seconds{4 * 60 * 60};
    // Empty preserves the established v1 Bedroom -> Bathroom+Kitchen policy
    // for stored/older configuration. Newer policy can select any enrolled
    // motion locations without changing rule code.
    bool morning_sequence_strict_order{false};
    std::vector<MorningRoutineStep> morning_steps;
    std::string morning_bedroom_location{"room1"};
    std::string morning_bathroom_location{"bathroom"};
    std::string morning_kitchen_location{"kitchen"};

    bool night_activity_enabled{true};
    std::uint16_t night_start_minute{22 * 60};
    std::uint16_t night_end_minute{6 * 60};
    std::string night_bathroom_location{"bathroom"};
    std::uint16_t night_bathroom_visit_threshold{4};
    std::string night_common_location{"common"};
    std::uint16_t night_common_visit_threshold{4};
    EpochSeconds night_visit_merge_seconds{5 * 60};

    bool post_door_inactivity_enabled{true};
    EpochSeconds post_door_inactivity_seconds{2 * 60 * 60};
};

struct HomeConfig {
    std::uint32_t version{0};
    std::string home_id;
    std::string timezone;
    HomeMode mode{HomeMode::Home};
    RoutineConfig morning;
    ActivityRuleConfig activity_rules;
};

inline bool is_business_event(EventKind kind) {
    return kind != EventKind::Heartbeat;
}

inline bool is_activity(EventKind kind) {
    return kind == EventKind::Motion || kind == EventKind::DoorOpen || kind == EventKind::DoorClosed;
}

inline bool is_passive_sensor_event(EventKind kind) {
    return is_activity(kind) || kind == EventKind::MotionSummary;
}

}  // namespace gs
