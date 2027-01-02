// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module N02 Node radio
// @requirements E01, E02, NFR-04
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// The pending transmission queue owns retry timing but does not own physical RF. A caller asks next_due,
// transmits through an adapter, then reports the transport result. Only an application acknowledgement
// with the expected event identity may retire retained business data. Call this component from one owner,
// not directly from concurrent radio callbacks.

#pragma once

#include "gs/domain.hpp"
#include "gs/protocol.hpp"
#include "gs/activity_episode.hpp"
#include "communication/radio/node_radio.hpp"
#include "storage/node_store.hpp"

#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gs::transport {
struct NodeTimeAnchor;
}

namespace gs::node {

struct NodeRuntimeStats {
    std::uint32_t record_calls{0};
    std::uint32_t accepted{0};
    std::uint32_t store_full{0};
    std::uint32_t tx_queue_full{0};
    std::uint32_t dropped_motion{0};
    std::uint32_t priority_rejected{0};
    std::uint32_t durable_acks{0};
    std::uint32_t volatile_acks{0};
};

struct NodeRuntimeRecoveryState {
    std::string node_id;
    std::uint64_t prior_boot_session{0};
    std::vector<DomainEvent> retained;
    std::vector<PendingTx> pending;
    bool gap_marker_required{false};
    std::uint32_t retirement_epoch{0};
    std::uint64_t durable_admission_highwater{0};
    std::uint64_t report_generation{0};
    std::optional<activity::ActivityEpisode::Checkpoint> activity_episode;
};

struct NodeSourceClockPolicy {
    // Both values require product/clock characterization. Missing either one
    // keeps absolute event occurrence unknown beyond an exact anchor instant.
    std::optional<std::uint32_t> drift_bound_ppm;
    std::optional<Milliseconds> maximum_anchor_age_ms;
};

struct MappedNodeOccurrence {
    EpochSeconds occurred_at{0};
    std::uint32_t uncertainty_s{0};
};

enum class NodeInventoryMode : std::uint8_t {
    LegacyCoupled,
    IndependentTxWindowCandidate,
    FlashJournalCandidate,
};

class NodeRuntime {
public:
    NodeRuntime(std::string node_id, std::uint64_t session_id,
                std::size_t journal_capacity = 32, std::size_t tx_capacity = 32,
                NodeInventoryMode inventory_mode = NodeInventoryMode::LegacyCoupled,
                NodeInventory* inventory = nullptr);
    // @requirements E01, E02, NFR-04
    // Allocate one exact identity into the bounded retained inventory. Only
    // the explicit candidate mode refills a smaller radio window from retained
    // business rows; legacy mode keeps its coupled admission contract.
    std::optional<EventKey> record(EventKind kind, const std::string& location,
                                   Milliseconds monotonic_ms, EpochSeconds occurred_at,
                                   std::uint32_t uncertainty_s = 0, std::uint16_t battery_mv = 0,
                                   bool is_test = false, SensorType sensor_type = SensorType::Unknown,
                                   std::int16_t rssi_dbm = 0,
                                   std::optional<DomainEvent::MotionAggregate> motion_aggregate = std::nullopt,
                                   bool map_source_time = true,
                                   std::optional<ActivityEpisodeBinding> activity_episode = std::nullopt);
    // A source-clock policy is usable only when supplied with measured/approved
    // drift and freshness bounds. The default deliberately leaves time unknown.
    void configure_source_clock(NodeSourceClockPolicy policy);
    std::optional<MappedNodeOccurrence> source_occurrence(Milliseconds at) { return map_occurrence_time(at); }
    bool observe_hub_time_anchor(const transport::NodeTimeAnchor& anchor,
                                 std::uint64_t authenticated_transport_session,
                                 Milliseconds health_request_sent_ms,
                                 Milliseconds anchor_received_ms);
    void begin_authenticated_time_session(std::uint64_t transport_session);
    void begin_health_time_exchange(std::uint64_t sequence, Milliseconds sent_ms);
    bool source_clock_configured() const {
        return source_clock_policy_.drift_bound_ppm.has_value() &&
            source_clock_policy_.maximum_anchor_age_ms.has_value() &&
            *source_clock_policy_.maximum_anchor_age_ms > 0;
    }
    // @requirements E01, E02, NFR-04
    // Apply the explicit acknowledgement policy; resident check-in and caregiver acknowledgement remain
    // separate concepts.
    bool acknowledge(const EventKey& key, AckClass ack, Milliseconds now_ms = 0);
    std::optional<DomainEvent> next_transmission(Milliseconds now_ms);
    // Typed wire contract for the eventual ESP-NOW/other physical adapter.
    std::optional<NodeMessage> next_message(Milliseconds now_ms);
    // Platform code updates cumulative counters; the semantic wire message then
    // carries them with the next event/heartbeat.
    void set_power_telemetry(const NodePowerTelemetry& power) { power_telemetry_ = power; }
    const std::optional<NodePowerTelemetry>& power_telemetry() const { return power_telemetry_; }
    void transport_result(const EventKey& key, bool accepted_by_radio, Milliseconds now_ms);
    // Owner-only snapshot for bounded admission diagnostics.
    enum MotionAdmissionBlock : unsigned {
        AuthenticationNotReady = 1U << 0,
        SecurityPhaseActive = 1U << 1,
        RadioRestorePending = 1U << 2,
        MaintenanceActive = 1U << 3,
        RadioCapacity = 1U << 4,  // Kept for legacy diagnostics; journaled motion may buffer behind the window.
        StoreCapacity = 1U << 5,
        IdentityOrGeneration = 1U << 6,
        RetirementCapacity = 1U << 7,
    };
    unsigned motion_admission_blocks() const {
        unsigned blocks = 0;
        if (inventory_mode_ == NodeInventoryMode::LegacyCoupled &&
            !radio_.can_enqueue(EventKind::Motion)) blocks |= RadioCapacity;
        if (!store_.can_append(EventKind::Motion)) blocks |= StoreCapacity;
        if (retirement_population_size() >= retirement_capacity_)
            blocks |= RetirementCapacity;
        if (!motion_identity_available()) blocks |= IdentityOrGeneration;
        return blocks;
    }
    bool motion_identity_available() const {
        return session_id_ != 0 && session_id_ != std::numeric_limits<std::uint64_t>::max() &&
            next_sequence_ != std::numeric_limits<std::uint64_t>::max() &&
            report_generation_ != std::numeric_limits<std::uint64_t>::max() &&
            pending_generation_ != std::numeric_limits<std::uint64_t>::max();
    }
    bool can_admit_motion() const {
        if (inventory_mode_ == NodeInventoryMode::LegacyCoupled &&
            !radio_.can_enqueue(EventKind::Motion)) return false;
        return store_.can_append(EventKind::Motion) &&
            retirement_population_size() < retirement_capacity_ &&
            motion_identity_available();
    }
    std::size_t retirement_population() const { return retirement_population_size(); }
    std::uint64_t session_generation() const { return session_id_; }
    std::size_t persisted() const { return store_.size(); }
    std::size_t retained_capacity() const { return store_.capacity(); }
    std::size_t pending() const { return radio_.pending(); }
    std::size_t radio_capacity() const { return radio_.capacity(); }
    bool gap_marker_required() const { return store_.gap_marker_required(); }
    // The existing owner records admission outages without inventing an event.
    void note_observation_gap() { store_.restore_gap_marker(true); }
    std::uint64_t next_sequence() const { return next_sequence_; }
    std::optional<EventKey> oldest_pending_key() const { return radio_.oldest_key(); }
    bool has_pending_key(const EventKey& key) const { return radio_.contains(key); }
    std::optional<Milliseconds> next_retry_deadline() const { return radio_.next_due_at(); }
    void set_outage_profile(bool enabled, Milliseconds now_ms) {
        radio_.set_outage_profile(enabled, now_ms);
    }
    bool outage_profile() const { return radio_.outage_profile(); }
    const NodeRuntimeStats& stats() const { return stats_; }
    const NodeRadioStats& radio_stats() const { return radio_.stats(); }
    NodeRuntimeRecoveryState recovery_snapshot() const;
    NodeRuntimeRecoveryState recovery_metadata() const;
    void set_activity_episode_checkpoint(
        std::optional<activity::ActivityEpisode::Checkpoint> checkpoint);
    const std::optional<activity::ActivityEpisode::Checkpoint>&
    activity_episode_checkpoint() const { return activity_episode_checkpoint_; }
    bool restore_flash_inventory(const NodeRuntimeRecoveryState&, Milliseconds now_ms);
    // Re-select durable state after a transient flash/NVS operation failure,
    // reconcile the bounded TX window, and preserve any coverage-gap marker.
    bool recover_flash_inventory(Milliseconds now_ms);
    // Set only from an authenticated Hub epoch offer. Persist the following
    // recovery_snapshot before creating or sending a retirement report.
    bool set_retirement_epoch(std::uint32_t epoch);
    std::uint64_t pending_generation() const { return pending_generation_; }
    // Only a fresh runtime with a strictly newer authenticated boot session
    // may restore prior event identities. Target flash commit is separate.
    bool restore_recovery(const NodeRuntimeRecoveryState& state, Milliseconds now_ms);

private:
    void refill_transmit_window(Milliseconds now_ms);
    std::size_t retirement_population_size() const;
    std::optional<MappedNodeOccurrence> map_occurrence_time(
        Milliseconds source_monotonic_ms);
    std::optional<MappedNodeOccurrence> map_summary_latest_occurrence(
        Milliseconds first_source_monotonic_ms,
        Milliseconds last_source_monotonic_ms);

