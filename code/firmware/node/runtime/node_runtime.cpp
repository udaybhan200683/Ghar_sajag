// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module N02 Node radio
// @requirements E01, E02, NFR-04
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// The pending transmission queue owns retry timing but does not own physical RF. A caller asks next_due,
// transmits through an adapter, then reports the transport result. Only an application acknowledgement
// with the expected event identity may retire retained business data. Call this component from one owner,
// not directly from concurrent radio callbacks.

#include "node_runtime.hpp"
#include "firmware/common/transport/data_plane_codec.hpp"
#include "gs/logging.hpp"
#include "gs/protocol.hpp"

#include <utility>
#include <algorithm>
#include <limits>
#include <set>

namespace gs::node {
namespace {
bool same_event(const DomainEvent& left, const DomainEvent& right) {
    return left.key.source_id == right.key.source_id &&
           left.key.physical_device_id == right.key.physical_device_id &&
           left.key.session_id == right.key.session_id &&
           left.key.sequence == right.key.sequence &&
           left.kind == right.kind && left.location == right.location &&
           left.monotonic_ms == right.monotonic_ms &&
           left.occurred_at == right.occurred_at &&
           left.received_at == right.received_at &&
           left.uncertainty_s == right.uncertainty_s &&
           left.battery_mv == right.battery_mv && left.is_test == right.is_test &&
           left.sensor_type == right.sensor_type && left.rssi_dbm == right.rssi_dbm &&
           left.motion_aggregate.has_value() == right.motion_aggregate.has_value() &&
           (!left.motion_aggregate ||
            (left.motion_aggregate->additional_count == right.motion_aggregate->additional_count &&
             left.motion_aggregate->first_ms == right.motion_aggregate->first_ms &&
             left.motion_aggregate->last_ms == right.motion_aggregate->last_ms)) &&
           left.activity_episode.has_value() == right.activity_episode.has_value() &&
           (!left.activity_episode ||
            same_activity_episode_binding(*left.activity_episode,
                                          *right.activity_episode));
}
}

NodeRuntime::NodeRuntime(std::string node_id, std::uint64_t session_id,
                         std::size_t journal_capacity, std::size_t tx_capacity,
                         NodeInventoryMode inventory_mode, NodeInventory* inventory)
    : node_id_(std::move(node_id)),
      session_id_(session_id),
      inventory_mode_(inventory_mode),
      retirement_capacity_(std::max(inventory ? inventory->capacity() : journal_capacity, tx_capacity)),
      store_(journal_capacity, inventory),
      radio_(tx_capacity) {
    GS_TRACE(gs::log::Category::Node, "N00", "NodeRuntime.enter", "-");}

void NodeRuntime::configure_source_clock(NodeSourceClockPolicy policy) {
    source_clock_policy_ = policy;
    source_clock_anchor_valid_ = false;
    time_request_sequence_.reset();
}

void NodeRuntime::begin_authenticated_time_session(std::uint64_t session) {
    if (session == authenticated_time_session_id_) return;
    authenticated_time_session_id_ = session;
    source_clock_anchor_valid_ = false;
    source_clock_anchor_health_sequence_ = 0;
    source_clock_anchor_hub_generation_ = 0;
    time_request_sequence_.reset();
}

void NodeRuntime::begin_health_time_exchange(std::uint64_t sequence, Milliseconds sent_ms) {
    time_request_sequence_.reset();
    if (sent_ms < source_clock_highest_ms_) source_clock_anchor_valid_ = false;
    source_clock_highest_ms_ = std::max(source_clock_highest_ms_, sent_ms);
    if (authenticated_time_session_id_ && sequence && sent_ms >= 0 &&
        sequence > source_clock_anchor_health_sequence_) {
        time_request_sequence_ = sequence;
        time_request_sent_ms_ = sent_ms;
    }
}

bool NodeRuntime::observe_hub_time_anchor(const transport::NodeTimeAnchor& anchor,
        std::uint64_t session, Milliseconds sent_ms, Milliseconds received_ms) {
    if (!source_clock_configured() || !session ||
        session != authenticated_time_session_id_ || anchor.node_session_id != session ||
        !time_request_sequence_ || anchor.health_sequence != *time_request_sequence_ ||
        sent_ms != time_request_sent_ms_ || sent_ms < 0 ||
        !anchor.hub_boot_generation || anchor.hub_utc_sample <= 0 ||
        anchor.hub_boot_generation < source_clock_anchor_hub_generation_) return false;
    if (received_ms < sent_ms || received_ms < source_clock_highest_ms_) {
        // A local monotonic discontinuity invalidates the old mapping. Consume
        // the exact exchange as well; a later authenticated exchange must
        // establish a fresh anchor before absolute occurrences become usable.
        source_clock_anchor_valid_ = false;
        time_request_sequence_.reset();
        return false;
    }
    // Consume this exact response even when its bounds are unusable.
    time_request_sequence_.reset();
    source_clock_highest_ms_ = received_ms;
    const auto rtt = static_cast<std::uint64_t>(received_ms - sent_ms);
    const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    if (anchor.remaining_validity_ms <= rtt ||
        anchor.hub_utc_sample > std::numeric_limits<std::int64_t>::max() / 1000 ||
        rtt > limit - 1000 || anchor.hub_uncertainty_ms > limit - rtt - 1000)
        return false;
    const auto lifetime = std::min<std::uint64_t>(anchor.remaining_validity_ms - rtt,
        static_cast<std::uint64_t>(*source_clock_policy_.maximum_anchor_age_ms));
    if (lifetime > static_cast<std::uint64_t>(std::numeric_limits<Milliseconds>::max() - received_ms))
        return false;
    // At receipt the authority sample lies somewhere within the entire RTT.
    // Include whole-second sample quantization; no symmetric-delay assumption.
    source_clock_anchor_node_ms_ = received_ms;
    source_clock_anchor_utc_ms_ = anchor.hub_utc_sample * 1000;
    source_clock_anchor_uncertainty_ms_ = anchor.hub_uncertainty_ms + rtt + 1000;
    source_clock_valid_until_ms_ = received_ms + static_cast<Milliseconds>(lifetime);
    source_clock_anchor_health_sequence_ = anchor.health_sequence;
    source_clock_anchor_hub_generation_ = anchor.hub_boot_generation;
    source_clock_anchor_valid_ = true;
    return true;
}

std::optional<MappedNodeOccurrence> NodeRuntime::map_occurrence_time(Milliseconds at) {
    if (!source_clock_anchor_valid_ || !source_clock_configured() ||
        at < source_clock_anchor_node_ms_ || at >= source_clock_valid_until_ms_)
        return std::nullopt;
    const auto elapsed = static_cast<std::uint64_t>(at - source_clock_anchor_node_ms_);
    const auto ppm = static_cast<std::uint64_t>(*source_clock_policy_.drift_bound_ppm);
    const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    if (ppm && elapsed > (limit - 999999) / ppm) return std::nullopt;
    const auto drift = (elapsed * ppm + 999999) / 1000000;
    if (elapsed > limit - static_cast<std::uint64_t>(source_clock_anchor_utc_ms_) ||
        drift > limit - source_clock_anchor_uncertainty_ms_) return std::nullopt;
    const auto utc = source_clock_anchor_utc_ms_ + static_cast<std::int64_t>(elapsed);
    const auto uncertainty = source_clock_anchor_uncertainty_ms_ + drift;
    // Domain timestamps are integral seconds; round uncertainty outward.
    const auto seconds = uncertainty / 1000 + (uncertainty % 1000 != 0) + 1;
    if (seconds > 24U * 60U * 60U ||
        static_cast<std::uint64_t>(utc) <= uncertainty) return std::nullopt;
    return MappedNodeOccurrence{utc / 1000, static_cast<std::uint32_t>(seconds)};
}

std::optional<MappedNodeOccurrence> NodeRuntime::map_summary_latest_occurrence(
        Milliseconds first_at, Milliseconds last_at) {
    if (first_at < 0 || last_at < first_at) return std::nullopt;
    const auto first = map_occurrence_time(first_at);
    const auto last = map_occurrence_time(last_at);
    if (!first || !last) return std::nullopt;

    // A MotionSummary keeps both source-monotonic endpoints in its aggregate,
    // while occurred_at timestamps the latest represented observation. Map
    // both endpoints to reject an incomplete anchor span, then retain the
    // latest endpoint's own outward-rounded uncertainty. An uncertainty range
    // spanning the whole summary would make a known positive latest event
    // unusable at a rule boundary even when that endpoint is well inside it.
    return last;
}

// @requirements E01, E02, NFR-04
// Create one identity and retain before enqueue; failed enqueue can strand the stored event until a
// refill adapter is added (G05).
std::optional<EventKey> NodeRuntime::record(EventKind kind, const std::string& location,
                                            Milliseconds monotonic_ms, EpochSeconds occurred_at,
                                            std::uint32_t uncertainty_s, std::uint16_t battery_mv,
                                            bool is_test, SensorType sensor_type, std::int16_t rssi_dbm,
                                            std::optional<DomainEvent::MotionAggregate> motion_aggregate,
                                            bool map_source_time,
                                            std::optional<ActivityEpisodeBinding> activity_episode) {
    GS_TRACE(gs::log::Category::Node, "N00", "record.enter", "-");
    ++stats_.record_calls;
    if (inventory_mode_ == NodeInventoryMode::FlashJournalCandidate &&
        !store_.healthy()) {
        if (!recover_flash_inventory(monotonic_ms)) return std::nullopt;
        std::uint64_t highwater = 0;
        if (!store_.admission_highwater(session_id_, highwater)) return std::nullopt;
        if (highwater >= next_sequence_) {
            if (highwater == std::numeric_limits<std::uint64_t>::max())
                return std::nullopt;
            next_sequence_ = highwater + 1;
            durable_admission_highwater_ = highwater;
        }
    }
    if ((kind == EventKind::MotionSummary) != motion_aggregate.has_value() ||
        (motion_aggregate && !valid_motion_aggregate(*motion_aggregate)) ||
        session_id_ == 0 || session_id_ == std::numeric_limits<std::uint64_t>::max() ||
        next_sequence_ == std::numeric_limits<std::uint64_t>::max() ||
        report_generation_ == std::numeric_limits<std::uint64_t>::max() ||
        pending_generation_ == std::numeric_limits<std::uint64_t>::max()) return std::nullopt;
    // Keep the per-session admitted prefix contiguous. The Hub uses the
    // authenticated retirement high-water as a boundary, so failed local
    // admission must not consume a sequence and create an unreported gap.
    EventKey key{node_id_, session_id_, next_sequence_};
    if (activity_episode) {
        if (kind == EventKind::Motion) {
            if (activity_episode->source_generation == 0)
                activity_episode->source_generation = session_id_;
            if (activity_episode->first_motion_sequence == 0)
                activity_episode->first_motion_sequence = key.sequence;
            if (activity_episode->source_generation != key.session_id ||
                activity_episode->first_motion_sequence != key.sequence ||
                !valid_activity_episode_binding(*activity_episode)) return std::nullopt;
        } else if (kind == EventKind::MotionSummary) {
            if (activity_episode->source_generation > key.session_id ||
                !valid_activity_episode_binding(*activity_episode)) return std::nullopt;
        } else {
            return std::nullopt;
        }
    }
    const auto resolved_sensor = sensor_type == SensorType::Unknown ? sensor_type_for(kind) : sensor_type;
    if (occurred_at == 0 && map_source_time) {
        const auto mapped = kind == EventKind::MotionSummary && motion_aggregate
            ? map_summary_latest_occurrence(motion_aggregate->first_ms,
                                            motion_aggregate->last_ms)
            : map_occurrence_time(monotonic_ms);
        if (mapped) {
            occurred_at = mapped->occurred_at;
            uncertainty_s = mapped->uncertainty_s;
        }
    }
    DomainEvent event{key, kind, location, monotonic_ms, occurred_at, occurred_at,
                      uncertainty_s, battery_mv, is_test, resolved_sensor, rssi_dbm,
                      motion_aggregate, std::move(activity_episode)};
    if (!valid_event_activity_binding(event)) return std::nullopt;
    if (retirement_population_size() >= retirement_capacity_) {
        if (is_business_event(kind)) store_.restore_gap_marker(true);
        ++stats_.store_full;
        if (is_ordinary_motion(kind)) ++stats_.dropped_motion;
        else ++stats_.priority_rejected;
        GS_ERROR(gs::log::Category::Storage, "N00", "record.failed",
                 "retirement_report_capacity");
        return std::nullopt;
    }
    // Preserve the legacy coupled admission contract unless the explicitly
    // selected candidate mode can durably recover a business row outside the
    // bounded TX window. Nonbusiness traffic has no retained row to refill it.
    const bool can_buffer_behind_window = is_business_event(kind) &&
        inventory_mode_ != NodeInventoryMode::LegacyCoupled;
    if (!can_buffer_behind_window && !radio_.can_enqueue(kind)) {
        if (is_business_event(kind)) store_.restore_gap_marker(true);
        ++stats_.tx_queue_full;
        if (is_ordinary_motion(kind)) ++stats_.dropped_motion;
        else ++stats_.priority_rejected;
        GS_ERROR(gs::log::Category::Radio, "N00", "record.failed", "tx_queue_full");
        return std::nullopt;
    }
    bool stored = store_.append(event);
    if (!stored && inventory_mode_ == NodeInventoryMode::FlashJournalCandidate &&
        !store_.healthy() && recover_flash_inventory(monotonic_ms)) {
        // A lost root-publication reply can leave this exact identity selected
        // even though append returned false. Treat only a byte-for-byte
        // canonical match as accepted; otherwise retry the same identity.
        bool identity_found = false;
        bool exact_match = false;
        for (std::size_t i = 0; i < store_.size(); ++i) {
            DomainEvent selected;
            if (!store_.read_at(i, selected)) break;
            if (selected.key.source_id == key.source_id &&
                selected.key.session_id == key.session_id &&
                selected.key.sequence == key.sequence) {
                identity_found = true;
                exact_match = same_event(selected, event);
                break;
            }
        }
        if (store_.healthy()) stored = identity_found ? exact_match : store_.append(event);
    }
    if (!stored) {
        ++stats_.store_full;
        if (is_ordinary_motion(kind)) ++stats_.dropped_motion;
        else ++stats_.priority_rejected;
        GS_ERROR(gs::log::Category::Storage, "N00", "record.failed", "node_journal_full");
        return std::nullopt;
    }
    // Recovery may already have selected this exact just-published identity.
    // Advance once, preserving the contiguous admission prefix.
    next_sequence_ = std::max(next_sequence_, key.sequence + 1);
    durable_admission_highwater_ = key.sequence;
    ++report_generation_;
    ++pending_generation_;
    if (is_business_event(kind) &&
        inventory_mode_ != NodeInventoryMode::LegacyCoupled) {
        refill_transmit_window(monotonic_ms);
    } else if (!radio_.enqueue(event, monotonic_ms)) {
        // Single-owner preflight makes this defensive path unexpected, but
        // preserve the store/radio invariant if capacities ever diverge.
        (void)store_.acknowledge(key, AckClass::DiscardedPolicy);
        ++stats_.tx_queue_full;
        if (is_ordinary_motion(kind)) ++stats_.dropped_motion;
        else ++stats_.priority_rejected;
        GS_ERROR(gs::log::Category::Radio, "N00", "record.failed", "tx_queue_full");
        return std::nullopt;
    }
    ++stats_.accepted;
    return key;
}

// @requirements E01, E02, NFR-04
// Apply the explicit acknowledgement policy; resident check-in and caregiver acknowledgement remain
// separate concepts.
bool NodeRuntime::acknowledge(const EventKey& key, AckClass ack, Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Node, "N00", "acknowledge.enter", "-");
    if (inventory_mode_ == NodeInventoryMode::FlashJournalCandidate &&
        !store_.healthy() && !recover_flash_inventory(now_ms)) return false;
    const bool is_pending = radio_.contains(key);
    // Durable/policy ACKs remove any kind. A volatile ACK can remove only a
    // nonbusiness message. Refuse the operation before queue mutation if the
    // report generation could not be advanced.
    const auto before = radio_.pending_snapshot();
    const auto item = std::find_if(before.begin(), before.end(), [&key](const PendingTx& value) {
        return value.event.key.source_id == key.source_id &&
               value.event.key.session_id == key.session_id &&
               value.event.key.sequence == key.sequence;
    });
    const bool will_remove = is_pending && ack != AckClass::Rejected &&
        !(item != before.end() && is_business_event(item->event.kind) &&
          ack == AckClass::ReceivedVolatile);
    const bool business_removal = will_remove && item != before.end() &&
        is_business_event(item->event.kind);
    if (business_removal && !store_.contains(key)) return false;
    if (will_remove && (report_generation_ == std::numeric_limits<std::uint64_t>::max() ||
                        pending_generation_ == std::numeric_limits<std::uint64_t>::max()))
        return false;
    // Persistent inventory retirement must finish before releasing its TX copy.
    bool retired_by_recovery = false;
    if (business_removal && !store_.acknowledge(key, ack)) {
        if (inventory_mode_ != NodeInventoryMode::FlashJournalCandidate ||
            store_.healthy() || !recover_flash_inventory(now_ms)) return false;
        if (ack == AckClass::Durable && !store_.contains(key)) {
            // The authenticated selected root proves that an earlier response-
            // lost retirement was committed. Recovery already removed its TX
            // copy, so report the exact ACK as completed without a second row.
            retired_by_recovery = true;
        } else if (!store_.acknowledge(key, ack)) return false;
    }
    if (retired_by_recovery) {
        if (stats_.durable_acks != std::numeric_limits<std::uint32_t>::max())
            ++stats_.durable_acks;
        return !store_.contains(key) && !radio_.contains(key);
    }
    const bool radio_removed = radio_.apply_ack(key, ack);
    if (radio_removed) {
        ++report_generation_;
        ++pending_generation_;
    }
    if (ack == AckClass::ReceivedVolatile) {
        ++stats_.volatile_acks;
        if (inventory_mode_ != NodeInventoryMode::LegacyCoupled &&
            radio_removed) refill_transmit_window(now_ms);
        return radio_removed;
    }
    const bool store_removed = business_removal || store_.acknowledge(key, ack);
    if (ack == AckClass::Durable && radio_removed && store_removed) ++stats_.durable_acks;
    if (inventory_mode_ != NodeInventoryMode::LegacyCoupled &&
        radio_removed && (store_removed || !business_removal))
        refill_transmit_window(now_ms);
    return radio_removed && (store_removed || ack == AckClass::DiscardedPolicy);
}

