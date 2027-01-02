// Ghar Sajag traceability edition 2.0 | source release 1.5.4
// @module T01 Simulation/CI
// @requirements E08, E10, V01, AI01, AI03, NFR-08
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// The Makefile builds host C++17 and runs Python/JavaScript tests plus simulator fixtures. Tests prove
// their asserted paths, not every SRD criterion. Keep a clean command transcript and attach additional
// scenario tests as requirements are integrated.

#include "cloud_sync/cloud_sync.hpp"
#include "event_processing/coverage/coverage.hpp"
#include "gs/rules.hpp"
#include "gs/protocol.hpp"
#include "gs/activity_episode.hpp"
#include "firmware/common/transport/data_plane_codec.hpp"
#include "firmware/common/transport/session_id.hpp"
#include "event_processing/ingest/ingest.hpp"
#include "firmware/hub/runtime/hub_runtime.hpp"
#include "firmware/hub/runtime/hub_event_log.hpp"
#include "firmware/node/runtime/node_runtime.hpp"
#include "lifecycle/configuration/config_service.hpp"
#include "lifecycle/lifecycle.hpp"
#include "power/power.hpp"
#include "communication/radio/node_radio.hpp"
#include "routines/routine_service.hpp"
#include "security.hpp"
#include "sensing/sensing.hpp"
#include "storage/journal.hpp"
#include "storage/node_store.hpp"
#include "runtime/time/clock.hpp"
#include "runtime/ui/resident_ui.hpp"
#include "tests/support/host/logging/file_log_sink.hpp"
#include "gs/feature_flags.hpp"

#include <iostream>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int checks = 0;

class CountingSink final : public gs::log::Sink {
public:
    // @requirements E08, E10, V01, AI01, AI03, NFR-08
    // Perform host file output synchronously; target firmware needs a single-owner bounded asynchronous
    // writer.
    void write(const char* record, std::size_t length) noexcept override {
        ++records;
        const std::string value(record, length);
        if (value.find("level=ERROR") != std::string::npos) ++errors;
        if (value.find("level=TRACE") != std::string::npos) ++traces;
    }
    int records{0}; int errors{0}; int traces{0};
};

