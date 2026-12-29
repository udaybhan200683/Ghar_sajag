// Production persistence/runtime fixtures, shared with the existing checkpoint
// and mixed-body suites. No replica storage state machine.
#define GS_CHECKPOINT_EMBEDDED
#include "hub_runtime_checkpoint_validation.cpp"
#include "firmware/hub/storage/rule_intent_ledger.hpp"
#include "firmware/hub/commissioning/registry/node_registry.hpp"
#ifdef GS148_REAL_LITTLEFS
#include "tests/support/host/storage/littlefs_memory_store.hpp"
#endif

namespace {
class HaltedBlobStore final : public gs::hub::durable::BlobStore {
public:
    gs::hub::durable::MemoryBlobStore backing;
    std::string halt_after;
    bool halted{false};
    bool read(const std::string& name, Bytes& bytes, bool& found) override {
        return !halted && backing.read(name, bytes, found);
    }
    bool write_immutable(const std::string& name, const Bytes& bytes) override {
        if (halted) return false;
        const bool result = backing.write_immutable(name, bytes);
        if (result && name == halt_after) { halted = true; return false; }
        return result;
    }
    bool replace(const std::string& name, const Bytes& bytes) override {
        if (halted) return false;
        const bool result = backing.replace(name, bytes);
        if (result && name == halt_after) { halted = true; return false; }
        return result;
    }
    bool erase_if_equals(const std::string& name, const Bytes& bytes) override {
        return !halted && backing.erase_if_equals(name, bytes);
    }
    void power_cycle() { halted = false; halt_after.clear(); backing.power_cycle(); }
};

void admission_refusal_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    OutboxLimits limits;
    limits.segment_count = 1;
    limits.segment_bytes = 512;
    limits.filesystem_workspace_bytes = 512;
    limits.protected_capacity_bytes = 512;
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "capacity fixture recovery");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore state(files, crypto, key);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(), "capacity fixture initialization");
    for (std::uint64_t seq = 1; seq <= 12; ++seq) {
        auto e = event(seq);
        runtime.authorize_node(e.key.source_id, e.key.session_id, true);
        require(runtime.radio_callback(e), "ordinary refusal queued");
        const auto original = files.files;
        const auto writes = files.writes;
        const auto result = runtime.run_state_once(100);
        require(result && result->ack == gs::AckClass::Rejected &&
                !result->state_changed && outbox.record_count() == 0,
                "ordinary reserve refusal must withhold Durable ACK");
        require(files.files == original && files.writes == writes && state.identities() == 0,
                "GS148-ARCH-010 predictable Full stranded a prepared identity");
        require(runtime.durable_admission_open(), "predictable refusal must preserve admission health");
    }
    for (int boot = 0; boot < 2; ++boot) {
        RuntimeStateStore restored(files, crypto, key);
        gs::hub::HubRuntime reboot(32, backend);
        reboot.bind_runtime_state(restored);
        require(reboot.restore_from_journal() && restored.identities() == 0,
                "repeated refusal reboot must have no prepared owner");
    }
    auto protected_event = event(100);
    protected_event.kind = gs::EventKind::DoorOpen;
    require(runtime.radio_callback(protected_event), "protected event queued after refusal");
    auto accepted = runtime.run_state_once(101);
    require(accepted && accepted->ack == gs::AckClass::Durable && accepted->state_changed &&
            state.identities() == 1 && outbox.record_count() == 1,
            "fresh protected EventKey must own next ordinal after ordinary refusal");
    require(runtime.radio_callback(protected_event), "lost ACK retry queued");
    const auto retry = runtime.run_state_once(999);
    require(retry && retry->ack == gs::AckClass::Durable && !retry->state_changed &&
            retry->rule_signals.empty(), "lost ACK must not duplicate application effect");
    std::cout << "GS148-ARCH-010 PASS repeated_refusals=12 reboot_count=2\n";
}

void receipt_admission_refusal_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    auto first = event(1);
    auto second = event(2);
    OutboxLimits limits;
    limits.completion_escrow_enabled = true;
    limits.filesystem_workspace_bytes = static_cast<std::uint32_t>(62U + first.key.str().size());
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "receipt escrow native setup");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore state(files, crypto, key);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(), "receipt escrow runtime initialization");
    runtime.authorize_node(first.key.source_id, first.key.session_id, true);
    require(runtime.radio_callback(first), "first event queued");
    auto accepted = runtime.run_state_once(100);
    require(accepted && accepted->ack == gs::AckClass::Durable &&
            state.identities() == 1 && outbox.record_count() == 1,
            "first event did not reserve exact future receipt");
    const auto original = files.files;
    const auto writes = files.writes;
    require(runtime.radio_callback(second), "second event queued");
    auto refused = runtime.run_state_once(101);
    require(refused && refused->ack == gs::AckClass::Rejected &&
            !refused->state_changed && state.identities() == 1 &&
            outbox.record_count() == 1 && files.files == original && files.writes == writes &&
            runtime.durable_admission_open(),
            "receipt refusal happened after prepared identity or faulted owner");
    require(outbox.mark_backend_completed(first.key.str()), "reserved receipt could not complete");
    require(runtime.radio_callback(first), "duplicate event queued");
    auto retry = runtime.run_state_once(102);
    require(retry && retry->ack == gs::AckClass::Durable && !retry->state_changed,
            "receipt pressure blocked exact duplicate acknowledgement");
    // Simulate an identity prepared by a previous writer before it could
    // publish its body. The new ordinary reserve cannot strand that transaction.
    MemorySegments prior_segments(4U * 1024U * 1024U);
    StateFiles prior_files;
    limits.protected_completion_bytes = limits.filesystem_workspace_bytes;
    DurableEventOutbox prior_outbox(prior_segments, crypto, key, limits);
    require(prior_outbox.recover() == OutboxRecovery::Empty, "prepared escrow setup");
    OutboxJournalBackend prior_backend(prior_outbox);
    RuntimeStateStore prior_state(prior_files, crypto, key);
    gs::hub::HubRuntime prior_runtime(32, prior_backend);
    prior_runtime.bind_runtime_state(prior_state);
    require(prior_runtime.restore_from_journal() &&
            prior_state.prepare_identity(first, 1, {}, nullptr),
            "pre-existing prepared identity fixture");
    prior_runtime.authorize_node(first.key.source_id, first.key.session_id, true);
    require(prior_runtime.radio_callback(second), "unrelated event queued");
    auto different = prior_runtime.run_state_once(103);
    require(different && different->ack == gs::AckClass::Rejected &&
            prior_outbox.record_count() == 0, "unrelated event consumed prepared ordinal");
    require(prior_runtime.radio_callback(first), "prepared retry queued");
    auto resumed = prior_runtime.run_state_once(104);
    require(resumed && resumed->ack == gs::AckClass::Durable &&
            prior_outbox.record_count() == 1 && prior_state.identities() == 1 &&
            prior_outbox.mark_backend_completed(first.key.str()),
            "authenticated exact prepared retry did not complete under ordinary reserve");
    std::cout << "GS148 WP1 native receipt admission PASS\n";
}

// One synthetic filesystem for both maintained repositories. The allocation
// oracle charges blocks, replacement objects and all retained state together.
class CapacityFiles final : public MemorySegments, public StateFiles {
public:
    explicit CapacityFiles(std::uint64_t capacity,std::size_t segment_count=32)
        : MemorySegments(capacity,segment_count) {}
    bool filesystem_usage(std::uint64_t& total, std::uint64_t& used) override {
        const auto started = std::chrono::steady_clock::now();
        ++queries;
        if (!MemorySegments::filesystem_usage(total, used)) return false;
        for (const auto& file : files)
            used += gs::hub::storage::LifecycleCapacity::rounded(file.second.size());
        query_nanoseconds += std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - started).count();
        peak_observed_bytes = std::max(peak_observed_bytes, used);
        return used <= total;
    }
    bool state_capacity(std::uint64_t& total, std::uint64_t& used) override {
        return filesystem_usage(total, used);
    }
    std::uint64_t queries{0}, query_nanoseconds{0}, peak_observed_bytes{0};
};

void rule_backlog_capacity_boundary_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    CapacityFiles disk(4U * 1024U * 1024U);
    gs::hub::storage::LifecycleCapacity budget;
    OutboxLimits limits;
    limits.segment_bytes = 128U * 1024U;
    limits.completion_escrow_enabled = true;
    limits.protected_completion_bytes = 51200;
    DurableEventOutbox outbox(disk, crypto, key, limits);
    RuntimeStateStore state(disk, crypto, key);
    outbox.bind_lifecycle_capacity(budget); state.bind_lifecycle_capacity(budget);
    require(outbox.recover() == OutboxRecovery::Empty, "rule backlog fixture opens");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(), "rule backlog fixture restores");
    runtime.authorize_node("room1", 42, true);
    gs::ActivityRuleConfig rules;
    rules.door_open_timeout_seconds = 1;
    rules.daytime_inactivity_seconds = 1;
    runtime.configure_activity_rules(rules);
    const gs::hub::CloudAuthorityBinding authority{"gs177-test-product","hub-e072a1d38d34",1};
    for (unsigned ordinal = 1; ordinal <= 33; ++ordinal) {
        auto e = event(ordinal);
        const auto independent_source="room"+std::to_string(ordinal);
        e.key=gs::EventKey(independent_source,42,ordinal,"device-"+independent_source);
        e.kind = gs::EventKind::DoorOpen;
        runtime.authorize_node(independent_source,42,ordinal==1U);
        require(runtime.radio_callback(e), "quiet-hour door queued");
        const auto result = runtime.run_state_once(100, &authority);
        require(result && result->ack ==
                    (ordinal <= 32 ? gs::AckClass::Durable : gs::AckClass::Rejected),
                "quiet-hour rule intent boundary changed");
    }
    require(state.identities() == 32 && !state.has_prepared_identity() &&
            runtime.pending_hub_rule_decisions(32).size() == 32 &&
            state.checkpoint_bytes() < RuntimeStateStore::maximum_checkpoint_bytes,
            "rule backlog refusal changed accepted obligations");
    gs::hub::HubRuntime reboot(32, backend);
    reboot.bind_runtime_state(state);
    require(reboot.restore_from_journal() &&
            reboot.pending_hub_rule_decisions(32).size() == 32,
            "restart lost pending rule intents");
    reboot.authorize_node("room1", 42, true);
    auto retry = event(33);
    retry.key=gs::EventKey("room33",42,33,"device-room33");
    retry.kind = gs::EventKind::DoorOpen;
    reboot.authorize_node("room33",42,false);
    require(reboot.radio_callback(retry), "rejected rule event retry queued");
    const auto result = reboot.run_state_once(100, &authority);
    require(result && result->ack == gs::AckClass::Rejected && state.identities() == 32,
            "restart bypassed rule backlog admission predicate");
    const auto intents = reboot.pending_hub_rule_decisions(32);
    std::set<std::string> decision_ids;
    std::set<std::string> independent_sources;
    std::size_t request_bytes = 0;
    for (const auto& intent : intents) {
        require(decision_ids.insert(intent.decision_id()).second,
                "duplicate pending intent");
        require(independent_sources.insert(intent.source_event_key).second,
                "independent door concern lost its source identity");
        request_bytes += gs::hub::HubRuleDecisionRequest{
            intent.decision, intent.decided_at, intent.source_event_key}.json_body().size();
    }
    require(independent_sources.size()==32,
            "32-source intent boundary did not preserve independent concerns");
    auto daytime = event(34);
    daytime.kind = gs::EventKind::Motion;
    require(reboot.radio_callback(daytime), "ordinary event queued at intent boundary");
    const auto local = reboot.run_state_once(600, &authority);
    require(local && local->ack == gs::AckClass::Durable &&
            reboot.pending_hub_rule_decisions(32).size() == 32,
            "full intent queue blocked independent non-intent event");
    const auto before_timers = reboot.pending_hub_rule_decisions(32);
    const auto same_intents = [](const auto& expected, const auto& actual) {
        return expected.size() == actual.size() &&
            std::equal(expected.begin(), expected.end(), actual.begin(),
                [](const auto& left, const auto& right) {
                    return left.origin_binding() == right.origin_binding() &&
                        gs::hub::HubRuleDecisionRequest{left.decision, left.decided_at,
                            left.source_event_key}.json_body() ==
                        gs::hub::HubRuleDecisionRequest{right.decision, right.decided_at,
                            right.source_event_key}.json_body();
                });
    };
    const auto before_checkpoint = state.checkpoint_bytes();
    require(reboot.activity_timers(136, 600, true, &authority).empty() &&
            reboot.durable_admission_open() &&
            !reboot.activity_state().door_left_open_alerted &&
            !reboot.activity_state().inactivity_alerted &&
            state.checkpoint_bytes() == before_checkpoint &&
            same_intents(before_timers, reboot.pending_hub_rule_decisions(32)),
            "full rule batch faulted owner or advanced the timer latch");
    // This is the owner receipt entry point in a host fixture, using exact
    // synthetic replies. No transport or production completion is simulated.
    const auto receipt_for = [](const gs::hub::HubRuleDecisionIntent& intent) {
        return gs::hub::HubRuleDecisionReceipt{intent.decision_id(),
            intent.origin_home_id, intent.origin_hub_device_id, intent.origin_ownership_epoch};
    };
    auto wrong = receipt_for(before_timers[0]); ++wrong.ownership_epoch;
    require(!reboot.acknowledge_hub_rule_decision(wrong), "wrong receipt retired an intent");
    require(reboot.acknowledge_hub_rule_decision(receipt_for(before_timers[0])),
            "exact first owner receipt rejected");
    require(!reboot.acknowledge_hub_rule_decision(receipt_for(before_timers[0])),
            "duplicate receipt retired another intent");
    const auto after_first_receipt = reboot.pending_hub_rule_decisions(32);
    require(reboot.activity_timers(136, 600, true, &authority).empty() &&
            reboot.durable_admission_open() &&
            after_first_receipt.size() == 31 &&
            same_intents(after_first_receipt, reboot.pending_hub_rule_decisions(32)) &&
            !reboot.activity_state().door_left_open_alerted &&
            !reboot.activity_state().inactivity_alerted,
            "partial two-rule timer batch consumed remaining capacity");
    require(reboot.acknowledge_hub_rule_decision(receipt_for(before_timers[1])),
            "exact second owner receipt rejected");
    auto signals = reboot.activity_timers(136, 600, true, &authority);
    require(signals.size() == 2 && reboot.pending_hub_rule_decisions(32).size() == 32 &&
            reboot.activity_state().door_left_open_alerted &&
            reboot.activity_state().inactivity_alerted,
            "deferred timer batch failed exact retry after capacity returned");
    gs::hub::HubRuntime final_boot(32, backend);
    final_boot.bind_runtime_state(state);
    require(final_boot.restore_from_journal() &&
            same_intents(reboot.pending_hub_rule_decisions(32),
                         final_boot.pending_hub_rule_decisions(32)) &&
            final_boot.activity_state().door_left_open_alerted &&
            final_boot.activity_state().inactivity_alerted,
            "selected timer batch lost durable state after recovery");
    gs::RoutineConfig missing_window;
    missing_window.window_id = "backpressure-deadline";
    missing_window.start_at = 1;
    missing_window.end_at = 100;
    missing_window.grace_end_at = 120;
    final_boot.start_window(missing_window, gs::HomeMode::Home);
    const auto blocked_deadline = final_boot.deadline(136, true, &authority);
    require(!blocked_deadline.create &&
            blocked_deadline.reason == "rule_publication_backpressure" &&
            final_boot.durable_admission_open() &&
            !final_boot.routine_state().missing_incident_created,
            "full queue lost deadline retry or faulted owner");
    const auto next_receipt = receipt_for(final_boot.pending_hub_rule_decisions(1).front());
    require(final_boot.acknowledge_hub_rule_decision(next_receipt) &&
            final_boot.deadline(136, true, &authority).create &&
            final_boot.routine_state().missing_incident_created &&
            final_boot.pending_hub_rule_decisions(32).size() == 32,
            "deadline did not retry after publication capacity returned");
    const auto selected_intents = final_boot.pending_hub_rule_decisions(32);
    final_boot.authorize_node("room1", 42, true);
    unsigned sequence = 35;
    for (const auto kind : {gs::EventKind::OkPressed, gs::EventKind::CallFamily}) {
        auto important = event(sequence++);
        important.kind = kind;
        require(final_boot.radio_callback(important), "independent important event queued");
        const auto admitted = final_boot.run_state_once(600, &authority);
        require(admitted && admitted->ack == gs::AckClass::Durable &&
                same_intents(selected_intents, final_boot.pending_hub_rule_decisions(32)),
                "full intent queue blocked an independent important event");
    }
    gs::hub::HubRuntime important_boot(32, backend);
    important_boot.bind_runtime_state(state);
    require(important_boot.restore_from_journal() && state.identities() == 35 &&
            same_intents(selected_intents, important_boot.pending_hub_rule_decisions(32)),
            "restart changed selected intents or independent important events");
    std::cout << "WP1_TIMER_BATCH PASS full_and_partial_refused exact_retry=2 deadline_retry=1\n";
    std::cout << "WP1_RULE_BOUNDARY PASS intents=32 checkpoint="
              << state.checkpoint_bytes() << " request_bytes=" << request_bytes
              << " intent_object_bytes=" << sizeof(gs::hub::HubRuleDecisionIntent)
              << " independent_motion_ok_call_family=Durable exact_intent_ledger=PASS" << '\n';
}

void selected_rule_backlog_runtime_test() {
    const auto opening_event=[](unsigned episode) {
        auto value=event(static_cast<std::uint64_t>(episode)*2U-1U);
        value.kind=gs::EventKind::DoorOpen;
        value.location="entry";
        return value;
    };
    const auto closing_event=[](unsigned episode) {
        auto value=event(static_cast<std::uint64_t>(episode)*2U);
        value.kind=gs::EventKind::DoorClosed;
        value.location="entry";
        return value;
    };
    const auto same_intent=[](const gs::hub::HubRuleDecisionIntent& left,
                              const gs::hub::HubRuleDecisionIntent& right) {
        return left.decision_id()==right.decision_id() &&
            left.origin_binding()==right.origin_binding() &&
            gs::hub::HubRuleDecisionRequest{left.decision,left.decided_at,left.source_event_key}.json_body()==
            gs::hub::HubRuleDecisionRequest{right.decision,right.decided_at,right.source_event_key}.json_body();
    };
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    CapacityFiles disk(4U*1024U*1024U);
    gs::hub::storage::LifecycleCapacity budget;
    OutboxLimits limits;
    limits.completion_escrow_enabled=true;
    limits.protected_completion_bytes=51200;
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key);
    outbox.bind_lifecycle_capacity(budget);state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,"stream runtime empty outbox");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"stream runtime recovery");
    runtime.authorize_node("room1",42,true);
    gs::ActivityRuleConfig rules;runtime.configure_activity_rules(rules);
    gs::RoutineConfig routine_window;
    routine_window.window_id="door-stream-window";
    routine_window.start_at=1;
    routine_window.end_at=10000;
    routine_window.qualifying_locations.insert("bedroom");
    runtime.start_window(routine_window,gs::HomeMode::Home);
    const gs::hub::CloudAuthorityBinding authority{"home","hub",1};
    for(unsigned n=1;n<=32;++n) {
        auto e=opening_event(n);
        const auto opened=runtime.radio_callback(e)?runtime.run_state_once(100,&authority):std::nullopt;
        require(opened && opened->ack==gs::AckClass::Durable && opened->rule_signals.size()==1,
                "legacy pending before stream migration");
        const auto closed_event=closing_event(n);
        const auto closed=runtime.radio_callback(closed_event)
            ? runtime.run_state_once(100,&authority):std::nullopt;
        require(closed && closed->ack==gs::AckClass::Durable && closed->rule_signals.empty(),
                "short same-source episode closes without another obligation");
    }
    const auto legacy=runtime.pending_hub_rule_decisions(32);
    require(legacy.size()==32,"legacy queue reaches the original boundary");
    require(runtime.enable_rule_intent_stream({1024U*1024U,128U*1024U}),"select stream with legacy obligations");
    const auto migrated=runtime.pending_hub_rule_decisions(32);
    require(migrated.size()==legacy.size() &&
            std::equal(legacy.begin(),legacy.end(),migrated.begin(),same_intent),
            "legacy migration preserves exact intent payload order and authority");
    for(unsigned n=33;n<=40;++n) {
        auto e=opening_event(n);
        const auto opened=runtime.radio_callback(e)?runtime.run_state_once(100,&authority):std::nullopt;
        require(opened && opened->ack==gs::AckClass::Durable && opened->rule_signals.size()==1,
                "stream persists intent beyond legacy limit");
        const auto closed_event=closing_event(n);
        const auto closed=runtime.radio_callback(closed_event)
            ? runtime.run_state_once(100,&authority):std::nullopt;
        require(closed && closed->ack==gs::AckClass::Durable && closed->rule_signals.empty(),
                "stream episode close retains the exact one-open intent");
    }
    auto first=runtime.pending_hub_rule_decisions(32);
    require(first.size()==32,"stream publication window remains bounded");
    std::map<std::string,Bytes> accepted_events;
    require(outbox.for_each([](void* context,std::uint64_t,const std::string& event_key,
                               const Bytes& payload) {
        auto& ledger=*static_cast<std::map<std::string,Bytes>*>(context);
        return ledger.emplace(event_key,payload).second;
    },&accepted_events) && accepted_events.size()==80,
        "stream fixture retains the complete original EventKey population");
    for(unsigned n=1;n<=40;++n) {
        for(const auto& original:{opening_event(n),closing_event(n)}) {
            Bytes payload;
            require(gs::hub::HubJournal::encode_event_payload(original,payload) &&
                    accepted_events.at(original.key.str())==payload,
                    "extended intent acceptance preserved exact source EventKey payload");
        }
    }
    const gs::hub::HubRuleDecisionReceipt receipt{first[0].decision_id(),authority.home_id,authority.hub_device_id,authority.ownership_epoch};
    require(runtime.acknowledge_hub_rule_decision(receipt) && !runtime.acknowledge_hub_rule_decision(receipt),
            "exact receipt completes only once");
    auto recovered=std::make_unique<RuntimeStateStore>(disk,crypto,key);
    recovered->bind_lifecycle_capacity(budget);
    auto reboot=std::make_unique<gs::hub::HubRuntime>(32,backend);
    reboot->bind_runtime_state(*recovered);
    require(reboot->restore_from_journal(),"stream runtime restarts");
    auto after=reboot->pending_hub_rule_decisions(32);
    require(after.size()==32 &&
            std::equal(after.begin(),after.begin()+31,first.begin()+1,same_intent) &&
            after[31].source_event_key==opening_event(33).key.str(),
            "restart preserves pending order exact payload authority and extended suffix");
    std::set<std::string> completed_sources{first[0].source_event_key};
    std::vector<gs::hub::HubRuleDecisionIntent> completed_intents{first[0]};
    for(unsigned done=1;done<40;++done) {
        auto pending=reboot->pending_hub_rule_decisions(32);
        require(!pending.empty(),"bounded reader exposes the next durable intent");
        const auto intent=pending.front();
        require(intent.origin_binding()==authority && !intent.decision_id().empty() &&
                !gs::hub::HubRuleDecisionRequest{intent.decision,intent.decided_at,
                    intent.source_event_key}.json_body().empty() &&
                completed_sources.insert(intent.source_event_key).second,
                "drained source intent is exact, unique and authority-bound");
        completed_intents.push_back(intent);
        const gs::hub::HubRuleDecisionReceipt exact{intent.decision_id(),authority.home_id,
            authority.hub_device_id,authority.ownership_epoch};
        require(reboot->acknowledge_hub_rule_decision(exact) &&
                !reboot->acknowledge_hub_rule_decision(exact),
                "exact completion releases only its selected source intent");
        if(done==16) {
            auto repeated=std::make_unique<RuntimeStateStore>(disk,crypto,key);
            repeated->bind_lifecycle_capacity(budget);
            auto restarted=std::make_unique<gs::hub::HubRuntime>(32,backend);
            restarted->bind_runtime_state(*repeated);
            require(restarted->restore_from_journal(),"mid-drain stream restart");
            reboot=std::move(restarted);
            recovered=std::move(repeated);
        }
    }
    require(reboot->pending_hub_rule_decisions(32).empty() && completed_sources.size()==40,
            "all forty exact source obligations drain once through bounded batches");
    const auto stream_before_compaction=recovered->selected_intent_reference();
    const auto index_before_compaction=recovered->rule_intent_index_bytes();
    require(stream_before_compaction && recovered->compact_rule_intent_stream(),
            "fully drained stream compacts completed publication history");
    const auto stream_after_compaction=recovered->selected_intent_reference();
    const auto index_after_compaction=recovered->rule_intent_index_bytes();
    require(stream_after_compaction && stream_after_compaction->bytes==0 &&
            stream_after_compaction->records==0 && index_before_compaction>index_after_compaction &&
            index_after_compaction==0,
            "completed exact records and their selected-index allocation are reclaimed");
    RuntimeStateStore compacted_state(disk,crypto,key);
    outbox.bind_lifecycle_capacity(budget);
    compacted_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime compacted_runtime(32,backend);
    compacted_runtime.bind_runtime_state(compacted_state);
    require(compacted_runtime.restore_from_journal() &&
            compacted_runtime.pending_hub_rule_decisions(32).empty(),
            "all completed obligations remain absent from the bounded local stream after recovery");
    for(const auto& intent:completed_intents) {
        bool found=false,exact=false,completed=false;
        require(compacted_state.match_rule_intent(intent,found,exact,completed) &&
                !found && !exact && !completed,
                "backend COMMITTED history owns the resolved decision after local compaction");
    }
    auto conflict=completed_intents.front();conflict.decision.reason="different-reason-same-stable-id";
    bool found=false,exact=true,completed=false;
    require(compacted_state.match_rule_intent(conflict,found,exact,completed) &&
            !found && !exact && !completed,
            "resolved local history is released after exact backend COMMITTED");
    compacted_runtime.authorize_node("room1",42,true);
    for(unsigned n=1;n<=40;++n) {
        for(const auto& duplicate:{opening_event(n),closing_event(n)}) {
            require(compacted_runtime.radio_callback(duplicate),"completed original replay queues");
            const auto retry=compacted_runtime.run_state_once(700+n);
            require(retry && retry->ack==gs::AckClass::Durable && !retry->state_changed &&
                    retry->rule_signals.empty() && compacted_runtime.pending_hub_rule_decisions(32).empty(),
                    "completed original replay cannot recreate a published caregiver intent");
        }
    }

    const auto admit_source_intent=[&](gs::hub::HubRuntime& owner,unsigned sequence) {
        auto source=opening_event(sequence);
        require(owner.radio_callback(source),"continuing source arrival enters the bounded ingress");
        const auto processed=owner.run_state_once(100U,&authority);
        if (!processed || processed->ack!=gs::AckClass::Durable ||
                processed->rule_signals.size()!=1) {
            std::cout<<"WP1_INTENT_REFILL_DIAGNOSTIC sequence="<<sequence
                     <<" has_result="<<static_cast<bool>(processed)
                     <<" ack="<<(processed?static_cast<unsigned>(processed->ack):UINT_MAX)
                     <<" refusal_stage="<<(processed?static_cast<unsigned>(processed->refusal_stage):UINT_MAX)
                     <<" intent_failure="<<(processed?static_cast<unsigned>(processed->intent_selection_failure):UINT_MAX)
                     <<" signal_count="<<(processed?processed->rule_signals.size():0)
                     <<" body_records="<<outbox.record_count()
                     <<" pending="<<owner.pending_hub_rule_decisions(32).size()<<'\n';
        }
        require(processed && processed->ack==gs::AckClass::Durable &&
                processed->rule_signals.size()==1,
                "continuing source arrival selects its exact durable intent");
        gs::hub::HubRuleDecisionIntent intent;
        intent.decision=processed->rule_signals.front();
        intent.decided_at=source.received_at;
        intent.source_event_key=source.key.str();
        intent.origin_home_id=authority.home_id;
        intent.origin_hub_device_id=authority.hub_device_id;
        intent.origin_ownership_epoch=authority.ownership_epoch;
        const auto closed_event=closing_event(sequence);
        require(owner.radio_callback(closed_event),"continuing source close enters the bounded ingress");
        const auto closed=owner.run_state_once(101U,&authority);
        require(closed && closed->ack==gs::AckClass::Durable && closed->rule_signals.empty(),
                "continuing source episode closes without creating another obligation");
        return intent;
    };
    const auto complete_source_intent=[&](gs::hub::HubRuntime& owner,
            const gs::hub::HubRuleDecisionIntent& intent) {
        require(!intent.source_event_key.empty() &&
                outbox.mark_backend_completed(intent.source_event_key) &&
                owner.rule_decision_source_committed(intent.source_event_key),
                "exact source COMMITTED is selected before its intent completion");
        const gs::hub::HubRuleDecisionReceipt exact{intent.decision_id(),authority.home_id,
            authority.hub_device_id,authority.ownership_epoch};
        require(owner.acknowledge_hub_rule_decision(exact) &&
                !owner.acknowledge_hub_rule_decision(exact),
                "exact source intent completes once and duplicate receipt is inert");
    };

    std::vector<gs::hub::HubRuleDecisionIntent> continuing_intents;
    for(unsigned n=41;n<=80;++n)
        continuing_intents.push_back(admit_source_intent(compacted_runtime,n));
    auto full_window=compacted_runtime.pending_hub_rule_decisions(32);
    require(full_window.size()==32 &&
            std::equal(full_window.begin(),full_window.end(),continuing_intents.begin(),same_intent),
            "a refilled durable stream keeps the original bounded 32-item processing window");
    struct RuntimeAuthority final : gs::hub::CloudRuntimeAuthorityProvider {
        gs::hub::CloudAuthorityBinding binding{"home","hub",1};
        bool current_binding(gs::hub::CloudAuthorityBinding& out) override {
            out=binding;return true;
        }
        bool original_event_owned(const gs::DomainEvent&,
                const gs::hub::CloudAuthorityBinding& current) override {
            return current==binding;
        }
        bool trusted_hub_time(gs::Milliseconds,
                gs::hub::TrustedHubTimeSnapshot&) override { return false; }
        bool active_nodes(const gs::hub::CloudAuthorityBinding&,
                std::vector<gs::hub::CloudNodeEnrollment>& out) override {
            out.clear();return true;
        }
    } provider;
    struct IntentTransport final : gs::hub::CloudBackendTransport {
        std::map<std::string,std::string> committed;
        std::vector<std::string> submission_order;
        unsigned effects{0};
        gs::hub::BackendCommitReply submit(
                const gs::hub::BackendCommitRequest&) override { return {}; }
        gs::hub::HubRuleDecisionReply submit_hub_rule_decision(
                const gs::hub::CloudAuthorityBinding&,
                const gs::hub::HubRuleDecisionRequest& request) override {
            const auto id=request.decision_id();
            const auto body=request.json_body();
            if (id.empty() || body.empty())
                return {gs::hub::HubRuleDecisionReplyStatus::InvalidResponse,false};
            submission_order.push_back(id);
            const auto found=committed.find(id);
            if (found!=committed.end() && found->second!=body)
                return {gs::hub::HubRuleDecisionReplyStatus::Conflict,false};
            const bool duplicate=found!=committed.end();
            if (!duplicate) {
                committed.emplace(id,body);
                ++effects;
            }
            return {gs::hub::HubRuleDecisionReplyStatus::Committed,duplicate};
        }
    } transport;
    gs::hub::CloudRuntimeAuthoritySource cloud_authority(provider);
    std::unique_ptr<gs::hub::CloudSyncWorker> worker=std::make_unique<gs::hub::CloudSyncWorker>(
        compacted_runtime.journal(),compacted_runtime,cloud_authority,transport);
    const auto mark_source_committed=[&](const gs::hub::HubRuleDecisionIntent& intent) {
        require(!intent.source_event_key.empty() &&
                outbox.mark_backend_completed(intent.source_event_key) &&
                compacted_runtime.rule_decision_source_committed(intent.source_event_key),
                "synthetic fixture selects exact source COMMITTED before decision publication");
    };
    for(const auto& intent:continuing_intents) mark_source_committed(intent);
    const auto publish_batch=[&](gs::hub::CloudSyncWorker& current_worker,
                                 gs::hub::HubRuntime& owner,gs::Milliseconds now) {
        require(current_worker.refresh_hub_rule_decision_snapshot(),
                "bounded CloudSync owner snapshot refreshes before each pass");
        const auto result=current_worker.run_hub_rule_decision_once(true,now,8);
        require(result.state==gs::hub::CloudWorkerState::Ready && result.submitted==8 &&
                result.completed==8 && result.waiting_for_source_commit==0,
                "one CloudSync pass publishes exactly eight eligible source-backed decisions");
        std::vector<gs::hub::HubRuleDecisionReceipt> receipts;
        require(current_worker.take_hub_rule_decision_receipts(receipts) && receipts.size()==8,
                "bounded CloudSync pass hands back exactly its eight COMMITTED receipts");
        for(const auto& receipt:receipts) {
            require(owner.acknowledge_hub_rule_decision(receipt),
                    "CloudSync exact COMMITTED receipt selects matching intent completion");
            current_worker.finish_hub_rule_decision_receipt(receipt,true);
        }
    };
    const auto catchup_cycle_started=std::chrono::steady_clock::now();
    publish_batch(*worker,compacted_runtime,1000);
    publish_batch(*worker,compacted_runtime,1001);
    require(compacted_runtime.pending_hub_rule_decisions(32).size()==24,
            "two bounded CloudSync passes leave the exact 24-item older backlog");
    for(unsigned n=81;n<=88;++n)
        continuing_intents.push_back(admit_source_intent(compacted_runtime,n));
    for(std::size_t n=40;n<continuing_intents.size();++n) mark_source_committed(continuing_intents[n]);
    full_window=compacted_runtime.pending_hub_rule_decisions(32);
    require(full_window.size()==32 &&
            std::equal(full_window.begin(),full_window.end(),continuing_intents.begin()+16,same_intent),
            "live arrivals append behind the 24 older obligations during catch-up");

    auto continued_state=std::make_unique<RuntimeStateStore>(disk,crypto,key);
    continued_state->bind_lifecycle_capacity(budget);
    auto continued_runtime=std::make_unique<gs::hub::HubRuntime>(32,backend);
    continued_runtime->bind_runtime_state(*continued_state);
    require(continued_runtime->restore_from_journal(),
            "continued-arrival backlog survives restart before catch-up resumes");
    continued_runtime->authorize_node("room1",42,true);
    full_window=continued_runtime->pending_hub_rule_decisions(32);
    require(full_window.size()==32 &&
            std::equal(full_window.begin(),full_window.end(),continuing_intents.begin()+16,same_intent),
            "restart preserves exact FIFO order across the live-arrival suffix");
    worker=std::make_unique<gs::hub::CloudSyncWorker>(continued_runtime->journal(),
        *continued_runtime,cloud_authority,transport);
    std::size_t published_count=16;
    for(std::size_t pass=0;pass<4;++pass) {
        for(unsigned arrival=0;arrival<8;++arrival) {
            auto intent=admit_source_intent(*continued_runtime,
                static_cast<unsigned>(89+pass*8+arrival));
            mark_source_committed(intent);
            continuing_intents.push_back(std::move(intent));
        }
        const auto bounded_window=continued_runtime->pending_hub_rule_decisions(32);
        const auto expected_window_size=std::min<std::size_t>(32,
            continuing_intents.size()-published_count);
        require(bounded_window.size()==expected_window_size &&
                std::equal(bounded_window.begin(),bounded_window.end(),
                    continuing_intents.begin()+static_cast<std::ptrdiff_t>(published_count),same_intent),
                "bounded processing window keeps the oldest unresolved catch-up obligations first");
        for(std::size_t n=continuing_intents.size()-8;n<continuing_intents.size();++n) {
            gs::hub::HubRuleDecisionIntent selected_intent;
            bool found=false,completed=true;
            require(continued_state->lookup_rule_intent(continuing_intents[n].decision_id(),
                        selected_intent,found,completed) && found && !completed &&
                    same_intent(selected_intent,continuing_intents[n]),
                    "each arrival beyond the bounded processing view is still durably selected exactly");
        }
        publish_batch(*worker,*continued_runtime,2000+pass);
        published_count+=8;
        if(pass==1) {
            continued_state=std::make_unique<RuntimeStateStore>(disk,crypto,key);
            continued_state->bind_lifecycle_capacity(budget);
            continued_runtime=std::make_unique<gs::hub::HubRuntime>(32,backend);
            continued_runtime->bind_runtime_state(*continued_state);
            require(continued_runtime->restore_from_journal(),
                    "mid-catch-up continuing-arrival restart restores selected obligations");
            continued_runtime->authorize_node("room1",42,true);
            const auto after_mid_drain_restart=continued_runtime->pending_hub_rule_decisions(32);
            require(after_mid_drain_restart.size()==continuing_intents.size()-published_count &&
                    std::equal(after_mid_drain_restart.begin(),after_mid_drain_restart.end(),
                        continuing_intents.begin()+static_cast<std::ptrdiff_t>(published_count),same_intent),
                    "mid-catch-up restart preserves exact FIFO payload and authority ledger");
            worker=std::make_unique<gs::hub::CloudSyncWorker>(continued_runtime->journal(),
                *continued_runtime,cloud_authority,transport);
        }
    }
    const auto live_suffix=continued_runtime->pending_hub_rule_decisions(32);
    require(published_count==48 && live_suffix.size()==32 &&
            std::equal(live_suffix.begin(),live_suffix.end(),
                continuing_intents.begin()+48,same_intent),
            "catch-up serves older work at arrival parity and leaves only the exact live suffix");
    for(std::size_t batch=0;batch<4;++batch) {
        publish_batch(*worker,*continued_runtime,2100+batch);
        published_count+=8;
    }
    require(transport.submission_order.size()==continuing_intents.size() &&
            transport.committed.size()==continuing_intents.size() &&
            transport.effects==continuing_intents.size(),
            "bounded worker drains continued arrivals once after ingress subsides");
    for(std::size_t n=0;n<continuing_intents.size();++n)
        require(transport.submission_order[n]==continuing_intents[n].decision_id(),
                "bounded CloudSync catch-up preserves FIFO decision identity");
    require(continued_runtime->pending_hub_rule_decisions(32).empty() &&
            continued_state->compact_rule_intent_stream(),
            "completed continued-arrival batch compacts from selected exact state");
    const auto continued_compacted=continued_state->selected_intent_reference();
    require(continued_compacted && continued_compacted->bytes==0 &&
            continued_compacted->records==0 && continued_state->rule_intent_index_bytes()==0,
            "second lifecycle cycle reclaims completed stream payload and index allocation");
    const auto catchup_cycle_us=static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-catchup_cycle_started).count());
    const auto catchup_intents_per_second=catchup_cycle_us==0 ? 0ULL :
        80000000ULL/catchup_cycle_us;
    std::cout<<"WP1_CLOUDSYNC_INTENT_CATCHUP batches=10 max_per_pass=8 initial=40 ";
    std::cout<<"early_arrivals=8 ongoing_arrivals_during_four_passes=32 "
             <<"submitted=80 committed=80 effects=80 fifo=PASS restart=PASS "
             <<"cycle_elapsed_us="<<catchup_cycle_us<<' '
             <<"cycle_intents_per_second="<<catchup_intents_per_second
             <<' '<<"measurement=host_in_process_no_network\n";

    RuntimeStateStore refill_state(disk,crypto,key);
    refill_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime refill_runtime(32,backend);
    refill_runtime.bind_runtime_state(refill_state);
    require(refill_runtime.restore_from_journal() &&
            refill_runtime.pending_hub_rule_decisions(32).empty(),
            "repeatedly compacted stream recovers empty before refill");
    refill_runtime.authorize_node("room1",42,true);
    std::vector<gs::hub::HubRuleDecisionIntent> refill_intents;
    for(unsigned n=121;n<=128;++n)
        refill_intents.push_back(admit_source_intent(refill_runtime,n));
    const auto refill_window=refill_runtime.pending_hub_rule_decisions(32);
    require(refill_window.size()==refill_intents.size() &&
            std::equal(refill_window.begin(),refill_window.end(),refill_intents.begin(),same_intent),
            "stream accepts and orders new obligations after repeated completion and compaction");
    for(const auto& intent:refill_intents) complete_source_intent(refill_runtime,intent);
    require(refill_runtime.pending_hub_rule_decisions(32).empty() &&
            refill_state.compact_rule_intent_stream(),
            "refilled obligations complete and compact without stale prior-cycle state");
    RuntimeStateStore final_state(disk,crypto,key);
    final_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime final_runtime(32,backend);
    final_runtime.bind_runtime_state(final_state);
    require(final_runtime.restore_from_journal() &&
            final_runtime.pending_hub_rule_decisions(32).empty(),
            "third recovery preserves the exact empty selected intent population");
    std::cout << "WP1_INTENT_REPEATED_LIFECYCLE cycles=3 initial=40 catchup=40 arrivals_during_catchup=8 refill=8 exact_source_committed=YES duplicate_receipts=REJECTED recovery=PASS\n";
    std::cout << "WP1_INTENT_COMPACTION PASS completed=40 bytes_before="
              << stream_before_compaction->bytes << " bytes_after=" << stream_after_compaction->bytes
              << " index_before=" << index_before_compaction << " index_after=" << index_after_compaction
              << " exact_backend_replay=required duplicate_source_replay=blocked\n";
}

void selected_multi_rule_alert_test() {
    const auto same_intent=[](const gs::hub::HubRuleDecisionIntent& left,
                              const gs::hub::HubRuleDecisionIntent& right) {
        return left.decision_id()==right.decision_id() &&
            left.origin_binding()==right.origin_binding() &&
            gs::hub::HubRuleDecisionRequest{left.decision,left.decided_at,left.source_event_key}.json_body()==
            gs::hub::HubRuleDecisionRequest{right.decision,right.decided_at,right.source_event_key}.json_body();
    };
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    CapacityFiles disk(4U*1024U*1024U);
    gs::hub::storage::LifecycleCapacity budget;
    OutboxLimits limits;
    limits.completion_escrow_enabled=true;
    limits.protected_completion_bytes=51200;
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,"multi-rule stream outbox starts empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"multi-rule stream runtime recovers");
    runtime.authorize_node("room1",42,true);

    // Supported overlapping policy windows deliberately exercise every rule
    // output that can coincide on one Motion plus the independently timed
    // inactivity output. The source has no mutual-exclusion validation for
    // these separate rule windows or location values.
    gs::ActivityRuleConfig rules;
    rules.morning_start_minute=0;
    rules.morning_end_minute=60;
    rules.morning_sequence_window_seconds=3600;
    rules.morning_sequence_strict_order=true;
    rules.morning_steps={{"bathroom",true,true}};
    rules.night_start_minute=0;
    rules.night_end_minute=60;
    rules.night_bathroom_location="bathroom";
    rules.night_common_location="bathroom";
    rules.night_bathroom_visit_threshold=0;
    rules.night_common_visit_threshold=0;
    rules.night_visit_merge_seconds=0;
    rules.daytime_start_minute=0;
    rules.daytime_end_minute=60;
    rules.daytime_inactivity_seconds=300;
    runtime.configure_activity_rules(rules);
    require(runtime.enable_rule_intent_stream({1024U*1024U,256U*1024U}),
            "multi-rule fixture selects candidate stream");
    const gs::hub::CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    auto source=event(1);
    source.kind=gs::EventKind::Motion;
    source.location="bathroom";
    source.occurred_at=1000;
    source.received_at=1000;
    require(runtime.radio_callback(source),"multi-rule source event queues");
    const auto applied=runtime.run_state_once(10,&authority);
    require(applied && applied->ack==gs::AckClass::Durable &&
            applied->rule_signals.size()==3,
            "one Motion selects morning completion and both overlapping night concerns");
    const auto after_event=runtime.pending_hub_rule_decisions(32);
    require(after_event.size()==3 &&
            std::all_of(after_event.begin(),after_event.end(),[&](const auto& intent) {
                return intent.source_event_key==source.key.str() &&
                    intent.origin_binding()==authority;
            }),"multi-rule batch retains source EventKey and original authority");
    std::set<std::string> kinds;
    for(const auto& intent:after_event) kinds.insert(std::to_string(static_cast<int>(intent.decision.kind)));
    require(after_event[0].decision.kind==gs::RuleSignalKind::MorningRoutineCompleted &&
            after_event[1].decision.kind==gs::RuleSignalKind::UnusualNightBathroomActivity &&
            after_event[2].decision.kind==gs::RuleSignalKind::UnusualNightCommonActivity &&
            kinds.size()==3,"multi-rule source outputs retain deterministic exact order");

    require(runtime.observe_authenticated_contact("room1",42,1300000,1300),
            "trusted covered contact refreshes before timer evaluation");
    const auto timer=runtime.activity_timers(1300,10,true,&authority);
    require(timer.size()==1 && timer.front().kind==gs::RuleSignalKind::DaytimeInactivity,
            "the same source anchor creates its independent daytime timer decision");
    const auto selected=runtime.pending_hub_rule_decisions(32);
    require(selected.size()==4 && selected.back().decision.kind==gs::RuleSignalKind::DaytimeInactivity &&
            selected.back().source_event_key==source.key.str() &&
            selected.back().origin_binding()==authority,
            "source-anchored daytime timer retains the exact activity EventKey");
    const auto reference=state.selected_intent_reference();
    const auto selected_index_bytes=state.rule_intent_index_bytes();
    const auto exact_completion_bytes=selected.size()*
        gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
    require(reference && selected_index_bytes>0 && budget.future_intent_completion_bytes &&
            *budget.future_intent_completion_bytes==exact_completion_bytes &&
            budget.intent_completion_workspace()==
                gs::hub::storage::LifecycleCapacity::rounded(reference->bytes+exact_completion_bytes)-
                gs::hub::storage::LifecycleCapacity::rounded(reference->bytes),
            "all four selected intents hold exact future completion escrow");

    RuntimeStateStore recovered_state(disk,crypto,key);
    recovered_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime recovered(32,backend);
    recovered.bind_runtime_state(recovered_state);
    require(recovered.restore_from_journal(),"multi-rule stream recovery succeeds");
    const auto after_restart=recovered.pending_hub_rule_decisions(32);
    require(after_restart.size()==selected.size() &&
            std::equal(selected.begin(),selected.end(),after_restart.begin(),same_intent) &&
            recovered_state.rule_intent_index_bytes()==selected_index_bytes,
            "multi-rule and timer-only exact payload order survives restart");
    const gs::hub::HubRuleDecisionReceipt wrong{selected.front().decision_id(),
        authority.home_id,"Hub-B",authority.ownership_epoch};
    require(!recovered.acknowledge_hub_rule_decision(wrong) &&
            recovered.pending_hub_rule_decisions(32).size()==selected.size(),
            "wrong-authority completion cannot release a selected intent");
    struct RuntimeAuthority final : gs::hub::CloudRuntimeAuthorityProvider {
        gs::hub::CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(gs::hub::CloudAuthorityBinding& out) override {
            out=binding;return true;
        }
        bool original_event_owned(const gs::DomainEvent&,
                const gs::hub::CloudAuthorityBinding& current) override {
            return current==binding;
        }
        bool trusted_hub_time(gs::Milliseconds,
                gs::hub::TrustedHubTimeSnapshot&) override { return false; }
        bool active_nodes(const gs::hub::CloudAuthorityBinding&,
                std::vector<gs::hub::CloudNodeEnrollment>& out) override {
            out.clear();return true;
        }
    } provider;
    struct IntentTransport final : gs::hub::CloudBackendTransport {
        std::map<std::string,std::string> committed;
        std::vector<std::string> order;
        unsigned effects{0};
        bool lose_next_reply{false};
        gs::hub::BackendCommitReply submit(
                const gs::hub::BackendCommitRequest&) override { return {}; }
        gs::hub::HubRuleDecisionReply submit_hub_rule_decision(
                const gs::hub::CloudAuthorityBinding&,
                const gs::hub::HubRuleDecisionRequest& request) override {
            const auto id=request.decision_id();
            const auto body=request.json_body();
            if(id.empty() || body.empty())
                return {gs::hub::HubRuleDecisionReplyStatus::InvalidResponse,false};
            order.push_back(id);
            const auto found=committed.find(id);
            if(found!=committed.end() && found->second!=body)
                return {gs::hub::HubRuleDecisionReplyStatus::Conflict,false};
            const bool duplicate=found!=committed.end();
            if(!duplicate) {
                committed.emplace(id,body);
                ++effects;
            }
            if(lose_next_reply) {
                lose_next_reply=false;
                return {gs::hub::HubRuleDecisionReplyStatus::TransientFailure,duplicate};
            }
            return {gs::hub::HubRuleDecisionReplyStatus::Committed,duplicate};
        }
    } transport;
    gs::hub::CloudRuntimeAuthoritySource cloud_authority(provider);
    gs::hub::CloudSyncWorker worker(recovered.journal(),recovered,cloud_authority,transport);
    require(worker.refresh_hub_rule_decision_snapshot(),
            "mixed multi-rule CloudSync snapshot refreshes before source COMMITTED");
    const auto blocked=worker.run_hub_rule_decision_once(true,1000,2);
    require(blocked.state==gs::hub::CloudWorkerState::Ready &&
            blocked.submitted==0 && blocked.completed==0 &&
            blocked.waiting_for_source_commit==selected.size() && transport.order.empty(),
            "all overlapping source-backed decisions wait for their exact source COMMITTED");
    require(outbox.mark_backend_completed(source.key.str()) &&
            recovered.rule_decision_source_committed(source.key.str()),
            "synthetic exact source COMMITTED is selected before mixed decision publication");
    const auto publish_batch=[&](gs::hub::CloudSyncWorker& current_worker,
            gs::hub::HubRuntime& owner,std::size_t expected_submitted,
            std::size_t expected_completed,gs::Milliseconds now) {
        require(current_worker.refresh_hub_rule_decision_snapshot(),
                "mixed CloudSync backlog snapshot refreshes before bounded pass");
        const auto result=current_worker.run_hub_rule_decision_once(true,now,2);
        require(result.state==gs::hub::CloudWorkerState::Ready &&
                result.submitted==expected_submitted && result.completed==expected_completed &&
                result.waiting_for_source_commit==0,
                "mixed CloudSync worker respects its two-item publication batch");
        std::vector<gs::hub::HubRuleDecisionReceipt> receipts;
        require(current_worker.take_hub_rule_decision_receipts(receipts) &&
                receipts.size()==expected_completed,
                "mixed worker returns exactly its authenticated COMMITTED receipts");
        for(const auto& receipt:receipts) {
            require(owner.acknowledge_hub_rule_decision(receipt),
                    "matching exact mixed COMMITTED receipt selects completion");
            current_worker.finish_hub_rule_decision_receipt(receipt,true);
        }
    };
    transport.lose_next_reply=true;
    publish_batch(worker,recovered,2,1,1001);
    const auto after_lost_reply=recovered.pending_hub_rule_decisions(32);
    require(after_lost_reply.size()==3 &&
            after_lost_reply.front().decision_id()==selected.front().decision_id() &&
            budget.future_intent_completion_bytes &&
            *budget.future_intent_completion_bytes==exact_completion_bytes-
                gs::hub::storage::RuleIntentLedger::completion_frame_bytes &&
            transport.effects==2,
            "lost backend response leaves one exact intent and escrow while effect remains idempotent");

    recovered.authorize_node("room1",42,true);
    auto later_door=event(2);
    later_door.kind=gs::EventKind::DoorOpen;
    later_door.occurred_at=1400;
    later_door.received_at=1400;
    later_door.monotonic_ms=1400000;
    require(recovered.radio_callback(later_door),
            "new door observation enters while mixed output catch-up remains pending");
    // local_minute is a trusted household minute-of-day, not receipt time.
    // Minute 100 is inside the default 60..300 quiet-hours window above.
    const auto door_result=recovered.run_state_once(100,&authority);
    if (!door_result || door_result->ack!=gs::AckClass::Durable ||
        door_result->rule_signals.size()!=1 ||
        door_result->rule_signals.front().kind!=gs::RuleSignalKind::UnexpectedDoorOpen) {
        std::cout << "WP1_INTENT_LIVE_ARRIVAL_DIAGNOSTIC ack="
                  << (door_result ? static_cast<unsigned>(door_result->ack) : 255U)
                  << " signals=" << (door_result ? door_result->rule_signals.size() : 0U)
                  << " minute=100 expected=quiet_hours_UNEXPECTED_DOOR_OPEN\n";
    }
    require(door_result && door_result->ack==gs::AckClass::Durable &&
            door_result->rule_signals.size()==1 &&
            door_result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
            "new DoorOpen selects its own exact rule decision behind older mixed intents");
    gs::hub::HubRuleDecisionIntent later_intent;
    later_intent.decision=door_result->rule_signals.front();
    later_intent.decided_at=later_door.received_at;
    later_intent.source_event_key=later_door.key.str();
    later_intent.origin_home_id=authority.home_id;
    later_intent.origin_hub_device_id=authority.hub_device_id;
    later_intent.origin_ownership_epoch=authority.ownership_epoch;
    require(outbox.mark_backend_completed(later_door.key.str()) &&
            recovered.rule_decision_source_committed(later_door.key.str()),
            "new door source has exact selected COMMITTED before publication");
    auto expected_backlog=std::vector<gs::hub::HubRuleDecisionIntent>{
        selected[0],selected[2],selected[3],later_intent};
    auto pending=recovered.pending_hub_rule_decisions(32);
    require(pending.size()==expected_backlog.size() &&
            std::equal(pending.begin(),pending.end(),expected_backlog.begin(),same_intent),
            "live mixed-class arrival appends after the older unresolved decisions");

    RuntimeStateStore continued_state(disk,crypto,key);
    continued_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime continued(32,backend);
    continued.bind_runtime_state(continued_state);
    require(continued.restore_from_journal(),
            "mixed old decisions and live door arrival survive restart before catch-up");
    pending=continued.pending_hub_rule_decisions(32);
    require(pending.size()==expected_backlog.size() &&
            std::equal(pending.begin(),pending.end(),expected_backlog.begin(),same_intent),
            "restart retains exact mixed FIFO payload and authority");
    gs::hub::CloudSyncWorker continued_worker(continued.journal(),continued,
        cloud_authority,transport);
    publish_batch(continued_worker,continued,2,2,2001);
    publish_batch(continued_worker,continued,2,2,2002);
    require(continued.pending_hub_rule_decisions(32).empty() &&
            transport.order.size()==6 && transport.committed.size()==5 &&
            transport.effects==5,
            "mixed catch-up retries lost reply and completes every decision effect once");
    require(transport.order[0]==selected[0].decision_id() &&
            transport.order[1]==selected[1].decision_id() &&
            transport.order[2]==selected[0].decision_id() &&
            transport.order[3]==selected[2].decision_id() &&
            transport.order[4]==selected[3].decision_id() &&
            transport.order[5]==later_intent.decision_id(),
            "lost-reply retry preserves exact stable ID body and FIFO catch-up order");
    std::cout << "WP1_INTENT_MULTI_RULE PASS immediate=3 timer_only=1 exact_restart=PASS "
              << "selected_bytes=" << reference->bytes
              << " index_bytes=" << selected_index_bytes
              << " future_completion_bytes=" << *budget.future_intent_completion_bytes
              << " cloud_batches=3 max_batch=2 initial_mixed=4 live_door=1 attempts=6 "
              << "lost_reply=1 idempotent_retry=PASS unique_effects=5 fifo=PASS recovery=PASS\n";
}

void selected_intent_source_commit_gate_test() {
    struct Authority final : gs::hub::CloudRuntimeAuthorityProvider {
        gs::hub::CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(gs::hub::CloudAuthorityBinding& out) override {
            out=binding;return true;
        }
        bool original_event_owned(const gs::DomainEvent&,
                                  const gs::hub::CloudAuthorityBinding&) override { return true; }
        bool trusted_hub_time(gs::Milliseconds,
                              gs::hub::TrustedHubTimeSnapshot&) override { return false; }
        bool active_nodes(const gs::hub::CloudAuthorityBinding&,
                          std::vector<gs::hub::CloudNodeEnrollment>& out) override {
            out.clear();return true;
        }
    } provider;
    struct Transport final : gs::hub::CloudBackendTransport {
        std::size_t calls{0};
        std::string source_key;
        gs::hub::BackendCommitReply submit(const gs::hub::BackendCommitRequest&) override {
            return {};
        }
        gs::hub::HubRuleDecisionReply submit_hub_rule_decision(
                const gs::hub::CloudAuthorityBinding&,
                const gs::hub::HubRuleDecisionRequest& request) override {
            ++calls;source_key=request.source_event_key;
            return {gs::hub::HubRuleDecisionReplyStatus::Committed,false};
        }
    } transport;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    CapacityFiles disk(4U*1024U*1024U);
    gs::hub::storage::LifecycleCapacity budget;
    OutboxLimits limits;limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true; // Synthetic eligible proof oracle below.
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key);
    outbox.bind_lifecycle_capacity(budget);state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,"source-gate outbox opens");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"source-gate runtime restores");
    runtime.authorize_node("room1",42,true);
    gs::ActivityRuleConfig rules;runtime.configure_activity_rules(rules);
    require(runtime.enable_rule_intent_stream({1024U*1024U,256U*1024U}),
            "source-gate fixture selects bounded candidate stream");
    auto source=event(1);source.kind=gs::EventKind::DoorOpen;
    require(runtime.radio_callback(source),"source-backed intent event queues");
    const auto admitted=runtime.run_state_once(100,&provider.binding);
    require(admitted && admitted->ack==gs::AckClass::Durable &&
            admitted->rule_signals.size()==1,
            "source-backed intent and original event are selected atomically");
    const auto pending=runtime.pending_hub_rule_decisions(32);
    require(pending.size()==1 && pending.front().source_event_key==source.key.str(),
            "rule intent records its exact source EventKey");
    require(runtime.has_pending_hub_rule_decision_for_source(source.key.str()),
            "unresolved source-backed intent protects its source event from reclamation");

    gs::hub::CloudRuntimeAuthoritySource authority(provider);
    gs::hub::CloudSyncWorker worker(runtime.journal(),runtime,authority,transport);
    require(worker.refresh_hub_rule_decision_snapshot(),"source-gate intent snapshot refreshes");
    const auto waiting=worker.run_hub_rule_decision_once(true,0,2);
    require(waiting.state==gs::hub::CloudWorkerState::Ready &&
            waiting.waiting_for_source_commit==1 && waiting.submitted==0 && transport.calls==0 &&
            runtime.pending_hub_rule_decisions(32).size()==1,
            "source-backed decision waits while original event is not backend COMMITTED");

    // This fixture writes the exact synthetic completion locally. It proves
    // ordering only; it is not physical or backend delivery evidence.
    require(outbox.mark_backend_completed(source.key.str()),
            "synthetic exact event COMMITTED evidence is selected");
    require(runtime.has_pending_hub_rule_decision_for_source(source.key.str()),
            "source COMMITTED alone does not release source-body retention");
    struct RetirementProbe { gs::hub::HubRuntime* runtime; } retirement{&runtime};
    gs::hub::storage::RetirementAuthorization authorization;
    authorization.checkpoint_boundary=1;
    authorization.authenticated_report_generation=1;
    authorization.authenticated_report_digest[0]=0x5a;
    authorization.post_sync_retention_satisfied=true;
    authorization.context=&retirement;
    authorization.authority_current=[](void* opaque) {
        return static_cast<RetirementProbe*>(opaque)->runtime!=nullptr;
    };
    authorization.node_retired=[](void* opaque,std::uint64_t,const std::string& key,
                                  const Bytes&) {
        return !static_cast<RetirementProbe*>(opaque)->runtime->
            has_pending_hub_rule_decision_for_source(key);
    };
    gs::hub::storage::BodyCompactionStats protected_stats;
    require(outbox.compact_event_bodies(authorization,protected_stats)==
                gs::hub::storage::ReclaimResult::NoRecords && outbox.record_count()==1,
            "eligible body compaction retains source while its selected intent is pending");

    RuntimeStateStore recovered_state(disk,crypto,key);
    gs::hub::HubRuntime recovered_runtime(32,backend);
    recovered_runtime.bind_runtime_state(recovered_state);
    require(recovered_runtime.restore_from_journal() &&
            recovered_runtime.rule_decision_source_committed(source.key.str()) &&
            recovered_runtime.has_pending_hub_rule_decision_for_source(source.key.str()),
            "restart preserves exact source COMMITTED and pending decision dependency");
    gs::hub::CloudSyncWorker recovered_worker(recovered_runtime.journal(),recovered_runtime,
                                               authority,transport);
    require(recovered_worker.refresh_hub_rule_decision_snapshot(),
            "recovered source-backed intent snapshot refreshes");
    const auto published=recovered_worker.run_hub_rule_decision_once(true,1,2);
    require(published.state==gs::hub::CloudWorkerState::Ready && published.submitted==1 &&
            published.completed==1 && published.waiting_for_source_commit==0 &&
            transport.calls==1 && transport.source_key==source.key.str(),
            "rule publication follows exact source event COMMITTED evidence");
    std::vector<gs::hub::HubRuleDecisionReceipt> receipts;
    require(recovered_worker.take_hub_rule_decision_receipts(receipts) && receipts.size()==1 &&
            recovered_runtime.acknowledge_hub_rule_decision(receipts.front()),
            "exact decision COMMITTED receipt durably completes source-backed intent");
    recovered_worker.finish_hub_rule_decision_receipt(receipts.front(),true);
    require(recovered_runtime.pending_hub_rule_decisions(32).empty() &&
            !recovered_runtime.has_pending_hub_rule_decision_for_source(source.key.str()),
            "completed source-backed intent no longer occupies pending window");
    retirement.runtime=&recovered_runtime;
    gs::hub::storage::BodyCompactionStats released_stats;
    const auto released_result=outbox.compact_event_bodies(authorization,released_stats);
    if (released_result!=gs::hub::storage::ReclaimResult::Reclaimed ||
        released_stats.retired_records!=1 || outbox.record_count()!=0)
        std::cout << "WP1_SOURCE_RECLAIM_DIAGNOSTIC result="
                  << static_cast<unsigned>(released_result)
                  << " retired=" << released_stats.retired_records
                  << " retained=" << released_stats.retained_records
                  << " published_highwater=" << outbox.record_count()
                  << " body_boundary=" << outbox.body_retirement_boundary() << '\n';
    require(released_result==gs::hub::storage::ReclaimResult::Reclaimed &&
            released_stats.retired_records==1 && released_stats.retained_records==0 &&
            outbox.record_count()==1 && outbox.body_retirement_boundary()==1,
            "source body becomes reclaimable after dependent intent completion is selected");

    rules.post_door_inactivity_enabled=true;
    rules.post_door_inactivity_seconds=1;
    recovered_runtime.configure_activity_rules(rules);
    recovered_runtime.authorize_node("room1",42,true);
    auto closed=event(2);closed.kind=gs::EventKind::DoorClosed;
    require(recovered_runtime.radio_callback(closed),"post-door close event queues");
    const auto close_result=recovered_runtime.run_state_once(102,&provider.binding);
    require(close_result && close_result->ack==gs::AckClass::Durable,
            "post-door source event is durably selected");
    require(recovered_runtime.observe_authenticated_contact("room1",42,104000,104),
            "post-door timer uses covered authenticated observation context");
    const auto post_door=recovered_runtime.activity_timers(104,600,true,&provider.binding);
    const auto after_post_door=recovered_runtime.pending_hub_rule_decisions(32);
    require(post_door.size()==1 && post_door.front().kind==gs::RuleSignalKind::PostDoorInactivity &&
            after_post_door.size()==1 &&
            after_post_door.front().source_event_key==closed.key.str(),
            "post-door timer decision retains its exact DoorClosed source EventKey");
    std::cout << "WP1_SOURCE_COMMITTED_GATE PASS waited=1 submitted_after_source_commit=1 "
                 "source_retained_until_decision_completion=YES post_door_anchor=PASS "
                 "synthetic_backend_receipt_only=YES\n";
}

void semantic_repeated_outage_transition_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    const CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.segment_bytes=64U*1024U;
    limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true;
    limits.semantic_retirement_enabled=true;
    limits.protected_completion_bytes=32U*1024U;
    limits.filesystem_workspace_bytes=128U*1024U;
    LifecycleCapacity budget;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    RuntimeStateStore state(files,crypto,key,true);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,
            "semantic outage transition starts with an empty durable outbox");
    OutboxJournalBackend backend(outbox);
    HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal() &&
            runtime.enable_rule_intent_stream({512U*1024U,64U*1024U},true),
            "semantic outage transition selects the candidate root");

    struct Node final {
        std::string id;
        std::string physical;
        std::array<std::uint8_t,32> owner{};
        std::uint64_t sequence{0};
    };
    std::array<Node,3> nodes{{{"room1","device-room1"},
                              {"room2","device-room2"},
                              {"room3","device-room3"}}};
    for(std::size_t i=0;i<nodes.size();++i) {
        nodes[i].owner.fill(static_cast<std::uint8_t>(0x41U+i));
        runtime.authorize_node(nodes[i].id,42,true);
    }
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;
    rules.quiet_start_minute=0;
    rules.quiet_end_minute=1439;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=false;
    rules.post_door_inactivity_enabled=false;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    runtime.configure_activity_rules(rules);

    std::map<std::string,std::string> exact_backend_results;
    std::size_t caregiver_effects=0;
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(CloudAuthorityBinding& out) override { out=binding;return true; }
        bool original_event_owned(const gs::DomainEvent&,
                                  const CloudAuthorityBinding& current) override {
            return current==binding;
        }
    } current_authority;
    struct ResultTransport final : CloudBackendTransport {
        RuntimeStateStore& state;
        HubRuntime& runtime;
        std::map<std::string,std::string>& results;
        std::size_t& effects;
        ResultTransport(RuntimeStateStore& store,HubRuntime& owner,
                        std::map<std::string,std::string>& committed,std::size_t& visible)
            : state(store),runtime(owner),results(committed),effects(visible) {}
        BackendCommitReply submit(const BackendCommitRequest&) override { return {}; }
        HubRuleDecisionReply submit_host_semantic_hub_rule_decision(
                const CloudAuthorityBinding& binding,
                const HostSemanticHubRuleDecisionRequest& request) override {
            if(request.version!=1 || !request.local_completion ||
               request.local_completion->selected_decision_id!=request.decision.decision_id() ||
               request.local_completion->decision_authority.home_id!=binding.home_id ||
               request.local_completion->decision_authority.hub_device_id!=binding.hub_device_id ||
               request.local_completion->decision_authority.ownership_epoch!=binding.ownership_epoch ||
               !state.verify_host_semantic_local_completion_proof(*request.local_completion))
                return {};
            const auto pending=runtime.pending_hub_rule_decisions(32);
            const auto match=std::find_if(pending.begin(),pending.end(),[&](const auto& intent) {
                return intent.decision_id()==request.decision.decision_id() &&
                    HubRuleDecisionRequest{intent.decision,intent.decided_at,
                        intent.source_event_key}.json_body()==request.decision.json_body();
            });
            if(match==pending.end()) return {};
            const auto id=request.decision.decision_id();
            const auto body=request.decision.json_body();
            const auto found=results.find(id);
            if(found!=results.end() && found->second!=body)
                return {HubRuleDecisionReplyStatus::Conflict,false};
            if(found==results.end()) {
                results.emplace(id,body);
                ++effects;
            }
            return {HubRuleDecisionReplyStatus::Committed,found!=results.end()};
        }
    };

    const auto accept_open=[&](HubRuntime& owner,std::size_t slot,gs::EpochSeconds at) {
        auto message=make_message(++nodes[slot].sequence);
        message.node_id=nodes[slot].id;
        message.event_type=gs::EventKind::DoorOpen;
        message.sensor_type=gs::SensorType::Reed;
        message.location="entry";
        message.occurred_at=at;
        message.monotonic_ms=static_cast<gs::Milliseconds>(nodes[slot].sequence)*1000U;
        require(owner.observe_authenticated_contact(nodes[slot].id,42,
                    static_cast<std::uint64_t>(at)*1000U,at),
                "simulated online source establishes authenticated coverage");
        const bool queued=owner.authenticated_radio_message_callback(message,nodes[slot].id,
            nodes[slot].physical,42,at,static_cast<std::uint64_t>(message.monotonic_ms),
            static_cast<std::uint8_t>(slot),9,nodes[slot].owner);
        if(!queued) std::cerr<<"WP1_SEMANTIC_OUTAGE_QUEUE_REFUSAL slot="<<slot
            <<" sequence="<<nodes[slot].sequence
            <<" valid="<<gs::valid_node_message(message)
            <<" admission_open="<<owner.durable_admission_open()
            <<" source="<<message.node_id<<" session="<<message.session_id
            <<" transport_session=42 generation=9\n";
        require(queued,
                "accepted outage event enters through authenticated Node ownership");
        const auto result=owner.run_state_once(600,&authority);
        require(result && result->ack==gs::AckClass::Durable && result->state_changed &&
                result->rule_signals.size()==1 &&
                result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                "each outage open selects one exact independent concern");
        return std::make_pair(message,result->key.str());
    };

    auto first_open=accept_open(runtime,0,1800001000);
    auto second_open=accept_open(runtime,1,1800001001);
    require(runtime.pending_hub_rule_decisions(32).size()==2,
            "first outage retains two accepted results while backend is unavailable");

    durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch=7;
    snapshot.generation=1;
    snapshot.occupancy_mask=0x07U;
    for(std::size_t i=0;i<nodes.size();++i) {
        auto& report=snapshot.nodes[i];
        report.binding_digest=nodes[i].owner;
        report.enrollment_generation=9;
        report.report_generation=1;
        report.report_hmac.fill(static_cast<std::uint8_t>(0x61U+i));
        report.current_origin_session=42;
        report.durable_admission_highwater=nodes[i].sequence;
    }
    durable::RetirementSnapshotReference report_reference;
    report_reference.bank=1;
    report_reference.generation=1;
    report_reference.digest.fill(0x71);
    require(outbox.publish_replay_fence(7,report_reference,outbox.record_count()) &&
            runtime.bind_replay_fence(snapshot,7,report_reference,outbox),
            "first outage binds the exact three-source Node retirement snapshot");
    BodyCompactionStats first_compaction;
    require(runtime.compact_semantic_input_bodies(outbox,authority,first_compaction)==
                ReclaimResult::Reclaimed && first_compaction.retired_records==2 &&
            runtime.pending_hub_rule_decisions(32).size()==2,
            "first outage retires both eligible bodies while retaining independent results");

    ResultTransport first_transport(state,runtime,exact_backend_results,caregiver_effects);
    CloudSyncWorker first_worker(runtime.journal(),runtime,current_authority,first_transport);
    require(first_worker.refresh_hub_rule_decision_snapshot(),
            "partial backend recovery snapshots selected semantic results");
    const auto partial=first_worker.run_host_semantic_hub_rule_decision_once(true,0,1);
    std::vector<HubRuleDecisionReceipt> partial_receipts;
    require(partial.submitted==1 && partial.completed==1 && caregiver_effects==1 &&
            first_worker.take_hub_rule_decision_receipts(partial_receipts) &&
            partial_receipts.size()==1 &&
            runtime.acknowledge_hub_rule_decision(partial_receipts.front()),
            "first recovery drains exactly one backend result with its exact COMMITTED receipt");
    first_worker.finish_hub_rule_decision_receipt(partial_receipts.front(),true);
    const auto first_pending=runtime.pending_hub_rule_decisions(32);
    require(first_pending.size()==1 && first_pending.front().decision_id()!=
                partial_receipts.front().decision_id && exact_backend_results.size()==1,
            "partial drain leaves one selected obligation for the next outage");

    LifecycleCapacity second_budget;
    DurableEventOutbox second_outbox(segments,crypto,key,limits);
    RuntimeStateStore second_state(files,crypto,key,true);
    second_outbox.bind_lifecycle_capacity(second_budget);
    second_state.bind_lifecycle_capacity(second_budget);
    require(second_outbox.recover()==OutboxRecovery::Ready &&
            second_state.recover(second_outbox.record_count()),
            "restart between outages reconstructs outbox, identities and semantic root");
    OutboxJournalBackend second_backend(second_outbox);
    HubRuntime second_runtime(32,second_backend);
    second_runtime.bind_runtime_state(second_state);
    require(second_runtime.restore_from_journal() &&
            second_runtime.bind_replay_fence(snapshot,7,report_reference,second_outbox) &&
            second_runtime.pending_hub_rule_decisions(32).size()==1,
            "restart preserves the exact unresolved prior-outage result");
    for(std::size_t i=0;i<nodes.size();++i) {
        second_runtime.authorize_node(nodes[i].id,42,true);
        require(second_runtime.observe_authenticated_contact(nodes[i].id,42,
                    1800001032000ULL,1800001032),
                "recovered Node coverage remains explicit before timer evaluation");
    }
    const auto timer=second_runtime.activity_timers(1800001032,600,true,&authority);
    require(timer.size()==1 && timer.front().kind==gs::RuleSignalKind::DoorLeftOpen &&
            timer.front().stable_key=="door-left-open:"+first_open.second,
            "second outage evaluates the retired first input's durable door timer anchor");
    auto third_open=accept_open(second_runtime,2,1800001033);
    const auto after_second_outage=second_runtime.pending_hub_rule_decisions(32);
    require(after_second_outage.size()==3,
            "second outage retains prior concern, timer and continuing-arrival concern");

    snapshot.generation=2;
    snapshot.occupancy_mask=0x07U;
    report_reference.bank=0;
    report_reference.generation=2;
    report_reference.digest.fill(0x72);
    for(std::size_t i=0;i<nodes.size();++i) {
        auto& report=snapshot.nodes[i];
        report.report_generation=2;
        report.report_hmac.fill(static_cast<std::uint8_t>(0x72U+i));
        report.durable_admission_highwater=nodes[i].sequence;
    }
    require(second_outbox.publish_replay_fence(7,report_reference,second_outbox.record_count()) &&
            second_runtime.bind_replay_fence(snapshot,7,report_reference,second_outbox),
            "second outage publishes a newer exact Node retirement generation");
    BodyCompactionStats second_compaction;
    require(second_runtime.compact_semantic_input_bodies(second_outbox,authority,second_compaction)==
                ReclaimResult::Reclaimed && second_compaction.retired_records==1 &&
            second_runtime.pending_hub_rule_decisions(32).size()==3,
            "second outage retires its new body without retiring accepted result obligations");

    const auto duplicate_before=second_outbox.record_count();
    auto exact_retry=third_open.first;
    require(second_runtime.authenticated_radio_message_callback(exact_retry,nodes[2].id,
                nodes[2].physical,42,*exact_retry.occurred_at,
                static_cast<std::uint64_t>(exact_retry.monotonic_ms),2,9,nodes[2].owner),
            "exact post-retirement Node retry remains admissible for replay checking");
    const auto duplicate=second_runtime.run_state_once(600,&authority);
    require(duplicate && duplicate->ack==gs::AckClass::Durable && !duplicate->state_changed &&
            duplicate->rule_signals.empty() && second_outbox.record_count()==duplicate_before,
            "exact replay after body retirement produces no second durable effect");
    auto conflict=third_open.first;
    conflict.location="changed-after-retirement";
    const bool conflict_queued=second_runtime.authenticated_radio_message_callback(
        conflict,nodes[2].id,nodes[2].physical,42,*conflict.occurred_at,
        static_cast<std::uint64_t>(conflict.monotonic_ms),2,9,nodes[2].owner);
    const auto rejected=conflict_queued
        ? second_runtime.run_state_once(600,&authority) : std::optional<ProcessResult>{};
    require((!conflict_queued || (rejected && rejected->ack==gs::AckClass::Rejected)) &&
            second_runtime.pending_hub_rule_decisions(32).size()==3,
            "conflicting replay after body retirement cannot alter obligations");

    LifecycleCapacity final_budget;
    DurableEventOutbox final_outbox(segments,crypto,key,limits);
    RuntimeStateStore final_state(files,crypto,key,true);
    final_outbox.bind_lifecycle_capacity(final_budget);
    final_state.bind_lifecycle_capacity(final_budget);
    require(final_outbox.recover()==OutboxRecovery::Ready &&
            final_state.recover(final_outbox.record_count()),
            "restart after the second outage reconstructs all selected roots");
    OutboxJournalBackend final_backend(final_outbox);
    HubRuntime final_runtime(32,final_backend);
    final_runtime.bind_runtime_state(final_state);
    require(final_runtime.restore_from_journal() &&
            final_runtime.bind_replay_fence(snapshot,7,report_reference,final_outbox) &&
            final_runtime.pending_hub_rule_decisions(32).size()==3,
            "second restart preserves all unresolved exact result obligations");
    ResultTransport final_transport(final_state,final_runtime,exact_backend_results,caregiver_effects);
    CloudSyncWorker final_worker(final_runtime.journal(),final_runtime,current_authority,final_transport);
    require(final_worker.refresh_hub_rule_decision_snapshot(),
            "backend recovery snapshots the exact carry-in and new results");
    const auto recovered=final_worker.run_host_semantic_hub_rule_decision_once(true,0,8);
    std::vector<HubRuleDecisionReceipt> recovered_receipts;
    require(recovered.submitted==3 && recovered.completed==3 && caregiver_effects==4 &&
            final_worker.take_hub_rule_decision_receipts(recovered_receipts) &&
            recovered_receipts.size()==3,
            "eventual recovery commits each remaining meaningful result exactly once");
    for(const auto& receipt:recovered_receipts) {
        require(final_runtime.acknowledge_hub_rule_decision(receipt),
                "exact backend result receipt completes only its selected obligation");
        final_worker.finish_hub_rule_decision_receipt(receipt,true);
    }
    require(final_runtime.pending_hub_rule_decisions(32).empty() &&
            exact_backend_results.size()==4,
            "repeated outage recovery leaves no missing or duplicate caregiver result");
    bool raw_first_completed=true,raw_second_completed=true,raw_third_completed=true;
    require(final_outbox.backend_completed(first_open.second,raw_first_completed) &&
            final_outbox.backend_completed(second_open.second,raw_second_completed) &&
            final_outbox.backend_completed(third_open.second,raw_third_completed) &&
            !raw_first_completed && !raw_second_completed && !raw_third_completed,
            "semantic result COMMITTED never fabricates raw source-event receipts");
    std::cout<<"WP1_SEMANTIC_REPEATED_OUTAGES PASS inputs=3 retired_bodies=3 "
             <<"prior_carry_in=2 partial_drain=1 timer_after_retirement=1 "
             <<"second_outage_arrivals=1 restarts=2 exact_results=4 raw_receipts=0\n";
}

void mixed_alert_outage_capacity_test() {
    using gs::hub::HubRuleDecisionIntent;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    struct LayoutResult { double mib; std::uint64_t accepted; bool met_burst_envelope; };
    std::vector<LayoutResult> results;
    const gs::hub::CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    constexpr std::uint64_t high_headroom_events=3946;
    constexpr std::uint64_t compound_headroom_events=6358;
    constexpr std::uint64_t compound_with_independent_bursts=6550;
    // The approved envelope ends at 6,550. Continue only the largest
    // synthetic layout after that point to observe its genuine safe refusal
    // boundary; those extra arrivals are characterization, not a product
    // retention requirement.
    constexpr std::uint64_t post_envelope_characterization_limit=8192;
    constexpr std::uint64_t event_spacing_seconds=44;
    const auto add_intents=[&](std::vector<HubRuleDecisionIntent>& ledger,
            const std::vector<gs::RuleSignalDecision>& signals, gs::EpochSeconds decided_at,
            const std::string& event_key) {
        for(const auto& signal:signals) {
            if(!signal.create) continue;
            HubRuleDecisionIntent intent;
            intent.decision=signal;
            intent.decided_at=decided_at;
            intent.source_event_key=event_key;
            if(event_key.empty() && signal.kind==gs::RuleSignalKind::DoorLeftOpen) {
                constexpr char prefix[]="door-left-open:";
                if(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0)
                    intent.source_event_key=signal.stable_key.substr(sizeof(prefix)-1);
            }
            intent.origin_home_id=authority.home_id;
            intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            ledger.push_back(std::move(intent));
        }
    };
    const auto collect_event=[](void* opaque,std::uint64_t,const std::string& id,
                                const Bytes& payload) {
        return static_cast<std::map<std::string,Bytes>*>(opaque)->emplace(id,payload).second;
    };

    const std::vector<std::pair<double,std::uint64_t>> layouts{
        {4.0,4ULL*1024ULL*1024ULL}, {5.0,5ULL*1024ULL*1024ULL},
        {7.0,7ULL*1024ULL*1024ULL}, {7.625,7625ULL*1024ULL*1024ULL/1000ULL}};
    for(const auto& layout:layouts) {
        const auto mib=layout.first;
        CapacityFiles disk(layout.second);
        gs::hub::storage::LifecycleCapacity budget;
        OutboxLimits limits;
        limits.segment_bytes=128U*1024U;
        limits.completion_escrow_enabled=true;
        limits.body_retirement_enabled=true; // Host proof oracle only; no new report writer.
        limits.protected_completion_bytes=51200;
        if(mib>=5.0) limits.filesystem_workspace_bytes=768U*1024U;
        DurableEventOutbox outbox(disk,crypto,key,limits);
        RuntimeStateStore state(disk,crypto,key);
        outbox.bind_lifecycle_capacity(budget);state.bind_lifecycle_capacity(budget);
        require(outbox.recover()==OutboxRecovery::Empty,"mixed-alert outbox starts empty");
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32,backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(),"mixed-alert runtime restores");
        for(unsigned node=0;node<6;++node)
            runtime.authorize_node("room"+std::to_string(node),42,true);
        const auto refresh_coverage=[&](gs::EpochSeconds at) {
            for(unsigned node=0;node<6;++node) {
                const auto id="room"+std::to_string(node);
                require(runtime.observe_authenticated_contact(id,42,
                    static_cast<std::uint64_t>(at)*1000U,at),
                    "all six required nodes retain explicit covered contact");
            }
        };

        gs::ActivityRuleConfig rules;
        rules.quiet_start_minute=0;rules.quiet_end_minute=1439;
        rules.door_open_timeout_seconds=30;
        rules.daytime_inactivity_enabled=false;
        rules.morning_start_minute=0;rules.morning_end_minute=1439;
        rules.morning_sequence_window_seconds=1;
        rules.morning_sequence_strict_order=true;
        rules.morning_steps={{"bathroom",true,true}};
        rules.night_start_minute=0;rules.night_end_minute=1439;
        rules.night_bathroom_location="bathroom";
        rules.night_common_location="bathroom";
        rules.night_bathroom_visit_threshold=0;
        rules.night_common_visit_threshold=0;
        rules.night_visit_merge_seconds=1;
        rules.post_door_inactivity_enabled=false;
        runtime.configure_activity_rules(rules);

        std::array<std::uint64_t,6> next_sequence{};
        std::map<std::string,Bytes> expected_events;
        std::vector<HubRuleDecisionIntent> expected_intents;
        gs::EpochSeconds now=1000000;
        for(unsigned ordinal=0;ordinal<32;++ordinal) {
            const auto node=ordinal%6;
            auto value=event(++next_sequence[node]);
            value.key.source_id="room"+std::to_string(node);
            value.key.physical_device_id="device-room"+std::to_string(node);
            value.kind=gs::EventKind::DoorOpen;
            value.location="door";
            value.occurred_at=now+event_spacing_seconds;
            value.received_at=value.occurred_at;
            value.monotonic_ms=static_cast<gs::Milliseconds>(value.occurred_at)*1000;
            now=value.occurred_at;
            refresh_coverage(now);
            Bytes encoded;
            require(gs::hub::HubJournal::encode_event_payload(value,encoded),
                    "legacy carry-in event encodes exactly");
            expected_events.emplace(value.key.str(),encoded);
            require(runtime.radio_callback(value),"legacy alert carry-in queues");
            const auto result=runtime.run_state_once(120,&authority);
            require(result && result->ack==gs::AckClass::Durable &&
                    result->rule_signals.size()==1 &&
                    result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                    "32 accepted legacy alert obligations remain durable");
            add_intents(expected_intents,result->rule_signals,value.received_at,value.key.str());
        }
        require(runtime.pending_hub_rule_decisions(32).size()==32,
                "legacy32 initial pending carry-in remains selected before transition");
        const gs::hub::storage::IntentStreamLimits intent_limits{
            static_cast<std::uint32_t>(layout.second),256U*1024U};
        require(runtime.enable_rule_intent_stream(intent_limits),
                "atomic migration selects all legacy32 carry-in intents");
        refresh_coverage(now+30);
        const auto initial_timer=runtime.activity_timers(now+30,120,true,&authority);
        require(initial_timer.size()==1 &&
                initial_timer.front().kind==gs::RuleSignalKind::DoorLeftOpen,
                "initial open anchor contributes one exact timer-only carry-in");
        add_intents(expected_intents,initial_timer,now+30,{});

        std::uint64_t accepted=0;
        std::uint64_t max_event_us=0;
        std::uint64_t refused_ordinal=0;
        const auto started=std::chrono::steady_clock::now();
        const auto run_limit=mib>=7.625?post_envelope_characterization_limit:
            compound_with_independent_bursts;
        for(std::uint64_t ordinal=1;ordinal<=run_limit;++ordinal) {
            const auto node=static_cast<unsigned>((ordinal-1)%6);
            auto value=event(++next_sequence[node]);
            value.key.source_id="room"+std::to_string(node);
            value.key.physical_device_id="device-room"+std::to_string(node);
            value.kind=(ordinal%10==0)?gs::EventKind::DoorOpen:gs::EventKind::Motion;
            value.location=value.kind==gs::EventKind::Motion?"bathroom":"door";
            value.occurred_at=now+event_spacing_seconds;
            value.received_at=value.occurred_at;
            value.monotonic_ms=static_cast<gs::Milliseconds>(value.occurred_at)*1000;
            const auto local_minute=value.kind==gs::EventKind::DoorOpen?120U:600U;
            refresh_coverage(value.occurred_at);
            Bytes encoded;
            require(gs::hub::HubJournal::encode_event_payload(value,encoded),
                    "HIGH alert event encodes exactly");
            const auto prior_identities=state.identities();
            require(runtime.radio_callback(value),"HIGH alert event enters bounded ingress");
            const auto event_started=std::chrono::steady_clock::now();
            const auto result=runtime.run_state_once(local_minute,&authority);
            max_event_us=std::max<std::uint64_t>(max_event_us,
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now()-event_started).count());
            require(result.has_value(),"HIGH alert event receives an explicit admission result");
            if(result->ack!=gs::AckClass::Durable) {
                refused_ordinal=ordinal;
                const auto reference=state.selected_intent_reference();
                Bytes preview,refusal_payload;
                std::uint64_t intent_workspace=0,identity_workspace=0;
                std::uint64_t protected_intent_consumed=0;
                bool intent_capacity_exhausted=false;
                const bool preview_ready=gs::hub::HubCheckpointCodec::encode_after_event(
                    runtime,value,local_minute,&authority,preview,&intent_workspace,
                    &intent_capacity_exhausted,&protected_intent_consumed);
                gs::hub::storage::IdentityDecisionAuthorityContext decision_context;
                const gs::hub::storage::IdentityDecisionAuthorityContext* decision_context_ptr=nullptr;
                if(value.received_at>0) {
                    decision_context.home_id=authority.home_id;
                    decision_context.hub_device_id=authority.hub_device_id;
                    decision_context.ownership_epoch=authority.ownership_epoch;
                    decision_context.decided_at_utc=value.received_at;
                    decision_context_ptr=&decision_context;
                }
                const bool identity_ready=preview_ready && state.admission_workspace(
                    value,state.identities()+1U,preview.size(),identity_workspace,decision_context_ptr);
                const bool payload_ready=gs::hub::HubJournal::encode_event_payload(value,refusal_payload);
                gs::hub::storage::OutboxAdmissionRefusal outbox_refusal=
                    gs::hub::storage::OutboxAdmissionRefusal::Ready;
                std::uint8_t failed_shared_charge=UINT8_MAX;
                bool outbox_ready=false;
                if(identity_ready && payload_ready) {
                    const auto admission_class=value.kind==gs::EventKind::Motion
                        ? gs::hub::storage::AdmissionClass::Ordinary
                        : gs::hub::storage::AdmissionClass::Protected;
                    outbox_ready=outbox.admission_ready(value.key.str(),refusal_payload,
                        admission_class,identity_workspace+intent_workspace,false,&outbox_refusal,
                        &failed_shared_charge,protected_intent_consumed);
                }
                const auto outbox_reason=[](gs::hub::storage::OutboxAdmissionRefusal reason) {
                    switch(reason) {
                        case gs::hub::storage::OutboxAdmissionRefusal::Ready: return "ready";
                        case gs::hub::storage::OutboxAdmissionRefusal::InvalidOrUnavailable: return "unavailable_or_invalid";
                        case gs::hub::storage::OutboxAdmissionRefusal::IdentityDigest: return "identity_digest";
                        case gs::hub::storage::OutboxAdmissionRefusal::IdentityConflict: return "identity_conflict";
                        case gs::hub::storage::OutboxAdmissionRefusal::PendingOrdinal: return "pending_ordinal";
                        case gs::hub::storage::OutboxAdmissionRefusal::ProtectedBodyReserve: return "protected_body_reserve";
                        case gs::hub::storage::OutboxAdmissionRefusal::BodyCapacity: return "body_capacity";
                        case gs::hub::storage::OutboxAdmissionRefusal::ReceiptCapacity: return "receipt_capacity";
                        case gs::hub::storage::OutboxAdmissionRefusal::IndexMemory: return "index_memory";
                        case gs::hub::storage::OutboxAdmissionRefusal::FilesystemUsage: return "filesystem_usage";
                        case gs::hub::storage::OutboxAdmissionRefusal::SharedLifecycleCapacity: return "shared_lifecycle_capacity";
                        case gs::hub::storage::OutboxAdmissionRefusal::FilesystemWorkspace: return "filesystem_workspace";
                    }
                    return "invalid_reason";
                };
                const auto refusal_stage=[](gs::hub::AdmissionRefusalStage stage) {
                    switch(stage) {
                        case gs::hub::AdmissionRefusalStage::IntentCapacity: return "intent_capacity";
                        case gs::hub::AdmissionRefusalStage::ReducerCheckpointPreview: return "checkpoint_preview";
                        case gs::hub::AdmissionRefusalStage::IdentityWorkspace: return "identity_workspace";
                        case gs::hub::AdmissionRefusalStage::WorkspaceOverflow: return "workspace_overflow";
                        case gs::hub::AdmissionRefusalStage::OutboxWorkspace: return "outbox_workspace";
                        case gs::hub::AdmissionRefusalStage::None: return "unspecified";
                        case gs::hub::AdmissionRefusalStage::CheckpointSelection: return "checkpoint_selection";
                    }
                    return "invalid_stage";
                };
                const auto shared_charge_name=[](std::uint8_t charge) {
                    switch(charge) {
                        case 0: return "prospective_growth";
                        case 1: return "future_report";
                        case 2: return "allocator_allowance";
                        case 3: return "checkpoint_workspace";
                        case 4: return "publication_workspace";
                        case 5: return "important_event_reserve";
                        case 6: return "copy_workspace";
                        case 7: return "event_receipt_workspace";
                        case 8: return "intent_completion_workspace";
                        case 9: return "important_intent_reserve";
                        default: return "none";
                    }
                };
                const auto intent_failure_name=[](gs::hub::storage::IntentAdmissionFailure failure) {
                    using Failure=gs::hub::storage::IntentAdmissionFailure;
                    switch(failure) {
                        case Failure::None: return "none";
                        case Failure::InvalidObligation: return "invalid_obligation";
                        case Failure::StreamLimit: return "stream_limit";
                        case Failure::CompletionReserve: return "completion_reserve";
                        case Failure::OrdinaryReserve: return "ordinary_reserve";
                        case Failure::ProtectedReserve: return "protected_reserve";
                        case Failure::SharedCapacity: return "shared_capacity";
                    }
                    return "invalid_failure";
                };
                std::cout<<"WP1_ALERT_REFUSAL mib="<<mib<<" ordinal="<<ordinal
                         <<" ack="<<static_cast<unsigned>(result->ack)
                         <<" stage="<<refusal_stage(result->refusal_stage)
                         <<" preview="<<preview_ready
                         <<" intent_capacity="<<intent_capacity_exhausted
                         <<" intent_failure="<<intent_failure_name(result->intent_admission_failure)
                         <<" identity_preflight="<<identity_ready
                         <<" outbox_preflight="<<outbox_ready
                         <<" outbox_reason="<<outbox_reason(outbox_refusal)
                         <<" shared_charge="<<shared_charge_name(failed_shared_charge)
                         <<" intent_workspace="<<intent_workspace
                         <<" protected_intent_consumed="<<protected_intent_consumed
                         <<" identity_workspace="<<identity_workspace
                         <<" identities="<<state.identities()
                         <<" selected_intent_bytes="<<(reference?reference->bytes:0)
                         <<" pending_expected="<<expected_intents.size()<<'\n';
                if(result->refusal_stage==gs::hub::AdmissionRefusalStage::IntentCapacity) {
                    require(intent_capacity_exhausted &&
                            result->intent_admission_failure!=gs::hub::storage::IntentAdmissionFailure::None &&
                            result->intent_admission_failure!=gs::hub::storage::IntentAdmissionFailure::InvalidObligation,
                            "mixed alert refusal names its exact durable intent capacity constraint");
                } else {
                    require(!outbox_ready &&
                            outbox_refusal==gs::hub::storage::OutboxAdmissionRefusal::SharedLifecycleCapacity &&
                            failed_shared_charge==9U,
                            "mixed alert refusal names its exact protected-intent shared-capacity charge");
                }
                require(state.identities()==prior_identities &&
                        !state.has_prepared_identity() &&
                        outbox.record_count()==32+accepted &&
                        runtime.durable_admission_open() &&
                        runtime.pending_hub_rule_decisions(32).size()==32,
                        "intent capacity refusal is before identity and preserves accepted backlog");
                break;
            }
            ++accepted;
            now=value.occurred_at;
            expected_events.emplace(value.key.str(),encoded);
            add_intents(expected_intents,result->rule_signals,value.received_at,value.key.str());
            if(value.kind==gs::EventKind::DoorOpen) {
                refresh_coverage(now+30);
                const auto timer=runtime.activity_timers(now+30,120,true,&authority);
                require(timer.size()==1 && timer.front().kind==gs::RuleSignalKind::DoorLeftOpen,
                        "each HIGH open has one separately persisted timer obligation");
                add_intents(expected_intents,timer,now+30,{});
            }
        }

        require(refused_ordinal!=0 || accepted==run_limit,
                "compound HIGH run ends only at actual safe refusal or its bounded characterization limit");
        const auto reference=state.selected_intent_reference();
        require(reference && expected_intents.size()>32,
                "extended stream retains more than legacy32 in the mixed workload");
        std::set<std::string> ids;
        std::size_t protected_count=0;
        for(const auto& intent:expected_intents) {
            require(ids.insert(intent.decision_id()).second,
                    "mixed workload has no duplicate logical alert identity");
            if(intent.decision.tone==gs::RuleTone::Concern || intent.decision.resolves_prior)
                ++protected_count;
        }
        require(budget.future_intent_completion_bytes &&
                *budget.future_intent_completion_bytes==expected_intents.size()*
                    gs::hub::storage::RuleIntentLedger::completion_frame_bytes &&
                budget.protected_intent_remaining_bytes &&
                protected_count>0 &&
                *budget.protected_intent_remaining_bytes<intent_limits.protected_bytes,
                "completion escrow and protected/ordinary populations reconstruct exactly");
        std::uint64_t total=0,used=0;
        require(disk.filesystem_usage(total,used),"mixed workload shared allocation is measurable");
        const auto index_bytes=state.rule_intent_index_bytes();
        std::cout<<"WP1_MIXED_ALERT mib="<<mib<<" accepted="<<accepted
                 <<" standalone_48h_headroom="<<high_headroom_events
                 <<" compound_headroom="<<compound_headroom_events
                 <<" independent_bursts="<<compound_with_independent_bursts
                 <<" post_envelope_characterization="<<(accepted>compound_with_independent_bursts)
                 <<" intents="<<expected_intents.size()
                 <<" protected_intents="<<protected_count
                 <<" protected_remaining="<<*budget.protected_intent_remaining_bytes
                 <<" body="<<outbox.committed_frame_bytes()
                 <<" identity="<<state.identity_bytes()
                 <<" selected_intent="<<reference->bytes
                 <<" future_intent_completion="<<*budget.future_intent_completion_bytes
                 <<" index_ram_host="<<index_bytes<<" used="<<used<<" total="<<total
                 <<" copy="<<budget.copy_bytes()
                 <<" allocator_queries="<<disk.queries
                 <<" allocator_query_ns="<<disk.query_nanoseconds
                 <<" max_admission_us="<<max_event_us
                 <<" elapsed_us="<<std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now()-started).count()<<'\n';

        DurableEventOutbox restored_outbox(disk,crypto,key,limits);
        gs::hub::storage::LifecycleCapacity recovered_budget;
        RuntimeStateStore recovered_state(disk,crypto,key);
        restored_outbox.bind_lifecycle_capacity(recovered_budget);
        recovered_state.bind_lifecycle_capacity(recovered_budget);
        require(restored_outbox.recover()==OutboxRecovery::Ready &&
                recovered_state.recover(restored_outbox.record_count()),
                "mixed alert outbox, identity and selected stream recover");
        OutboxJournalBackend restored_backend(restored_outbox);
        gs::hub::HubRuntime recovered(32,restored_backend);
        recovered.bind_runtime_state(recovered_state);
        require(recovered.restore_from_journal(),"mixed alert reducer recovery succeeds");
        std::map<std::string,Bytes> selected_events;
        require(restored_outbox.for_each_pending(collect_event,&selected_events) &&
                selected_events==expected_events &&
                recovered_state.rule_intent_index_bytes()==index_bytes &&
                recovered_state.selected_intent_reference() &&
                *recovered_state.selected_intent_reference()==*reference,
                "restart preserves exact accepted EventKey payload ledger and selected root");
        for(const auto& intent:expected_intents) {
            bool found=false,exact=false,completed=false;
            require(recovered_state.match_rule_intent(intent,found,exact,completed) &&
                    found && exact && !completed,
                    "restart preserves each exact unresolved source or timer intent");
        }
        const auto first=expected_intents.front();
        const gs::hub::HubRuleDecisionReceipt wrong{first.decision_id(),authority.home_id,
            "different-hub",authority.ownership_epoch};
        require(!recovered.acknowledge_hub_rule_decision(wrong),
                "wrong receipt cannot release a high-water obligation");
        const gs::hub::HubRuleDecisionReceipt exact{first.decision_id(),authority.home_id,
            authority.hub_device_id,authority.ownership_epoch};
        require(recovered.acknowledge_hub_rule_decision(exact),
                "one exact receipt durably completes only its matching intent");
        bool found=false,exact_match=false,completed=false;
        require(recovered_state.match_rule_intent(first,found,exact_match,completed) &&
                found && exact_match && completed && recovered_budget.future_intent_completion_bytes &&
                *recovered_budget.future_intent_completion_bytes==
                    (expected_intents.size()-1)*
                        gs::hub::storage::RuleIntentLedger::completion_frame_bytes,
                "selected completion releases exactly one future liability");
        results.push_back({mib,accepted,accepted>=compound_with_independent_bursts});
        if(accepted>=compound_with_independent_bursts) break;
    }
    require(!results.empty() && results.back().met_burst_envelope,
            "at least one measured layout supports the compound mixed-alert independent bursts");
    const auto selected=std::find_if(results.begin(),results.end(),[](const auto& result) {
        return result.met_burst_envelope;
    });
    require(selected!=results.end() && selected->accepted>=compound_headroom_events,
            "the smallest measured layout supports compound HIGH headroom and identifies burst margin");
    std::cout<<"WP1_MIXED_ALERT_LAYOUT selected_fresh_mib="<<selected->mib
             <<" four_mib_accepted="<<results.front().accepted
             <<" standalone_48h_headroom="<<high_headroom_events
             <<" compound_headroom="<<compound_headroom_events
             <<" independent_bursts="<<compound_with_independent_bursts<<'\n';
}

void all_door_alert_capacity_test() {
    using gs::hub::HubRuleDecisionIntent;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    constexpr std::uint64_t mib_bytes=7625ULL*1024ULL*1024ULL/1000ULL;
    constexpr std::uint64_t event_limit=7000;
    constexpr std::uint64_t high_headroom_events=3946;
    constexpr std::uint64_t compound_headroom_events=6358;
    constexpr std::uint64_t compound_burst_events=6550;
    constexpr std::uint64_t event_spacing_seconds=43;
    constexpr std::uint64_t maximum_counter=std::numeric_limits<std::uint64_t>::max();
    constexpr std::uint64_t exact_completion_bytes=
        gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
    constexpr std::uint64_t protected_intent_envelope_bytes=
        2U*compound_burst_events*(227U+exact_completion_bytes)+
        32U*(382U+exact_completion_bytes)+
        2U*(227U+exact_completion_bytes)+(268U+exact_completion_bytes)+
        3U*(346U+exact_completion_bytes);
    const gs::hub::CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    CapacityFiles disk(mib_bytes);
    gs::hub::storage::LifecycleCapacity budget;
    OutboxLimits limits;
    limits.segment_bytes=128U*1024U;
    limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true; // Host proof oracle only; no new report writer.
    limits.protected_completion_bytes=51200;
    limits.filesystem_workspace_bytes=768U*1024U;
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key);
    outbox.bind_lifecycle_capacity(budget);state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,"all-door outbox starts empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"all-door runtime restores");
    const auto logical_id=[](unsigned node) {
        std::string id(24,'r');
        id.front()=static_cast<char>('0'+node);
        return id;
    };
    const auto physical_id=[](unsigned node) {
        std::string id(64,'d');
        id.front()=static_cast<char>('0'+node);
        return id;
    };
    for(unsigned node=0;node<6;++node)
        runtime.authorize_node(logical_id(node),maximum_counter,true);
    const auto refresh_coverage=[&](gs::EpochSeconds at) {
        for(unsigned node=0;node<6;++node) {
            require(runtime.observe_authenticated_contact(logical_id(node),maximum_counter,
                static_cast<std::uint64_t>(at)*1000U,at),
                "all-door workload retains explicit six-node coverage");
        }
    };
    gs::ActivityRuleConfig rules;
    rules.quiet_start_minute=0;rules.quiet_end_minute=0; // Existing all-day window semantics.
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=true;
    rules.daytime_start_minute=0;rules.daytime_end_minute=0;
    rules.daytime_inactivity_seconds=300;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    runtime.configure_activity_rules(rules);

    std::array<std::uint64_t,6> next_sequence{};
    next_sequence.fill(maximum_counter-event_limit-1U);
    std::map<std::string,Bytes> expected_events;
    std::vector<HubRuleDecisionIntent> expected_intents;
    const auto add_intents=[&](const std::vector<gs::RuleSignalDecision>& signals,
            gs::EpochSeconds decided_at,const std::string& event_key) {
        for(const auto& signal:signals) {
            HubRuleDecisionIntent intent;
            intent.decision=signal;
            intent.decided_at=decided_at;
            intent.source_event_key=event_key;
            if(event_key.empty() && signal.kind==gs::RuleSignalKind::DoorLeftOpen) {
                constexpr char prefix[]="door-left-open:";
                if(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0)
                    intent.source_event_key=signal.stable_key.substr(sizeof(prefix)-1);
            }
            intent.origin_home_id=authority.home_id;
            intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            expected_intents.push_back(std::move(intent));
        }
    };

    gs::EpochSeconds now=1000000;
    for(unsigned ordinal=0;ordinal<32;++ordinal) {
        const auto node=ordinal%6;
        auto value=event(++next_sequence[node]);
        value.key.source_id=logical_id(node);
        value.key.session_id=maximum_counter;
        value.key.physical_device_id=physical_id(node);
        value.kind=gs::EventKind::DoorOpen;
        value.location=std::string(64,'z');
        value.occurred_at=now+event_spacing_seconds;
        value.received_at=value.occurred_at;
        value.monotonic_ms=static_cast<gs::Milliseconds>(value.occurred_at)*1000;
        now=value.occurred_at;
        refresh_coverage(now);
        Bytes encoded;
        require(gs::hub::HubJournal::encode_event_payload(value,encoded),
                "all-door legacy carry-in encodes exactly");
        require(encoded.size()==208U && value.key.str().find("18446744073709551615")!=std::string::npos,
                "all-door carry-in uses maximum source-supported codec identity lengths");
        expected_events.emplace(value.key.str(),encoded);
        require(runtime.radio_callback(value),"all-door legacy carry-in queues");
        const auto result=runtime.run_state_once(0,&authority);
        require(result && result->ack==gs::AckClass::Durable &&
                result->rule_signals.size()==1 &&
                result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                "legacy carry-in retains exact door concern intent");
        add_intents(result->rule_signals,value.received_at,value.key.str());
    }
    require(runtime.pending_hub_rule_decisions(32).size()==32 &&
            runtime.enable_rule_intent_stream({static_cast<std::uint32_t>(mib_bytes),
                static_cast<std::uint32_t>(protected_intent_envelope_bytes)}),
            "all-door profile migrates legacy32 obligations with source-bound protected reserve");
    now+=30;
    refresh_coverage(now);
    const auto initial_timer=runtime.activity_timers(now,0,true,&authority);
    require(initial_timer.size()==1 &&
            initial_timer.front().kind==gs::RuleSignalKind::DoorLeftOpen,
            "existing open-door anchor contributes one initial timer obligation");
    add_intents(initial_timer,now,{});

    const auto outage_start=now;
    auto event_clock=now;
    const auto assert_completion_capacity=[&](std::uint64_t ordinal,const char* stage) {
        std::uint64_t total=0,used=0;
        require(disk.state_capacity(total,used),"selected high-water capacity is readable");
        std::uint8_t failed=UINT8_MAX;
        const bool ready=budget.permits(total,used,0,true,0,0,false,true,0,0,0,0,&failed);
        if(!ready) std::cout<<"WP1_COMPLETION_ESCROW_DEFICIT ordinal="<<ordinal
            <<" stage="<<stage<<" charge="<<static_cast<unsigned>(failed)
            <<" free="<<(total-used)<<" used="<<used
            <<" copy="<<budget.copy_bytes()
            <<" receipt="<<budget.receipt_workspace()
            <<" intent_completion="<<budget.intent_completion_workspace()
            <<" protected_intent="<<*budget.protected_intent_remaining_bytes<<'\n';
        require(ready,"every selected high-water obligation retains completion capacity");
    };
    std::uint64_t accepted=0;
    std::string refusal="event";
    std::uint64_t refused_identity_count=0;
    std::string refusal_stage="none";
    std::string refusal_charge="none";
    for(std::uint64_t ordinal=1;ordinal<=event_limit;++ordinal) {
        const auto node=static_cast<unsigned>((ordinal-1)%6);
        auto value=event(++next_sequence[node]);
        value.key.source_id=logical_id(node);
        value.key.session_id=maximum_counter;
        value.key.physical_device_id=physical_id(node);
        value.kind=gs::EventKind::DoorOpen;
        value.location=std::string(64,'z');
        value.occurred_at=event_clock+event_spacing_seconds;
        event_clock=value.occurred_at;
        value.received_at=value.occurred_at;
        value.monotonic_ms=static_cast<gs::Milliseconds>(value.occurred_at)*1000;
        now=value.occurred_at;
        refresh_coverage(now);
        Bytes encoded;
        require(gs::hub::HubJournal::encode_event_payload(value,encoded),
                "all-door burst event encodes exactly");
        require(encoded.size()==208U && value.key.str().find("18446744073709551615")!=std::string::npos,
                "all-door burst uses maximum source-supported codec identity lengths");
        const auto identities_before=state.identities();
        require(runtime.radio_callback(value),"all-door event enters bounded ingress");
        const auto result=runtime.run_state_once(0,&authority);
        require(result.has_value(),"all-door event receives explicit admission result");
        if(result->ack!=gs::AckClass::Durable) {
            const auto stage_name=[](gs::hub::AdmissionRefusalStage stage) {
                switch(stage) {
                    case gs::hub::AdmissionRefusalStage::None: return "none";
                    case gs::hub::AdmissionRefusalStage::IntentCapacity: return "intent_capacity";
                    case gs::hub::AdmissionRefusalStage::ReducerCheckpointPreview: return "checkpoint_preview";
                    case gs::hub::AdmissionRefusalStage::IdentityWorkspace: return "identity_workspace";
                    case gs::hub::AdmissionRefusalStage::WorkspaceOverflow: return "workspace_overflow";
                    case gs::hub::AdmissionRefusalStage::OutboxWorkspace: return "outbox_workspace";
                    case gs::hub::AdmissionRefusalStage::CheckpointSelection: return "checkpoint_selection";
                }
                return "invalid";
            };
            const auto charge_name=[](std::uint8_t charge) {
                switch(charge) {
                    case 0: return "prospective_growth";
                    case 1: return "future_report";
                    case 2: return "allocator_allowance";
                    case 3: return "checkpoint_workspace";
                    case 4: return "publication_workspace";
                    case 5: return "important_event_reserve";
                    case 6: return "copy_workspace";
                    case 7: return "event_receipt_workspace";
                    case 8: return "intent_completion_workspace";
                    case 9: return "important_intent_reserve";
                    default: return "none";
                }
            };
            const auto intent_failure_name=[](gs::hub::storage::IntentSelectionFailure failure) {
                using Failure=gs::hub::storage::IntentSelectionFailure;
                switch(failure) {
                    case Failure::None: return "none";
                    case Failure::Preconditions: return "preconditions";
                    case Failure::AdditionLedger: return "addition_ledger";
                    case Failure::Capacity: return "capacity";
                    case Failure::CapacityStreamLimit: return "capacity_stream_limit";
                    case Failure::CapacityCompletionReserve: return "capacity_completion_reserve";
                    case Failure::CapacityOrdinaryReserve: return "capacity_ordinary_reserve";
                    case Failure::CapacityProtectedReserve: return "capacity_protected_reserve";
                    case Failure::AppendPreparation: return "append_preparation";
                    case Failure::FrameAppend: return "frame_append";
                    case Failure::SelectionEncoding: return "selection_encoding";
                    case Failure::SelectionPublication: return "selection_publication";
                    case Failure::LedgerAdvance: return "ledger_advance";
                    case Failure::AccountingMismatch: return "accounting_mismatch";
                }
                return "invalid";
            };
            const auto intent_limit_name=[](gs::hub::storage::IntentAdmissionFailure failure) {
                using Failure=gs::hub::storage::IntentAdmissionFailure;
                switch(failure) {
                    case Failure::None: return "none";
                    case Failure::InvalidObligation: return "invalid_obligation";
                    case Failure::StreamLimit: return "stream_limit";
                    case Failure::CompletionReserve: return "completion_reserve";
                    case Failure::OrdinaryReserve: return "ordinary_reserve";
                    case Failure::ProtectedReserve: return "protected_reserve";
                    case Failure::SharedCapacity: return "shared_capacity";
                }
                return "invalid";
            };
            refusal_stage=stage_name(result->refusal_stage);
            auto reducer=runtime.activity_state();
            const auto signals=gs::RulesCore::apply_activity_event(
                reducer,rules,value,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
            require(signals.size()==1 &&
                    signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                    "refused all-door event's exact source rule output is reproducible");
            HubRuleDecisionIntent intent;
            intent.decision=signals.front();
            intent.decided_at=value.received_at;
            intent.source_event_key=value.key.str();
            intent.origin_home_id=authority.home_id;
            intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            std::uint64_t intent_workspace=0,protected_consumed=0;
            std::uint8_t failed_charge=UINT8_MAX;
            gs::hub::storage::IntentAdmissionFailure intent_limit_failure=
                gs::hub::storage::IntentAdmissionFailure::None;
            const bool intent_budget_ready=state.rule_intent_admission_workspace(
                {intent},intent_workspace,protected_consumed,&failed_charge,&intent_limit_failure);
            refusal_charge=charge_name(failed_charge);
            std::uint64_t refusal_total=0,refusal_used=0;
            require(disk.state_capacity(refusal_total,refusal_used),
                    "all-door refusal filesystem counters remain readable");
            const auto selected_intent=state.selected_intent_reference();
            Bytes diagnostic_checkpoint;
            const bool diagnostic_checkpoint_ok=gs::hub::HubCheckpointCodec::encode(
                runtime,diagnostic_checkpoint);
            bool exact_refusal=false;
            if (!intent_budget_ready && intent_limit_failure==
                    gs::hub::storage::IntentAdmissionFailure::ProtectedReserve &&
                result->refusal_stage==gs::hub::AdmissionRefusalStage::IntentCapacity) {
                exact_refusal=true;
            } else if (!intent_budget_ready && intent_limit_failure==
                           gs::hub::storage::IntentAdmissionFailure::SharedCapacity &&
                       result->refusal_stage==gs::hub::AdmissionRefusalStage::IntentCapacity) {
                exact_refusal=true;
            } else if (intent_budget_ready &&
                       result->refusal_stage==gs::hub::AdmissionRefusalStage::OutboxWorkspace) {
                Bytes preview,refusal_payload;
                std::uint64_t preview_workspace=0,preview_protected=0,identity_workspace=0;
                bool intent_exhausted=false;
                const bool preview_ready=gs::hub::HubCheckpointCodec::encode_after_event(
                    runtime,value,0,&authority,preview,&preview_workspace,&intent_exhausted,
                    &preview_protected);
                gs::hub::storage::IdentityDecisionAuthorityContext decision_context;
                decision_context.home_id=authority.home_id;
                decision_context.hub_device_id=authority.hub_device_id;
                decision_context.ownership_epoch=authority.ownership_epoch;
                decision_context.decided_at_utc=value.received_at;
                const bool identity_ready=preview_ready && state.admission_workspace(
                    value,state.identities()+1U,preview.size(),identity_workspace,&decision_context);
                gs::hub::storage::OutboxAdmissionRefusal outbox_refusal=
                    gs::hub::storage::OutboxAdmissionRefusal::Ready;
                failed_charge=UINT8_MAX;
                const bool payload_ready=gs::hub::HubJournal::encode_event_payload(value,refusal_payload);
                const bool outbox_ready=identity_ready && payload_ready && outbox.admission_ready(
                    value.key.str(),refusal_payload,gs::hub::storage::AdmissionClass::Protected,
                    identity_workspace+preview_workspace,false,&outbox_refusal,&failed_charge,
                    preview_protected);
                refusal_charge=charge_name(failed_charge);
                exact_refusal=preview_ready && identity_ready && !intent_exhausted && !outbox_ready &&
                    failed_charge!=UINT8_MAX &&
                    outbox_refusal==gs::hub::storage::OutboxAdmissionRefusal::SharedLifecycleCapacity;
            }
            std::cout<<"WP1_ALL_DOOR_REFUSAL ordinal="<<ordinal
                     <<" stage="<<refusal_stage
                     <<" intent_failure="<<intent_failure_name(result->intent_selection_failure)
                     <<" intent_budget_ready="<<intent_budget_ready
                     <<" intent_limit="<<intent_limit_name(intent_limit_failure)
                     <<" charge="<<refusal_charge
                     <<" identities_before="<<identities_before
                     <<" identities_now="<<state.identities()
                     <<" prepared="<<state.has_prepared_identity()
                     <<" body_records="<<outbox.record_count()
                     <<" admission_open="<<runtime.durable_admission_open()
                     <<" fs_total="<<refusal_total<<" fs_used="<<refusal_used
                     <<" selected_intent_bytes="<<(selected_intent?selected_intent->bytes:0)
                     <<" future_intent_completion="<<*budget.future_intent_completion_bytes
                     <<" copy_workspace="<<budget.copy_bytes()
                     <<" intent_completion_workspace="<<budget.intent_completion_workspace()
                     <<" protected_intent_remaining="<<*budget.protected_intent_remaining_bytes
                     <<" checkpoint_encode="<<diagnostic_checkpoint_ok
                     <<" checkpoint_bytes="<<diagnostic_checkpoint.size()
                     <<" exact_shared_refusal="<<exact_refusal<<'\n';
            require(exact_refusal,
                    "all-door refusal identifies its exact shared storage binding before identity preparation");
            refused_identity_count=state.identities();
            require(state.identities()==identities_before && !state.has_prepared_identity() &&
                    outbox.record_count()==identities_before &&
                    runtime.durable_admission_open(),
                    "all-door refusal occurs before body or identity publication and leaves admission open");
            break;
        }
        ++accepted;
        expected_events.emplace(value.key.str(),encoded);
        add_intents(result->rule_signals,value.received_at,value.key.str());
        assert_completion_capacity(ordinal,"event");
        require(result->rule_signals.size()==1 &&
                result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                "each accepted supported door event selects its source-backed concern");

        now=value.occurred_at+30;
        refresh_coverage(now);
        const auto timer=runtime.activity_timers(now,0,true,&authority);
        if(timer.empty()) {
            refusal="timer";
            auto timer_candidate=runtime.activity_state();
            const auto timer_signals=gs::RulesCore::evaluate_activity_timers(
                timer_candidate,rules,now,0,
                {gs::HomeMode::Home,gs::CoverageState::Covered,true});
            std::vector<HubRuleDecisionIntent> timer_intents;
            for(const auto& signal:timer_signals) {
                HubRuleDecisionIntent intent;
                intent.decision=signal;
                intent.decided_at=now;
                constexpr char prefix[]="door-left-open:";
                if(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0)
                    intent.source_event_key=signal.stable_key.substr(sizeof(prefix)-1);
                intent.origin_home_id=authority.home_id;
                intent.origin_hub_device_id=authority.hub_device_id;
                intent.origin_ownership_epoch=authority.ownership_epoch;
                timer_intents.push_back(std::move(intent));
            }
            std::uint64_t timer_workspace=0,timer_protected_consumed=0;
            std::uint8_t timer_failed_charge=UINT8_MAX;
            gs::hub::storage::IntentAdmissionFailure timer_failure=
                gs::hub::storage::IntentAdmissionFailure::None;
            const bool timer_budget=state.rule_intent_admission_workspace(
                timer_intents,timer_workspace,timer_protected_consumed,
                &timer_failed_charge,&timer_failure);
            std::cout<<"WP1_ALL_DOOR_TIMER_REFUSAL signals="<<timer_signals.size()
                     <<" intent_budget="<<timer_budget
                     <<" failure="<<static_cast<unsigned>(timer_failure)
                     <<" charge="<<static_cast<unsigned>(timer_failed_charge)
                     <<" workspace="<<timer_workspace
                     <<" protected_remaining="<<*budget.protected_intent_remaining_bytes
                     <<" selected="<<state.selected_intent_reference()->bytes
                     <<" completion="<<*budget.future_intent_completion_bytes<<'\n';
            require(!timer_budget &&
                    timer_failure==gs::hub::storage::IntentAdmissionFailure::SharedCapacity &&
                    timer_failed_charge==9,
                    "all-door timer reports shared-capacity refusal at the protected-intent reserve");
            require(!runtime.activity_state().door_left_open_alerted,
                    "timer-capacity refusal preserves the unlatched timer obligation");
            const auto retry=runtime.activity_timers(now,0,true,&authority);
            require(retry.empty() && !runtime.activity_state().door_left_open_alerted,
                    "timer obligation remains retryable under unchanged protected exhaustion");
            break;
        }
        require(timer.size()==1 && timer.front().kind==gs::RuleSignalKind::DoorLeftOpen,
                "each eligible open anchor emits one exact timed concern");
        add_intents(timer,now,{});
        assert_completion_capacity(ordinal,"timer");
    }
    std::uint64_t boundary_total=0,boundary_used=0;
    require(disk.state_capacity(boundary_total,boundary_used),
            "all-door boundary filesystem counters remain readable");
    const auto boundary_reference=state.selected_intent_reference();
    std::cout<<"WP1_ALL_DOOR_BOUNDARY accepted="<<accepted
             <<" target="<<compound_burst_events
             <<" refusal="<<refusal
             <<" stage="<<refusal_stage
             <<" charge="<<refusal_charge
             <<" fs_total="<<boundary_total<<" fs_used="<<boundary_used
             <<" body_bytes="<<*budget.body_bytes
             <<" identity_bytes="<<*budget.identity_bytes
             <<" receipt_bytes="<<*budget.receipt_bytes
             <<" future_receipt_bytes="<<*budget.future_receipt_bytes
             <<" intents="<<expected_intents.size()
             <<" selected_bytes="<<(boundary_reference?boundary_reference->bytes:0)
             <<" live_intent_copy_candidate="<<(budget.intent_compaction_bytes?
                *budget.intent_compaction_bytes:*budget.intent_bytes)
             <<" future_completion="<<*budget.future_intent_completion_bytes
             <<" copy_workspace="<<budget.copy_bytes()
             <<" receipt_workspace="<<budget.receipt_workspace()
             <<" fixed_reserves="<<(budget.report_bytes+budget.allocator_bytes+
                budget.checkpoint_bytes+budget.publication_bytes+budget.protected_bytes)
             <<" protected_remaining="<<*budget.protected_intent_remaining_bytes<<'\n';
    require(accepted>32 && (refusal=="timer" || refusal=="event"),
            "all-door pressure reaches truthful retryable protected-reserve exhaustion after legacy carry-in");
    if(accepted==event_limit && refusal=="event") refusal="characterization_limit";
    const auto expected_count=32U+1U+2U*accepted-(refusal=="timer"?1U:0U);
    require(expected_intents.size()==expected_count,
            "all-door exact intent ledger accounts every accepted event and timer batch");
    require(expected_intents.size()>32,"all-door profile exceeds the legacy intent population");
    const auto expected_copy_floor=std::max({
        gs::hub::storage::LifecycleCapacity::rounded(*budget.body_bytes)+
            static_cast<std::uint64_t>(budget.body_segments)*4096U,
        gs::hub::storage::LifecycleCapacity::rounded(*budget.identity_bytes),
        gs::hub::storage::LifecycleCapacity::rounded(budget.intent_compaction_bytes?
            *budget.intent_compaction_bytes:*budget.intent_bytes)})+2U*8192U;
    const auto expected_completion_reserve=
        gs::hub::storage::LifecycleCapacity::rounded(*budget.intent_bytes+
            *budget.future_intent_completion_bytes)-
        gs::hub::storage::LifecycleCapacity::rounded(*budget.intent_bytes);
    require(budget.copy_bytes()==expected_copy_floor &&
            budget.intent_completion_workspace()==expected_completion_reserve,
            "live compaction candidate and exact future-completion escrow are independently accounted");

    DurableEventOutbox restored_outbox(disk,crypto,key,limits);
    gs::hub::storage::LifecycleCapacity recovered_budget;
    RuntimeStateStore recovered_state(disk,crypto,key);
    restored_outbox.bind_lifecycle_capacity(recovered_budget);
    recovered_state.bind_lifecycle_capacity(recovered_budget);
    require(restored_outbox.recover()==OutboxRecovery::Ready &&
            recovered_state.recover(restored_outbox.record_count()),
            "all-door body and identity lifecycle recovers at safe capacity boundary");
    OutboxJournalBackend restored_backend(restored_outbox);
    gs::hub::HubRuntime recovered(32,restored_backend);
    recovered.bind_runtime_state(recovered_state);
    require(recovered.restore_from_journal(),"all-door reducer and intent ledger recover");
    std::map<std::string,Bytes> selected_events;
    require(restored_outbox.for_each_pending(
                [](void* opaque,std::uint64_t,const std::string& id,const Bytes& payload) {
                    return static_cast<std::map<std::string,Bytes>*>(opaque)->emplace(id,payload).second;
                },&selected_events) && selected_events==expected_events,
            "all-door restart preserves every accepted EventKey and exact payload");
    for(const auto& intent:expected_intents) {
        bool found=false,exact=false,completed=false;
        require(recovered_state.match_rule_intent(intent,found,exact,completed) &&
                found && exact && !completed,
                "all-door restart preserves every unresolved exact decision");
    }
    std::map<std::string,std::vector<const HubRuleDecisionIntent*>> intents_by_source;
    for(const auto& intent:expected_intents)
        if(!intent.source_event_key.empty())
            intents_by_source[intent.source_event_key].push_back(&intent);
    const auto releasable_source=std::find_if(intents_by_source.begin(),intents_by_source.end(),
        [](const auto& entry) { return entry.second.size()==2; });
    require(releasable_source!=intents_by_source.end() &&
            expected_events.count(releasable_source->first)==1,
            "high-water fixture has a source with both exact selected decisions");
    require(restored_outbox.mark_backend_completed(releasable_source->first) &&
            recovered.rule_decision_source_committed(releasable_source->first),
            "synthetic exact source COMMITTED evidence is selected before intent completion");
    const auto bytes_before_completion=recovered_state.selected_intent_reference()->bytes;
    for(const auto* intent:releasable_source->second) {
        const gs::hub::HubRuleDecisionReceipt receipt{intent->decision_id(),authority.home_id,
            authority.hub_device_id,authority.ownership_epoch};
        std::uint64_t completion_total=0,completion_used=0;
        require(disk.state_capacity(completion_total,completion_used),
                "shared capacity is readable at exact intent completion");
        const auto completion_frame=gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
        const auto completion_allocation=gs::hub::storage::LifecycleCapacity::rounded(
            *recovered_budget.intent_bytes+completion_frame)-
            gs::hub::storage::LifecycleCapacity::rounded(*recovered_budget.intent_bytes);
        std::uint8_t completion_charge=UINT8_MAX;
        require(recovered_budget.permits(completion_total,completion_used,completion_allocation,true,
                    0,0,false,true,completion_frame,0,completion_frame,0,&completion_charge),
                "accepted intent completion fits its selected escrow at the admission boundary");
        if(!recovered.acknowledge_hub_rule_decision(receipt)) {
            std::uint64_t total=0,used=0;
            (void)disk.state_capacity(total,used);
            bool found=false,exact=false,completed=false;
            const bool matched=recovered_state.match_rule_intent(*intent,found,exact,completed);
            Bytes checkpoint_probe;
            const bool checkpoint_ready=gs::hub::HubCheckpointCodec::encode(recovered,checkpoint_probe);
            auto detailed_failure=gs::hub::storage::IntentSelectionFailure::None;
            const bool direct_completion=checkpoint_ready && recovered_state.complete_rule_intent(
                checkpoint_probe,recovered.journal().size(),receipt,&detailed_failure);
            std::uint8_t lifecycle_charge=UINT8_MAX;
            const auto intent_growth=static_cast<std::uint64_t>(
                gs::hub::storage::RuleIntentStream::frame_overhead+40U);
            const auto allocation_growth=gs::hub::storage::LifecycleCapacity::rounded(
                *recovered_budget.intent_bytes+intent_growth)-
                gs::hub::storage::LifecycleCapacity::rounded(*recovered_budget.intent_bytes);
            const bool lifecycle_ready=recovered_budget.permits(total,used,allocation_growth,false,
                0,0,false,true,intent_growth,0,
                gs::hub::storage::RuleIntentLedger::completion_frame_bytes,0,&lifecycle_charge);
            std::cout<<"WP1_ALL_DOOR_COMPLETION_REFUSAL matched="<<matched
                     <<" found="<<found<<" exact="<<exact<<" completed="<<completed
                     <<" checkpoint_ready="<<checkpoint_ready
                     <<" checkpoint_bytes="<<checkpoint_probe.size()
                     <<" journal_count="<<recovered.journal().size()
                     <<" direct_completion="<<direct_completion
                     <<" completion_failure="<<static_cast<unsigned>(detailed_failure)
                     <<" lifecycle_ready="<<lifecycle_ready
                     <<" lifecycle_charge="<<static_cast<unsigned>(lifecycle_charge)
                     <<" allocation_growth="<<allocation_growth
                     <<" receipt_bytes="<<*recovered_budget.receipt_bytes
                     <<" future_receipt_bytes="<<*recovered_budget.future_receipt_bytes
                     <<" receipt_workspace="<<recovered_budget.receipt_workspace()
                     <<" selected="<<recovered_state.selected_intent_reference()->bytes
                     <<" future_completion="<<*recovered_budget.future_intent_completion_bytes
                     <<" fs_used="<<used<<" fs_total="<<total
                     <<" source_committed="
                     <<recovered.rule_decision_source_committed(releasable_source->first)<<'\n';
            require(matched && found && exact && !completed && checkpoint_ready &&
                    recovered.has_pending_hub_rule_decision_for_source(releasable_source->first),
                    "failed completion retains the exact accepted decision for diagnosis");
            require(false,"an accepted intent must complete using its selected future escrow");
        }
    }
    const auto completion_bytes=releasable_source->second.size()*
        gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
    require(recovered_budget.future_intent_completion_bytes &&
            *recovered_budget.future_intent_completion_bytes==
                expected_intents.size()*gs::hub::storage::RuleIntentLedger::completion_frame_bytes-
                    completion_bytes &&
            recovered_state.compact_rule_intent_stream() &&
            recovered_state.selected_intent_reference()->bytes<bytes_before_completion,
            "high-water exact completion releases escrow and compacts only selected obligations");
    struct HighWaterRetirement { gs::hub::HubRuntime* runtime; } retirement{&recovered};
    gs::hub::storage::RetirementAuthorization retirement_authorization;
    retirement_authorization.checkpoint_boundary=expected_events.size();
    retirement_authorization.authenticated_report_generation=1;
    retirement_authorization.authenticated_report_digest[0]=0x6d;
    retirement_authorization.post_sync_retention_satisfied=true;
    retirement_authorization.context=&retirement;
    retirement_authorization.authority_current=[](void* opaque) {
        return static_cast<HighWaterRetirement*>(opaque)->runtime!=nullptr;
    };
    retirement_authorization.node_retired=[](void* opaque,std::uint64_t,
            const std::string& source_key,const Bytes&) {
        return !static_cast<HighWaterRetirement*>(opaque)->runtime->
            has_pending_hub_rule_decision_for_source(source_key);
    };
    gs::hub::storage::BodyCompactionStats released_body_stats;
    const auto body_result=restored_outbox.compact_event_bodies(
        retirement_authorization,released_body_stats);
    require(body_result==gs::hub::storage::ReclaimResult::Reclaimed &&
            released_body_stats.retired_records==1 &&
            !recovered.has_pending_hub_rule_decision_for_source(releasable_source->first),
            "high-water body reclamation waits for both exact intent completions");
    RuntimeStateStore cycle_state(disk,crypto,key);
    gs::hub::storage::LifecycleCapacity cycle_budget;
    cycle_state.bind_lifecycle_capacity(cycle_budget);
    require(cycle_state.recover(restored_outbox.record_count()),
            "high-water completion and compaction recover from selected state");
    OutboxJournalBackend cycle_backend(restored_outbox);
    gs::hub::HubRuntime cycle_runtime(32,cycle_backend);
    cycle_runtime.bind_runtime_state(cycle_state);
    require(cycle_runtime.restore_from_journal(),
            "high-water completion and reclaimed source survive runtime replay");
    for(const auto& intent:expected_intents) {
        bool found=false,exact=false,completed=false;
        require(cycle_state.match_rule_intent(intent,found,exact,completed) &&
            (intent.source_event_key==releasable_source->first ?
                (!found && !exact && !completed) : (found && exact && !completed)),
                "high-water replay preserves completion state and every other pending payload");
    }
    std::cout<<"WP1_ALL_DOOR_COMPLETION_CYCLE completed_intents="
             <<releasable_source->second.size()
             <<" exact_completion_bytes="<<completion_bytes
             <<" selected_before="<<bytes_before_completion
             <<" selected_after="<<recovered_state.selected_intent_reference()->bytes
             <<" copy_workspace_after="<<recovered_budget.copy_bytes()
             <<" live_intent_copy_candidate_after="<<*recovered_budget.intent_compaction_bytes
             <<" completion_workspace_after="<<recovered_budget.intent_completion_workspace()
             <<" body_retired="<<released_body_stats.retired_records
             <<" recovery=PASS synthetic_receipt_only=YES\n";
    const auto reference=recovered_state.selected_intent_reference();
    require(reference && recovered.pending_hub_rule_decisions(32).size()==32 &&
            recovered_budget.future_intent_completion_bytes &&
            cycle_budget.future_intent_completion_bytes &&
            *recovered_budget.future_intent_completion_bytes==
                (expected_intents.size()-releasable_source->second.size())*
                    gs::hub::storage::RuleIntentLedger::completion_frame_bytes &&
            *cycle_budget.future_intent_completion_bytes==
                *recovered_budget.future_intent_completion_bytes,
            "bounded publication and exact completion escrow reconstruct independently");
    std::cout<<"WP1_ALL_DOOR_ALERT mib=7.625 accepted="<<accepted
             <<" event_payload_bytes=208 maximum_legal_identity_lengths=1"
             <<" source_bound_three_intents_per_door="
             <<(3U*compound_burst_events*(227U+exact_completion_bytes)+
                32U*(382U+exact_completion_bytes)+2U*(227U+exact_completion_bytes)+
                (268U+exact_completion_bytes)+3U*(346U+exact_completion_bytes))
             <<" high_headroom_events="<<high_headroom_events
             <<" protected_intent_envelope="<<protected_intent_envelope_bytes
             <<" compound_headroom="<<compound_headroom_events
             <<" compound_bursts="<<compound_burst_events
             <<" standalone_high_headroom_met="<<(accepted>=high_headroom_events)
             <<" compound_headroom_met="<<(accepted>=compound_headroom_events)
             <<" compound_bursts_met="<<(accepted>=compound_burst_events)
             <<" refused_at="<<(refusal=="characterization_limit"?0:accepted+1)
             <<" refusal_kind="<<refusal
             <<" refusal_stage="<<refusal_stage
             <<" refusal_charge="<<refusal_charge
             <<" pending="<<expected_intents.size()
             <<" protected_intents="<<expected_intents.size()
             <<" selected_bytes="<<reference->bytes
             <<" live_intent_copy_candidate="<<*recovered_budget.intent_compaction_bytes
             <<" future_completion_bytes="<<*recovered_budget.future_intent_completion_bytes
             <<" copy_workspace="<<budget.copy_bytes()
             <<" completion_reserve="<<budget.intent_completion_workspace()
             <<" identities="<<recovered_state.identities()
             <<" outage_hours="<<static_cast<double>(event_clock-outage_start)/3600.0
             <<" refused_identity_count="<<refused_identity_count
             <<" ledger_recovery=PASS\n";
}

void all_door_source_output_bound_test() {
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;
    rules.quiet_start_minute=0;
    rules.quiet_end_minute=0;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=true;
    rules.daytime_start_minute=0;
    rules.daytime_end_minute=0;
    rules.daytime_inactivity_seconds=300;
    gs::ActivityRuleState state;
    auto value=event(std::numeric_limits<std::uint64_t>::max());
    value.kind=gs::EventKind::DoorOpen;
    value.key.source_id=std::string(24,'r');
    value.key.physical_device_id=std::string(64,'d');
    value.key.session_id=std::numeric_limits<std::uint64_t>::max();
    value.location=std::string(64,'z');
    value.occurred_at=1000000;
    value.received_at=value.occurred_at;
    value.monotonic_ms=static_cast<gs::Milliseconds>(value.occurred_at)*1000;
    const auto immediate=gs::RulesCore::apply_activity_event(
        state,rules,value,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
    require(immediate.size()==1 &&
            immediate.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
            "source-bound DoorOpen immediate quiet-hours output is retained");
    const auto timers=gs::RulesCore::evaluate_activity_timers(
        state,rules,value.occurred_at+300,0,
        {gs::HomeMode::Home,gs::CoverageState::Covered,true});
    require(timers.size()==2 &&
            timers[0].kind==gs::RuleSignalKind::DoorLeftOpen &&
            timers[1].kind==gs::RuleSignalKind::DaytimeInactivity,
            "one DoorOpen anchor can produce both independent eligible timer outputs");
    // Delayed chronological inputs can each be old enough for both timers
    // at the same trusted evaluation time. Threshold / outage arithmetic
    // alone must not reduce the durable alert population.
    gs::ActivityRuleState delayed_state;
    constexpr unsigned delayed_population=6550;
    const auto evaluation_time=value.occurred_at+delayed_population+300;
    unsigned delayed_outputs=0;
    for(unsigned n=0;n<delayed_population;++n) {
        auto delayed=value;
        delayed.key.source_id=std::string(23,'r')+(n%2U==0U?'a':'b');
        delayed.key.sequence=n+1;
        delayed.occurred_at=value.occurred_at+n;
        delayed.received_at=evaluation_time;
        const auto outputs=gs::RulesCore::apply_activity_event(delayed_state,rules,
            delayed,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
        const auto due=gs::RulesCore::evaluate_activity_timers(delayed_state,rules,
            evaluation_time,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
        require(outputs.size()==1 && due.size()==2,
                "delayed chronological DoorOpen retains all three source outputs");
        delayed_outputs+=static_cast<unsigned>(outputs.size()+due.size());
    }
    require(delayed_outputs==3U*delayed_population,
            "timer thresholds alone do not reduce delayed-source output liability");
    std::cout<<"WP1_DELAYED_RULE_BOUND inputs="<<delayed_population
             <<" outputs="<<delayed_outputs<<" same_timer_evaluation_time=1\n";
    std::cout<<"WP1_RULE_OUTPUT_BOUND door_open=3 immediate=1 timer=2"
             <<" compact_frame_bytes_each=227 completion_bytes_each="
             <<gs::hub::storage::RuleIntentLedger::completion_frame_bytes<<'\n';
}

void maximum_identity_context_size_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0), "maximum identity context store recovers empty");

    auto source = event(1);
    source.key.source_id = std::string(24, 'n');
    source.key.physical_device_id = std::string(64, 'p');
    source.key.session_id = UINT64_MAX;
    source.key.sequence = UINT64_MAX;
    const auto canonical = source.key.str();
    require(canonical.size() == 138 && canonical.size() <= 256,
            "EventKey source limits produce the exact canonical maximum");

    gs::hub::storage::IdentityDecisionAuthorityContext authority;
    authority.home_id = std::string(64, 'h');
    authority.hub_device_id = std::string(64, 'b');
    authority.ownership_epoch = 1;
    authority.decided_at_utc = std::numeric_limits<gs::EpochSeconds>::max();
    require(authority.bound(), "maximum identity authority remains valid under source bounds");

    const auto maximum_row_bytes = 117U + canonical.size() + 19U +
        authority.home_id.size() + authority.hub_device_id.size();
    require(maximum_row_bytes == 402U,
            "identity byte model includes full key and Home/Hub authority context");
    auto compact_source = source;
    --compact_source.key.sequence;
    const auto compact_key_bytes = 2U + compact_source.key.physical_device_id.size() +
        compact_source.key.source_id.size() + 16U;
    const auto compact_row_bytes = 117U + compact_key_bytes + 19U +
        authority.home_id.size() + authority.hub_device_id.size();
    require(compact_row_bytes == 370U &&
            state.prepare_identity(source, 1, 1439, nullptr, &authority) &&
            files.files.at("identity.log").size() == maximum_row_bytes &&
            state.confirm_event_publication(1) &&
            state.prepare_identity_compact_key_candidate(compact_source, 2, 1438,
                nullptr, &authority) &&
            files.files.at("identity.log").size() == maximum_row_bytes + compact_row_bytes &&
            state.confirm_event_publication(2),
            "legacy and compact identity rows are durably selected in one mixed ledger");

    auto changed_context_source = compact_source;
    changed_context_source.key.sequence -= 1U;
    auto changed_authority = authority;
    changed_authority.home_id = "Home-B";
    changed_authority.hub_device_id = "Hub-B";
    changed_authority.ownership_epoch = 2;
    --changed_authority.decided_at_utc;
    const auto changed_row_bytes = 117U + changed_context_source.key.str().size() +
        19U + changed_authority.home_id.size() + changed_authority.hub_device_id.size();
    require(changed_row_bytes == 285U &&
            state.prepare_identity(changed_context_source, 3, 1437, nullptr,
                &changed_authority) &&
            files.files.at("identity.log").size() == maximum_row_bytes +
                compact_row_bytes + changed_row_bytes &&
            state.confirm_event_publication(3) &&
            state.save_checkpoint(Bytes{0x5a}, 3),
            "identity authority transition selects a distinct later row without rewriting prior context");

    std::optional<std::uint16_t> minute;
    gs::hub::storage::IdentityDecisionAuthorityContext selected_authority;
    require(state.identity_context(source.key, 1, minute, &source, &selected_authority) &&
            minute == 1439 && selected_authority.home_id == authority.home_id &&
            selected_authority.hub_device_id == authority.hub_device_id &&
            selected_authority.ownership_epoch == authority.ownership_epoch &&
            selected_authority.decided_at_utc == authority.decided_at_utc,
            "legacy maximum identity row preserves exact key, payload and authority");
    require(state.identity_context(compact_source.key, 2, minute, &compact_source,
                &selected_authority) && minute == 1438 &&
            selected_authority.home_id == authority.home_id &&
            selected_authority.hub_device_id == authority.hub_device_id &&
            selected_authority.ownership_epoch == authority.ownership_epoch &&
            selected_authority.decided_at_utc == authority.decided_at_utc,
            "compact identity reconstructs the exact canonical key and authority");
    require(state.identity_context(changed_context_source.key, 3, minute,
                &changed_context_source, &selected_authority) && minute == 1437 &&
            selected_authority.home_id == changed_authority.home_id &&
            selected_authority.hub_device_id == changed_authority.hub_device_id &&
            selected_authority.ownership_epoch == changed_authority.ownership_epoch &&
            selected_authority.decided_at_utc == changed_authority.decided_at_utc,
            "post-transition authority remains independent from earlier identity context");
    require(!state.prepare_identity(source, 1, 1439, nullptr, &changed_authority),
            "same EventKey cannot be rebound to a different Home/Hub/epoch context");
    const auto retain_all = [](void*, const gs::hub::storage::IdentityCompactionRecord&) {
        return gs::hub::storage::IdentityCompactionDisposition::Retain;
    };
    const auto authority_current = [](void*) { return true; };
    gs::security::Key32 replay_digest{};
    replay_digest[0] = 0x38;
    gs::hub::storage::IdentityCompactionPlan compacted;
    require(state.compact_identity(retain_all, nullptr, Bytes{'R','F',1}, 7, 1, 0,
                replay_digest, authority_current, nullptr, 4096, compacted) &&
            compacted.retained_records == 3 && compacted.candidate_record_bytes ==
                maximum_row_bytes + compact_row_bytes + changed_row_bytes,
            "identity copy-on-write compaction preserves mixed keys and authority epochs byte-exactly");

    RuntimeStateStore recovered(files, crypto, key);
    require(recovered.recover(3), "mixed identity rows survive restart");
    selected_authority = {};
    require(recovered.identity_context(source.key, 1, minute, &source,
                &selected_authority) && minute == 1439 &&
            selected_authority.home_id == authority.home_id &&
            selected_authority.hub_device_id == authority.hub_device_id &&
            selected_authority.ownership_epoch == authority.ownership_epoch &&
            selected_authority.decided_at_utc == authority.decided_at_utc &&
            recovered.identity_context(compact_source.key, 2, minute, &compact_source,
                &selected_authority) && minute == 1438 &&
            selected_authority.home_id == authority.home_id &&
            selected_authority.hub_device_id == authority.hub_device_id &&
            selected_authority.ownership_epoch == authority.ownership_epoch &&
            selected_authority.decided_at_utc == authority.decided_at_utc &&
            recovered.identity_context(changed_context_source.key, 3, minute,
                &changed_context_source, &selected_authority) && minute == 1437 &&
            selected_authority.home_id == changed_authority.home_id &&
            selected_authority.hub_device_id == changed_authority.hub_device_id &&
            selected_authority.ownership_epoch == changed_authority.ownership_epoch &&
            selected_authority.decided_at_utc == changed_authority.decided_at_utc &&
            recovered.identity_bytes() == maximum_row_bytes + compact_row_bytes + changed_row_bytes,
            "restart reconstructs mixed keys and both authority epochs without substitution");

    // Candidate only: context is Home/Hub/epoch; decided_at_utc stays in each
    // row. A separate authenticated context frame would be 4 B length prefix,
    // the existing 41 B GCM envelope, and 11 B of context framing plus strings.
    // The candidate root link is conservatively modeled as 4 B ordinal plus
    // the exact 32 B frame digest. Single-use contexts retain the full value.
    const auto full_context_bytes = 19U + authority.home_id.size() +
        authority.hub_device_id.size();
    const auto context_frame_bytes = 56U + authority.home_id.size() +
        authority.hub_device_id.size();
    constexpr std::uint64_t context_reference_and_time_bytes = 4U + 8U;
    constexpr std::uint64_t candidate_root_link_bytes = 4U + 32U;
    const auto repeated_context_current = 2U * full_context_bytes;
    const auto repeated_context_candidate = context_frame_bytes +
        2U * context_reference_and_time_bytes + candidate_root_link_bytes;
    const auto mixed_context_current = repeated_context_current +
        19U + changed_authority.home_id.size() + changed_authority.hub_device_id.size();
    const auto mixed_context_candidate = repeated_context_candidate +
        19U + changed_authority.home_id.size() + changed_authority.hub_device_id.size();
    require(repeated_context_current == 294U && context_frame_bytes == 184U &&
            repeated_context_candidate == 244U && mixed_context_current == 324U &&
            mixed_context_candidate == 274U && mixed_context_current - mixed_context_candidate == 50U,
            "authenticated context reuse candidate counts frame and root costs while retaining single-use fallback");

    const std::uint64_t repeated_max_context_rows = 6550U;
    const auto repeated_max_context_current = repeated_max_context_rows * full_context_bytes;
    const auto repeated_max_context_candidate = repeated_max_context_rows *
        context_reference_and_time_bytes + context_frame_bytes + candidate_root_link_bytes;
    require(repeated_max_context_current == 962850U &&
            repeated_max_context_candidate == 78820U &&
            repeated_max_context_current - repeated_max_context_candidate == 884030U,
            "maximum-field repeated-context sensitivity includes exact GCM frame and root-link cost");
    std::cout << "WP1_IDENTITY_MAX_ROW canonical_key_bytes=" << canonical.size()
              << " home_bytes=" << authority.home_id.size()
              << " hub_bytes=" << authority.hub_device_id.size()
              << " legacy_row_bytes=" << maximum_row_bytes
              << " compact_row_bytes=" << compact_row_bytes
              << " savings_bytes=" << maximum_row_bytes-compact_row_bytes
              << " changed_authority_row_bytes=" << changed_row_bytes
              << " selected_rows=3"
              << " context_reuse_pair_saved_bytes=" <<
                  repeated_context_current-repeated_context_candidate
              << " maximum_6550_same_context_savings_bytes=" <<
                  repeated_max_context_current-repeated_max_context_candidate << '\n';
}

void semantic_result_context_churn_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    StateFiles files;
    RuleIntentStream stream(files,crypto,key);
    RuleIntentLedger ledger(stream,crypto,key);
    IntentStreamReference root;
    require(ledger.recover(root,10,true),"new result ledger starts empty");
    std::vector<HubRuleDecisionIntent> expected;
    unsigned context_frames=0,full_frames=0,compact_frames=0;
    for (unsigned i=0;i<80;++i) {
        HubRuleDecisionIntent intent;
        const gs::EventKey opening{std::string(24,'n'),i+1U,1,std::string(64,'p')};
        auto closing=opening;closing.sequence=2;
        intent.source_event_key=closing.str();
        intent.decision={gs::RuleSignalKind::DoorClosedAfterLongOpen,gs::RuleTone::Expected,
            "door-left-open:"+opening.str(),"door_closed",31,true,true};
        intent.decided_at=1000+i;
        intent.origin_home_id=std::string(60,'h')+std::to_string(i);
        intent.origin_hub_device_id=std::string(64,'b');
        intent.origin_ownership_epoch=i+1;
        std::vector<IntentStreamFrame> frames;
        std::uint64_t ordinary=0,protected_bytes=0;
        require(ledger.prepare_additions({intent},frames,ordinary,protected_bytes),
                "churn result prepares exact source and resolution anchor");
        for (const auto& frame:frames) {
            IntentStreamReference next;
            require(stream.stage(root,frame.kind,frame.plaintext,4U*1024U*1024U,next),
                    "churn result frame stages");
            root=next;
            context_frames+=frame.kind==IntentStreamKind::Context;
            full_frames+=frame.kind==IntentStreamKind::Full;
            compact_frames+=frame.kind==IntentStreamKind::Compact;
        }
        require(ledger.advance(root),"churn selected result advances");
        expected.push_back(std::move(intent));
    }
    require(context_frames==64 && full_frames==16 && compact_frames==64,
            "bounded result contexts exhaust and fall back to full values");
    RuleIntentLedger old_reader(stream,crypto,key);
    const auto before=files.files;
    require(!old_reader.recover(root) && files.files==before,
            "previous result reader rejects extended context without modifying files");
    RuleIntentLedger recovered(stream,crypto,key);
    require(recovered.recover(root,10,true),"result contexts recover with full-value fallback");
    for (const auto& intent:expected) {
        bool found=false,exact=false,completed=false;
        require(recovered.matches(intent,found,exact,completed) && found && exact && !completed,
                "every churn result reconstructs exact canonical payload");
    }
    const auto& first=expected.front();
    IntentStreamFrame completion;
    require(recovered.prepare_completion({first.decision_id(),first.origin_home_id,
                first.origin_hub_device_id,first.origin_ownership_epoch},completion),
            "exact completion selects original result reference");
    require(completion.plaintext.size()==8 && recovered.selected_completion_frame_bytes()==49 &&
            recovered.future_completion_bytes()==80U*49U,
            "new completion escrow charges the exact authenticated ordinal frame");
    IntentStreamReference completed_root;
    require(stream.stage(root,completion.kind,completion.plaintext,4U*1024U*1024U,completed_root) &&
            recovered.advance(completed_root),"completion frame selects one obligation");
    IntentStreamReference compacted;
    require(recovered.compact_to(1,4U*1024U*1024U,compacted) && recovered.verify_compaction(compacted),
            "churn stream compacts and verifies exact context runs");
    auto& candidate_bytes=files.files.at("intent.b");
    candidate_bytes.back()^=1;
    require(!recovered.verify_compaction(compacted),"tampered replacement is rejected before selection");
    candidate_bytes.back()^=1;
    require(recovered.verify_compaction(compacted),"restored replacement verifies against live ledger");
    RuleIntentLedger compacted_reader(stream,crypto,key);
    require(compacted_reader.recover(compacted,10,true) && compacted_reader.pending_count()==79,
            "compacted churn stream recovers all unresolved results");
    for (std::size_t n=1;n<expected.size();++n) {
        bool found=false,exact=false,completed=false;
        require(compacted_reader.matches(expected[n],found,exact,completed) && found && exact && !completed,
                "compaction preserves every unresolved source and resolution reference");
    }
    std::cout<<"WP1_RESULT_CONTEXT_CHURN contexts="<<context_frames<<" full="<<full_frames
        <<" compact="<<compact_frames<<" exact_pending=79 old_reader=REJECTED\n";
}

// Exercise actual authenticated ingress and retained identities across more
// source sessions than the GIC4 context table can represent.
void semantic_identity_session_churn_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    const CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    CapacityFiles disk(4U*1024U*1024U);
    LifecycleCapacity budget;
    OutboxLimits limits;
    limits.segment_bytes=128U*1024U;
    limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true;
    limits.semantic_retirement_enabled=true;
    limits.protected_completion_bytes=51200;
    limits.filesystem_workspace_bytes=768U*1024U;
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key,true);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,"identity churn empty outbox");
    OutboxJournalBackend backend(outbox);
    HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal() &&
            runtime.enable_rule_intent_stream({4U*1024U*1024U,512U*1024U},true),
            "identity churn selects semantic checkpoint");
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;
    rules.quiet_start_minute=0;rules.quiet_end_minute=1439;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=false;
    rules.post_door_inactivity_enabled=false;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    runtime.configure_activity_rules(rules);
    std::array<std::string,6> logical,physical;
    std::array<gs::security::Key32,10> owners{};
    std::array<std::uint64_t,6> sessions{};
    std::array<std::array<std::uint8_t,6>,6> radio_macs{};
    NodeRegistry enrolled(authority.home_id,authority.hub_device_id,10,16);
    for (std::size_t slot=0;slot<6;++slot) {
        logical[slot]=std::string(24,'n');logical[slot][0]=static_cast<char>('0'+slot);
        physical[slot]=std::string(64,'p');physical[slot][0]=static_cast<char>('0'+slot);
        owners[slot].fill(static_cast<std::uint8_t>(0x41U+slot));
        sessions[slot]=41;
        radio_macs[slot]={0x02,0x47,0x53,0x14,0x00,static_cast<std::uint8_t>(slot+1)};
        EnrolledNode node;
        node.device_id=physical[slot];node.p256_public_key.fill(static_cast<std::uint8_t>(0x50U+slot));
        node.p256_public_key[0]=0x04;node.radio_mac=radio_macs[slot];
        node.home_id=authority.home_id;node.hub_id=authority.hub_device_id;
        node.logical_id=logical[slot];node.room="entry";node.function="door";
        node.last_session=sessions[slot];
        require(enrolled.enroll(node)==RegistryResult::Accepted,
                "actual bounded enrollment accepts each independent source");
        const auto admitted=enrolled.find(physical[slot]);
        require(admitted && admitted->enrollment_slot==slot &&
                admitted->enrollment_generation==1,
                "registry assigned stable source slot and generation");
    }
    std::vector<HubRuleDecisionIntent> expected;
    std::vector<SemanticInputProof> original_proofs;
    for (unsigned n=0;n<80;++n) {
        const auto slot=n%6U;
        const auto session=++sessions[slot];
        require(enrolled.rejoin(physical[slot],radio_macs[slot],session)==RegistryResult::Accepted,
                "registry accepts the next authenticated origin session");
        const auto admitted=enrolled.find(physical[slot]);
        require(admitted && admitted->last_session==session,
                "selected enrollment carries the exact origin session");
        runtime.authorize_node(logical[slot],session,true);
        for (unsigned seq=1;seq<=2;++seq) {
            const auto at=1800001000+static_cast<gs::EpochSeconds>(n)*4+seq;
            auto message=make_message(seq);
            message.node_id=logical[slot];message.session_id=session;
            message.event_type=seq==1?gs::EventKind::DoorOpen:gs::EventKind::DoorClosed;
            message.sensor_type=gs::SensorType::Reed;
            message.location="entry";message.occurred_at=at;
            message.monotonic_ms=seq*1000U;
            require(runtime.observe_authenticated_contact(logical[slot],session,
                        static_cast<std::uint64_t>(at)*1000U,at) &&
                    runtime.authenticated_radio_message_callback(message,logical[slot],physical[slot],
                        session,at,static_cast<std::uint64_t>(at)*1000U,
                        admitted->enrollment_slot,admitted->enrollment_generation,owners[slot]),
                    "new authenticated transport and origin session enters ingress");
            const auto result=runtime.run_state_once(600,&authority);
            require(result && result->ack==gs::AckClass::Durable && result->state_changed &&
                    result->rule_signals.size()==(seq==1?1U:0U),
                    "new source-session door episode selects only its necessary concern");
            if (seq==1) {
                HubRuleDecisionIntent intent;
                intent.decision=result->rule_signals.front();intent.decided_at=at;
                intent.source_event_key=result->key.str();
                intent.origin_home_id=authority.home_id;intent.origin_hub_device_id=authority.hub_device_id;
                intent.origin_ownership_epoch=authority.ownership_epoch;
                expected.push_back(intent);
                SemanticInputProof proof;
                require(state.semantic_input_proof(intent.source_event_key,proof),
                        "selected identity proof before GIC compaction");
                original_proofs.push_back(std::move(proof));
            }
        }
    }
    durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch=7;snapshot.generation=1;snapshot.occupancy_mask=0x3f;
    durable::RetirementSnapshotReference reference;
    durable::MemoryBlobStore retirement_storage;
    durable::DurableStore selected_retirement(retirement_storage,crypto,key,7);
    durable::RetirementSnapshotRepository report_repository(retirement_storage,crypto,key,7);
    for (std::size_t slot=0;slot<6;++slot) {
        auto& report=snapshot.nodes[slot];
        const auto admitted=enrolled.find(physical[slot]);
        require(admitted.has_value(),"enrolled source remains selected for retirement reporting");
        report.binding_digest=owners[slot];report.enrollment_generation=admitted->enrollment_generation;
        report.report_generation=1;
        report.current_origin_session=sessions[slot];report.durable_admission_highwater=2;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch=7;wire.generation=report.report_generation;
        wire.current_origin_session=report.current_origin_session;
        wire.durable_admission_highwater=report.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        gs::security::Key32 report_key{};
        require(gs::transport::derive_retirement_report_key(crypto,owners[slot],report_key) &&
                gs::transport::fragment_retirement_report(crypto,report_key,wire,fragments),
                "enrolled source creates an authenticated retirement report");
        report.report_hmac=fragments.report_hmac;
    }
    auto select_retirement=[&]() {
        std::uint8_t mask=0;
        if (reference.valid()) {
            durable::RecoveryState prior;
            require(selected_retirement.recover(prior),"prior enrollment report root recovers");
            mask=prior.recovery_report_bank_mask;
        }
        require(report_repository.prepare_bank(snapshot,mask,reference),
                "enrollment retirement bank is authenticated and prepared");
        durable::Checkpoint checkpoint;
        checkpoint.storage_epoch=7;checkpoint.generation=snapshot.generation;
        checkpoint.report_snapshot=reference;
        require(selected_retirement.checkpoint(checkpoint),
                "enrollment retirement root is durably selected");
        require(report_repository.load(reference,snapshot),
                "selected enrollment retirement bank reloads exactly");
    };
    select_retirement();
    require(outbox.publish_replay_fence(7,reference,outbox.record_count()) &&
            runtime.bind_replay_fence(snapshot,7,reference,outbox),"identity churn report selects all six sources");
    BodyCompactionStats stats;
    require(runtime.compact_semantic_input_bodies(outbox,authority,stats)==ReclaimResult::Reclaimed &&
            stats.retired_records==160,"all retired input bodies remain represented by exact identities");
    IdentityCompactionPlan plan;
    const auto retain=[](void*,const IdentityCompactionRecord&) { return true; };
    require(runtime.plan_identity_compaction(retain,nullptr,plan) &&
            plan.authority_context_count==64 && plan.retained_records>=80 &&
            runtime.compact_identity_generation(4096,plan),
            "GIC4 table exhausts with remaining authenticated full-value rows");
    RuntimeStateStore recovered_state(disk,crypto,key,true);
    recovered_state.bind_lifecycle_capacity(budget);
    HubRuntime recovered(32,backend);
    recovered.bind_runtime_state(recovered_state);
    require(recovered_state.recover(outbox.record_count()) &&
            recovered.bind_replay_fence(snapshot,7,reference,outbox) &&
            recovered.restore_from_journal(),"GIC4 mixed compact/full rows recover after restart");
    for (std::size_t n=0;n<expected.size();++n) {
        const auto& original=original_proofs[n];
        SemanticInputProof proof;
        bool found=false,exact=false,completed=false;
        require(recovered_state.semantic_input_proof(expected[n].source_event_key,proof) &&
                proof.event_ordinal==original.event_ordinal && proof.payload_digest==original.payload_digest &&
                proof.owner.enrollment_slot==original.owner.enrollment_slot &&
                proof.owner.enrollment_generation==original.owner.enrollment_generation &&
                proof.owner.binding_digest==original.owner.binding_digest &&
                proof.authority.home_id==original.authority.home_id &&
                proof.authority.hub_device_id==original.authority.hub_device_id &&
                proof.authority.ownership_epoch==original.authority.ownership_epoch &&
                proof.authority.decided_at_utc==original.authority.decided_at_utc &&
                recovered_state.match_rule_intent(expected[n],found,exact,completed) && found && exact && !completed,
                "every historical authenticated identity and pending concern reconstructs exactly");
    }

    const auto old_owner=enrolled.find(physical[0]);
    require(old_owner.has_value(),"replacement identifies the current physical enrollment");
    EnrolledNode replacement=*old_owner;
    replacement.device_id="replacement-0";replacement.radio_mac={0x02,0x47,0x53,0x14,0x00,0x70};
    replacement.p256_public_key[1]=0x7a;replacement.last_session=0;
    require(enrolled.replace(physical[0],replacement)==RegistryResult::Accepted,
            "NodeRegistry atomically replaces the first physical source owner");
    const auto new_owner=enrolled.find(replacement.device_id);
    require(new_owner && new_owner->enrollment_slot==6 && new_owner->enrollment_generation==1 &&
            enrolled.is_revoked(physical[0]) &&
            enrolled.rejoin(replacement.device_id,replacement.radio_mac,1)==RegistryResult::Accepted,
            "replacement has a distinct enrollment slot and monotonic session");
    const auto registry_snapshot=enrolled.snapshot();
    NodeRegistry registry_after_restart(authority.home_id,authority.hub_device_id,10,16);
    require(registry_after_restart.restore(registry_snapshot) &&
            registry_after_restart.is_revoked(physical[0]) &&
            registry_after_restart.find(replacement.device_id) &&
            registry_after_restart.rejoin(physical[0],radio_macs[0],sessions[0]+1)==RegistryResult::RevokedDevice,
            "replaced enrollment and revocation survive registry snapshot restart");

    const auto new_slot=new_owner->enrollment_slot;
    owners[new_slot].fill(0x7d);
    snapshot.generation=2;snapshot.occupancy_mask=0x7f;
    for (std::size_t slot=0;slot<6;++slot) {
        auto& report=snapshot.nodes[slot];
        report.report_generation=2;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch=7;wire.generation=report.report_generation;
        wire.current_origin_session=report.current_origin_session;
        wire.durable_admission_highwater=report.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        gs::security::Key32 report_key{};
        require(gs::transport::derive_retirement_report_key(crypto,owners[slot],report_key) &&
                gs::transport::fragment_retirement_report(crypto,report_key,wire,fragments),
                "retained owner report advances under authenticated retirement generation");
        report.report_hmac=fragments.report_hmac;
    }
    auto& replacement_report=snapshot.nodes[new_slot];
    replacement_report.binding_digest=owners[new_slot];
    replacement_report.enrollment_generation=new_owner->enrollment_generation;
    replacement_report.report_generation=2;
    replacement_report.current_origin_session=1;
    replacement_report.durable_admission_highwater=0;
    gs::transport::NodeRetirementReportV1 replacement_wire;
    replacement_wire.epoch=7;replacement_wire.generation=2;
    replacement_wire.current_origin_session=1;replacement_wire.durable_admission_highwater=0;
    gs::transport::RetirementFragmentSet replacement_fragments;
    gs::security::Key32 replacement_report_key{};
    require(gs::transport::derive_retirement_report_key(crypto,owners[new_slot],replacement_report_key) &&
            gs::transport::fragment_retirement_report(crypto,replacement_report_key,
                replacement_wire,replacement_fragments),
            "replacement enrollment report carries exact authenticated session floor");
    replacement_report.report_hmac=replacement_fragments.report_hmac;
    select_retirement();
    require(outbox.publish_replay_fence(7,reference,outbox.record_count()) &&
            recovered.bind_replay_fence(snapshot,7,reference,outbox),
            "new retirement root selects replacement while retaining old pending results");

    constexpr gs::EpochSeconds replacement_at=1800001400;
    auto replacement_message=make_message(1);
    replacement_message.node_id=logical[0];replacement_message.session_id=1;
    replacement_message.event_type=gs::EventKind::DoorOpen;
    replacement_message.sensor_type=gs::SensorType::Reed;
    replacement_message.location="entry";replacement_message.occurred_at=replacement_at;
    replacement_message.monotonic_ms=1000;
    recovered.authorize_node(logical[0],1,true);
    require(recovered.observe_authenticated_contact(logical[0],1,
                static_cast<std::uint64_t>(replacement_at)*1000U,replacement_at) &&
            recovered.authenticated_radio_message_callback(replacement_message,logical[0],
                replacement.device_id,1,replacement_at,
                static_cast<std::uint64_t>(replacement_at)*1000U,new_slot,
                new_owner->enrollment_generation,owners[new_slot]),
            "authenticated replacement owner enters exhausted GIC4 table via full-value fallback");
    const auto replacement_result=recovered.run_state_once(600,&authority);
    require(replacement_result && replacement_result->ack==gs::AckClass::Durable &&
            replacement_result->state_changed && replacement_result->rule_signals.size()==1,
            "replacement owner produces one independently durable result");
    HubRuleDecisionIntent replacement_intent;
    replacement_intent.decision=replacement_result->rule_signals.front();
    replacement_intent.decided_at=replacement_at;
    replacement_intent.source_event_key=replacement_result->key.str();
    replacement_intent.origin_home_id=authority.home_id;
    replacement_intent.origin_hub_device_id=authority.hub_device_id;
    replacement_intent.origin_ownership_epoch=authority.ownership_epoch;
    IdentityCompactionPlan replacement_plan;
    require(recovered.plan_identity_compaction(retain,nullptr,replacement_plan) &&
            replacement_plan.authority_context_count==64 &&
            replacement_plan.retained_records>=81,
            "replacement falls back to exact full-value identity without growing GIC4 contexts");

    RuntimeStateStore final_state(disk,crypto,key,true);
    final_state.bind_lifecycle_capacity(budget);
    HubRuntime final_runtime(32,backend);
    final_runtime.bind_runtime_state(final_state);
    require(final_state.recover(outbox.record_count()) &&
            final_runtime.bind_replay_fence(snapshot,7,reference,outbox) &&
            final_runtime.restore_from_journal(),
            "replacement retirement bank and GIC4 identity root recover after restart");
    for (std::size_t n=0;n<expected.size();++n) {
        bool found=false,exact=false,completed=false;
        SemanticInputProof proof;
        require(final_state.semantic_input_proof(expected[n].source_event_key,proof) &&
                proof.event_ordinal==original_proofs[n].event_ordinal &&
                final_state.match_rule_intent(expected[n],found,exact,completed) &&
                found && exact && !completed,
                "all pre-replacement results preserve exact identity and obligation");
    }
    bool replacement_found=false,replacement_exact=false,replacement_completed=false;
    SemanticInputProof replacement_proof;
    require(final_state.semantic_input_proof(replacement_intent.source_event_key,replacement_proof) &&
            replacement_proof.owner.enrollment_slot==new_slot &&
            replacement_proof.owner.enrollment_generation==new_owner->enrollment_generation &&
            replacement_proof.owner.binding_digest==owners[new_slot] &&
            final_state.match_rule_intent(replacement_intent,replacement_found,
                replacement_exact,replacement_completed) && replacement_found &&
            replacement_exact && !replacement_completed,
            "replacement fallback identity and independent result survive selected-root restart");
    std::cout<<"WP1_GIC4_SESSION_CHURN sources=6 sessions=80 inputs=160 contexts="
        <<unsigned(plan.authority_context_count)<<" retained="<<plan.retained_records
        <<" fenced="<<plan.fenced_records<<" references="<<plan.authority_context_references
        <<" candidate_bytes="<<plan.candidate_record_bytes<<" exact_results=80"
        <<" replacement=NodeRegistry contexts_after_fallback="
        <<unsigned(replacement_plan.authority_context_count)
        <<" retained_after_replacement="<<replacement_plan.retained_records
        <<" candidate_bytes_after_replacement="<<replacement_plan.candidate_record_bytes
        <<" exact_results_after_replacement=81"
        <<" restart=PASS\n";
}

// Two actual 48-hour schedules with a real partial modeled backend drain
// between them. All receipts originate from the authenticated host-result
// transport; the carry-in is never inserted directly into the result ledger.
template<class Disk>
void semantic_repeated_outages_campaign(Disk& disk, std::uint64_t first_count, std::uint64_t second_count,
        std::uint64_t partition, const char* allocation_kind, bool expect_backpressure=false) {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    const CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    constexpr std::uint64_t session=42;
    OutboxLimits limits;
    limits.segment_bytes=128U*1024U;limits.segment_count=16;
    limits.completion_escrow_enabled=true;limits.body_retirement_enabled=true;
    limits.semantic_retirement_enabled=true;
    limits.protected_completion_bytes=51200;limits.filesystem_workspace_bytes=768U*1024U;
    std::array<std::string,6> logical,physical;
    std::array<gs::security::Key32,6> owners{};
    std::array<std::uint64_t,6> sequences{};
    sequences.fill(100);
    durable::MemoryBlobStore retirement_storage;
    durable::DurableStore selected_retirement(retirement_storage,crypto,key,7);
    durable::RetirementSnapshotRepository report_repository(retirement_storage,crypto,key,7);
    durable::RetirementSnapshot report;
    report.storage_epoch=7;report.generation=1;report.occupancy_mask=0x3f;
    durable::RetirementSnapshotReference reference;

    for (std::size_t slot=0;slot<6;++slot) {
        logical[slot]=std::string(24,'n');logical[slot][0]=static_cast<char>('0'+slot);
        physical[slot]=std::string(64,'p');physical[slot][0]=static_cast<char>('0'+slot);
        owners[slot].fill(static_cast<std::uint8_t>(0x41U+slot));
        auto& node=report.nodes[slot];node.binding_digest=owners[slot];
        node.enrollment_generation=9;node.report_generation=1;
        node.current_origin_session=session;node.durable_admission_highwater=sequences[slot];
    }
    const auto select_retirement=[&]() {
        for(std::size_t slot=0;slot<6;++slot) {
            auto& node=report.nodes[slot];
            gs::transport::NodeRetirementReportV1 wire;
            wire.epoch=7;wire.generation=node.report_generation;
            wire.current_origin_session=session;
            wire.durable_admission_highwater=node.durable_admission_highwater;
            gs::transport::RetirementFragmentSet fragments;
            gs::security::Key32 report_key{};
            require(gs::transport::derive_retirement_report_key(crypto,owners[slot],report_key) &&
                    gs::transport::fragment_retirement_report(crypto,report_key,wire,fragments),
                    "canonical Node retirement report is authenticated");
            node.report_hmac=fragments.report_hmac;
        }
        durable::RecoveryState current;
        std::uint8_t mask=0;
        if(reference.valid()) {
            require(selected_retirement.recover(current),"prior retirement selector recovers");
            mask=current.recovery_report_bank_mask;
        }
        require(report_repository.prepare_bank(report,mask,reference),"authenticate selected retirement bank");
        durable::Checkpoint checkpoint;
        checkpoint.storage_epoch=7;checkpoint.generation=report.generation;
        checkpoint.report_snapshot=reference;
        require(selected_retirement.checkpoint(checkpoint),"durable separate retirement selector");
        require(report_repository.load(reference,report),"authenticated retirement report reload");
    };
    select_retirement();
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;rules.quiet_start_minute=0;rules.quiet_end_minute=1439;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=true;rules.daytime_start_minute=0;rules.daytime_end_minute=1439;
    rules.daytime_inactivity_seconds=300;
    rules.post_door_inactivity_enabled=true;rules.post_door_inactivity_seconds=300;
    rules.morning_sequence_enabled=false;rules.night_activity_enabled=false;
    std::unique_ptr<LifecycleCapacity> budget;
    std::unique_ptr<DurableEventOutbox> outbox;
    std::unique_ptr<RuntimeStateStore> state;
    std::unique_ptr<OutboxJournalBackend> backend;
    std::unique_ptr<HubRuntime> runtime;
    const auto boot=[&](bool fresh) {
        runtime.reset();backend.reset();state.reset();outbox.reset();budget.reset();
#ifdef GS148_REAL_LITTLEFS
        if constexpr (std::is_same_v<Disk,gs::host::storage::LittleFsMemoryStore>) {
            if(!fresh) disk.remount();
        }
#endif
        retirement_storage.power_cycle();
        durable::RecoveryState owner;
        require(selected_retirement.recover(owner) && owner.checkpoint.report_snapshot &&
                owner.checkpoint.report_snapshot->bank==reference.bank &&
                owner.checkpoint.report_snapshot->generation==reference.generation &&
                owner.checkpoint.report_snapshot->digest==reference.digest && report_repository.load(reference,report),
                "restart selects authenticated retirement snapshot from separate owner storage");
        budget=std::make_unique<LifecycleCapacity>();
        outbox=std::make_unique<DurableEventOutbox>(disk,crypto,key,limits);
        state=std::make_unique<RuntimeStateStore>(disk,crypto,key,true);
        outbox->bind_lifecycle_capacity(*budget);state->bind_lifecycle_capacity(*budget);
        require(outbox->recover()==(fresh?OutboxRecovery::Empty:OutboxRecovery::Ready),"repeated full outage outbox recovers");
        backend=std::make_unique<OutboxJournalBackend>(*outbox);
        runtime=std::make_unique<HubRuntime>(32,*backend);
        runtime->bind_runtime_state(*state);
        if(fresh) {
            require(runtime->restore_from_journal() &&
                    runtime->enable_rule_intent_stream({static_cast<std::uint32_t>(partition),512U*1024U},true) &&
                    outbox->publish_replay_fence(7,reference,outbox->record_count()) &&
                    runtime->bind_replay_fence(report,7,reference,*outbox),"fresh six-source semantic selection");
            runtime->configure_activity_rules(rules);
        } else {
            require(state->recover(outbox->record_count()),"restart recovers selected semantic state");
            const auto bind=runtime->bind_replay_fence_diagnostic(report,7,reference,*outbox);
            if(bind!=ReplayFenceBindResult::Bound)
                std::cerr<<"WP1_RESTART_FENCE result="<<static_cast<unsigned>(bind)
                         <<" ordinal="<<outbox->record_count()<<" report="<<report.generation<<'\n';
            require(bind==ReplayFenceBindResult::Bound,"restart binds exact selected report");
            require(runtime->restore_from_journal(),"restart restores selected reducer");
        }
        for (std::size_t slot=0;slot<6;++slot) runtime->authorize_node(logical[slot],session,true);
    };
    std::map<std::string,HubRuleDecisionIntent> expected;
    std::set<std::string> accepted_keys;
    std::map<std::string,std::string> committed;
    const auto remember=[&](const std::vector<gs::RuleSignalDecision>& signals,gs::EpochSeconds at,
            const std::string& input) {
        for (const auto& signal:signals) {
            HubRuleDecisionIntent intent;
            intent.decision=signal;intent.decided_at=at;intent.source_event_key=input;
            if (input.empty()) {
                const auto separator=signal.stable_key.find(':');
                require(separator!=std::string::npos,"timer has exact stable anchor");
                intent.source_event_key=signal.stable_key.substr(separator+1);
            }
            intent.origin_home_id=authority.home_id;intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            require(expected.emplace(intent.decision_id(),intent).second,"independent result identity unique");
        }
    };
    std::uint64_t retired_bodies=0;
    bool refused_input=false;
    std::uint64_t refused_ordinal=0;
    AdmissionRefusalStage refusal_stage=AdmissionRefusalStage::None;
    const auto maintenance=[&]() {
        bool changed=false;
        for (std::size_t slot=0;slot<6;++slot)
            changed=changed || report.nodes[slot].durable_admission_highwater!=sequences[slot];
        if(changed) {
            ++report.generation;
            for (std::size_t slot=0;slot<6;++slot) {
                auto& node=report.nodes[slot];node.report_generation=static_cast<std::uint32_t>(report.generation);
                node.durable_admission_highwater=sequences[slot];
            }
            select_retirement();
            require(outbox->publish_replay_fence(7,reference,outbox->record_count()) &&
                    runtime->bind_replay_fence(report,7,reference,*outbox),"delayed Node retirement generation selects actual ACK floor");
        }
        BodyCompactionStats stats;
        const auto result=runtime->compact_semantic_input_bodies(*outbox,authority,stats);
        require(result==ReclaimResult::Reclaimed || result==ReclaimResult::NoRecords,"repeated outage eligible body compaction");
        retired_bodies+=stats.retired_records;
        IdentityCompactionPlan plan;
        const auto retain=[](void*,const IdentityCompactionRecord&) { return true; };
        require(runtime->plan_identity_compaction(retain,nullptr,plan),"exact identity plan with pending result dependencies");
        if(plan.fenced_records || plan.revoked_records || !state->semantic_identity_compaction_active())
            require(runtime->compact_identity_generation(4096,plan),"bounded identity generation selection");
    };
    const auto arrival=[&](std::uint64_t ordinal,gs::EpochSeconds at) {
        const auto slot=static_cast<unsigned>((ordinal/2U)%6U);
        for(unsigned n=0;n<6;++n) require(runtime->observe_authenticated_contact(logical[n],session,
                    static_cast<std::uint64_t>(at)*1000U,at),"all six sources maintain independent coverage");
        auto message=make_message(sequences[slot]+1);
        message.node_id=logical[slot];message.session_id=session;
        message.event_type=ordinal%2U?gs::EventKind::DoorClosed:gs::EventKind::DoorOpen;
        message.sensor_type=gs::SensorType::Reed;message.location=std::string(64,'z');
        message.occurred_at=at-30*60*60;message.monotonic_ms=static_cast<gs::Milliseconds>(at)*1000U;
        const auto enqueue=[&]() {
            return runtime->authenticated_radio_message_callback(message,logical[slot],physical[slot],session,
                at,static_cast<std::uint64_t>(at)*1000U,slot,9,owners[slot]);
        };
        const auto prior_records=outbox->record_count();
        require(enqueue(),"full-outage arrival enters authenticated ingress");
        auto result=runtime->run_state_once(600,&authority);
        if(result && result->ack!=gs::AckClass::Durable) {
            const auto prior=outbox->record_count();
            require(!state->has_prepared_identity() && runtime->durable_admission_open(),"safe deferral leaves prior selection intact");
            maintenance();require(outbox->record_count()==prior && enqueue(),"reclaimed capacity retries original input");
            result=runtime->run_state_once(600,&authority);
        }
        if(!result || result->ack!=gs::AckClass::Durable) {
            std::cerr<<"WP1_REPEATED_REFUSAL ordinal="<<ordinal<<" stage="
                <<(result?static_cast<unsigned>(result->refusal_stage):255U)<<" inputs="<<accepted_keys.size()
                <<" pending="<<(expected.size()-committed.size())<<'\n';
            if (expect_backpressure) {
                refused_input=true;refused_ordinal=ordinal;
                refusal_stage=result?result->refusal_stage:AdmissionRefusalStage::None;
                require(outbox->record_count()==prior_records && !state->has_prepared_identity() &&
                        runtime->durable_admission_open(),
                        "capacity refusal preserves selected roots and leaves retry available");
                return false;
            }
        }
        require(result && result->ack==gs::AckClass::Durable && result->state_changed,"full repeated-outage workload admitted");
        ++sequences[slot];require(accepted_keys.insert(result->key.str()).second,"exact input accepted once");
        remember(result->rule_signals,at,result->key.str());
        auto candidate=runtime->activity_state();
        const auto due=gs::RulesCore::evaluate_activity_timers(candidate,rules,at,600,
            {gs::HomeMode::Home,gs::CoverageState::Covered,true});
        auto timers=runtime->activity_timers(at,600,true,&authority);
        if(timers.empty() && !due.empty()) {
            maintenance();
            timers=runtime->activity_timers(at,600,true,&authority);
        }
        require(timers.size()==due.size() && std::equal(timers.begin(),timers.end(),due.begin(),
                [](const auto& a,const auto& b) { return a.kind==b.kind && a.stable_key==b.stable_key; }),
                "all independently due timer results selected without silent deferral");
        remember(timers,at,{});
        if((ordinal+1U)%512U==0) maintenance();
        return true;
    };
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(CloudAuthorityBinding& out) override {out=binding;return true;}
        bool original_event_owned(const gs::DomainEvent&,const CloudAuthorityBinding& current) override {return current==binding;}
    } current_authority;
    struct Transport final : CloudBackendTransport {
        RuntimeStateStore& state;
        const std::map<std::string,HubRuleDecisionIntent>& expected;
        std::map<std::string,std::string>& committed;
        Transport(RuntimeStateStore& s,const std::map<std::string,HubRuleDecisionIntent>& e,
            std::map<std::string,std::string>& c):state(s),expected(e),committed(c) {}
        BackendCommitReply submit(const BackendCommitRequest&) override {return {};}
        HubRuleDecisionReply submit_host_semantic_hub_rule_decision(const CloudAuthorityBinding& binding,
                const HostSemanticHubRuleDecisionRequest& request) override {
            const auto id=request.decision.decision_id();const auto it=expected.find(id);
            if(request.version!=1 || !request.local_completion || it==expected.end() ||
                !(it->second.origin_binding()==binding) || request.local_completion->selected_decision_id!=id ||
                !state.verify_host_semantic_local_completion_proof(*request.local_completion)) return {};
            const auto payload=HubRuleDecisionRequest{it->second.decision,it->second.decided_at,it->second.source_event_key}.json_body();
            if(payload!=request.decision.json_body()) return {HubRuleDecisionReplyStatus::Conflict,false};
            const auto inserted=committed.emplace(id,payload);
            if(!inserted.second && inserted.first->second!=payload) return {HubRuleDecisionReplyStatus::Conflict,false};
            return {HubRuleDecisionReplyStatus::Committed,!inserted.second};
        }
    };
    constexpr gs::EpochSeconds start=1800000000;
    constexpr std::uint64_t continuing_count=12;
    const auto drain=[&](std::size_t retain) {
        bool continuing_arrivals=false;
        Transport transport(*state,expected,committed);
        CloudSyncWorker worker(runtime->journal(),*runtime,current_authority,transport);
        while(expected.size()-committed.size()>retain) {
            const auto limit=std::min<std::size_t>(8,expected.size()-committed.size()-retain);
            require(worker.refresh_hub_rule_decision_snapshot(),"selected backend proof window refreshes");
            const auto result=worker.run_host_semantic_hub_rule_decision_once(true,0,limit);
            std::vector<HubRuleDecisionReceipt> receipts;
            require(result.completed==limit && worker.take_hub_rule_decision_receipts(receipts) && receipts.size()==limit,
                    "exact backend model commits bounded pending results");
            for(const auto& receipt:receipts) {
                require(runtime->acknowledge_hub_rule_decision(receipt),"exact semantic receipt durably selected");
                worker.finish_hub_rule_decision_receipt(receipt,true);
            }
            if(!retain && !continuing_arrivals) {
                for(std::uint64_t n=0;n<continuing_count;++n)
                    require(arrival(second_count+n,start+2*172800+3600+(n+1)*60),
                            "continuing recovery arrival admitted after exact drain");
                continuing_arrivals=true;
            }
        }
#ifdef GS148_REAL_LITTLEFS
        if constexpr (std::is_same_v<Disk,gs::host::storage::LittleFsMemoryStore>) {
            using Cut=gs::host::storage::LittleFsMemoryStore::Cut;
            disk.publication_cut("application.head",retain?Cut::BeforeRename:Cut::AfterRename);
            require(!state->compact_rule_intent_stream() && disk.halted(),
                    "actual LittleFS selected checkpoint interruption reached");
            std::cout<<"WP1_LITTLEFS_CUT retain="<<retain<<std::endl;
            boot(false);
            require(runtime->pending_hub_rule_decisions(32).size()==retain,
                    "actual LittleFS interrupted copy recovers exact pending count");
            if(retain) {
                require(state->compact_rule_intent_stream(),"retry unpublished replacement");
                gs::host::storage::LittleFsMemoryStore rejected(disk.image());
                const auto before=rejected.image();
                RuntimeStateStore legacy(rejected,crypto,key);
                require(!legacy.recover(outbox->record_count()) && rejected.image()==before,
                        "default reader rejects GSI14 before persistent mutation");
                bool found=false;std::uint32_t size=0;
                require(rejected.state_size("application.head",found,size) && found && size>41,
                        "authenticated lineage checkpoint available");
                Bytes blob(size),plain;
                require(rejected.state_read("application.head",0,blob.data(),blob.size()) && blob[4]==6,
                        "lineage checkpoint uses incompatible object type");
                gs::security::Nonce12 nonce{};
                gs::security::GcmTag tag{};
                std::copy_n(blob.begin()+13,nonce.size(),nonce.begin());
                std::copy_n(blob.begin()+25,tag.size(),tag.begin());
                const Bytes aad(blob.begin(),blob.begin()+13);
                const Bytes runtime_key_label{'g','s','-','r','u','n','t','i','m','e','-','v','1'};
                gs::security::Key32 runtime_key{};
                require(crypto.hkdf_sha256(key,runtime_key_label,runtime_key_label,runtime_key) &&
                        crypto.open_aes256_gcm(runtime_key,nonce,aad,Bytes(blob.begin()+41,blob.end()),tag,plain) &&
                        plain.size()>105 && plain[3]==14,"decode authenticated lineage for conflict injection");
                plain[73]^=0x80; // exact identity-root anchor digest
                Bytes cipher;
                require(crypto.random_bytes(nonce.data(),nonce.size()) &&
                        crypto.seal_aes256_gcm(runtime_key,nonce,aad,plain,cipher,tag),"authenticated mismatched anchor fixture");
                blob=aad;blob.insert(blob.end(),nonce.begin(),nonce.end());
                blob.insert(blob.end(),tag.begin(),tag.end());blob.insert(blob.end(),cipher.begin(),cipher.end());
                require(rejected.state_replace("application.head",blob),"inject inconsistent selected lineage");
                const auto inconsistent=rejected.image();
                RuntimeStateStore conflict(rejected,crypto,key,true);
                require(!conflict.recover(outbox->record_count()) && rejected.image()==inconsistent,
                        "authenticated inconsistent anchor rejected before identity cleanup");
                std::cout<<"WP1_LINEAGE_CONFLICT_AND_DEFAULT_READER PASS\n";
            }
        } else
#endif
        require(state->compact_rule_intent_stream(),"completed result frames compact with live obligations intact");
        maintenance();
    };
    boot(true);
    for(std::uint64_t n=0;n<first_count;++n)
        require(arrival(n,start+n*172800U/(first_count-1)),"first 48-hour population admitted");
    maintenance();
    const auto first_results=expected.size();
    require(first_results>32,"first actual 48h HIGH outage generates carry-in");
    drain(32);
    require(expected.size()-committed.size()==32,"actual partial drain leaves 32 independently selected obligations");
    boot(false);
    require(runtime->pending_hub_rule_decisions(32).size()==32,"restart retains actual prior-outage carry-in");
    for(std::uint64_t n=0;n<second_count;++n) {
        if (!arrival(n,start+172800+3600+n*172800U/(second_count-1))) break;
    }
    if (expect_backpressure) {
        require(refused_input && refusal_stage==AdmissionRefusalStage::OutboxWorkspace,
                "4 MiB reports its first exact insufficient-workspace refusal");
        boot(false);
        require(outbox->record_count()==accepted_keys.size() && accepted_keys.size()==7247,
                "restart retains exactly the inputs durably accepted before backpressure");
        for (const auto& entry:expected) if(!committed.count(entry.first)) {
            bool found=false,exact=false,completed=false;
            require(state->match_rule_intent(entry.second,found,exact,completed) &&
                    found && exact && !completed,
                    "all accepted uncommitted outcomes survive the 4 MiB refusal restart");
        }
        for (const auto& key_string:accepted_keys) {
            bool raw=false;
            require(outbox->backend_completed(key_string,raw) && !raw,
                    "4 MiB backpressure does not fabricate a raw source receipt");
        }
        std::cout<<"WP1_FULL_REPEATED_BACKPRESSURE inputs="<<accepted_keys.size()
            <<" first_inputs="<<first_count<<" second_inputs="<<(accepted_keys.size()-first_count)
            <<" refused_second_ordinal="<<refused_ordinal
            <<" refusal_stage=OutboxWorkspace pending="<<(expected.size()-committed.size())
            <<" peak_allocation="<<disk.peak_observed_bytes
            <<" restarts=3 accepted_ledger=EXACT raw_receipts=0 PASS\n";
        return;
    }
    require(!refused_input,"unbounded selected population has no unexpected refusal");
    maintenance();
    boot(false);
    for(const auto& entry:expected) if(!committed.count(entry.first)) {
        bool found=false,exact=false,completed=false;
        require(state->match_rule_intent(entry.second,found,exact,completed) && found && exact && !completed,
                "second restart preserves every accepted outstanding result");
    }
    const auto second_results=expected.size()-first_results;
    drain(0);boot(false);
    require(runtime->pending_hub_rule_decisions(32).empty() && committed.size()==expected.size() &&
            accepted_keys.size()==first_count+second_count+continuing_count && outbox->record_count()==accepted_keys.size(),
            "eventual exact result reconciliation after both 48-hour outages");
    for(const auto& key_string:accepted_keys) {
        bool raw=false;
        require(outbox->backend_completed(key_string,raw) && !raw,"semantic completion never fabricates raw source receipt");
    }
    std::cout<<"WP1_FULL_REPEATED_OUTAGES inputs="<<accepted_keys.size()<<" first_inputs="<<first_count
        <<" second_inputs="<<second_count<<" recovery_arrivals="<<continuing_count<<" first_results="
        <<first_results<<" carry_in=32 second_results="<<second_results<<" recovery_results="
        <<expected.size()-first_results-second_results<<" exact_committed="<<committed.size()
        <<" retired_bodies="<<retired_bodies<<" allocation_kind="<<allocation_kind<<" peak_allocation="<<disk.peak_observed_bytes
        <<" duration_seconds_each=172800 restarts=3 raw_receipts=0 PASS\n";
}

void semantic_full_repeated_outages_test() {
    constexpr std::uint64_t partition=7U*1024U*1024U;
    CapacityFiles disk(partition);
    semantic_repeated_outages_campaign(disk,3552,6550,partition,"modeled");
}
#ifdef GS148_REAL_LITTLEFS
void semantic_littlefs_outages_test() {
    constexpr std::uint64_t partition=4U*1024U*1024U;
    gs::host::storage::LittleFsMemoryStore disk(partition);
    semantic_repeated_outages_campaign(disk,120,240,partition,"littlefs");
    std::cout<<"WP1_LITTLEFS_IO reads="<<disk.reads<<" programs="<<disk.programs
             <<" erases="<<disk.erases<<'\n';
}
void semantic_littlefs_full_outages_test(std::uint64_t partition, const char* label) {
    gs::host::storage::LittleFsMemoryStore disk(partition);
    semantic_repeated_outages_campaign(disk,3552,6550,partition,label,partition==4U*1024U*1024U);
    std::cout<<"WP1_LITTLEFS_FULL_IO reads="<<disk.reads<<" programs="<<disk.programs
             <<" erases="<<disk.erases<<'\n';
}
#endif

void hub_runtime_delayed_temporal_bound_test(
        std::uint64_t synthetic_capacity_bytes=7625ULL*1024ULL*1024ULL/1000ULL,
        bool expanded_storage_profile=false,
        bool raised_host_identity_limit=false,
        bool mixed_source_max_profile=false,
        bool semantic_candidate=false,
        bool full_duration=false) {
    using gs::hub::HubRuleDecisionIntent;
    using gs::hub::storage::LifecycleCapacity;
    using gs::hub::storage::BodyCompactionStats;
    using gs::hub::storage::IdentityCompactionPlan;
    const auto mib_bytes=synthetic_capacity_bytes;
    constexpr std::uint64_t maximum_counter=std::numeric_limits<std::uint64_t>::max();
    constexpr std::uint64_t requested_inputs=6550;
    constexpr std::uint64_t evaluation_time=2000000;
    constexpr std::uint64_t timer_cadence_seconds=5;
    constexpr std::uint64_t delayed_source_age_seconds=30U*60U*60U;
    constexpr std::uint64_t completion_bytes=
        gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
    const std::uint64_t protected_outputs_per_event=expanded_storage_profile?3U:2U;
    const std::uint64_t protected_intent_envelope_bytes=mixed_source_max_profile
        ? (4U*227U+3U*3274U*227U+3275U*(382U+227U+268U)+19651U*completion_bytes+
            32U*(382U+completion_bytes)+(2U*227U+268U+3U*346U)+
            6U*completion_bytes+181U)
        : protected_outputs_per_event*requested_inputs*(227U+completion_bytes)+
            32U*(382U+completion_bytes)+2U*(227U+completion_bytes)+
            (268U+completion_bytes)+3U*(346U+completion_bytes);
    // GSI12 reserves the actual selected output/completion pairs progressively.
    // Keep a 512 KiB stream floor for still-unmaterialized protected work; the
    // 19,651 bound remains a sensitivity measurement, not an always-empty
    // up-front reservation that prevents the semantic path from selecting its
    // first input. LifecycleCapacity keeps its independent protected reserve.
    const auto selected_protected_floor = semantic_candidate
        ? 512U*1024U : protected_intent_envelope_bytes;
    const gs::hub::CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    CapacityFiles disk(mib_bytes,expanded_storage_profile?64U:32U);
    LifecycleCapacity budget;
    OutboxLimits limits;
    limits.segment_bytes=128U*1024U;
    limits.segment_count=expanded_storage_profile?32U:16U;
    limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true; // Host recovery oracle only.
    limits.semantic_retirement_enabled=semantic_candidate;
    limits.protected_completion_bytes=51200;
    limits.filesystem_workspace_bytes=expanded_storage_profile?8U*1024U*1024U:768U*1024U;
    DurableEventOutbox outbox(disk,crypto,key,limits);
    RuntimeStateStore state(disk,crypto,key,semantic_candidate);
    if(raised_host_identity_limit) {
        require(expanded_storage_profile &&
                state.set_host_identity_limit_for_test(2U*1024U*1024U),
                "full temporal diagnostic raises only the host fixture identity quota before recovery");
    }
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty,
            "delayed HubRuntime fixture starts with an empty selected outbox");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"delayed HubRuntime fixture restores");

    const auto logical_id=[](unsigned node) {
        std::string id(24,'r');id.front()=static_cast<char>('0'+node);return id;
    };
    const auto physical_id=[](unsigned node) {
        std::string id(64,'d');id.front()=static_cast<char>('0'+node);return id;
    };
    for(unsigned node=0;node<6;++node) {
        runtime.authorize_node(logical_id(node),maximum_counter,true);
        require(runtime.observe_authenticated_contact(logical_id(node),maximum_counter,
            evaluation_time*1000U,evaluation_time),
            "all six nodes hold trusted current coverage during delayed replay");
    }
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;
    rules.quiet_start_minute=0;rules.quiet_end_minute=0;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=true;
    rules.daytime_start_minute=0;rules.daytime_end_minute=0;
    rules.daytime_inactivity_seconds=300;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    if(mixed_source_max_profile) {
        rules.post_door_inactivity_enabled=true;
        rules.post_door_inactivity_seconds=300;
        rules.morning_sequence_enabled=true;
        rules.morning_sequence_strict_order=true;
        rules.morning_start_minute=0;rules.morning_end_minute=0;
        rules.morning_sequence_window_seconds=86400;
        rules.morning_steps={{"bedroom",true,true},{"bathroom",true,true},
            {"night-room",true,true}};
        rules.night_activity_enabled=true;
        rules.night_start_minute=0;rules.night_end_minute=0;
        rules.night_bathroom_location="night-room";
        rules.night_common_location="night-room";
        rules.night_bathroom_visit_threshold=1;
        rules.night_common_visit_threshold=1;
        rules.night_visit_merge_seconds=300;
    }
    runtime.configure_activity_rules(rules);

    std::array<std::uint64_t,6> next_sequence{};
    next_sequence.fill(maximum_counter-requested_inputs-64U);
    std::array<std::array<std::uint8_t,32>,6> semantic_owner_digests{};
    for(std::uint8_t node=0;node<6;++node)
        semantic_owner_digests[node].fill(static_cast<std::uint8_t>(0x40U+node));
    std::map<std::string,Bytes> accepted_payloads;
    std::vector<HubRuleDecisionIntent> expected_intents;
    std::array<std::uint64_t,9> output_kinds{};
    const auto remember_signals=[&](const std::vector<gs::RuleSignalDecision>& signals,
            gs::EpochSeconds decided_at,const std::string& source_event_key) {
        for(const auto& signal:signals) {
            ++output_kinds.at(static_cast<std::size_t>(signal.kind));
            HubRuleDecisionIntent intent;
            intent.decision=signal;
            intent.decided_at=decided_at;
            intent.source_event_key=source_event_key;
            if(source_event_key.empty() && signal.kind==gs::RuleSignalKind::DoorLeftOpen) {
                constexpr char prefix[]="door-left-open:";
                require(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0,
                        "door timer retains its source-key prefix");
                intent.source_event_key=signal.stable_key.substr(sizeof(prefix)-1);
            } else if(source_event_key.empty() &&
                      signal.kind==gs::RuleSignalKind::PostDoorInactivity) {
                intent.source_event_key=runtime.activity_state().last_activity_event_id;
            }
            intent.origin_home_id=authority.home_id;
            intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            expected_intents.push_back(std::move(intent));
        }
    };
    const auto same_intent=[](const HubRuleDecisionIntent& left,
                              const HubRuleDecisionIntent& right) {
        return left.decision_id()==right.decision_id() &&
            left.origin_binding()==right.origin_binding() &&
            gs::hub::HubRuleDecisionRequest{left.decision,left.decided_at,left.source_event_key}.json_body()==
            gs::hub::HubRuleDecisionRequest{right.decision,right.decided_at,right.source_event_key}.json_body();
    };
    const auto queue_authenticated_value=[&](std::uint8_t node,const gs::DomainEvent& value) {
        auto message=make_message(value.key.sequence);
        message.node_id=value.key.source_id;
        message.session_id=value.key.session_id;
        message.event_type=value.kind;
        message.sensor_type=value.kind==gs::EventKind::Motion
            ? gs::SensorType::Pir : gs::SensorType::Reed;
        message.location=value.location;
        message.monotonic_ms=value.monotonic_ms;
        message.occurred_at=value.occurred_at;
        const bool accepted=runtime.authenticated_radio_message_callback(message,value.key.source_id,
            value.key.physical_device_id,value.key.session_id,value.received_at,
            static_cast<std::uint64_t>(value.monotonic_ms),node,9,
            semantic_owner_digests[node]);
        if(!accepted) std::cerr<<"WP1_SEMANTIC_INPUT_QUEUE_REFUSAL slot="<<unsigned(node)
            <<" event_key="<<value.key.str()<<" valid_message="<<gs::valid_node_message(message)
            <<" admission_open="<<runtime.durable_admission_open()<<'\n';
        return accepted;
    };

    if(semantic_candidate) {
        if(!runtime.enable_rule_intent_stream({static_cast<std::uint32_t>(mib_bytes),
                static_cast<std::uint32_t>(selected_protected_floor)},true)) {
            std::cout<<"WP1_SEMANTIC_CAPACITY synthetic_capacity="<<mib_bytes
                     <<" semantic_candidate=1 stop=semantic_selection_refusal"
                     <<" refusal=protected_root_or_copy_reserve requested_inputs="
                     <<requested_inputs<<" source_output_sensitivity=19651"
                     <<" legacy_carry_in_supported=0\n";
            return;
        }
    } else {
        // Preserve the supported 32 legacy result obligations. The production
        // source-COMMITTED reader remains the selection authority for them.
        for(unsigned ordinal=0;ordinal<32;++ordinal) {
            const auto node=ordinal%6;
            auto value=event(++next_sequence[node]);
            value.key.source_id=logical_id(node);
            value.key.session_id=maximum_counter;
            value.key.physical_device_id=physical_id(node);
            value.kind=gs::EventKind::DoorOpen;
            value.location=std::string(64,'z');
            value.occurred_at=evaluation_time-3U*86400U+ordinal;
            value.received_at=evaluation_time;
            value.monotonic_ms=static_cast<gs::Milliseconds>(evaluation_time)*1000U;
            Bytes payload;
            require(gs::hub::HubJournal::encode_event_payload(value,payload) && payload.size()==208U,
                    "carry-in uses the maximum source-supported event encoding");
            require(runtime.radio_callback(value),"carry-in event enters HubRuntime ingress");
            const auto result=runtime.run_state_once(0,&authority);
            require(result && result->ack==gs::AckClass::Durable &&
                    result->rule_signals.size()==1 &&
                    result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                    "32 selected carry-in intents retain exact immediate rule output");
            require(accepted_payloads.emplace(value.key.str(),std::move(payload)).second,
                    "carry-in EventKey is unique");
            remember_signals(result->rule_signals,value.received_at,value.key.str());
        }
        require(runtime.pending_hub_rule_decisions(32).size()==32 &&
                runtime.enable_rule_intent_stream({static_cast<std::uint32_t>(mib_bytes),
                    static_cast<std::uint32_t>(protected_intent_envelope_bytes)},false),
                "legacy delayed workload migrates 32 exact carry-in result obligations");
    }

    if(mixed_source_max_profile) {
        const auto prime_motion=[&](std::uint64_t sequence,gs::EpochSeconds occurred_at,
                                    const std::string& location) {
            const unsigned node=static_cast<unsigned>(sequence%6U);
            auto value=event(++next_sequence[node]);
            value.key.source_id=logical_id(node);
            value.key.session_id=maximum_counter;
            value.key.physical_device_id=physical_id(node);
            value.kind=gs::EventKind::Motion;
            value.location=location;
            value.occurred_at=occurred_at;
            value.received_at=evaluation_time;
            value.monotonic_ms=static_cast<gs::Milliseconds>(evaluation_time)*1000U;
            Bytes payload;
            require(gs::hub::HubJournal::encode_event_payload(value,payload),
                    "mixed temporal carry-in motion keeps a canonical encoded payload");
            require(semantic_candidate
                    ? queue_authenticated_value(static_cast<std::uint8_t>(node),value)
                    : runtime.radio_callback(value),
                    "mixed temporal carry-in motion enters HubRuntime ingress");
            const auto result=runtime.run_state_once(0,&authority);
            require(result && result->ack==gs::AckClass::Durable &&
                    (semantic_candidate || result->rule_signals.empty()),
                    "mixed temporal priming evidence is durable without adding pending output intents");
            require(accepted_payloads.emplace(value.key.str(),std::move(payload)).second,
                    "mixed temporal priming EventKey is unique in the exact ledger");
        };
        // Strict order rejects the out-of-order night-room baseline without
        // starting or advancing the morning sequence. The later Bedroom and
        // Bathroom samples then anchor the same configured sequence.
        prime_motion(0,evaluation_time-30U*60U*60U-3U,"night-room");
        prime_motion(1,evaluation_time-30U*60U*60U-2U,"bedroom");
        prime_motion(2,evaluation_time-30U*60U*60U-1U,"bathroom");
        require(semantic_candidate || runtime.pending_hub_rule_decisions(32).size()==32,
                "mixed temporal carry-in retains exactly 32 unresolved decisions after priming");
    }

    if(semantic_candidate) {
        // Start this outage profile with independently accepted result work
        // from an earlier semantic generation. The input bodies that caused
        // these obligations are already outside this selected generation;
        // retaining the exact intent and completion escrow must not invent
        // source COMMITTED receipts or reinsert source bodies.
        std::vector<HubRuleDecisionIntent> carry_in;
        carry_in.reserve(32);
        for(std::uint64_t ordinal=0;ordinal<32;++ordinal) {
            const auto node=static_cast<unsigned>(ordinal%6U);
            HubRuleDecisionIntent intent;
            intent.decision.kind=gs::RuleSignalKind::UnexpectedDoorOpen;
            intent.decision.tone=gs::RuleTone::Concern;
            intent.decision.stable_key="semantic-carry-in-"+std::to_string(ordinal);
            intent.decision.reason="accepted concern retained across semantic capacity checkpoint";
            intent.decision.create=true;
            intent.decided_at=evaluation_time-delayed_source_age_seconds-
                static_cast<gs::EpochSeconds>(32U-ordinal);
            intent.source_event_key=gs::EventKey{logical_id(node),maximum_counter-1U,
                ordinal+1U,physical_id(node)}.str();
            intent.origin_home_id=authority.home_id;
            intent.origin_hub_device_id=authority.hub_device_id;
            intent.origin_ownership_epoch=authority.ownership_epoch;
            carry_in.push_back(intent);
        }
        for(std::size_t offset=0;offset<carry_in.size();offset+=8U) {
            Bytes selected_checkpoint;
            require(gs::hub::HubCheckpointCodec::encode(runtime,selected_checkpoint),
                    "semantic carry-in checkpoint encodes the selected reducer state");
            const auto end=std::min(carry_in.size(),offset+8U);
            const std::vector<HubRuleDecisionIntent> batch(
                carry_in.begin()+static_cast<std::ptrdiff_t>(offset),
                carry_in.begin()+static_cast<std::ptrdiff_t>(end));
            require(state.save_checkpoint_with_rule_intents(selected_checkpoint,0,batch),
                    "existing semantic result obligations publish through the selected intent ledger");
        }
        expected_intents.insert(expected_intents.end(),carry_in.begin(),carry_in.end());
    }

    gs::hub::durable::RetirementSnapshot retirement_snapshot;
    gs::hub::durable::RetirementSnapshotReference retirement_reference;
    std::array<std::uint64_t,6> durable_node_highwater{};
    std::uint64_t semantic_body_bytes_reclaimed=0;
    std::uint64_t semantic_identity_bytes_reclaimed=0;
    std::uint64_t semantic_authority_context_saved_bytes=0;
    std::uint64_t semantic_authority_context_references=0;
    std::uint64_t semantic_authority_context_count=0;
    std::uint64_t semantic_bodies_retired=0;
    std::uint64_t semantic_body_compactions=0;
    std::uint64_t semantic_identity_compactions=0;
    std::uint64_t semantic_classification_reads=0;
    std::uint64_t semantic_compaction_us=0;
    std::string semantic_maintenance_refusal="none";
    if(semantic_candidate) {
        retirement_snapshot.storage_epoch=7;
        retirement_snapshot.generation=1;
        retirement_snapshot.occupancy_mask=0x003fU;
        retirement_reference.bank=0;
        retirement_reference.generation=1;
        retirement_reference.digest.fill(0x59);
        for(std::uint8_t node=0;node<6;++node) {
            auto& report=retirement_snapshot.nodes[node];
            durable_node_highwater[node]=next_sequence[node];
            report.binding_digest=semantic_owner_digests[node];
            report.enrollment_generation=9;
            report.report_generation=1;
            report.report_hmac.fill(static_cast<std::uint8_t>(0x70U+node));
            report.current_origin_session=maximum_counter;
            report.durable_admission_highwater=durable_node_highwater[node];
        }
        const auto initial_report_publish=outbox.publish_replay_fence_diagnostic(
            7,retirement_reference,outbox.record_count());
        const auto initial_report_bind=initial_report_publish==
                gs::hub::storage::ReplayFencePublishResult::Published ||
                initial_report_publish==gs::hub::storage::ReplayFencePublishResult::AlreadyPublished
            ? runtime.bind_replay_fence_diagnostic(retirement_snapshot,7,retirement_reference,outbox)
            : gs::hub::ReplayFenceBindResult::OutboxFenceMismatch;
        if(initial_report_bind!=gs::hub::ReplayFenceBindResult::Bound)
            std::cerr<<"WP1_SEMANTIC_REPORT_BIND_REFUSAL publish="
                <<static_cast<unsigned>(initial_report_publish)<<" bind="
                <<static_cast<unsigned>(initial_report_bind)<<" records="<<outbox.record_count()<<'\n';
        require(initial_report_bind==gs::hub::ReplayFenceBindResult::Bound,
                "semantic capacity starts with six selected owner-bound Node report floors");
    }

    const auto update_semantic_report_and_reclaim=[&](bool compact_identities) {
        if(!semantic_candidate) return true;
        bool changed=false;
        for(std::uint8_t node=0;node<6;++node)
            changed=changed || retirement_snapshot.nodes[node].durable_admission_highwater!=
                durable_node_highwater[node];
        if(changed) {
            ++retirement_snapshot.generation;
            retirement_reference.bank=static_cast<std::uint8_t>(retirement_snapshot.generation&1U);
            retirement_reference.generation=retirement_snapshot.generation;
            retirement_reference.digest.fill(static_cast<std::uint8_t>(
                0x50U+(retirement_snapshot.generation%0x2fU)));
            for(std::uint8_t node=0;node<6;++node) {
                auto& report=retirement_snapshot.nodes[node];
                report.report_generation=static_cast<std::uint32_t>(retirement_snapshot.generation);
                report.report_hmac.fill(static_cast<std::uint8_t>(
                    0x60U+((retirement_snapshot.generation+node)%0x1fU)));
                report.durable_admission_highwater=durable_node_highwater[node];
            }
            if(!outbox.publish_replay_fence(7,retirement_reference,outbox.record_count()) ||
               !runtime.bind_replay_fence(retirement_snapshot,7,retirement_reference,outbox)) {
                semantic_maintenance_refusal="node_report_selection";
                return false;
            }
        }
        const auto compaction_started=std::chrono::steady_clock::now();
        BodyCompactionStats stats;
        const auto reclaim=runtime.compact_semantic_input_bodies(outbox,authority,stats);
        semantic_compaction_us+=static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-compaction_started).count());
        if(reclaim!=gs::hub::storage::ReclaimResult::Reclaimed &&
           reclaim!=gs::hub::storage::ReclaimResult::NoRecords) {
            semantic_maintenance_refusal="body_reclamation_"+
                std::to_string(static_cast<unsigned>(reclaim));
            return false;
        }
        ++semantic_body_compactions;
        semantic_bodies_retired+=stats.retired_records;
        if(stats.original_body_bytes>=stats.retained_body_bytes)
            semantic_body_bytes_reclaimed+=stats.original_body_bytes-stats.retained_body_bytes;
        semantic_classification_reads+=stats.classification_frame_reads;

        if(compact_identities && state.semantic_selection_active()) {
            const auto retain=[](void*,const gs::hub::storage::IdentityCompactionRecord&) {
                return true;
            };
            IdentityCompactionPlan plan;
            if(!runtime.plan_identity_compaction(retain,nullptr,plan)) {
                semantic_maintenance_refusal="identity_plan";
                return false;
            }
            semantic_authority_context_saved_bytes+=plan.authority_context_saved_bytes;
            semantic_authority_context_references+=plan.authority_context_references;
            semantic_authority_context_count=plan.authority_context_count;
            if(plan.fenced_records!=0 || plan.revoked_records!=0) {
                const auto before=state.identity_bytes();
                if(!runtime.compact_identity_generation(4096U,plan)) {
                    semantic_maintenance_refusal="identity_publication";
                    return false;
                }
                const auto after=state.identity_bytes();
                if(before>=after) semantic_identity_bytes_reclaimed+=before-after;
                ++semantic_identity_compactions;
            }
        }
        return true;
    };

    std::uint64_t accepted_inputs=0;
    std::uint64_t selected_delayed_outputs=0;
    std::uint64_t timer_only_outputs=0;
    std::uint64_t accepted_opens=0,accepted_closes=0,accepted_motion=0;
    std::string stop_reason="requested_population";
    std::string refusal_stage="none";
    std::string refusal_charge="none";
    bool timer_deferred=false;
    const auto queue_delayed_input=[&](std::uint8_t node,const gs::DomainEvent& value) {
        if(!semantic_candidate) return runtime.radio_callback(value);
        return queue_authenticated_value(node,value);
    };
    for(std::uint64_t ordinal=0;ordinal<requested_inputs;++ordinal) {
        const auto node=static_cast<unsigned>((full_duration?ordinal/2U:ordinal)%6U);
        const auto event_evaluation_time=evaluation_time+(full_duration
            ? ordinal*48U*60U*60U/(requested_inputs-1U)
            : ordinal*timer_cadence_seconds);
        if (full_duration) {
            // Health contact is independent of observation arrivals. Keep all
            // six enrolled sources covered over the longer simulated cadence.
            for (unsigned contact=0;contact<6;++contact)
                require(runtime.observe_authenticated_contact(logical_id(contact),maximum_counter,
                    event_evaluation_time*1000U,event_evaluation_time),
                    "full-duration authenticated health contact");
        }
        auto value=event(++next_sequence[node]);
        value.key.source_id=logical_id(node);
        value.key.session_id=maximum_counter;
        value.key.physical_device_id=physical_id(node);
        if(mixed_source_max_profile) {
            if(ordinal+1U==requested_inputs) {
                value.kind=gs::EventKind::Motion;
                value.location="night-room";
            } else if((ordinal%2U==0U)!=full_duration) {
                value.kind=gs::EventKind::DoorClosed;
                value.location=std::string(64,'z');
            } else {
                value.kind=gs::EventKind::DoorOpen;
                value.location=std::string(64,'z');
            }
        } else if(!semantic_candidate) {
            value.kind=gs::EventKind::DoorOpen;
            value.location=std::string(64,'z');
        }
        // Chronological source observations arrive 30 hours late. The host
        // schedule advances one event and trusted timer evaluation per
        // five-second runtime cadence while maintaining six-node coverage.
        value.occurred_at=event_evaluation_time-delayed_source_age_seconds;
        value.received_at=event_evaluation_time;
        value.monotonic_ms=static_cast<gs::Milliseconds>(event_evaluation_time)*1000U;
        Bytes payload;
        require(gs::hub::HubJournal::encode_event_payload(value,payload) &&
                (value.kind==gs::EventKind::Motion
                    ? (!payload.empty() && payload.size()<208U)
                    : payload.size()==208U),
                "maximum-field delayed door event and exact supported Motion location encode as measured");
        const auto identities_before=state.identities();
        require(queue_delayed_input(static_cast<std::uint8_t>(node),value),
                "delayed event enters bounded six-node ingress");
        auto result=runtime.run_state_once(0,&authority);
        bool semantic_retry_queued=false;
        bool semantic_retry_attempted=false;
        require(result.has_value(),"delayed HubRuntime produces an explicit admission result");
        if(result->ack!=gs::AckClass::Durable) {
            if(semantic_candidate && update_semantic_report_and_reclaim(true)) {
                const auto retry_identity_count=state.identities();
                const auto retry_body_count=outbox.record_count();
                semantic_retry_queued=queue_delayed_input(static_cast<std::uint8_t>(node),value);
                if(semantic_retry_queued) {
                    semantic_retry_attempted=true;
                    result=runtime.run_state_once(0,&authority);
                }
                if(result && result->ack!=gs::AckClass::Durable) {
                    require(state.identities()==retry_identity_count &&
                            outbox.record_count()==retry_body_count &&
                            !state.has_prepared_identity() && runtime.durable_admission_open(),
                            "semantic safe refusal leaves exact identity/body selection unchanged");
                }
            }
            if(!result || result->ack!=gs::AckClass::Durable) {
                const auto stage=result?static_cast<unsigned>(result->refusal_stage):0U;
                refusal_stage=std::to_string(stage);
                if(result && result->refusal_stage==gs::hub::AdmissionRefusalStage::IntentCapacity)
                    refusal_charge="intent_capacity";
                else if(result && result->refusal_stage==gs::hub::AdmissionRefusalStage::OutboxWorkspace)
                    refusal_charge="shared_outbox_capacity";
                else refusal_charge=semantic_candidate?semantic_maintenance_refusal:
                    "runtime_stage_"+refusal_stage;
                stop_reason=semantic_candidate && semantic_maintenance_refusal!="none"
                    ? "semantic_maintenance_refusal" : "event_refusal";
                if(semantic_candidate &&
                   result->refusal_stage!=gs::hub::AdmissionRefusalStage::OutboxWorkspace) break;
            }
            if(result && result->ack!=gs::AckClass::Durable) {
            if((expanded_storage_profile || semantic_candidate) &&
                    result->refusal_stage==gs::hub::AdmissionRefusalStage::OutboxWorkspace) {
                Bytes next_checkpoint;
                std::uint64_t intent_workspace=0,identity_workspace=0;
                std::uint64_t protected_intent_consumed=0;
                bool intent_capacity_exhausted=false;
                const bool preview=gs::hub::HubCheckpointCodec::encode_after_event(
                    runtime,value,0,&authority,next_checkpoint,&intent_workspace,
                    &intent_capacity_exhausted,&protected_intent_consumed);
                gs::hub::storage::IdentityDecisionAuthorityContext decision_context;
                decision_context.home_id=authority.home_id;
                decision_context.hub_device_id=authority.hub_device_id;
                decision_context.ownership_epoch=authority.ownership_epoch;
                decision_context.decided_at_utc=value.received_at;
                gs::hub::storage::IdentityOwnerEvidence decision_owner;
                decision_owner.enrollment_slot=static_cast<std::uint8_t>(node);
                decision_owner.enrollment_generation=9;
                decision_owner.binding_digest=semantic_owner_digests[node];
                const auto next_ordinal=runtime.journal().size()+1U;
                const bool identity_ready=preview && state.admission_workspace(value,
                    next_ordinal,next_checkpoint.size(),identity_workspace,
                    &decision_context,&decision_owner);
                gs::hub::storage::OutboxAdmissionRefusal direct_refusal=
                    gs::hub::storage::OutboxAdmissionRefusal::Ready;
                std::uint8_t direct_shared_charge=UINT8_MAX;
                const auto admission_class=value.kind==gs::EventKind::Motion
                    ? gs::hub::storage::AdmissionClass::Ordinary
                    : gs::hub::storage::AdmissionClass::Protected;
                const bool direct_ready=identity_ready && outbox.admission_ready(value.key.str(),
                    payload,admission_class,intent_workspace+identity_workspace,false,
                    &direct_refusal,&direct_shared_charge,protected_intent_consumed);
                std::uint64_t total=0,used=0;
                const bool capacity_readable=disk.filesystem_usage(total,used);
                std::cout<<"WP1_HUB_RUNTIME_OUTBOX_REFUSAL_DIAGNOSTIC exact_recheck_ready="
                         <<direct_ready<<" direct_refusal="
                         <<static_cast<unsigned>(direct_refusal)
                         <<" direct_shared_charge="<<static_cast<unsigned>(direct_shared_charge)
                         <<" identity_ready="<<identity_ready
                         <<" preview="<<preview
                         <<" intent_workspace="<<intent_workspace
                         <<" identity_workspace="<<identity_workspace
                         <<" next_ordinal="<<next_ordinal
                         <<" journal_size="<<runtime.journal().size()
                         <<" protected_intent_consumed="<<protected_intent_consumed
                         <<" retry_queued="<<semantic_retry_queued
                         <<" retry_attempted="<<semantic_retry_attempted
                         <<" records="<<outbox.record_count()
                         <<" body_frame_bytes="<<outbox.committed_frame_bytes()
                         <<" outbox_index_bytes="<<outbox.index_memory_bytes()
                         <<" identity_bytes="<<state.identity_bytes()
                         <<" capacity_readable="<<capacity_readable
                         <<" filesystem_used="<<used<<" filesystem_total="<<total<<'\n';
            }
            require(state.identities()==identities_before &&
                    !state.has_prepared_identity() &&
                    outbox.record_count()==accepted_payloads.size() &&
                    runtime.durable_admission_open(),
                    "delayed capacity refusal precedes identity/body selection and preserves owner health");
            stop_reason="event_refusal";
            break;
            }
        }
        if(mixed_source_max_profile) {
            if(value.kind==gs::EventKind::DoorOpen) {
                ++accepted_opens;
                if(!semantic_candidate) require(result->rule_signals.size()==1 &&
                        result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                        "mixed delayed DoorOpen selects its exact quiet-hours output");
            } else if(value.kind==gs::EventKind::DoorClosed) {
                ++accepted_closes;
                if(!semantic_candidate) require(result->rule_signals.size()==1 &&
                        result->rule_signals.front().kind==gs::RuleSignalKind::DoorClosedAfterLongOpen,
                        "mixed delayed DoorClosed resolves the previously selected long-open episode");
            } else {
                require(value.kind==gs::EventKind::Motion,
                        "mixed temporal source population contains only motion and door classes");
                ++accepted_motion;
                if(!semantic_candidate) require(result->rule_signals.size()==3 &&
                        result->rule_signals[0].kind==gs::RuleSignalKind::MorningRoutineCompleted &&
                        result->rule_signals[1].kind==gs::RuleSignalKind::UnusualNightBathroomActivity &&
                        result->rule_signals[2].kind==gs::RuleSignalKind::UnusualNightCommonActivity,
                        "final mixed Motion completes morning progress and both eligible night rules atomically");
            }
        } else if(!semantic_candidate) {
            require(result->rule_signals.size()==1 &&
                    result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                    "each accepted delayed open selects one immediate quiet-hours output");
        }
        require(accepted_payloads.emplace(value.key.str(),std::move(payload)).second,
                "delayed EventKey is unique in exact input ledger");
        ++accepted_inputs;
        if(semantic_candidate) durable_node_highwater[node]=value.key.sequence;
        selected_delayed_outputs+=result->rule_signals.size();
        remember_signals(result->rule_signals,value.received_at,value.key.str());

        require(runtime.observe_authenticated_contact(logical_id(node),maximum_counter,
                    static_cast<gs::Milliseconds>(event_evaluation_time)*1000U,
                    static_cast<gs::EpochSeconds>(event_evaluation_time)),
                "delayed event cadence preserves authenticated six-node coverage");
        auto timers=runtime.activity_timers(event_evaluation_time,0,true,&authority);
        std::vector<gs::RuleSignalKind> expected_timer_kinds;
        if(!semantic_candidate && mixed_source_max_profile && value.kind==gs::EventKind::DoorClosed) {
            expected_timer_kinds={gs::RuleSignalKind::DaytimeInactivity,
                                  gs::RuleSignalKind::PostDoorInactivity};
        } else if(!semantic_candidate && mixed_source_max_profile && value.kind==gs::EventKind::Motion) {
            expected_timer_kinds={gs::RuleSignalKind::DaytimeInactivity};
        } else if(!semantic_candidate && (mixed_source_max_profile || value.kind==gs::EventKind::DoorOpen)) {
            expected_timer_kinds={gs::RuleSignalKind::DoorLeftOpen,
                                  gs::RuleSignalKind::DaytimeInactivity};
        }
        if(semantic_candidate && timers.empty()) {
            auto timer_candidate=runtime.activity_state();
            const auto due=gs::RulesCore::evaluate_activity_timers(timer_candidate,rules,
                event_evaluation_time,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
            if(!due.empty()) {
                if(!update_semantic_report_and_reclaim(false)) {
                    timer_deferred=true;
                    stop_reason="semantic_maintenance_refusal";
                    refusal_stage="timer_retry";
                    refusal_charge=semantic_maintenance_refusal;
                    break;
                }
                timers=runtime.activity_timers(event_evaluation_time,0,true,&authority);
            }
        }
        if(timers.empty()) {
            if(semantic_candidate) {
                auto timer_candidate=runtime.activity_state();
                const auto due=gs::RulesCore::evaluate_activity_timers(timer_candidate,rules,
                    event_evaluation_time,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
                if(due.empty()) continue; // No timer obligation exists at this evaluation.
                if(!due.empty()) {
                    timer_deferred=true;
                    stop_reason="timer_intent_refusal";
                    refusal_stage="timer_intent_capacity";
                    refusal_charge="important_intent_reserve";
                    break;
                }
            }
            auto candidate=runtime.activity_state();
            const auto due=gs::RulesCore::evaluate_activity_timers(candidate,rules,
                event_evaluation_time,0,{gs::HomeMode::Home,gs::CoverageState::Covered,true});
            require(semantic_candidate || (due.size()==expected_timer_kinds.size() &&
                    std::equal(due.begin(),due.end(),expected_timer_kinds.begin(),
                        [](const auto& signal,auto kind){return signal.kind==kind;})),
                    "empty timer result is the exact source-derived due batch at pressure");
            std::vector<HubRuleDecisionIntent> deferred;
            for(const auto& signal:due) {
                HubRuleDecisionIntent intent;
                intent.decision=signal;
                intent.decided_at=event_evaluation_time;
                if(signal.kind==gs::RuleSignalKind::DoorLeftOpen) {
                    constexpr char prefix[]="door-left-open:";
                    require(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0,
                            "deferred door timer retains source anchor");
                    intent.source_event_key=signal.stable_key.substr(sizeof(prefix)-1);
                } else if(signal.kind==gs::RuleSignalKind::DaytimeInactivity) {
                    intent.source_event_key=runtime.activity_state().last_activity_event_id;
                } else if(signal.kind==gs::RuleSignalKind::PostDoorInactivity) {
                    intent.source_event_key=runtime.activity_state().last_activity_event_id;
                }
                intent.origin_home_id=authority.home_id;
                intent.origin_hub_device_id=authority.hub_device_id;
                intent.origin_ownership_epoch=authority.ownership_epoch;
                deferred.push_back(std::move(intent));
            }
            if(!mixed_source_max_profile) {
                std::uint64_t deferred_workspace=0,deferred_protected=0;
                std::uint8_t failed_charge=UINT8_MAX;
                gs::hub::storage::IntentAdmissionFailure failure=
                    gs::hub::storage::IntentAdmissionFailure::None;
                const bool deferred_admission=state.rule_intent_admission_workspace(deferred,
                    deferred_workspace,deferred_protected,&failed_charge,&failure);
                require(!deferred_admission &&
                        failure==gs::hub::storage::IntentAdmissionFailure::SharedCapacity &&
                        failed_charge==9,
                        "actual HubRuntime timer deferral identifies protected-intent reserve charge");
            }
            require(!runtime.activity_state().door_left_open_alerted &&
                    !runtime.activity_state().inactivity_alerted,
                    "failed atomic timer batch advances neither timer latch");
            timer_deferred=true;
            stop_reason="timer_intent_refusal";
            refusal_stage="timer_intent_capacity";
            refusal_charge="important_intent_reserve";
            break;
        }
        require(semantic_candidate || (timers.size()==expected_timer_kinds.size() &&
                std::equal(timers.begin(),timers.end(),expected_timer_kinds.begin(),
                    [](const auto& signal,auto kind){return signal.kind==kind;})),
                "each delayed source event selects its exact independently anchored timer batch");
        for(const auto& signal:timers) {
            std::string timer_source;
            if(signal.kind==gs::RuleSignalKind::DoorLeftOpen) {
                constexpr char prefix[]="door-left-open:";
                if(signal.stable_key.compare(0,sizeof(prefix)-1,prefix)==0)
                    timer_source=signal.stable_key.substr(sizeof(prefix)-1);
            } else if(semantic_candidate && (signal.kind==gs::RuleSignalKind::DaytimeInactivity ||
                       signal.kind==gs::RuleSignalKind::PostDoorInactivity)) {
                const std::string prefix=signal.kind==gs::RuleSignalKind::DaytimeInactivity
                    ? "daytime-inactivity:" : "post-door-inactivity:";
                require(signal.stable_key.compare(0,prefix.size(),prefix)==0,
                        "semantic timer retains its stable source prefix");
                const auto anchor=signal.stable_key.substr(prefix.size());
                if(anchor.compare(0,8,"monitor:")!=0) timer_source=anchor;
            } else if(signal.kind==gs::RuleSignalKind::DaytimeInactivity ||
                      signal.kind==gs::RuleSignalKind::PostDoorInactivity) {
                timer_source=runtime.activity_state().last_activity_event_id;
            }
            if(timer_source.empty()) ++timer_only_outputs;
            remember_signals({signal},event_evaluation_time,timer_source);
            ++selected_delayed_outputs;
        }
    }

    // Hold the Node retirement report until the workload boundary. This
    // deliberately avoids assuming immediate Node retirement while exercising
    // the complete worst-case outage population; the authenticated report and
    // one semantic body compaction still measure eligible reclamation after it.
    if(semantic_candidate && semantic_maintenance_refusal=="none")
        (void)update_semantic_report_and_reclaim(true);

    if(accepted_inputs<64) std::cerr<<"WP1_EARLY_STOP accepted="<<accepted_inputs
        <<" stage="<<refusal_stage<<" charge="<<refusal_charge<<" stop="<<stop_reason<<'\n';
    require(accepted_inputs>=64,
            "actual selected HubRuntime stream exceeds legacy intent window in delayed replay");
    const auto expected_delayed_outputs=mixed_source_max_profile
        ? 3U*(accepted_opens+accepted_closes)+4U*accepted_motion
        : 3U*accepted_inputs;
    require(accepted_inputs<=requested_inputs &&
            (semantic_candidate
                ? 32U+selected_delayed_outputs==expected_intents.size()
                : selected_delayed_outputs==expected_delayed_outputs-(timer_deferred?
                    (mixed_source_max_profile && accepted_inputs==requested_inputs?1U:2U):0U)),
            "selected delayed outputs match the exact maintained runtime ledger");
    if(expanded_storage_profile && !raised_host_identity_limit && !semantic_candidate) {
        const auto max_identity_bytes=RuntimeStateStore::maximum_identity_bytes;
        const auto max_identity_records=max_identity_bytes/285U;
        require(stop_reason=="event_refusal" &&
                refusal_stage==std::to_string(static_cast<unsigned>(
                    gs::hub::AdmissionRefusalStage::IdentityWorkspace)) &&
                !timer_deferred && state.identities()==max_identity_records &&
                state.identity_bytes()==max_identity_records*285U &&
                state.identity_bytes()+285U>max_identity_bytes &&
                selected_delayed_outputs==3U*accepted_inputs &&
                expected_intents.size()==32U+selected_delayed_outputs,
                "expanded synthetic storage reaches the 1.5 MiB max-field identity limit and refuses before preparing the next identity");
    }
    if(raised_host_identity_limit) {
        const auto source_expected_outputs=mixed_source_max_profile
            ? 3U*(requested_inputs-1U)+4U : 3U*requested_inputs;
        const auto priming_source_events=mixed_source_max_profile?3U:0U;
        const bool source_weighted_population_ok=expanded_storage_profile &&
                stop_reason=="requested_population" &&
                accepted_inputs==requested_inputs && selected_delayed_outputs==
                    source_expected_outputs && !timer_deferred &&
                (!mixed_source_max_profile ||
                    (accepted_opens==3274U && accepted_closes==3275U && accepted_motion==1U)) &&
                (!mixed_source_max_profile || timer_only_outputs==0U) &&
                expected_intents.size()==32U+source_expected_outputs &&
                state.identities()==32U+priming_source_events+requested_inputs &&
                state.identity_bytes()==(32U+priming_source_events+requested_inputs)*285U &&
                state.identity_bytes()<=2U*1024U*1024U;
        if(!source_weighted_population_ok) {
            std::cerr<<"WP1_MIXED_POPULATION_DIAGNOSTIC stop="<<stop_reason
                     <<" accepted="<<accepted_inputs<<" opens="<<accepted_opens
                     <<" closes="<<accepted_closes<<" motion="<<accepted_motion
                     <<" outputs="<<selected_delayed_outputs
                     <<" expected_outputs="<<source_expected_outputs
                     <<" intents="<<expected_intents.size()
                     <<" identities="<<state.identities()
                     <<" expected_identities="<<(32U+priming_source_events+requested_inputs)
                     <<" identity_bytes="<<state.identity_bytes()
                     <<" expected_identity_bytes="<<
                        ((32U+priming_source_events+requested_inputs)*285U)<<std::endl;
        }
        require(source_weighted_population_ok,
                "host-only enlarged identity diagnostic reaches the full source-weighted 6550-input runtime bound without changing production quota");
    }
    std::map<std::string,Bytes> recovered_payloads;
    if(semantic_candidate) {
        const bool semantic_reclamation_observed=outbox.record_count()==accepted_payloads.size() &&
                outbox.committed_frame_bytes()==0 &&
                outbox.semantic_body_retired_through(outbox.record_count()) &&
                semantic_bodies_retired>0 && semantic_body_bytes_reclaimed>0;
        if(!semantic_reclamation_observed)
            std::cerr<<"WP1_SEMANTIC_CAPACITY_RECLAIM_DIAGNOSTIC records="<<outbox.record_count()
                     <<" accepted_bodies="<<accepted_payloads.size()
                     <<" retired="<<semantic_bodies_retired
                     <<" reclaimed_bytes="<<semantic_body_bytes_reclaimed
                     <<" maintenance_refusal="<<semantic_maintenance_refusal
                     <<" accepted_inputs="<<accepted_inputs
                     <<" selected_outputs="<<selected_delayed_outputs
                     <<" node_report_generation="<<retirement_snapshot.generation<<'\n';
        require(semantic_reclamation_observed,
                "semantic candidate reclaims input bodies while preserving the exact published ordinal boundary and result obligations");
        const auto expected_context_compact_bytes=state.identities()==0 ? 0U :
            state.identities()*97U+semantic_authority_context_count*157U;
        require(state.identity_bytes()==expected_context_compact_bytes,
                "semantic GIC4 identities reuse authenticated source, owner and authority contexts with exact per-event sequence and time");
    } else {
        require(outbox.for_each([](void* opaque,std::uint64_t,const std::string& event_key,
                const Bytes& payload) {
            auto& ledger=*static_cast<std::map<std::string,Bytes>*>(opaque);
            return ledger.emplace(event_key,payload).second;
        },&recovered_payloads) && recovered_payloads==accepted_payloads,
            "selected outbox preserves every exact delayed EventKey and payload");
    }

    RuntimeStateStore recovered_state(disk,crypto,key,semantic_candidate);
    if(raised_host_identity_limit) {
        require(recovered_state.set_host_identity_limit_for_test(2U*1024U*1024U),
                "recovery uses the same isolated host identity quota as the full temporal diagnostic");
    }
    recovered_state.bind_lifecycle_capacity(budget);
    gs::hub::HubRuntime recovered(32,backend);
    recovered.bind_runtime_state(recovered_state);
    if(semantic_candidate) {
        require(recovered_state.recover(outbox.record_count()) &&
                recovered.bind_replay_fence(retirement_snapshot,7,retirement_reference,outbox),
                "semantic capacity selected manifest, identity and latest Node report recover together");
        const auto selected_state_before_old_reader_probe=disk.files;
        RuntimeStateStore old_reader(disk,crypto,key,false);
        require(!old_reader.recover(outbox.record_count()) &&
                disk.files==selected_state_before_old_reader_probe,
                "a reader without the GSI12 candidate contract rejects selected state before storage mutation");
    }
    require(recovered.restore_from_journal(),
            "delayed runtime selected reducer and event/intent ledger recover");
    const auto actual_intents=recovered.pending_hub_rule_decisions(32);
    require(actual_intents.size()==std::min<std::size_t>(32,expected_intents.size()) &&
            std::equal(actual_intents.begin(),actual_intents.end(),expected_intents.begin(),same_intent),
            "restart preserves bounded processing order for the selected delayed intent prefix");
    for(const auto& expected:expected_intents) {
        bool found=false,exact=false,completed=false;
        require(recovered_state.match_rule_intent(expected,found,exact,completed) &&
                found && exact && !completed,
                "restart reconstructs every exact unresolved delayed source/timer obligation");
    }
    if(timer_deferred) {
        require(recovered.activity_timers(evaluation_time,0,true,&authority).empty() &&
                !recovered.activity_state().door_left_open_alerted &&
                !recovered.activity_state().inactivity_alerted,
                "unselected due timer remains retryable after restart at unchanged exhaustion");
    }
    std::uint64_t filesystem_total=0,filesystem_used=0;
    require(disk.state_capacity(filesystem_total,filesystem_used),
            "delayed-runtime capacity counters remain readable after recovery");
    if (semantic_candidate) {
        std::cout<<"WP1_RESULT_KINDS";
        for (std::size_t kind=0;kind<output_kinds.size();++kind)
            std::cout<<" kind_"<<kind<<'='<<output_kinds[kind];
        std::cout<<'\n';
    }
    std::cout<<"WP1_HUB_RUNTIME_DELAYED_BOUND synthetic_capacity="<<mib_bytes
             <<" expanded_storage_profile="<<expanded_storage_profile
             <<" raised_host_identity_limit="<<raised_host_identity_limit
             <<" body_segments="<<limits.segment_count
             <<" protected_outputs_per_event="<<protected_outputs_per_event
             <<" receipt_workspace_limit="<<limits.filesystem_workspace_bytes
             <<" requested_inputs="<<requested_inputs
             <<" mixed_source_max_profile="<<mixed_source_max_profile
             <<" semantic_candidate="<<semantic_candidate
             <<" timer_cadence_seconds="<<timer_cadence_seconds
             <<" simulated_processing_span_seconds="<<
                (full_duration ? (accepted_inputs-1U)*48U*60U*60U/(requested_inputs-1U)
                               : accepted_inputs*timer_cadence_seconds)
             <<" full_duration="<<full_duration
             <<" peak_observed_allocated_bytes="<<disk.peak_observed_bytes
             <<" source_delay_seconds="<<delayed_source_age_seconds
             <<" accepted_inputs="<<accepted_inputs
             <<" accepted_opens="<<accepted_opens
             <<" accepted_closes="<<accepted_closes
             <<" accepted_motion="<<accepted_motion
             <<" carry_in=32 selected_delayed_outputs="<<selected_delayed_outputs
             <<" timer_only_outputs="<<timer_only_outputs
             <<" source_output_sensitivity="<<
                (mixed_source_max_profile?3U*(requested_inputs-1U)+4U:3U*requested_inputs)
             <<" stop="<<stop_reason<<" refusal_stage="<<refusal_stage
             <<" refusal_charge="<<refusal_charge
             <<" filesystem_used="<<filesystem_used
             <<" filesystem_total="<<filesystem_total
             <<" body_bytes="<<outbox.committed_frame_bytes()
             <<" identity_bytes="<<state.identity_bytes()
             <<" event_records="<<outbox.record_count()
             <<" selected_intents="<<expected_intents.size()
             <<" bounded_processing_window="<<actual_intents.size()
             <<" selected_intent_bytes="<<recovered_state.selected_intent_reference()->bytes
             <<" intent_index_bytes="<<recovered_state.rule_intent_index_bytes()
             <<" future_completion_bytes="<<*budget.future_intent_completion_bytes
             <<" copy_workspace="<<budget.copy_bytes()
             <<" important_intent_remaining="<<*budget.protected_intent_remaining_bytes
             <<" semantic_retired_body_records="<<semantic_bodies_retired
             <<" semantic_reclaimed_body_bytes="<<semantic_body_bytes_reclaimed
             <<" semantic_identity_bytes_reclaimed="<<semantic_identity_bytes_reclaimed
             <<" semantic_authority_context_count="<<semantic_authority_context_count
             <<" semantic_authority_context_references="<<semantic_authority_context_references
             <<" semantic_authority_context_saved_bytes="<<semantic_authority_context_saved_bytes
             <<" semantic_body_compactions="<<semantic_body_compactions
             <<" semantic_identity_compactions="<<semantic_identity_compactions
             <<" semantic_classification_frame_reads="<<semantic_classification_reads
             <<" semantic_compaction_host_us="<<semantic_compaction_us
             <<" semantic_maintenance_refusal="<<semantic_maintenance_refusal
             <<" segment_read_calls="<<disk.read_calls
             <<" segment_read_bytes="<<disk.read_bytes
             <<" state_read_calls="<<disk.reads
             <<" recovery_exact_ledger=PASS\n";
}

void source_weighted_intent_envelope_test() {
    constexpr std::uint64_t input_population=6550;
    constexpr std::uint64_t carry_in=32;
    constexpr std::uint64_t timer_carry_in=3;
    constexpr std::uint64_t morning_windows=3;
    constexpr std::uint64_t selected_context_frame_bytes=181;
    constexpr std::uint64_t completion_frame_bytes=81;

    std::uint64_t maximum_event_outputs=0;
    std::uint64_t maximum_selected_event_bytes=0;
    std::uint64_t maximum_motion=0,maximum_open=0,maximum_close=0,maximum_night_episodes=0;
    for(std::uint64_t motion=0;motion<=input_population;++motion) {
        const auto door_events=input_population-motion;
        const auto night_episodes=motion==0?0U:
            1U+std::min((motion-1U)/2U,(motion-1U+door_events)/3U);
        // A close can resolve one preceding Open, plus one selected Open
        // anchor already present at outage start. Doors of either class reset
        // night latches when their trusted local minute is outside the night
        // window. No morning/night mutual exclusion is assumed.
        for(std::uint64_t closed=0;closed<=(door_events+1U)/2U;++closed) {
            const auto opened=door_events-closed;
            const auto event_outputs=2U*motion+3U*opened+3U*closed+2U*night_episodes;
            const auto event_bytes=(2U*motion+2U*night_episodes)*227U+
                3U*opened*227U+closed*(382U+227U+268U);
            if(event_outputs>maximum_event_outputs ||
               (event_outputs==maximum_event_outputs &&
                event_bytes>maximum_selected_event_bytes)) {
                maximum_event_outputs=event_outputs;
                maximum_selected_event_bytes=event_bytes;
                maximum_motion=motion;
                maximum_open=opened;
                maximum_close=closed;
                maximum_night_episodes=night_episodes;
            }
        }
    }

    const auto total_intents=maximum_event_outputs+timer_carry_in+morning_windows+carry_in;
    const auto selected_bytes=maximum_selected_event_bytes+
        (227U+227U+268U)+morning_windows*346U+carry_in*382U+
        selected_context_frame_bytes;
    const auto completion_bytes=total_intents*completion_frame_bytes;
    const auto round4=[](std::uint64_t value) {
        return ((value+4095U)/4096U)*4096U;
    };
    const auto intent_copy_workspace=round4(selected_bytes)+16384U;
    require(total_intents==19689U && maximum_event_outputs==19651U &&
            maximum_selected_event_bytes==5102677U && maximum_motion==1U &&
            maximum_open==3274U && maximum_close==3275U &&
            maximum_night_episodes==1U && selected_bytes==5116842U &&
            completion_bytes==1594809U && intent_copy_workspace==5136384U,
            "source-weighted mixed rule envelope matches finite episode and per-kind upper bounds");
    std::cout<<"WP1_SOURCE_WEIGHTED_BOUND events="<<input_population
             <<" motion="<<maximum_motion<<" door_open="<<maximum_open
             <<" door_close="<<maximum_close
             <<" night_episodes_per_kind="<<maximum_night_episodes
             <<" event_outputs="<<maximum_event_outputs
             <<" timer_carry_in="<<timer_carry_in
             <<" morning_windows="<<morning_windows
             <<" pending_carry_in="<<carry_in
             <<" total_intents="<<total_intents
             <<" selected_compact_bytes="<<selected_bytes
             <<" future_completion_bytes="<<completion_bytes
             <<" intent_copy_workspace="<<intent_copy_workspace
             <<" source_trace=MODELED_UPPER_BOUND\n";
}

void intent_completion_copy_boundary_test() {
    using gs::hub::storage::LifecycleCapacity;
    LifecycleCapacity budget;
    std::uint32_t selected=4096U-40U;
    std::uint64_t live_compaction=selected;
    std::uint64_t future=2U*gs::hub::storage::RuleIntentLedger::completion_frame_bytes;
    budget.intent_bytes=&selected;
    budget.future_intent_completion_bytes=&future;
    budget.intent_compaction_bytes=&live_compaction;
    budget.body_segments=0;
    budget.protected_bytes=0;
    budget.report_bytes=0;
    budget.allocator_bytes=0;
    budget.checkpoint_bytes=0;
    budget.publication_bytes=0;
    constexpr std::uint64_t total=28672U;
    std::uint64_t used=4096U;
    const auto copy_with_completion_double_count=
        LifecycleCapacity::rounded(selected+future)+2U*8192U;
    require(budget.copy_bytes()==20480U &&
            budget.intent_completion_workspace()==4096U &&
            total-used==budget.copy_bytes()+budget.intent_completion_workspace() &&
            total-used<copy_with_completion_double_count+
                budget.intent_completion_workspace() &&
            budget.permits(total,used,0,true),
            "copy reservation covers the live candidate while escrow covers both future appends");
    const auto first_growth=LifecycleCapacity::rounded(selected+81U)-
        LifecycleCapacity::rounded(selected);
    require(first_growth==4096U && budget.permits(total,used,first_growth,true,
            0,0,false,true,81U,0,81U),
            "first exact completion can cross the 4 KiB boundary at the last reserved slot");
    selected+=81U;future-=81U;used+=first_growth;live_compaction-=2028U;
    require(budget.copy_bytes()==20480U &&
            budget.intent_completion_workspace()==0U &&
            budget.permits(total,used,0,true,0,0,false,true,81U,0,81U),
            "first completion discharges its escrow while preserving exact last-slot headroom");
    selected+=81U;future-=81U;live_compaction=0;
    require(future==0U && budget.copy_bytes()==16384U && budget.permits(total,used,0,true),
            "last completion removes completed payloads from the future compaction candidate");
    std::cout<<"WP1_INTENT_COMPLETION_COPY_BOUNDARY PASS selected="<<selected
             <<" physical_used="<<used<<" copy="<<budget.copy_bytes()
             <<" initial_completion_escrow=4096 exact_available=24576"
             <<" naive_selected_plus_future_copy="<<copy_with_completion_double_count
             <<" naive_total_with_escrow="<<copy_with_completion_double_count+4096U<<'\n';
}

void host_semantic_local_completion_proof_test(bool retire_multi=false) {
    using namespace gs::hub::storage;
    using HostSemanticLocalCompletionProof =
        gs::hub::storage::HostSemanticLocalCompletionProof;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.completion_escrow_enabled=true;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    LifecycleCapacity budget;
    RuntimeStateStore state(files,crypto,key);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty && state.recover(0),
            "semantic proof fixture recovers selected empty stores");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"semantic proof runtime restores");
    runtime.authorize_node("room1",42,true);
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=true;
    rules.quiet_start_minute=0;
    rules.quiet_end_minute=0;
    runtime.configure_activity_rules(rules);
    require(runtime.enable_rule_intent_stream({1024U*1024U,256U*1024U}),
            "semantic proof candidate selects its authenticated intent root");

    std::array<std::uint8_t,32> owner_digest{};
    owner_digest.fill(0x5a);
    auto message=make_message(1);
    message.event_type=gs::EventKind::DoorOpen;
    message.sensor_type=gs::SensorType::Reed;
    const gs::hub::CloudAuthorityBinding authority{"Home-A","Hub-A",7};
    require(runtime.authenticated_radio_message_callback(message,"room1","device-room1",
                42,1800000123,1000,0,9,owner_digest),
            "semantic proof input enters through authenticated Node ownership");
    const auto processed=runtime.run_state_once(120,&authority);
    require(processed && processed->ack==gs::AckClass::Durable &&
            processed->rule_signals.size()==1 &&
            processed->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
            "semantic proof candidate atomically selects exact input and resulting obligation");

    Bytes checkpoint;
    std::uint64_t boundary=0;
    bool checkpoint_found=false;
    require(state.load_checkpoint(checkpoint,boundary,checkpoint_found) &&
            checkpoint_found && boundary==1,
            "semantic proof uses selected reducer checkpoint boundary");
    HostSemanticLocalCompletionProof proof;
    auto event=gs::domain_event_from_node_message(message,1800000123);
    event.key.physical_device_id="device-room1";
    const auto event_key=event.key.str();
    IdentityOwnerEvidence selected_owner{};
    IdentityDecisionAuthorityContext selected_authority{};
    std::uint64_t selected_ordinal=0;
    std::optional<std::uint16_t> selected_minute;
    bool identity_found=false,payload_matches=false;
    require(state.lookup_identity(event,selected_ordinal,selected_minute,identity_found,
                payload_matches,&selected_owner,nullptr,&selected_authority) &&
            identity_found && payload_matches,
            "semantic proof fixture has exact authenticated selected input identity");
    const auto pending=runtime.pending_hub_rule_decisions(32);
    require(pending.size()==1 && pending.front().source_event_key==event_key,
            "proof-selected semantic output retains exact source dependency");
    const bool proof_created=state.host_semantic_local_completion_proof(pending.front(),boundary,proof);
    const bool proof_valid=proof_created && state.verify_host_semantic_local_completion_proof(proof);
    std::cout<<"WP1_SEMANTIC_PROOF_DIAGNOSTIC created="<<proof_created
             <<" valid="<<proof_valid<<" ordinal="<<selected_ordinal
             <<" owner="<<selected_owner.authenticated()
             <<" authority="<<selected_authority.bound()
             <<" root="<<state.selected_intent_reference().has_value()
             <<" boundary="<<boundary<<"\n";
    require(proof_created,"selected local proof was not produced");
    require(proof.version==1 && proof.selected_decision_id==pending.front().decision_id() &&
            !proof.selected_decision_completed && proof.event_ordinal==selected_ordinal &&
            proof.canonical_event_key==event_key && proof.checkpoint_boundary==boundary,
            "local proof binds exact selected decision, identity ordinal and reducer boundary");
    require(proof.node_owner.authenticated() &&
            proof.node_owner.enrollment_slot==selected_owner.enrollment_slot &&
            proof.node_owner.enrollment_generation==selected_owner.enrollment_generation &&
            proof.node_owner.binding_digest==selected_owner.binding_digest,
            "local proof preserves exact authenticated Node enrollment authority");
    require(proof.decision_authority.home_id==authority.home_id &&
            proof.decision_authority.hub_device_id==authority.hub_device_id &&
            proof.decision_authority.ownership_epoch==authority.ownership_epoch,
            "local proof preserves exact Home/Hub ownership epoch");
    require(proof.selected_intents==state.selected_intent_reference() &&
            proof.selected_intents.has_value(),
            "local proof binds authenticated selected result obligations");
    require(proof.selected_decision_payload_digest!=gs::host::security::Key32{},
            "local proof binds exact selected decision payload digest");
    require(proof_valid,"selected local proof authenticates and verifies");

    HostSemanticLocalCompletionProof tampered=proof;
    tampered.input_payload_digest[0]^=0x80;
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects payload digest substitution");
    tampered=proof;
    tampered.node_owner.enrollment_generation++;
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects stale enrollment authority");
    tampered=proof;
    tampered.version=2;
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects unsupported candidate version");
    tampered=proof;
    tampered.selected_decision_id+="-other";
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects a different decision identity");
    tampered=proof;
    tampered.selected_decision_payload_digest[0]^=0x01;
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects exact decision payload substitution");
    tampered=proof;
    tampered.proof_digest[0]^=0x01;
    require(!state.verify_host_semantic_local_completion_proof(tampered),
            "semantic local proof rejects proof authenticator substitution");
    auto altered_intent=pending.front();
    altered_intent.decision.reason+=" altered";
    HostSemanticLocalCompletionProof absent;
    require(!state.host_semantic_local_completion_proof(altered_intent,boundary,absent) &&
            !state.host_semantic_local_completion_proof(pending.front(),boundary+1U,absent),
            "semantic local proof refuses payload conflict and stale/future checkpoint boundary");

    // A later durably selected input advances the reducer checkpoint while
    // the first result remains unresolved. The old proof must fail closed;
    // the same exact selected result can be rebound to the newer checkpoint
    // without changing its source identity, owner or payload obligation.
    auto later_message=make_message(2);
    later_message.event_type=gs::EventKind::Motion;
    later_message.sensor_type=gs::SensorType::Pir;
    require(runtime.authenticated_radio_message_callback(later_message,"room1","device-room1",
                42,1800000124,2000,0,10,owner_digest),
            "later input enters through the same authenticated Node owner");
    const auto later_result=runtime.run_state_once(240,&authority);
    require(later_result && later_result->ack==gs::AckClass::Durable &&
            later_result->rule_signals.empty() && state.identities()==boundary+1U,
            "later no-output input advances selected reducer state without replacing the pending result");
    require(!state.verify_host_semantic_local_completion_proof(proof),
            "old local proof fails closed after its selected checkpoint advances");
    auto later_event = gs::domain_event_from_node_message(later_message,1800000124);
    later_event.key.physical_device_id = "device-room1";
    SemanticInputProof zero_output_proof;
    require(state.semantic_input_proof(later_event.key.str(),zero_output_proof) &&
            state.verify_semantic_input_proof(zero_output_proof) &&
            zero_output_proof.event_ordinal == boundary+1U,
            "zero-output input has independent selected processing evidence");
    auto altered_input_proof = zero_output_proof;
    ++altered_input_proof.authority.ownership_epoch;
    require(!state.verify_semantic_input_proof(altered_input_proof),
            "input proof rejects substituted authority");
    const auto advanced_pending=runtime.pending_hub_rule_decisions(32);
    Bytes original_intent_bytes,advanced_intent_bytes;
    require(gs::hub::HubCheckpointCodec::encode_intent(pending.front(),original_intent_bytes) &&
            advanced_pending.size()==1 &&
            gs::hub::HubCheckpointCodec::encode_intent(advanced_pending.front(),advanced_intent_bytes),
            "advanced checkpoint keeps one encodable exact pending result");
    HostSemanticLocalCompletionProof advanced_proof;
    require(advanced_intent_bytes==original_intent_bytes &&
            state.host_semantic_local_completion_proof(advanced_pending.front(),boundary+1U,
                advanced_proof) && state.verify_host_semantic_local_completion_proof(advanced_proof) &&
            advanced_proof.event_ordinal==proof.event_ordinal &&
            advanced_proof.canonical_event_key==proof.canonical_event_key &&
            advanced_proof.selected_decision_id==proof.selected_decision_id &&
            advanced_proof.checkpoint_boundary==boundary+1U &&
            advanced_proof.selected_decision_payload_digest==proof.selected_decision_payload_digest,
            "latest proof binds the unchanged exact result to the advanced selected checkpoint");

    struct Authority final : gs::hub::CloudAuthoritySource {
        gs::hub::CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(gs::hub::CloudAuthorityBinding& out) override {
            out=binding;return true;
        }
        bool original_event_owned(const gs::DomainEvent&,
                                  const gs::hub::CloudAuthorityBinding& current) override {
            return current==binding;
        }
    } current_authority;
    struct SemanticTransport final : gs::hub::CloudBackendTransport {
        RuntimeStateStore& state;
        gs::hub::HubRuntime& runtime;
        unsigned calls{0};
        bool lose_next_committed_reply{true};
        unsigned caregiver_effects{0};
        std::map<std::string,std::string> committed_payloads;
        std::string committed_id;
        std::uint64_t last_proof_boundary{0};
        SemanticTransport(RuntimeStateStore& store,gs::hub::HubRuntime& owner)
            : state(store),runtime(owner) {}
        gs::hub::BackendCommitReply submit(
                const gs::hub::BackendCommitRequest&) override { return {}; }
        gs::hub::HubRuleDecisionReply submit_host_semantic_hub_rule_decision(
                const gs::hub::CloudAuthorityBinding& binding,
                const gs::hub::HostSemanticHubRuleDecisionRequest& request) override {
            ++calls;
            if (request.version!=1 || request.decision.decision_id().empty() ||
                !request.local_completion ||
                request.local_completion->selected_decision_id!=request.decision.decision_id() ||
                request.local_completion->selected_decision_completed ||
                request.local_completion->canonical_event_key!=request.decision.source_event_key ||
                request.local_completion->decision_authority.home_id!=binding.home_id ||
                request.local_completion->decision_authority.hub_device_id!=binding.hub_device_id ||
                request.local_completion->decision_authority.ownership_epoch!=binding.ownership_epoch ||
                !state.verify_host_semantic_local_completion_proof(*request.local_completion))
                return {};
            last_proof_boundary=request.local_completion->checkpoint_boundary;
            const auto exact_pending=runtime.pending_hub_rule_decisions(32);
            const auto exact=std::find_if(exact_pending.begin(),exact_pending.end(),[&](const auto& item) {
                return item.decision_id()==request.decision.decision_id();
            });
            if (exact==exact_pending.end() ||
                gs::hub::HubRuleDecisionRequest{exact->decision,exact->decided_at,
                    exact->source_event_key}.json_body()!=request.decision.json_body()) return {};
            const auto decision_payload=request.decision.json_body();
            if (decision_payload.empty()) return {};
            const auto existing=committed_payloads.find(request.decision.decision_id());
            if (existing!=committed_payloads.end() && existing->second!=decision_payload)
                return {gs::hub::HubRuleDecisionReplyStatus::Conflict,false};
            if (existing==committed_payloads.end()) {
                committed_payloads.emplace(request.decision.decision_id(),decision_payload);
                ++caregiver_effects;
            }
            if (lose_next_committed_reply) {
                lose_next_committed_reply=false;
                committed_id=request.decision.decision_id();
                // Model backend durable COMMITTED followed by a lost response.
                return {gs::hub::HubRuleDecisionReplyStatus::TransientFailure,false};
            }
            committed_id=request.decision.decision_id();
            return {gs::hub::HubRuleDecisionReplyStatus::Committed,false};
        }
    } transport(state,runtime);
    gs::hub::CloudSyncWorker worker(runtime.journal(),runtime,current_authority,transport);
    require(worker.refresh_hub_rule_decision_snapshot(),
            "host semantic result worker snapshots selected output and local proof");
    auto newest_message=make_message(3);
    newest_message.event_type=gs::EventKind::Motion;
    newest_message.sensor_type=gs::SensorType::Pir;
    require(runtime.authenticated_radio_message_callback(newest_message,"room1","device-room1",
                42,1800000125,3000,0,11,owner_digest),
            "new input arrives after the bounded CloudSync snapshot is selected");
    const auto newest_result=runtime.run_state_once(360,&authority);
    require(newest_result && newest_result->ack==gs::AckClass::Durable &&
            newest_result->rule_signals.empty() && state.identities()==boundary+2U,
            "new no-output input advances the selected checkpoint while the old output remains pending");
    const auto legacy_wait=worker.run_hub_rule_decision_once(true,0,1);
    require(legacy_wait.waiting_for_source_commit==1 && legacy_wait.submitted==0 &&
            transport.calls==0,
            "maintained legacy publication still waits for original raw backend COMMITTED");
    const auto lost_reply=worker.run_host_semantic_hub_rule_decision_once(true,0,1);
    require(lost_reply.submitted==1 && lost_reply.completed==0 && transport.calls==1 &&
            runtime.pending_hub_rule_decisions(32).size()==1 &&
            transport.last_proof_boundary==boundary+2U &&
            transport.committed_payloads.size()==1 && transport.caregiver_effects==1,
            "stale worker snapshot is rebound; a committed response lost in transit leaves one exact obligation and one visible effect");
    const auto retry_wait=worker.run_host_semantic_hub_rule_decision_once(true,999,1);
    require(retry_wait.submitted==0 && transport.calls==1,
            "candidate retry backoff keeps exact output pending after lost reply");
    const auto committed=worker.run_host_semantic_hub_rule_decision_once(true,1000,1);
    require(committed.submitted==1 && committed.completed==1 && transport.calls==2 &&
            transport.committed_id==pending.front().decision_id() &&
            transport.committed_payloads.size()==1 && transport.caregiver_effects==1,
            "host semantic retry returns exact COMMITTED for the same decision without duplicating its visible effect");
    std::vector<gs::hub::HubRuleDecisionReceipt> receipts;
    require(worker.take_hub_rule_decision_receipts(receipts) && receipts.size()==1 &&
            receipts.front().decision_id==transport.committed_id &&
            runtime.acknowledge_hub_rule_decision(receipts.front()),
            "exact candidate COMMITTED receipt durably completes only its selected output");
    worker.finish_hub_rule_decision_receipt(receipts.front(),true);
    bool raw_source_completed=true;
    require(outbox.backend_completed(event_key,raw_source_completed) && !raw_source_completed &&
            runtime.pending_hub_rule_decisions(32).empty(),
            "semantic candidate completes the meaningful result without fabricating raw input COMMITTED");
    HostSemanticLocalCompletionProof post_receipt_proof;
    require(state.host_semantic_local_completion_proof(pending.front(),boundary+2U,post_receipt_proof) &&
            state.verify_host_semantic_local_completion_proof(post_receipt_proof) &&
            post_receipt_proof.selected_decision_completed &&
            post_receipt_proof.selected_intents==state.selected_intent_reference(),
            "candidate proof advances with the exact selected output-completion root");

    DurableEventOutbox reboot_outbox(segments,crypto,key,limits);
    RuntimeStateStore reboot_state(files,crypto,key);
    reboot_outbox.bind_lifecycle_capacity(budget);
    reboot_state.bind_lifecycle_capacity(budget);
    require(reboot_outbox.recover()==OutboxRecovery::Ready &&
            reboot_state.recover(reboot_outbox.record_count()),
            "semantic proof exact input and selected root survive restart");
    OutboxJournalBackend reboot_backend(reboot_outbox);
    gs::hub::HubRuntime reboot(32,reboot_backend);
    reboot.bind_runtime_state(reboot_state);
    require(reboot.restore_from_journal(),"semantic proof reducer recovers after restart");
    SemanticInputProof recovered_input;
    require(!reboot_state.verify_semantic_input_proof(zero_output_proof) &&
            reboot_state.semantic_input_proof(later_event.key.str(),recovered_input) &&
            reboot_state.verify_semantic_input_proof(recovered_input) &&
            recovered_input.payload_digest == zero_output_proof.payload_digest,
            "zero-output evidence refreshes after checkpoint advance and restart");
    HostSemanticLocalCompletionProof recovered_proof;
    require(reboot_state.host_semantic_local_completion_proof(pending.front(),boundary+2U,
                recovered_proof) &&
            reboot_state.verify_host_semantic_local_completion_proof(recovered_proof) &&
            recovered_proof.selected_decision_completed &&
            recovered_proof.proof_digest==post_receipt_proof.proof_digest &&
            recovered_proof.selected_checkpoint_digest==post_receipt_proof.selected_checkpoint_digest &&
            recovered_proof.selected_intents==post_receipt_proof.selected_intents,
            "restart reproduces proof for the exact selected output-completion state");

    MemorySegments timer_segments(4U*1024U*1024U);
    StateFiles timer_files;
    DurableEventOutbox timer_outbox(timer_segments,crypto,key,limits);
    LifecycleCapacity timer_budget;
    RuntimeStateStore timer_state(timer_files,crypto,key);
    timer_outbox.bind_lifecycle_capacity(timer_budget);
    timer_state.bind_lifecycle_capacity(timer_budget);
    const auto timer_outbox_recovery=timer_outbox.recover();
    const bool timer_state_recovered=timer_state.recover(0);
    std::cout<<"WP1_TIMER_ONLY_PROOF_RECOVERY outbox="
             <<static_cast<unsigned>(timer_outbox_recovery)
             <<" state="<<timer_state_recovered<<"\n";
    require(timer_outbox_recovery==OutboxRecovery::Empty,
            "timer-only proof fixture recovers empty outbox");
    require(timer_state_recovered,"timer-only proof fixture recovers empty runtime state");
    OutboxJournalBackend timer_backend(timer_outbox);
    gs::hub::HubRuntime timer_runtime(32,timer_backend);
    timer_runtime.bind_runtime_state(timer_state);
    require(timer_runtime.restore_from_journal() &&
            timer_runtime.enable_rule_intent_stream({64U*1024U,16U*1024U}),
            "timer-only proof fixture selects empty bounded runtime state");
    gs::hub::HubRuleDecisionIntent timer_intent;
    timer_intent.decision={gs::RuleSignalKind::MissingMorningActivity,gs::RuleTone::Concern,
        "Home-A:2026-12-27:Morning-Check:missing","missing_morning_activity",0,true,false};
    timer_intent.decided_at=1800000200;
    timer_intent.origin_home_id=authority.home_id;
    timer_intent.origin_hub_device_id=authority.hub_device_id;
    timer_intent.origin_ownership_epoch=authority.ownership_epoch;
    Bytes timer_checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(timer_runtime,timer_checkpoint) &&
            timer_state.save_checkpoint_with_rule_intents(timer_checkpoint,0,{timer_intent}),
            "timer-only intent authority is selected with its reducer checkpoint");
    HostSemanticLocalCompletionProof timer_proof;
    require(timer_state.host_semantic_local_completion_proof(timer_intent,0,timer_proof) &&
            timer_state.verify_host_semantic_local_completion_proof(timer_proof) &&
            timer_proof.canonical_event_key.empty() && timer_proof.event_ordinal==0 &&
            timer_proof.selected_decision_id==timer_intent.decision_id() &&
            timer_proof.decision_authority.home_id==authority.home_id &&
            timer_proof.selected_intents==timer_state.selected_intent_reference(),
            "timer-only proof binds selected exact intent and authority without inventing EventKey");

    MemorySegments multi_segments(4U*1024U*1024U);
    StateFiles multi_files;
    auto multi_limits=limits;
    multi_limits.body_retirement_enabled=retire_multi;
    multi_limits.semantic_retirement_enabled=retire_multi;
    DurableEventOutbox multi_outbox(multi_segments,crypto,key,multi_limits);
    LifecycleCapacity multi_budget;
    RuntimeStateStore multi_state(multi_files,crypto,key,true);
    multi_outbox.bind_lifecycle_capacity(multi_budget);
    multi_state.bind_lifecycle_capacity(multi_budget);
    require(multi_outbox.recover()==OutboxRecovery::Empty && multi_state.recover(0),
            "multi-output proof fixture recovers empty durable stores");
    OutboxJournalBackend multi_backend(multi_outbox);
    gs::hub::HubRuntime multi_runtime(32,multi_backend);
    multi_runtime.bind_runtime_state(multi_state);
    require(multi_runtime.restore_from_journal(),"multi-output runtime restores");
    multi_runtime.authorize_node("room1",42,true);
    gs::ActivityRuleConfig multi_rules;
    multi_rules.quiet_hours_enabled=false;
    multi_rules.daytime_inactivity_enabled=false;
    multi_rules.morning_sequence_enabled=false;
    multi_rules.night_start_minute=0;
    multi_rules.night_end_minute=1439;
    multi_rules.night_bathroom_location="bathroom";
    multi_rules.night_common_location="bathroom";
    multi_rules.night_bathroom_visit_threshold=0;
    multi_rules.night_common_visit_threshold=0;
    multi_rules.post_door_inactivity_enabled=false;
    multi_runtime.configure_activity_rules(multi_rules);
    require(multi_runtime.enable_rule_intent_stream({64U*1024U,16U*1024U},true) &&
            multi_state.semantic_selection_active(),
            "multi-output proof fixture selects its exact intent root");
    auto multi_message=make_message(1);
    multi_message.event_type=gs::EventKind::Motion;
    multi_message.location="bathroom";
    require(multi_runtime.authenticated_radio_message_callback(multi_message,"room1",
                "device-room1",42,1800000300,1000,0,9,owner_digest),
            "multi-output source observation enters through authenticated ownership");
    const auto multi_processed=multi_runtime.run_state_once(60,&authority);
    require(multi_processed && multi_processed->ack==gs::AckClass::Durable &&
            multi_processed->rule_signals.size()==2,
            "one observation preserves both independent bounded night contributions");
    const auto multi_pending=multi_runtime.pending_hub_rule_decisions(32);
    require(multi_pending.size()==2,
            "multiple exact output obligations remain selected for one observation");
    auto multi_input_event=gs::domain_event_from_node_message(multi_message,1800000300);
    multi_input_event.key.physical_device_id="device-room1";
    const auto multi_input_key=multi_input_event.key.str();
    SemanticInputProof multi_input_proof;
    require(multi_state.semantic_input_proof(multi_input_key,multi_input_proof) &&
            multi_state.verify_semantic_input_proof(multi_input_proof),
            "multiple output input has one selected processing proof");
    for(const auto& intent:multi_pending) {
        HostSemanticLocalCompletionProof multi_proof;
        require(multi_state.host_semantic_local_completion_proof(intent,1,multi_proof) &&
                multi_state.verify_host_semantic_local_completion_proof(multi_proof) &&
                multi_proof.canonical_event_key==multi_input_key &&
                multi_proof.selected_intents==multi_state.selected_intent_reference(),
                "each independently selected output has a proof for the same exact input and root");
    }
    if (retire_multi) {
        gs::hub::durable::RetirementSnapshot snapshot;
        snapshot.storage_epoch=7; snapshot.generation=1; snapshot.occupancy_mask=1;
        auto& node=snapshot.nodes[0]; node.binding_digest=owner_digest; node.enrollment_generation=9;
        node.report_generation=1; node.report_hmac.fill(0x62); node.current_origin_session=42;
        node.durable_admission_highwater=1;
        gs::hub::durable::RetirementSnapshotReference reference;
        reference.bank=0; reference.generation=1; reference.digest.fill(0x63);
        require(multi_outbox.publish_replay_fence(7,reference,1) &&
                multi_runtime.bind_replay_fence(snapshot,7,reference,multi_outbox),"multi-output selected Node report");
        BodyCompactionStats stats;
        require(multi_runtime.compact_semantic_input_bodies(multi_outbox,authority,stats)==ReclaimResult::Reclaimed &&
                stats.retired_records==1 && multi_runtime.pending_hub_rule_decisions(32).size()==2,
                "multiple-output body retired while both exact obligations survive");
        SemanticTransport result_transport(multi_state,multi_runtime);
        result_transport.lose_next_committed_reply=false;
        gs::hub::CloudSyncWorker result_worker(multi_runtime.journal(),multi_runtime,current_authority,result_transport);
        require(result_worker.refresh_hub_rule_decision_snapshot(),"retired source snapshots exact result proofs");
        const auto result=result_worker.run_host_semantic_hub_rule_decision_once(true,0,2);
        std::vector<gs::hub::HubRuleDecisionReceipt> result_receipts;
        require(result.completed==2 && result_transport.caregiver_effects==2 &&
                result_worker.take_hub_rule_decision_receipts(result_receipts) && result_receipts.size()==2,
                "both independent semantic results receive exact modeled backend COMMITTED after body removal");
        for (const auto& receipt:result_receipts) {
            require(multi_runtime.acknowledge_hub_rule_decision(receipt),"select exact result receipt");
            result_worker.finish_hub_rule_decision_receipt(receipt,true);
        }
        bool raw_completed=true;
        require(multi_outbox.backend_completed(multi_input_key,raw_completed) && !raw_completed &&
                multi_runtime.pending_hub_rule_decisions(32).empty(),"result completion preserves absent raw receipt");
        require(multi_state.semantic_input_proof(multi_input_key,multi_input_proof),"refresh after output completion");
        auto later_message=make_message(2);
        later_message.location="bedroom";
        require(multi_runtime.authenticated_radio_message_callback(later_message,"room1",
                    "device-room1",42,1800000301,2000,0,9,owner_digest),
                "later activity supersedes the input timer anchor");
        const auto later_processed=multi_runtime.run_state_once(61,&authority);
        require(later_processed && later_processed->ack==gs::AckClass::Durable &&
                multi_state.identities()==2,
                "later checkpoint keeps the newer source identity selected");
        snapshot.generation=2;
        node.report_generation=2;
        node.report_hmac.fill(0x65);
        node.durable_admission_highwater=2;
        reference.bank=1;
        reference.generation=2;
        reference.digest.fill(0x66);
        require(multi_outbox.publish_replay_fence(7,reference,2) &&
                multi_runtime.bind_replay_fence(snapshot,7,reference,multi_outbox),
                "advanced Node retirement report selects the checkpoint boundary");
        IdentityCompactionPlan identity_plan;
        const auto retain_identity=[](void*,const IdentityCompactionRecord&) { return true; };
        require(multi_runtime.plan_identity_compaction(retain_identity,nullptr,identity_plan) &&
                identity_plan.fenced_records==1 && identity_plan.retained_records==1 &&
                identity_plan.replay_fence_count==1,
                "only the semantically retired, dependency-free identity is eligible");
        const auto planned_identity=identity_plan;
        const auto previous_identity_head_bytes=multi_files.files.at("identity.head").size();
        const auto identity_reads_before=multi_files.reads;
        const auto identity_compaction_started=std::chrono::steady_clock::now();
        multi_files.persist_then_fail="identity.head";
        require(!multi_runtime.compact_identity_generation(4096,identity_plan) && multi_files.halted,
                "identity root publication interruption leaves restart-selected state");
        const auto identity_compaction_us=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-identity_compaction_started).count();
        const auto identity_compaction_reads=multi_files.reads-identity_reads_before;
        StateFiles recovered_files=multi_files;
        recovered_files.halted=false;
        recovered_files.persist_then_fail.clear();
        multi_files.halted=false;
        StateFiles conflicting_checkpoint_files=recovered_files;
        RuntimeStateStore conflicting_checkpoint_writer(conflicting_checkpoint_files,crypto,key,true);
        Bytes conflicting_checkpoint;std::uint64_t conflicting_boundary=0;bool conflicting_found=false;
        require(conflicting_checkpoint_writer.recover(2) &&
                conflicting_checkpoint_writer.load_checkpoint(conflicting_checkpoint,
                    conflicting_boundary,conflicting_found) && conflicting_found &&
                conflicting_boundary==2,"cross-root fixture loads its authenticated selected checkpoint");
        conflicting_checkpoint.push_back(0x5a);
        require(conflicting_checkpoint_writer.save_checkpoint(conflicting_checkpoint,conflicting_boundary),
                "cross-root fixture publishes an authenticated same-boundary successor checkpoint");
        RuntimeStateStore conflicting_checkpoint_reader(conflicting_checkpoint_files,crypto,key,true);
        Bytes selected_successor;std::uint64_t selected_successor_boundary=0;bool selected_successor_found=false;
        require(conflicting_checkpoint_reader.recover(2) &&
                conflicting_checkpoint_reader.load_checkpoint(selected_successor,
                    selected_successor_boundary,selected_successor_found) && selected_successor_found &&
                selected_successor_boundary==conflicting_boundary && selected_successor==conflicting_checkpoint,
                "authenticated same-boundary successor retains its exact selected state");
        StateFiles incompatible_files=recovered_files;
        const auto incompatible_before=incompatible_files.files;
        RuntimeStateStore incompatible_reader(incompatible_files,crypto,key);
        require(!incompatible_reader.recover(2) && incompatible_files.files==incompatible_before,
                "older reader rejects semantic identity root before file mutation");
        RuntimeStateStore recovered_state(recovered_files,crypto,key,true);
        recovered_state.bind_lifecycle_capacity(multi_budget);
        require(recovered_state.recover(2) && recovered_state.semantic_identity_compaction_active() &&
                recovered_state.identities()==1 && recovered_files.files.count("identity.log"),
                "interrupted identity generation recovers without early bank cleanup");
        OutboxJournalBackend recovered_backend(multi_outbox);
        gs::hub::HubRuntime recovered_runtime(32,recovered_backend);
        recovered_runtime.bind_runtime_state(recovered_state);
        require(recovered_runtime.bind_replay_fence(snapshot,7,reference,multi_outbox),
                "semantic manifest/checkpoint/Node report bind before reducer replay");
        require(recovered_runtime.restore_from_journal(),
                "identity recovery restores reducer checkpoint after root binding");
        recovered_runtime.authorize_node("room1",42,true);
        require(recovered_files.files.count("identity.log")==0,
                "manifest, checkpoint, report and identity root bind before cleanup");
        auto conflicting_message=multi_message;
        conflicting_message.location="changed-payload";
        auto fresh_message=make_message(3);
        fresh_message.location="living-room";
        IdentityCompactionPlan repeated_identity_plan;
        require(recovered_runtime.plan_identity_compaction(retain_identity,nullptr,repeated_identity_plan) &&
                repeated_identity_plan.fenced_records==0 && repeated_identity_plan.retained_records==1 &&
                repeated_identity_plan.replay_fence_count==1,
                "repeated identity planning carries the existing source replay floor");
        require(recovered_runtime.compact_identity_generation(4096,repeated_identity_plan),
                "second semantic identity generation publishes successfully");
        require(repeated_identity_plan.replay_fence_count==1,
                "repeated identity root publication preserves the existing replay floor");
        StateFiles repeated_files=recovered_files;
        RuntimeStateStore repeated_state(repeated_files,crypto,key,true);
        repeated_state.bind_lifecycle_capacity(multi_budget);
        gs::hub::HubRuntime repeated_runtime(32,recovered_backend);
        repeated_runtime.bind_runtime_state(repeated_state);
        require(repeated_state.recover(2) &&
                repeated_runtime.bind_replay_fence(snapshot,7,reference,multi_outbox) &&
                repeated_runtime.restore_from_journal(),
                "repeatedly compacted identity root and checkpoint recover together");
        repeated_runtime.authorize_node("room1",42,true);
        require(!repeated_runtime.authenticated_radio_message_callback(multi_message,"room1",
                    "device-room1",42,1800000302,3000,0,9,owner_digest),
                "reclaimed key remains rejected after repeated compaction and restart");
        require(!repeated_runtime.authenticated_radio_message_callback(conflicting_message,"room1",
                    "device-room1",42,1800000303,3001,0,9,owner_digest),
                "reclaimed conflict remains rejected after repeated compaction and restart");
        require(repeated_runtime.authenticated_radio_message_callback(fresh_message,"room1",
                    "device-room1",42,1800000304,3002,0,9,owner_digest),
                "newer sequence remains admitted after repeated compaction and restart");
        auto changed_owner_digest=owner_digest;
        changed_owner_digest.fill(0x71);
        snapshot.generation=3;
        node.enrollment_generation=10;
        node.binding_digest=changed_owner_digest;
        node.report_generation=3;
        node.report_hmac.fill(0x72);
        node.current_origin_session=43;
        node.durable_admission_highwater=0;
        reference.bank=2;
        reference.generation=3;
        reference.digest.fill(0x73);
        repeated_runtime.authorize_node("room1",43,true);
        require(multi_outbox.publish_replay_fence(7,reference,2) &&
                repeated_runtime.bind_replay_fence(snapshot,7,reference,multi_outbox) &&
                !repeated_runtime.authenticated_radio_message_callback(multi_message,"room1",
                    "device-room1",43,1800000305,3003,0,10,changed_owner_digest),
                "re-enrollment retains the previous session replay floor");
        auto next_enrollment_message=make_message(1);
        next_enrollment_message.session_id=43;
        require(repeated_runtime.authenticated_radio_message_callback(next_enrollment_message,"room1",
                    "device-room1",43,1800000306,3004,0,10,changed_owner_digest),
                "monotonic new enrollment session passes the prior replay floor");
        std::cout<<"WP1_SEMANTIC_IDENTITY_RECLAIM source_bytes="<<planned_identity.source_bytes
                 <<" retained_bytes="<<planned_identity.candidate_record_bytes
                 <<" reclaimed_bytes="<<planned_identity.source_bytes-planned_identity.candidate_record_bytes
                 <<" selected_rows="<<planned_identity.retained_records
                 <<" replay_fences="<<static_cast<unsigned>(planned_identity.replay_fence_count)
                 <<" root_bytes="<<recovered_files.files.at("identity.head").size()
                 <<" root_growth="<<static_cast<std::int64_t>(recovered_files.files.at("identity.head").size())-
                    static_cast<std::int64_t>(previous_identity_head_bytes)
                 <<" transaction_reads="<<identity_compaction_reads
                 <<" transaction_host_us="<<identity_compaction_us
                 <<" required_workspace="<<planned_identity.candidate_record_bytes+
                    std::max<std::uint32_t>(4096,RuntimeStateStore::minimum_compaction_safety_reserve_bytes)+2048U
                 <<"\n";
        std::cout<<"WP1_RETIRED_MULTI_OUTPUT outputs=2 raw_receipt=UNSET reclaimed="
                 <<stats.original_body_bytes-stats.retained_body_bytes<<"\n";
    }
    RuntimeStateStore legacy_reader(multi_files,crypto,key);
    require(!legacy_reader.recover(retire_multi?2:1),"default reader rejects semantic selection");
    RuntimeStateStore semantic_reader(multi_files,crypto,key,true);
    require(semantic_reader.recover(retire_multi?2:1) && semantic_reader.semantic_selection_active() &&
            (retire_multi ? (!semantic_reader.verify_semantic_input_proof(multi_input_proof) &&
                             semantic_reader.identities()==1)
                          : semantic_reader.verify_semantic_input_proof(multi_input_proof)),
            "candidate selection preserves the retained identity and rejects the reclaimed proof");
    std::cout<<"WP1_SEMANTIC_LOCAL_COMPLETION_PROOF version="<<proof.version
             <<" ordinal="<<proof.event_ordinal<<" boundary="<<proof.checkpoint_boundary
             <<" output_count="<<pending.size()<<" authenticated_owner=1"
             <<" semantic_host_result_receipt=EXACT raw_input_receipt=UNSET"
             <<" production_retirement=NOT_AUTHORIZED"
             <<" restart_digest=EXACT\n";
}

void door_episode_intent_correlation_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.completion_escrow_enabled=true;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    LifecycleCapacity budget;
    RuntimeStateStore state(files,crypto,key);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty && state.recover(0),
            "door episode output fixture recovers empty stores");
    OutboxJournalBackend backend(outbox);
    const gs::hub::CloudAuthorityBinding authority{"Home-Door","Hub-Door",3};
    std::array<std::uint8_t,32> owner_digest{};
    owner_digest.fill(0x39);
    gs::ActivityRuleConfig rules;
    rules.quiet_start_minute=0;
    rules.quiet_end_minute=0;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=false;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    rules.post_door_inactivity_enabled=false;
    std::string opening_key;
    {
        gs::hub::HubRuntime runtime(32,backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(),"door episode runtime restores");
        runtime.authorize_node("room1",42,true);
        runtime.configure_activity_rules(rules);
        require(runtime.enable_rule_intent_stream({64U*1024U,16U*1024U}),
                "door episode runtime selects durable intent root");
        auto open=make_message(1);
        open.event_type=gs::EventKind::DoorOpen;
        open.sensor_type=gs::SensorType::Reed;
        open.location="entry";
        require(runtime.authenticated_radio_message_callback(open,"room1",
                    "device-room1",42,1800001000,1000,0,9,owner_digest),
                "first door opening enters through authenticated Node admission");
        const auto result=runtime.run_state_once(120,&authority);
        require(result && result->ack==gs::AckClass::Durable &&
                result->rule_signals.size()==1 &&
                result->rule_signals.front().kind==gs::RuleSignalKind::UnexpectedDoorOpen,
                "first episode selects one immediate durable concern");
        const auto first_pending=runtime.pending_hub_rule_decisions(32);
        require(first_pending.size()==1,"first durable output population is one");
        opening_key=first_pending.front().source_event_key;
    }
    {
        gs::hub::HubRuntime recovered(32,backend);
        recovered.bind_runtime_state(state);
        require(recovered.restore_from_journal(),"door episode reducer recovers after restart");
        recovered.authorize_node("room1",42,true);
        recovered.configure_activity_rules(rules);
        auto repeated=make_message(2);
        repeated.event_type=gs::EventKind::DoorOpen;
        repeated.sensor_type=gs::SensorType::Reed;
        repeated.location="entry";
        require(recovered.authenticated_radio_message_callback(repeated,"room1",
                    "device-room1",42,1800001010,2000,0,9,owner_digest),
                "repeated open observation enters after restart");
        const auto duplicate_result=recovered.run_state_once(120,&authority);
        const auto after_repeat=recovered.pending_hub_rule_decisions(32);
        require(duplicate_result && duplicate_result->ack==gs::AckClass::Durable &&
                duplicate_result->rule_signals.empty() && after_repeat.size()==1 &&
                after_repeat.front().source_event_key==opening_key,
                "restart preserves one accepted output and repeated open adds none");
        const auto continued=recovered.activity_timers(1800001030,120,true,&authority);
        require(continued.size()==1 && continued.front().kind==gs::RuleSignalKind::DoorLeftOpen,
                "continued open still creates its required long-open transition");
        auto close=make_message(3);
        close.event_type=gs::EventKind::DoorClosed;
        close.sensor_type=gs::SensorType::Reed;
        close.location="entry";
        require(recovered.authenticated_radio_message_callback(close,"room1",
                    "device-room1",42,1800001040,3000,0,9,owner_digest),
                "close observation enters through authenticated Node admission");
        const auto closed=recovered.run_state_once(121,&authority);
        require(closed && closed->ack==gs::AckClass::Durable &&
                closed->rule_signals.size()==1 && closed->rule_signals.front().resolves_prior,
                "close resolves the same accepted episode");
        const auto resolved_pending=recovered.pending_hub_rule_decisions(32);
        require(resolved_pending.size()==3 &&
                resolved_pending[0].source_event_key==opening_key &&
                resolved_pending[1].source_event_key==opening_key,
                "one repeated episode retains three required durable transitions");
    }
    {
        gs::hub::HubRuntime recovered(32,backend);
        recovered.bind_runtime_state(state);
        require(recovered.restore_from_journal(),"resolved door obligations recover after second restart");
        recovered.authorize_node("room1",42,true);
        recovered.configure_activity_rules(rules);
        require(recovered.pending_hub_rule_decisions(32).size()==3,
                "restart preserves exact three-obligation resolved episode population");
        recovered.authorize_node("side-door",42,true);
        auto independent=make_message(4);
        independent.node_id="side-door";
        independent.event_type=gs::EventKind::DoorOpen;
        independent.sensor_type=gs::SensorType::Reed;
        independent.location="side-entry";
        require(recovered.authenticated_radio_message_callback(independent,"side-door",
                    "device-side-door",42,1800001050,4000,0,9,owner_digest),
                "independent door source enters through its enrollment");
        const auto independent_result=recovered.run_state_once(120,&authority);
        require(independent_result && independent_result->rule_signals.size()==1 &&
                recovered.pending_hub_rule_decisions(32).size()==4,
                "independent source keeps its own durable concern output");
    }
    std::cout<<"WP1_DOOR_EPISODE_DURABLE_OUTPUTS repeated_open_added=0 "
             <<"same_episode_obligations=3 independent_source_total=4 restart=EXACT\n";
}

void bounded_door_source_lifecycle_test() {
    gs::ActivityRuleConfig config;
    config.quiet_hours_enabled=false;
    config.door_open_timeout_seconds=30;
    config.post_door_inactivity_enabled=true;
    config.post_door_inactivity_seconds=20;
    config.daytime_inactivity_enabled=false;
    config.morning_sequence_enabled=false;
    config.night_activity_enabled=false;
    gs::ActivityRuleState state;
    state.independent_doors=true;
    auto apply=[&](gs::DomainEvent event,const gs::RuleEvaluationContext& context) {
        require(gs::RulesCore::activity_admission_ready(state,event,context),
                "door lifecycle input passes bounded admission");
        return gs::RulesCore::apply_activity_event(state,config,event,600,context);
    };
    const auto owner_context=[](std::uint8_t slot,std::uint32_t generation,
            std::uint8_t digest,std::int8_t reusable=-1) {
        gs::RuleEvaluationContext context;
        context.enrollment_slot=slot;
        context.enrollment_generation=generation;
        context.owner_binding_digest.fill(digest);
        context.reusable_door_slot=reusable;
        return context;
    };
    const auto event_for=[](const std::string& source,const std::string& device,
            std::uint64_t session,std::uint64_t sequence,gs::EventKind kind,
            gs::EpochSeconds at) {
        gs::DomainEvent event;
        event.key={source,session,sequence,device};
        event.kind=kind;
        event.sensor_type=kind==gs::EventKind::Motion
            ? gs::SensorType::Pir : gs::SensorType::Reed;
        event.location="entry";
        event.occurred_at=at;
        event.received_at=at;
        return event;
    };
    constexpr gs::EpochSeconds start=1800020000;
    for (std::uint8_t slot=0;slot<gs::ActivityRuleState::maximum_door_sources;++slot) {
        const auto source="door"+std::to_string(slot);
        const auto device="device-"+source;
        const auto context=owner_context(slot,1,static_cast<std::uint8_t>(slot+1));
        const auto at=start+static_cast<gs::EpochSeconds>(slot)*10;
        (void)apply(event_for(source,device,100+slot,1,gs::EventKind::DoorOpen,at),context);
        (void)apply(event_for(source,device,100+slot,2,gs::EventKind::DoorClosed,at+2),context);
        (void)apply(event_for(source,device,100+slot,3,gs::EventKind::Motion,at+3),context);
    }
    require(state.door_episodes.size()==gs::ActivityRuleState::maximum_door_sources &&
            std::all_of(state.door_episodes.begin(),state.door_episodes.end(),
                [](const gs::DoorEpisode& door){return !door.open && door.activity_seen;}),
            "ten terminal sources retain independent resolved state");
    const auto lifecycle_started=std::chrono::steady_clock::now();
    for (std::uint32_t generation=2;generation<=12;++generation) {
        const auto source="replacement-"+std::to_string(generation);
        const auto device="device-"+source;
        const auto context=owner_context(0,generation,
            static_cast<std::uint8_t>(0x40U+generation),0);
        const auto at=start+static_cast<gs::EpochSeconds>(generation)*100;
        (void)apply(event_for(source,device,200+generation,1,gs::EventKind::DoorOpen,at),context);
        require(state.door_episodes.size()==gs::ActivityRuleState::maximum_door_sources &&
                state.door_episodes[0].source_id==source &&
                state.door_episodes[0].enrollment_generation==generation &&
                state.door_episodes[0].replaced_enrollment_generation==generation-1,
                "terminal source slot reuses without losing enrollment watermark");
        (void)apply(event_for(source,device,200+generation,2,gs::EventKind::DoorClosed,at+2),
                    owner_context(0,generation,static_cast<std::uint8_t>(0x40U+generation)));
        (void)apply(event_for(source,device,200+generation,3,gs::EventKind::Motion,at+3),
                    owner_context(0,generation,static_cast<std::uint8_t>(0x40U+generation)));
    }
    const auto& latest=state.door_episodes[0];
    auto delayed=event_for(latest.source_id,latest.physical_device_id,
        latest.last_origin_session,1,gs::EventKind::DoorOpen,latest.observed_at+10);
    const auto previous_anchor=latest.anchor_event_id;
    const auto previous_event_watermark=latest.last_event_id;
    require(gs::RulesCore::activity_admission_ready(state,delayed,
                owner_context(0,12,0x4c)) &&
            gs::RulesCore::apply_activity_event(state,config,delayed,600,
                owner_context(0,12,0x4c)).empty() &&
            !state.door_episodes[0].open && state.door_episodes[0].anchor_event_id==previous_anchor &&
            state.door_episodes[0].last_event_id==previous_event_watermark &&
            state.door_episodes[0].last_sequence==3,
            "delayed same-source event cannot reopen or overwrite chronology");
    auto delayed_new_owner=event_for(latest.source_id,latest.physical_device_id,
        latest.last_origin_session+1,1,gs::EventKind::DoorOpen,latest.observed_at-1);
    const auto delayed_context=owner_context(0,13,0x4d,0);
    require(gs::RulesCore::activity_admission_ready(state,delayed_new_owner,delayed_context) &&
            gs::RulesCore::apply_activity_event(state,config,delayed_new_owner,600,
                delayed_context).empty() && !state.door_episodes[0].open &&
            state.door_episodes[0].enrollment_generation==12 &&
            state.door_episodes[0].last_event_id==previous_event_watermark,
            "new enrollment cannot use slot reuse to rewind same-source chronology");
    auto current_new_owner=event_for(latest.source_id,latest.physical_device_id,
        latest.last_origin_session+1,2,gs::EventKind::DoorOpen,latest.observed_at+1);
    const auto current_context=owner_context(0,13,0x4d,0);
    require(gs::RulesCore::activity_admission_ready(state,current_new_owner,current_context) &&
            gs::RulesCore::apply_activity_event(state,config,current_new_owner,600,
                current_context).empty() && state.door_episodes[0].open &&
            state.door_episodes[0].enrollment_generation==13 &&
            state.door_episodes[0].replaced_enrollment_generation==12,
            "monotonic same-source enrollment replacement retains the generation watermark");
    auto old_owner=event_for(latest.source_id,latest.physical_device_id,
        latest.last_origin_session+1,1,gs::EventKind::DoorOpen,latest.observed_at+20);
    require(!gs::RulesCore::activity_admission_ready(state,old_owner,
                owner_context(0,11,0x4b)),
            "superseded enrollment cannot reopen a reused source slot");

    gs::ActivityRuleState open_timers;
    open_timers.independent_doors=true;
    for (unsigned slot=0;slot<gs::ActivityRuleState::maximum_door_sources;++slot) {
        gs::DoorEpisode door;
        door.source_id="timer"+std::to_string(slot);
        door.physical_device_id="timer-device"+std::to_string(slot);
        door.anchor_event_id="timer-key-"+std::to_string(slot);
        door.opening_event_id=door.anchor_event_id;
        door.last_event_id=door.anchor_event_id;
        door.anchor_at=1800030000;
        door.observed_at=door.anchor_at;
        door.open=true;
        open_timers.door_episodes.push_back(door);
    }
    gs::RuleEvaluationContext timer_context;
    const auto timer_now=1800030040;
    std::vector<std::string> selected;
    for (unsigned pass=0;pass<gs::ActivityRuleState::maximum_door_sources;++pass) {
        const auto decisions=gs::RulesCore::evaluate_activity_timers(
            open_timers,config,timer_now,600,timer_context);
        require(decisions.size()==1,"one due door timer emits per bounded pass");
        selected.push_back(decisions.front().stable_key);
        if (pass==0) {
            // A continuing arrival makes the first slot due again while the
            // remaining original timers still wait.
            open_timers.door_episodes[0].alerted=false;
            open_timers.door_episodes[0].anchor_event_id="timer-key-new-arrival";
        }
    }
    require(selected.front()=="door-left-open:timer-key-0" &&
            selected[1]=="door-left-open:timer-key-1" &&
            selected.back()=="door-left-open:timer-key-9" &&
            open_timers.next_open_timer_slot==0,
            "round-robin timer pass bounds every source despite continuing earlier arrivals");
    gs::ActivityRuleState post_timers;
    post_timers.independent_doors=true;
    for (unsigned slot=0;slot<gs::ActivityRuleState::maximum_door_sources;++slot) {
        gs::DoorEpisode door;
        door.source_id="post"+std::to_string(slot);
        door.physical_device_id="post-device"+std::to_string(slot);
        door.anchor_event_id="post-key-"+std::to_string(slot);
        door.last_event_id=door.anchor_event_id;
        door.anchor_at=1800030000;
        door.observed_at=door.anchor_at;
        post_timers.door_episodes.push_back(door);
    }
    for (unsigned pass=0;pass<gs::ActivityRuleState::maximum_door_sources;++pass) {
        const auto decisions=gs::RulesCore::evaluate_activity_timers(
            post_timers,config,timer_now,600,timer_context);
        require(decisions.size()==1 &&
                decisions.front().kind==gs::RuleSignalKind::PostDoorInactivity,
                "one due post-door timer emits per bounded pass");
        if (pass==0) {
            post_timers.door_episodes[0].alerted=false;
            post_timers.door_episodes[0].anchor_event_id="post-key-new-arrival";
        }
    }
    require(post_timers.next_post_door_timer_slot==0,
            "post-door timer cursor rotates independently through all sources");
    const auto lifecycle_host_us=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now()-lifecycle_started).count();
    std::cout<<"WP1_DOOR_SOURCE_LIFETIME rows="<<state.door_episodes.size()
             <<" replacements=11 chronology=retained open_timer_fairness=10"
             <<" post_timer_fairness=10 bounded_object_bytes="
             <<gs::ActivityRuleState::maximum_door_sources*sizeof(gs::DoorEpisode)
             <<" observed_vector_capacity="<<state.door_episodes.capacity()
             <<" host_us_11_replacements_20_timer_passes="<<lifecycle_host_us<<"\n";
}

void door_source_owner_reuse_runtime_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=true;
    limits.semantic_retirement_enabled=true;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    LifecycleCapacity budget;
    RuntimeStateStore state(files,crypto,key,true);
    outbox.bind_lifecycle_capacity(budget);
    state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty && state.recover(0),
            "source-reuse runtime recovers empty candidate stores");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal() &&
            runtime.enable_rule_intent_stream({64U*1024U,16U*1024U},true),
            "source-reuse runtime selects candidate reducer state");
    const gs::hub::CloudAuthorityBinding authority{"Home-Source-Reuse","Hub-Source-Reuse",3};
    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled=false;
    rules.door_open_timeout_seconds=30;
    rules.post_door_inactivity_enabled=true;
    rules.post_door_inactivity_seconds=20;
    rules.daytime_inactivity_enabled=false;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    runtime.configure_activity_rules(rules);

    std::array<std::uint8_t,32> old_digest{}; old_digest.fill(0x31);
    std::array<std::uint8_t,32> new_digest{}; new_digest.fill(0x72);
    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch=7;
    snapshot.generation=1;
    snapshot.occupancy_mask=1;
    auto& node=snapshot.nodes[0];
    node.binding_digest=old_digest;
    node.enrollment_generation=1;
    node.report_generation=1;
    node.report_hmac.fill(0x41);
    node.current_origin_session=42;
    gs::hub::durable::RetirementSnapshotReference reference;
    reference.bank=0;
    reference.generation=1;
    reference.digest.fill(0x51);
    require(outbox.publish_replay_fence(7,reference,0) &&
            runtime.bind_replay_fence(snapshot,7,reference,outbox),
            "initial enrollment report binds source-reuse runtime");
    auto admit=[&](gs::hub::HubRuntime& target,const std::string& source,
            const std::string& device,std::uint64_t session,std::uint64_t sequence,
            gs::EventKind kind,gs::EpochSeconds at,std::uint32_t generation,
            const std::array<std::uint8_t,32>& digest) {
        auto message=make_message(sequence);
        message.node_id=source;
        message.session_id=session;
        message.event_type=kind;
        message.sensor_type=kind==gs::EventKind::Motion
            ? gs::SensorType::Pir : gs::SensorType::Reed;
        message.location="entry";
        message.occurred_at=at;
        target.authorize_node(source,session,true);
        require(target.authenticated_radio_message_callback(message,source,device,session,
                    at,sequence*1000U,0,generation,digest),
                "authenticated owner event enters source lifecycle");
        const auto processed=target.run_state_once(600,&authority);
        require(processed && processed->ack==gs::AckClass::Durable,
                "source lifecycle event receives exact durable ACK");
        return processed->rule_signals;
    };
    constexpr gs::EpochSeconds start=1800040000;
    require(admit(runtime,"room-old","device-old",42,1,gs::EventKind::DoorOpen,
                start,1,old_digest).empty(),"old owner opens source episode");
    require(admit(runtime,"room-old","device-old",42,2,gs::EventKind::DoorClosed,
                start+2,1,old_digest).empty(),"old owner closes source episode");
    require(admit(runtime,"room-old","device-old",42,3,gs::EventKind::Motion,
                start+3,1,old_digest).empty() &&
            runtime.activity_state().door_episodes.size()==1 &&
            runtime.activity_state().door_episodes[0].activity_seen,
            "indoor motion resolves the old source post-door dependency");

    snapshot.generation=2;
    node.binding_digest=new_digest;
    node.enrollment_generation=2;
    node.report_generation=2;
    node.report_hmac.fill(0x73);
    node.current_origin_session=43;
    reference.bank=1;
    reference.generation=2;
    reference.digest.fill(0x74);
    require(outbox.publish_replay_fence(7,reference,3) &&
            runtime.bind_replay_fence(snapshot,7,reference,outbox),
            "newer enrollment report selects its source ownership boundary");
    require(admit(runtime,"room-new","device-new",43,1,gs::EventKind::DoorOpen,
                start+10,2,new_digest).empty() &&
            runtime.activity_state().door_episodes.size()==1 &&
            runtime.activity_state().door_episodes[0].source_id=="room-new" &&
            runtime.activity_state().door_episodes[0].enrollment_generation==2 &&
            runtime.activity_state().door_episodes[0].replaced_enrollment_generation==1,
            "terminal source slot reuses only for its newer authenticated enrollment");

    gs::hub::HubRuntime restarted(32,backend);
    restarted.bind_runtime_state(state);
    require(restarted.bind_replay_fence(snapshot,7,reference,outbox) &&
            restarted.restore_from_journal() &&
            restarted.activity_state().door_episodes.size()==1 &&
            restarted.activity_state().door_episodes[0].source_id=="room-new" &&
            restarted.activity_state().door_episodes[0].replaced_enrollment_generation==1,
            "reused source watermark and owner generation survive restart");
    auto stale=make_message(4);
    stale.node_id="room-old";
    stale.session_id=42;
    stale.event_type=gs::EventKind::DoorOpen;
    stale.sensor_type=gs::SensorType::Reed;
    stale.occurred_at=start+20;
    require(!restarted.authenticated_radio_message_callback(stale,"room-old","device-old",42,
                start+20,4000,0,1,old_digest),
            "superseded source owner is rejected before it can reopen a reused episode");
    std::cout<<"WP1_DOOR_SOURCE_RUNTIME reuse=1 owner_generation=1->2 restart=EXACT"
             <<" superseded_owner=REJECTED\n";
}

void independent_door_candidate_test(bool retire=false) {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits; limits.completion_escrow_enabled=true;
    limits.body_retirement_enabled=retire; limits.semantic_retirement_enabled=retire;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    LifecycleCapacity budget;
    RuntimeStateStore state(files,crypto,key,true);
    outbox.bind_lifecycle_capacity(budget); state.bind_lifecycle_capacity(budget);
    require(outbox.recover()==OutboxRecovery::Empty && state.recover(0),"candidate empty recovery");
    OutboxJournalBackend backend(outbox);
    const gs::hub::CloudAuthorityBinding authority{"Home-Door","Hub-Door",3};
    std::array<std::uint8_t,32> owner{}; owner.fill(0x39);
    gs::ActivityRuleConfig rules;
    rules.quiet_start_minute=0; rules.quiet_end_minute=0;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=false; rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false; rules.post_door_inactivity_enabled=true;
    rules.post_door_inactivity_seconds=20;
    auto admit=[&](gs::hub::HubRuntime& runtime,const std::string& source,unsigned seq,
                   gs::EventKind kind,gs::EpochSeconds at) {
        auto message=make_message(seq); message.node_id=source;
        message.event_type=kind; message.sensor_type=gs::SensorType::Reed; message.location="entry";
        message.occurred_at=at;
        runtime.authorize_node(source,42,false);
        auto source_owner=owner;
        const std::uint8_t slot=source=="room1" ? 0 : 1;
        source_owner[0]=static_cast<std::uint8_t>(0x39+slot);
        require(runtime.authenticated_radio_message_callback(message,source,"device-"+source,
            42,at,seq*1000,slot,9,source_owner),"candidate door authenticated admission");
        auto processed=runtime.run_state_once(120,&authority);
        require(processed && processed->ack==gs::AckClass::Durable,"candidate door durable ACK");
        return processed->rule_signals;
    };
    std::string first,second,close_key;
    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch=7; snapshot.generation=1; snapshot.occupancy_mask=3;
    for (std::uint8_t slot=0;slot<2;++slot) {
        auto& node=snapshot.nodes[slot]; node.binding_digest=owner;
        node.binding_digest[0]=static_cast<std::uint8_t>(0x39+slot);
        node.enrollment_generation=9; node.current_origin_session=42;
        node.report_generation=1; node.report_hmac.fill(0x41);
        node.durable_admission_highwater=slot==0?4:2;
    }
    snapshot.nodes[1].pending_count=1; snapshot.nodes[1].pending[0]={42,2};
    gs::hub::durable::RetirementSnapshotReference reference;
    reference.bank=0; reference.generation=1; reference.digest.fill(0x52);
    {
        gs::hub::HubRuntime runtime(32,backend); runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(),"candidate restores"); runtime.configure_activity_rules(rules);
        require(runtime.enable_rule_intent_stream({64U*1024U,16U*1024U},true),"candidate mode selects");
        require(admit(runtime,"room1",1,gs::EventKind::DoorOpen,1800001000).size()==1,"first door");
        require(admit(runtime,"room2",2,gs::EventKind::DoorOpen,1800001010).size()==1,"second door");
        require(admit(runtime,"room1",3,gs::EventKind::DoorOpen,1800001020).empty(),"repeat suppressed");
        const auto& doors=runtime.activity_state().door_episodes;
        require(doors.size()==2 && doors[0].anchor_at==1800001000 && doors[1].anchor_at==1800001010,
                "independent opening anchors retained"); first=doors[0].anchor_event_id; second=doors[1].anchor_event_id;
        require(admit(runtime,"room1",4,gs::EventKind::DoorClosed,1800001015).empty(),"stale close ignored");
        if (retire) {
            require(outbox.publish_replay_fence(7,reference,4) &&
                    runtime.bind_replay_fence(snapshot,7,reference,outbox),"selected synthetic Node report");
            BodyCompactionStats stats;
            segments.fail_lifecycle_publication_once=true;
            require(runtime.compact_semantic_input_bodies(outbox,authority,stats)==ReclaimResult::RestartRequired &&
                    outbox.recover()==OutboxRecovery::Ready,"interrupted semantic manifest publication recovers old selection");
            bool found=false;
            require(outbox.contains(first,found)==IdentityLookup::Found && found,"old body retained at prepublication cut");
            const auto start=std::chrono::steady_clock::now();
            require(runtime.compact_semantic_input_bodies(outbox,authority,stats)==ReclaimResult::Reclaimed &&
                    stats.retired_records==3 && stats.retained_records==1,"semantic compaction retains Node-pending source only");
            const auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
            bool completed=true;
            require(outbox.backend_completed(first,completed) && !completed &&
                    runtime.pending_hub_rule_decisions(32).size()==2,"semantic retirement preserves pending outputs without raw receipt");
            require(outbox.contains(second,found)==IdentityLookup::Found && found,"Node pending body retained");
            auto legacy_limits=limits; legacy_limits.semantic_retirement_enabled=false;
            DurableEventOutbox legacy_reader(segments,crypto,key,legacy_limits);
            Bytes before,after; bool root_found=false;
            require(segments.read_lifecycle_root(before,root_found) && root_found &&
                    legacy_reader.recover()==OutboxRecovery::IntegrityFailure &&
                    segments.read_lifecycle_root(after,root_found) && before==after,
                    "default reader rejects semantic manifest without replacing root");
            std::cout<<"WP1_SEMANTIC_RETIREMENT reclaimed="<<stats.original_body_bytes-stats.retained_body_bytes
                <<" manifest="<<stats.manifest_bytes<<" workspace="<<stats.temporary_required_bytes
                <<" classification_reads="<<stats.classification_frame_reads<<" host_us="<<us<<"\n";
        }
    }
    {
        gs::hub::HubRuntime runtime(32,backend); runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(),"concurrent door checkpoint restores");
        runtime.configure_activity_rules(rules);
        runtime.authorize_node("room1",42,false); runtime.authorize_node("room2",42,false);
        if (retire) {
            require(outbox.recover()==OutboxRecovery::Ready && runtime.bind_replay_fence(snapshot,7,reference,outbox),
                    "semantic manifest and report recover");
            require(admit(runtime,"room1",1,gs::EventKind::DoorOpen,1800001000).empty(),
                    "retired input exact retry creates no second effect");
            auto conflict=make_message(1); conflict.event_type=gs::EventKind::DoorOpen;
            conflict.sensor_type=gs::SensorType::Reed; conflict.location="different"; conflict.occurred_at=1800001000;
            const bool queued=runtime.authenticated_radio_message_callback(conflict,"room1","device-room1",42,
                1800001000,1000,0,9,owner);
            if (queued) { auto rejected=runtime.run_state_once(120,&authority);
                require(rejected && rejected->ack==gs::AckClass::Rejected,"conflicting retired input rejected"); }
        }
        auto due=runtime.activity_timers(1800001040,120,true,&authority);
        require(due.size()==1 && due[0].stable_key=="door-left-open:"+first,"first timer exact anchor");
        Bytes open_cursor_checkpoint;
        require(gs::hub::HubCheckpointCodec::encode(runtime,open_cursor_checkpoint),
                "selected open timer cursor encodes in the authenticated checkpoint");
        gs::hub::HubRuntime open_cursor_recovered(32,backend);
        open_cursor_recovered.bind_runtime_state(state);
        require(gs::hub::HubCheckpointCodec::restore(open_cursor_recovered,open_cursor_checkpoint) &&
                open_cursor_recovered.activity_state().next_open_timer_slot==1,
                "open timer round-robin cursor survives checkpoint reconstruction");
        auto resolved=admit(runtime,"room1",5,gs::EventKind::DoorClosed,1800001041);
        require(resolved.size()==1 && resolved[0].resolves_prior && resolved[0].stable_key=="door-left-open:"+first,
                "closing first leaves second independent");
        close_key=runtime.activity_state().door_episodes[0].anchor_event_id;
        if (retire) {
            snapshot.generation=2; snapshot.nodes[0].durable_admission_highwater=5;
            snapshot.nodes[1].pending_count=0; reference.bank=1; reference.generation=2; reference.digest.fill(0x53);
            require(outbox.publish_replay_fence(7,reference,5) && runtime.bind_replay_fence(snapshot,7,reference,outbox),
                    "updated selected Node retirement report");
            BodyCompactionStats stats;
            segments.fail_lifecycle_publication_after_write_once=true;
            require(runtime.compact_semantic_input_bodies(outbox,authority,stats)==ReclaimResult::RestartRequired &&
                    outbox.recover()==OutboxRecovery::Ready && stats.retired_records==2,
                    "postpublication interruption recovers selected semantic manifest");
            require(runtime.compact_semantic_input_bodies(outbox,authority,stats)==ReclaimResult::NoRecords,
                    "repeated compaction is idempotent");
        }
        due=runtime.activity_timers(1800001061,120,true,&authority);
        std::set<std::string> due_keys;
        for(const auto& signal:due) due_keys.insert(signal.stable_key);
        require(due.size()==2 && due_keys==std::set<std::string>{"door-left-open:"+second,
                "post-door-inactivity:"+close_key},"bounded independent timer and exact close anchor");
        const auto pending=runtime.pending_hub_rule_decisions(32);
        require(pending.size()==6 && pending[4].decision.stable_key==due[0].stable_key &&
                pending[5].decision.stable_key==due[1].stable_key &&
                std::set<std::string>{pending[4].source_event_key,pending[5].source_event_key}==
                    std::set<std::string>{second,close_key},
                "both future timer obligations bind exact selected source identities in selected order");
        Bytes timer_checkpoint;
        require(gs::hub::HubCheckpointCodec::encode(runtime,timer_checkpoint),
                "both timer cursors encode after independently due work");
        gs::hub::HubRuntime timer_checkpoint_recovered(32,backend);
        timer_checkpoint_recovered.bind_runtime_state(state);
        require(gs::hub::HubCheckpointCodec::restore(timer_checkpoint_recovered,timer_checkpoint) &&
                timer_checkpoint_recovered.activity_state().next_open_timer_slot==0 &&
                timer_checkpoint_recovered.activity_state().next_post_door_timer_slot==1,
                "independent open and post-door cursors survive checkpoint reconstruction");
        std::size_t extension_bytes=15;
        for(const auto& row:runtime.activity_state().door_episodes)
            extension_bytes+=96+row.source_id.size()+row.physical_device_id.size()+
                row.anchor_event_id.size()+row.opening_event_id.size()+row.last_event_id.size();
        std::cout<<"WP1_INDEPENDENT_DOOR_CHECKPOINT_EXTENSION bytes="<<extension_bytes<<"\n";
    }
    gs::ActivityRuleState bounded; bounded.independent_doors=true;
    for (unsigned n=0;n<gs::ActivityRuleState::maximum_door_sources;++n) {
        auto e=event(n+1); e.kind=gs::EventKind::DoorOpen; e.key.source_id="door"+std::to_string(n);
        require(gs::RulesCore::activity_admission_ready(bounded,e),"bounded door slot available");
        gs::RulesCore::apply_activity_event(bounded,rules,e,120);
    }
    auto overflow=event(99); overflow.kind=gs::EventKind::DoorOpen; overflow.key.source_id="overflow";
    require(!gs::RulesCore::activity_admission_ready(bounded,overflow) &&
            bounded.door_episodes.size()==gs::ActivityRuleState::maximum_door_sources,"no overwrite at door capacity");
    std::cout<<"WP1_INDEPENDENT_DOORS sources=2 obligations=6 maximum_sources="
             <<gs::ActivityRuleState::maximum_door_sources<<" row_bytes="<<sizeof(gs::DoorEpisode)<<"\n";
}

void lifecycle_capacity_test() {
    using gs::hub::storage::LifecycleCapacity;
    using gs::hub::storage::OutboxAdmission;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    for (const auto mib : {4U, 5U}) {
        CapacityFiles disk(mib * 1024ULL * 1024ULL);
        LifecycleCapacity budget;
        OutboxLimits limits;
        limits.segment_bytes = 128U * 1024U;
        limits.completion_escrow_enabled = true;
        limits.body_retirement_enabled = true; // Synthetic eligible-retirement oracle only.
        limits.protected_completion_bytes = 51200;
        // A larger stream is fresh-only and needs compatible signed readers.
        if (mib == 5) limits.filesystem_workspace_bytes = 768U * 1024U;
        DurableEventOutbox outbox(disk, crypto, key, limits);
        RuntimeStateStore state(disk, crypto, key);
        outbox.bind_lifecycle_capacity(budget);
        state.bind_lifecycle_capacity(budget);
        require(outbox.recover() == OutboxRecovery::Empty, "shared filesystem opens");
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "shared lifecycle restores");
        for (unsigned node = 0; node < 6; ++node)
            runtime.authorize_node("room" + std::to_string(node), 42, true);
        const gs::hub::CloudAuthorityBinding authority{
            "gs177-test-product", "hub-e072a1d38d34", 1};
        std::uint64_t accepted = 0, maximum_owner_nanoseconds = 0;
        std::uint64_t lock_wait_ns = 0, lock_hold_ns = 0;
        const auto started = std::chrono::steady_clock::now();
        // Exercise the real refusal boundary, with a finite characterization
        // ceiling above the commercial headroom requirement.
        constexpr std::uint64_t characterization_limit = 8192;
        for (std::uint64_t ordinal = 1; ordinal <= characterization_limit; ++ordinal) {
            auto e = event((ordinal + 5) / 6);
            const auto node = (ordinal - 1) % 6;
            e.key.source_id = "room" + std::to_string(node);
            e.key.physical_device_id = "device-room" + std::to_string(node);
            if (ordinal % 10 == 0) e.kind = gs::EventKind::DoorOpen;
            require(runtime.radio_callback(e), "six-node burst queued");
            const auto prior_identities = state.identities();
            const auto owner_started = std::chrono::steady_clock::now();
            // Measure an explicit outer shared-lock transaction for the host
            // fixture. The runtime's recursive acquisitions remain exercised.
            auto owner_lock = state.lock_lifecycle();
            const auto acquired = std::chrono::steady_clock::now();
            const auto result = runtime.run_state_once(600, &authority);
            const auto released = std::chrono::steady_clock::now();
            owner_lock.unlock();
            lock_wait_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(
                acquired - owner_started).count();
            lock_hold_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(
                released - acquired).count();
            maximum_owner_nanoseconds = std::max<std::uint64_t>(maximum_owner_nanoseconds,
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - owner_started).count());
            require(result.has_value(), "six-node burst processed");
            if (result->ack != gs::AckClass::Durable) {
                Bytes preview;
                const bool preview_ok = gs::hub::HubCheckpointCodec::encode_after_event(
                    runtime, e, 600, &authority, preview);
                std::cerr << "WP1_REFUSAL ordinal=" << ordinal
                          << " ack=" << int(result->ack)
                          << " checkpoint_preview_ok=" << preview_ok
                          << " checkpoint_bytes=" << state.checkpoint_bytes()
                          << " pending_decisions=" << runtime.pending_hub_rule_decisions(64).size()
                          << " identity=" << state.identity_bytes() << '\n';
                require(state.identities() == prior_identities &&
                        !state.has_prepared_identity() && outbox.record_count() == accepted &&
                        runtime.durable_admission_open(),
                        "shared pressure stranded an identity or acknowledged unsaved input");
                break;
            }
            ++accepted;
        }
        std::uint64_t total = 0, used = 0;
        require(disk.filesystem_usage(total, used), "shared capacity readable");
        require(budget.permits(total, used, 0, true),
                "accepted population consumed recovery or copy workspace");
        std::cout << "WP1_CAPACITY mib=" << mib << " accepted=" << accepted
                  << " body=" << outbox.committed_frame_bytes()
                  << " identity=" << state.identity_bytes()
                  << " used=" << used << " copy=" << budget.copy_bytes()
                  << " future_receipt=" << budget.receipt_workspace()
                  << " queries=" << disk.queries
                  << " query_ns=" << disk.query_nanoseconds
                  << " max_owner_ns=" << maximum_owner_nanoseconds
                  << " lock_wait_ns=" << lock_wait_ns
                  << " lock_hold_ns=" << lock_hold_ns
                  << " budget_ram=" << sizeof(LifecycleCapacity)
                  << " elapsed_us=" << std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - started).count() << '\n';
        require(accepted > 0, "shared accounting refused empty filesystem");
        if (mib == 5) require(accepted >= 3946, "fresh candidate missed HIGH headroom");
        require(accepted < characterization_limit, "characterization ended before refusal");
        auto protected_event = event(10000);
        protected_event.key.source_id = "room0";
        protected_event.key.physical_device_id = "device-room0";
        protected_event.kind = gs::EventKind::DoorOpen;
        require(runtime.radio_callback(protected_event), "protected event queued at pressure");
        const auto protected_result = runtime.run_state_once(600, &authority);
        require(protected_result && protected_result->ack == gs::AckClass::Durable &&
                state.identities() == accepted + 1,
                "ordinary refusal consumed protected event capacity");
        ++accepted;
        std::cout << "WP1_PROTECTED mib=" << mib
                  << " accepted_after_ordinary_refusal=1\n";
        // Budget derives entirely from authenticated selected/staged storage.
        LifecycleCapacity reboot_budget;
        DurableEventOutbox restored(disk, crypto, key, limits);
        RuntimeStateStore identities(disk, crypto, key);
        restored.bind_lifecycle_capacity(reboot_budget);
        identities.bind_lifecycle_capacity(reboot_budget);
        require(restored.recover() == OutboxRecovery::Ready &&
                identities.recover(restored.record_count()) &&
                restored.record_count() == accepted &&
                identities.identity_bytes() == state.identity_bytes() &&
                reboot_budget.copy_bytes() == budget.copy_bytes() &&
                reboot_budget.receipt_workspace() == budget.receipt_workspace(),
                "restart changed exact shared liabilities");
        // Receipt publication races with refused ordinary admission under one
        // capacity lock. No network work is performed while this lock is held.
        auto first = event(1);
        first.key.source_id = "room0"; first.key.physical_device_id = "device-room0";
        std::map<std::string, Bytes> ledger;
        const auto collect = [](void* context, std::uint64_t, const std::string& id,
                                const Bytes& payload) {
            return static_cast<std::map<std::string, Bytes>*>(context)->emplace(id, payload).second;
        };
        require(restored.for_each_pending(collect, &ledger) && ledger.size() == accepted,
                "accepted payload ledger incomplete before reclamation");
        std::thread completion([&] {
            require(restored.mark_backend_completed(first.key.str()), "concurrent receipt");
        });
        for (unsigned i = 0; i < 16; ++i) {
            auto lock = identities.lock_lifecycle();
            require(restored.backend_completed_count() <= 1, "duplicate receipt publication");
        }
        completion.join();
        require(restored.backend_completed_count() == 1 &&
                restored.mark_backend_completed(first.key.str()) &&
                restored.backend_completed_count() == 1,
                "concurrent exact completion duplicated obligation");
        gs::hub::storage::RetirementAuthorization proof;
        proof.checkpoint_boundary = accepted;
        proof.authenticated_report_generation = 1;
        proof.authenticated_report_digest[0] = 0x31;
        proof.post_sync_retention_satisfied = true;
        proof.context = &first.key;
        proof.authority_current = [](void* context) { return context != nullptr; };
        proof.node_retired = [](void* context, std::uint64_t, const std::string& id,
                                 const Bytes&) {
            return id == static_cast<gs::EventKey*>(context)->str();
        };
        // Interrupt before and after the selected root write on a copy of
        // the high-water filesystem. Either selected generation must preserve
        // every pending key and its exact payload on repeated restart.
        auto expected_pending = ledger;
        expected_pending.erase(first.key.str());
        for (const bool after_write : {false, true}) {
            CapacityFiles cut_disk = disk;
            LifecycleCapacity cut_budget;
            DurableEventOutbox cut(cut_disk, crypto, key, limits);
            RuntimeStateStore cut_state(cut_disk, crypto, key);
            cut.bind_lifecycle_capacity(cut_budget);
            cut_state.bind_lifecycle_capacity(cut_budget);
            require(cut.recover() == OutboxRecovery::Ready &&
                    cut_state.recover(cut.record_count()), "copy cut source recovers");
            cut_disk.fail_lifecycle_publication_once = !after_write;
            cut_disk.fail_lifecycle_publication_after_write_once = after_write;
            gs::hub::storage::BodyCompactionStats cut_stats;
            require(cut.compact_event_bodies(proof, cut_stats) ==
                        gs::hub::storage::ReclaimResult::RestartRequired,
                    "copy publication interruption did not close mutation");
            for (unsigned boot = 0; boot < 2; ++boot) {
                require(cut.recover() == OutboxRecovery::Ready,
                        "copy publication cut failed repeated recovery");
                std::map<std::string, Bytes> cut_pending;
                require(cut.for_each_pending(collect, &cut_pending) &&
                        cut_pending == expected_pending,
                        "copy publication cut changed exact pending obligations");
            }
        }
        gs::hub::storage::BodyCompactionStats stats;
        auto invalid_proof = proof;
        invalid_proof.authority_current = nullptr;
        require(restored.compact_event_bodies(invalid_proof, stats) ==
                    gs::hub::storage::ReclaimResult::InvalidAuthorization,
                "missing authority was accepted");
        invalid_proof.authority_current = [](void*) { return false; };
        require(restored.compact_event_bodies(invalid_proof, stats) ==
                    gs::hub::storage::ReclaimResult::InvalidAuthorization,
                "stale authority was accepted");
        const auto reclaim = restored.compact_event_bodies(proof, stats);
        std::cout << "WP1_RECLAIM_RESULT value=" << int(reclaim) << '\n';
        require(reclaim == gs::hub::storage::ReclaimResult::Reclaimed,
                "eligible compaction returned an unexpected ReclaimResult");
        require(stats.retired_records == 1, "compaction retired count differs");
        require(stats.retained_records == accepted - 1, "compaction retained count differs");
        require(restored.recover() == OutboxRecovery::Ready,
                "copy cutover failed recovery");
        std::uint64_t pending = 0;
        const auto count_pending = [](void* context, std::uint64_t,
                                      const std::string&, const Bytes&) {
            ++*static_cast<std::uint64_t*>(context); return true;
        };
        require(restored.for_each_pending(count_pending, &pending) && pending == accepted - 1,
                "copy cutover lost pending population");
        ledger.erase(first.key.str());
        std::map<std::string, Bytes> recovered_ledger;
        require(restored.for_each_pending(collect, &recovered_ledger) &&
                recovered_ledger == ledger,
                "compaction/recovery altered exact EventKey or payload ledger");
        std::cout << "WP1_RECLAIM mib=" << mib << " temporary="
                  << stats.temporary_required_bytes << " retained="
                  << stats.retained_records << '\n';
    }
}

void recovery_bank_test() {
    using namespace gs::hub::durable;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemoryBlobStore blobs;
    DurableStore store(blobs, crypto, key, 7);
    RetirementSnapshotRepository reports(blobs, crypto, key, 7);
    RetirementSnapshot snapshot;
    snapshot.storage_epoch = 7;
    snapshot.generation = 1;
    RetirementSnapshotReference first, second, third;
    require(reports.prepare_bank(snapshot, 0, first), "first report prepared");
    Checkpoint cp;
    cp.storage_epoch = 7; cp.generation = 1; cp.report_snapshot = first;
    require(store.checkpoint(cp), "first report selected");
    snapshot.generation = 2;
    require(reports.prepare_bank(snapshot, std::uint8_t(1U << first.bank), second),
            "second report prepared");
    cp.generation = 2; cp.report_snapshot = second;
    require(store.checkpoint(cp), "second report selected");
    RecoveryState before;
    require(store.recover(before), "selected/fallback root recovery");
    const auto pinned = before.recovery_report_bank_mask;
    snapshot.generation = 3;
    require(reports.prepare_bank(snapshot, pinned, third), "third report prepared");
    RetirementSnapshot fallback;
    require(reports.load(first, fallback),
            "GS148-ARCH-012 staging overwrote recovery-eligible fallback report");
    require(third.bank != first.bank && third.bank != second.bank,
            "candidate must use the unreferenced third bank");
    // Crash before checkpoint selection. Damaging the newer checkpoint exposes
    // the still-authenticated fallback selector and its exact original report.
    require(blobs.replace("cp1", Bytes{0}), "inject interrupted newest checkpoint");
    for (int boot = 0; boot < 2; ++boot) {
        DurableStore reboot(blobs, crypto, key, 7);
        RecoveryState recovered;
        require(reboot.recover(recovered) && recovered.checkpoint_generation == 1 &&
                recovered.checkpoint.report_snapshot->digest == first.digest &&
                reports.load(*recovered.checkpoint.report_snapshot, fallback),
                "fallback selected bank must retain exact generation/digest after reboot");
    }
    std::cout << "GS148-ARCH-012 PASS protected_selected_and_fallback=2\n";
}

void witness_epoch_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "witness fixture recovery");
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank = 0; reference.generation = 1; reference.digest.fill(0x41);
    require(outbox.publish_replay_fence(7, reference, 0), "initial witness publication");
    auto next = reference;
    next.bank = 1; next.generation = 2; next.digest.fill(0x42);
    require(!outbox.publish_replay_fence(8, next, 0) &&
            outbox.replay_fence_matches(7, reference),
            "GS148-ARCH-016 higher generation must not change witness epoch");
    DurableEventOutbox reboot(segments, crypto, key);
    require(reboot.recover() == OutboxRecovery::Empty &&
            reboot.replay_fence_matches(7, reference), "cross-epoch rejection preserves root");
    std::cout << "GS148-ARCH-016 PASS cross_epoch_higher_generation_refused\n";
}

void workspace_boundary_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "workspace recovery");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore state(files, crypto, key);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(), "workspace runtime recovery");
    auto e = event(1);
    runtime.authorize_node("room1", 42, true);
    require(runtime.radio_callback(e), "workspace queue");
    Bytes checkpoint;
    std::uint64_t workspace = 0;
    require(gs::hub::HubCheckpointCodec::encode_after_event(runtime, e, 100, nullptr, checkpoint) &&
            state.admission_workspace(e, 1, checkpoint.size(), workspace), "workspace sizing");
    // Combined filesystem ledger: runtime candidate + identity growth/head +
    // outbox body growth/head. One byte below the rounded requirement refuses
    // before prepare; the exact immediate boundary permits the same EventKey.
    const auto required = workspace + 8192U;
    segments.additional_usage = segments.partition_capacity_bytes() - required + 1U;
    const auto original = files.files;
    const auto writes = files.writes;
    const auto rejected = runtime.run_state_once(100);
    require(rejected && rejected->ack == gs::AckClass::Rejected && files.files == original &&
            files.writes == writes && state.identities() == 0 && outbox.record_count() == 0,
            "GS148-ARCH-030 whole immediate workspace refused before identity write");
    segments.additional_usage -= 1U;
    require(runtime.radio_callback(e), "workspace exact boundary queue");
    const auto accepted = runtime.run_state_once(100);
    require(accepted && accepted->ack == gs::AckClass::Durable && state.identities() == 1,
            "rounded immediate boundary permits same original identity");
    std::uint64_t ignored = 0;
    require(!state.admission_workspace(event(2), 2, 65537U, ignored) && state.healthy(),
            "GS148-ARCH-035 oversize checkpoint refused without persistent mutation");
    std::cout << "GS148-ARCH-030 PASS immediate_workspace=" << required << " boundary=one_byte\n";
}

void prepared_cut_tests() {
    unsigned cuts = 0;
    for (unsigned cut = 0; cut < 13; ++cut) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        MemorySegments segments(4U * 1024U * 1024U);
        StateFiles files;
        auto e = event(1);
        {
            DurableEventOutbox outbox(segments, crypto, key);
            require(outbox.recover() == OutboxRecovery::Empty, "cut initial outbox");
            OutboxJournalBackend backend(outbox);
            RuntimeStateStore state(files, crypto, key);
            gs::hub::HubRuntime runtime(32, backend);
            runtime.bind_runtime_state(state);
            runtime.authorize_node("room1", 42, true);
            require(runtime.restore_from_journal() && runtime.radio_callback(e), "cut initialization");
            const auto seed = runtime.run_state_once(100);
            require(seed && seed->ack == gs::AckClass::Durable, "cut authenticated prior publication");
            e = event(3);
            require(runtime.radio_callback(e), "cut interrupted next event queued");
            if (cut == 0) files.partial_append = true;
            if (cut == 1) files.fail_replace = "identity.head";
            if (cut == 2) files.persist_then_fail = "identity.head";
            if (cut >= 3 && cut <= 5) segments.append_fault = cut - 2U;
            if (cut == 6) segments.fail_sync_once = true;
            if (cut == 7) segments.fail_next_publication();
            if (cut == 8) files.fail_replace = "application.head";
            if (cut == 9) files.persist_then_fail = "application.head";
            if (cut == 10) segments.missing_read_once = true;
            if (cut == 11) segments.corrupt_read_once = true;
            if (cut == 12) files.fail_read = "identity.head";
            const auto result = runtime.run_state_once(100);
            require(result && result->ack == gs::AckClass::Rejected,
                    "GS148-ARCH-002/003/004/005/006 uncertain cut must withhold ACK");
            require(state.identities() <= 2 && outbox.record_count() <= 2,
                    "interrupted transaction owns at most one identity/body");
        }
        files.halted = false; files.fail_replace.clear(); files.persist_then_fail.clear();
        files.fail_read.clear();
        for (int boot = 0; boot < 2; ++boot) {
            DurableEventOutbox outbox(segments, crypto, key);
            const auto recovered = outbox.recover();
            if (recovered != OutboxRecovery::Empty && recovered != OutboxRecovery::Ready)
                std::cerr << "prepared cut=" << cut << " boot=" << boot
                          << " recovery=" << int(recovered) << '\n';
            require(recovered == OutboxRecovery::Empty || recovered == OutboxRecovery::Ready,
                    "cut reboot recovers authenticated complete/prefix boundary");
            OutboxJournalBackend backend(outbox);
            RuntimeStateStore state(files, crypto, key);
            gs::hub::HubRuntime runtime(32, backend);
            runtime.bind_runtime_state(state);
            runtime.authorize_node("room1", 42, true);
            require(runtime.restore_from_journal(), "cut runtime checkpoint+tail recovery");
            if (state.identities() == 2 && outbox.record_count() == 1) {
                require(runtime.radio_callback(event(2)), "different prepared key queue");
                const auto conflict = runtime.run_state_once(999);
                require(conflict && conflict->ack == gs::AckClass::Rejected &&
                        state.identities() == 2 && outbox.record_count() == 1,
                        "GS148-ARCH-010 prepared owner cannot be replaced by another EventKey");
            }
            require(runtime.radio_callback(e), "cut exact retry queue");
            Bytes before_retry;
            require(gs::hub::HubCheckpointCodec::encode(runtime, before_retry), "retry baseline reducer");
            const auto retry = runtime.run_state_once(999);
            require(retry && retry->ack == gs::AckClass::Durable && state.identities() == 2 &&
                    outbox.record_count() == 2, "cut retry completes exactly one logical identity");
            std::optional<std::uint16_t> original_minute;
            require(state.identity_context(e.key, 2, original_minute, &e) &&
                    original_minute == std::optional<std::uint16_t>(cut >= 2 ? 100 : 999),
                    "GS148-ARCH-009 exact retry preserves selected original local-minute context");
            if (boot == 1) {
                Bytes after_retry;
                require(!retry->state_changed && retry->rule_signals.empty() &&
                        gs::hub::HubCheckpointCodec::encode(runtime, after_retry) &&
                        before_retry == after_retry,
                        "GS148-ARCH-007 duplicate after reboot has no second logical effect");
            }
            auto altered = e; altered.kind = gs::EventKind::DoorOpen;
            require(runtime.radio_callback(altered), "conflicting immutable payload queue");
            const auto conflict = runtime.run_state_once(999);
            require(conflict && conflict->ack == gs::AckClass::Rejected && !conflict->state_changed,
                    "GS148-ARCH-008 changed payload under identical EventKey cannot ACK");
            if (boot == 1) {
                require(runtime.radio_callback(event(2)), "cut fresh event queue after two reboots");
                const auto fresh = runtime.run_state_once(101);
                require(fresh && fresh->ack == gs::AckClass::Durable && state.identities() == 3 &&
                        outbox.record_count() == 3 && outbox.retired_through() == 0,
                        "cut recovery preserves pending set and admits fresh event after two boots");
            }
        }
        ++cuts;
    }
    std::cout << "GS148-ARCH-002/003/004/005/006/007/008/009/010 PASS cuts=" << cuts
              << " reboot_per_cut=2\n";
}

void reducer_bound_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "reducer bound initial outbox");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore state(files, crypto, key);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    runtime.authorize_node("room1", 42, true);
    require(runtime.restore_from_journal(), "reducer bound checkpoint genesis");
    gs::RoutineConfig window;
    window.window_id = "morning"; window.start_at = 1; window.end_at = 5000;
    window.grace_end_at = 5100;
    runtime.start_window(window, gs::HomeMode::Home);
    bool refused = false;
    for (std::uint64_t seq = 1; seq <= 1024; ++seq) {
        auto e = event(seq); e.key.physical_device_id.assign(64, 'p');
        require(runtime.radio_callback(e), "bounded evidence queue");
        const auto before = files.files;
        const auto identities = state.identities();
        const auto records = outbox.record_count();
        const auto result = runtime.run_state_once(100);
        require(result.has_value(), "bounded evidence owner consumes event");
        if (result->ack == gs::AckClass::Rejected) {
            Bytes checkpoint;
            const auto encoded = gs::hub::HubCheckpointCodec::encode(runtime, checkpoint);
            require(!result->state_changed && files.files == before &&
                    identities == state.identities() && records == outbox.record_count() &&
                    encoded &&
                    checkpoint.size() <= 65536U && runtime.durable_admission_open(),
                    "GS148-ARCH-035 exact next reducer bound refuses before identity/body/live state");
            refused = true;
            std::cout << "GS148-ARCH-035 PASS accepted=" << records
                      << " checkpoint_bytes=" << checkpoint.size() << " next_refused=1\n";
            break;
        }
        require(result->ack == gs::AckClass::Durable, "bounded evidence accepted ACK");
    }
    require(refused, "reducer fixture must reach existing serialization bound");
    DurableEventOutbox reboot(segments, crypto, key);
    require(reboot.recover() == OutboxRecovery::Ready, "bounded reducer body recovery");
    OutboxJournalBackend rb(reboot);
    RuntimeStateStore rs(files, crypto, key);
    gs::hub::HubRuntime restored(32, rb);
    restored.bind_runtime_state(rs);
    require(restored.restore_from_journal() && restored.durable_admission_open(),
            "refused oversized reducer never installs an unreadable checkpoint");
}

void first_admission_recovery_gap_test() {
    // The existing v1 publication codec forbids ordinal zero. Missing first
    // head cannot distinguish an interrupted write from loss of ACK authority.
    // Keep this compatibility blocker observable; do not relax recovery.
    for (unsigned cut = 0; cut < 3; ++cut) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        MemorySegments segments(4U * 1024U * 1024U);
        StateFiles files;
        DurableEventOutbox outbox(segments, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty, "first admission gap fixture");
        OutboxJournalBackend backend(outbox);
        RuntimeStateStore state(files, crypto, key);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        runtime.authorize_node("room1", 42, true);
        require(runtime.restore_from_journal() && runtime.radio_callback(event(1)), "first admission queue");
        if (cut == 0) segments.append_fault = 3;
        if (cut == 1) segments.fail_sync_once = true;
        if (cut == 2) segments.fail_next_publication();
        const auto result = runtime.run_state_once(100);
        require(result && result->ack == gs::AckClass::Rejected && state.identities() == 1 &&
                outbox.record_count() == 0, "first ambiguous write has no premature ACK");
        for (int boot = 0; boot < 2; ++boot) {
            DurableEventOutbox reboot(segments, crypto, key);
            require(reboot.recover() == OutboxRecovery::IntegrityFailure && !reboot.healthy(),
                    "missing first publication authority must remain fail closed");
        }
    }
    std::cout << "GS148-ARCH-001/004/005 FIRST_ADMISSION_RECOVERY_BLOCKED cuts=3 fail_closed=PASS\n";
}

void root_publication_cut_tests() {
    using namespace gs::hub::durable;
    unsigned cuts = 0;
    for (const auto mode : {FaultMode::FailBeforeWrite, FaultMode::PartialWrite,
                           FaultMode::PersistThenFail, FaultMode::PowerLossAfterPersist}) {
        for (unsigned boundary = 0; boundary < 3; ++boundary) {
            gs::host::security::OpenSslCommissioningCrypto crypto;
            const auto key = storage_key();
            MemoryBlobStore blobs;
            DurableStore store(blobs, crypto, key, 7);
            RetirementSnapshotRepository reports(blobs, crypto, key, 7);
            RetirementSnapshot snapshot; snapshot.storage_epoch = 7;
            ReportSnapshotReference refs[3];
            Checkpoint cp; cp.storage_epoch = 7;
            for (unsigned i = 0; i < 2; ++i) {
                snapshot.generation = i + 1U;
                require(reports.prepare_bank(snapshot, i == 0 ? 0 : std::uint8_t(1U << refs[0].bank),
                                             refs[i]), "root cut seed bank");
                cp.generation = i + 1U; cp.report_snapshot = refs[i];
                require(store.checkpoint(cp), "root cut seed checkpoint");
            }
            RecoveryState before;
            require(store.recover(before), "root cut initial selectors");
            snapshot.generation = 3;
            blobs.inject_after(boundary, mode);
            if (reports.prepare_bank(snapshot, before.recovery_report_bank_mask, refs[2])) {
                cp.generation = 3; cp.report_snapshot = refs[2];
                (void)store.checkpoint(cp);
            }
            blobs.power_cycle();
            for (int boot = 0; boot < 2; ++boot) {
                DurableStore reboot(blobs, crypto, key, 7);
                RecoveryState recovered;
                RetirementSnapshot selected, prior;
                require(reboot.recover(recovered) &&
                        (recovered.checkpoint_generation == 2 || recovered.checkpoint_generation == 3) &&
                        recovered.checkpoint.report_snapshot &&
                        reports.load(*recovered.checkpoint.report_snapshot, selected) &&
                        selected.generation == recovered.checkpoint_generation &&
                        reports.load(refs[1], prior) && prior.generation == 2,
                        "GS148-ARCH-012/013 report/cp/selector cut retains exact authoritative roots");
            }
            ++cuts;
        }
    }
    std::cout << "GS148-ARCH-012/013 PASS publication_cuts=" << cuts << " reboot_per_cut=2\n";
}

void all_roots_and_conflict_test() {
    using namespace gs::hub::durable;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemoryBlobStore blobs;
    DurableStore store(blobs, crypto, key, 7);
    RetirementSnapshotRepository reports(blobs, crypto, key, 7);
    MemorySegments segments(4U * 1024U * 1024U);
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "all root witness recovery");
    RetirementSnapshot snapshot; snapshot.storage_epoch = 7;
    Checkpoint cp; cp.storage_epoch = 7;
    ReportSnapshotReference refs[3];
    for (unsigned i = 0; i < 3; ++i) {
        RecoveryState current;
        require(store.recover(current), "all root selector inventory");
        std::uint8_t mask = 0;
        require(outbox.retirement_report_bank_mask(current, mask), "all root combined inventory");
        snapshot.generation = i + 1U;
        require(reports.prepare_bank(snapshot, mask, refs[i]), "all root prepare free bank");
        cp.generation = i + 1U; cp.report_snapshot = refs[i];
        require(store.checkpoint(cp), "all root select checkpoint");
        if (i == 0) require(outbox.publish_replay_fence(7, refs[i], 0), "old witness seeded");
    }
    RecoveryState current;
    require(store.recover(current), "three pinned roots recovered");
    std::uint8_t mask = 0;
    require(outbox.retirement_report_bank_mask(current, mask) && mask == 7,
            "GS148-ARCH-018 two NVS roots plus independent witness pin all banks");
    const auto writes = blobs.write_count();
    snapshot.generation = 4;
    ReportSnapshotReference unused;
    require(!reports.prepare_bank(snapshot, mask, unused) && blobs.write_count() == writes,
            "all three pinned banks refuse publication without mutation");
    require(outbox.publish_replay_fence(7, refs[2], 0) &&
            outbox.retirement_report_bank_mask(current, mask) && mask != 7 &&
            reports.prepare_bank(snapshot, mask, unused),
            "NVS-ahead witness reconciliation releases only unreferenced bank for standard staging");
    auto stale = current; stale.checkpoint.report_snapshot = refs[1];
    require(!outbox.retirement_report_bank_mask(stale, mask),
            "GS148-ARCH-015 LittleFS-ahead stale NVS authority refuses mutation");
    auto conflicting = current; conflicting.checkpoint.report_snapshot->digest[0] ^= 1;
    require(!outbox.retirement_report_bank_mask(conflicting, mask),
            "GS148-ARCH-016 equal generation conflicting digest refuses mutation");
    // Existing codecs can represent two independently valid authorities with
    // equal generation. Recovery must reject their conflict deterministically.
    MemoryBlobStore conflict_blobs;
    for (std::uint8_t bank = 0; bank < 2; ++bank) {
        Checkpoint other; other.storage_epoch = 7; other.generation = 1;
        other.reducer_state = {bank};
        Bytes encoded, selector;
        require(Codec::encode_checkpoint(crypto, key, other, encoded) &&
                conflict_blobs.replace(bank == 0 ? "cp0" : "cp1", encoded) &&
                Codec::encode_selector(crypto, key, 1, bank, selector) &&
                conflict_blobs.replace(bank == 0 ? "sel0" : "sel1", selector),
                "install valid conflicting selector authorities");
    }
    for (int boot = 0; boot < 2; ++boot) {
        DurableStore reboot(conflict_blobs, crypto, key, 7);
        RecoveryState recovered;
        require(!reboot.recover(recovered), "equal-generation conflicting roots fail closed");
    }
    // Identical authority encrypted independently is not a conflict.
    for (std::uint8_t bank = 0; bank < 2; ++bank) {
        Checkpoint same; same.storage_epoch = 7; same.generation = 1;
        Bytes encoded;
        require(Codec::encode_checkpoint(crypto, key, same, encoded) &&
                conflict_blobs.replace(bank == 0 ? "cp0" : "cp1", encoded),
                "install independently encrypted identical checkpoint authorities");
    }
    DurableStore equivalent(conflict_blobs, crypto, key, 7);
    RecoveryState equivalent_state;
    require(equivalent.recover(equivalent_state) && equivalent_state.checkpoint_generation == 1,
            "different AEAD nonces do not create a checkpoint authority conflict");
    std::cout << "GS148-ARCH-014/015/016/018 PASS all_roots_pinned_conflict_closed\n";
}

void checkpoint_selection_crash_tests() {
    using namespace gs::hub::durable;
    for (const auto& boundary : {std::string("ret2"), std::string("cp0"), std::string("sel1")}) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        HaltedBlobStore blobs;
        DurableStore store(blobs, crypto, key, 7);
        RetirementSnapshotRepository reports(blobs, crypto, key, 7);
        RetirementSnapshot snapshot; snapshot.storage_epoch = 7;
        Checkpoint cp; cp.storage_epoch = 7;
        ReportSnapshotReference refs[3];
        for (unsigned i = 0; i < 2; ++i) {
            snapshot.generation = i + 1U;
            require(reports.prepare_bank(snapshot, i == 0 ? 0 : std::uint8_t(1U << refs[0].bank),
                                         refs[i]), "halted crash seed report");
            cp.generation = i + 1U; cp.report_snapshot = refs[i];
            cp.reducer_state = {static_cast<std::uint8_t>(i + 1U)};
            require(store.checkpoint(cp), "halted crash seed selected checkpoint");
        }
        RecoveryState before;
        require(store.recover(before), "halted crash prior-root inventory");
        blobs.halt_after = boundary;
        snapshot.generation = 3;
        bool ready = reports.prepare_bank(snapshot, before.recovery_report_bank_mask, refs[2]);
        if (ready) {
            cp.generation = 3; cp.report_snapshot = refs[2]; cp.reducer_state = {3};
            ready = store.checkpoint(cp);
        }
        require(blobs.halted && !ready, "crash stops readback/selector and cannot authorize report ACK");
        blobs.power_cycle();
        const auto expected = boundary == "sel1" ? 3U : 2U;
        for (int boot = 0; boot < 2; ++boot) {
            DurableStore reboot(blobs, crypto, key, 7);
            RecoveryState recovered;
            RetirementSnapshot selected;
            require(reboot.recover(recovered) && recovered.checkpoint_generation == expected &&
                    recovered.checkpoint.reducer_state == Bytes{static_cast<std::uint8_t>(expected)} &&
                    recovered.checkpoint.report_snapshot &&
                    reports.load(*recovered.checkpoint.report_snapshot, selected) &&
                    selected.generation == expected && selected.occupancy_mask == 0 &&
                    recovered.tail.empty(),
                    "GS148-ARCH-012/013 crash before/after selector chooses exact authority twice");
        }
    }
    std::cout << "GS148-ARCH-012/013 PASS halted_crashes=3 reboot_per_cut=2\n";
}
}

#include "hub_first_event_recovery_cases.inc"

int main(int argc, char** argv) {
    try {
        const std::string selected = argc == 2 ? argv[1] : "all";
        if (selected == "option-a-privacy") option_a_privacy_test();
        if (selected == "option-a") option_a_tests();
        if (selected == "all") option_a_tests();
        if (selected == "first-repro") first_event_recovery_reproduction(false);
        if (selected == "empty-repro") first_event_recovery_reproduction(true);
        if (selected == "all" || selected == "admission") {
            admission_refusal_test();
            receipt_admission_refusal_test();
            gs::host::security::OpenSslCommissioningCrypto escrow_crypto;
            receipt_escrow_admission_and_recovery(escrow_crypto);
        }
        if (selected == "capacity") {
            source_weighted_intent_envelope_test();
            intent_completion_copy_boundary_test();
            maximum_identity_context_size_test();
            rule_backlog_capacity_boundary_test();
            selected_rule_backlog_runtime_test();
            selected_multi_rule_alert_test();
            selected_intent_source_commit_gate_test();
            mixed_alert_outage_capacity_test();
            all_door_source_output_bound_test();
            hub_runtime_delayed_temporal_bound_test();
            hub_runtime_delayed_temporal_bound_test(64ULL*1024ULL*1024ULL,true);
            hub_runtime_delayed_temporal_bound_test(64ULL*1024ULL*1024ULL,true,true);
        host_semantic_local_completion_proof_test();
            all_door_alert_capacity_test();
            lifecycle_capacity_test();
        }
        if (selected == "temporal") {
            source_weighted_intent_envelope_test();
            maximum_identity_context_size_test();
            hub_runtime_delayed_temporal_bound_test();
            hub_runtime_delayed_temporal_bound_test(64ULL*1024ULL*1024ULL,true);
            hub_runtime_delayed_temporal_bound_test(64ULL*1024ULL*1024ULL,true,true);
        }
        if (selected == "mixed-temporal") {
            source_weighted_intent_envelope_test();
            hub_runtime_delayed_temporal_bound_test(
                64ULL*1024ULL*1024ULL,true,true,true);
        }
        if (selected == "semantic-capacity") {
            semantic_repeated_outage_transition_test();
            // First measure the complete source-weighted candidate population
            // with ample host space. The smaller budgets keep the unchanged
            // source-derived protected-obligation envelope and report their
            // actual selection/admission boundary.
            hub_runtime_delayed_temporal_bound_test(
                64ULL*1024ULL*1024ULL,true,false,true,true);
            for(const auto capacity : {4ULL*1024ULL*1024ULL,5ULL*1024ULL*1024ULL,
                    7ULL*1024ULL*1024ULL,7625ULL*1024ULL*1024ULL/1000ULL})
                hub_runtime_delayed_temporal_bound_test(capacity,false,false,true,true);
        }
        if (selected == "weighted-bound") source_weighted_intent_envelope_test();
        if (selected == "semantic") host_semantic_local_completion_proof_test();
        if (selected == "door-episode") { door_episode_intent_correlation_test();
            bounded_door_source_lifecycle_test(); door_source_owner_reuse_runtime_test();
            independent_door_candidate_test(); }
        if (selected == "semantic-retirement") { independent_door_candidate_test(true); host_semantic_local_completion_proof_test(true); }
        if (selected == "semantic-outages") semantic_repeated_outage_transition_test();
        if (selected == "semantic-result-context") semantic_result_context_churn_test();
        if (selected == "semantic-identity-churn") semantic_identity_session_churn_test();
        if (selected == "semantic-full-outages") semantic_full_repeated_outages_test();
#ifdef GS148_REAL_LITTLEFS
        if (selected == "semantic-littlefs") semantic_littlefs_outages_test();
        if (selected == "semantic-littlefs-full")
            semantic_littlefs_full_outages_test(7U*1024U*1024U,"littlefs-full-7m");
        if (selected == "semantic-littlefs-full-4m")
            semantic_littlefs_full_outages_test(4U*1024U*1024U,"littlefs-full-4m");
#endif
        if (selected == "semantic-duration") {
            for (const auto capacity : {4ULL*1024ULL*1024ULL, 6500ULL*1024ULL*1024ULL/1000ULL,
                    7ULL*1024ULL*1024ULL, 7625ULL*1024ULL*1024ULL/1000ULL})
                hub_runtime_delayed_temporal_bound_test(capacity,false,false,true,true,true);
        }
        if (selected == "semantic-capacity-4m")
            hub_runtime_delayed_temporal_bound_test(4ULL*1024ULL*1024ULL,false,false,true,true);
        if (selected == "all-door") {
            intent_completion_copy_boundary_test();
            all_door_source_output_bound_test();
            hub_runtime_delayed_temporal_bound_test();
            host_semantic_local_completion_proof_test();
            all_door_alert_capacity_test();
        }
        if (selected == "stream") {
            intent_completion_copy_boundary_test();
            selected_rule_backlog_runtime_test();
            selected_multi_rule_alert_test();
            selected_intent_source_commit_gate_test();
        }
        if (selected == "all" || selected == "roots") recovery_bank_test();
        if (selected == "all" || selected == "epoch") witness_epoch_test();
        if (selected == "all") {
            workspace_boundary_test(); prepared_cut_tests(); root_publication_cut_tests();
            all_roots_and_conflict_test(); checkpoint_selection_crash_tests();
            first_admission_recovery_gap_test(); reducer_bound_test();
        }
        if (selected != "stream" && selected != "capacity" && selected != "all-door" && selected != "semantic" && selected != "option-a-privacy" && selected != "option-a" && selected != "first-repro" && selected != "empty-repro" && selected != "all" && selected != "admission" && selected != "roots" &&
            selected != "epoch" && selected != "temporal" &&
            selected != "mixed-temporal" &&
            selected != "semantic-outages" &&
            selected != "semantic-result-context" &&
            selected != "semantic-identity-churn" &&
            selected != "semantic-full-outages" &&
#ifdef GS148_REAL_LITTLEFS
            selected != "semantic-littlefs" &&
            selected != "semantic-littlefs-full" &&
            selected != "semantic-littlefs-full-4m" &&
#endif
            selected != "semantic-duration" &&
            selected != "semantic-capacity-4m" &&
            selected != "semantic-capacity" &&
            selected != "weighted-bound" && selected != "door-episode" && selected != "semantic-retirement")
            throw std::runtime_error("unknown correctness case");
        std::cout << "PASS: GS148 bounded admission and recovery correctness\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "GS148 correctness FAIL: " << e.what() << '\n';
        return 1;
    }
}
