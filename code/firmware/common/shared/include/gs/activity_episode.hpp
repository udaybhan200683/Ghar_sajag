// Portable, deterministic C3 motion-episode state. Platform code owns time,
// sensing qualification, durable admission, scheduling, and acknowledgement.
#pragma once

#include "gs/domain.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace gs::activity {

enum class SensorSemantics : std::uint8_t {
    Unknown,
    QualifiedPirMotion,
    ReedTransition,
    ExplicitAction
};

enum class ObservationMode : std::uint8_t {
    QualifiedRaw,
    PreprocessedActivity
};

enum class TimestampSemantics : std::uint8_t {
    Unavailable,
    MonotonicMilliseconds
};

enum class CoverageCapability : std::uint8_t {
    Unavailable,
    ExplicitState
};

enum class DeliverySemantics : std::uint8_t {
    Unknown,
    DurableBeforeSend
};

enum class ObservationKind : std::uint8_t {
    QualifiedMotion,
    CoverageTransition,
    ImportantIndependentEvent
};

enum class ObservationDisposition : std::uint8_t {
    FirstEventRequired,
    RepeatAggregated,
    RejectedUninitialized,
    RejectedSourceMismatch,
    RejectedSensorSemantics,
    RejectedInputMode,
    RejectedObservationKind,
    RejectedTimestamp,
    RejectedDelayedObservation,
    RejectedCoverageClaim,
    RejectedOutOfOrder,
    RequiresStandaloneAdmission
};

// A local, immutable-at-initialization description of one source instance.
// Unknown reporting and retention values stay explicit; they are not inferred
// from the presence of a positive activity observation.
struct ActivityCapabilities {
    std::string source_id;
    SensorSemantics sensor_semantics{SensorSemantics::Unknown};
    ObservationMode input_mode{ObservationMode::QualifiedRaw};
    TimestampSemantics timestamp_semantics{TimestampSemantics::Unavailable};
    std::uint32_t timestamp_resolution_ms{0};
    CoverageCapability coverage{CoverageCapability::Unavailable};
    std::optional<Milliseconds> expected_report_interval_ms;
    std::optional<Milliseconds> freshness_limit_ms;
    std::optional<Milliseconds> offline_retention_ms;
    DeliverySemantics delivery{DeliverySemantics::Unknown};

    bool structurally_valid() const;
};

// AP-C schema v1 intentionally represents only the already-qualified C3
// baseline. AP-E must provide evidence before another timing policy is added.
struct ActivityConfiguration {
    static constexpr std::uint16_t current_version = 1;
    std::uint16_t version{current_version};
    Milliseconds connected_quiet_ms{30000};
    Milliseconds connected_max_ms{120000};
    Milliseconds outage_idle_ms{1800000};

    bool valid() const;
};

// Views are consumed synchronously. The first-admission handshake copies only
// its bounded room value until the Node owner confirms durable admission.
struct ActivityObservation {
    std::string_view source_id;
    std::string_view room;
    ObservationKind kind{ObservationKind::QualifiedMotion};
    ObservationMode mode{ObservationMode::QualifiedRaw};
    Milliseconds occurred_ms{-1};
    Milliseconds received_ms{-1};
    std::optional<std::uint32_t> uncertainty_ms;
    CoverageState coverage{CoverageState::Unknown};
};