void check(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

gs::DomainEvent event(std::uint64_t sequence, gs::EventKind kind, gs::EpochSeconds at,
                      const std::string& source = "node-1", const std::string& location = "kitchen") {
    return {{source, 7, sequence}, kind, location, at * 1000, at, at, 0, 3800, false};
}

std::optional<gs::EpochSeconds> continuously_covered(gs::EpochSeconds since) {
    return since;
}

class AcceptingVerifier final : public gs::SignatureVerifier {
public:
    bool verify(const std::string& payload, const std::string& signature) const override {
        return payload.find("esp32-c3") != std::string::npos && signature == "test-signature";
    }
};

class FakeSessionStore final : public gs::transport::SessionCounterStore {
public:
    bool load(std::uint64_t& value, bool& found) override {
        if (!load_ok) return false;
        value = persisted;
        found = has_value;
        return true;
    }

    bool save(std::uint64_t value) override {
        if (!save_ok) return false;
        persisted = value;
        has_value = true;
        return true;
    }

    std::uint64_t persisted{0};
    bool has_value{false};
    bool load_ok{true};
    bool save_ok{true};
};

void test_node_modules() {
    gs::node::QualifiedInput pir(gs::EventKind::Motion, std::nullopt, 25, 1000);
    check(!pir.sample(false, 0), "initial PIR sample must not emit");
    check(!pir.sample(true, 10), "edge must debounce");
    check(pir.sample(true, 40) == gs::EventKind::Motion, "stable PIR rise must emit motion");
    check(!pir.sample(false, 50), "PIR inactive edge has no business event");

    gs::node::NodeStore store(2);
    check(store.append(event(1, gs::EventKind::Motion, 100)), "business event persists");
    check(!store.acknowledge({"node-1", 7, 1}, gs::AckClass::ReceivedVolatile), "volatile ack cannot retire business event");
    check(store.acknowledge({"node-1", 7, 1}, gs::AckClass::Durable), "durable ack retires event");

    gs::node::NodeRadio radio(2);
    check(radio.enqueue(event(2, gs::EventKind::DoorOpen, 101), 0), "radio queue accepts event");
    check(radio.next_due(0).has_value(), "queued event is due immediately");
    check(!radio.apply_ack({"node-1", 7, 2}, gs::AckClass::ReceivedVolatile), "radio preserves business event on volatile ack");
    check(radio.apply_ack({"node-1", 7, 2}, gs::AckClass::Durable), "radio retires durable ack");

    gs::node::NodeRuntime bounded("node-capacity", 7, 2, 4);
    check(bounded.can_admit_motion(), "empty runtime admits motion");
    const auto admitted_first = bounded.record(gs::EventKind::Motion, "room", 1, 0);
    const auto admitted_second = bounded.record(gs::EventKind::Motion, "room", 2, 0);
    check(admitted_first && admitted_second && !bounded.can_admit_motion(),
          "full retained store rejects motion even when radio has space");
    check(bounded.motion_admission_blocks() == gs::node::NodeRuntime::StoreCapacity,
          "admission diagnostics distinguish retained-store exhaustion");
    gs::node::NodeRuntime radio_limited(
        "node-radio-capacity", 7, 8, 4,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    for (int i = 0; i < 3; ++i)
        check(radio_limited.record(gs::EventKind::Motion, "room", i + 1, 0).has_value(),
              "ordinary motion uses unreserved radio slots");
    check(radio_limited.motion_admission_blocks() == 0 && radio_limited.can_admit_motion(),
          "bounded TX-window pressure does not reject an available durable inventory slot");
    const auto buffered = radio_limited.record(gs::EventKind::Motion, "room", 4, 0);
    check(buffered && radio_limited.persisted() == 4 && radio_limited.pending() == 3,
          "durable inventory accepts beyond the bounded TX window without mutating EventKey");
    check(radio_limited.acknowledge(*radio_limited.oldest_pending_key(),
                                    gs::AckClass::Durable, 5) &&
          radio_limited.pending() == 3 && radio_limited.has_pending_key(*buffered),
          "durable ACK refills the exact TX window from retained inventory");
    gs::node::NodeRuntime heartbeat_window(
        "node-heartbeat-window", 7, 8, 2,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    const auto heartbeat_first = heartbeat_window.record(gs::EventKind::Motion, "room", 1, 0);
    const auto heartbeat = heartbeat_window.record(gs::EventKind::Heartbeat, "", 2, 0);
    const auto motion_behind_heartbeat =
        heartbeat_window.record(gs::EventKind::Motion, "room", 3, 0);
    check(heartbeat_first && heartbeat && motion_behind_heartbeat &&
          heartbeat_window.pending() == 2 &&
          heartbeat_window.acknowledge(*heartbeat, gs::AckClass::ReceivedVolatile, 4) &&
          heartbeat_window.has_pending_key(*motion_behind_heartbeat) &&
          !heartbeat_window.has_pending_key(*heartbeat) && heartbeat_window.pending() == 2,
          "volatile nonbusiness ACK did not refill the candidate TX window");
    check(bounded.acknowledge(*admitted_first, gs::AckClass::Durable) &&
          bounded.can_admit_motion(), "durable retirement restores motion capacity");

    gs::node::NodeRuntime legacy_radio_full("legacy-radio-capacity", 7, 8, 1);
    const auto legacy_first = legacy_radio_full.record(gs::EventKind::Motion, "room", 1, 0);
    const auto legacy_rejected = legacy_radio_full.record(gs::EventKind::Motion, "room", 2, 0);
    check(legacy_first && !legacy_rejected && legacy_radio_full.persisted() == 1 &&
          legacy_radio_full.next_sequence() == 2 && !legacy_radio_full.can_admit_motion(),
          "legacy coupled writer changed admission when its TX queue filled");

    gs::node::NodeRadio paced_radio(2);
    check(paced_radio.enqueue(event(10, gs::EventKind::DoorOpen, 101), 0) &&
          paced_radio.enqueue(event(11, gs::EventKind::DoorClosed, 102), 0),
          "paced radio admits bounded work");
    const auto paced_first = paced_radio.next_due(0);
    check(paced_first && paced_first->key.sequence == 10,
          "paced radio selects the first due identity");
    paced_radio.record_transport_result(paced_first->key, false, 0);
    check(paced_radio.next_due_at() == 0,
          "older retry does not postpone the fresh event deadline");
    const auto paced_second = paced_radio.next_due(0);
    check(paced_second && paced_second->key.sequence == 11,
          "fresh event transmits while the older event awaits its own retry");
    paced_radio.record_transport_result(paced_second->key, true, 0);
    check(paced_radio.apply_ack(paced_second->key, gs::AckClass::Durable) &&
          paced_radio.contains(paced_first->key) && !paced_radio.next_due(200),
          "fresh ACK leaves the old identity and backoff intact");
    const auto old_retry = paced_radio.next_due(*paced_radio.next_due_at());
    check(old_retry && old_retry->key.str() == paced_first->key.str(),
          "old event remains independently eligible for retry");

    gs::node::NodeRadio outage_motion_radio(4);
    const auto old_motion = event(20, gs::EventKind::Motion, 100);
    check(outage_motion_radio.enqueue(old_motion, 0), "outage motion retry is queued");
    const auto old_attempt = outage_motion_radio.next_due(0);
    check(old_attempt && old_attempt->key.sequence == 20,
          "outage motion retry starts immediately");
    outage_motion_radio.record_transport_result(old_attempt->key, false, 0);
    outage_motion_radio.set_outage_profile(true, 1000);
    outage_motion_radio.record_transport_result(old_attempt->key, false, 1000);
    const auto new_motion = event(21, gs::EventKind::Motion, 200);
    check(outage_motion_radio.enqueue(new_motion, 2000),
          "fresh activity is retained during confirmed outage");
    check(outage_motion_radio.next_due_at() == 2000,
          "power deadline wakes for the prompt fresh-motion opportunity");
    const auto prompt_motion = outage_motion_radio.next_due(2000);
    check(prompt_motion && prompt_motion->key.sequence == 21,
          "fresh motion gets a prompt first transmission despite the old retry gate");
    outage_motion_radio.record_transport_result(prompt_motion->key, false, 2000);
    const auto next_motion = event(22, gs::EventKind::Motion, 300);
    check(outage_motion_radio.enqueue(next_motion, 3000),
          "subsequent fresh activity remains bounded in outage");
    const auto next_prompt_ms = 62000U + ((21U * 37U) % 101U);
    check(!outage_motion_radio.next_due(next_prompt_ms - 1U),
          "new-motion opportunity remains rate limited while Hub is unavailable");
    const auto next_prompt = outage_motion_radio.next_due(next_prompt_ms);
    check(next_prompt && next_prompt->key.sequence == 22,
          "the next fresh motion receives the next bounded prompt opportunity");

    gs::node::LifecycleService lifecycle;
    check(!lifecycle.apply({1, "node-1", "kitchen", false, false, 60}).applied, "input-less config is rejected");
    check(lifecycle.apply({1, "node-1", "kitchen", true, false, 60}).applied, "valid node config applies");
    check(!lifecycle.apply({1, "node-1", "kitchen", true, false, 60}).applied, "stale version is rejected");
    lifecycle.open_service_window(1000);
    check(lifecycle.service_window_open(120000), "physical service window is bounded and open");
    check(!lifecycle.service_window_open(122000), "service window closes");

    gs::node::PowerPolicy power;
    check(power.classify(3500, true).band == gs::node::BatteryBand::Low, "calibrated low battery classification");
    check(power.classify(3500, false).band == gs::node::BatteryBand::Unknown, "uncalibrated voltage stays unknown");
    check(power.plan({1, "n", "room", true, false, 60}, true, gs::node::BatteryBand::Normal).wake_after_ms == 10000,
          "pending retry shortens wake interval");
    gs::node::PowerObservation power_input;
    power_input.now_ms = 100;
    power_input.next_health_ms = 60000;
    auto decision = power.evaluate(power_input);
    check(decision.state == gs::node::PowerRuntimeState::BootAuth &&
          !decision.future_sleep_eligible &&
          (decision.inhibitors & gs::node::PowerInhibitAuthentication) != 0,
          "power policy fails awake during authentication");
    power_input.authenticated = true;
    power_input.sensor_ready = true;
    power_input.sensor_safe = true;
    power_input.persistence_clean = true;
    decision = power.evaluate(power_input);
    check(decision.state == gs::node::PowerRuntimeState::ReadyIdle &&
          !decision.future_sleep_eligible &&
          (decision.inhibitors & gs::node::PowerInhibitWakeUnproven) != 0,
          "no proven wake path means no target sleep");
    power_input.wake_proven = true;
    power_input.next_retry_ms = 250;
    decision = power.evaluate(power_input);
    check(decision.future_sleep_eligible && decision.next_deadline_ms == 250,
          "future deadline selects earliest required work");
    power_input.maintenance = true;
    check((power.evaluate(power_input).inhibitors & gs::node::PowerInhibitMaintenance) != 0,
          "maintenance inhibits future sleep");
    power_input.maintenance = false;
    power_input.persistence_clean = false;
    check((power.evaluate(power_input).inhibitors & gs::node::PowerInhibitPersistence) != 0,
          "dirty recovery inhibits future sleep");
    power_input.persistence_clean = true;
    power_input.now_ms = 250;
    check((power.evaluate(power_input).inhibitors & gs::node::PowerInhibitDueWork) != 0,
          "overdue retry cannot sleep");
    power_input.now_ms = 100;
    power_input.pending_work = true;
    for (int attempt = 0; attempt < 3; ++attempt)
        power.observe_unacknowledged_attempt();
    check(power.evaluate(power_input).state == gs::node::PowerRuntimeState::Outage,
          "three unacknowledged attempts select outage policy without changing radio");
    power.observe_authenticated_contact();
    check(power.evaluate(power_input).state == gs::node::PowerRuntimeState::ReadyIdle,
          "authenticated progress exits outage");

    gs::node::EnergyCounters energy;
    energy.record_sensing_loop(2, true);
    energy.record_sensing_loop(3, false);
    energy.record_mac_attempt(true, true);
    energy.record_mac_attempt(false, false);
    energy.record_recovery_commit();
    energy.observe_pending(2);
    energy.observe_pending(1);
    check(energy.sensing_loops == 2 && energy.qualified_pir == 1 &&
          energy.sensor_active_ms == 5 && energy.application_tx_attempts == 1 &&
          energy.mac_send_attempts == 2 && energy.radio_tx_packets == 1 &&
          energy.recovery_nvs_commits == 1 && energy.queue_high_water == 2,
          "owner counters accumulate without event or retry state mutation");
    energy.deep_sleep_ms = 23ULL * 60ULL * 60ULL * 1000ULL;
    energy.awake_ms = 60ULL * 60ULL * 1000ULL;
    energy.sensor_active_ms = 10ULL * 60ULL * 1000ULL;
    energy.radio_tx_ms = 2ULL * 60ULL * 1000ULL;
    energy.radio_rx_ms = 3ULL * 60ULL * 1000ULL;
    gs::node::PowerCalibration calibration;
    calibration.usable_capacity_mah = 2700.0;
    calibration.reserve_percent = 5.0;
    calibration.sleep_current_ma = 0.2;
    calibration.awake_base_current_ma = 18.0;
    calibration.sensor_extra_current_ma = 1.0;
    calibration.radio_tx_extra_current_ma = 70.0;
    calibration.radio_rx_extra_current_ma = 45.0;
    const auto energy_estimate = power.estimate_runtime(energy, calibration, 3900, true);
    check(power.estimate_percent(3900, true) == 65, "battery voltage maps through non-linear SOC curve");
    check(energy_estimate.valid && energy_estimate.average_daily_mah > 20.0 && energy_estimate.estimated_days > 50.0,
          "calibrated usage counters produce a finite battery-life estimate");
    check(!power.estimate_runtime(energy, calibration, 3900, false).valid,
          "uncalibrated voltage cannot produce a runtime promise");

    gs::node::NodeRuntime runtime("node-rt", 3);
    const auto key = runtime.record(gs::EventKind::Motion, "room", 100, 10);
    check(key.has_value() && runtime.persisted() == 1, "node runtime persists before transmit");
    check(runtime.next_transmission(100).has_value(), "node runtime exposes due transmission");
    check(runtime.next_retry_deadline() == 100,
          "power deadline observes existing radio retry without mutating it");
    check(runtime.acknowledge(*key, gs::AckClass::Durable) && runtime.persisted() == 0, "node runtime retires durable ack");
}

void test_hub_modules() {
    gs::hub::PeerRegistry peers;
    peers.authorize("node-1", 7);
    gs::hub::IngestQueue ingest(2);
    check(ingest.callback_copy(event(1, gs::EventKind::Motion, 100), peers), "authorized packet copied");
    auto received = ingest.pop();
    check(received && received->key.sequence == 1, "state task receives copied packet");
    check(!ingest.callback_copy(event(2, gs::EventKind::Motion, 100, "unknown"), peers), "unknown peer rejected");

    gs::hub::HubJournal journal(8);
    check(journal.commit(event(1, gs::EventKind::Motion, 100)) == gs::hub::CommitResult::Stored, "journal stores event");
    check(journal.commit(event(1, gs::EventKind::Motion, 100)) == gs::hub::CommitResult::Duplicate, "journal deduplicates event");

    gs::hub::TrustedClock clock;
    check(!clock.valid_for_absence(0, 2), "unanchored clock blocks absence");
    clock.anchor(1000, 0, 2, 0, 20000);
    check(clock.valid_for_absence(10000, 2), "trusted bounded clock permits absence evaluation");

    gs::hub::CoverageTracker coverage;
    coverage.require_node("node-1");
    check(coverage.current(100) == gs::CoverageState::Unknown, "unseen node means unknown coverage");
    coverage.observe("node-1", 100, 3800);
    check(coverage.current(200) == gs::CoverageState::Unknown,
          "fresh contact cannot substitute for sensing coverage");
    gs::hub::SensorCoverageEvidence sensor_coverage;
    sensor_coverage.state = gs::hub::SensorCoverageEvidenceState::Covered;
    sensor_coverage.reason = gs::hub::SensorCoverageReason::QualifiedSensing;
    sensor_coverage.source_generation = 1;
    sensor_coverage.report_sequence = 1;
    sensor_coverage.confirmed_at = 100;
    sensor_coverage.valid_until = 290;
    sensor_coverage.last_good_continuous_since_at = 100;
    check(coverage.observe_sensor_evidence("node-1", sensor_coverage) &&
          coverage.current(200) == gs::CoverageState::Covered,
          "explicit current sensing evidence covers its bounded interval");
    check(coverage.current(291) == gs::CoverageState::Unknown, "expired evidence becomes unknown");
    coverage.forget_node("node-1");
    check(coverage.reasons(291).empty(), "removed Node still affected coverage");

    gs::RoutineConfig config{"2026-09-07-morning", 100, 200, 230, {"kitchen", "common"}, true};
    gs::hub::RoutineService routine;
    routine.start_window(config, gs::HomeMode::Home);
    routine.set_coverage(gs::CoverageState::Covered);
    routine.apply(event(3, gs::EventKind::Motion, 150));
    check(!routine.deadline(230, true).create, "activity suppresses missing routine incident");

    gs::hub::RoutineService missing;
    missing.set_coverage(gs::CoverageState::Covered);
    check(!missing.deadline(230, true).create &&
          missing.deadline(230, true).reason == "window_not_selected",
          "unselected default routine cannot publish a phantom morning concern");
    missing.start_window(config, gs::HomeMode::Home);
    missing.set_coverage(gs::CoverageState::Covered);
    check(missing.deadline(230, true).create, "covered window without evidence creates incident");
    missing.start_window(config, gs::HomeMode::Home);
    check(!missing.deadline(230, true).create && missing.state().missing_incident_created,
          "repeated identical window retains the incident latch");
    auto revised_window = config;
    revised_window.grace_end_at = 240;
    check(!missing.start_window(revised_window, gs::HomeMode::Home) &&
          !missing.deadline(240, true).create &&
          missing.state().missing_incident_created,
          "changed policy for selected window defers without rearming concern");
    auto unnamed_window = revised_window;
    unnamed_window.window_id.clear();
    check(!missing.start_window(unnamed_window, gs::HomeMode::Home) &&
          missing.state().window_id == config.window_id &&
          missing.state().missing_incident_created,
          "unnamed routine request cannot replace selected durable identity");
    check(!missing.deadline(231, true).create, "stable window creates one incident");

    gs::hub::RoutineService unknown;
    unknown.start_window(config, gs::HomeMode::Home);
    unknown.set_coverage(gs::CoverageState::Unknown);
    check(!unknown.deadline(230, true).create && unknown.deadline(230, true).reason == "coverage_unknown",
          "coverage unknown never becomes confident inactivity");

    gs::hub::RoutineService private_mode;
    private_mode.start_window(config, gs::HomeMode::Privacy);
    private_mode.set_coverage(gs::CoverageState::Covered);
    check(!private_mode.deadline(230, true).create, "privacy suppresses passive incident");

    gs::hub::ResidentUi ui;
    auto call = ui.make_action(gs::hub::ResidentAction::CallFamily, "hub-1", 9, 1, 250);
    check(call.kind == gs::EventKind::CallFamily, "call button produces explicit action");
    check(ui.feedback_for(gs::hub::ResidentAction::CallFamily, false).display_text.find("internet") != std::string::npos,
          "offline feedback is explicit");

    gs::hub::ConfigService configs;
    gs::HomeConfig desired{1, "home-1", "Asia/Kolkata", gs::HomeMode::Home, config, {}};
    check(configs.apply(desired).applied, "valid home config applies");
    check(!configs.apply(desired).applied, "same config version is rejected");
    auto configurable_home = desired;
    configurable_home.version = 2;
    configurable_home.activity_rules.morning_steps = {
        {"bedroom", true, false}, {"bathroom", true, true}, {"kitchen", true, true}};
    check(configs.apply(configurable_home).applied,
          "versioned home config accepts unique bounded configurable morning steps");
    auto duplicate_morning_location = configurable_home;
    duplicate_morning_location.version = 3;
    duplicate_morning_location.activity_rules.morning_steps[2].location = "bathroom";
    check(!configs.apply(duplicate_morning_location).applied,
          "home config rejects duplicate morning locations without replacing active policy");

    journal.commit(call);
    gs::hub::CloudSync cloud(journal);
    cloud.set_connected(true, 0);
    const auto batch = cloud.next_batch(0);
    check(!batch.empty() && batch.front().kind == gs::EventKind::CallFamily, "contact requests are replayed first");
    check(cloud.handle_backend_reply(call.key,
          {gs::hub::BackendReplyStatus::Committed, call.key, true, false}, 0) ==
          gs::hub::BackendReceiptResult::Completed,
          "authenticated backend commit retires outbox item");

    gs::hub::HubRuntime runtime(4, 8);
    runtime.authorize_node("node-1", 7, true);
    runtime.start_window(config, gs::HomeMode::Home);
    check(runtime.radio_callback(event(20, gs::EventKind::Motion, 150)), "runtime callback admits known node");
    const auto processed = runtime.run_state_once();
    check(processed && processed->ack == gs::AckClass::Durable, "state owner commits before durable ack");
    check(runtime.routine_state().activity_seen, "runtime routes committed event to rules");
    const auto evidence_before_retry = runtime.routine_state().evidence_ids.size();
    check(runtime.radio_callback(event(20, gs::EventKind::Motion, 150)),
          "retry of known event enters bounded ingest");
    const auto retry = runtime.run_state_once();
    check(retry && retry->ack == gs::AckClass::Durable && !retry->state_changed &&
          retry->rule_signals.empty() && runtime.journal().size() == 1 &&
          runtime.routine_state().evidence_ids.size() == evidence_before_retry,
          "duplicate event replayed reducer effects after lost ACK");

    gs::hub::HubRuntime replacement_runtime(4, 8);
    replacement_runtime.authorize_node("node-1", 7, true);
    const auto same_logical_event = gs::node_message_from_event(
        event(1, gs::EventKind::Motion, 150));
    check(replacement_runtime.authenticated_radio_message_callback(
              same_logical_event, "node-1", "physical-A", 7, 150) &&
          replacement_runtime.run_state_once().has_value(),
          "old physical device was not admitted");
    check(replacement_runtime.authenticated_radio_message_callback(
              same_logical_event, "node-1", "physical-B", 7, 150) &&
          replacement_runtime.run_state_once().has_value() &&
          replacement_runtime.journal().size() == 2,
          "replacement hardware reused old physical event identity");
    check(replacement_runtime.authenticated_radio_message_callback(
              same_logical_event, "node-1", "physical-A", 7, 150),
          "same physical replay was not admitted for dedupe");
    const auto physical_retry = replacement_runtime.run_state_once();
    check(physical_retry && physical_retry->ack == gs::AckClass::Durable &&
          !physical_retry->state_changed && replacement_runtime.journal().size() == 2,
          "same physical identity was not deduplicated");
    auto queued_before_removal = same_logical_event;
    queued_before_removal.sequence_number = 2;
    check(replacement_runtime.authenticated_radio_message_callback(
              queued_before_removal, "node-1", "physical-A", 7, 150),
          "pre-removal event did not enter ingest");
    replacement_runtime.revoke_node("node-1");
    check(replacement_runtime.ingest_depth() == 0,
          "removed node left an uncommitted event in Hub ingest");
    check(!replacement_runtime.authenticated_radio_message_callback(
              same_logical_event, "node-1", "physical-A", 7, 150),
          "removed node retained HubRuntime admission");
    replacement_runtime.authorize_node("node-1", 8, true);
    check(replacement_runtime.authenticated_radio_message_callback(
              same_logical_event, "node-1", "physical-B", 8, 150, 500) &&
          replacement_runtime.node_online("node-1", 500),
          "new authenticated replacement could not reuse logical slot");
    gs::NodeHealthSnapshot health_one;
    health_one.node_id = "node-1";
    health_one.session_id = 8;
    health_one.health_sequence = 1;
    health_one.free_heap = 50000;
    replacement_runtime.authorize_node("node-2", 3, true);
    auto health_two = health_one;
    health_two.node_id = "node-2";
    health_two.session_id = 3;
    health_two.free_heap = 40000;
    check(replacement_runtime.observe_authenticated_health(health_one, "node-1", 8, 1000) &&
          replacement_runtime.observe_authenticated_health(health_two, "node-2", 3, 1000),
          "independent authenticated health was not recorded");
    check(replacement_runtime.node_health("node-1")->snapshot.free_heap == 50000 &&
          replacement_runtime.node_health("node-2")->snapshot.free_heap == 40000,
          "per-node health state was contaminated");
    check(!replacement_runtime.observe_authenticated_health(health_one, "node-2", 3, 2000) &&
          !replacement_runtime.observe_authenticated_health(health_one, "node-1", 7, 2000) &&
          !replacement_runtime.observe_authenticated_health(health_one, "node-1", 8, 2000),
          "wrong identity/session or stale health sequence was accepted");
    check(replacement_runtime.node_online("node-1", 910000) &&
          !replacement_runtime.node_online("node-1", 911001),
          "authenticated health lease did not expire");
    replacement_runtime.authorize_node("node-1", 9, true);
    check(!replacement_runtime.node_health("node-1") &&
          !replacement_runtime.node_online("node-1", 2000) &&
          replacement_runtime.node_health("node-2").has_value(),
          "one Node rejoin disturbed another Node's health");
    replacement_runtime.revoke_node("node-2");
    check(!replacement_runtime.node_health("node-2") &&
          !replacement_runtime.node_online("node-2", 2000),
          "removed Node retained health/liveness state");
    check(gs::EventKey{"a/b", 7, 1, "c"}.str() !=
          gs::EventKey{"b", 7, 1, "c/a"}.str(),
          "physical and logical delimiters collided");
}

void test_bat_c5_health_and_lease() {
    constexpr gs::Milliseconds quiet_ms =
        120000; // Historical BAT-C5 deployment profile
    constexpr gs::Milliseconds lease_ms =
        310000; // Historical BAT-C5 deployment profile
    check(quiet_ms == 120000 && lease_ms == 310000 &&
          lease_ms - 2 * quiet_ms == 70000,
          "quiet health and Hub lease have a retry/scheduling safety margin");

    gs::node::NodeHealthCadence cadence(quiet_ms, quiet_ms);
    check(!cadence.due(quiet_ms - 1, false, false, false, false) &&
          cadence.due(quiet_ms, false, false, false, false),
          "quiet Node offers health at the bounded silence deadline");
    cadence.observe_authenticated_contact(90000);
    check(!cadence.due(209999, false, false, false, false) &&
          cadence.due(210000, false, false, false, false),
          "authenticated application contact defers redundant NodeHealth");
    check(!cadence.due(210000, true, false, false, false) &&
          !cadence.due(210000, false, true, false, false) &&
          !cadence.due(210000, false, true, true, false) &&
          !cadence.due(210000, false, false, false, true),
          "application work, outage and maintenance outrank routine health");
    cadence.observe_health_attempt(210000);
    check(!cadence.due(329999, false, false, false, false) &&
          cadence.due(330000, false, false, false, false),
          "quiet health repeats without a new task or telemetry type");

    gs::hub::HubRuntime hub(4, 8);
    hub.set_node_offline_timeout("quiet-node", 310);
    hub.authorize_node("quiet-node", 7, false);
    check(!hub.observe_authenticated_contact("unknown", 7, 1) &&
          !hub.observe_authenticated_contact("quiet-node", 8, 1) &&
          !hub.node_online("quiet-node", 1),
          "unknown or stale-session contact cannot refresh Hub liveness");
    check(hub.observe_authenticated_contact("quiet-node", 7, 1000) &&
          hub.node_online("quiet-node", 241000) &&
          hub.node_online("quiet-node", 311000) &&
          !hub.node_online("quiet-node", 311001),
          "authenticated rejoin covers two quiet health opportunities then expires");
    check(!hub.observe_authenticated_contact("quiet-node", 7, 999) &&
          !hub.node_online("quiet-node", 311001),
          "older contact cannot move the Hub lease backward");

    hub.authorize_node("quiet-node", 8, false);
    check(!hub.node_online("quiet-node", 120000) &&
          !hub.observe_authenticated_contact("quiet-node", 7, 120000) &&
          hub.observe_authenticated_contact("quiet-node", 8, 120000),
          "fresh authenticated rejoin replaces the previous session lease");
    auto app = gs::node_message_from_event(
        event(1, gs::EventKind::Motion, 150, "quiet-node"));
    app.session_id = 8;
    check(hub.authenticated_radio_message_callback(
              app, "quiet-node", "physical-quiet", 8, 0, 200000) &&
          hub.node_online("quiet-node", 510000) &&
          !hub.node_online("quiet-node", 510001),
          "authenticated application event refreshes Hub liveness without health");
    hub.revoke_node("quiet-node");
    check(!hub.observe_authenticated_contact("quiet-node", 8, 510002) &&
          !hub.node_online("quiet-node", 510002),
          "revoked Node cannot refresh Hub liveness");

    gs::hub::HubRuntime quiet(4, 8);
    quiet.authorize_node("quiet-node", 9, true);
    gs::RoutineConfig window;
    window.window_id = "health-only";
    window.start_at = 100;
    window.end_at = 110;
    window.grace_end_at = 120;
    quiet.start_window(window, gs::HomeMode::Home);
    gs::NodeHealthSnapshot health;
    health.node_id = "quiet-node";
    health.session_id = 9;
    health.health_sequence = 1;
    health.free_heap = 40000;
    check(!quiet.observe_authenticated_health(health, "quiet-node", 8, 1000, 100) &&
          quiet.deadline(120, true).reason == "coverage_unknown",
          "wrong-session health cannot establish routine coverage");
    check(quiet.observe_authenticated_health(health, "quiet-node", 9, 1000) &&
          quiet.deadline(120, true).reason == "coverage_unknown",
          "health without trusted UTC cannot invent routine coverage");
    ++health.health_sequence;
    check(quiet.observe_authenticated_health(health, "quiet-node", 9, 2000, 101) &&
          quiet.deadline(119, true).reason == "window_not_due" &&
          quiet.deadline(120, true).reason == "no_qualifying_evidence",
          "authenticated health with trusted UTC permits existing covered absence rule");
    check(!quiet.routine_state().activity_seen && !quiet.routine_state().explicit_ok &&
          quiet.journal().size() == 0,
          "NodeHealth coverage never fabricates resident activity or a Node event");
    check(quiet.deadline(1012, true).reason == "coverage_unknown" &&
          !quiet.observe_authenticated_health(health, "quiet-node", 9, 3000, 1012) &&
          quiet.deadline(1012, true).reason == "coverage_unknown",
          "expired coverage cannot be renewed by replayed health sequence");
}


void test_ap_e_summary_rule_equivalence() {
    gs::ActivityRuleConfig routines;
    routines.morning_sequence_enabled=true;
    routines.morning_start_minute=6*60;
    routines.morning_end_minute=11*60;
    routines.morning_sequence_window_seconds=7200;
    routines.morning_bedroom_location="bedroom";
    const gs::RuleEvaluationContext covered_home{
        gs::HomeMode::Home,gs::CoverageState::Covered,true};
    gs::ActivityRuleState raw_repeat_morning;
    gs::ActivityRuleState summarized_repeat_morning;
    gs::RulesCore::apply_activity_event(raw_repeat_morning, routines,
        event(190, gs::EventKind::Motion, 100, "morning-node", "bedroom"), 359);
    gs::RulesCore::apply_activity_event(summarized_repeat_morning, routines,
        event(190, gs::EventKind::Motion, 100, "morning-node", "bedroom"), 359);
    const auto raw_bedroom_repeat=gs::RulesCore::apply_activity_event(
        raw_repeat_morning,routines,
        event(191,gs::EventKind::Motion,200,"morning-node","bedroom"),361);
    auto bedroom_repeat_summary=event(191,gs::EventKind::MotionSummary,
        200,"morning-node","bedroom");
    bedroom_repeat_summary.motion_aggregate=
        gs::DomainEvent::MotionAggregate{1,100000,200000};
    const auto summarized_bedroom_repeat=gs::RulesCore::apply_activity_event(
        summarized_repeat_morning,routines,bedroom_repeat_summary,361);
    const auto raw_bathroom=gs::RulesCore::apply_activity_event(raw_repeat_morning,routines,
        event(192,gs::EventKind::Motion,220,"morning-node","bathroom"),363);
    const auto summarized_bathroom=gs::RulesCore::apply_activity_event(
        summarized_repeat_morning,routines,
        event(192,gs::EventKind::Motion,220,"morning-node","bathroom"),363);
    const auto raw_kitchen=gs::RulesCore::apply_activity_event(raw_repeat_morning,routines,
        event(193,gs::EventKind::Motion,240,"morning-node","kitchen"),365);
    const auto summarized_kitchen=gs::RulesCore::apply_activity_event(
        summarized_repeat_morning,routines,
        event(193,gs::EventKind::Motion,240,"morning-node","kitchen"),365);
    check(raw_repeat_morning.morning_started_at==200 &&
          summarized_repeat_morning.morning_started_at==200,
          "raw and summarized bedroom repeat start at the same morning occurrence");
    check(raw_bedroom_repeat.empty() && summarized_bedroom_repeat.empty() &&
          raw_bathroom.empty() && summarized_bathroom.empty(),
          "raw and summarized bedroom/bathroom evidence produce no premature completion");
    check(raw_kitchen.size()==1 && summarized_kitchen.size()==1 &&
          raw_kitchen.front().kind==gs::RuleSignalKind::MorningRoutineCompleted &&
          summarized_kitchen.front().kind==gs::RuleSignalKind::MorningRoutineCompleted &&
          raw_repeat_morning.morning_completed && summarized_repeat_morning.morning_completed,
          "a repeat crossing into morning preserves kitchen completion");

    const auto same_rule_signals=[](const std::vector<gs::RuleSignalDecision>& a,
                                    const std::vector<gs::RuleSignalDecision>& b) {
        if (a.size()!=b.size()) return false;
        for (std::size_t i=0;i<a.size();++i) {
            if (a[i].kind!=b[i].kind || a[i].tone!=b[i].tone ||
                a[i].reason!=b[i].reason || a[i].duration_seconds!=b[i].duration_seconds ||
                a[i].create!=b[i].create ||
                a[i].resolves_prior!=b[i].resolves_prior) return false;
        }
        return true;
    };
    gs::ActivityRuleConfig repeat_timers;
    repeat_timers.morning_sequence_enabled=false;
    repeat_timers.night_activity_enabled=false;
    repeat_timers.daytime_inactivity_enabled=true;
    repeat_timers.daytime_start_minute=6*60;
    repeat_timers.daytime_end_minute=22*60;
    repeat_timers.daytime_inactivity_seconds=120;
    repeat_timers.post_door_inactivity_enabled=false;
    gs::ActivityRuleState raw_repeat_timers;
    gs::ActivityRuleState summary_repeat_timers;
    gs::RulesCore::apply_activity_event(raw_repeat_timers,repeat_timers,
        event(200,gs::EventKind::Motion,1000,"timer-node","hall"),420,covered_home);
    gs::RulesCore::apply_activity_event(summary_repeat_timers,repeat_timers,
        event(200,gs::EventKind::Motion,1000,"timer-node","hall"),420,covered_home);
    gs::RulesCore::apply_activity_event(raw_repeat_timers,repeat_timers,
        event(201,gs::EventKind::Motion,1020,"timer-node","hall"),420,covered_home);
    auto timer_summary=event(202,gs::EventKind::MotionSummary,
        1020,"timer-node","hall");
    timer_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{1,1000000,1020000};
    gs::RulesCore::apply_activity_event(summary_repeat_timers,repeat_timers,
        timer_summary,420,covered_home); // delivered at the existing quiet close
    const auto raw_before_inactivity=gs::RulesCore::evaluate_activity_timers(
        raw_repeat_timers,repeat_timers,1139,420,covered_home,1000);
    const auto summary_before_inactivity=gs::RulesCore::evaluate_activity_timers(
        summary_repeat_timers,repeat_timers,1139,420,covered_home,1000);
    const auto raw_inactivity=gs::RulesCore::evaluate_activity_timers(
        raw_repeat_timers,repeat_timers,1140,420,covered_home,1000);
    const auto summary_inactivity=gs::RulesCore::evaluate_activity_timers(
        summary_repeat_timers,repeat_timers,1140,420,covered_home,1000);
    gs::RulesCore::apply_activity_event(raw_repeat_timers,repeat_timers,
        event(203,gs::EventKind::Motion,1300,"timer-node","hall"),420,covered_home);
    gs::RulesCore::apply_activity_event(summary_repeat_timers,repeat_timers,
        event(203,gs::EventKind::Motion,1300,"timer-node","hall"),420,covered_home);
    check(!raw_repeat_timers.inactivity_alerted &&
          !summary_repeat_timers.inactivity_alerted,
          "new raw or summarized-path Motion clears the prior inactivity alert latch");
    const auto raw_rearmed=gs::RulesCore::evaluate_activity_timers(
        raw_repeat_timers,repeat_timers,1420,420,covered_home,1000);
    const auto summary_rearmed=gs::RulesCore::evaluate_activity_timers(
        summary_repeat_timers,repeat_timers,1420,420,covered_home,1000);
    check(raw_before_inactivity.empty() && summary_before_inactivity.empty(),
          "raw and summarized activity stay below the inactivity boundary");
    check(raw_inactivity.size()==1 && summary_inactivity.size()==1 &&
          same_rule_signals(raw_inactivity,summary_inactivity) &&
          raw_inactivity.front().kind==gs::RuleSignalKind::DaytimeInactivity &&
          raw_inactivity.front().duration_seconds==120,
          "raw and summarized activity emit one identical inactivity alert at the boundary");
    check(raw_rearmed.size()==1 && summary_rearmed.size()==1 &&
          same_rule_signals(raw_rearmed,summary_rearmed) &&
          raw_rearmed.front().kind==gs::RuleSignalKind::DaytimeInactivity,
          "a new Motion rearms and repeats the exact inactivity alert transition");

    gs::ActivityRuleConfig night_repeat_rules;
    night_repeat_rules.morning_sequence_enabled=false;
    night_repeat_rules.daytime_inactivity_enabled=false;
    night_repeat_rules.post_door_inactivity_enabled=false;
    night_repeat_rules.night_activity_enabled=true;
    night_repeat_rules.night_start_minute=22*60;
    night_repeat_rules.night_end_minute=6*60;
    night_repeat_rules.night_bathroom_visit_threshold=1;
    night_repeat_rules.night_common_visit_threshold=65535;
    night_repeat_rules.night_visit_merge_seconds=300;
    gs::ActivityRuleState raw_night_repeats;
    gs::ActivityRuleState summary_night_repeats;
    constexpr gs::EpochSeconds night_start=22*60*60;
    gs::RulesCore::apply_activity_event(raw_night_repeats,night_repeat_rules,
        event(210,gs::EventKind::Motion,night_start,"night-node","bathroom"),1320,covered_home);
    gs::RulesCore::apply_activity_event(summary_night_repeats,night_repeat_rules,
        event(210,gs::EventKind::Motion,night_start,"night-node","bathroom"),1320,covered_home);
    gs::RulesCore::apply_activity_event(raw_night_repeats,night_repeat_rules,
        event(211,gs::EventKind::Motion,night_start+120,"night-node","bathroom"),1322,covered_home);
    auto night_summary=event(212,gs::EventKind::MotionSummary,
        night_start+120,"night-node","bathroom");
    night_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{1,night_start*1000,
        (night_start+120)*1000};
    const auto summarized_night_repeat=gs::RulesCore::apply_activity_event(
        summary_night_repeats,night_repeat_rules,night_summary,1322,covered_home);
    const auto raw_second_visit=gs::RulesCore::apply_activity_event(raw_night_repeats,
        night_repeat_rules,event(212,gs::EventKind::Motion,night_start+420,
            "night-node","bathroom"),1327,covered_home);
    const auto summary_second_visit=gs::RulesCore::apply_activity_event(summary_night_repeats,
        night_repeat_rules,event(213,gs::EventKind::Motion,night_start+420,
            "night-node","bathroom"),1327,covered_home);
    gs::RulesCore::apply_activity_event(raw_night_repeats,night_repeat_rules,
        event(213,gs::EventKind::Motion,night_start+540,"night-node","bathroom"),1329,covered_home);
    auto second_visit_summary=event(214,gs::EventKind::MotionSummary,
        night_start+540,"night-node","bathroom");
    second_visit_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{1,
        (night_start+420)*1000,(night_start+540)*1000};
    const auto summarized_second_visit=gs::RulesCore::apply_activity_event(
        summary_night_repeats,night_repeat_rules,second_visit_summary,1329,covered_home);
    check(summarized_night_repeat.empty() && raw_second_visit.size()==1 &&
          summary_second_visit.size()==1 && same_rule_signals(raw_second_visit,summary_second_visit) &&
          raw_second_visit.front().kind==gs::RuleSignalKind::UnusualNightBathroomActivity &&
          raw_night_repeats.night_bathroom_visits==2 &&
          summary_night_repeats.night_bathroom_visits==2 &&
          summarized_second_visit.empty(),
          "first-plus-summary traces preserve one night threshold alert without double-counting repeats");

    gs::ActivityRuleConfig door_repeat_rules;
    door_repeat_rules.morning_sequence_enabled=false;
    door_repeat_rules.daytime_inactivity_enabled=false;
    door_repeat_rules.night_activity_enabled=false;
    door_repeat_rules.post_door_inactivity_enabled=true;
    door_repeat_rules.post_door_inactivity_seconds=120;
    door_repeat_rules.door_open_timeout_seconds=120;
    gs::ActivityRuleState raw_door_repeat;
    gs::ActivityRuleState summary_door_repeat;
    raw_door_repeat.independent_doors=true;
    summary_door_repeat.independent_doors=true;
    const auto raw_door_open=event(220,gs::EventKind::DoorOpen,100,"door-node","entry");
    const auto summary_door_open=raw_door_open;
    gs::RulesCore::apply_activity_event(raw_door_repeat,door_repeat_rules,
        raw_door_open,10*60,covered_home);
    gs::RulesCore::apply_activity_event(summary_door_repeat,door_repeat_rules,
        summary_door_open,10*60,covered_home);
    gs::RulesCore::apply_activity_event(raw_door_repeat,door_repeat_rules,
        event(221,gs::EventKind::Motion,150,"door-node","hall"),10*60,covered_home);
    gs::RulesCore::apply_activity_event(summary_door_repeat,door_repeat_rules,
        event(221,gs::EventKind::Motion,150,"door-node","hall"),10*60,covered_home);
    gs::RulesCore::apply_activity_event(raw_door_repeat,door_repeat_rules,
        event(222,gs::EventKind::Motion,200,"door-node","hall"),10*60,covered_home);
    const auto raw_open_timeout=gs::RulesCore::evaluate_activity_timers(
        raw_door_repeat,door_repeat_rules,220,10*60,covered_home,100);
    const auto summary_open_timeout=gs::RulesCore::evaluate_activity_timers(
        summary_door_repeat,door_repeat_rules,220,10*60,covered_home,100);
    check(raw_open_timeout.size()==1 && summary_open_timeout.size()==1 &&
          same_rule_signals(raw_open_timeout,summary_open_timeout) &&
          raw_open_timeout.front().kind==gs::RuleSignalKind::DoorLeftOpen &&
          raw_open_timeout.front().stable_key==summary_open_timeout.front().stable_key &&
          raw_open_timeout.front().duration_seconds==120,
          "repeat aggregation preserves the exact open-door timeout transition");

    gs::RulesCore::apply_activity_event(raw_door_repeat,door_repeat_rules,
        event(223,gs::EventKind::Motion,300,"door-node","hall"),10*60,covered_home);
    auto door_motion_summary=event(222,gs::EventKind::MotionSummary,300,"door-node","hall");
    door_motion_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{2,200000,300000};
    gs::RulesCore::apply_activity_event(summary_door_repeat,door_repeat_rules,
        door_motion_summary,10*60,covered_home);
    const auto raw_long_close=gs::RulesCore::apply_activity_event(raw_door_repeat,
        door_repeat_rules,event(224,gs::EventKind::DoorClosed,401,"door-node","entry"),
        10*60,covered_home);
    const auto summary_long_close=gs::RulesCore::apply_activity_event(summary_door_repeat,
        door_repeat_rules,event(223,gs::EventKind::DoorClosed,401,"door-node","entry"),
        10*60,covered_home);
    check(raw_long_close.size()==1 && summary_long_close.size()==1 &&
          same_rule_signals(raw_long_close,summary_long_close) &&
          raw_long_close.front().kind==gs::RuleSignalKind::DoorClosedAfterLongOpen &&
          raw_long_close.front().stable_key==summary_long_close.front().stable_key &&
          raw_long_close.front().duration_seconds==301,
          "repeat aggregation preserves the long-open resolution and duration");

    gs::RulesCore::apply_activity_event(raw_door_repeat,door_repeat_rules,
        event(225,gs::EventKind::Motion,402,"door-node","hall"),10*60,covered_home);
    auto post_close_summary=event(224,gs::EventKind::MotionSummary,402,"door-node","hall");
    post_close_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{3,200000,402000};
    gs::RulesCore::apply_activity_event(summary_door_repeat,door_repeat_rules,
        post_close_summary,10*60,covered_home);
    const auto raw_post_door=gs::RulesCore::evaluate_activity_timers(
        raw_door_repeat,door_repeat_rules,522,10*60,covered_home,401);
    const auto summary_post_door=gs::RulesCore::evaluate_activity_timers(
        summary_door_repeat,door_repeat_rules,522,10*60,covered_home,401);
    check(raw_door_repeat.door_episodes.front().activity_seen &&
          summary_door_repeat.door_episodes.front().activity_seen &&
          same_rule_signals(raw_post_door,summary_post_door) &&
          std::none_of(raw_post_door.begin(),raw_post_door.end(),[](const auto& signal) {
              return signal.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),
          "latest summarized motion after close preserves post-door inactivity suppression");

}

void test_protocol_and_generic_rules() {
    check(gs::NodeProtocolPolicy::heartbeat_seconds == 300,
          "configured authenticated health interval is 300 seconds");
    check(gs::NodeProtocolPolicy::offline_after_seconds == 910,
          "Hub lease covers three configured health opportunities plus 10 seconds");
    check(gs::NodeProtocolPolicy::retry_delays_ms[0] == 200 &&
          gs::NodeProtocolPolicy::retry_delays_ms[3] == 10000 &&
          gs::NodeProtocolPolicy::retry_delays_ms[4] == 60000,
          "retry schedule reaches a controlled periodic offline probe");

    gs::node::NodeRuntime node_runtime("proto-node", 11);
    gs::NodePowerTelemetry wire_power;
    wire_power.deep_sleep_ms = 900000;
    wire_power.awake_ms = 100000;
    wire_power.sensor_active_ms = 25000;
    wire_power.radio_tx_ms = 5000;
    wire_power.radio_rx_ms = 7000;
    wire_power.radio_tx_packets = 44;
    wire_power.radio_retries = 2;
    wire_power.wake_count = 18;
    wire_power.heartbeat_count = 14;
    wire_power.boot_count = 1;
    node_runtime.set_power_telemetry(wire_power);
    const auto key = node_runtime.record(gs::EventKind::Motion, "bedroom", 1000, 100,
                                         0, 3770, false, gs::SensorType::Pir, -61);
    check(key.has_value(), "canonical node event records before transmission");
    const auto tx = node_runtime.next_transmission(1000);
    check(tx.has_value() && tx->sensor_type == gs::SensorType::Pir && tx->rssi_dbm == -61,
          "node event carries sensor type and RSSI independently of GPIO");
    const auto wire = node_runtime.next_message(1000);
    check(wire.has_value() && wire->schema == gs::NodeProtocolPolicy::wire_schema && wire->node_id == "proto-node" &&
          wire->sequence_number == key->sequence && wire->event_type == gs::EventKind::Motion &&
          wire->battery_mv == 3770 && wire->rssi_dbm == -61,
          "typed node wire message preserves canonical protocol fields");
    check(wire->power.has_value() && wire->power->wake_count == 18 && wire->power->radio_retries == 2,
          "typed node wire message carries cumulative power telemetry");
    auto invalid_power_wire = *wire;
    invalid_power_wire.power->radio_tx_ms = invalid_power_wire.power->awake_ms + 1;
    check(!gs::valid_node_message(invalid_power_wire),
          "node protocol rejects impossible power telemetry ranges");
    const auto decoded = gs::domain_event_from_node_message(*wire, 101);
    check(decoded.key.str() == tx->key.str() && decoded.received_at == 101 &&
          decoded.sensor_type == gs::SensorType::Pir,
          "hub adapter converts canonical wire message into the same generic DomainEvent");
    const auto ack = gs::make_node_ack(decoded.key, gs::AckClass::Durable, 102, "journal_committed");
    check(ack.schema == 1 && ack.sequence_number == key->sequence && ack.ack_type == gs::AckClass::Durable,
          "typed durable ACK preserves the node event identity");

    gs::ActivityRuleConfig policy;
    policy.door_open_timeout_seconds = 300;
    policy.daytime_inactivity_seconds = 3600;
    gs::ActivityRuleState state;

    const auto opening = event(50, gs::EventKind::DoorOpen, 100, "entry", "entry");
    const auto quiet_open = gs::RulesCore::apply_activity_event(
        state, policy, opening, 2 * 60 + 30);
    check(quiet_open.size() == 1 && quiet_open[0].kind == gs::RuleSignalKind::UnexpectedDoorOpen,
          "door opening during quiet hours is a pure rule decision");
    const auto repeated_open = gs::RulesCore::apply_activity_event(
        state, policy, event(54, gs::EventKind::DoorOpen, 200, "entry", "entry"), 3 * 60 + 20);
    check(repeated_open.empty() && state.door_open_event_id == opening.key.str() &&
          state.door_opened_at == std::optional<gs::EpochSeconds>(100),
          "repeated open observation retains the original episode and emits no duplicate concern");

    const gs::RuleEvaluationContext sensing_unknown{
        gs::HomeMode::Home, gs::CoverageState::Unknown, true};
    const auto left_open = gs::RulesCore::evaluate_activity_timers(
        state, policy, 400, 2 * 60 + 35, sensing_unknown);
    check(left_open.size() == 1 && left_open[0].kind == gs::RuleSignalKind::DoorLeftOpen,
          "door open duration remains actionable when sensing coverage is unknown");
    check(gs::RulesCore::evaluate_activity_timers(
              state, policy, 401, 2 * 60 + 36, sensing_unknown).empty(),
          "door-left-open signal is latched and not duplicated");

    const auto close = gs::RulesCore::apply_activity_event(
        state, policy, event(51, gs::EventKind::DoorClosed, 460, "entry", "entry"), 2 * 60 + 40);
    check(close.size() == 1 && close[0].resolves_prior && close[0].duration_seconds == 360,
          "door close resolves prior left-open state and preserves duration");
    gs::RulesCore::apply_activity_event(state, policy, event(52, gs::EventKind::Motion, 1000), 10 * 60);
    const auto inactivity = gs::RulesCore::evaluate_activity_timers(
        state, policy, 4600, 11 * 60, {}, continuously_covered(1000));
    check(inactivity.size() == 1 && inactivity[0].kind == gs::RuleSignalKind::DaytimeInactivity,
          "daytime no-activity threshold creates a check-in rule signal");
    check(gs::RulesCore::evaluate_activity_timers(
              state, policy, 4700, 11 * 60 + 2, {}, continuously_covered(1000)).empty(),
          "daytime inactivity is not repeatedly emitted until new activity");
    gs::RulesCore::apply_activity_event(state, policy, event(53, gs::EventKind::Motion, 4800), 11 * 60 + 5);
    check(!state.inactivity_alerted, "new generic activity rearms the inactivity rule");

    const auto next_episode = gs::RulesCore::apply_activity_event(
        state, policy, event(55, gs::EventKind::DoorOpen, 5000, "entry", "entry"), 2 * 60 + 50);
    check(next_episode.size() == 1 &&
          next_episode[0].kind == gs::RuleSignalKind::UnexpectedDoorOpen &&
          state.door_open_event_id == event(55, gs::EventKind::DoorOpen, 5000, "entry", "entry").key.str(),
          "closed episode permits a new independently identified door concern");
    const auto independent_door = event(1, gs::EventKind::DoorOpen, 5010,
                                        "side-door-node", "side-door");
    const auto independent_open = gs::RulesCore::apply_activity_event(
        state, policy, independent_door, 2 * 60 + 51);
    check(independent_open.size() == 1 &&
          independent_open[0].stable_key == "unexpected-door:" + independent_door.key.str(),
          "different door source retains an independent concern output");
    gs::ActivityRuleState legacy_prefix_state;
    gs::RulesCore::apply_activity_event(legacy_prefix_state, policy,
        event(1, gs::EventKind::DoorOpen, 6000, "porch-node", "porch"), 2 * 60 + 40);
    check(gs::RulesCore::apply_activity_event(legacy_prefix_state, policy,
              event(2, gs::EventKind::DoorOpen, 6010, "porch-node", "porch"), 2 * 60 + 41).empty() &&
          legacy_prefix_state.door_open_event_id==
              event(1,gs::EventKind::DoorOpen,6000,"porch-node","porch").key.str(),
          "legacy source IDs beginning with p still correlate by exact source");
    gs::ActivityRuleState legacy_delimited_source_state;
    gs::RulesCore::apply_activity_event(legacy_delimited_source_state, policy,
        event(1, gs::EventKind::DoorOpen, 6100, "porch:node", "porch:node"), 2 * 60 + 40);
    check(gs::RulesCore::apply_activity_event(legacy_delimited_source_state, policy,
              event(2, gs::EventKind::DoorOpen, 6110, "porch:node", "porch:node"), 2 * 60 + 41).empty(),
          "legacy source matching uses exact identity when source contains a delimiter");

    gs::ActivityRuleState no_activity_state;
    gs::RulesCore::start_activity_monitor(no_activity_state, 1000);
    const gs::RuleEvaluationContext unavailable{gs::HomeMode::Home, gs::CoverageState::Unknown, true};
    check(gs::RulesCore::evaluate_activity_timers(no_activity_state, policy, 4600, 11 * 60, unavailable).empty(),
          "no-activity timer never turns unavailable sensor coverage into an inactivity concern");
    auto eligible = continuously_covered(1000);
    const auto no_activity = gs::RulesCore::evaluate_activity_timers(
        no_activity_state, policy, 4600, 11 * 60, {}, eligible);
    check(no_activity.size() == 1 && no_activity[0].kind == gs::RuleSignalKind::DaytimeInactivity &&
          no_activity[0].duration_seconds == 3600,
          "daytime inactivity works even when no activity event has occurred since monitoring began");
    gs::RulesCore::start_activity_monitor(no_activity_state, 4700);
    check(no_activity_state.monitoring_started_at == 1000 &&
          no_activity_state.inactivity_alerted &&
          gs::RulesCore::evaluate_activity_timers(
              no_activity_state, policy, 4800, 11 * 60, {}, eligible).empty(),
          "restarted monitor resumes the durable inactivity episode without rearming its concern");

    const gs::RuleEvaluationContext away{gs::HomeMode::Away, gs::CoverageState::Covered, true};
    gs::ActivityRuleState away_state;
    const auto away_door = gs::RulesCore::apply_activity_event(
        away_state, policy, event(55, gs::EventKind::DoorOpen, 5000, "entry", "entry"), 2 * 60, away);
    check(away_door.empty(), "quiet-hour concern is suppressed while monitoring mode is away");

    check(gs::RulesCore::minute_in_window(90, 60, 300), "quiet-hour window includes 01:30");
    check(!gs::RulesCore::minute_in_window(600, 60, 300), "quiet-hour window excludes daytime");
    check(gs::RulesCore::minute_in_window(30, 22 * 60, 6 * 60), "time windows may cross midnight");

    gs::hub::HubRuntime hub_runtime(4, 16);
    hub_runtime.authorize_node("entry", 7, false);
    hub_runtime.start_window({"w", 0, 10, 20, {}, true}, gs::HomeMode::Home);
    const auto hub_wire = gs::node_message_from_event(event(54, gs::EventKind::DoorOpen, 100, "entry", "entry"));
    check(hub_runtime.radio_message_callback(hub_wire, 100),
          "hub accepts the canonical node message and converts it to a generic event");
    const auto saved_power = hub_runtime.latest_power_telemetry("entry");
    check(!saved_power.has_value(), "hub does not invent power telemetry when node message omits it");
    auto hub_wire_with_power = hub_wire;
    hub_wire_with_power.sequence_number = 55;
    hub_wire_with_power.power = wire_power;
    check(hub_runtime.radio_message_callback(hub_wire_with_power, 101),
          "hub accepts an authenticated node message carrying power telemetry");
    const auto retained_power = hub_runtime.latest_power_telemetry("entry");
    check(retained_power.has_value() && retained_power->radio_tx_packets == 44,
          "hub retains latest accepted node power telemetry for cloud/analytics adapter");
    const auto processed = hub_runtime.run_state_once(2 * 60);
    check(processed.has_value() && processed->rule_signals.size() == 1 &&
          processed->rule_signals[0].kind == gs::RuleSignalKind::UnexpectedDoorOpen,
          "hub adapter feeds generic events into the hardware-independent rule engine");

    gs::ActivityRuleConfig routines;
    routines.morning_start_minute = 6 * 60; routines.morning_end_minute = 11 * 60;
    routines.morning_sequence_window_seconds = 7200;
    gs::ActivityRuleState routine_state;
    check(gs::RulesCore::apply_activity_event(routine_state, routines, event(60, gs::EventKind::Motion, 100, "room1", "room1"), 7*60).empty(),
          "bedroom starts configured morning sequence without completing it");
    check(gs::RulesCore::apply_activity_event(routine_state, routines, event(61, gs::EventKind::Motion, 200, "bathroom", "bathroom"), 7*60+2).empty(),
          "bathroom is recorded as morning sequence evidence");
    const auto morning_done = gs::RulesCore::apply_activity_event(routine_state, routines, event(62, gs::EventKind::Motion, 300, "kitchen", "kitchen"), 7*60+4);
    check(morning_done.size()==1 && morning_done[0].kind==gs::RuleSignalKind::MorningRoutineCompleted,
          "configured bedroom then bathroom+kitchen completes morning routine");

    auto morning_sequence = [&](gs::EpochSeconds bathroom_at, gs::EpochSeconds kitchen_at) {
        gs::ActivityRuleState state;
        gs::RulesCore::apply_activity_event(state, routines, event(70, gs::EventKind::Motion, 100, "room1", "room1"), 7*60);
        gs::RulesCore::apply_activity_event(state, routines, event(71, gs::EventKind::Motion, bathroom_at, "bathroom", "bathroom"), 7*60+1);
        return gs::RulesCore::apply_activity_event(state, routines, event(72, gs::EventKind::Motion, kitchen_at, "kitchen", "kitchen"), 7*60+2);
    };
    check(morning_sequence(101, 102).size() == 1,
          "subsequent morning evidence within the window completes the sequence");
    check(morning_sequence(101, 100 + routines.morning_sequence_window_seconds + 1).empty(),
          "morning evidence after the sequence window does not complete it");
    check(morning_sequence(99, 101).empty(),
          "late-arriving bathroom evidence before bedroom start does not complete the sequence");
    check(morning_sequence(101, 100 + routines.morning_sequence_window_seconds).size() == 1,
          "morning evidence at the exact sequence-window boundary completes it");

    const auto old_bedroom = gs::RulesCore::apply_activity_event(routine_state, routines,
        event(73, gs::EventKind::Motion, 50, "room1", "room1"), 7*60);
    check(old_bedroom.empty() && routine_state.last_activity_at == 300,
          "backlogged motion cannot rewind the live inactivity anchor");
    check(routine_state.morning_completed && routine_state.morning_started_at == 100,
          "backlogged bedroom evidence cannot reset an already completed morning sequence");

    gs::ActivityRuleConfig configurable_morning;
    configurable_morning.morning_steps = {
        {"bedroom", true, false}, {"bathroom", true, true},
        {"kitchen", true, true}, {"pooja", true, false},
        {"common", false, true}};
    gs::ActivityRuleState configurable_state;
    check(gs::RulesCore::apply_activity_event(configurable_state, configurable_morning,
          event(80, gs::EventKind::Motion, 1000, "bathroom", "bathroom"), 7 * 60).empty(),
          "configurable unordered routine begins from any enabled motion location");
    const auto configurable_done = gs::RulesCore::apply_activity_event(configurable_state,
          configurable_morning, event(81, gs::EventKind::Motion, 1010, "kitchen", "kitchen"),
          7 * 60 + 1);
    check(configurable_done.size() == 1 &&
          configurable_done[0].kind == gs::RuleSignalKind::MorningRoutineCompleted &&
          configurable_state.morning_seen_locations.size() == 2,
          "required bathroom and kitchen complete while optional bedroom/pooja and disabled common are absent");
    check(gs::RulesCore::apply_activity_event(configurable_state, configurable_morning,
          event(82, gs::EventKind::Motion, 1020, "pooja", "pooja"), 7 * 60 + 2).empty(),
          "optional activity after completion does not emit a second routine decision");

    gs::ActivityRuleConfig bedroom_only_morning;
    bedroom_only_morning.morning_steps = {{"bedroom", true, true}};
    gs::ActivityRuleState bedroom_only_state;
    check(gs::RulesCore::apply_activity_event(bedroom_only_state, bedroom_only_morning,
          event(181, gs::EventKind::Motion, 1500, "bathroom", "bathroom"), 7 * 60).empty() &&
          !bedroom_only_state.morning_started && !bedroom_only_state.morning_completed,
          "single-required-bedroom policy ignores motion from a location outside its configured steps");
    const auto bedroom_only_done = gs::RulesCore::apply_activity_event(
        bedroom_only_state, bedroom_only_morning,
        event(182, gs::EventKind::Motion, 1510, "bedroom", "bedroom"), 7 * 60 + 1);
    check(bedroom_only_done.size() == 1 &&
          bedroom_only_done.front().kind == gs::RuleSignalKind::MorningRoutineCompleted &&
          bedroom_only_state.morning_completed &&
          bedroom_only_state.morning_seen_locations == std::vector<std::string>{"bedroom"},
          "generic configured policy completes from its sole required bedroom observation");
    check(gs::RulesCore::apply_activity_event(bedroom_only_state, bedroom_only_morning,
          event(183, gs::EventKind::Motion, 1520, "bedroom", "bedroom"), 7 * 60 + 2).empty(),
          "a completed single-required-bedroom routine does not emit a duplicate decision");

    gs::ActivityRuleConfig ordered_morning;
    ordered_morning.morning_sequence_strict_order = true;
    ordered_morning.morning_steps = {
        {"bedroom", true, true}, {"pooja", true, false}, {"bathroom", true, true}};
    gs::ActivityRuleState ordered_state;
    check(gs::RulesCore::apply_activity_event(ordered_state, ordered_morning,
          event(83, gs::EventKind::Motion, 2000, "bathroom", "bathroom"), 7 * 60).empty() &&
          ordered_state.morning_seen_locations.empty() && !ordered_state.morning_started &&
          !ordered_state.morning_started_at.has_value(),
          "strict order rejects a later required activity without anchoring the sequence timer");
    check(gs::RulesCore::apply_activity_event(ordered_state, ordered_morning,
          event(84, gs::EventKind::Motion, 2010, "bedroom", "bedroom"), 7 * 60 + 1).empty(),
          "strict order records its first required activity");
    const auto ordered_done = gs::RulesCore::apply_activity_event(ordered_state, ordered_morning,
          event(85, gs::EventKind::Motion, 2020, "bathroom", "bathroom"), 7 * 60 + 2);
    check(ordered_done.size() == 1 && ordered_state.morning_seen_locations.size() == 2,
          "strict order may skip an absent optional step without blocking required completion");
    check(gs::RulesCore::apply_activity_event(ordered_state, ordered_morning,
          event(89, gs::EventKind::Motion,
                2020 + ordered_morning.morning_sequence_window_seconds + 1,
                "bedroom", "bedroom"), 7 * 60).empty() &&
          ordered_state.morning_started && !ordered_state.morning_completed &&
          ordered_state.morning_seen_locations == std::vector<std::string>{"bedroom"},
          "a later morning window starts a new generic sequence after prior completion");
    const auto ordered_next_done = gs::RulesCore::apply_activity_event(ordered_state, ordered_morning,
          event(90, gs::EventKind::Motion,
                2030 + ordered_morning.morning_sequence_window_seconds,
                "bathroom", "bathroom"), 7 * 60 + 1);
    check(ordered_next_done.size() == 1 && ordered_next_done.front().kind ==
              gs::RuleSignalKind::MorningRoutineCompleted,
          "the restarted generic sequence completes once on its own required observations");

    gs::ActivityRuleConfig missing_required_policy;
    missing_required_policy.morning_steps = {{"bedroom", true, true}, {"bathroom", true, true}};
    gs::ActivityRuleState missing_required_state;
    gs::RulesCore::apply_activity_event(missing_required_state, missing_required_policy,
        event(86, gs::EventKind::Motion, 3000, "bedroom", "bedroom"), 7 * 60);
    check(gs::RulesCore::apply_activity_event(missing_required_state, missing_required_policy,
        event(87, gs::EventKind::Motion, 3010, "common", "common"), 7 * 60 + 1).empty() &&
        !missing_required_state.morning_completed,
        "unconfigured location is ignored and a missing required activity blocks completion");
    const auto late_required = gs::RulesCore::apply_activity_event(missing_required_state,
        missing_required_policy,
        event(88, gs::EventKind::Motion, 3000 + missing_required_policy.morning_sequence_window_seconds + 1,
              "bathroom", "bathroom"), 7 * 60 + 2);
    check(late_required.empty() && !missing_required_state.morning_completed,
          "required activity after the configured sequence window cannot complete the prior run");

    gs::ActivityRuleConfig invalid_ordered_morning;
    invalid_ordered_morning.morning_sequence_strict_order = true;
    gs::ActivityRuleState invalid_ordered_state;
    check(gs::RulesCore::apply_activity_event(invalid_ordered_state,
          invalid_ordered_morning,
          event(91, gs::EventKind::Motion, 3100, "room1", "room1"), 7 * 60).empty() &&
          !invalid_ordered_state.morning_started &&
          !invalid_ordered_state.morning_started_at.has_value(),
          "strict ordering without a configured step list fails closed instead of using the legacy policy");

    gs::ActivityRuleState night_state;
    routines.night_bathroom_visit_threshold=1; routines.night_visit_merge_seconds=60;
    check(gs::RulesCore::apply_activity_event(night_state,routines,event(63,gs::EventKind::Motion,1000,"bathroom","bathroom"),23*60).empty(),
          "night bathroom visit at configured limit stays normal");
    const auto night_bad=gs::RulesCore::apply_activity_event(night_state,routines,event(64,gs::EventKind::Motion,1061,"bathroom","bathroom"),23*60+1);
    check(night_bad.size()==1 && night_bad[0].kind==gs::RuleSignalKind::UnusualNightBathroomActivity,
          "night bathroom visit greater than configured limit raises concern");

    gs::ActivityRuleState post_door;
    routines.post_door_inactivity_seconds=7200;
    gs::RulesCore::apply_activity_event(post_door,routines,event(65,gs::EventKind::DoorOpen,2000,"entry","entry"),12*60);
    gs::RulesCore::apply_activity_event(post_door,routines,event(66,gs::EventKind::DoorClosed,2010,"entry","entry"),12*60);
    const auto post_bad=gs::RulesCore::evaluate_activity_timers(
        post_door,routines,9210,14*60,{},continuously_covered(2010));
    check(!post_bad.empty() && post_bad.back().kind==gs::RuleSignalKind::PostDoorInactivity,
          "post-door inactivity uses configured threshold");

}

void test_ap_e_activity_time_provenance() {
    gs::ActivityRuleConfig summary_rules;
    summary_rules.daytime_inactivity_enabled=true;
    summary_rules.daytime_start_minute=0;
    summary_rules.daytime_end_minute=0;
    summary_rules.daytime_inactivity_seconds=300;
    summary_rules.post_door_inactivity_enabled=true;
    summary_rules.post_door_inactivity_seconds=300;
    gs::ActivityRuleState summary_state;
    gs::RulesCore::start_activity_monitor(summary_state,1000);
    gs::RulesCore::apply_activity_event(summary_state,summary_rules,
        event(101,gs::EventKind::Motion,1000),10*60);
    auto trusted_summary=event(102,gs::EventKind::MotionSummary,1199);
    trusted_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        4,1100000,1199000};
    gs::RulesCore::apply_activity_event(summary_state,summary_rules,trusted_summary,10*60);
    const auto summary_timer=gs::RulesCore::evaluate_activity_timers(
        summary_state,summary_rules,1498,10*60,{},continuously_covered(1000));
    check(summary_state.last_activity_at==1199 && summary_state.last_activity_time_trusted &&
          std::none_of(summary_timer.begin(),summary_timer.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DaytimeInactivity;
          }),"trusted MotionSummary advances the exact inactivity anchor");
    const auto late_coverage_timer=gs::RulesCore::evaluate_activity_timers(
        summary_state,summary_rules,1498,10*60,{},continuously_covered(1200));
    check(std::none_of(late_coverage_timer.begin(),late_coverage_timer.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DaytimeInactivity;
          }),"coverage beginning after the latest activity cannot support inactivity");

    gs::ActivityRuleState bounded_time;
    gs::RulesCore::start_activity_monitor(bounded_time,1000);
    auto bounded_motion=event(116,gs::EventKind::Motion,1199);
    bounded_motion.uncertainty_s=2;
    gs::RulesCore::apply_activity_event(bounded_time,summary_rules,bounded_motion,10*60);
    const auto before_bound=gs::RulesCore::evaluate_activity_timers(
        bounded_time,summary_rules,1500,10*60,{},continuously_covered(1000));
    check(bounded_time.last_activity_at==1201 && bounded_time.last_activity_time_trusted &&
          before_bound.empty(),"bounded uncertainty preserves positive activity and delays absence to latest occurrence");
    const auto at_bound=gs::RulesCore::evaluate_activity_timers(
        bounded_time,summary_rules,1501,10*60,{},continuously_covered(1000));
    check(std::any_of(at_bound.begin(),at_bound.end(),[](const auto& signal) {
        return signal.kind==gs::RuleSignalKind::DaytimeInactivity;
    }),"bounded inactivity deadline fires only after the complete uncertainty interval");

    gs::ActivityRuleState zero_epoch;
    gs::RulesCore::start_activity_monitor(zero_epoch,1000);
    auto uncertain_motion=event(103,gs::EventKind::Motion,0);
    uncertain_motion.uncertainty_s=86400;
    gs::RulesCore::apply_activity_event(zero_epoch,summary_rules,uncertain_motion,10*60);
    const auto zero_epoch_timer=gs::RulesCore::evaluate_activity_timers(
        zero_epoch,summary_rules,2000,10*60);
    check(!zero_epoch.last_activity_time_trusted &&
          std::none_of(zero_epoch_timer.begin(),zero_epoch_timer.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DaytimeInactivity;
          }),"epoch-zero activity with wide uncertainty cannot anchor inactivity");

    gs::ActivityRuleState delayed_summary;
    gs::RulesCore::apply_activity_event(delayed_summary,summary_rules,
        event(104,gs::EventKind::DoorOpen,2000,"entry","entry"),10*60);
    gs::RulesCore::apply_activity_event(delayed_summary,summary_rules,
        event(105,gs::EventKind::DoorClosed,2020,"entry","entry"),10*60);
    auto pre_close_summary=event(106,gs::EventKind::MotionSummary,2010);
    pre_close_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        3,2005000,2010000};
    gs::RulesCore::apply_activity_event(delayed_summary,summary_rules,pre_close_summary,10*60);
    const auto delayed_post_door=gs::RulesCore::evaluate_activity_timers(
        delayed_summary,summary_rules,2320,10*60,{},continuously_covered(2000));
    check(!delayed_summary.post_door_activity_seen &&
          std::any_of(delayed_post_door.begin(),delayed_post_door.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"delayed summary before close cannot satisfy post-door activity");
    const auto uncovered_post_door=gs::RulesCore::evaluate_activity_timers(
        delayed_summary,summary_rules,2320,10*60,{},continuously_covered(2021));
    check(std::none_of(uncovered_post_door.begin(),uncovered_post_door.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"coverage beginning after door close cannot support post-door absence");

    gs::ActivityRuleState positive_post_door;
    gs::RulesCore::apply_activity_event(positive_post_door,summary_rules,
        event(110,gs::EventKind::DoorOpen,2000,"entry","entry"),10*60);
    gs::RulesCore::apply_activity_event(positive_post_door,summary_rules,
        event(111,gs::EventKind::DoorClosed,2020,"entry","entry"),10*60);
    auto post_close_summary=event(112,gs::EventKind::MotionSummary,2030);
    post_close_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        2,2025000,2030000};
    gs::RulesCore::apply_activity_event(positive_post_door,summary_rules,post_close_summary,10*60);
    const auto positive_post_timer=gs::RulesCore::evaluate_activity_timers(
        positive_post_door,summary_rules,2320,10*60,{},continuously_covered(2000));
    check(positive_post_door.post_door_activity_seen &&
          std::none_of(positive_post_timer.begin(),positive_post_timer.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"trusted positive summary after close suppresses post-door inactivity");

    gs::ActivityRuleState uncertain_post_door;
    gs::RulesCore::apply_activity_event(uncertain_post_door,summary_rules,
        event(107,gs::EventKind::DoorOpen,2000,"entry","entry"),10*60);
    gs::RulesCore::apply_activity_event(uncertain_post_door,summary_rules,
        event(108,gs::EventKind::DoorClosed,2020,"entry","entry"),10*60);
    auto unknown_summary=event(109,gs::EventKind::MotionSummary,0);
    unknown_summary.uncertainty_s=86400;
    unknown_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        5,2030000,2040000};
    gs::RulesCore::apply_activity_event(uncertain_post_door,summary_rules,unknown_summary,10*60);
    const auto uncertain_post_timer=gs::RulesCore::evaluate_activity_timers(
        uncertain_post_door,summary_rules,2320,10*60,{},continuously_covered(2000));
    check(uncertain_post_door.post_door_activity_seen &&
          std::none_of(uncertain_post_timer.begin(),uncertain_post_timer.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"unknown summary order blocks an unsupported post-door inactivity conclusion");

    auto unknown_clock_config=summary_rules;
    unknown_clock_config.quiet_hours_enabled=true;
    unknown_clock_config.quiet_start_minute=0;
    unknown_clock_config.quiet_end_minute=0;
    gs::ActivityRuleState unknown_legacy_door;
    auto unknown_open=event(114,gs::EventKind::DoorOpen,0,"entry","entry");
    unknown_open.uncertainty_s=86400;
    const auto unknown_open_signals=gs::RulesCore::apply_activity_event(
        unknown_legacy_door,unknown_clock_config,unknown_open,10*60);
    const auto unknown_open_timers=gs::RulesCore::evaluate_activity_timers(
        unknown_legacy_door,unknown_clock_config,2000,10*60);
    check(!unknown_legacy_door.door_opened_at &&
          unknown_legacy_door.door_open_event_id==unknown_open.key.str() &&
          unknown_open_signals.empty() &&
          std::none_of(unknown_open_timers.begin(),unknown_open_timers.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DoorLeftOpen ||
                     decision.kind==gs::RuleSignalKind::UnexpectedDoorOpen;
          }),"unknown door occurrence preserves its identity without firing a clocked timer");
    auto unknown_close=event(115,gs::EventKind::DoorClosed,0,"entry","entry");
    unknown_close.uncertainty_s=86400;
    gs::RulesCore::apply_activity_event(unknown_legacy_door,unknown_clock_config,
        unknown_close,10*60);
    const auto unknown_close_timers=gs::RulesCore::evaluate_activity_timers(
        unknown_legacy_door,unknown_clock_config,5000,10*60);
    check(unknown_legacy_door.door_open_event_id.empty() &&
          !unknown_legacy_door.door_closed_at &&
          std::none_of(unknown_close_timers.begin(),unknown_close_timers.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DoorLeftOpen ||
                     decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"unknown close resolves the retained door identity without inventing duration");

    gs::ActivityRuleState unknown_independent_door;
    unknown_independent_door.independent_doors=true;
    const gs::RuleEvaluationContext trusted_hub_context{
        gs::HomeMode::Home,gs::CoverageState::Covered,true};
    const auto independent_unknown_signals=gs::RulesCore::apply_activity_event(
        unknown_independent_door,unknown_clock_config,unknown_open,10*60,
        trusted_hub_context);
    const auto independent_unknown_timers=gs::RulesCore::evaluate_activity_timers(
        unknown_independent_door,unknown_clock_config,2000,10*60,
        trusted_hub_context);
    check(unknown_independent_door.door_episodes.size()==1 &&
          unknown_independent_door.door_episodes[0].open &&
          !unknown_independent_door.door_episodes[0].timer_anchor_trusted &&
          independent_unknown_signals.empty() &&
          std::none_of(independent_unknown_timers.begin(),independent_unknown_timers.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DoorLeftOpen ||
                     decision.kind==gs::RuleSignalKind::UnexpectedDoorOpen;
          }),"independent unknown-time door remains selected but its timer is ineligible");
    gs::RulesCore::apply_activity_event(unknown_independent_door,unknown_clock_config,
        unknown_close,10*60,trusted_hub_context);
    const auto independent_close_timers=gs::RulesCore::evaluate_activity_timers(
        unknown_independent_door,unknown_clock_config,5000,10*60,
        trusted_hub_context);
    check(!unknown_independent_door.door_episodes[0].open &&
          !unknown_independent_door.door_episodes[0].timer_anchor_trusted &&
          std::none_of(independent_close_timers.begin(),independent_close_timers.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DoorLeftOpen ||
                     decision.kind==gs::RuleSignalKind::PostDoorInactivity;
          }),"independent unknown-time close retains no false post-door deadline");

    gs::ActivityRuleState known_open_unknown_close;
    known_open_unknown_close.independent_doors=true;
    auto known_open=event(117,gs::EventKind::DoorOpen,2000,"entry","entry");
    gs::RulesCore::apply_activity_event(known_open_unknown_close,unknown_clock_config,
        known_open,10*60,trusted_hub_context);
    auto later_unknown_close=event(118,gs::EventKind::DoorClosed,0,"entry","entry");
    later_unknown_close.uncertainty_s=86400;
    gs::RulesCore::apply_activity_event(known_open_unknown_close,unknown_clock_config,
        later_unknown_close,10*60,trusted_hub_context);
    check(!known_open_unknown_close.door_episodes[0].open &&
          !known_open_unknown_close.door_episodes[0].timer_anchor_trusted &&
          known_open_unknown_close.door_episodes[0].observed_at==2000,
          "newer unknown-time close resolves open state while retaining chronology watermark");

    auto bounded_quiet_config=unknown_clock_config;
    bounded_quiet_config.quiet_start_minute=120;
    bounded_quiet_config.quiet_end_minute=180;
    auto boundary_door=event(119,gs::EventKind::DoorOpen,7205,"entry","entry");
    boundary_door.uncertainty_s=10;
    gs::ActivityRuleState boundary_state;
    check(gs::RulesCore::apply_activity_event(boundary_state,bounded_quiet_config,
        boundary_door,120,trusted_hub_context).empty(),
        "uncertain door interval crossing quiet-window start cannot establish membership");
    auto inside_door=event(120,gs::EventKind::DoorOpen,7250,"entry","entry");
    inside_door.uncertainty_s=10;
    gs::ActivityRuleState inside_state;
    const auto inside_signals=gs::RulesCore::apply_activity_event(inside_state,
        bounded_quiet_config,inside_door,120,trusted_hub_context);
    check(inside_signals.size()==1 &&
          inside_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
          "bounded nonzero door uncertainty preserves a proven quiet-hours concern");

    gs::ActivityRuleConfig night_rules;
    night_rules.daytime_inactivity_enabled=false;
    night_rules.post_door_inactivity_enabled=false;
    night_rules.night_bathroom_visit_threshold=8;
    night_rules.night_visit_merge_seconds=300;
    gs::ActivityRuleState night_boundaries;
    const auto night_base=23*60*60;
    auto bounded_night_visit=event(121,gs::EventKind::Motion,night_base,
                                   "bathroom","bathroom");
    bounded_night_visit.uncertainty_s=2;
    gs::RulesCore::apply_activity_event(night_boundaries,night_rules,
        bounded_night_visit,23*60,trusted_hub_context);
    auto near_merge_boundary=event(122,gs::EventKind::Motion,night_base+303,
                                   "bathroom","bathroom");
    near_merge_boundary.uncertainty_s=2;
    gs::RulesCore::apply_activity_event(night_boundaries,night_rules,
        near_merge_boundary,23*60+5,trusted_hub_context);
    check(night_boundaries.night_window_active &&
          night_boundaries.night_bathroom_visits==1,
          "bounded positive night activity arms the persisted night and merges when its time intervals remain within five minutes");
    auto separated_visit=event(123,gs::EventKind::Motion,night_base+304,
                              "bathroom","bathroom");
    separated_visit.uncertainty_s=2;
    gs::RulesCore::apply_activity_event(night_boundaries,night_rules,
        separated_visit,23*60+5,trusted_hub_context);
    check(night_boundaries.night_bathroom_visits==1,
          "a visit chain merges against its latest positive observation even when a later report is reordered");
    auto exact_merge_boundary=event(124,gs::EventKind::Motion,night_base+608,
                                    "bathroom","bathroom");
    exact_merge_boundary.uncertainty_s=2;
    gs::RulesCore::apply_activity_event(night_boundaries,night_rules,
        exact_merge_boundary,23*60+10,trusted_hub_context);
    check(night_boundaries.night_bathroom_visits==2,
          "a new visit is counted when its earliest possible occurrence reaches the exact five-minute boundary");

    gs::ActivityRuleState raw_visit_trace;
    gs::ActivityRuleState summarized_visit_trace;
    const auto apply_raw_motion=[&](gs::ActivityRuleState& state,std::uint64_t sequence,
                                    gs::EpochSeconds offset) {
        const auto occurred=night_base+offset;
        return gs::RulesCore::apply_activity_event(state,night_rules,
            event(sequence,gs::EventKind::Motion,occurred,"bathroom","bathroom"),
            static_cast<std::uint16_t>(occurred/60),trusted_hub_context);
    };
    apply_raw_motion(raw_visit_trace,130,0);
    apply_raw_motion(raw_visit_trace,131,60);
    apply_raw_motion(raw_visit_trace,132,120);
    apply_raw_motion(raw_visit_trace,133,420);
    apply_raw_motion(raw_visit_trace,134,480);
    apply_raw_motion(summarized_visit_trace,140,0);
    auto first_group_summary=event(141,gs::EventKind::MotionSummary,
        night_base+90,"bathroom","bathroom");
    first_group_summary.uncertainty_s=30;
    first_group_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{2,60000,120000};
    gs::RulesCore::apply_activity_event(summarized_visit_trace,night_rules,
        first_group_summary,23*60+1,trusted_hub_context);
    apply_raw_motion(summarized_visit_trace,142,420);
    auto second_group_summary=event(143,gs::EventKind::MotionSummary,
        night_base+480,"bathroom","bathroom");
    second_group_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{1,480000,480000};
    gs::RulesCore::apply_activity_event(summarized_visit_trace,night_rules,
        second_group_summary,23*60+8,trusted_hub_context);
    check(raw_visit_trace.night_bathroom_visits==2 &&
          summarized_visit_trace.night_bathroom_visits==raw_visit_trace.night_bathroom_visits,
          "same-trace five-minute visit groups preserve the raw Motion night-visit rule count");

    // This counterexample records a configuration gap rather than claiming
    // equivalence: the Hub accepts a 60-second merge window, while the C3
    // outage episode currently folds repeats together for five minutes.
    auto short_merge_rules=night_rules;
    short_merge_rules.night_bathroom_visit_threshold=1;
    short_merge_rules.night_visit_merge_seconds=60;
    gs::hub::ConfigService short_merge_config_service;
    gs::HomeConfig short_merge_config;
    short_merge_config.version=1;
    short_merge_config.home_id="merge-counterexample-home";
    short_merge_config.timezone="Asia/Kolkata";
    short_merge_config.morning.enabled=false;
    short_merge_config.activity_rules=short_merge_rules;
    check(short_merge_config_service.apply(short_merge_config).applied,
          "the maintained Hub configuration accepts its 60-second visit merge setting");
    gs::activity::ActivityCapabilities counterexample_capabilities;
    counterexample_capabilities.source_id="merge-counterexample";
    counterexample_capabilities.sensor_semantics=
        gs::activity::SensorSemantics::QualifiedPirMotion;
    counterexample_capabilities.timestamp_semantics=
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    counterexample_capabilities.timestamp_resolution_ms=1;
    counterexample_capabilities.delivery=
        gs::activity::DeliverySemantics::DurableBeforeSend;
    gs::activity::ActivityEpisode counterexample_episode;
    check(counterexample_episode.initialize(counterexample_capabilities),
          "supported short Hub merge configuration initializes the C3 trace fixture");
    const gs::activity::ActivityObservation counterexample_first{
        "merge-counterexample","bathroom",
        gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,0,0,0,
        gs::CoverageState::Unknown};
    check(counterexample_episode.observe(counterexample_first,true)==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          counterexample_episode.confirm_first_after_durable_admission(
              counterexample_first,true),
          "the episode begins only after its existing first-admission confirmation");
    for (const auto at : {120000LL,240000LL}) {
        const gs::activity::ActivityObservation repeated{
            "merge-counterexample","bathroom",
            gs::activity::ObservationKind::QualifiedMotion,
            gs::activity::ObservationMode::QualifiedRaw,at,at,0,
            gs::CoverageState::Unknown};
        check(counterexample_episode.observe(repeated,true)==
                  gs::activity::ObservationDisposition::RepeatAggregated,
              "C3 currently places repeated activity inside its fixed five-minute outage group");
    }
    const gs::activity::ActivityObservation next_outage_visit{
        "merge-counterexample","bathroom",
        gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,540000,540000,0,
        gs::CoverageState::Unknown};
    check(counterexample_episode.observe(next_outage_visit,true)==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          counterexample_episode.pending() &&
          counterexample_episode.pending()->aggregate.additional_count==2 &&
          counterexample_episode.pending()->aggregate.first_ms==120000 &&
          counterexample_episode.pending()->aggregate.last_ms==240000,
          "the maintained C3 path creates one five-minute summary for both repeats");
    gs::ActivityRuleState raw_short_merge;
    gs::ActivityRuleState summary_short_merge;
    gs::RulesCore::apply_activity_event(raw_short_merge,short_merge_rules,
        event(150,gs::EventKind::Motion,night_base,
            "merge-counterexample","bathroom"),1320,trusted_hub_context);
    gs::RulesCore::apply_activity_event(summary_short_merge,short_merge_rules,
        event(150,gs::EventKind::Motion,night_base,
            "merge-counterexample","bathroom"),1320,trusted_hub_context);
    const auto raw_short_second=gs::RulesCore::apply_activity_event(
        raw_short_merge,short_merge_rules,
        event(151,gs::EventKind::Motion,night_base+120,
            "merge-counterexample","bathroom"),1322,trusted_hub_context);
    gs::RulesCore::apply_activity_event(raw_short_merge,short_merge_rules,
        event(152,gs::EventKind::Motion,night_base+240,
            "merge-counterexample","bathroom"),1324,trusted_hub_context);
    auto short_merge_summary=event(153,gs::EventKind::MotionSummary,
        night_base+240,"merge-counterexample","bathroom");
    short_merge_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        counterexample_episode.pending()->aggregate.additional_count,
        (night_base+120)*1000,(night_base+240)*1000};
    const auto summary_short_signals=gs::RulesCore::apply_activity_event(
        summary_short_merge,short_merge_rules,short_merge_summary,1324,
        trusted_hub_context);
    check(raw_short_merge.night_bathroom_visits==3 &&
          summary_short_merge.night_bathroom_visits==1 &&
          raw_short_second.size()==1 && summary_short_signals.empty(),
          "supported 60-second Hub merge currently diverges from the C3 five-minute summary");

    gs::ActivityRuleState prospective_policy_visits;
    auto bound_first = event(160, gs::EventKind::Motion, night_base,
        "policy-source", "bathroom");
    bound_first.activity_episode = gs::ActivityEpisodeBinding{
        bound_first.key.session_id, bound_first.key.sequence,
        gs::ActivityPolicyBinding{7, 300}};
    gs::RulesCore::apply_activity_event(prospective_policy_visits, short_merge_rules,
        bound_first, 1320, trusted_hub_context);
    auto delayed_old_policy = event(161, gs::EventKind::Motion, night_base+120,
        "policy-source", "bathroom");
    delayed_old_policy.activity_episode = gs::ActivityEpisodeBinding{
        delayed_old_policy.key.session_id, delayed_old_policy.key.sequence,
        gs::ActivityPolicyBinding{7, 300}};
    const auto old_policy_signals = gs::RulesCore::apply_activity_event(
        prospective_policy_visits, short_merge_rules, delayed_old_policy, 1322,
        trusted_hub_context);
    check(prospective_policy_visits.night_bathroom_visits == 1 && old_policy_signals.empty(),
          "delayed first Motion uses immutable old policy after Hub interval changes");
    auto new_policy_first = event(162, gs::EventKind::Motion, night_base+240,
        "policy-source", "bathroom");
    new_policy_first.activity_episode = gs::ActivityEpisodeBinding{
        new_policy_first.key.session_id, new_policy_first.key.sequence,
        gs::ActivityPolicyBinding{8, 60}};
    gs::RulesCore::apply_activity_event(prospective_policy_visits, short_merge_rules,
        new_policy_first, 1324, trusted_hub_context);
    check(prospective_policy_visits.night_bathroom_visits == 2,
          "new first Motion applies its prospective new policy at exact supported boundary");
    auto invalid_policy_first = event(163, gs::EventKind::Motion, night_base+360,
        "policy-source", "bathroom");
    invalid_policy_first.activity_episode = gs::ActivityEpisodeBinding{
        invalid_policy_first.key.session_id, invalid_policy_first.key.sequence,
        gs::ActivityPolicyBinding{9, 0}};
    gs::RulesCore::apply_activity_event(prospective_policy_visits, short_merge_rules,
        invalid_policy_first, 1326, trusted_hub_context);
    check(prospective_policy_visits.night_bathroom_visits == 2,
          "invalid bound policy cannot silently become latest-config night visit evidence");

    const gs::RuleEvaluationContext untrusted_clock{
        gs::HomeMode::Home,gs::CoverageState::Covered,false};
    gs::RulesCore::evaluate_activity_timers(night_boundaries,night_rules,
        night_base+10*60*60,9*60,untrusted_clock);
    check(night_boundaries.night_window_active &&
          night_boundaries.night_bathroom_visits==2,
          "untrusted daytime clock cannot clear persisted night visit state");
    gs::RulesCore::evaluate_activity_timers(night_boundaries,night_rules,
        night_base+10*60*60,9*60,trusted_hub_context);
    check(!night_boundaries.night_window_active &&
          night_boundaries.night_bathroom_visits==0 &&
          !night_boundaries.last_night_bathroom_at &&
          !night_boundaries.night_bathroom_alerted,
          "trusted daytime timer clears the completed night without requiring a boundary sensor event");

    gs::hub::HubRuntime summary_hub(4,8);
    check(summary_hub.configure_home_activity(summary_rules,gs::HomeMode::Home),
          "Hub accepts the existing activity rule profile for summary provenance fixture");
    summary_hub.start_activity_monitor(1000);
    summary_hub.authorize_node("summary-node",7,true);
    auto hub_summary=event(113,gs::EventKind::MotionSummary,0,"summary-node","hall");
    hub_summary.received_at=1500;
    hub_summary.uncertainty_s=86400;
    hub_summary.motion_aggregate=gs::DomainEvent::MotionAggregate{
        8,1400000,1490000};
    check(summary_hub.radio_callback(hub_summary),
          "uncertain positive summary enters the maintained Hub runtime");
    const auto hub_summary_result=summary_hub.run_state_once(std::nullopt,nullptr);
    const auto hub_summary_timers=summary_hub.activity_timers(2000,10*60,true);
    check(hub_summary_result && hub_summary_result->ack==gs::AckClass::Durable &&
          !summary_hub.activity_state().last_activity_time_trusted &&
          std::none_of(hub_summary_timers.begin(),hub_summary_timers.end(),[](const auto& decision) {
              return decision.kind==gs::RuleSignalKind::DaytimeInactivity;
          }),"Hub preserves uncertain summary without converting receive time into occurrence time");

    gs::activity::ActivityEpisode pending_summary;
    gs::activity::ActivityCapabilities episode_capabilities;
    episode_capabilities.source_id="pending-summary-node";
    episode_capabilities.sensor_semantics=gs::activity::SensorSemantics::QualifiedPirMotion;
    episode_capabilities.timestamp_semantics=gs::activity::TimestampSemantics::MonotonicMilliseconds;
    episode_capabilities.timestamp_resolution_ms=1;
    episode_capabilities.delivery=gs::activity::DeliverySemantics::DurableBeforeSend;
    check(pending_summary.initialize(episode_capabilities),
          "pending summary episode profile initializes");
    const gs::activity::ActivityObservation episode_first{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,1000,1000,0,gs::CoverageState::Unknown};
    check(pending_summary.observe(episode_first,true)==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          pending_summary.confirm_first_after_durable_admission(episode_first,true),
          "first episode starts only after durable admission");
    const gs::activity::ActivityObservation episode_repeat{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,2000,2000,0,gs::CoverageState::Unknown};
    check(pending_summary.observe(episode_repeat,true)==
              gs::activity::ObservationDisposition::RepeatAggregated,
          "closed-summary fixture aggregates a repeat before close");
    pending_summary.poll(2000+gs::activity::ActivityEpisode::offline_idle_ms,true);
    check(pending_summary.pending().has_value() &&
          pending_summary.pending()->aggregate.additional_count==1,
          "quiet boundary closes one pending activity summary");
    const auto pending_first_ms=pending_summary.pending()->aggregate.first_ms;
    const auto pending_last_ms=pending_summary.pending()->aggregate.last_ms;
    const gs::activity::ActivityObservation blocked_episode{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,
        2000+gs::activity::ActivityEpisode::offline_idle_ms+1000,
        2000+gs::activity::ActivityEpisode::offline_idle_ms+1000,
        0,gs::CoverageState::Unknown};
    check(pending_summary.observe(blocked_episode,true)==
              gs::activity::ObservationDisposition::RequiresStandaloneAdmission &&
          pending_summary.pending()->aggregate.additional_count==1 &&
          pending_summary.pending()->aggregate.first_ms==pending_first_ms &&
          pending_summary.pending()->aggregate.last_ms==pending_last_ms,
          "new positive activity stays standalone while a closed summary awaits durable admission");
    pending_summary.summary_committed();
    check(pending_summary.observe(blocked_episode,true)==
              gs::activity::ObservationDisposition::FirstEventRequired,
          "summary admission restores episode aggregation for later activity");

    gs::activity::ActivityEpisode visit_boundary;
    check(visit_boundary.initialize(episode_capabilities),
          "outage visit boundary uses the existing qualified activity profile");
    const gs::activity::ActivityObservation visit_first{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,1000,1000,0,gs::CoverageState::Unknown};
    check(visit_boundary.observe(visit_first,true)==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          visit_boundary.confirm_first_after_durable_admission(visit_first,true),
          "first observation of an outage visit remains durable before aggregation");
    const gs::activity::ActivityObservation visit_repeat{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,2000,2000,0,gs::CoverageState::Unknown};
    check(visit_boundary.observe(visit_repeat,true)==
              gs::activity::ObservationDisposition::RepeatAggregated,
          "same-visit outage repeats remain coalesced");
    const auto next_visit_ms=2000+gs::activity::ActivityEpisode::visit_merge_ms;
    const gs::activity::ActivityObservation next_visit{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,next_visit_ms,next_visit_ms,
        0,gs::CoverageState::Unknown};
    check(visit_boundary.observe(next_visit,true)==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          visit_boundary.pending() &&
          visit_boundary.pending()->aggregate.additional_count==1 &&
          visit_boundary.pending()->aggregate.first_ms==2000 &&
          visit_boundary.pending()->aggregate.last_ms==2000,
          "exact five-minute outage gap closes the earlier repeat summary and admits a new visit first");
    check(visit_boundary.confirm_first_after_durable_admission(next_visit,true),
          "new visit episode starts only after its independent Motion is durable");
    const auto pending_open=visit_boundary.checkpoint();
    check(pending_open.pending && pending_open.started_ms==next_visit_ms &&
          pending_open.repeats==0 &&
          visit_boundary.next_deadline_ms()==next_visit_ms+
              gs::activity::ActivityEpisode::offline_idle_ms,
          "pending summary and new first coexist without adding a five-minute wake deadline");
    gs::activity::ActivityEpisode after_restart;
    check(after_restart.initialize(episode_capabilities) &&
          after_restart.restore_after_restart(pending_open) && after_restart.pending() &&
          after_restart.pending()->aggregate.additional_count==1 &&
          after_restart.pending()->aggregate.first_ms==2000 &&
          after_restart.pending()->aggregate.last_ms==2000 &&
          after_restart.checkpoint().started_ms==-1,
          "restart preserves historical summary endpoints without restoring an active timer");
    const gs::activity::ActivityObservation during_pending{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,next_visit_ms+1000,next_visit_ms+1000,
        0,gs::CoverageState::Unknown};
    check(visit_boundary.observe(during_pending,true)==
              gs::activity::ObservationDisposition::RequiresStandaloneAdmission,
          "activity stays standalone while the prior visit summary awaits storage");
    visit_boundary.summary_committed();
    const gs::activity::ActivityObservation after_pending{
        "pending-summary-node","hall",gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw,next_visit_ms+2000,next_visit_ms+2000,
        0,gs::CoverageState::Unknown};
    check(visit_boundary.observe(after_pending,true)==
              gs::activity::ObservationDisposition::RepeatAggregated,
          "summary admission resumes aggregation inside the new visit");
}

