// Reuse the established encrypted recovery / authenticated GS-150 simulation.
// Baseline and candidate both retain GS-150 sleep/retry behavior.
#define main gs150_validation_main
#include "gs150_offline_sleep_validation.cpp"
#undef main
#include "gs/node_health_config.hpp"

void health_matrix() {
    require(deployment::policy.valid() && deployment::policy.heartbeat_seconds==300 &&
            deployment::policy.offline_seconds==910,"JSON default startup policy");
    for (auto seconds : {60U,120U,300U,600U}) {
        auto policy=NodeHealthPolicy::configured(seconds);
        require(policy.valid() && policy.offline_seconds==3*seconds+10,"derived policy examples");
    }
    require(!NodeHealthPolicy::configured(0).valid() &&
            !NodeHealthPolicy::configured(3601).valid(),"typed boot validation");
    require(deployment::for_device("c3-146393c5d158")->offline_seconds==910 &&
            !deployment::for_device("unknown"),"trusted profile identity, unknown never inferred");
    NodeHealthCadence cadence(300000,300000);
    unsigned health_count=0;
    for(Milliseconds t=0;t<=1800000;t+=1000) if(cadence.due(t,false,false,false,false)) {
        ++health_count;cadence.observe_health_attempt(t);
    }
    require(health_count==6,"30 quiet minutes has six health opportunities");
    for(auto event_ms : {299999,300000,300001}) {
        NodeHealthCadence c(300000,300000);
        require(!c.due(event_ms,true,false,false,false),"event due wins over standalone health");
        // Failed TX/missing ACK never supplies authenticated contact.
        require(c.next_due_ms()==300000,"local failure/MAC success does not refresh contact");
        c.observe_authenticated_contact(event_ms+40);
        require(c.next_due_ms()==event_ms+40+300000,"valid application ACK restarts quiet interval");
    }
    NodeHealthCadence c(300000,300000);
    c.observe_authenticated_contact(780000);
    require(c.next_due_ms()==1080000,"10:13 contact produces 10:18 next opportunity");
    require(!c.due(1080000,false,true,false,false) && !c.due(1080000,false,false,true,false) &&
            !c.due(1080000,false,false,false,true),"pending retry/outage/maintenance priorities");
    c.observe_health_attempt(1080000);
    require(c.next_due_ms()==1380000,"failed health schedules bounded attempt without fake contact");

    hub::HubRuntime h;
    for (const auto& row : std::vector<std::pair<std::string,unsigned>>{{"old60",190},{"old120",310},{"new",910},{"custom",1810}}) {
        h.authorize_node(row.first,1,true);h.set_node_offline_timeout(row.first,row.second);
        require(h.observe_authenticated_contact(row.first,1,1000,1000),"authorized per-Node received contact");
        require(h.node_online(row.first,1000+row.second*1000ULL) &&
                !h.node_online(row.first,1001+row.second*1000ULL),"inclusive lease boundary and silent failure");
        require(!h.observe_authenticated_contact(row.first,2,2000),"old/wrong session rejected");
    }
    h.authorize_node("unknown",1,true);h.set_node_offline_timeout("unknown",std::nullopt);
    require(h.observe_authenticated_contact("unknown",1,1000) && !h.node_profile_known("unknown") &&
            !h.node_online("unknown",1000),"unlisted authenticated identity retains unknown profile");
    hub::CoverageTracker coverage;
    coverage.require_node("new");coverage.observe("new",1000);
    require(coverage.current(1000)==CoverageState::Unknown,
            "reachable Node contact alone does not claim sensor coverage");
    hub::SensorCoverageEvidence sensor;
    sensor.state=hub::SensorCoverageEvidenceState::Covered;
    sensor.reason=hub::SensorCoverageReason::QualifiedSensing;
    sensor.source_generation=1;sensor.report_sequence=1;
    sensor.confirmed_at=1000;sensor.valid_until=1910;
    sensor.last_good_continuous_since_at=1000;
    require(coverage.observe_sensor_evidence("new",sensor) &&
            coverage.current(1910)==CoverageState::Covered &&
            coverage.current(1911)==CoverageState::Unknown,
            "qualified sensing evidence has its own inclusive expiry");
    sensor.state=hub::SensorCoverageEvidenceState::Fault;
    sensor.reason=hub::SensorCoverageReason::SensorFault;
    sensor.report_sequence=2;sensor.confirmed_at=1100;sensor.valid_until=0;
    require(coverage.observe_sensor_evidence("new",sensor) &&
            coverage.current(1100)==CoverageState::Fault,
            "new authenticated sensing fault supersedes prior coverage");
    sensor.state=hub::SensorCoverageEvidenceState::Unknown;
    sensor.reason=hub::SensorCoverageReason::ObservationGap;
    sensor.report_sequence=3;sensor.confirmed_at=1200;
    require(coverage.observe_sensor_evidence("new",sensor) &&
            coverage.current(1200)==CoverageState::Unknown,
            "explicit observation gap is unknown rather than continued coverage");

    EnergyCounters energy;energy.awake_ms=1000;energy.sensor_active_ms=500;energy.radio_tx_packets=2;
    NodeRuntime n("room",1);
    const auto key=n.record(EventKind::CallFamily,"room",1000,123,0,3800);
    auto msg=n.next_message(1000);require(key && msg,"critical event admitted promptly");
    msg->power=energy.telemetry();auto frame=transport::encode_node_message(*msg);
    const auto decoded=transport::decode_node_message(frame.frame.bytes.data(),frame.frame.size);
    require(frame && decoded && decoded.value->power && decoded.value->occurred_at==123 &&
            decoded.value->sequence_number==key->sequence,"existing authenticated event telemetry preserves EventKey/time");
    require(n.pending()==1,"piggyback does not retire a durable event");
    Pair p;p.admit(EventKind::Motion,1000);
    auto replay=*p.node->next_message(1000);replay.power=energy.telemetry();
    bool changed=false;const auto first_ack=p.deliver(replay,1000,changed);
    require(changed && p.node->pending()==1,"missed ACK retains piggybacked event");
    energy.awake_ms=2000;replay.power=energy.telemetry();
    const auto retry_ack=p.deliver(replay,2000,changed);
    require(!changed && p.hub->journal().size()==1 && p.ack(retry_ack) && p.node->pending()==0,
            "changed optional health telemetry on exact-key retry cannot duplicate logical effects");
    (void)first_ack;
}