std::optional<DomainEvent> NodeRuntime::next_transmission(Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Node, "N00", "next_transmission.enter", "-");
    if (inventory_mode_ == NodeInventoryMode::FlashJournalCandidate &&
        !store_.healthy() && !recover_flash_inventory(now_ms)) return std::nullopt;
    if (!store_.healthy()) return std::nullopt;
    return radio_.next_due(now_ms);
}

std::optional<NodeMessage> NodeRuntime::next_message(Milliseconds now_ms) {
    const auto event = next_transmission(now_ms);
    if (!event.has_value()) return std::nullopt;
    auto message = node_message_from_event(*event);
    message.power = power_telemetry_;
    return message;
}

void NodeRuntime::transport_result(const EventKey& key, bool accepted_by_radio, Milliseconds now_ms) {
    GS_TRACE(gs::log::Category::Node, "N00", "transport_result.enter", "-");
    radio_.record_transport_result(key, accepted_by_radio, now_ms);
}

NodeRuntimeRecoveryState NodeRuntime::recovery_snapshot() const {
    auto retained=store_.retained_snapshot();
    if (!store_.healthy()) return {}; // never publish a partial inventory
    return {node_id_, session_id_, std::move(retained),
            radio_.pending_snapshot(), store_.gap_marker_required(), retirement_epoch_,
            durable_admission_highwater_, report_generation_,
            activity_episode_checkpoint_};
}