void test_ap_e_minimum_information_comparison() {
    using gs::Milliseconds;
    using gs::EpochSeconds;
    constexpr Milliseconds day_ms = 24LL * 60LL * 60LL * 1000LL;
    const std::array<const char*, 8> shapes{{
        "uniform_day", "dense", "burst", "gapped", "reordered_delivery",
        "outage", "mixed", "night_boundary"
    }};
    const std::array<std::size_t, 3> volumes{{100U, 2000U, 10000U}};
    constexpr EpochSeconds utc_midnight = 1767225600;
    const auto wire_bytes = [](const gs::DomainEvent& value) {
        auto message = gs::node_message_from_event(value);
        message.sensor_type = gs::SensorType::Pir;
        message.battery_mv = 3800;
        message.rssi_dbm = -50;
        const auto encoded = gs::transport::encode_node_message(message);
        check(static_cast<bool>(encoded), "AP-E comparison event encodes with the maintained NodeMessage codec");
        return encoded.frame.size;
    };
    const auto evaluate = [](const std::vector<gs::DomainEvent>& events,
                             gs::CoverageState coverage) {
        gs::ActivityRuleConfig rules;
        rules.daytime_inactivity_enabled = false;
        rules.post_door_inactivity_enabled = false;
        rules.night_activity_enabled = true;
        rules.night_start_minute = 22U * 60U;
        rules.night_end_minute = 6U * 60U;
        rules.night_bathroom_visit_threshold = 65535;
        rules.night_common_visit_threshold = 65535;
        rules.night_visit_merge_seconds = 300;
        gs::ActivityRuleState state;
        const gs::RuleEvaluationContext context{
            gs::HomeMode::Home, coverage, true};
        auto next_day_rollover = utc_midnight + 12 * 60 * 60;
        for (const auto& input : events) {
            while (input.occurred_at >= next_day_rollover) {
                gs::RulesCore::evaluate_activity_timers(
                    state, rules, next_day_rollover, 12U * 60U, context);
                next_day_rollover += 24 * 60 * 60;
            }
            const auto day_seconds = input.occurred_at % (24 * 60 * 60);
            const auto minute = static_cast<std::uint16_t>(day_seconds / 60);
            gs::RulesCore::apply_activity_event(state, rules, input, minute, context);
        }
        return state;
    };

    std::cout << "AP_E_MIN_INFO,shape,observations,raw_records,episode_records,raw_wire_bytes,episode_wire_bytes,raw_visits,episode_visits,raw_night_active,episode_night_active,raw_latest,episode_latest,rule_equivalent\n";
    for (const auto* shape : shapes) {
        for (const auto volume : volumes) {
            std::vector<Milliseconds> times;
            times.reserve(volume);
            const auto span = std::string(shape) == "outage"
                ? 30LL * 60LL * 60LL * 1000LL : day_ms;
            const auto burst_count = std::min<std::size_t>(
                144U, std::max<std::size_t>(1U, (volume + 69U) / 70U));
            for (std::size_t index = 0; index < volume; ++index) {
                Milliseconds at = 0;
                if (std::string(shape) == "dense") {
                    at = static_cast<Milliseconds>((index * 60LL * 60LL * 1000LL) / volume);
                } else if (std::string(shape) == "burst") {
                    const auto block = (index * burst_count) / volume;
                    const auto block_start = (block * volume + burst_count - 1U) / burst_count;
                    const auto block_end = ((block + 1U) * volume + burst_count - 1U) / burst_count;
                    const auto members = std::max<std::size_t>(1U, block_end - block_start);
                    const auto within = index - block_start;
                    const auto available_span = span - 4LL * 60LL * 1000LL;
                    const auto block_offset = burst_count > 1U
                        ? static_cast<Milliseconds>((block * static_cast<std::uint64_t>(available_span)) /
                              (burst_count - 1U)) : 0;
                    const auto within_span = members > 1U
                        ? static_cast<Milliseconds>((within * 4LL * 60LL * 1000LL) / (members - 1U)) : 0;
                    at = block_offset + within_span;
                } else if (std::string(shape) == "gapped") {
                    const auto group = (index * 10U) / volume;
                    const auto group_start = (group * volume + 9U) / 10U;
                    const auto group_end = ((group + 1U) * volume + 9U) / 10U;
                    const auto members = std::max<std::size_t>(1U, group_end - group_start);
                    const auto within = index - group_start;
                    const auto within_span = members > 1U
                        ? static_cast<Milliseconds>((within * 30000U) / (members - 1U)) : 0;
                    at = 21LL * 60LL * 60LL * 1000LL + 30LL * 60LL * 1000LL +
                         static_cast<Milliseconds>(group * 6U * 60U * 1000U) + within_span;
                } else if (std::string(shape) == "reordered_delivery") {
                    at = static_cast<Milliseconds>((index * 4LL * 60LL * 60LL * 1000LL) / volume);
                } else if (std::string(shape) == "night_boundary") {
                    at = 22LL * 60LL * 60LL * 1000LL - 60LL * 1000LL +
                         static_cast<Milliseconds>((index * 120LL * 1000LL) / volume);
                } else {
                    at = static_cast<Milliseconds>((index * static_cast<std::uint64_t>(span)) / volume);
                }
                times.push_back(at);
            }

            std::vector<std::size_t> delivery_order(volume);
            for (std::size_t index = 0; index < volume; ++index) delivery_order[index] = index;
            std::vector<gs::DomainEvent> raw_events;
            std::vector<gs::DomainEvent> episode_events;
            raw_events.reserve(volume);
            episode_events.reserve(volume);
            std::size_t sequence = 1;
            for (const auto index : delivery_order) {
                const auto at = times[index];
                const auto occurred = utc_midnight + at / 1000;
                auto input = event(sequence++, gs::EventKind::Motion, occurred,
                                   "ap-e-node", "bathroom");
                input.monotonic_ms = at;
                raw_events.push_back(input);
            }

            gs::activity::ActivityCapabilities capabilities;
            capabilities.source_id = "ap-e-node";
            capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
            capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
            capabilities.timestamp_semantics = gs::activity::TimestampSemantics::MonotonicMilliseconds;
            capabilities.timestamp_resolution_ms = 1;
            capabilities.coverage = gs::activity::CoverageCapability::ExplicitState;
            capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
            gs::activity::ActivityEpisode episode;
            check(episode.initialize(capabilities), "AP-E comparison initializes the existing ActivityEpisode");
            std::uint64_t compact_sequence = 1;
            const auto append_pending_summary = [&]() {
                if (!episode.pending()) return;
                const auto& summary = *episode.pending();
                const auto last = utc_midnight + summary.aggregate.last_ms / 1000;
                auto item = event(compact_sequence++, gs::EventKind::MotionSummary,
                    last, "ap-e-node", summary.room);
                item.monotonic_ms = summary.aggregate.last_ms;
                item.motion_aggregate = summary.aggregate;
                episode_events.push_back(std::move(item));
                episode.summary_committed();
            };
            for (const auto index : delivery_order) {
                const auto at = times[index];
                const auto received = at;
                const auto coverage =
                    (std::string(shape) == "gapped" && ((index * 10U) / volume) % 2U != 0U)
                        ? gs::CoverageState::Unknown : gs::CoverageState::Covered;
                const gs::activity::ActivityObservation observation{
                    "ap-e-node", "bathroom", gs::activity::ObservationKind::QualifiedMotion,
                    gs::activity::ObservationMode::QualifiedRaw, at, received, 0, coverage};
                const auto disposition = episode.observe(observation, true);
                if (disposition == gs::activity::ObservationDisposition::FirstEventRequired) {
                    append_pending_summary();
                    auto first = event(compact_sequence++, gs::EventKind::Motion,
                        utc_midnight + at / 1000, "ap-e-node", "bathroom");
                    first.monotonic_ms = at;
                    episode_events.push_back(std::move(first));
                    check(episode.confirm_first_after_durable_admission(observation, true),
                          "AP-E comparison confirms each first Motion only after modeled durable admission");
                } else if (disposition == gs::activity::ObservationDisposition::RepeatAggregated) {
                    // The existing ActivityEpisode retains this repeat in its bounded summary.
                } else {
                    append_pending_summary();
                    auto standalone = event(compact_sequence++, gs::EventKind::Motion,
                        utc_midnight + at / 1000, "ap-e-node", "bathroom");
                    standalone.monotonic_ms = at;
                    episode_events.push_back(std::move(standalone));
                }
            }
            if (!times.empty()) {
                episode.poll(times.back() + gs::activity::ActivityEpisode::offline_idle_ms + 1, true);
                append_pending_summary();
            }

            if (std::string(shape) == "reordered_delivery") {
                for (std::size_t index = 0; index + 1U < raw_events.size(); index += 32U)
                    std::swap(raw_events[index], raw_events[index + 1U]);
                for (std::size_t index = 0; index + 1U < episode_events.size(); index += 32U)
                    std::swap(episode_events[index], episode_events[index + 1U]);
            }
            if (std::string(shape) == "mixed") {
                const std::array<gs::EventKind, 4> independent{{
                    gs::EventKind::DoorOpen, gs::EventKind::DoorClosed,
                    gs::EventKind::OkPressed, gs::EventKind::CallFamily
                }};
                std::uint64_t extra_sequence = 20000;
                for (std::size_t index = 0; index < independent.size(); ++index) {
                    const auto at = utc_midnight + static_cast<EpochSeconds>(index * 300U);
                    const auto sequence_number = extra_sequence++;
                    raw_events.push_back(event(sequence_number, independent[index], at,
                                               "ap-e-node", "entry"));
                    episode_events.push_back(event(sequence_number, independent[index], at,
                                                   "ap-e-node", "entry"));
                }
            }

            if (std::string(shape) == "mixed") {
                const auto preserved_begin = raw_events.size() - 4U;
                bool independent_events_preserved = episode_events.size() >= 4U;
                if (independent_events_preserved) {
                    for (std::size_t index = 0; index < 4U; ++index) {
                        const auto& raw = raw_events[preserved_begin + index];
                        const auto& grouped = episode_events[episode_events.size() - 4U + index];
                        independent_events_preserved = independent_events_preserved &&
                            raw.key.source_id == grouped.key.source_id &&
                            raw.key.session_id == grouped.key.session_id &&
                            raw.key.sequence == grouped.key.sequence &&
                            raw.kind == grouped.kind && raw.location == grouped.location &&
                            raw.occurred_at == grouped.occurred_at;
                    }
                }
                check(independent_events_preserved,
                      "episode grouping preserves each mixed door and explicit-action event identity and content");
            }

            std::size_t raw_bytes = 0;
            std::size_t episode_bytes = 0;
            for (const auto& item : raw_events) raw_bytes += wire_bytes(item);
            for (const auto& item : episode_events) episode_bytes += wire_bytes(item);
            const auto coverage = std::string(shape) == "gapped"
                ? gs::CoverageState::Unknown : gs::CoverageState::Covered;
            const auto raw_rules = evaluate(raw_events, coverage);
            const auto episode_rules = evaluate(episode_events, coverage);
            const bool equivalent =
                raw_rules.last_activity_at == episode_rules.last_activity_at &&
                raw_rules.last_activity_time_trusted == episode_rules.last_activity_time_trusted &&
                raw_rules.night_window_active == episode_rules.night_window_active &&
                raw_rules.night_bathroom_visits == episode_rules.night_bathroom_visits &&
                raw_rules.night_common_visits == episode_rules.night_common_visits;
            std::cout << "AP_E_MIN_INFO," << shape << ',' << volume << ','
                      << raw_events.size() << ',' << episode_events.size() << ','
                      << raw_bytes << ',' << episode_bytes << ','
                      << raw_rules.night_bathroom_visits << ','
                      << episode_rules.night_bathroom_visits << ','
                      << raw_rules.night_window_active << ','
                      << episode_rules.night_window_active << ','
                      << raw_rules.last_activity_at.value_or(-1) << ','
                      << episode_rules.last_activity_at.value_or(-1) << ','
                      << (equivalent ? "yes" : "no") << '\n';
            check(equivalent,
                  std::string("same-trace RulesCore outcome is preserved for ") + shape +
                  " at " + std::to_string(volume) + " observations");
            if (std::string(shape) == "gapped") {
                check(coverage == gs::CoverageState::Unknown &&
                          episode_rules.last_activity_at.has_value() &&
                          episode_rules.last_activity_time_trusted,
                      "positive motion remains actionable while whole-window coverage is unknown");
            }
        }
    }
}

