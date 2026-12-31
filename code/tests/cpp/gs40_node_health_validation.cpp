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

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--source-time") {
            source_time_matrix();
            std::cout << "GS-D035-SOURCE-TIME PASS checks=" << checks << '\n';
            return 0;
        }
        if (argc != 1) return 2;
        health_matrix(); policy_matrix(); authenticated_matrix(); source_time_matrix();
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