class ActivityEpisode {
public:
    static constexpr Milliseconds quiet_ms = 30000;
    static constexpr Milliseconds max_ms = 120000;
    static constexpr Milliseconds offline_idle_ms = 1800000;
    // Preserve the existing Hub night-visit boundary inside a longer outage
    // aggregation. This is not a timer deadline: it is checked on a real
    // qualified observation, so sleeping Nodes do not wake just to split an
    // otherwise quiet episode.
    static constexpr Milliseconds visit_merge_ms = 5 * 60 * 1000;
    struct Summary {
        std::string room;
        DomainEvent::MotionAggregate aggregate;
        // Boot/session generation that owns aggregate.first_ms/last_ms.
        // Zero means legacy/unknown provenance; these values are never UTC.
        std::uint64_t source_generation{0};
        // Sequence of the durable first Motion in source_generation. Zero is
        // retained only for a legacy checkpoint that predates this association.
        std::uint64_t first_motion_sequence{0};
        std::optional<ActivityPolicyBinding> policy{std::nullopt};
    };
    // Bounded state suitable for an authenticated recovery checkpoint. Source
    // monotonic values are meaningful only in the boot that produced them.
    struct Checkpoint {
        std::string room;
        Milliseconds started_ms{-1};
        Milliseconds first_repeat_ms{-1};
        Milliseconds last_ms{-1};
        std::uint32_t repeats{0};
        bool outage{false};
        std::optional<Summary> pending;
        // Generation for started_ms/first_repeat_ms/last_ms. A pending
        // summary carries its own generation because a prior pending summary
        // may coexist with a first Motion from a later boot.
        std::uint64_t source_generation{0};
        std::uint64_t first_motion_sequence{0};
        std::optional<ActivityPolicyBinding> policy{std::nullopt};
    };
    bool needs_first(std::string_view room, Milliseconds now_ms, bool outage);
    void note_first(std::string_view room, Milliseconds now_ms, bool outage);
    void note_repeat(Milliseconds now_ms);
    void poll(Milliseconds now_ms, bool outage);
    bool initialize(ActivityCapabilities capabilities,
                    ActivityConfiguration configuration = {});
    void set_source_generation(std::uint64_t generation) {
        current_source_generation_ = generation;
    }
    // Effective prospectively at receipt of an authenticated policy update.
    // Close the old-policy episode on real observations already represented;
    // never relabel its endpoints with the new policy.
    bool set_policy(std::optional<ActivityPolicyBinding> policy,
                    bool force_episode_boundary = false);
    const std::optional<ActivityPolicyBinding>& policy() const { return current_policy_; }
    ObservationDisposition observe(const ActivityObservation& observation,
                                   bool outage,
                                   bool standalone_fallback = false);
    bool confirm_first_after_durable_admission(
        const ActivityObservation& observation, bool outage);
    bool confirm_first_after_durable_admission(
        const ActivityObservation& observation, bool outage, const EventKey& key,
        std::optional<ActivityPolicyBinding> policy);
    const std::optional<Summary>& pending() const { return pending_; }
    Checkpoint checkpoint() const;
    // Reboot invalidates the source monotonic epoch. Keep the retained repeat
    // count, but make its absolute and relative occurrence bounds unknown.
    bool restore_after_restart(const Checkpoint& checkpoint);
    Milliseconds next_deadline_ms() const;
    void summary_committed() { pending_.reset(); ++summaries_; }
    std::uint64_t coalesced() const { return coalesced_; }
    std::uint64_t omitted() const { return omitted_; }
    std::uint64_t summaries() const { return summaries_; }

private:
    void close();
    ObservationDisposition validate(const ActivityObservation& observation) const;
    bool same_pending_first(const ActivityObservation& observation) const;
    std::string room_;
    Milliseconds started_ms_{-1};
    Milliseconds first_repeat_ms_{-1};
    Milliseconds last_ms_{-1};
    std::uint32_t repeats_{0};
    bool outage_{false};
    std::optional<Summary> pending_;
    std::uint64_t coalesced_{0};
    std::uint64_t omitted_{0};
    std::uint64_t summaries_{0};
    bool initialized_{false};
    std::uint64_t current_source_generation_{0};
    std::uint64_t active_source_generation_{0};
    std::uint64_t active_first_motion_sequence_{0};
    std::optional<ActivityPolicyBinding> current_policy_{std::nullopt};
    std::optional<ActivityPolicyBinding> active_policy_{std::nullopt};
    ActivityCapabilities capabilities_{};
    ActivityConfiguration configuration_{};
    bool pending_first_valid_{false};
    std::string pending_first_room_;
    Milliseconds pending_first_ms_{-1};
    std::optional<std::uint32_t> pending_first_uncertainty_ms_;
    CoverageState pending_first_coverage_{CoverageState::Unknown};
};

}  // namespace gs::activity