void test_authenticated_hub_event_log() {
    auto motion = gs::node_message_from_event(
        event(10, gs::EventKind::Motion, 150, "hil-signed-fota", "living-room"));
    motion.session_id = 400;
    motion.sensor_type = gs::SensorType::Pir;
    const gs::EventKey motion_key{"hil-signed-fota", 400, 10, "c3-146393c5d158"};
    check(gs::hub::format_authenticated_event_log(
              "hil-signed-fota", motion, motion_key, gs::AckClass::Durable, "ESP_OK") ==
          "Authenticated event logical=hil-signed-fota session=400 seq=10 sensor=PIR "
          "event=MOTION event_id=" + motion_key.str() +
          " room=living-room ack=0 send=ESP_OK",
          "authenticated motion log identifies session, sequence, type, source and ACK");

    auto summary = motion;
    summary.sequence_number = 11;
    summary.event_type = gs::EventKind::MotionSummary;
    const gs::EventKey summary_key{"hil-signed-fota", 400, 11, "c3-146393c5d158"};
    check(gs::hub::event_log_sensor_name(summary.sensor_type) == std::string("PIR") &&
          gs::hub::event_log_kind_name(summary.event_type) ==
              std::string("MOTION_SUMMARY") &&
          gs::hub::format_authenticated_event_log(
              "hil-signed-fota", summary, summary_key, gs::AckClass::Durable, "ESP_OK")
                  .find("sensor=PIR event=MOTION_SUMMARY") != std::string::npos,
          "authenticated motion-summary log classification is distinct from Motion");

    check(gs::hub::event_log_sensor_name(gs::SensorType::Reed) == std::string("REED") &&
          gs::hub::event_log_kind_name(gs::EventKind::DoorOpen) ==
              std::string("DOOR_OPEN"),
          "another ordinary authenticated event type has a stable log classification");

    gs::NodeHealthSnapshot health;
    health.node_id = "hil-signed-fota";
    health.session_id = 400;
    health.health_sequence = 1;
    const auto encoded_health = gs::transport::encode_node_health(health);
    check(encoded_health && gs::transport::classify_frame(
              encoded_health.frame.bytes.data(), encoded_health.frame.size) ==
              gs::transport::FrameClass::NodeHealth,
          "NodeHealth remains separately classified from authenticated business events");

    gs::hub::HubRuntime hub(4, 8);
    hub.authorize_node("hil-signed-fota", 400, true);
    check(hub.authenticated_radio_message_callback(
              motion, "hil-signed-fota", "c3-146393c5d158", 400, 150, 1000),
          "authenticated event still enters the existing Hub path");
    const auto first = hub.run_state_once();
    check(first && first->ack == gs::AckClass::Durable && first->state_changed,
          "first authenticated event still receives the durable ACK class");
    check(hub.authenticated_radio_message_callback(
              motion, "hil-signed-fota", "c3-146393c5d158", 400, 150, 1001),
          "authenticated duplicate still enters normal dedupe handling");
    const auto duplicate = hub.run_state_once();
    check(duplicate && duplicate->ack == gs::AckClass::Durable &&
          !duplicate->state_changed && hub.journal().size() == 1,
          "duplicate event ACK and dedupe behavior remain unchanged");
}