NodeRuntimeRecoveryState NodeRuntime::recovery_metadata() const {
    return {node_id_, session_id_, {}, {}, store_.gap_marker_required(),
            retirement_epoch_, durable_admission_highwater_, report_generation_,
            activity_episode_checkpoint_};
}

void NodeRuntime::set_activity_episode_checkpoint(
        std::optional<activity::ActivityEpisode::Checkpoint> checkpoint) {
    if (checkpoint && checkpoint->started_ms >= 0 &&
        checkpoint->source_generation == 0)
        checkpoint->source_generation = session_id_;
    if (checkpoint && checkpoint->pending &&
        checkpoint->pending->source_generation == 0)
        checkpoint->pending->source_generation = session_id_;
    activity_episode_checkpoint_ = std::move(checkpoint);
}

bool NodeRuntime::restore_flash_inventory(const NodeRuntimeRecoveryState& state,
                                         Milliseconds now_ms) {
    if (inventory_mode_ != NodeInventoryMode::FlashJournalCandidate || !store_.healthy() ||
        state.node_id != node_id_ || session_id_ <= state.prior_boot_session ||
        state.report_generation == std::numeric_limits<std::uint64_t>::max() ||
        !state.retained.empty() || !state.pending.empty() || radio_.pending() != 0 ||
        next_sequence_ != 1 || now_ms < 0) return false;
    retirement_epoch_ = state.retirement_epoch;
    report_generation_ = state.report_generation + 1;
    pending_generation_ = report_generation_;
    activity_episode_checkpoint_ = state.activity_episode;
    store_.restore_gap_marker(state.gap_marker_required);
    refill_transmit_window(now_ms);
    return store_.healthy();
}