void source_time_matrix() {
    Pair p;
    p.node->configure_source_clock({20U, 60000}); // Explicit host-only bounds.
    p.node->begin_authenticated_time_session(p.session);
    p.node->begin_health_time_exchange(7, 1000);
    transport::NodeTimeAnchor anchor{p.session, 7, 1, 1700000000, 100, 60000};
    const auto encoded = transport::encode_node_time_anchor(anchor);
    SecureFrame wire;
    transport::EncodedFrame plain;
    require(encoded && p.hf->seal(RuntimeDirection::Downlink, encoded.frame, wire) &&
        p.nf->open(RuntimeDirection::Downlink, wire, plain), "source time authenticated transport");
    const auto decoded = transport::decode_node_time_anchor(plain.bytes.data(), plain.size);
    require(decoded && decoded.value->remaining_validity_ms == 60000,
        "source time versioned codec preserves validity");
    require(!p.node->observe_hub_time_anchor(*decoded.value, p.session + 1, 1000, 1100),
        "wrong authenticated time session rejected");
    require(p.node->observe_hub_time_anchor(*decoded.value, p.session, 1000, 1100),
        "exact outstanding request establishes bounded anchor");
    require(!p.node->observe_hub_time_anchor(*decoded.value, p.session, 1000, 1100),
        "consumed request cannot be replayed");
    require(!p.nf->open(RuntimeDirection::Downlink, wire, plain),
        "runtime transport rejects replay before clock owner");
    require(p.node->record(EventKind::Motion, "room", 2100, 0, 86400).has_value(),
        "mapped observation admitted");
    const auto mapped = p.node->next_message(2100);
    require(mapped && mapped->occurred_at == 1700000001 && mapped->time_uncertainty_ms >= 3000,
        "occurrence uses source monotonic elapsed with outward uncertainty");
    const DomainEvent::MotionAggregate summary_interval{3, 1500, 3100};
    const auto summary_key = p.node->record(EventKind::MotionSummary, "room", 3100, 0,
        86400, 0, false, SensorType::Pir, 0, summary_interval);
    const auto summary_rows = p.node->recovery_snapshot();
    require(summary_key && summary_rows.retained.back().kind == EventKind::MotionSummary &&
        summary_rows.retained.back().occurred_at == 1700000002 &&
        summary_rows.retained.back().uncertainty_s == 3 &&
        summary_rows.retained.back().motion_aggregate &&
        summary_rows.retained.back().motion_aggregate->first_ms == 1500 &&
        summary_rows.retained.back().motion_aggregate->last_ms == 3100,
        "closed summary timestamps its latest source endpoint with the endpoint's own bounded uncertainty");
    const auto summary_frame = transport::encode_node_message(
        node_message_from_event(summary_rows.retained.back()));
    const auto decoded_summary = summary_frame
        ? transport::decode_node_message(summary_frame.frame.bytes.data(), summary_frame.frame.size)
        : transport::DecodeResult<NodeMessage>{};
    require(summary_frame && decoded_summary && decoded_summary.value->occurred_at &&
        *decoded_summary.value->occurred_at == 1700000002 &&
        decoded_summary.value->time_uncertainty_ms == 3000 &&
        decoded_summary.value->motion_aggregate &&
        decoded_summary.value->motion_aggregate->first_ms == 1500 &&
        decoded_summary.value->motion_aggregate->last_ms == 3100,
        "existing NodeMessage codec preserves the latest summary occurrence and source endpoints");
    const DomainEvent::MotionAggregate pre_anchor_summary{2, 1000, 2100};
    const auto pre_anchor_key = p.node->record(EventKind::MotionSummary, "room", 2100, 0,
        86400, 0, false, SensorType::Pir, 0, pre_anchor_summary);
    const auto after_pre_anchor_summary = p.node->recovery_snapshot();
    require(pre_anchor_key && after_pre_anchor_summary.retained.back().occurred_at == 0 &&
        after_pre_anchor_summary.retained.back().uncertainty_s == 86400 &&
        after_pre_anchor_summary.retained.back().motion_aggregate &&
        after_pre_anchor_summary.retained.back().motion_aggregate->first_ms == 1000,
        "summary crossing the authenticated anchor remains admitted with unknown absolute time");
    require(p.repository->save(p.node->recovery_snapshot()), "mapped event durably saved");
    p.node->begin_authenticated_time_session(p.session + 1);
    require(p.node->record(EventKind::CallFamily, "room", 2200, 0, 86400).has_value(),
        "Help remains admissible without trusted time");
    const auto rows = p.node->recovery_snapshot();
    require(rows.retained.size() >= 2 && rows.retained.front().occurred_at == 1700000001 &&
        rows.retained.back().occurred_at == 0, "rejoin preserves original accepted time and unknown Help");
    NodeRuntime restarted("room", p.session + 2);
    require(restarted.restore_recovery(rows, 0), "mapped event inventory survives restart");
    require(restarted.record(EventKind::Motion, "room", 1, 0, 86400).has_value(),
        "restart accepts observation without restoring clock continuity");
    NodeRuntime discontinuous("clock-reset", p.session + 3);
    discontinuous.configure_source_clock({20U, 60000});
    discontinuous.begin_authenticated_time_session(p.session + 3);
    discontinuous.begin_health_time_exchange(1, 1000);
    transport::NodeTimeAnchor discontinuity_anchor{p.session + 3, 1, 1,
        1700000000, 100, 60000};
    require(discontinuous.observe_hub_time_anchor(discontinuity_anchor,
        p.session + 3, 1000, 1100) &&
        discontinuous.source_occurrence(1200).has_value(),
        "fresh authenticated exchange establishes a usable source mapping");
    discontinuous.begin_health_time_exchange(2, 1300);
    discontinuity_anchor.health_sequence = 2;
    require(!discontinuous.observe_hub_time_anchor(discontinuity_anchor,
        p.session + 3, 1300, 1299) &&
        !discontinuous.source_occurrence(1400).has_value(),
        "backward monotonic discontinuity rejects the exchange and invalidates the old mapping");
    const auto after_discontinuity = discontinuous.record(
        EventKind::CallFamily, "room", 1400, 0, 86400);
    const auto discontinuity_rows = discontinuous.recovery_snapshot();
    require(after_discontinuity &&
        discontinuity_rows.retained.back().occurred_at == 0 &&
        discontinuity_rows.retained.back().uncertainty_s == 86400,
        "clock discontinuity retains an otherwise valid action with absolute time unknown");
    NodeRuntime expired("room", 1);
    expired.configure_source_clock({0U, 1000});
    expired.begin_authenticated_time_session(10);
    expired.begin_health_time_exchange(1, 100);
    anchor = {10, 1, 1, 1700000000, 0, 1000};
    require(!expired.observe_hub_time_anchor(anchor, 10, 100, 1100),
        "exhausted response lifetime rejected");
    expired.begin_health_time_exchange(2, 1200); anchor.health_sequence = 2;
    require(expired.observe_hub_time_anchor(anchor, 10, 1200, 1300), "fresh bounded response");
    require(expired.record(EventKind::CallFamily, "room", 2200, 0, 86400).has_value(),
        "exclusive expiry still admits Help");
    require(!expired.next_message(2200)->occurred_at.has_value(), "expired mapping remains unknown");
}

