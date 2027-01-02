// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module S02 Deterministic rules core
// Pure domain rules. Hardware adapters translate GPIO/RF input into DomainEvent before entering here.

#include "gs/rules.hpp"
#include "gs/logging.hpp"

#include <algorithm>
#include <limits>

namespace gs {

namespace {

bool trusted_activity_occurrence(const DomainEvent& event,
                                 const RuleEvaluationContext& context) {
    // A trusted Hub clock does not establish Node occurrence time. Until the
    // source-to-Hub uncertainty interval is represented in reducer state, use
    // only positive, zero-uncertainty event timestamps as timer anchors.
    return context.clock_trusted && event.occurred_at > 0 && event.uncertainty_s == 0;
}

// A bounded positive observation remains evidence even when its exact second
// is uncertain. Use the latest possible occurrence for absence deadlines so
// uncertainty cannot make an inactivity concern fire early. Calendar/visit
// decisions still require their own exact-time eligibility below.
bool bounded_activity_occurrence(const DomainEvent& event,
                                 const RuleEvaluationContext& context) {
    const auto uncertainty=static_cast<EpochSeconds>(event.uncertainty_s);
    return context.clock_trusted && event.occurred_at>uncertainty &&
        event.occurred_at<=std::numeric_limits<EpochSeconds>::max()-uncertainty;
}

bool event_key_has_source(const std::string& key, const std::string& source_id) {
    if (key.empty() || source_id.empty()) return false;
    const auto legacy_prefix=source_id+":";
    if (key.compare(0,legacy_prefix.size(),legacy_prefix)==0) {
        const auto session_end=key.find(':',legacy_prefix.size());
        if (session_end!=std::string::npos && session_end>legacy_prefix.size() &&
            session_end+1U<key.size()) {
            const auto digits=[](const std::string& value,std::size_t begin,std::size_t end) {
                return begin<end && std::all_of(value.begin()+static_cast<std::ptrdiff_t>(begin),
                    value.begin()+static_cast<std::ptrdiff_t>(end),[](char c) {
                        return c>='0' && c<='9';
                    });
            };
            if (digits(key,legacy_prefix.size(),session_end) &&
                digits(key,session_end+1U,key.size())) return true;
        }
    }
    if (key.front() != 'p') return false;

    std::size_t cursor = 1U;
    const auto read_length = [&key](std::size_t& position, char terminal,
                                    std::size_t& value) {
        if (position >= key.size() || key[position] < '0' || key[position] > '9')
            return false;
        value = 0U;
        while (position < key.size() && key[position] >= '0' && key[position] <= '9') {
            const auto digit = static_cast<std::size_t>(key[position] - '0');
            if (value > (std::numeric_limits<std::size_t>::max() - digit) / 10U)
                return false;
            value = value * 10U + digit;
            ++position;
        }
        if (position >= key.size() || key[position] != terminal) return false;
        ++position;
        return true;
    };

    std::size_t physical_length = 0U;
    if (!read_length(cursor, ':', physical_length) ||
        physical_length > key.size() - cursor) return false;
    cursor += physical_length;
    if (cursor >= key.size() || key[cursor++] != 'n') return false;

    std::size_t encoded_source_length = 0U;
    if (!read_length(cursor, ':', encoded_source_length) ||
        encoded_source_length > key.size() - cursor ||
        encoded_source_length != source_id.size() ||
        key.compare(cursor, encoded_source_length, source_id) != 0) return false;
    cursor += encoded_source_length;
    if (cursor >= key.size() || key[cursor++] != 's') return false;
    const auto session_start = cursor;
    while (cursor < key.size() && key[cursor] >= '0' && key[cursor] <= '9') ++cursor;
    if (cursor == session_start || cursor >= key.size() || key[cursor++] != 'q')
        return false;
    const auto sequence_start = cursor;
    while (cursor < key.size() && key[cursor] >= '0' && key[cursor] <= '9') ++cursor;
    return cursor == key.size() && cursor > sequence_start;
}

} // namespace

bool RulesCore::event_overlaps_window(const DomainEvent& event, const RoutineConfig& config) {
    GS_TRACE(gs::log::Category::Rules, "S00", "event_overlaps_window.enter", "-");
    const auto lower = event.occurred_at - static_cast<EpochSeconds>(event.uncertainty_s);
    const auto upper = event.occurred_at + static_cast<EpochSeconds>(event.uncertainty_s);
    return upper >= config.start_at && lower <= config.end_at;
}

void RulesCore::apply_event(RoutineState& state, const RoutineConfig& config, const DomainEvent& event) {
    GS_TRACE(gs::log::Category::Rules, "S00", "apply_event.enter", "-");
    if (state.window_id != config.window_id || event.is_test) return;

    if (event.kind == EventKind::PrivacyOn) {
        state.mode = HomeMode::Privacy;
        return;
    }
    if (event.kind == EventKind::PrivacyOff && state.mode == HomeMode::Privacy) {
        state.mode = HomeMode::Home;
        return;
    }
    if (state.mode == HomeMode::Privacy || state.mode == HomeMode::Away || state.mode == HomeMode::Paused) return;

    if (event.kind == EventKind::OkPressed && event_overlaps_window(event, config)) {
        state.explicit_ok = true;
        state.evidence_ids.push_back(event.key.str());
        return;
    }

    const bool location_allowed = config.qualifying_locations.empty() ||
        config.qualifying_locations.count(event.location) > 0;
    if (is_activity(event.kind) && location_allowed && event_overlaps_window(event, config)) {
        state.activity_seen = true;
        state.evidence_ids.push_back(event.key.str());
    }
}

IncidentDecision RulesCore::evaluate_deadline(
    RoutineState& state,
    const RoutineConfig& config,
    EpochSeconds now,
    bool clock_trusted) {
    GS_TRACE(gs::log::Category::Rules, "S00", "evaluate_deadline.enter", "-");
    IncidentDecision result;
    result.stable_key = "missing-morning:" + config.window_id;

    if (config.window_id.empty() || state.window_id != config.window_id) {
        result.reason = "window_not_selected";
        return result;
    }

    if (!config.enabled || now < config.grace_end_at) {
        result.reason = "window_not_due";
        return result;
    }
    if (!clock_trusted) {
        result.reason = "time_untrusted";
        return result;
    }
    if (state.mode != HomeMode::Home) {
        result.reason = "mode_suppressed";
        return result;
    }
    if (state.coverage != CoverageState::Covered) {
        result.reason = "coverage_unknown";
        return result;
    }
    if (state.activity_seen || state.explicit_ok) {
        result.reason = "evidence_present";
        return result;
    }
    if (state.missing_incident_created) {
        result.reason = "already_created";
        return result;
    }
    state.missing_incident_created = true;
    result.create = true;
    result.reason = "no_qualifying_evidence";
    return result;
}

bool RulesCore::minute_in_window(std::uint16_t minute, std::uint16_t start, std::uint16_t end) {
    if (minute >= 24U * 60U || start >= 24U * 60U || end >= 24U * 60U) return false;
    if (start == end) return true;  // explicit all-day window
    if (start < end) return minute >= start && minute < end;
    return minute >= start || minute < end;  // window crosses midnight
}


void RulesCore::start_activity_monitor(ActivityRuleState& state, EpochSeconds at) {
    GS_TRACE(gs::log::Category::Rules, "S00", "start_activity_monitor.enter", "-");
    // Reconnect, boot and configuration retry resume the selected monitoring
    // episode. Only a new qualifying activity event can clear its alert latch.
    if (state.monitoring_started_at.has_value()) return;
    state.monitoring_started_at = at;
    state.last_activity_at.reset();
    state.last_activity_time_trusted = true;
    state.last_activity_event_id.clear();
    state.inactivity_alerted = false;
}

bool RulesCore::activity_admission_ready(const ActivityRuleState& state, const DomainEvent& event,
        RuleEvaluationContext context) {
    if (!state.independent_doors || event.is_test ||
        (event.kind != EventKind::DoorOpen && event.kind != EventKind::DoorClosed)) return true;
    for (std::size_t i=0;i<state.door_episodes.size();++i) {
        const auto& door=state.door_episodes[i];
        if (door.source_id!=event.key.source_id ||
            door.physical_device_id!=event.key.physical_device_id) continue;
        if (event.occurred_at<door.observed_at)
            return true; // accept raw evidence, but never rewind this source
        if (context.reusable_door_slot==static_cast<std::int8_t>(i)) return true;
        if (event.key.session_id<door.last_origin_session ||
            (event.key.session_id==door.last_origin_session &&
             event.key.sequence<=door.last_sequence))
            return true; // retain delayed raw input, ignore its reducer effect
        const bool owner_known=context.enrollment_slot!=0xff && context.enrollment_generation!=0;
        const bool row_owner_known=door.enrollment_slot!=0xff && door.enrollment_generation!=0;
        if (owner_known && row_owner_known &&
            (context.enrollment_slot!=door.enrollment_slot ||
             context.enrollment_generation!=door.enrollment_generation ||
             context.owner_binding_digest!=door.owner_binding_digest)) return false;
        if (owner_known && !row_owner_known) return false;
        // A repeated OPEN while the same episode is open is a harmless
        // observation. A new episode may reuse the row only after the runtime
        // has proved its timer and result dependencies resolved.
        return event.kind!=EventKind::DoorOpen || door.open;
    }
    return state.door_episodes.size()<ActivityRuleState::maximum_door_sources ||
        (context.reusable_door_slot>=0 &&
         static_cast<std::size_t>(context.reusable_door_slot)<state.door_episodes.size());
}

std::vector<RuleSignalDecision> RulesCore::apply_activity_event(
    ActivityRuleState& state,
    const ActivityRuleConfig& config,
    const DomainEvent& event,
    std::uint16_t local_minute,
    RuleEvaluationContext context) {
    GS_TRACE(gs::log::Category::Rules, "S00", "apply_activity_event.enter", "-");
    std::vector<RuleSignalDecision> result;
    result.reserve(maximum_decisions_per_call);
    if (event.is_test || !activity_admission_ready(state,event,context)) return result;
    if (state.independent_doors && event.kind!=EventKind::DoorOpen &&
        event.kind!=EventKind::DoorClosed) {
        const auto door=std::find_if(state.door_episodes.begin(),state.door_episodes.end(),
            [&](const DoorEpisode& row) {
                return row.source_id==event.key.source_id &&
                    row.physical_device_id==event.key.physical_device_id;
            });
        if (door!=state.door_episodes.end() && event.occurred_at>=door->observed_at &&
            (event.key.session_id>door->last_origin_session ||
             (event.key.session_id==door->last_origin_session &&
              event.key.sequence>door->last_sequence))) {
            door->observed_at=std::max(door->observed_at,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
        }
    }
    const bool trusted_occurrence = trusted_activity_occurrence(event, context);
    const bool bounded_occurrence = bounded_activity_occurrence(event, context);
    const auto latest_occurrence = bounded_occurrence
        ? event.occurred_at+static_cast<EpochSeconds>(event.uncertainty_s) : event.occurred_at;
    // Quiet-hours membership is safe for bounded uncertainty when every
    // possible occurrence belongs to the configured window. No tolerance
    // threshold is invented; crossing either boundary makes it ineligible.
    const auto occurrence_interval_inside=[&](std::uint16_t start,std::uint16_t end) {
        if (!bounded_occurrence || local_minute>=1440 || start>=1440 || end>=1440) return false;
        if (start==end) return true;
        if (event.uncertainty_s>=12U*60U*60U) return false;
        const auto second=event.occurred_at%60;
        const auto lower_offset=(second-static_cast<EpochSeconds>(event.uncertainty_s)-59)/60;
        const auto upper_offset=(second+static_cast<EpochSeconds>(event.uncertainty_s))/60;
        for (auto offset=lower_offset;offset<=upper_offset;++offset) {
            const auto minute=(static_cast<EpochSeconds>(local_minute)+offset+2880)%1440;
            if (!minute_in_window(static_cast<std::uint16_t>(minute),
                    start,end)) return false;
        }
        return true;
    };
    const auto occurrence_interval_overlaps=[&](std::uint16_t start,std::uint16_t end) {
        if (!bounded_occurrence || local_minute>=1440 || start>=1440 || end>=1440) return false;
        if (start==end) return true;
        if (event.uncertainty_s>=12U*60U*60U) return false;
        const auto second=event.occurred_at%60;
        const auto lower_offset=(second-static_cast<EpochSeconds>(event.uncertainty_s)-59)/60;
        const auto upper_offset=(second+static_cast<EpochSeconds>(event.uncertainty_s))/60;
        for (auto offset=lower_offset;offset<=upper_offset;++offset) {
            const auto minute=(static_cast<EpochSeconds>(local_minute)+offset+2880)%1440;
            if (minute_in_window(static_cast<std::uint16_t>(minute),start,end)) return true;
        }
        return false;
    };
    const auto apply_morning_motion = [&]() {
        if (!trusted_occurrence || !config.morning_sequence_enabled ||
            !minute_in_window(local_minute, config.morning_start_minute,
                              config.morning_end_minute)) return;
        if (config.morning_steps.empty() && !config.morning_sequence_strict_order) {
            // Backward-compatible semantics for existing v1 household
            // configuration and AR1 signed test envelopes.
            if (event.location == config.morning_bedroom_location) {
                state.morning_started = true;
                state.morning_started_at = event.occurred_at;
                state.morning_bathroom_seen = false;
                state.morning_kitchen_seen = false;
                state.morning_seen_locations.clear();
                state.morning_completed = false;
            } else if (state.morning_started && state.morning_started_at.has_value() &&
                       event.occurred_at >= *state.morning_started_at &&
                       config.morning_sequence_window_seconds >= 0 &&
                       static_cast<std::uint64_t>(event.occurred_at) -
                           static_cast<std::uint64_t>(*state.morning_started_at) <=
                           static_cast<std::uint64_t>(config.morning_sequence_window_seconds)) {
                if (event.location == config.morning_bathroom_location) state.morning_bathroom_seen = true;
                if (event.location == config.morning_kitchen_location) state.morning_kitchen_seen = true;
                if (!state.morning_completed && state.morning_bathroom_seen && state.morning_kitchen_seen) {
                    state.morning_completed = true;
                    result.push_back({RuleSignalKind::MorningRoutineCompleted, RuleTone::Expected,
                                      "morning-complete:" + event.key.str(), "configured_sequence_complete",
                                      event.occurred_at - *state.morning_started_at, true, false});
                }
            }
        } else {
            // Config is bounded/validated at the configuration boundary too;
            // reject malformed policy here as a second fail-closed layer.
            std::size_t required_count = 0;
            bool valid_policy = config.morning_sequence_window_seconds >= 0 &&
                                !config.morning_steps.empty() &&
                                config.morning_steps.size() <= 24;
            std::size_t matching_index = config.morning_steps.size();
            for (std::size_t i = 0; i < config.morning_steps.size(); ++i) {
                const auto& step = config.morning_steps[i];
                if (step.location.empty() || step.location.size() > 32 ||
                    std::any_of(config.morning_steps.begin(), config.morning_steps.begin() + i,
                                [&](const MorningRoutineStep& prior) {
                                    return prior.location == step.location;
                                })) {
                    valid_policy = false;
                    break;
                }
                if (step.enabled && step.required) ++required_count;
                if (step.enabled && step.location == event.location) matching_index = i;
            }
            if (valid_policy && required_count > 0 && matching_index < config.morning_steps.size()) {
                bool expired = false;
                if (state.morning_started_at.has_value() &&
                    event.occurred_at >= *state.morning_started_at) {
                    expired = static_cast<std::uint64_t>(event.occurred_at) -
                              static_cast<std::uint64_t>(*state.morning_started_at) >
                              static_cast<std::uint64_t>(config.morning_sequence_window_seconds);
                }
                const bool new_sequence = !state.morning_started ||
                                          !state.morning_started_at.has_value() || expired;
                if (!state.morning_completed || expired) {
                    if (new_sequence) {
                        state.morning_started = false;
                        state.morning_started_at.reset();
                        state.morning_seen_locations.clear();
                        state.morning_bathroom_seen = false;
                        state.morning_kitchen_seen = false;
                        state.morning_completed = false;
                    }
                    const auto already_seen = [&](const std::string& location) {
                        return std::find(state.morning_seen_locations.begin(),
                                         state.morning_seen_locations.end(), location) !=
                               state.morning_seen_locations.end();
                    };
                    bool order_allowed = true;
                    if (config.morning_sequence_strict_order) {
                        std::size_t last_index = 0;
                        bool has_last = false;
                        for (const auto& seen : state.morning_seen_locations) {
                            for (std::size_t i = 0; i < config.morning_steps.size(); ++i) {
                                if (config.morning_steps[i].enabled &&
                                    config.morning_steps[i].location == seen) {
                                    last_index = i;
                                    has_last = true;
                                    break;
                                }
                            }
                        }
                        // A late/out-of-order input cannot start the sequence's
                        // timer. The first accepted step is the time anchor.
                        order_allowed = !has_last || matching_index > last_index;
                        if (order_allowed) {
                            for (std::size_t i = has_last ? last_index + 1 : 0;
                                 i < matching_index; ++i) {
                                const auto& prior = config.morning_steps[i];
                                if (prior.enabled && prior.required && !already_seen(prior.location)) {
                                    order_allowed = false;
                                    break;
                                }
                            }
                        }
                    }
                    // Do not let a timestamp older than the active sequence
                    // move policy state backward, even if normal Hub
                    // chronological admission was bypassed.
                    const bool chronology_allowed = new_sequence ||
                        (state.morning_started_at.has_value() &&
                         event.occurred_at >= *state.morning_started_at);
                    if (chronology_allowed && order_allowed) {
                        if (new_sequence) {
                            state.morning_started = true;
                            state.morning_started_at = event.occurred_at;
                        }
                        if (!already_seen(event.location))
                            state.morning_seen_locations.push_back(event.location);

                        bool all_required_seen = true;
                        for (const auto& step : config.morning_steps) {
                            if (step.enabled && step.required && !already_seen(step.location)) {
                                all_required_seen = false;
                                break;
                            }
                        }
                        if (!state.morning_completed && all_required_seen) {
                            state.morning_completed = true;
                            result.push_back({RuleSignalKind::MorningRoutineCompleted, RuleTone::Expected,
                                              "morning-complete:" + event.key.str(),
                                              config.morning_sequence_strict_order
                                                  ? "configured_ordered_sequence_complete"
                                                  : "configured_required_steps_complete",
                                              event.occurred_at - *state.morning_started_at, true, false});
                        }
                    }
                }
            }
        }
    };
    if (event.kind == EventKind::MotionSummary) {
        if (!event.motion_aggregate || !valid_motion_aggregate(*event.motion_aggregate))
            return result;
        if (!bounded_occurrence) {
            // Positive activity with unresolved source-time order cannot
            // refresh inactivity or prove that no post-door activity occurred.
            state.last_activity_time_trusted = false;
            if (!state.last_activity_at || latest_occurrence >= *state.last_activity_at) {
                state.last_activity_at = latest_occurrence;
                state.last_activity_event_id = event.key.str();
            }
            for (auto& door : state.door_episodes)
                if (!door.open) door.activity_seen = true;
            if (state.door_closed_at) state.post_door_activity_seen = true;
            return result;
        }
        if (state.last_activity_at && latest_occurrence < *state.last_activity_at)
            return result; // delayed backlog never moves the activity anchor forward
        if (!state.monitoring_started_at) state.monitoring_started_at = latest_occurrence;
        state.last_activity_at = latest_occurrence;
        state.last_activity_time_trusted = true;
        state.last_activity_event_id = event.key.str();
        state.inactivity_alerted = false;
        if (state.independent_doors) {
            if (!state.last_indoor_motion_at || latest_occurrence > *state.last_indoor_motion_at)
                state.last_indoor_motion_at = latest_occurrence;
            for (auto& door : state.door_episodes)
                if (!door.open && latest_occurrence >= door.anchor_at) door.activity_seen = true;
        }
        if (state.door_closed_at && latest_occurrence >= *state.door_closed_at)
            state.post_door_activity_seen = true;

        if (config.night_activity_enabled) {
            const bool fully_in_night = occurrence_interval_inside(
                config.night_start_minute,config.night_end_minute);
            const bool may_overlap_night = occurrence_interval_overlaps(
                config.night_start_minute,config.night_end_minute);
            if (fully_in_night) state.night_window_active = true;
            const auto advance_summary_visit = [&](const std::string& location,
                    std::optional<EpochSeconds>& last_at,std::uint16_t& count,
                    std::uint16_t threshold,bool& alerted,RuleSignalKind signal_kind,
                    const char* stable_prefix) {
                if (event.location != location || !may_overlap_night) return;
                if (fully_in_night) {
                    // A MotionSummary is a continuation of the C3 visit whose
                    // first Motion was already admitted. It can establish the
                    // first positive night evidence when that first Motion
                    // occurred outside the window, but it cannot create a
                    // second visit merely because the summary spans longer
                    // than the merge gap.
                    if (!last_at.has_value()) {
                        if (count < 65535) ++count;
                        if (!alerted && count > threshold) {
                            alerted = true;
                            result.push_back({signal_kind,RuleTone::Concern,
                                std::string(stable_prefix)+event.key.str(),
                                "night_visit_threshold_exceeded",count,true,false});
                        }
                    }
                }
                // A summary is a positive continuation of its C3 visit group.
                // Keep its latest possible occurrence as the merge anchor even
                // when its interval straddles the night boundary; such an
                // interval cannot increment a confident night-visit count.
                if (!last_at || latest_occurrence > *last_at)
                    last_at = latest_occurrence;
            };
            advance_summary_visit(config.night_bathroom_location,
                state.last_night_bathroom_at,state.night_bathroom_visits,
                config.night_bathroom_visit_threshold,state.night_bathroom_alerted,
                RuleSignalKind::UnusualNightBathroomActivity,"night-bathroom:");
            advance_summary_visit(config.night_common_location,
                state.last_night_common_at,state.night_common_visits,
                config.night_common_visit_threshold,state.night_common_alerted,
                RuleSignalKind::UnusualNightCommonActivity,"night-common:");
        }
        // The summary timestamp is the latest represented source occurrence.
        // Reuse the same one-observation morning transition as raw Motion so
        // a repeat crossing into the morning window preserves its last rule
        // effect without replaying every aggregated sample.
        apply_morning_motion();
        return result;
    }
    if (state.independent_doors && event.kind == EventKind::Motion) {
        if (bounded_occurrence) {
            if (!state.last_indoor_motion_at || latest_occurrence > *state.last_indoor_motion_at)
                state.last_indoor_motion_at = latest_occurrence;
            for (auto& door:state.door_episodes)
                if (!door.open && latest_occurrence >= door.anchor_at) door.activity_seen = true;
        } else {
            // Do not infer absence while a positive activity timestamp has
            // unresolved order against a closed door episode.
            for (auto& door:state.door_episodes)
                if (!door.open) door.activity_seen = true;
        }
    }
    const bool independent_door = state.independent_doors &&
        (event.kind == EventKind::DoorOpen || event.kind == EventKind::DoorClosed);
    if (independent_door) {
        auto door = std::find_if(state.door_episodes.begin(),state.door_episodes.end(),[&](const DoorEpisode& row) {
            return row.source_id == event.key.source_id && row.physical_device_id == event.key.physical_device_id;
        });
        const bool owner_known=context.enrollment_slot!=0xff && context.enrollment_generation!=0;
        std::size_t door_index=door==state.door_episodes.end()
            ? state.door_episodes.size()
            : static_cast<std::size_t>(std::distance(state.door_episodes.begin(),door));
        if (door==state.door_episodes.end() && context.reusable_door_slot>=0) {
            door_index=static_cast<std::size_t>(context.reusable_door_slot);
            if (door_index>=state.door_episodes.size()) return result;
            door=state.door_episodes.begin()+static_cast<std::ptrdiff_t>(door_index);
        }
        const bool same_source_before_reuse=door!=state.door_episodes.end() &&
            door->source_id==event.key.source_id &&
            door->physical_device_id==event.key.physical_device_id;
        const bool owner_matches_before_reuse=door!=state.door_episodes.end() && owner_known &&
            door->enrollment_slot==context.enrollment_slot &&
            door->enrollment_generation==context.enrollment_generation &&
            door->owner_binding_digest==context.owner_binding_digest;
        const bool authorized_replacement=context.reusable_door_slot==
            static_cast<std::int8_t>(door_index) &&
            (!same_source_before_reuse || (owner_known && !owner_matches_before_reuse));
        if (door!=state.door_episodes.end() && same_source_before_reuse &&
            trusted_occurrence && event.occurred_at<door->observed_at) return result;
        if (door!=state.door_episodes.end() && !authorized_replacement &&
            ((trusted_occurrence && event.occurred_at<door->observed_at) ||
             event.key.session_id<door->last_origin_session ||
             (event.key.session_id==door->last_origin_session &&
              event.key.sequence<=door->last_sequence))) return result;
        const bool row_owner_known=door!=state.door_episodes.end() &&
            door->enrollment_slot!=0xff && door->enrollment_generation!=0;
        if (door!=state.door_episodes.end() && owner_known && row_owner_known &&
            (context.enrollment_slot!=door->enrollment_slot ||
             context.enrollment_generation!=door->enrollment_generation ||
             context.owner_binding_digest!=door->owner_binding_digest) &&
            context.reusable_door_slot!=static_cast<std::int8_t>(door_index)) return result;
        if (door!=state.door_episodes.end() && owner_known && !row_owner_known) return result;
        const bool replacing=door!=state.door_episodes.end() &&
            context.reusable_door_slot==static_cast<std::int8_t>(door_index) &&
            (door->source_id!=event.key.source_id ||
             door->physical_device_id!=event.key.physical_device_id ||
             (owner_known && (door->enrollment_slot!=context.enrollment_slot ||
              door->enrollment_generation!=context.enrollment_generation ||
              door->owner_binding_digest!=context.owner_binding_digest)));
        if (replacing) {
            const auto prior_generation=std::max(door->enrollment_generation,
                                                  door->replaced_enrollment_generation);
            *door=DoorEpisode{};
            door->replaced_enrollment_generation=prior_generation;
        }
        if (door == state.door_episodes.end()) {
            if (state.door_episodes.size()>=ActivityRuleState::maximum_door_sources) return result;
            state.door_episodes.emplace_back();
            door=std::prev(state.door_episodes.end());
            door->source_id=event.key.source_id;
            door->physical_device_id=event.key.physical_device_id;
            door->anchor_event_id=event.key.str();
            door->anchor_at=trusted_occurrence?event.occurred_at:0;
            door->timer_anchor_trusted=trusted_occurrence;
            door->observed_at=std::max<EpochSeconds>(0,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
            door->activity_seen=!trusted_occurrence || !state.last_activity_time_trusted ||
                (state.last_indoor_motion_at && *state.last_indoor_motion_at>=event.occurred_at);
            if (owner_known) {
                door->enrollment_slot=context.enrollment_slot;
                door->enrollment_generation=context.enrollment_generation;
                door->owner_binding_digest=context.owner_binding_digest;
            }
        } else if (replacing) {
            door->source_id=event.key.source_id;
            door->physical_device_id=event.key.physical_device_id;
            door->anchor_event_id=event.key.str();
            door->anchor_at=trusted_occurrence?event.occurred_at:0;
            door->timer_anchor_trusted=trusted_occurrence;
            door->activity_seen=!trusted_occurrence || !state.last_activity_time_trusted ||
                (state.last_indoor_motion_at && *state.last_indoor_motion_at>=event.occurred_at);
            if (owner_known) {
                door->enrollment_slot=context.enrollment_slot;
                door->enrollment_generation=context.enrollment_generation;
                door->owner_binding_digest=context.owner_binding_digest;
            }
        }
        if (door->source_id.empty()) {
            door->source_id=event.key.source_id;
            door->physical_device_id=event.key.physical_device_id;
            if (owner_known) {
                door->enrollment_slot=context.enrollment_slot;
                door->enrollment_generation=context.enrollment_generation;
                door->owner_binding_digest=context.owner_binding_digest;
            }
        }
        if (event.kind==EventKind::DoorOpen && door->open) {
            door->observed_at=std::max(door->observed_at,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
        } else if (event.kind==EventKind::DoorOpen) {
            if (context.reusable_door_slot!=static_cast<std::int8_t>(door_index) &&
                !replacing && !door->opening_event_id.empty()) return result;
            door->open=true;
            door->anchor_at=trusted_occurrence?event.occurred_at:0;
            door->timer_anchor_trusted=trusted_occurrence;
            door->anchor_event_id=event.key.str();
            door->opening_event_id=event.key.str();
            door->observed_at=std::max(door->observed_at,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
            door->alerted=false;
            door->activity_seen=false;
            if (context.mode==HomeMode::Home && config.quiet_hours_enabled &&
                occurrence_interval_inside(config.quiet_start_minute,config.quiet_end_minute))
                result.push_back({RuleSignalKind::UnexpectedDoorOpen,RuleTone::Concern,
                    "unexpected-door:"+event.key.str(),"quiet_hours",0,true,false});
        } else if (door->open) {
            const auto duration=door->timer_anchor_trusted && trusted_occurrence
                ? std::max<EpochSeconds>(0,event.occurred_at-door->anchor_at) : 0;
            if (door->alerted || (door->timer_anchor_trusted && trusted_occurrence &&
                                  duration>=config.door_open_timeout_seconds))
                result.push_back({RuleSignalKind::DoorClosedAfterLongOpen,RuleTone::Expected,
                    "door-left-open:"+door->opening_event_id,"door_closed",duration,true,true});
            door->open=false;
            door->anchor_at=trusted_occurrence?event.occurred_at:0;
            door->timer_anchor_trusted=trusted_occurrence;
            door->anchor_event_id=event.key.str();
            door->observed_at=std::max(door->observed_at,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
            door->alerted=false;
            door->activity_seen=!trusted_occurrence || !state.last_activity_time_trusted ||
                (state.last_indoor_motion_at && *state.last_indoor_motion_at>=event.occurred_at);
        } else {
            // A later close observation advances source chronology but does
            // not reset or duplicate the existing post-door timer anchor.
            door->observed_at=std::max(door->observed_at,event.occurred_at);
            door->last_event_id=event.key.str();
            door->last_origin_session=event.key.session_id;
            door->last_sequence=event.key.sequence;
        }
    }
    // Backlog remains chronological evidence in the journal/cloud, but must
    // not move live activity, morning or night state backwards.
    if (is_activity(event.kind) && trusted_occurrence && state.last_activity_at &&
        event.occurred_at < *state.last_activity_at) return result;

    if (trusted_occurrence && !state.monitoring_started_at.has_value())
        state.monitoring_started_at = event.occurred_at;

    const bool is_motion = event.kind == EventKind::Motion;
    const bool in_night = config.night_activity_enabled &&
        occurrence_interval_inside(config.night_start_minute,config.night_end_minute);

    // Reset night counters when a daytime event proves the night window has ended.
    if (trusted_occurrence && !in_night && state.night_window_active) {
        state.night_window_active = false;
        state.night_bathroom_visits = 0;
        state.night_common_visits = 0;
        state.last_night_bathroom_at.reset();
        state.last_night_common_at.reset();
        state.night_bathroom_alerted = false;
        state.night_common_alerted = false;
    }
    // A bounded interval wholly inside the night window is enough to make
    // the persisted visit counters belong to this night. Requiring a
    // zero-uncertainty point here let a qualified positive visit increment a
    // counter without arming its day-boundary reset.
    if (in_night) state.night_window_active = true;

    if (is_activity(event.kind)) {
        const bool anchor_eligible=is_motion ? bounded_occurrence : trusted_occurrence;
        const auto anchor=is_motion ? latest_occurrence : event.occurred_at;
        // Historical backlog cannot replace a newer positive anchor.
        if (anchor_eligible && state.last_activity_at && anchor<*state.last_activity_at)
            return result;
        state.last_activity_time_trusted = anchor_eligible;
        if (!state.last_activity_at || anchor >= *state.last_activity_at) {
            state.last_activity_at = anchor;
            state.last_activity_event_id = event.key.str();
        }
        if (anchor_eligible) state.inactivity_alerted = false;
        if (is_motion && state.door_closed_at.has_value() &&
            (!bounded_occurrence || latest_occurrence >= *state.door_closed_at))
            state.post_door_activity_seen = true;
    }
    if (independent_door) return result;

    if (is_motion) apply_morning_motion();

    // Delayed first Motions retain the exact prospective aggregation policy
    // that produced their associated summary. Never resolve that policy from
    // the Hub's mutable latest setting after irreversible Node aggregation.
    const auto bound_policy = event.activity_episode
        ? event.activity_episode->policy : std::optional<ActivityPolicyBinding>{};
    const bool valid_visit_binding = valid_event_activity_binding(event);
    const auto visit_merge_seconds = bound_policy
        ? static_cast<EpochSeconds>(bound_policy->night_visit_merge_seconds)
        : config.night_visit_merge_seconds;
    if (is_motion && in_night && valid_visit_binding) {
        auto count_visit = [&](const std::string& location, std::optional<EpochSeconds>& last_at,
                               std::uint16_t& count, std::uint16_t threshold, bool& alerted,
                               RuleSignalKind signal_kind, const char* stable_prefix) {
            if (event.location != location) return;
            const bool distinct = !last_at.has_value() ||
                (event.occurred_at-static_cast<EpochSeconds>(event.uncertainty_s)) -
                    *last_at >= visit_merge_seconds;
            if (distinct) {
                if (count < 65535) ++count;
                if (!alerted && count > threshold) {
                    alerted = true;
                    result.push_back({signal_kind, RuleTone::Concern,
                                      std::string(stable_prefix) + event.key.str(), "night_visit_threshold_exceeded",
                                      count, true, false});
                }
            }
            // Merge against the most recent observation, not the first point
            // in a visit. A chain of observations each less than the configured
            // gap remains one visit; the exact boundary stays inclusive.
            if (!last_at || latest_occurrence > *last_at) last_at = latest_occurrence;
        };
        count_visit(config.night_bathroom_location, state.last_night_bathroom_at,
                    state.night_bathroom_visits, config.night_bathroom_visit_threshold,
                    state.night_bathroom_alerted, RuleSignalKind::UnusualNightBathroomActivity,
                    "night-bathroom:");
        count_visit(config.night_common_location, state.last_night_common_at,
                    state.night_common_visits, config.night_common_visit_threshold,
                    state.night_common_alerted, RuleSignalKind::UnusualNightCommonActivity,
                    "night-common:");
    } else if (is_motion && config.night_activity_enabled &&
               occurrence_interval_overlaps(config.night_start_minute,
                                             config.night_end_minute)) {
        // Ambiguous boundary-time positive evidence cannot increment a visit,
        // but it must extend the merge anchor to avoid a false extra visit.
        if (event.location == config.night_bathroom_location &&
            (!state.last_night_bathroom_at || latest_occurrence >
                *state.last_night_bathroom_at))
            state.last_night_bathroom_at = latest_occurrence;
        if (event.location == config.night_common_location &&
            (!state.last_night_common_at || latest_occurrence >
                *state.last_night_common_at))
            state.last_night_common_at = latest_occurrence;
    }

    if (event.kind == EventKind::DoorOpen) {
        // Door contacts can report repeated open observations while the same
        // episode is already active. Keep the first opening as the episode
        // identity so duplicate observations neither restart the timeout nor
        // create another durable concern obligation. A close clears this
        // anchor, allowing the next opening to start a distinct episode.
        if (!state.door_open_event_id.empty()) {
            if (event_key_has_source(state.door_open_event_id, event.key.source_id))
                return result;
        }
        state.door_closed_at.reset();
        state.post_door_activity_seen = false;
        state.post_door_inactivity_alerted = false;
        state.door_opened_at = trusted_occurrence
            ? std::optional<EpochSeconds>{event.occurred_at} : std::nullopt;
        state.door_open_event_id = event.key.str();
        state.door_left_open_alerted = false;
        if (context.mode == HomeMode::Home && config.quiet_hours_enabled &&
            occurrence_interval_inside(config.quiet_start_minute,config.quiet_end_minute)) {
            result.push_back({RuleSignalKind::UnexpectedDoorOpen, RuleTone::Concern,
                              "unexpected-door:" + event.key.str(), "quiet_hours", 0, true, false});
        }
        return result;
    }

    if (event.kind == EventKind::DoorClosed && !state.door_open_event_id.empty()) {
        const auto duration = state.door_opened_at && trusted_occurrence
            ? std::max<EpochSeconds>(0, event.occurred_at - *state.door_opened_at) : 0;
        if (state.door_left_open_alerted ||
            (state.door_opened_at && trusted_occurrence &&
             duration >= config.door_open_timeout_seconds)) {
            result.push_back({RuleSignalKind::DoorClosedAfterLongOpen, RuleTone::Expected,
                              "door-left-open:" + state.door_open_event_id, "door_closed", duration,
                              true, true});
        }
        state.door_opened_at.reset();
        state.door_open_event_id.clear();
        state.door_left_open_alerted = false;
        state.door_closed_at = trusted_occurrence
            ? std::optional<EpochSeconds>{event.occurred_at} : std::nullopt;
        state.post_door_activity_seen = !trusted_occurrence ||
            !state.last_activity_time_trusted ||
            (state.last_indoor_motion_at && *state.last_indoor_motion_at >= event.occurred_at);
        state.post_door_inactivity_alerted = false;
    }
    return result;
}

std::vector<RuleSignalDecision> RulesCore::evaluate_activity_timers(
    ActivityRuleState& state,
    const ActivityRuleConfig& config,
    EpochSeconds now,
    std::uint16_t local_minute,
    RuleEvaluationContext context,
    std::optional<EpochSeconds> continuous_coverage_since) {
    GS_TRACE(gs::log::Category::Rules, "S00", "evaluate_activity_timers.enter", "-");
    std::vector<RuleSignalDecision> result;
    result.reserve(maximum_decisions_per_call);

    // A trusted current local time can close the prior night even when no
    // sensor event happened at the boundary. Do not use an untrusted clock or
    // an invalid local-minute sentinel to clear durable visit state.
    const bool valid_local_time = context.clock_trusted && local_minute < 1440;
    const bool currently_in_night = valid_local_time && config.night_activity_enabled &&
        minute_in_window(local_minute, config.night_start_minute,
                         config.night_end_minute);
    if (state.night_window_active && valid_local_time && !currently_in_night) {
        state.night_window_active = false;
        state.night_bathroom_visits = 0;
        state.night_common_visits = 0;
        state.last_night_bathroom_at.reset();
        state.last_night_common_at.reset();
        state.night_bathroom_alerted = false;
        state.night_common_alerted = false;
    }

    const bool rules_eligible = context.mode == HomeMode::Home &&
        context.coverage == CoverageState::Covered && context.clock_trusted;
    const bool door_duration_eligible = context.mode == HomeMode::Home &&
        context.clock_trusted;
    const auto coverage_spans = [&](EpochSeconds start) {
        return start > 0 && continuous_coverage_since &&
            *continuous_coverage_since > 0 && *continuous_coverage_since <= start;
    };

    // At most one open and one post-close timer per pass, preserving the
    // existing three-decision bound. Each class rotates independently; a
    // newly due source at an earlier vector slot cannot jump the older waiters.
    if (door_duration_eligible && state.independent_doors) {
        const auto select_one=[&](std::uint8_t& cursor,bool open_timer) {
            const auto count=state.door_episodes.size();
            if (count==0) { cursor=0; return; }
            const auto start=static_cast<std::size_t>(cursor)%count;
            for (std::size_t offset=0;offset<count;++offset) {
                const auto index=(start+offset)%count;
                auto& door=state.door_episodes[index];
                if (!door.timer_anchor_trusted) continue;
                const auto duration=std::max<EpochSeconds>(0,now-door.anchor_at);
                const bool due=open_timer
                    ? door.open && !door.alerted && duration>=config.door_open_timeout_seconds
                    : rules_eligible && !door.open && !door.alerted && !door.activity_seen &&
                        config.post_door_inactivity_enabled &&
                        coverage_spans(door.anchor_at) &&
                        duration>=config.post_door_inactivity_seconds;
                if (!due) continue;
                door.alerted=true;
                cursor=static_cast<std::uint8_t>((index+1U)%count);
                if (open_timer)
                    result.push_back({RuleSignalKind::DoorLeftOpen,RuleTone::Concern,
                        "door-left-open:"+door.anchor_event_id,"door_open_timeout",duration,true,false});
                else
                    result.push_back({RuleSignalKind::PostDoorInactivity,RuleTone::Concern,
                        "post-door-inactivity:"+door.anchor_event_id,
                        "no_indoor_activity_after_door_close",duration,true,false});
                return;
            }
            cursor=static_cast<std::uint8_t>(start);
        };
        select_one(state.next_open_timer_slot,true);
        select_one(state.next_post_door_timer_slot,false);
    }

    if (!state.independent_doors && door_duration_eligible && state.door_opened_at.has_value() && !state.door_left_open_alerted) {
        const auto duration = std::max<EpochSeconds>(0, now - *state.door_opened_at);
        if (duration >= config.door_open_timeout_seconds) {
            state.door_left_open_alerted = true;
            result.push_back({RuleSignalKind::DoorLeftOpen, RuleTone::Concern,
                              "door-left-open:" + state.door_open_event_id, "door_open_timeout",
                              duration, true, false});
        }
    }

    const bool daytime = rules_eligible && state.last_activity_time_trusted &&
        config.daytime_inactivity_enabled &&
        minute_in_window(local_minute, config.daytime_start_minute, config.daytime_end_minute);
    const auto inactivity_anchor = state.last_activity_at.has_value()
        ? state.last_activity_at : state.monitoring_started_at;
    if (daytime && inactivity_anchor.has_value() &&
        coverage_spans(*inactivity_anchor) && !state.inactivity_alerted) {
        const auto duration = std::max<EpochSeconds>(0, now - *inactivity_anchor);
        if (duration >= config.daytime_inactivity_seconds) {
            state.inactivity_alerted = true;
            const auto anchor_id = !state.last_activity_event_id.empty()
                ? state.last_activity_event_id
                : "monitor:" + std::to_string(*inactivity_anchor);
            result.push_back({RuleSignalKind::DaytimeInactivity, RuleTone::Concern,
                              "daytime-inactivity:" + anchor_id,
                              "no_activity_threshold", duration, true, false});
        }
    }

    if (!state.independent_doors && rules_eligible && config.post_door_inactivity_enabled && state.door_closed_at.has_value() &&
        coverage_spans(*state.door_closed_at) && !state.post_door_activity_seen &&
        !state.post_door_inactivity_alerted) {
        const auto duration = std::max<EpochSeconds>(0, now - *state.door_closed_at);
        if (duration >= config.post_door_inactivity_seconds) {
            state.post_door_inactivity_alerted = true;
            result.push_back({RuleSignalKind::PostDoorInactivity, RuleTone::Concern,
                              "post-door-inactivity:" + std::to_string(*state.door_closed_at),
                              "no_indoor_activity_after_door_close", duration, true, false});
        }
    }
    return result;
}

}  // namespace gs