bool NodeRuntime::recover_flash_inventory(Milliseconds now_ms) {
    if (inventory_mode_ != NodeInventoryMode::FlashJournalCandidate || now_ms < 0)
        return false;
    const auto previous = radio_.pending_snapshot();
    if (!store_.recover_inventory()) return false;

    std::uint64_t selected_highwater = 0;
    if (!store_.admission_highwater(session_id_, selected_highwater) ||
        selected_highwater == std::numeric_limits<std::uint64_t>::max()) return false;

    std::vector<PendingTx> recovered;
    recovered.reserve(radio_.capacity());
    const auto can_add = [&](EventKind kind) {
        if (recovered.size() >= radio_.capacity()) return false;
        const auto priority_reserve = std::min<std::size_t>(4U, radio_.capacity() / 4U);
        return !is_ordinary_motion(kind) ||
            recovered.size() < radio_.capacity() - priority_reserve;
    };

    // Nonbusiness messages are volatile by contract; retain their exact
    // pending identity and retry metadata while business work is rebuilt from
    // the authenticated inventory below.
    for (const auto& pending : previous) {
        if (is_business_event(pending.event.kind) || !can_add(pending.event.kind)) continue;
        recovered.push_back(pending);
    }

    for (std::size_t i = 0; i < store_.size(); ++i) {
        EventKey key;
        EventKind kind;
        if (!store_.key_at(i, key, kind)) return false;
        if (!can_add(kind)) continue;
        DomainEvent selected;
        if (!store_.read_at(i, selected)) return false;
        auto prior = std::find_if(previous.begin(), previous.end(), [&key](const PendingTx& item) {
            return is_business_event(item.event.kind) &&
                item.event.key.source_id == key.source_id &&
                item.event.key.session_id == key.session_id &&
                item.event.key.sequence == key.sequence &&
                item.event.key.physical_device_id == key.physical_device_id;
        });
        PendingTx item{selected, 0, now_ms, false};
        if (prior != previous.end() && same_event(prior->event, selected)) item = *prior;
        recovered.push_back(std::move(item));
        if (recovered.size() == radio_.capacity()) break;
    }

    const bool changed = previous.size() != recovered.size() ||
        !std::equal(previous.begin(), previous.end(), recovered.begin(), recovered.end(),
            [](const PendingTx& before, const PendingTx& after) {
                return same_event(before.event, after.event);
            });
    if (changed && (report_generation_ == std::numeric_limits<std::uint64_t>::max() ||
                    pending_generation_ == std::numeric_limits<std::uint64_t>::max()))
        return false;
    if (!radio_.replace_pending_after_storage_recovery(recovered, now_ms)) return false;
    if (changed) { ++report_generation_; ++pending_generation_; }
    next_sequence_ = std::max(next_sequence_, selected_highwater + 1);
    durable_admission_highwater_ = std::max(durable_admission_highwater_, selected_highwater);
    return true;
}