void test_node_offline_resilience() {
    gs::node::NodeRuntime offline("offline-node", 21, 32, 32);
    std::size_t admitted = 0;
    for (std::uint64_t index = 0; index < 1000; ++index) {
        const auto now = static_cast<gs::Milliseconds>(index * 2000U);
        if (offline.record(gs::EventKind::Motion, "room1", now, 0)) {
            ++admitted;
        }
        // Simulate one bounded owner-loop radio opportunity while the Hub is
        // unavailable. No sensor event is ever allowed to wait for it.
        const auto attempt = offline.next_message(now);
        if (attempt) {
            offline.transport_result({attempt->node_id, attempt->session_id,
                                      attempt->sequence_number}, false, now);
        }
    }
    check(admitted == 28, "motion backlog preserves four priority reserve slots");
    check(offline.persisted() == admitted && offline.pending() == admitted,
          "offline store and retry queue remain consistent and bounded");
    check(offline.stats().record_calls == 1000 && offline.stats().accepted == admitted &&
          offline.stats().dropped_motion == 1000 - admitted,
          "one thousand local motions are accounted without blocking");
    check(offline.next_sequence() == admitted + 1,
          "only durably admitted events consume the contiguous sequence prefix");
    check(offline.radio_stats().transport_results <= 1000 &&
          offline.radio_stats().periodic_backoff_entries > 0,
          "long offline retry work stays bounded and reaches periodic backoff");

    for (std::size_t index = 0; index < admitted; ++index) {
        const auto pending = offline.next_message(3000000);
        check(pending.has_value(), "Hub return exposes retained work without a new PIR event");
        const gs::EventKey key{pending->node_id, pending->session_id,
                               pending->sequence_number};
        check(offline.acknowledge(key, gs::AckClass::Durable),
              "Hub Durable ACK retires exactly one retained offline event");
    }
    check(offline.persisted() == 0 && offline.pending() == 0,
          "offline backlog drains without stranded store entries");
    const auto after_recovery = offline.record(gs::EventKind::Motion, "room1", 3001000, 0);
    check(after_recovery && after_recovery->sequence == admitted + 1,
          "fresh sensing resumes at the next sequence after Hub recovery");

    gs::node::NodeRuntime retry("retry-node", 22, 1, 1);
    const auto retry_key = retry.record(gs::EventKind::Motion, "room1", 0, 0);
    check(retry_key.has_value(), "Hub-unavailable-from-boot retains first event");
    const auto first = retry.next_message(0);
    check(first && first->sequence_number == retry_key->sequence,
          "first offline transmission is immediately due");
    retry.transport_result(*retry_key, false, 0);
    check(!retry.next_message(200), "retry honors deterministic delay and jitter");
    const auto mac_retry = retry.next_message(300);
    check(mac_retry && mac_retry->sequence_number == retry_key->sequence,
          "MAC failure recovers on timer with the same EventKey");
    retry.transport_result(*retry_key, true, 300);
    check(!retry.next_message(800), "MAC success still waits for application ACK timeout");
    const auto app_ack_retry = retry.next_message(1000);
    check(app_ack_retry && app_ack_retry->sequence_number == retry_key->sequence,
          "missing application ACK retries without a new PIR event");
    check(!retry.acknowledge({"retry-node", 22, 99}, gs::AckClass::Durable) &&
          retry.persisted() == 1,
          "stale ACK cannot retire current retained evidence");
    check(retry.acknowledge(*retry_key, gs::AckClass::Durable) && retry.persisted() == 0,
          "correct Durable ACK retires after recovery");

    gs::node::NodeRuntime store_limited("store-node", 23, 2, 8);
    check(store_limited.record(gs::EventKind::DoorOpen, "entry", 0, 0).has_value() &&
          store_limited.record(gs::EventKind::DoorClosed, "entry", 1, 0).has_value(),
          "priority evidence fills configured store capacity");
    check(!store_limited.record(gs::EventKind::CallFamily, "entry", 2, 0) &&
          store_limited.stats().store_full == 1 &&
          store_limited.persisted() == store_limited.pending(),
          "store-full policy rejects explicitly without stranding");

    gs::node::NodeRuntime priority("priority-node", 24, 32, 32);
    for (std::uint64_t index = 0; index < 28; ++index) {
        check(priority.record(gs::EventKind::Motion, "room1", index, 0).has_value(),
              "motion fits within repetitive-event allocation");
    }
    for (std::uint64_t index = 0; index < 4; ++index) {
        check(priority.record(gs::EventKind::CallFamily, "room1", 100 + index, 0).has_value(),
              "reserved capacity admits higher-priority non-motion evidence");
    }
    check(!priority.record(gs::EventKind::CallFamily, "room1", 200, 0) &&
          priority.stats().priority_rejected == 1,
          "priority exhaustion is explicit rather than silently coalesced");

    gs::NodeHealthSnapshot health;
    health.node_id = "offline-node";
    health.session_id = 21;
    health.health_sequence = 7;
    health.uptime_ms = 60000;
    health.raw_pir_edges = 2000;
    health.accepted_pir = 1000;
    health.rejected_pir = 972;
    health.retained_count = 28;
    health.oldest_sequence = 1;
    health.last_breadcrumb = gs::NodeBreadcrumb::RetryBackoff;
    health.last_error = gs::NodeHealthError::TxQueueFull;
    health.free_heap = 120000;
    health.minimum_free_heap = 110000;
    health.light_sleep_entry_count = 23;
    health.timer_wake_count = 14;
    health.gpio_wake_count = 9;
    health.other_wake_count = 2;
    health.last_wake_cause = gs::NodeHealthSnapshot::SleepWakeCause::Timer;
    health.last_sleep_requested_ms = 30000;
    health.last_sleep_elapsed_ms = 30012;
    const auto encoded_health = gs::transport::encode_node_health(health);
    check(encoded_health && encoded_health.frame.size <= gs::transport::kMaxFrameBytes,
          "health snapshot is compact and bounded");
    check(gs::transport::classify_frame(encoded_health.frame.bytes.data(),
                                        encoded_health.frame.size) ==
              gs::transport::FrameClass::NodeHealth,
          "health uses a separate non-business frame type");
    const auto decoded_health = gs::transport::decode_node_health(
        encoded_health.frame.bytes.data(), encoded_health.frame.size);
    check(decoded_health && decoded_health.value->health_sequence == 7 &&
          decoded_health.value->accepted_pir == 1000 &&
          decoded_health.value->oldest_sequence == 1 &&
          decoded_health.value->light_sleep_entry_count == 23 &&
          decoded_health.value->timer_wake_count == 14 &&
          decoded_health.value->gpio_wake_count == 9 &&
          decoded_health.value->other_wake_count == 2 &&
          decoded_health.value->last_wake_cause ==
              gs::NodeHealthSnapshot::SleepWakeCause::Timer &&
          decoded_health.value->last_sleep_requested_ms == 30000 &&
          decoded_health.value->last_sleep_elapsed_ms == 30012,
          "schema-2 health round trip preserves endurance and sleep diagnostics");

    gs::node::C8PhysicalSleepTraceRecorder c8_trace;
    c8_trace.observe_gpio_level(false, 0);
    c8_trace.observe_gpio_level(true, 100);
    c8_trace.note_sleep_inhibited_by_gpio_high(true);
    c8_trace.note_entry_race_aborted_by_gpio_high(true);
    c8_trace.observe_gpio_level(false, 1100);
    c8_trace.note_sleep_entry(false);
    c8_trace.note_wake(true, 1U);
    c8_trace.note_owner_resumed(true);
    const auto trace_snapshot = c8_trace.snapshot(1100);
    check(trace_snapshot.pir_high_episodes == 1 &&
          trace_snapshot.pir_high_total_ms == 1000 &&
          trace_snapshot.pir_high_max_episode_ms == 1000 &&
          trace_snapshot.sleep_decisions_inhibited_pir_high == 1 &&
          trace_snapshot.entry_races_aborted_pir_high == 1 &&
          trace_snapshot.sleep_entries_with_gpio4_high == 0 &&
          !trace_snapshot.last_sleep_entry_gpio4_high &&
          trace_snapshot.last_wake_gpio4_high &&
          trace_snapshot.last_radio_restore_result == 1U &&
          trace_snapshot.last_owner_resumed,
          "C8 observer measures actual high episodes, sleep inhibition, wake, restore, and resume");

    auto c8_health = health;
    c8_health.schema = gs::NodeHealthSnapshot::c8_physical_trace_schema_version;
    c8_health.c8_physical_sleep_trace = trace_snapshot;
    const auto encoded_c8_health = gs::transport::encode_node_health(c8_health);
    const auto decoded_c8_health = encoded_c8_health
        ? gs::transport::decode_node_health(encoded_c8_health.frame.bytes.data(),
                                            encoded_c8_health.frame.size)
        : gs::transport::DecodeResult<gs::NodeHealthSnapshot>{};
    check(encoded_c8_health && decoded_c8_health &&
          encoded_c8_health.frame.size <= gs::transport::kMaxFrameBytes &&
          decoded_c8_health.value->schema ==
              gs::NodeHealthSnapshot::c8_physical_trace_schema_version &&
          decoded_c8_health.value->c8_physical_sleep_trace &&
          decoded_c8_health.value->c8_physical_sleep_trace->pir_high_total_ms == 1000 &&
          decoded_c8_health.value->c8_physical_sleep_trace->sleep_decisions_inhibited_pir_high == 1 &&
          decoded_c8_health.value->c8_physical_sleep_trace->sleep_entries_with_gpio4_high == 0 &&
          decoded_c8_health.value->c8_physical_sleep_trace->last_radio_restore_result == 1U &&
          decoded_c8_health.value->c8_physical_sleep_trace->last_owner_resumed,
          "schema-3 physical trace round trips in the bounded existing NodeHealth frame");
    auto invalid_c8_health = c8_health;
    invalid_c8_health.c8_physical_sleep_trace->last_radio_restore_result = 3U;
    check(!gs::transport::encode_node_health(invalid_c8_health),
          "C8 trace rejects an unknown radio-restore disposition");
    auto missing_c8_trace_health = c8_health;
    missing_c8_trace_health.c8_physical_sleep_trace.reset();
    check(!gs::transport::encode_node_health(missing_c8_trace_health),
          "schema-3 health cannot omit its declared physical trace");

    auto legacy_health = health;
    legacy_health.schema = gs::NodeHealthSnapshot::legacy_schema_version;
    const auto encoded_legacy_health = gs::transport::encode_node_health(legacy_health);
    const auto decoded_legacy_health = encoded_legacy_health
        ? gs::transport::decode_node_health(encoded_legacy_health.frame.bytes.data(),
                                            encoded_legacy_health.frame.size)
        : gs::transport::DecodeResult<gs::NodeHealthSnapshot>{};
    check(encoded_legacy_health && decoded_legacy_health &&
          decoded_legacy_health.value->schema ==
              gs::NodeHealthSnapshot::legacy_schema_version &&
          decoded_legacy_health.value->retained_count == 28 &&
          decoded_legacy_health.value->light_sleep_entry_count == 0 &&
          decoded_legacy_health.value->timer_wake_count == 0 &&
          decoded_legacy_health.value->last_wake_cause ==
              gs::NodeHealthSnapshot::SleepWakeCause::Unknown,
          "schema-1 health remains decodable with default sleep telemetry");

    gs::node::QualifiedInput pir(gs::EventKind::Motion, std::nullopt, 1, 1);
    check(!pir.sample(false, 0), "offline sensing initializes independently");
    std::size_t local_events = 0;
    for (gs::Milliseconds now = 2; now < 4002; now += 4) {
        (void)pir.sample(true, now);
        if (pir.sample(true, now + 1)) ++local_events;
        (void)pir.sample(false, now + 2);
        (void)pir.sample(false, now + 3);
    }
    check(local_events == 1000,
          "local sensing continues for one thousand cycles independent of transport capacity");

    for (int cycle = 0; cycle < 3; ++cycle) {
        gs::node::NodeRuntime cycling("cycle-node", 30 + cycle, 2, 2);
        const auto key = cycling.record(gs::EventKind::Motion, "room1", 0, 0);
        check(key && cycling.next_message(0), "Hub-off cycle starts bounded retry work");
        cycling.transport_result(*key, false, 0);
        const auto recovered = cycling.next_message(300);
        check(recovered && cycling.acknowledge(*key, gs::AckClass::Durable),
              "repeated Hub off/on cycle recovers without reboot or new PIR");
    }
}