    std::string node_id_;
    std::uint64_t session_id_;
    std::uint64_t authenticated_time_session_id_{0};
    NodeSourceClockPolicy source_clock_policy_;
    std::optional<std::uint64_t> time_request_sequence_;
    Milliseconds time_request_sent_ms_{0};
    Milliseconds source_clock_valid_until_ms_{0};
    Milliseconds source_clock_highest_ms_{-1};
    bool source_clock_anchor_valid_{false};
    std::uint64_t source_clock_anchor_health_sequence_{0};
    std::uint64_t source_clock_anchor_hub_generation_{0};
    Milliseconds source_clock_anchor_node_ms_{0};
    std::int64_t source_clock_anchor_utc_ms_{0};
    std::uint64_t source_clock_anchor_uncertainty_ms_{0};
    NodeInventoryMode inventory_mode_;
    std::size_t retirement_capacity_;
    std::uint64_t next_sequence_{1};
    std::uint64_t durable_admission_highwater_{0};
    std::uint64_t report_generation_{1};
    std::uint64_t pending_generation_{1};
    std::optional<activity::ActivityEpisode::Checkpoint> activity_episode_checkpoint_;
    std::uint32_t retirement_epoch_{0};
    NodeStore store_;
    NodeRadio radio_;
    std::optional<NodePowerTelemetry> power_telemetry_;
    NodeRuntimeStats stats_;
};

}  // namespace gs::node