void sensing_evidence_matrix() {
    SensingEvidenceProducer unconfigured;
    unconfigured.sample(100, true, false, false);
    require(unconfigured.report().state == SensingState::Unknown,
        "missing characterization never fabricates sensing coverage");
    SensingEvidenceProducer producer({100, 50, 500}); // Test-only timing bounds.
    producer.sample(0, true, false, false);
    producer.sample(50, true, false, false);
    require(producer.report().state == SensingState::Unknown, "stabilization is independent of contact");
    producer.sample(100, true, false, false);
    require(producer.report().state == SensingState::Covered &&
        producer.report().continuous_since_ms == 0, "qualified sample continuity reaches exact stabilization");
    producer.sample(151, true, false, false);
    require(producer.report().state == SensingState::Unknown &&
        producer.report().reason == SensingReason::ObservationGap, "missed sample invalidates absence coverage");
    producer.sample(201, true, false, false);
    producer.sample(251, true, false, false);
    producer.sample(301, true, false, false);
    require(producer.report().state == SensingState::Covered &&
        producer.report().continuous_since_ms == 201, "recovery starts a new continuous interval");
    producer.sample(350, true, true, false);
    require(producer.report().state == SensingState::Fault, "explicit source fault supersedes good immediately");
    producer.sample(400, true, false, false);
    require(producer.report().state == SensingState::Fault, "unqualified recovery cannot clear fault");
    producer.sample(450, true, false, false);
    producer.sample(500, true, false, false);
    require(producer.report().state == SensingState::Covered, "qualified recovery can clear fault");
    producer.sleep_completed(500, 1500, false);
    require(producer.report().state == SensingState::Unknown, "unqualified sleep capture creates an observation gap");
    producer.sample(1550, true, false, false);
    producer.sample(1600, true, false, false);
    producer.sample(1650, true, false, false);
    producer.sleep_completed(1650, 2650, true);
    producer.sample(2650, true, false, false);
    require(producer.report().state == SensingState::Covered, "explicitly qualified sleep capture preserves continuity");
    producer.sample(100, true, false, false);
    require(producer.report().state == SensingState::Unknown &&
        producer.report().reason == SensingReason::ClockDiscontinuity, "source clock rollback does not preserve coverage");

    Pair p;
    auto deliver = [&](SensingEvidenceReport report, std::uint64_t sequence, Milliseconds at) {
        NodeHealthSnapshot health;
        health.schema = NodeHealthSnapshot::sensing_evidence_schema_version;
        health.node_id = "room"; health.session_id = p.session;
        health.health_sequence = sequence; health.uptime_ms = report.confirmed_ms;
        health.sensing_evidence = report;
        const auto encoded = transport::encode_node_health(health);
        SecureFrame protected_health;
        transport::EncodedFrame plain;
        require(encoded && encoded.frame.size + kSecureFrameOverhead <= 250 &&
            p.nf->seal(RuntimeDirection::Uplink, encoded.frame, protected_health) &&
            p.hf->open(RuntimeDirection::Uplink, protected_health, plain),
            "source sensing evidence uses authenticated existing health transport");
        const auto decoded = transport::decode_node_health(plain.bytes.data(), plain.size);
        require(decoded && decoded.value->sensing_evidence &&
            decoded.value->sensing_evidence->confirmed_at == report.confirmed_at,
            "compact status codec preserves source time including unknown");
        return p.hub->observe_authenticated_health(*decoded.value, "room", p.session, at, 2000);
    };
    SensingEvidenceReport report{SensingState::Covered, SensingReason::Qualified, 100, 200, 700, 2000, 2100};
    require(deliver(report, 1, 500), "authenticated qualified sensing report reaches Hub");
    require(p.hub->sensor_coverage(2050) == CoverageState::Covered,
        "explicit source evidence qualifies coverage at eligible absolute time");
    RoutineConfig point_window;
    point_window.window_id = "fresh-point-is-not-a-window";
    point_window.start_at = 1900; point_window.end_at = 2000;
    point_window.grace_end_at = 2050;
    require(p.hub->start_window(point_window, HomeMode::Home),
        "fresh point report window fixture starts in the existing routine owner");
    const auto point_deadline = p.hub->deadline(2050, true);
    require(!point_deadline.create && point_deadline.reason == "coverage_unknown",
        "fresh point status cannot prove earlier whole-window observation");
    report.state = SensingState::Fault; report.reason = SensingReason::SensorFault;
    report.confirmed_at = report.valid_until = 0;
    require(deliver(report, 3, 600) && p.hub->sensor_coverage(2050) == CoverageState::Fault,
        "unknown UTC cannot hide an authoritative sensing fault");
    auto evidence = p.hub->sensor_coverage_evidence("room");
    require(evidence && evidence->last_good_continuous_since_at == 2000 && evidence->last_good_valid_until == 2100,
        "fault preserves the source interval start and expiry without current coverage");
    report.state = SensingState::Covered; report.reason = SensingReason::Qualified;
    require(!deliver(report, 2, 700) && p.hub->sensor_coverage(2050) == CoverageState::Fault,
        "delayed recovery cannot supersede newer fault");
    require(deliver(report, 4, 800), "fresh source recovery does not require absolute time");
    evidence = p.hub->sensor_coverage_evidence("room");
    require(evidence && evidence->state == hub::SensorCoverageEvidenceState::Covered &&
        evidence->confirmed_at == 0 && p.hub->sensor_coverage(2050) == CoverageState::Unknown,
        "local sensing can recover while absolute absence eligibility remains unknown");
    require(!p.hub->node_health("room"), "compact status does not overwrite complete health diagnostics");
    RoutineConfig absence;
    absence.window_id = "sensing-evidence-absence";
    absence.start_at = 1900; absence.end_at = 2000; absence.grace_end_at = 2001;
    require(p.hub->start_window(absence, HomeMode::Home), "absence fixture uses actual routine owner");
    const auto decision = p.hub->deadline(2050, true);
    require(!decision.create && decision.reason == "coverage_unknown",
        "unknown absolute coverage cannot create missing-activity conclusion");

    Pair complete_window;
    NodeHealthSnapshot complete_health;
    complete_health.schema = NodeHealthSnapshot::sensing_evidence_schema_version;
    complete_health.node_id = "room"; complete_health.session_id = complete_window.session;
    complete_health.health_sequence = 1;
    SensingEvidenceReport continuous{SensingState::Covered, SensingReason::Qualified,
        100, 100200, 105200, 2000, 2100};
    complete_health.uptime_ms = continuous.confirmed_ms;
    complete_health.sensing_evidence = continuous;
    const auto complete_encoded = transport::encode_node_health(complete_health);
    SecureFrame complete_protected;
    transport::EncodedFrame complete_plain;
    require(complete_encoded &&
        complete_window.nf->seal(RuntimeDirection::Uplink, complete_encoded.frame, complete_protected) &&
        complete_window.hf->open(RuntimeDirection::Uplink, complete_protected, complete_plain),
        "full-window source interval uses the existing authenticated health frame");
    const auto complete_decoded = transport::decode_node_health(
        complete_plain.bytes.data(), complete_plain.size);
    require(complete_decoded && complete_decoded.value->sensing_evidence &&
        complete_window.hub->observe_authenticated_health(*complete_decoded.value, "room",
            complete_window.session, 600, 0),
        "authenticated source interval reaches the Hub coverage owner");
    RoutineConfig complete_absence;
    complete_absence.window_id = "fully-covered-morning";
    complete_absence.start_at = 1900; complete_absence.end_at = 2000;
    complete_absence.grace_end_at = 2050;
    require(complete_window.hub->start_window(complete_absence, HomeMode::Home),
        "whole-window rule fixture starts");
    const auto complete_decision = complete_window.hub->deadline(2050, true);
    require(complete_decision.create && complete_decision.reason == "no_qualifying_evidence",
        "a continuous authenticated interval spanning the full window enables its existing absence rule");

    auto malformed = NodeHealthSnapshot{};
    malformed.schema = NodeHealthSnapshot::sensing_evidence_schema_version;
    require(!transport::encode_node_health(malformed), "missing sensing payload rejected");
    const auto legacy = transport::encode_node_health(NodeHealthSnapshot{});
    require(!legacy, "legacy invalid identity is still rejected");
}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--sensing-evidence") {
            sensing_evidence_matrix();
            std::cout << "GS147-SENSING-EVIDENCE PASS checks=" << checks << '\n';
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--source-time") {
            source_time_matrix();
            std::cout << "GS-D035-SOURCE-TIME PASS checks=" << checks << '\n';
            return 0;
        }
        if (argc != 1) return 2;
        health_matrix(); policy_matrix(); authenticated_matrix(); source_time_matrix(); sensing_evidence_matrix();
        std::ofstream csv("build/gs40_metrics.csv");
        csv<<"scenario,interval_s,loops,sleeps,timer_wakes,gpio_wakes,awake_ms,listen_ms,event_tx,retries,ack,missed_ack,rejoin,admitted,retired,durable_writes,logical_effects,standalone_health,event_contacts,first_tx_latency_ms,first_ack_latency_ms,hub_return_contact_ms,drain_ms,false_offline_samples\n";
        std::vector<Scenario> cases;
        Scenario quiet{"quiet_30m"};quiet.horizon_ms=1800020;cases.push_back(quiet);
        Scenario night{"night_8h"};night.horizon_ms=28800020;cases.push_back(night);
        Scenario frequent{"frequent_day"};frequent.motion=true;frequent.horizon_ms=1800000;cases.push_back(frequent);
        auto sporadic=frequent;sporadic.name="sporadic_day";sporadic.motion_period_ms=420000;cases.push_back(sporadic);
        cases.push_back({"confirmed_outage",1,400000});
        cases.push_back({"hub_recovery",8,130000,40,false,true});
        cases.push_back({"lost_ack",1,0,40,true});
        cases.push_back({"delayed_ack",1,0,1000});
        for(const auto& s:cases) {
            const auto before=simulate(s,true,120000,310),after=simulate(s,true,300000,910);
            require(before.admitted==after.admitted && before.retired==after.retired && before.effects==after.effects,
                    "GS-40 workload equivalence: no event loss, false retirement or duplicate logical effects");
            require(before.incorrect_offline==0 && after.incorrect_offline==0,"no healthy authenticated Node false offline");
            require(before.tx==after.tx && before.retry==after.retry,"existing retry schedule unchanged");
            if(s.name=="quiet_30m" || s.name=="night_8h")
                require(after.health*2<before.health && after.awake<=before.awake,"quieter standalone health with equivalent sleep policy");
            for(const auto& version:std::vector<std::pair<unsigned,Metrics>>{{120,before},{300,after}}) {
                const auto& m=version.second;
                csv<<s.name<<','<<version.first<<','<<m.loops<<','<<m.sleeps<<','<<m.timer<<','<<m.gpio<<','<<m.awake<<','<<m.listen<<','
                   <<m.tx<<','<<m.retry<<','<<m.ack<<','<<m.missed<<','<<m.rejoin<<','<<m.admitted<<','<<m.retired<<','<<m.writes<<','
                   <<m.effects<<','<<m.health<<','<<m.piggyback<<','<<m.first_latency<<','<<m.ack_latency<<','<<m.return_latency<<','<<m.drain<<','<<m.incorrect_offline<<'\n';
            }
            std::cout<<s.name<<" standalone "<<before.health<<" -> "<<after.health<<" loops "<<before.loops<<" -> "<<after.loops<<'\n';
        }
        std::cout<<"GS-40 PASS checks="<<checks<<'\n';return 0;
    } catch(const std::exception& e) {std::cerr<<"GS-40 FAIL: "<<e.what()<<'\n';return 1;}
}