void test_node_power_diagnostics() {
    gs::node::QualifiedInput pir(gs::EventKind::Motion, std::nullopt, 150, 1000);
    gs::node::PirNoiseMonitor noise;
    check(!pir.sample(false, 0), "PIR starts idle");
    check(!pir.sample(true, 10), "PIR rise still requires debounce");
    const auto first = pir.sample(true, 160);
    check(first == gs::EventKind::Motion &&
          !noise.observe(true, first.has_value(), 160),
          "first qualified PIR is delivered without a noise fault");
    bool warned = false;
    for (int index = 0; index < 24; ++index)
        warned |= noise.observe(index % 2 == 0, false, 200 + index * 10);
    check(warned && noise.snapshot().noisy_windows == 1 &&
          noise.snapshot().rapid_edges >= 20,
          "rapid PIR edges produce one bounded diagnostic per window");
    check(!noise.observe(true, false, 500) &&
          noise.snapshot().noisy_windows == 1,
          "additional noisy edges do not flood the same window");
    check(noise.observe(true, false, 300500) &&
          noise.snapshot().stuck_high && noise.snapshot().stuck_high_reports == 1,
          "sustained PIR high is observable without disabling sensing");
    check(!noise.observe(true, false, 300520) &&
          noise.snapshot().stuck_high_reports == 1,
          "stuck-high fault is reported once per continuous high interval");
    check(pir.sample(false, 300530) == std::nullopt &&
          !noise.observe(false, false, 300530) &&
          !noise.snapshot().stuck_high,
          "PIR low clears diagnostic state while sensing remains active");
    check(!pir.sample(false, 300690) && !pir.sample(true, 300700) &&
          pir.sample(true, 300860) == gs::EventKind::Motion,
          "a valid later PIR event still qualifies after noisy input");

    gs::node::NodeLedPolicy led;
    check(!led.active(0) && !led.on(0), "LED defaults off");
    led.trigger(gs::node::LedSignal::Ready, 100);
    check(led.on(100) && !led.on(250) && led.on(400) &&
          !led.active(550), "ready indication uses two bounded nonblocking pulses");
    led.trigger(gs::node::LedSignal::Delivery, 600);
    check(led.on(600) && !led.active(680),
          "delivery indication ends without blocking owner work");
    led.trigger(gs::node::LedSignal::Fault, 700);
    led.trigger(gs::node::LedSignal::Delivery, 710);
    check(led.on(710) && led.active(1180) && !led.active(1240),
          "fault indication is bounded and not displaced by delivery");
}

void test_node_outage_profile() {
    gs::node::NodeRuntime node("outage-node", 50, 8, 8);
    const auto motion = node.record(gs::EventKind::Motion, "room", 0, 0);
    check(motion && node.has_pending_key(*motion),
          "outage fixture retains the original motion identity");
    auto due = node.next_message(0);
    check(due && due->sequence_number == motion->sequence,
          "first normal attempt remains immediate");
    node.transport_result(*motion, false, 0);
    check(!node.next_message(200) && node.next_message(300),
          "normal initial backoff remains unchanged");
    node.transport_result(*motion, false, 300);
    check(!node.next_message(800) && node.next_message(1000),
          "normal second retry remains on the existing ladder");
    gs::node::PowerPolicy policy;
    policy.observe_unacknowledged_attempt();
    policy.observe_unacknowledged_attempt();
    check(policy.consecutive_unacknowledged() == 2 &&
          !node.outage_profile(), "two failed attempts do not enter outage");
    policy.observe_unacknowledged_attempt();
    node.set_outage_profile(policy.consecutive_unacknowledged() >= 3, 1000);
    check(node.outage_profile(), "confirmed outage selects periodic profile");
    node.transport_result(*motion, false, 1000);
    const auto next = node.next_retry_deadline();
    check(next && *next >= 61000 && *next <= 61200 &&
          !node.next_message(60000),
          "confirmed outage limits ordinary retry opportunities to about one per minute");

    const auto door = node.record(gs::EventKind::DoorOpen, "entry", 2000, 0);
    check(door && node.next_retry_deadline() == 2000,
          "new priority work remains due despite ordinary recovery gate");
    due = node.next_message(2000);
    check(due && due->sequence_number == door->sequence,
          "new door event bypasses the motion probe gate once");
    node.transport_result(*door, false, 2000);
    check(!node.next_message(3000) && node.has_pending_key(*motion) &&
          node.has_pending_key(*door),
          "outage retains both identities and does not create a retry burst");
    due = node.next_message(62500);
    check(due && due->sequence_number == door->sequence,
          "priority retained work wins the next bounded recovery opportunity");
    node.transport_result(*door, false, 62500);
    check(!node.next_message(120000) &&
          node.next_retry_deadline() && *node.next_retry_deadline() >= 122500 &&
          node.radio_stats().periodic_backoff_entries >= 1,
          "confirmed outage remains periodic without an all-pending retry storm");
    check(!node.acknowledge(*motion, gs::AckClass::ReceivedVolatile) &&
          node.has_pending_key(*motion),
          "volatile ACK cannot retire durable outage evidence");
    policy.observe_authenticated_contact();
    node.set_outage_profile(false, 120001);
    check(!node.outage_profile() && policy.consecutive_unacknowledged() == 0 &&
          node.next_retry_deadline() && *node.next_retry_deadline() <= 120001 &&
          node.next_message(120001),
          "authenticated recovery clears outage and schedules retained work");
    check(node.acknowledge(*motion, gs::AckClass::Durable) &&
          node.acknowledge(*door, gs::AckClass::Durable) &&
          node.pending() == 0 && node.persisted() == 0,
          "matching durable ACKs retire the original event identities");
}

void test_data_plane_codec_and_ack_policy() {
    namespace wire = gs::transport;

    gs::NodeMessage message;
    message.node_id = std::string(wire::kMaxSourceIdBytes, 'n');
    message.session_id = 0x0102030405060708ULL;
    message.sequence_number = 0x1112131415161718ULL;
    message.sensor_type = gs::SensorType::Pir;
    message.event_type = gs::EventKind::Motion;
    message.location = std::string(wire::kMaxLocationBytes, 'l');
    message.monotonic_ms = 123456789;
    message.occurred_at = 1700000000;
    message.time_uncertainty_ms = 2300;
    message.battery_mv = 3775;
    message.rssi_dbm = -67;
    message.is_test = true;
    gs::NodePowerTelemetry power;
    power.deep_sleep_ms = 900000;
    power.awake_ms = 100000;
    power.sensor_active_ms = 25000;
    power.radio_tx_ms = 5000;
    power.radio_rx_ms = 7000;
    power.radio_tx_packets = 44;
    power.radio_retries = 2;
    power.wake_count = 18;
    power.heartbeat_count = 14;
    power.boot_count = 3;
    power.brownout_count = 1;
    message.power = power;
    message.payload_json = std::string(wire::kMaxPayloadJsonBytes, 'p');

    const auto encoded = wire::encode_node_message(message);
    check(encoded && encoded.frame.size <= wire::kMaxFrameBytes && encoded.frame.size < 250,
          "maximum data-plane message fits bounded ESP-NOW payload");
    check(encoded.frame.bytes[0] == 0x47 && encoded.frame.bytes[1] == 0x53 &&
          encoded.frame.bytes[2] == 0x44 && encoded.frame.bytes[3] == 0x50 &&
          encoded.frame.bytes[4] == wire::kDataPlaneVersion &&
          encoded.frame.bytes[5] == static_cast<std::uint8_t>(wire::FrameType::NodeMessage),
          "data-plane envelope has deterministic magic, version and type");
    check(wire::classify_frame(encoded.frame.bytes.data(), encoded.frame.size) ==
              wire::FrameClass::NodeMessage,
          "node message frame discriminator is recognized");

    const auto decoded = wire::decode_node_message(encoded.frame.bytes.data(), encoded.frame.size);
    check(decoded && decoded.value->node_id == message.node_id &&
          decoded.value->session_id == message.session_id &&
          decoded.value->sequence_number == message.sequence_number &&
          decoded.value->event_type == message.event_type &&
          decoded.value->sensor_type == message.sensor_type &&
          decoded.value->location == message.location,
          "NodeMessage round trip preserves EventKey, event, sensor and location");
    check(decoded.value->monotonic_ms == message.monotonic_ms &&
          decoded.value->occurred_at == message.occurred_at &&
          decoded.value->time_uncertainty_ms == message.time_uncertainty_ms &&
          decoded.value->battery_mv == message.battery_mv &&
          decoded.value->rssi_dbm == message.rssi_dbm &&
          decoded.value->is_test == message.is_test &&
          decoded.value->payload_json == message.payload_json,
          "NodeMessage round trip preserves timing, battery, RSSI, flags and payload");
    check(decoded.value->power.has_value() &&
          decoded.value->power->deep_sleep_ms == power.deep_sleep_ms &&
          decoded.value->power->awake_ms == power.awake_ms &&
          decoded.value->power->sensor_active_ms == power.sensor_active_ms &&
          decoded.value->power->radio_tx_ms == power.radio_tx_ms &&
          decoded.value->power->radio_rx_ms == power.radio_rx_ms &&
          decoded.value->power->radio_tx_packets == power.radio_tx_packets &&
          decoded.value->power->radio_retries == power.radio_retries &&
          decoded.value->power->wake_count == power.wake_count &&
          decoded.value->power->heartbeat_count == power.heartbeat_count &&
          decoded.value->power->boot_count == power.boot_count &&
          decoded.value->power->brownout_count == power.brownout_count,
          "NodeMessage round trip preserves all power telemetry");

    auto legacy = message;
    legacy.schema = gs::NodeProtocolPolicy::previous_wire_schema;
    const auto legacy_frame = wire::encode_node_message(legacy);
    check(legacy_frame && static_cast<bool>(wire::decode_node_message(
          legacy_frame.frame.bytes.data(), legacy_frame.frame.size)),
          "schema-2 ordinary event remains decodable after schema-3 extension");
    auto malformed_summary = message;
    malformed_summary.event_type = gs::EventKind::MotionSummary;
    check(!wire::encode_node_message(malformed_summary),
          "summary without typed count and time range is rejected");
    malformed_summary.motion_aggregate = gs::DomainEvent::MotionAggregate{1, 10, 20};
    malformed_summary.schema = gs::NodeProtocolPolicy::previous_wire_schema;
    check(!wire::encode_node_message(malformed_summary),
          "schema-2 cannot misrepresent a typed summary");

    gs::NodeAckMessage ack = gs::make_node_ack(
        {message.node_id, message.session_id, message.sequence_number},
        gs::AckClass::Durable, 1700000001,
        std::string(wire::kMaxAckReasonBytes, 'r'));
    const auto encoded_ack = wire::encode_node_ack(ack);
    check(encoded_ack && wire::classify_frame(encoded_ack.frame.bytes.data(), encoded_ack.frame.size) ==
              wire::FrameClass::NodeAck,
          "NodeAckMessage encodes within the data-plane ACK envelope");
    const auto decoded_ack = wire::decode_node_ack(
        encoded_ack.frame.bytes.data(), encoded_ack.frame.size);
    check(decoded_ack && decoded_ack.value->node_id == ack.node_id &&
          decoded_ack.value->session_id == ack.session_id &&
          decoded_ack.value->sequence_number == ack.sequence_number &&
          decoded_ack.value->ack_type == gs::AckClass::Durable &&
          decoded_ack.value->hub_received_at == ack.hub_received_at &&
          decoded_ack.value->reason == ack.reason,
          "NodeAckMessage round trip preserves identity, class, time and reason");

    check(wire::decode_node_message(encoded.frame.bytes.data(), encoded.frame.size - 1).error ==
              wire::CodecError::Truncated,
          "truncated frame is rejected");
    auto bad = encoded.frame;
    bad.bytes[0] ^= 0x01U;
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error == wire::CodecError::BadMagic,
          "bad magic is rejected");
    bad = encoded.frame;
    bad.bytes[4] = static_cast<std::uint8_t>(wire::kDataPlaneVersion + 1U);
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error ==
              wire::CodecError::UnsupportedVersion,
          "unsupported data-plane version is rejected");
    bad = encoded.frame;
    bad.bytes[5] = 0x7FU;
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error ==
              wire::CodecError::UnknownFrameType,
          "unknown frame type is rejected");

    const std::size_t source_length = message.node_id.size();
    const std::size_t sensor_offset = 29U + source_length;
    const std::size_t event_offset = sensor_offset + 1U;
    const std::size_t location_length_offset = event_offset + 1U;
    const std::size_t flags_offset = location_length_offset + 1U + message.location.size() + 8U;
    bad = encoded.frame;
    bad.bytes[sensor_offset] = 0x7FU;
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error == wire::CodecError::InvalidValue,
          "impossible SensorType is rejected");
    bad = encoded.frame;
    bad.bytes[event_offset] = 0x7FU;
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error == wire::CodecError::InvalidValue,
          "impossible EventKind is rejected");
    bad = encoded.frame;
    bad.bytes[12] = static_cast<std::uint8_t>(wire::kMaxSourceIdBytes + 1U);
    check(!wire::decode_node_message(bad.bytes.data(), bad.size),
          "oversized encoded source length is rejected");
    bad = encoded.frame;
    bad.bytes[flags_offset] |= 0x80U;
    check(wire::decode_node_message(bad.bytes.data(), bad.size).error ==
              wire::CodecError::MalformedFlags,
          "unknown optional-presence flags are rejected");
    bad = encoded.frame;
    bad.bytes[bad.size] = 0U;
    check(wire::decode_node_message(bad.bytes.data(), bad.size + 1U).error ==
              wire::CodecError::TrailingData,
          "trailing bytes are rejected");

    auto bad_ack = encoded_ack.frame;
    const std::size_t ack_class_offset = 29U + ack.node_id.size();
    bad_ack.bytes[ack_class_offset] = 0x7FU;
    check(wire::decode_node_ack(bad_ack.bytes.data(), bad_ack.size).error ==
              wire::CodecError::InvalidValue,
          "invalid AckClass is rejected");

    const std::array<std::uint8_t, 8> fota_frame{{0x4F, 0x46, 0x53, 0x47, 1, 1, 0, 0}};
    check(wire::classify_frame(fota_frame.data(), fota_frame.size()) ==
              wire::FrameClass::ControlFota &&
          wire::decode_node_message(fota_frame.data(), fota_frame.size()).error ==
              wire::CodecError::BadMagic,
          "FOTA control frame is classified separately and never decoded as NodeMessage");

    gs::node::NodeRuntime runtime("ack-node", 42);
    const auto retained_key = runtime.record(gs::EventKind::Motion, "room1", 0, 0,
                                             86400, 0, false, gs::SensorType::Pir, 0);
    check(retained_key.has_value() && runtime.persisted() == 1,
          "business event is retained before transport");
    const auto first_attempt = runtime.next_message(0);
    check(first_attempt && first_attempt->session_id == 42 && first_attempt->sequence_number == 1,
          "runtime creates first typed message identity");
    runtime.transport_result(*retained_key, true, 0);
    check(runtime.persisted() == 1,
          "ESP-NOW MAC delivery success alone does not retire durable evidence");
    check(!runtime.acknowledge(*retained_key, gs::AckClass::ReceivedVolatile) &&
          runtime.persisted() == 1,
          "ReceivedVolatile does not retire a business event");
    check(!runtime.acknowledge({"ack-node", 42, 99}, gs::AckClass::Durable) &&
          runtime.persisted() == 1,
          "wrong EventKey ACK cannot retire another event");
    const auto retry = runtime.next_message(237);
    check(retry && retry->node_id == first_attempt->node_id &&
          retry->session_id == first_attempt->session_id &&
          retry->sequence_number == first_attempt->sequence_number,
          "retry preserves the complete EventKey");
    check(runtime.acknowledge(*retained_key, gs::AckClass::Durable) && runtime.persisted() == 0,
          "Durable application ACK retires the intended retained event");

    gs::node::NodeRuntime next_boot("ack-node", 43);
    const auto next_boot_key = next_boot.record(gs::EventKind::Motion, "room1", 0, 0);
    check(next_boot_key && next_boot_key->sequence == retained_key->sequence &&
          next_boot_key->session_id != retained_key->session_id,
          "different boot sessions distinguish identical sequence numbers");

    gs::hub::HubRuntime hub(4, 8);
    hub.authorize_node("ack-node", 43, false);
    check(!hub.radio_message_callback(*first_attempt, 0),
          "HubRuntime rejects an unauthorized stale session");

    FakeSessionStore session_store;
    const auto first_session = wire::next_boot_session(session_store);
    const auto second_session = wire::next_boot_session(session_store);
    check(first_session == 1 && second_session == 2 && session_store.persisted == 2,
          "persistent boot-session policy advances across boots");
    session_store.save_ok = false;
    check(!wire::next_boot_session(session_store),
          "boot-session policy fails closed when durable commit fails");
}

