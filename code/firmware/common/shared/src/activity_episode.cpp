#include "gs/activity_episode.hpp"

#include <algorithm>
#include <limits>

namespace gs::activity {

bool ActivityCapabilities::structurally_valid() const {
    if (source_id.empty()) return false;
    switch (sensor_semantics) {
        case SensorSemantics::QualifiedPirMotion:
        case SensorSemantics::ReedTransition:
        case SensorSemantics::ExplicitAction:
            break;
        case SensorSemantics::Unknown:
        default:
            return false;
    }
    switch (input_mode) {
        case ObservationMode::QualifiedRaw:
        case ObservationMode::PreprocessedActivity:
            break;
        default:
            return false;
    }
    switch (timestamp_semantics) {
        case TimestampSemantics::Unavailable:
        case TimestampSemantics::MonotonicMilliseconds:
            break;
        default:
            return false;
    }
    switch (coverage) {
        case CoverageCapability::Unavailable:
        case CoverageCapability::ExplicitState:
            break;
        default:
            return false;
    }
    switch (delivery) {
        case DeliverySemantics::Unknown:
        case DeliverySemantics::DurableBeforeSend:
            break;
        default:
            return false;
    }
    if ((timestamp_semantics == TimestampSemantics::Unavailable &&
         timestamp_resolution_ms != 0) ||
        (timestamp_semantics == TimestampSemantics::MonotonicMilliseconds &&
         timestamp_resolution_ms == 0)) return false;
    if (expected_report_interval_ms && *expected_report_interval_ms <= 0)
        return false;
    if (freshness_limit_ms && *freshness_limit_ms <= 0) return false;
    if (offline_retention_ms && *offline_retention_ms < 0) return false;
    return true;
}

bool ActivityConfiguration::valid() const {
    // The first portable contract carries the current C3 baseline unchanged.
    // AP-E may add a separately evidenced version; accepting arbitrary timing
    // here would silently change summary and sleep behavior.
    return version == current_version &&
           connected_quiet_ms == ActivityEpisode::quiet_ms &&
           connected_max_ms == ActivityEpisode::max_ms &&
           outage_idle_ms == ActivityEpisode::offline_idle_ms;
}

bool ActivityEpisode::initialize(ActivityCapabilities capabilities,
                                 ActivityConfiguration configuration) {
    if (initialized_ || !capabilities.structurally_valid() ||
        !configuration.valid() ||
        capabilities.sensor_semantics != SensorSemantics::QualifiedPirMotion ||
        capabilities.input_mode != ObservationMode::QualifiedRaw ||
        capabilities.timestamp_semantics != TimestampSemantics::MonotonicMilliseconds ||
        capabilities.delivery != DeliverySemantics::DurableBeforeSend) return false;
    capabilities_ = std::move(capabilities);
    configuration_ = configuration;
    initialized_ = true;
    return true;
}

bool ActivityEpisode::set_policy(std::optional<ActivityPolicyBinding> policy,
                                bool force_episode_boundary) {
    if (policy && (policy->version == 0 ||
        policy->night_visit_merge_seconds < 1 ||
        policy->night_visit_merge_seconds > 86400)) return false;
    if (current_policy_ && policy) {
        if (policy->version < current_policy_->version) return false;
        if (policy->version == current_policy_->version &&
            policy->night_visit_merge_seconds !=
                current_policy_->night_visit_merge_seconds) return false;
    }
    const bool unchanged = current_policy_.has_value() == policy.has_value() &&
        (!policy || (current_policy_->version == policy->version &&
         current_policy_->night_visit_merge_seconds ==
             policy->night_visit_merge_seconds));
    if (unchanged && !force_episode_boundary) return true;
    // The bounded episode owner can hold one pending summary. If a second
    // summary is already waiting, defer the policy transition until that
    // summary is durably admitted instead of merging across policy versions.
    if (pending_ && started_ms_ >= 0 && repeats_ != 0) return false;
    if (started_ms_ >= 0) close();
    current_policy_ = std::move(policy);
    return true;
}

ObservationDisposition ActivityEpisode::validate(
        const ActivityObservation& observation) const {
    if (!initialized_) return ObservationDisposition::RejectedUninitialized;
    if (observation.source_id != capabilities_.source_id)
        return ObservationDisposition::RejectedSourceMismatch;
    if (capabilities_.sensor_semantics != SensorSemantics::QualifiedPirMotion)
        return ObservationDisposition::RejectedSensorSemantics;
    if (observation.mode != capabilities_.input_mode ||
        observation.mode != ObservationMode::QualifiedRaw)
        return ObservationDisposition::RejectedInputMode;
    if (observation.kind != ObservationKind::QualifiedMotion)
        return ObservationDisposition::RejectedObservationKind;
    if (observation.occurred_ms < 0 || observation.received_ms < 0 ||
        observation.received_ms < observation.occurred_ms ||
        capabilities_.timestamp_semantics != TimestampSemantics::MonotonicMilliseconds ||
        capabilities_.timestamp_resolution_ms == 0)
        return ObservationDisposition::RejectedTimestamp;
    if (capabilities_.coverage == CoverageCapability::Unavailable &&
        observation.coverage != CoverageState::Unknown)
        return ObservationDisposition::RejectedCoverageClaim;
    if (observation.coverage != CoverageState::Unknown &&
        observation.coverage != CoverageState::Covered &&
        observation.coverage != CoverageState::Fault)
        return ObservationDisposition::RejectedCoverageClaim;
    return ObservationDisposition::FirstEventRequired;
}

ObservationDisposition ActivityEpisode::observe(
        const ActivityObservation& observation, bool outage,
        bool standalone_fallback) {
    const auto validation = validate(observation);
    if (validation != ObservationDisposition::FirstEventRequired) return validation;
    // The C3 owner supplies a same-clock local observation. A delayed remote
    // sample must remain an independently handled event until AP-D establishes
    // ordered replay semantics for cross-platform traces.
    if (observation.received_ms != observation.occurred_ms)
        return ObservationDisposition::RejectedDelayedObservation;
    if (started_ms_ >= 0 && observation.occurred_ms < last_ms_)
        return ObservationDisposition::RejectedOutOfOrder;

    // An unsupported or not-yet-authenticated aggregation policy must retain
    // each observation as a standalone Motion. Track only the durable first
    // Motion needed to start a later configured episode; do not also add that
    // same observation to a volatile repeat summary.
    if (standalone_fallback) {
        if (!needs_first(observation.room, observation.occurred_ms, outage))
            return ObservationDisposition::RequiresStandaloneAdmission;
        pending_first_valid_ = true;
        if (observation.room.empty()) pending_first_room_.clear();
        else pending_first_room_.assign(observation.room.data(), observation.room.size());
        pending_first_ms_ = observation.occurred_ms;
        pending_first_uncertainty_ms_ = observation.uncertainty_ms;
        pending_first_coverage_ = observation.coverage;
        return ObservationDisposition::FirstEventRequired;
    }

    // While a prior summary is awaiting durable admission, keep positive
    // observations as standalone Motion records. The still-open first event
    // is already durable; do not extend its repeat summary across an unclosed
    // visit group or lose activity while storage is pressured.
    if (pending_ && started_ms_ >= 0)
        return ObservationDisposition::RequiresStandaloneAdmission;
    const bool summary_was_pending = pending_.has_value();

    if (needs_first(observation.room, observation.occurred_ms, outage)) {
        // Preserve the existing fail-safe disposition for activity that
        // arrives while an earlier summary was already awaiting storage. The
        // event is still admitted independently, but it does not reopen an
        // episode until that summary has been committed.
        if (summary_was_pending)
            return ObservationDisposition::RequiresStandaloneAdmission;
        pending_first_valid_ = true;
        if (observation.room.empty()) pending_first_room_.clear();
        else pending_first_room_.assign(observation.room.data(), observation.room.size());
        pending_first_ms_ = observation.occurred_ms;
        pending_first_uncertainty_ms_ = observation.uncertainty_ms;
        pending_first_coverage_ = observation.coverage;
        return ObservationDisposition::FirstEventRequired;
    }

    // During a Hub outage, the normal episode can remain open for 30 minutes.
    // Close its repeat summary at the existing five-minute night-visit merge
    // boundary so the next real observation is durably admitted as the first
    // Motion of a distinct visit. No extra polling or wake deadline is added.
    const Milliseconds merge_ms = active_policy_
        ? static_cast<Milliseconds>(active_policy_->night_visit_merge_seconds) * 1000
        : visit_merge_ms;
    if (outage && observation.occurred_ms - last_ms_ >= merge_ms) {
        close();
        pending_first_valid_ = true;
        if (observation.room.empty()) pending_first_room_.clear();
        else pending_first_room_.assign(observation.room.data(), observation.room.size());
        pending_first_ms_ = observation.occurred_ms;
        pending_first_uncertainty_ms_ = observation.uncertainty_ms;
        pending_first_coverage_ = observation.coverage;
        return ObservationDisposition::FirstEventRequired;
    }

    // A pending summary and an un-repeated first event can coexist while the
    // summary waits for storage. Every further observation remains standalone
    // until the summary is admitted; afterward the new episode can aggregate.
    if (pending_) return ObservationDisposition::RequiresStandaloneAdmission;
    note_repeat(observation.occurred_ms);
    return ObservationDisposition::RepeatAggregated;
}

bool ActivityEpisode::same_pending_first(
        const ActivityObservation& observation) const {
    return pending_first_valid_ &&
           pending_first_room_ == observation.room &&
           pending_first_ms_ == observation.occurred_ms &&
           observation.received_ms == observation.occurred_ms &&
           pending_first_uncertainty_ms_ == observation.uncertainty_ms &&
           pending_first_coverage_ == observation.coverage;
}

ActivityEpisode::Checkpoint ActivityEpisode::checkpoint() const {
    return {room_, started_ms_, first_repeat_ms_, last_ms_, repeats_, outage_,
            pending_, active_source_generation_, active_first_motion_sequence_,
            current_policy_};
}

bool ActivityEpisode::restore_after_restart(const Checkpoint& saved) {
    if (!initialized_ || saved.room.size() > 64 ||
        (saved.started_ms < 0 && saved.started_ms != -1) ||
        (saved.first_repeat_ms < 0 && saved.first_repeat_ms != -1) ||
        (saved.last_ms < 0 && saved.last_ms != -1) ||
        (saved.started_ms < 0 &&
         (!saved.room.empty() || saved.first_repeat_ms != -1 ||
          saved.last_ms != -1 || saved.repeats != 0)) ||
        (saved.started_ms >= 0 &&
         (saved.last_ms < saved.started_ms ||
          (saved.repeats == 0 && saved.first_repeat_ms != -1) ||
          (saved.repeats != 0 &&
           (saved.first_repeat_ms < saved.started_ms ||
            saved.last_ms < saved.first_repeat_ms)))) ||
        (saved.pending &&
         (saved.pending->room.size() > 64 ||
          !valid_motion_aggregate(saved.pending->aggregate))) ||
        (saved.policy && (saved.policy->version == 0 ||
          saved.policy->night_visit_merge_seconds < 1 ||
          saved.policy->night_visit_merge_seconds > 86400)) ||
        (saved.pending && saved.pending->policy &&
         (saved.pending->policy->version == 0 ||
          saved.pending->policy->night_visit_merge_seconds < 1 ||
          saved.pending->policy->night_visit_merge_seconds > 86400)) ||
        (saved.pending && saved.started_ms >= 0 && saved.repeats != 0)) return false;

    room_.clear();
    started_ms_ = first_repeat_ms_ = last_ms_ = -1;
    repeats_ = 0;
    outage_ = false;
    pending_.reset();
    pending_first_valid_ = false;
    pending_first_room_.clear();
    pending_first_ms_ = -1;
    pending_first_uncertainty_ms_.reset();
    pending_first_coverage_ = CoverageState::Unknown;
    coalesced_ = 0;
    omitted_ = 0;
    summaries_ = 0;

    active_source_generation_ = 0;
    active_first_motion_sequence_ = 0;
    active_policy_.reset();
    current_policy_ = saved.policy;
    if (saved.pending) {
        pending_ = *saved.pending;
        if (pending_->source_generation == 0)
            pending_->source_generation = saved.source_generation;
    } else if (saved.started_ms >= 0 && saved.repeats != 0) {
        pending_ = Summary{saved.room,
            DomainEvent::MotionAggregate{saved.repeats, saved.first_repeat_ms,
                                         saved.last_ms},
            saved.source_generation, saved.first_motion_sequence, saved.policy};
    }
    return true;
}

bool ActivityEpisode::confirm_first_after_durable_admission(
        const ActivityObservation& observation, bool outage) {
    if (validate(observation) != ObservationDisposition::FirstEventRequired ||
        observation.received_ms != observation.occurred_ms ||
        !same_pending_first(observation) || started_ms_ >= 0) return false;
    note_first(observation.room, observation.occurred_ms, outage);
    pending_first_valid_ = false;
    pending_first_room_.clear();
    pending_first_ms_ = -1;
    pending_first_uncertainty_ms_.reset();
    pending_first_coverage_ = CoverageState::Unknown;
    return true;
}

bool ActivityEpisode::confirm_first_after_durable_admission(
        const ActivityObservation& observation, bool outage, const EventKey& key,
        std::optional<ActivityPolicyBinding> policy) {
    if (key.source_id != observation.source_id || key.session_id == 0 ||
        key.sequence == 0 || key.session_id != current_source_generation_ ||
        policy.has_value() != current_policy_.has_value() ||
        (policy && (policy->version != current_policy_->version ||
         policy->night_visit_merge_seconds !=
             current_policy_->night_visit_merge_seconds))) return false;
    if (!confirm_first_after_durable_admission(observation, outage)) return false;
    active_first_motion_sequence_ = key.sequence;
    active_policy_ = std::move(policy);
    return true;
}

void ActivityEpisode::close() {
    if (started_ms_ < 0) return;
    if (repeats_ != 0) {
        if (!pending_) {
            pending_ = Summary{room_, {repeats_, first_repeat_ms_, last_ms_},
                               active_source_generation_,
                               active_first_motion_sequence_, active_policy_};
        } else if (pending_->room == room_) {
            auto& value = pending_->aggregate;
            const auto available = std::numeric_limits<std::uint32_t>::max() - value.additional_count;
            value.additional_count += std::min(available, repeats_);
            omitted_ += repeats_ - std::min(available, repeats_);
            value.last_ms = std::max(value.last_ms, last_ms_);
        } else {
            // One pending summary is bounded. Never misattribute a room;
            // each new room's first durable event remains independent.
            omitted_ += repeats_;
        }
    }
    room_.clear();
    started_ms_ = first_repeat_ms_ = last_ms_ = -1;
    repeats_ = 0;
    active_source_generation_ = 0;
    active_first_motion_sequence_ = 0;
    active_policy_.reset();
}

bool ActivityEpisode::needs_first(std::string_view room, Milliseconds now_ms,
                                  bool outage) {
    poll(now_ms, outage);
    if (started_ms_ >= 0 && room != room_) close();
    return started_ms_ < 0;
}

void ActivityEpisode::note_first(std::string_view room, Milliseconds now_ms,
                                 bool outage) {
    if (room.empty()) room_.clear();
    else room_.assign(room.data(), room.size());
    started_ms_ = last_ms_ = now_ms;
    first_repeat_ms_ = -1;
    repeats_ = 0;
    outage_ = outage;
    active_source_generation_ = current_source_generation_;
    active_first_motion_sequence_ = 0;
    active_policy_ = current_policy_;
}

void ActivityEpisode::note_repeat(Milliseconds now_ms) {
    if (started_ms_ < 0 || now_ms < last_ms_) return;
    if (repeats_ == 0) first_repeat_ms_ = now_ms;
    if (repeats_ < std::numeric_limits<std::uint32_t>::max()) ++repeats_;
    else ++omitted_;
    ++coalesced_;
    last_ms_ = now_ms;
}

Milliseconds ActivityEpisode::next_deadline_ms() const {
    if (started_ms_ < 0 || last_ms_ < 0) return -1;
    if (outage_) return last_ms_ + (initialized_ ? configuration_.outage_idle_ms
                                                 : offline_idle_ms);
    const auto quiet = initialized_ ? configuration_.connected_quiet_ms : quiet_ms;
    const auto maximum = initialized_ ? configuration_.connected_max_ms : max_ms;
    return std::min(last_ms_ + quiet, started_ms_ + maximum);
}

void ActivityEpisode::poll(Milliseconds now_ms, bool outage) {
    if (outage != outage_) {
        close();
        outage_ = outage;
    }
    const auto quiet = initialized_ ? configuration_.connected_quiet_ms : quiet_ms;
    const auto maximum = initialized_ ? configuration_.connected_max_ms : max_ms;
    const auto outage_idle = initialized_ ? configuration_.outage_idle_ms
                                          : offline_idle_ms;
    if (started_ms_ >= 0 && now_ms >= last_ms_ && now_ms >= started_ms_ &&
        (outage ? now_ms - last_ms_ >= outage_idle
                : (now_ms - last_ms_ >= quiet ||
                   now_ms - started_ms_ >= maximum))) close();
}

}  // namespace gs::activity
