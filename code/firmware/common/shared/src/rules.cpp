// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module S02 Deterministic rules core
// Pure domain rules. Hardware adapters translate GPIO/RF input into DomainEvent before entering here.

#include "gs/rules.hpp"
#include "gs/logging.hpp"

#include <algorithm>
#include <limits>

namespace gs {

namespace {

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

bool RulesCore::activity_admission_ready(const ActivityRuleState& state, const DomainEvent& event) {
    if (!state.independent_doors || event.is_test ||
        (event.kind != EventKind::DoorOpen && event.kind != EventKind::DoorClosed)) return true;
    return state.door_episodes.size() < ActivityRuleState::maximum_door_sources ||
        std::any_of(state.door_episodes.begin(),state.door_episodes.end(),[&](const DoorEpisode& door) {
            return door.source_id == event.key.source_id &&
                door.physical_device_id == event.key.physical_device_id;
        });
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
    if (event.is_test || event.kind == EventKind::MotionSummary ||
        !activity_admission_ready(state,event)) return result;
    if (state.independent_doors && event.kind == EventKind::Motion) {
        if (!state.last_indoor_motion_at || event.occurred_at > *state.last_indoor_motion_at)
            state.last_indoor_motion_at = event.occurred_at;
        for (auto& door:state.door_episodes)
            if (!door.open && event.occurred_at >= door.anchor_at) door.activity_seen = true;
    }
    const bool independent_door = state.independent_doors &&
        (event.kind == EventKind::DoorOpen || event.kind == EventKind::DoorClosed);
    if (independent_door) {
        auto door = std::find_if(state.door_episodes.begin(),state.door_episodes.end(),[&](const DoorEpisode& row) {
            return row.source_id == event.key.source_id && row.physical_device_id == event.key.physical_device_id;
        });
        if (door != state.door_episodes.end() && event.occurred_at < door->observed_at) return result;
        if (door == state.door_episodes.end()) {
            state.door_episodes.push_back({event.key.source_id,event.key.physical_device_id,
                event.key.str(),event.occurred_at,event.occurred_at,false,false,true});
            door = std::prev(state.door_episodes.end());
        }
        door->observed_at = event.occurred_at;
        if (event.kind == EventKind::DoorOpen && !door->open) {
            door->open = true;
            door->anchor_at = event.occurred_at;
            door->anchor_event_id = event.key.str();
            door->alerted = false;
            door->activity_seen = false;
            if (context.mode == HomeMode::Home && context.clock_trusted && config.quiet_hours_enabled &&
                minute_in_window(local_minute,config.quiet_start_minute,config.quiet_end_minute))
                result.push_back({RuleSignalKind::UnexpectedDoorOpen,RuleTone::Concern,
                    "unexpected-door:"+event.key.str(),"quiet_hours",0,true,false});
        } else if (event.kind == EventKind::DoorClosed && door->open) {
            const auto duration = std::max<EpochSeconds>(0,event.occurred_at-door->anchor_at);
            if (door->alerted || duration >= config.door_open_timeout_seconds)
                result.push_back({RuleSignalKind::DoorClosedAfterLongOpen,RuleTone::Expected,
                    "door-left-open:"+door->anchor_event_id,"door_closed",duration,true,true});
            door->open = false;
            door->anchor_at = event.occurred_at;
            door->anchor_event_id = event.key.str();
            door->alerted = false;
            door->activity_seen = state.last_indoor_motion_at && *state.last_indoor_motion_at >= event.occurred_at;
        }
    }
    // Backlog remains chronological evidence in the journal/cloud, but must
    // not move live activity, morning or night state backwards.
    if (is_activity(event.kind) && state.last_activity_at &&
        event.occurred_at < *state.last_activity_at) return result;

    if (!state.monitoring_started_at.has_value()) state.monitoring_started_at = event.occurred_at;

    const bool is_motion = event.kind == EventKind::Motion;
    const bool in_morning = config.morning_sequence_enabled &&
        minute_in_window(local_minute, config.morning_start_minute, config.morning_end_minute);
    const bool in_night = config.night_activity_enabled &&
        minute_in_window(local_minute, config.night_start_minute, config.night_end_minute);

    // Reset night counters when a daytime event proves the night window has ended.
    if (!in_night && state.night_window_active) {
        state.night_window_active = false;
        state.night_bathroom_visits = 0;
        state.night_common_visits = 0;
        state.last_night_bathroom_at.reset();
        state.last_night_common_at.reset();
        state.night_bathroom_alerted = false;
        state.night_common_alerted = false;
    }
    if (in_night) state.night_window_active = true;

    if (is_activity(event.kind)) {
        state.last_activity_at = event.occurred_at;
        state.last_activity_time_trusted = true;
        state.last_activity_event_id = event.key.str();
        state.inactivity_alerted = false;
        if (is_motion && state.door_closed_at.has_value()) state.post_door_activity_seen = true;
    }
    if (independent_door) return result;

    if (is_motion && in_morning) {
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
    }

    if (is_motion && in_night) {
        auto count_visit = [&](const std::string& location, std::optional<EpochSeconds>& last_at,
                               std::uint16_t& count, std::uint16_t threshold, bool& alerted,
                               RuleSignalKind signal_kind, const char* stable_prefix) {
            if (event.location != location) return;
            const bool distinct = !last_at.has_value() ||
                event.occurred_at - *last_at >= config.night_visit_merge_seconds;
            if (!distinct) return;
            last_at = event.occurred_at;
            if (count < 65535) ++count;
            if (!alerted && count > threshold) {
                alerted = true;
                result.push_back({signal_kind, RuleTone::Concern,
                                  std::string(stable_prefix) + event.key.str(), "night_visit_threshold_exceeded",
                                  count, true, false});
            }
        };
        count_visit(config.night_bathroom_location, state.last_night_bathroom_at,
                    state.night_bathroom_visits, config.night_bathroom_visit_threshold,
                    state.night_bathroom_alerted, RuleSignalKind::UnusualNightBathroomActivity,
                    "night-bathroom:");
        count_visit(config.night_common_location, state.last_night_common_at,
                    state.night_common_visits, config.night_common_visit_threshold,
                    state.night_common_alerted, RuleSignalKind::UnusualNightCommonActivity,
                    "night-common:");
    }

    if (event.kind == EventKind::DoorOpen) {
        // Door contacts can report repeated open observations while the same
        // episode is already active. Keep the first opening as the episode
        // identity so duplicate observations neither restart the timeout nor
        // create another durable concern obligation. A close clears this
        // anchor, allowing the next opening to start a distinct episode.
        if (state.door_opened_at.has_value()) {
            if (event_key_has_source(state.door_open_event_id, event.key.source_id))
                return result;
        }
        state.door_closed_at.reset();
        state.post_door_activity_seen = false;
        state.post_door_inactivity_alerted = false;
        state.door_opened_at = event.occurred_at;
        state.door_open_event_id = event.key.str();
        state.door_left_open_alerted = false;
        if (context.mode == HomeMode::Home && context.clock_trusted &&
            config.quiet_hours_enabled &&
            minute_in_window(local_minute, config.quiet_start_minute, config.quiet_end_minute)) {
            result.push_back({RuleSignalKind::UnexpectedDoorOpen, RuleTone::Concern,
                              "unexpected-door:" + event.key.str(), "quiet_hours", 0, true, false});
        }
        return result;
    }

    if (event.kind == EventKind::DoorClosed && state.door_opened_at.has_value()) {
        const auto duration = std::max<EpochSeconds>(0, event.occurred_at - *state.door_opened_at);
        if (state.door_left_open_alerted || duration >= config.door_open_timeout_seconds) {
            result.push_back({RuleSignalKind::DoorClosedAfterLongOpen, RuleTone::Expected,
                              "door-left-open:" + state.door_open_event_id, "door_closed", duration,
                              true, true});
        }
        state.door_opened_at.reset();
        state.door_open_event_id.clear();
        state.door_left_open_alerted = false;
        state.door_closed_at = event.occurred_at;
        state.post_door_activity_seen = false;
        state.post_door_inactivity_alerted = false;
    }
    return result;
}

std::vector<RuleSignalDecision> RulesCore::evaluate_activity_timers(
    ActivityRuleState& state,
    const ActivityRuleConfig& config,
    EpochSeconds now,
    std::uint16_t local_minute,
    RuleEvaluationContext context) {
    GS_TRACE(gs::log::Category::Rules, "S00", "evaluate_activity_timers.enter", "-");
    std::vector<RuleSignalDecision> result;
    result.reserve(maximum_decisions_per_call);

    const bool rules_eligible = context.mode == HomeMode::Home &&
        context.coverage == CoverageState::Covered && context.clock_trusted;

    // At most one open and one post-close timer per pass, preserving the
    // existing three-decision bound and leaving other due episodes selected.
    if (rules_eligible && state.independent_doors) {
        bool open_emitted=false, close_emitted=false;
        for (auto& door:state.door_episodes) {
            const auto duration=std::max<EpochSeconds>(0,now-door.anchor_at);
            if (door.alerted) continue;
            if (door.open && !open_emitted && duration>=config.door_open_timeout_seconds) {
                door.alerted=true; open_emitted=true;
                result.push_back({RuleSignalKind::DoorLeftOpen,RuleTone::Concern,
                    "door-left-open:"+door.anchor_event_id,"door_open_timeout",duration,true,false});
            } else if (!door.open && !close_emitted && !door.activity_seen &&
                config.post_door_inactivity_enabled && duration>=config.post_door_inactivity_seconds) {
                door.alerted=true; close_emitted=true;
                result.push_back({RuleSignalKind::PostDoorInactivity,RuleTone::Concern,
                    "post-door-inactivity:"+door.anchor_event_id,
                    "no_indoor_activity_after_door_close",duration,true,false});
            }
        }
    }

    if (!state.independent_doors && rules_eligible && state.door_opened_at.has_value() && !state.door_left_open_alerted) {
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
    if (daytime && inactivity_anchor.has_value() && !state.inactivity_alerted) {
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
        !state.post_door_activity_seen && !state.post_door_inactivity_alerted) {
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