void test_activity_episode_and_compaction() {
    using gs::EventKind;
    gs::node::ActivityEpisode boundary;
    boundary.note_first("bedroom", 0, false);
    check(!boundary.needs_first("bedroom", 29999, false), "repeat just before quiet closure");
    boundary.note_repeat(29999);
    check(boundary.next_deadline_ms() == 59999, "online repeat extends quiet deadline");
    check(boundary.needs_first("bedroom", 59999, false), "motion at exact quiet deadline starts a new episode");
    check(boundary.pending() && boundary.pending()->aggregate.additional_count == 1 &&
          boundary.pending()->aggregate.first_ms == 29999 &&
          boundary.pending()->aggregate.last_ms == 29999,
          "quiet closure preserves the exact repeat count and timestamps");
    boundary.summary_committed();
    boundary.note_first("bedroom", 60000, false);
    for (int t = 65000; t < 180000; t += 5000) {
        check(!boundary.needs_first("bedroom", t, false), "continuous motion stays in the episode before cap");
        boundary.note_repeat(t);
    }
    check(boundary.next_deadline_ms() == 180000 &&
          boundary.needs_first("bedroom", 180000, false) && boundary.pending(),
          "continuous motion closes at the exact 120-second cap");
    boundary.summary_committed();
    boundary.note_first("bedroom", 180000, true);
    boundary.note_repeat(181000);
    boundary.poll(1980999, true);
    check(!boundary.pending(), "offline aggregation stays open before 30-minute quiet boundary");
    boundary.poll(1981000, true);
    check(boundary.pending() && boundary.pending()->aggregate.additional_count == 1,
          "offline aggregation closes at the unchanged 30-minute quiet boundary");

    gs::node::ActivityEpisode episode;
    gs::node::NodeRuntime node("episode-node", 7);
    check(episode.needs_first("bathroom", 1000, false), "first PIR observation is immediately admissible");
    const auto first = node.record(EventKind::Motion, "bathroom", 1000, 0);
    check(first.has_value() && node.pending() == 1 && node.persisted() == 1,
          "first motion has its own retained identity before aggregation");
    episode.note_first("bathroom", 1000, false);
    for (int index = 0; index < 100; ++index) {
        check(!episode.needs_first("bathroom", 1100 + index * 100, false),
              "compatible motion remains in active episode");
        episode.note_repeat(1100 + index * 100);
    }
    check(episode.coalesced() == 100 && node.pending() == 1 && node.persisted() == 1,
          "100 repeats use no additional retained/radio events or persistence commits");
    const auto before = node.recovery_snapshot();
    check(before.retained.size() == 1 && before.retained[0].key.str() == first->str() &&
          !before.retained[0].motion_aggregate,
          "transmitted first-event payload and identity stay immutable");
    episode.poll(11000 + gs::node::ActivityEpisode::quiet_ms - 1, false);
    check(!episode.pending(), "quiet boundary is not early");
    episode.poll(11000 + gs::node::ActivityEpisode::quiet_ms, false);
    check(episode.pending() && episode.pending()->aggregate.additional_count == 100,
          "exact quiet boundary closes episode with typed count");
    const auto summary = *episode.pending();
    const auto summary_key = node.record(EventKind::MotionSummary, summary.room,
        summary.aggregate.last_ms, 0, 0, 0, false, gs::SensorType::Pir, 0,
        summary.aggregate);
    check(summary_key && summary_key->str() != first->str() && node.pending() == 2,
          "summary has independent durable EventKey and ACK lifecycle");
    episode.summary_committed();
    const auto summary_wire = gs::transport::encode_node_message(
        gs::node_message_from_event(node.recovery_snapshot().retained.back()));
    check(summary_wire && summary_wire.frame.size + 28 <= 250,
          "typed summary fits protected ESP-NOW frame");
    const auto decoded = gs::transport::decode_node_message(
        summary_wire.frame.bytes.data(), summary_wire.frame.size);
    check(decoded && decoded.value->motion_aggregate &&
          decoded.value->motion_aggregate->additional_count == 100 &&
          decoded.value->event_type == EventKind::MotionSummary,
          "typed summary round trips without becoming a second motion incident");
    check(!gs::is_activity(EventKind::MotionSummary),
          "summary does not create another routine activity trigger");
    check(gs::is_passive_sensor_event(EventKind::MotionSummary),
          "summary still obeys the Hub privacy admission boundary");
    gs::hub::HubRuntime private_hub(4, 8);
    private_hub.authorize_node("episode-node", 7, true);
    gs::RoutineConfig private_window;
    private_window.window_id = "private-window";
    private_hub.start_window(private_window, gs::HomeMode::Privacy);
    const bool private_admitted = private_hub.radio_callback(
        gs::domain_event_from_node_message(*decoded.value, 60));
    const auto private_result = private_hub.run_state_once();
    check(private_admitted && private_result &&
          private_result->ack == gs::AckClass::DiscardedPolicy &&
          private_hub.journal().size() == 0,
          "privacy mode discards summary instead of exposing passive PIR detail");
    check(node.acknowledge(*summary_key, gs::AckClass::Durable) &&
          node.acknowledge(*first, gs::AckClass::Durable) && node.pending() == 0,
          "independent ACKs drain both immutable events");

    gs::node::ActivityEpisode offline;
    gs::node::NodeRuntime stranded("offline-node", 9);
    check(offline.needs_first("bathroom", 0, true), "offline first is immediate");
    const auto durable = stranded.record(EventKind::Motion, "bathroom", 0, 0);
    check(durable.has_value(), "offline first motion retained");
    offline.note_first("bathroom", 0, true);
    for (int index = 1; index <= 1000; ++index) {
        check(!offline.needs_first("bathroom", index * 1000, true),
              "prolonged outage stays in one bounded rolling episode");
        offline.note_repeat(index * 1000);
    }
    check(stranded.pending() == 1 && stranded.persisted() == 1,
          "1000 offline observations leave one durable first event");
    const auto priority = stranded.record(EventKind::DoorOpen, "front door", 1001000, 0);
    check(priority && stranded.pending() == 2,
          "critical distinct event is never compacted or denied by motion burst");
    gs::node::NodeRuntime reserved("reserve-node", 4, 8, 8);
    for (int index = 0; index < 6; ++index)
        check(reserved.record(EventKind::Motion, "bathroom", index, 0).has_value(),
              "ordinary motion admission reaches reserve boundary");
    check(!reserved.record(EventKind::MotionSummary, "bathroom", 7, 0,
             0, 0, false, gs::SensorType::Pir, 0,
             gs::DomainEvent::MotionAggregate{1, 6, 7}),
          "motion summary cannot consume critical-event reserve");
    check(reserved.record(EventKind::DoorOpen, "front door", 8, 0).has_value(),
          "door remains admissible after summary hits ordinary reserve");
    const auto snapshot = stranded.recovery_snapshot();
    gs::node::NodeRuntime restarted("offline-node", 10);
    check(restarted.restore_recovery(snapshot, 1002000) && restarted.pending() == 2,
          "restart preserves durable first and priority event without fabricated count");
    offline.poll(1002000, false);
    check(offline.pending() && offline.pending()->aggregate.additional_count == 1000,
          "recovery closes rolling outage aggregate");
    const auto recovered_aggregate = *offline.pending();
    const auto recovered_summary = restarted.record(EventKind::MotionSummary,
        recovered_aggregate.room, recovered_aggregate.aggregate.last_ms, 0,
        0, 0, false, gs::SensorType::Pir, 0,
        recovered_aggregate.aggregate);
    check(recovered_summary && restarted.persisted() == 3 &&
          recovered_summary->session_id == 10,
          "post-outage summary gets a fresh identity while restored events keep theirs");
    offline.summary_committed();
    check(restarted.acknowledge(*durable, gs::AckClass::Durable) &&
          restarted.acknowledge(*priority, gs::AckClass::Durable) &&
          restarted.acknowledge(*recovered_summary, gs::AckClass::Durable) &&
          restarted.pending() == 0 && restarted.persisted() == 0,
          "recovery ACKs retire distinct first, priority and summary identities");
    gs::node::ActivityEpisode separated_outage;
    separated_outage.note_first("bathroom", 0, true);
    check(separated_outage.needs_first("bathroom",
          gs::node::ActivityEpisode::offline_idle_ms, true),
          "new activity after a long offline quiet period needs a fresh durable first");
    gs::node::ActivityEpisode different;
    different.note_first("bedroom", 0, false);
    different.note_repeat(100);
    check(different.needs_first("kitchen", 200, false),
          "room change cannot merge incompatible activity");
    check(different.pending() && different.pending()->room == "bedroom",
          "prior-room summary retains correct attribution");
    check(episode.needs_first("bathroom", 1000000, false),
          "activity after expiry starts a new first event");
    gs::node::ActivityEpisode continuous;
    continuous.note_first("bathroom", 0, false);
    for (gs::Milliseconds at = 20000; at < gs::node::ActivityEpisode::max_ms;
         at += 20000) {
        check(!continuous.needs_first("bathroom", at, false),
              "continuous motion stays within maximum episode interval");
        continuous.note_repeat(at);
    }
    check(continuous.needs_first("bathroom", gs::node::ActivityEpisode::max_ms,
                                 false) && continuous.pending(),
          "120-second maximum closes a continuously active episode");

    gs::activity::ActivityCapabilities capabilities;
    capabilities.source_id = "portable-node-a";
    capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
    capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
    capabilities.timestamp_semantics =
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    capabilities.timestamp_resolution_ms = 1;
    capabilities.coverage = gs::activity::CoverageCapability::Unavailable;
    capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
    gs::activity::ActivityConfiguration portable_config;
    gs::activity::ActivityEpisode portable;
    check(capabilities.structurally_valid() && portable_config.valid() &&
          portable.initialize(capabilities, portable_config),
          "portable episode binds one valid source and the unchanged baseline policy");
    check(!portable.initialize(capabilities, portable_config) &&
          !capabilities.expected_report_interval_ms && !capabilities.freshness_limit_ms &&
          !capabilities.offline_retention_ms,
          "capabilities stay immutable and unqualified reporting, freshness, and retention stay unknown");
    gs::activity::ActivityObservation observation{
        "portable-node-a", "bedroom", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 1000, 1000,
        std::nullopt, gs::CoverageState::Unknown};
    check(portable.observe(observation, false) ==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          portable.next_deadline_ms() < 0,
          "normalized first observation waits for independent durable admission");
    gs::node::NodeRuntime portable_node("portable-node-a", 21);
    const auto portable_first = portable_node.record(EventKind::Motion, "bedroom", 1000, 0);
    auto altered_first = observation;
    altered_first.room = "bathroom";
    check(portable_first && !portable.confirm_first_after_durable_admission(altered_first, false) &&
          portable.confirm_first_after_durable_admission(observation, false),
          "episode start confirms only the exact observation after NodeRuntime admission");
    observation.occurred_ms = observation.received_ms = 1300;
    check(portable.observe(observation, false) ==
              gs::activity::ObservationDisposition::RepeatAggregated &&
          portable.coalesced() == 1 && portable.next_deadline_ms() == 31300,
          "normalized repeat follows the unchanged quiet timing");
    const auto episode_checkpoint = portable.checkpoint();
    gs::activity::ActivityEpisode restarted_episode;
    check(restarted_episode.initialize(capabilities, portable_config) &&
          restarted_episode.restore_after_restart(episode_checkpoint) &&
          restarted_episode.pending() &&
          restarted_episode.pending()->aggregate.additional_count == 1 &&
          restarted_episode.pending()->aggregate.first_ms == 1300 &&
          restarted_episode.pending()->aggregate.last_ms == 1300 &&
          restarted_episode.observe({"portable-node-a", "bedroom",
              gs::activity::ObservationKind::QualifiedMotion,
              gs::activity::ObservationMode::QualifiedRaw, 40, 40,
              std::nullopt, gs::CoverageState::Unknown}, false) ==
              gs::activity::ObservationDisposition::RequiresStandaloneAdmission,
          "restart preserves confirmed repeat count and original relative interval without restoring an active timer");
    auto malformed_episode_checkpoint = episode_checkpoint;
    malformed_episode_checkpoint.started_ms = -2;
    gs::activity::ActivityEpisode malformed_restart;
    check(malformed_restart.initialize(capabilities, portable_config) &&
          !malformed_restart.restore_after_restart(malformed_episode_checkpoint),
          "restart rejects non-sentinel negative monotonic checkpoint values");
    const auto coalesced_before_reject = portable.coalesced();
    auto delayed = observation;
    delayed.occurred_ms = 1400;
    delayed.received_ms = 1450;
    check(portable.observe(delayed, false) ==
              gs::activity::ObservationDisposition::RejectedDelayedObservation &&
          portable.coalesced() == coalesced_before_reject,
          "unsupported delayed activity is refused by the core without loss of the caller event");
    auto wrong_source = observation;
    wrong_source.source_id = "portable-node-b";
    check(portable.observe(wrong_source, false) ==
              gs::activity::ObservationDisposition::RejectedSourceMismatch &&
          portable.coalesced() == coalesced_before_reject,
          "source mismatch cannot mutate a bound episode");
    auto wrong_kind = observation;
    wrong_kind.kind = gs::activity::ObservationKind::ImportantIndependentEvent;
    check(portable.observe(wrong_kind, false) ==
              gs::activity::ObservationDisposition::RejectedObservationKind,
          "important independent outcomes stay outside ordinary motion processing");
    auto false_coverage = observation;
    false_coverage.coverage = gs::CoverageState::Covered;
    check(portable.observe(false_coverage, false) ==
              gs::activity::ObservationDisposition::RejectedCoverageClaim,
          "unavailable coverage capability cannot claim complete observation coverage");
    auto explicitly_covered_capabilities = capabilities;
    explicitly_covered_capabilities.source_id = "portable-node-c";
    explicitly_covered_capabilities.coverage =
        gs::activity::CoverageCapability::ExplicitState;
    gs::activity::ActivityEpisode incomplete_coverage_source;
    auto incomplete_coverage_observation = observation;
    incomplete_coverage_observation.source_id = "portable-node-c";
    incomplete_coverage_observation.coverage = gs::CoverageState::Fault;
    check(incomplete_coverage_source.initialize(explicitly_covered_capabilities) &&
          incomplete_coverage_source.observe(incomplete_coverage_observation, false) ==
              gs::activity::ObservationDisposition::FirstEventRequired,
          "positive activity with an explicit incomplete-coverage state remains processable");
    auto preprocessed = observation;
    preprocessed.mode = gs::activity::ObservationMode::PreprocessedActivity;
    check(portable.observe(preprocessed, false) ==
              gs::activity::ObservationDisposition::RejectedInputMode,
          "preprocessed inputs cannot be aggregated again by the raw-motion core");
    auto invalid_time = observation;
    invalid_time.occurred_ms = -1;
    check(portable.observe(invalid_time, false) ==
              gs::activity::ObservationDisposition::RejectedTimestamp,
          "invalid monotonic time cannot enter the episode");
    auto out_of_order = observation;
    out_of_order.occurred_ms = out_of_order.received_ms = 1200;
    check(portable.observe(out_of_order, false) ==
              gs::activity::ObservationDisposition::RejectedOutOfOrder &&
          portable.coalesced() == coalesced_before_reject,
          "out-of-order input is preserved outside the current episode aggregate");
    gs::activity::ActivityCapabilities other_capabilities = capabilities;
    other_capabilities.source_id = "portable-node-b";
    gs::activity::ActivityEpisode other_source;
    check(other_source.initialize(other_capabilities) &&
          other_source.observe({"portable-node-b", "hall",
              gs::activity::ObservationKind::QualifiedMotion,
              gs::activity::ObservationMode::QualifiedRaw, 500, 500,
              std::nullopt, gs::CoverageState::Unknown}, false) ==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          portable.coalesced() == coalesced_before_reject,
          "separate source instances do not share activity state");
    auto unsupported_config = portable_config;
    unsupported_config.connected_max_ms = 180000;
    gs::activity::ActivityEpisode invalid_profile;
    check(!invalid_profile.initialize(capabilities, unsupported_config),
          "unqualified timing configuration is rejected without changing the C3 baseline");
    auto unqualified_delivery = capabilities;
    unqualified_delivery.delivery = gs::activity::DeliverySemantics::Unknown;
    gs::activity::ActivityEpisode delivery_profile;
    check(!delivery_profile.initialize(unqualified_delivery),
          "activity processing requires the existing durable-before-send owner contract");
    auto malformed_capabilities = capabilities;
    malformed_capabilities.freshness_limit_ms = 0;
    check(!malformed_capabilities.structurally_valid(),
          "invalid freshness bounds are rejected rather than treated as qualified");
    malformed_capabilities = capabilities;
    malformed_capabilities.sensor_semantics =
        static_cast<gs::activity::SensorSemantics>(255);
    check(!malformed_capabilities.structurally_valid(),
          "unknown sensor capability values fail closed");
    auto preprocessed_capabilities = capabilities;
    preprocessed_capabilities.input_mode =
        gs::activity::ObservationMode::PreprocessedActivity;
    gs::activity::ActivityEpisode unsupported_input_profile;
    check(!unsupported_input_profile.initialize(preprocessed_capabilities),
          "current episode implementation refuses an unqualified preprocessed profile");
}

void test_activity_ap_a_rate_baseline() {
    constexpr std::uint64_t kDayMs = 24ULL * 60ULL * 60ULL * 1000ULL;
    constexpr std::size_t kNodes = 6;
    struct Metric {
        std::uint64_t inputs{0};
        std::uint64_t first_records{0};
        std::uint64_t summary_records{0};
        std::uint64_t encoded_tx_bytes{0};
        std::uint64_t frames{0};
        std::uint64_t coalesced{0};
        std::size_t peak_retained_per_node{0};
    };

    const auto run = [](std::uint32_t observations_per_node_day) {
        Metric total;
        for (std::size_t source_index = 0; source_index < kNodes; ++source_index) {
            const std::string source = "ap-a-node-" + std::to_string(source_index);
            gs::activity::ActivityCapabilities capabilities;
            capabilities.source_id = source;
            capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
            capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
            capabilities.timestamp_semantics =
                gs::activity::TimestampSemantics::MonotonicMilliseconds;
            capabilities.timestamp_resolution_ms = 1;
            capabilities.coverage = gs::activity::CoverageCapability::Unavailable;
            capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
            gs::activity::ActivityEpisode episode;
            check(episode.initialize(capabilities), "AP-A baseline binds a qualified source");
            gs::node::NodeRuntime node(source, 100 + source_index, 32, 32);

            const auto transmit_and_ack = [&](const gs::EventKey& key,
                                              gs::Milliseconds at) {
                const auto message = node.next_message(at);
                check(message && message->node_id == key.source_id &&
                      message->session_id == key.session_id &&
                      message->sequence_number == key.sequence,
                      "AP-A baseline transmits the exact admitted EventKey");
                const auto encoded = gs::transport::encode_node_message(*message);
                check(static_cast<bool>(encoded),
                      "AP-A baseline message encodes through the maintained codec");
                total.encoded_tx_bytes += encoded.frame.size;
                ++total.frames;
                node.transport_result(key, true, at);
                check(node.acknowledge(key, gs::AckClass::Durable),
                      "AP-A ideal connected fixture applies the exact durable ACK");
            };
            gs::Milliseconds last_at = 0;
            for (std::uint32_t index = 0;
                 index < observations_per_node_day; ++index) {
                const auto at = static_cast<gs::Milliseconds>(
                    (static_cast<std::uint64_t>(index) * kDayMs) /
                    observations_per_node_day);
                last_at = at;
                const gs::activity::ActivityObservation observation{
                    source, "living-room", gs::activity::ObservationKind::QualifiedMotion,
                    gs::activity::ObservationMode::QualifiedRaw, at, at,
                    std::nullopt, gs::CoverageState::Unknown};
                const auto disposition = episode.observe(observation, false);
                ++total.inputs;
                std::vector<gs::EventKey> new_keys;
                if (disposition == gs::activity::ObservationDisposition::FirstEventRequired) {
                    const auto key = node.record(gs::EventKind::Motion, "living-room", at,
                                                 0, 0, 0, false, gs::SensorType::Pir);
                    check(key.has_value(), "AP-A first activity is independently admitted");
                    if (node.persisted() > total.peak_retained_per_node)
                        total.peak_retained_per_node = node.persisted();
                    check(episode.confirm_first_after_durable_admission(observation, false),
                          "AP-A episode confirms only after first-event admission");
                    ++total.first_records;
                    new_keys.push_back(*key);
                } else {
                    check(disposition ==
                              gs::activity::ObservationDisposition::RepeatAggregated,
                          "AP-A qualified trace is either a first or an aggregated repeat");
                    ++total.coalesced;
                }
                if (episode.pending()) {
                    const auto summary = *episode.pending();
                    const auto key = node.record(gs::EventKind::MotionSummary, summary.room,
                        summary.aggregate.last_ms, 0, 0, 0, false, gs::SensorType::Pir,
                        0, summary.aggregate);
                    check(key.has_value(), "AP-A closed episode summary is independently admitted");
                    if (node.persisted() > total.peak_retained_per_node)
                        total.peak_retained_per_node = node.persisted();
                    episode.summary_committed();
                    ++total.summary_records;
                    new_keys.push_back(*key);
                }
                for (const auto& key : new_keys) transmit_and_ack(key, at);
            }
            episode.poll(last_at + gs::activity::ActivityEpisode::quiet_ms, false);
            if (episode.pending()) {
                const auto summary = *episode.pending();
                const auto key = node.record(gs::EventKind::MotionSummary, summary.room,
                    summary.aggregate.last_ms, 0, 0, 0, false, gs::SensorType::Pir,
                    0, summary.aggregate);
                check(key.has_value(), "AP-A final closed summary remains independently admitted");
                if (node.persisted() > total.peak_retained_per_node)
                    total.peak_retained_per_node = node.persisted();
                episode.summary_committed();
                ++total.summary_records;
                transmit_and_ack(*key, last_at + gs::activity::ActivityEpisode::quiet_ms);
            }
            check(node.persisted() == 0 && node.pending() == 0,
                  "AP-A immediate-drain fixture leaves no retained or pending event");
        }
        check(total.inputs == static_cast<std::uint64_t>(observations_per_node_day) * kNodes &&
              total.frames == total.first_records + total.summary_records,
              "AP-A population reconciles inputs and independently transmitted outputs");
        std::cout << "AP_A_RATE nodes=" << kNodes
                  << " observations_per_node_day=" << observations_per_node_day
                  << " inputs=" << total.inputs
                  << " first_records=" << total.first_records
                  << " summary_records=" << total.summary_records
                  << " coalesced_repeats=" << total.coalesced
                  << " ideal_connected_tx_frames=" << total.frames
                  << " encoded_data_plane_bytes=" << total.encoded_tx_bytes
                  << " peak_retained_per_node=" << total.peak_retained_per_node
                  << " profile=uniform_24h_all_messages_immediate_MAC_success_and_durable_ACK"
                  << " physical_RF_and_flash_bytes=NOT_MEASURED\n";
        return total;
    };

    const auto sparse = run(100);
    const auto moderate = run(2000);
    const auto dense = run(10000);
    check(sparse.summary_records == 0 && sparse.first_records == sparse.inputs,
          "AP-A sparse trace preserves independent events beyond the quiet window");
    check(moderate.summary_records == 0 && moderate.first_records == moderate.inputs,
          "AP-A 2,000/day trace remains separated by the quiet window");
    check(dense.summary_records > 0 && dense.first_records < dense.inputs &&
          dense.first_records + dense.summary_records < dense.inputs,
          "AP-A 10,000/day trace uses bounded episode summaries");
}