void NodeRuntime::refill_transmit_window(Milliseconds now_ms) {
    if (inventory_mode_ == NodeInventoryMode::LegacyCoupled || now_ms < 0)
        return;
    for (std::size_t i = 0; i < store_.size(); ++i) {
        EventKey key;
        EventKind kind;
        if (!store_.key_at(i, key, kind)) return;
        if (radio_.contains(key) || !radio_.can_enqueue(kind)) continue;
        DomainEvent event;
        if (!store_.read_at(i, event)) return;
        if (!radio_.enqueue(event, now_ms)) return;
    }
}

std::size_t NodeRuntime::retirement_population_size() const {
    std::size_t count = store_.size();
    radio_.for_each_pending([this, &count](const PendingTx& pending) {
        if (!store_.contains(pending.event.key)) ++count;
    });
    return count;
}

bool NodeRuntime::set_retirement_epoch(std::uint32_t epoch) {
    if (epoch == 0) return false;
    if (retirement_epoch_ == epoch) return true;
    if (epoch < retirement_epoch_) return false;
    if (report_generation_ == std::numeric_limits<std::uint64_t>::max()) return false;
    retirement_epoch_ = epoch;
    ++report_generation_;
    return true;
}

bool NodeRuntime::restore_recovery(const NodeRuntimeRecoveryState& state,
                                   Milliseconds now_ms) {
    if (inventory_mode_ == NodeInventoryMode::FlashJournalCandidate) return false;
    if (now_ms < 0 || node_id_.empty() || state.node_id != node_id_ ||
        state.prior_boot_session == 0 || session_id_ <= state.prior_boot_session ||
        store_.size() != 0 || radio_.pending() != 0 || next_sequence_ != 1 ||
        state.retained.size() > store_.capacity() ||
        state.pending.size() > radio_.capacity() ||
        state.report_generation == std::numeric_limits<std::uint64_t>::max()) return false;
    std::set<EventKey> pending_keys;
    for (const auto& item : state.pending) {
        const auto& event = item.event;
        if (event.key.source_id != node_id_ || event.key.session_id == 0 ||
            event.key.session_id > state.prior_boot_session ||
            event.key.sequence == 0 || !pending_keys.insert(event.key).second ||
            (event.kind == EventKind::MotionSummary) != event.motion_aggregate.has_value() ||
            (event.motion_aggregate && !valid_motion_aggregate(*event.motion_aggregate)) ||
            !valid_event_activity_binding(event))
            return false;
        const auto retained = std::find_if(state.retained.begin(), state.retained.end(),
            [&event](const DomainEvent& value) {
                return value.key.source_id == event.key.source_id &&
                       value.key.session_id == event.key.session_id &&
                       value.key.sequence == event.key.sequence;
            });
        if (is_business_event(event.kind)) {
            if (retained == state.retained.end() || !same_event(event, *retained)) return false;
        } else if (retained != state.retained.end()) return false;
    }
    std::set<EventKey> retained_keys;
    NodeStore restored_store(store_.capacity());
    for (const auto& event : state.retained) {
        if (event.key.source_id != node_id_ || event.key.session_id == 0 ||
            event.key.session_id > state.prior_boot_session || event.key.sequence == 0 ||
            !is_business_event(event.kind) ||
            (event.kind == EventKind::MotionSummary) != event.motion_aggregate.has_value() ||
            (event.motion_aggregate && !valid_motion_aggregate(*event.motion_aggregate)) ||
            !valid_event_activity_binding(event) ||
            !retained_keys.insert(event.key).second ||
            !restored_store.append(event)) return false;
        if (inventory_mode_ == NodeInventoryMode::LegacyCoupled &&
            pending_keys.count(event.key) == 0) return false;
    }
    restored_store.restore_gap_marker(state.gap_marker_required);
    std::size_t retirement_population = restored_store.size();
    for (const auto& pending : state.pending) {
        if (!restored_store.contains(pending.event.key)) ++retirement_population;
    }
    if (retirement_population > retirement_capacity_) return false;
    NodeRadio restored_radio(radio_.capacity());
    if (!restored_radio.restore_pending(state.pending, now_ms)) return false;
    store_ = std::move(restored_store);
    radio_ = std::move(restored_radio);
    refill_transmit_window(now_ms);
    retirement_epoch_ = state.retirement_epoch;
    durable_admission_highwater_ = 0;
    report_generation_ = state.report_generation == 0 ? 1 : state.report_generation + 1;
    pending_generation_ = report_generation_;
    activity_episode_checkpoint_ = state.activity_episode;
    return true;
}

}  // namespace gs::node
