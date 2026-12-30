#include "gs/rules.hpp"

#include <iostream>

using namespace gs;

static DomainEvent event(std::uint64_t sequence, EventKind kind,
                         EpochSeconds occurred_at) {
    DomainEvent value{{"ap-e-node", 7, sequence}, kind, "kitchen",
                      occurred_at * 1000, occurred_at, occurred_at, 0,
                      3800, false};
    return value;
}

int main() {
    ActivityRuleConfig inactivity;
    inactivity.daytime_inactivity_seconds = 300;
    const RuleEvaluationContext eligible{HomeMode::Home,
        CoverageState::Covered, true};

    ActivityRuleState exact_observations;
    ActivityRuleState summary_route;
    RulesCore::apply_activity_event(exact_observations, inactivity,
        event(1, EventKind::Motion, 1000), 600, eligible);
    RulesCore::apply_activity_event(exact_observations, inactivity,
        event(2, EventKind::Motion, 1199), 600, eligible);
    RulesCore::apply_activity_event(summary_route, inactivity,
        event(1, EventKind::Motion, 1000), 600, eligible);
    auto exact_summary = event(2, EventKind::MotionSummary, 1199);
    exact_summary.motion_aggregate = DomainEvent::MotionAggregate{
        1, 1100000, 1199000};
    const auto summary_signals = RulesCore::apply_activity_event(
        summary_route, inactivity, exact_summary, 600, eligible);
    const auto exact_timer = RulesCore::evaluate_activity_timers(
        exact_observations, inactivity, 1498, 600, eligible);
    const auto summary_timer = RulesCore::evaluate_activity_timers(
        summary_route, inactivity, 1498, 600, eligible);
    std::cout << "daytime exact_last=" << *exact_observations.last_activity_at
              << " summary_last=" << *summary_route.last_activity_at
              << " summary_signals=" << summary_signals.size()
              << " exact_timer=" << exact_timer.size()
              << " summary_timer=" << summary_timer.size() << '\n';

    auto missing_epoch = event(3, EventKind::MotionSummary, 0);
    missing_epoch.monotonic_ms = 1199000;
    missing_epoch.received_at = 1498;
    missing_epoch.uncertainty_s = 86400;
    missing_epoch.motion_aggregate = DomainEvent::MotionAggregate{
        1, 1100000, 1199000};
    ActivityRuleState c3_shape;
    RulesCore::apply_activity_event(c3_shape, inactivity,
        event(1, EventKind::Motion, 1000), 600, eligible);
    RulesCore::apply_activity_event(c3_shape, inactivity,
        missing_epoch, 600, eligible);
    std::cout << "c3_shape last_activity=" << *c3_shape.last_activity_at
              << " summary_occurred_at=" << missing_epoch.occurred_at
              << " summary_received_at=" << missing_epoch.received_at << '\n';

    auto c3_first = event(4, EventKind::Motion, 0);
    c3_first.monotonic_ms = 1000000;
    c3_first.received_at = 1000;
    c3_first.uncertainty_s = 86400;
    ActivityRuleState c3_first_state;
    RulesCore::apply_activity_event(c3_first_state, inactivity,
        c3_first, 600, eligible);
    const auto c3_first_timer = RulesCore::evaluate_activity_timers(
        c3_first_state, inactivity, 1300, 600, eligible);
    std::cout << "c3_first last_activity=" << *c3_first_state.last_activity_at
              << " time_trusted=" << c3_first_state.last_activity_time_trusted
              << " timer=" << c3_first_timer.size() << '\n';

    ActivityRuleConfig post_door_config;
    post_door_config.post_door_inactivity_seconds = 300;
    ActivityRuleState post_door;
    post_door.independent_doors = true;
    RulesCore::apply_activity_event(post_door, post_door_config,
        event(10, EventKind::DoorOpen, 2000), 600, eligible);
    RulesCore::apply_activity_event(post_door, post_door_config,
        event(11, EventKind::Motion, 2010), 600, eligible);
    RulesCore::apply_activity_event(post_door, post_door_config,
        event(12, EventKind::DoorClosed, 2020), 600, eligible);
    auto after_close = event(13, EventKind::MotionSummary, 2030);
    after_close.motion_aggregate = DomainEvent::MotionAggregate{
        1, 2025000, 2030000};
    RulesCore::apply_activity_event(post_door, post_door_config,
        after_close, 600, eligible);
    const auto post_door_signals = RulesCore::evaluate_activity_timers(
        post_door, post_door_config, 2320, 600, eligible);
    std::cout << "post_door rows=" << post_door.door_episodes.size()
              << " activity_seen="
              << post_door.door_episodes.front().activity_seen
              << " signals=" << post_door_signals.size() << '\n';

    return exact_timer.empty() && summary_timer.size() == 1 &&
        c3_shape.last_activity_at == std::optional<EpochSeconds>{1000} &&
        c3_first_state.last_activity_at == std::optional<EpochSeconds>{0} &&
        c3_first_state.last_activity_time_trusted &&
        c3_first_timer.size() == 1 &&
        !post_door.door_episodes.front().activity_seen &&
        post_door_signals.size() == 1 ? 0 : 1;
}