void test_activity_ap_d_portable_trace_and_routing() {
    struct TraceResult {
        gs::activity::ObservationDisposition first{};
        gs::activity::ObservationDisposition repeat{};
        gs::Milliseconds deadline{-1};
        std::uint32_t summary_count{0};
        gs::Milliseconds summary_first{-1};
        gs::Milliseconds summary_last{-1};
        std::vector<std::string> recovered_keys;
    };
    const auto run_trace = []() {
        gs::activity::ActivityCapabilities capabilities;
        capabilities.source_id = "ap-d-source";
        capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
        capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
        capabilities.timestamp_semantics =
            gs::activity::TimestampSemantics::MonotonicMilliseconds;
        capabilities.timestamp_resolution_ms = 1;
        capabilities.coverage = gs::activity::CoverageCapability::Unavailable;
        capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
        const gs::activity::ActivityConfiguration configuration{};
        gs::activity::ActivityEpisode episode;
        check(episode.initialize(capabilities, configuration),
              "AP-D trace initializes the shared qualified raw profile");
        gs::node::NodeRuntime node(capabilities.source_id, 31);

        gs::activity::ActivityObservation observation{
            capabilities.source_id, "bedroom",
            gs::activity::ObservationKind::QualifiedMotion,
            gs::activity::ObservationMode::QualifiedRaw, 1000, 1000,
            std::nullopt, gs::CoverageState::Unknown};
        const auto first = episode.observe(observation, false);
        check(first == gs::activity::ObservationDisposition::FirstEventRequired,
              "AP-D first observation requests an independent durable event");
        const auto first_key = node.record(gs::EventKind::Motion, "bedroom", 1000, 0,
                                           0, 0, false, gs::SensorType::Pir);
        check(first_key && episode.confirm_first_after_durable_admission(observation, false),
              "AP-D first output confirms after exact NodeRuntime admission");

        observation.occurred_ms = observation.received_ms = 5000;
        const auto repeat = episode.observe(observation, false);
        observation.occurred_ms = observation.received_ms = 10000;
        check(episode.observe(observation, false) ==
                  gs::activity::ObservationDisposition::RepeatAggregated,
              "AP-D same-source trace aggregates its second repeat");
        const auto deadline = episode.next_deadline_ms();
        episode.poll(deadline, false);
        const auto pending = episode.pending();
        check(pending && pending->room == "bedroom" &&
              pending->aggregate.additional_count == 2 &&
              pending->aggregate.first_ms == 5000 && pending->aggregate.last_ms == 10000,
              "AP-D exact summary preserves count, room and qualified timestamps");
        const auto summary_key = node.record(gs::EventKind::MotionSummary, pending->room,
            pending->aggregate.last_ms, 0, 0, 0, false, gs::SensorType::Pir, 0,
            pending->aggregate);
        check(summary_key.has_value(),
              "AP-D summary remains a separate NodeRuntime obligation");
        episode.summary_committed();

        const auto accepted = node.recovery_snapshot();
        gs::node::NodeRuntime restarted(capabilities.source_id, 32);
        check(restarted.restore_recovery(accepted, deadline + 1) &&
              restarted.pending() == 2 && restarted.persisted() == 2,
              "AP-D recovery restores both accepted event obligations");
        TraceResult result;
        result.first = first;
        result.repeat = repeat;
        result.deadline = deadline;
        result.summary_count = pending->aggregate.additional_count;
        result.summary_first = pending->aggregate.first_ms;
        result.summary_last = pending->aggregate.last_ms;
        for (const auto& retained : restarted.recovery_snapshot().retained)
            result.recovered_keys.push_back(retained.key.str());
        return result;
    };

    const auto trace = run_trace();
    const auto replay = run_trace();
    check(trace.first == gs::activity::ObservationDisposition::FirstEventRequired &&
          trace.repeat == gs::activity::ObservationDisposition::RepeatAggregated &&
          trace.deadline == 40000 && trace.summary_count == 2 &&
          trace.summary_first == 5000 && trace.summary_last == 10000,
          "AP-D native trace matches the fixed first/repeat/summary oracle");
    check(trace.first == replay.first && trace.repeat == replay.repeat &&
          trace.deadline == replay.deadline &&
          trace.summary_count == replay.summary_count &&
          trace.summary_first == replay.summary_first &&
          trace.summary_last == replay.summary_last &&
          trace.recovered_keys == replay.recovered_keys,
          "AP-D repeated identical portable trace produces exact outputs and recovery keys");

    gs::activity::ActivityCapabilities a_capabilities;
    a_capabilities.source_id = "ap-d-door-a";
    a_capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
    a_capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
    a_capabilities.timestamp_semantics =
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    a_capabilities.timestamp_resolution_ms = 1;
    a_capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
    auto b_capabilities = a_capabilities;
    b_capabilities.source_id = "ap-d-door-b";
    gs::activity::ActivityEpisode a_episode;
    gs::activity::ActivityEpisode b_episode;
    gs::node::NodeRuntime a_node(a_capabilities.source_id, 41);
    gs::node::NodeRuntime b_node(b_capabilities.source_id, 42);
    check(a_episode.initialize(a_capabilities) && b_episode.initialize(b_capabilities),
          "AP-D creates two bounded independent source instances");
    const gs::activity::ActivityObservation a_first{
        a_capabilities.source_id, "hall-a", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 1000, 1000,
        std::nullopt, gs::CoverageState::Unknown};
    const gs::activity::ActivityObservation b_first{
        b_capabilities.source_id, "hall-b", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 2000, 2000,
        std::nullopt, gs::CoverageState::Unknown};
    check(a_episode.observe(a_first, false) ==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          a_node.record(gs::EventKind::Motion, "hall-a", 1000, 0) &&
          a_episode.confirm_first_after_durable_admission(a_first, false) &&
          b_episode.observe(b_first, false) ==
              gs::activity::ObservationDisposition::FirstEventRequired &&
          b_node.record(gs::EventKind::Motion, "hall-b", 2000, 0) &&
          b_episode.confirm_first_after_durable_admission(b_first, false),
          "AP-D interleaved sources independently admit and confirm their first events");
    check(a_episode.observe({a_capabilities.source_id, "hall-a",
              gs::activity::ObservationKind::QualifiedMotion,
              gs::activity::ObservationMode::QualifiedRaw, 5000, 5000,
              std::nullopt, gs::CoverageState::Unknown}, false) ==
              gs::activity::ObservationDisposition::RepeatAggregated &&
          b_episode.observe({b_capabilities.source_id, "hall-b",
              gs::activity::ObservationKind::QualifiedMotion,
              gs::activity::ObservationMode::QualifiedRaw, 8000, 8000,
              std::nullopt, gs::CoverageState::Unknown}, false) ==
              gs::activity::ObservationDisposition::RepeatAggregated,
          "AP-D interleaved source repeats remain isolated");
    a_episode.poll(35000, false);
    check(a_episode.pending() && a_episode.pending()->room == "hall-a" &&
          a_episode.pending()->aggregate.last_ms == 5000 && !b_episode.pending(),
          "AP-D closing one source leaves the other active source untouched");
    b_episode.poll(38000, false);
    check(b_episode.pending() && b_episode.pending()->room == "hall-b" &&
          b_episode.pending()->aggregate.last_ms == 8000,
          "AP-D independent source closes at its own deadline");

    gs::activity::ActivityEpisode raw_processor;
    auto raw_capabilities = a_capabilities;
    raw_capabilities.source_id = "ap-d-mixed-source";
    gs::node::NodeRuntime mixed_node(raw_capabilities.source_id, 51);
    check(raw_processor.initialize(raw_capabilities),
          "AP-D mixed route creates one raw processor for its source");
    const gs::activity::ActivityObservation processed{
        raw_capabilities.source_id, "lounge", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::PreprocessedActivity, 9000, 9000,
        std::nullopt, gs::CoverageState::Unknown};
    const auto rejected = raw_processor.observe(processed, false);
    const auto aggregate = gs::DomainEvent::MotionAggregate{3, 4000, 9000};
    const auto preprocessed_key = mixed_node.record(gs::EventKind::MotionSummary,
        "lounge", 9000, 0, 0, 0, false, gs::SensorType::Pir, 0, aggregate);
    const auto mixed_snapshot = mixed_node.recovery_snapshot();
    gs::node::NodeRuntime mixed_restart(raw_capabilities.source_id, 52);
    check(rejected == gs::activity::ObservationDisposition::RejectedInputMode &&
          preprocessed_key && mixed_snapshot.retained.size() == 1 &&
          mixed_snapshot.retained.front().key.str() == preprocessed_key->str() &&
          mixed_snapshot.retained.front().motion_aggregate &&
          mixed_snapshot.retained.front().motion_aggregate->additional_count == 3 &&
          mixed_snapshot.retained.front().motion_aggregate->first_ms == 4000 &&
          mixed_snapshot.retained.front().motion_aggregate->last_ms == 9000 &&
          !gs::is_activity(gs::EventKind::MotionSummary) &&
          mixed_restart.restore_recovery(mixed_snapshot, 10000) &&
          mixed_restart.pending() == 1,
          "AP-D preprocessed activity bypasses raw aggregation and recovers as one passive obligation");
    gs::hub::HubRuntime mixed_hub(4, 8);
    mixed_hub.authorize_node(raw_capabilities.source_id, 51, true);
    const auto processed_message =
        gs::node_message_from_event(mixed_snapshot.retained.front());
    const bool hub_queued = mixed_hub.authenticated_radio_message_callback(
        processed_message, raw_capabilities.source_id, "physical-ap-d", 51, 0, 10001);
    const auto hub_result = mixed_hub.run_state_once();
    check(hub_queued && hub_result && hub_result->ack == gs::AckClass::Durable &&
          hub_result->rule_signals.empty() && !mixed_hub.routine_state().activity_seen,
          "AP-D Hub accepts processed summary without a second routine activity effect");
}

void test_security_seams() {
    gs::security::CredentialRegistry registry;
    check(registry.install({"node-1", "nvs:key:1", 1}), "credential reference installs");
    check(!registry.install({"node-1", "nvs:key:old", 1}), "credential rollback rejected");
    check(registry.revoke("node-1"), "credential can be revoked");

    AcceptingVerifier verifier;
    gs::security::UpdatePolicy updates(verifier);
    const gs::security::UpdateManifest manifest{"esp32-c3", 2, std::string(64, 'a'), "test-signature"};
    check(updates.validate(manifest, "esp32-c3", 1).accepted, "valid signed manifest policy accepts");
    check(!updates.validate(manifest, "esp32-s3", 1).accepted, "wrong board manifest rejected");
    check(!updates.validate(manifest, "esp32-c3", 2).accepted, "firmware rollback rejected");
}

void test_logging_policy() {
    CountingSink sink;
    gs::log::set_sink(&sink);
    GS_ERROR(gs::log::Category::Test, "T01", "forced.error", "test_only");
    GS_TRACE(gs::log::Category::Test, "T01", "forced.trace", "test_only");
    check(sink.errors == 1, "ERROR logging is always compiled");
#if GS_ENABLE_TRACE
    check(sink.traces == 1, "TRACE logging is enabled in development build");
#else
    check(sink.traces == 0, "TRACE logging compiles out in production build");
#endif
}

void test_feature_flag_defaults() {
    check(gs::FeatureFlags::enabled(gs::Feature::MorningRoutine) == (GS_FEATURE_MORNING_ROUTINE != 0), "morning flag maps to build");
    check(gs::FeatureFlags::enabled(gs::Feature::TemperatureContext) == (GS_FEATURE_TEMP_CONTEXT != 0), "P1 flag maps to build");
    check(std::string(gs::FeatureFlags::name(gs::Feature::CallFamily)) == "call_family", "flag names are stable");
}

void test_cloudsync_node_health_publication() {
    using namespace gs::hub;
    struct Authority final : CloudRuntimeAuthorityProvider {
        CloudAuthorityBinding binding{"home-1", "hub-1", 3};
        bool available{true};
        bool trusted_time{true};
        std::vector<CloudNodeEnrollment> nodes;
        bool current_binding(CloudAuthorityBinding& output) override {
            if (!available) return false;
            output = binding; return true;
        }
        bool original_event_owned(const gs::DomainEvent&,
                                  const CloudAuthorityBinding& requested) override {
            return available && requested == binding;
        }
        bool trusted_hub_time(gs::Milliseconds monotonic_ms,
                              TrustedHubTimeSnapshot& time) override {
            if (!available || !trusted_time) return false;
            time = {true, monotonic_ms,
                    static_cast<gs::EpochSeconds>(100000 + monotonic_ms / 1000), 7};
            return true;
        }
        bool active_nodes(const CloudAuthorityBinding& requested,
                          std::vector<CloudNodeEnrollment>& out) override {
            if (!available || !(requested == binding)) return false;
            out = nodes; return true;
        }
    } authority;
    struct Transport final : CloudBackendTransport {
        unsigned sent{0};
        bool fail_next{false};
        std::map<std::string, NodeHealthPublication> accepted;
        BackendCommitReply submit(const BackendCommitRequest&) override { return {}; }
        NodeHealthReply submit_node_health(const CloudAuthorityBinding& binding,
                                           const NodeHealthPublication& status) override {
            ++sent;
            if (fail_next) {
                fail_next = false;
                return {NodeHealthReplyStatus::TransientFailure};
            }
            if (binding.home_id == "home-1" && status.valid())
                accepted[status.physical_node_id] = status;
            return {NodeHealthReplyStatus::Accepted};
        }
    } transport;

    const std::vector<CloudNodeEnrollment> nodes{
        {"c3-configured", "configured-room", 1, 11, "configured", 300, 910},
        {"c3-legacy-60", "legacy-room-60", 2, 12, "legacy_60", 60, 190},
        {"c3-legacy-120", "legacy-room-120", 3, 13, "legacy_120", 120, 310},
    };
    authority.nodes = nodes;
    HubRuntime runtime;
    const std::uint64_t start_ms = 1000000;
    const std::uint32_t leases[] = {910, 190, 310};
    const CloudContactKind kinds[] = {CloudContactKind::NodeHealth,
        CloudContactKind::AuthenticatedEvent, CloudContactKind::NodeHealth};
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        runtime.authorize_node(nodes[i].logical_node_id, nodes[i].session_id, true);
        runtime.set_node_offline_timeout(nodes[i].logical_node_id, leases[i]);
        check(runtime.observe_authenticated_contact(nodes[i].logical_node_id,
              nodes[i].session_id, start_ms, 0, kinds[i]),
              "current authenticated Node contact enters cloud snapshot");
    }
    check(!runtime.observe_authenticated_contact("configured-room", 99,
          start_ms + 1, 0, CloudContactKind::NodeHealth),
          "wrong transport session cannot refresh cloud NodeHealth");
    check(runtime.cloud_contact_online("configured-room", start_ms + 910000) &&
          !runtime.cloud_contact_online("configured-room", start_ms + 910001),
          "configured Node lease expires strictly after 910 seconds without another packet");
    check(runtime.cloud_contact_online("legacy-room-60", start_ms + 190000) &&
          !runtime.cloud_contact_online("legacy-room-60", start_ms + 190001) &&
          runtime.cloud_contact_online("legacy-room-120", start_ms + 310000) &&
          !runtime.cloud_contact_online("legacy-room-120", start_ms + 310001),
          "trusted legacy Node leases expire strictly after 190 and 310 seconds");

    CloudRuntimeAuthoritySource source(authority);
    CloudSyncWorker worker(runtime.journal(), runtime, source, transport);
    check(worker.refresh_node_health_snapshot(start_ms),
          "HubRuntime contact snapshot is captured on its owner path");
    std::vector<NodeHealthPublication> captured;
    source.latest_node_health(authority.binding, captured);
    const auto sent = worker.run_node_health_once(true, start_ms);
    check(sent.node_health_submitted == 3 && sent.node_health_accepted == 3 &&
          transport.accepted.size() == 3,
          "bounded CloudSync publisher sends current contacts for configured and legacy profiles");
    check(transport.accepted.at("c3-configured").json_body("home-1").find(
              "\"offline_seconds\":910") != std::string::npos &&
          transport.accepted.at("c3-legacy-60").contact_kind ==
              NodeHealthContactKind::AuthenticatedEvent &&
          transport.accepted.at("c3-legacy-120").offline_seconds == 310,
          "publication keeps trusted profile and authenticated contact kind");

    const auto original = transport.accepted.at("c3-configured");
    check(original.valid() && !original.json_body("home-1").empty(),
          "published status is typed, profile-bound and JSON bounded");
    auto invalid_publication = original;
    invalid_publication.time_readiness = HubTimeReadiness::Untrusted;
    check(!invalid_publication.valid(), "untrusted Hub time cannot publish NodeHealth");
    invalid_publication = original;
    invalid_publication.offline_seconds = 909;
    check(!invalid_publication.valid(), "Hub cannot alter configured lease boundary");
    const auto expired_ms = start_ms + 911000;
    check(worker.refresh_node_health_snapshot(expired_ms),
          "silent Node expiry refreshes Hub snapshot without a new packet");
    const auto expired = worker.run_node_health_once(true, expired_ms);
    check(expired.node_health_accepted == 3 &&
          transport.accepted.at("c3-configured").hub_received_at == original.hub_received_at &&
          transport.accepted.at("c3-configured").hub_snapshot_at > original.hub_snapshot_at &&
          transport.accepted.at("c3-configured").source_revision > original.source_revision,
          "offline expiry publishes a newer bounded source revision while preserving last contact time");

    const auto before_outage = transport.sent;
    const auto offline = worker.run_node_health_once(false, expired_ms + 1);
    check(offline.state == CloudWorkerState::Offline && transport.sent == before_outage,
          "WAN outage suppresses publication without touching the local Node lease");
    transport.fail_next = true;
    check(worker.refresh_node_health_snapshot(expired_ms + 2000),
          "status snapshot remains available during a transient WAN response failure");
    const auto retry = worker.run_node_health_once(true, expired_ms + 2000);
    const auto retry_sent = transport.sent;
    const auto held = worker.run_node_health_once(true, expired_ms + 2500);
    check(retry.node_health_submitted == 3 && held.node_health_submitted == 0 &&
          transport.sent == retry_sent,
          "transient NodeHealth response uses bounded retry backoff while other current statuses complete");
    const auto recovered = worker.run_node_health_once(true, expired_ms + 4000);
    check(recovered.node_health_accepted > 0,
          "WAN recovery retries current state and resumes accepted publication");

    authority.binding.ownership_epoch++;
    const auto transferred = worker.run_node_health_once(true, expired_ms + 5000);
    check(transferred.state == CloudWorkerState::AuthorityChanged &&
          transferred.node_health_submitted == 0,
          "ownership epoch change permanently stops the pinned Hub worker");

    authority.binding = {"home-1", "hub-1", 3};
    authority.trusted_time = false;
    CloudRuntimeAuthoritySource untrusted_source(authority);
    CloudSyncWorker untrusted_worker(runtime.journal(), runtime,
                                     untrusted_source, transport);
    check(!untrusted_worker.refresh_node_health_snapshot(expired_ms + 6000) &&
          untrusted_worker.run_node_health_once(true, expired_ms + 6000).node_health_submitted == 0,
          "unavailable trusted time fails closed and publishes no healthy status");

    authority.trusted_time = true;
    authority.nodes[0].session_id++;
    CloudRuntimeAuthoritySource stale_source(authority);
    CloudSyncWorker stale_worker(runtime.journal(), runtime, stale_source, transport);
    check(stale_worker.refresh_node_health_snapshot(expired_ms + 7000),
          "current enrollment snapshot remains capturable with stale Node session");
    std::vector<NodeHealthPublication> stale;
    check(stale_source.latest_node_health(authority.binding, stale) && stale.size() == 2,
          "stale or replaced Node session is omitted from publication");

    authority.nodes = {nodes.front()};
    HubRuntime revoked_runtime;
    revoked_runtime.authorize_node(nodes.front().logical_node_id,
                                   nodes.front().session_id, true);
    revoked_runtime.set_node_offline_timeout(nodes.front().logical_node_id, 910);
    check(revoked_runtime.observe_authenticated_contact(nodes.front().logical_node_id,
          nodes.front().session_id, expired_ms + 8000, 0, CloudContactKind::NodeHealth),
          "revocation fixture starts with authenticated active contact");
    CloudRuntimeAuthoritySource revoked_source(authority);
    CloudSyncWorker revoked_worker(revoked_runtime.journal(), revoked_runtime,
                                   revoked_source, transport);
    const auto sent_before_revoke = transport.sent;
    check(revoked_worker.refresh_node_health_snapshot(expired_ms + 8000) &&
          revoked_worker.run_node_health_once(true, expired_ms + 8000).node_health_accepted == 1,
          "active Node contact is publishable before revocation");
    revoked_runtime.revoke_node(nodes.front().logical_node_id);
    check(revoked_worker.refresh_node_health_snapshot(expired_ms + 8001) &&
          revoked_worker.run_node_health_once(true, expired_ms + 8001).node_health_submitted == 0 &&
          transport.sent == sent_before_revoke + 1,
          "Node revocation clears the owner snapshot and stops further publication");

    authority.available = false;
    CloudRuntimeAuthoritySource unavailable_source(authority);
    CloudSyncWorker unavailable_worker(runtime.journal(), runtime,
                                       unavailable_source, transport);
    const auto sent_before_unavailable = transport.sent;
    check(!unavailable_worker.refresh_node_health_snapshot(expired_ms + 9000) &&
          unavailable_worker.run_node_health_once(true, expired_ms + 9000).node_health_submitted == 0 &&
          transport.sent == sent_before_unavailable,
          "unavailable Hub identity/ownership proof fails closed");
}

}  // namespace

int main(int argc, char** argv) {
    const char* configured = std::getenv("GS_LOG_FILE");
    gs::host::FileLogSink sink(configured ? configured : "logs/cpp_validation.txt", 65536, 2);
    gs::log::set_sink(&sink);
    try {
        if (argc > 2) {
            std::cerr << "usage: cpp_tests [all|activity-rules|activity-minimum-info]\n";
            return 2;
        }
        const std::string selected = argc == 2 ? argv[1] : "all";
        if (selected == "activity-minimum-info") {
            test_ap_e_minimum_information_comparison();
            std::cout << "cpp activity-minimum-info: " << checks << " checks passed\n";
            return 0;
        }
        if (selected == "activity-rules") {
            test_ap_e_activity_time_provenance();
            test_ap_e_summary_rule_equivalence();
            std::cout << "cpp activity-rules: " << checks << " checks passed\n";
            return 0;
        }
        if (selected != "all") {
            std::cerr << "unknown C++ test case: " << selected << "\n";
            return 2;
        }
        test_node_modules();
        test_hub_modules();
        test_bat_c5_health_and_lease();
        test_protocol_and_generic_rules();
        test_ap_e_activity_time_provenance();
        test_ap_e_summary_rule_equivalence();
        test_ap_e_minimum_information_comparison();
        test_authenticated_hub_event_log();
        test_node_offline_resilience();
        test_node_power_diagnostics();
        test_node_outage_profile();
        test_data_plane_codec_and_ack_policy();
        test_activity_episode_and_compaction();
        test_activity_ap_a_rate_baseline();
        test_activity_ap_d_portable_trace_and_routing();
        test_security_seams();
        test_logging_policy();
        test_feature_flag_defaults();
        test_cloudsync_node_health_publication();
        std::cout << "cpp: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "cpp test failure: " << error.what() << "\n";
        return 1;
    }
}
