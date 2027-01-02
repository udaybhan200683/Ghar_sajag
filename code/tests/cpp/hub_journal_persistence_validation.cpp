#include "firmware/hub/storage/journal.hpp"
#include "firmware/hub/runtime/hub_runtime.hpp"
#include "firmware/common/transport/data_plane_codec.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using gs::security::Bytes;
using gs::hub::CommitResult;
using gs::hub::HubJournal;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct MemorySlots final : gs::hub::JournalSlotStore {
    std::array<Bytes, 128> data{};
    bool fail_read{false};
    bool fail_write{false};
    bool ambiguous_commit{false};
    bool read(std::size_t slot, Bytes& blob, bool& found) override {
        if (fail_read || slot >= data.size()) return false;
        blob = data[slot];
        found = !blob.empty();
        return true;
    }
    bool write(std::size_t slot, const Bytes& blob) override {
        if (fail_write || slot >= data.size()) return false;
        data[slot] = blob;
        return !ambiguous_commit;
    }
};

gs::DomainEvent event(std::uint64_t sequence, const char* physical = "device-A");

void require_wire_ack(gs::hub::ProcessResult const& result, gs::AckClass expected) {
    const auto encoded = gs::transport::encode_node_ack(
        gs::make_node_ack(result.key,result.ack,0,"journal_result"));
    require(static_cast<bool>(encoded),"runtime ACK encoding");
    const auto decoded = gs::transport::decode_node_ack(
        encoded.frame.bytes.data(),encoded.frame.size);
    require(static_cast<bool>(decoded) && decoded.value->ack_type==expected,
            "serialized ACK class did not match journal result");
}

void runtime_ack_mapping(gs::host::security::OpenSslCommissioningCrypto& crypto,
                         const gs::security::Key32& key) {
    {
        MemorySlots slots;
        gs::hub::HubRuntime runtime(4,128);
        require(runtime.journal().attach_persistence(crypto,slots,key),
                "full mapping persistence setup");
        runtime.authorize_node("bathroom",17,false);
        require(runtime.radio_callback(event(1)),"full mapping first ingress");
        const auto stored=runtime.run_state_once();
        require(stored && stored->ack==gs::AckClass::Durable &&
                runtime.journal().size()==1,"stored event did not commit before ACK");
        require_wire_ack(*stored,gs::AckClass::Durable);
        require(runtime.radio_callback(event(1)),"duplicate mapping ingress");
        const auto duplicate=runtime.run_state_once();
        require(duplicate && duplicate->ack==gs::AckClass::Durable &&
                !duplicate->state_changed && runtime.journal().size()==1,
                "duplicate did not retain durable idempotent outcome");
        require_wire_ack(*duplicate,gs::AckClass::Durable);
        for (std::uint64_t sequence=2;sequence<=128;++sequence) {
            require(runtime.radio_callback(event(sequence)),"full mapping capacity ingress");
            const auto capacity_result=runtime.run_state_once();
            require(capacity_result && capacity_result->ack==gs::AckClass::Durable,
                    "legacy journal capacity prefix failed to commit");
        }
        require(runtime.journal().size()==128,"legacy journal did not reach full capacity");
        require(runtime.radio_callback(event(129)),"full mapping overflow ingress");
        const auto full=runtime.run_state_once();
        require(full && full->ack==gs::AckClass::Rejected &&
                runtime.journal().size()==128,"Full outcome changed committed journal state");
        require_wire_ack(*full,gs::AckClass::Rejected);
    }
    {
        MemorySlots slots;
        gs::hub::HubRuntime runtime(4,128);
        require(runtime.journal().attach_persistence(crypto,slots,key),
                "StorageFault mapping persistence setup");
        runtime.authorize_node("bathroom",17,false);
        slots.fail_write=true;
        require(runtime.radio_callback(event(3)),"StorageFault mapping ingress");
        const auto fault=runtime.run_state_once();
        require(fault && fault->ack==gs::AckClass::Rejected &&
                runtime.journal().size()==0,"StorageFault outcome changed committed journal state");
        require_wire_ack(*fault,gs::AckClass::Rejected);
    }
}

void versioned_visit_rule_path() {
    gs::hub::HubRuntime runtime(8, 128);
    auto configured = gs::ActivityRuleConfig{};
    configured.night_visit_merge_seconds = 300;
    runtime.configure_activity_rules(configured);
    runtime.authorize_node("policy-node", 77, false);
    const gs::ActivityPolicyBinding delivered_policy{12, 60};
    constexpr gs::EpochSeconds base = 1700000000;
    for (std::uint64_t sequence = 1; sequence <= 3; ++sequence) {
        auto motion = event(sequence, "policy-device");
        motion.key.source_id = "policy-node";
        motion.key.session_id = 77;
        motion.location = "bathroom";
        motion.occurred_at = base + static_cast<gs::EpochSeconds>(sequence - 1) * 120;
        motion.received_at = motion.occurred_at;
        motion.activity_episode = gs::ActivityEpisodeBinding{
            motion.key.session_id, motion.key.sequence, delivered_policy};
        require(runtime.radio_callback(motion), "versioned 60-second Motion ingress");
        const auto processed = runtime.run_state_once(23 * 60);
        require(processed && processed->ack == gs::AckClass::Durable,
                "versioned Motion was not durably admitted by HubRuntime");
    }
    require(runtime.activity_state().night_bathroom_visits == 3,
            "HubRuntime applied its mutable 300-second setting instead of the authenticated event policy");
}

void immutable_old_visit_policy_replay() {
    gs::hub::HubRuntime runtime(8, 16);
    auto configured = gs::ActivityRuleConfig{};
    configured.night_visit_merge_seconds = 300;
    runtime.configure_activity_rules(configured);
    runtime.authorize_node("policy-node", 78, false);
    const gs::ActivityPolicyBinding old_policy{12, 60};
    constexpr gs::EpochSeconds base = 1700001000;
    const auto make_motion = [&](std::uint64_t sequence, gs::EpochSeconds offset) {
        auto motion = event(sequence, "policy-device");
        motion.key.source_id = "policy-node";
        motion.key.session_id = 78;
        motion.location = "bathroom";
        motion.occurred_at = base + offset;
        motion.received_at = motion.occurred_at;
        motion.activity_episode = gs::ActivityEpisodeBinding{
            78, sequence, old_policy};
        return motion;
    };
    require(runtime.radio_callback(make_motion(1, 0)),
            "old-policy first visit ingress failed");
    const auto first = runtime.run_state_once(23 * 60);
    require(first && first->ack == gs::AckClass::Durable,
            "old-policy first visit failed to commit");
    auto old_summary = event(2, "policy-device");
    old_summary.key.source_id = "policy-node";
    old_summary.key.session_id = 78;
    old_summary.kind = gs::EventKind::MotionSummary;
    old_summary.location = "bathroom";
    old_summary.occurred_at = base + 240;
    old_summary.received_at = old_summary.occurred_at;
    old_summary.motion_aggregate = gs::DomainEvent::MotionAggregate{2, 120000, 240000};
    old_summary.activity_episode = gs::ActivityEpisodeBinding{78, 1, old_policy};
    require(runtime.radio_callback(old_summary), "old-policy summary ingress failed");
    const auto summary = runtime.run_state_once(23 * 60);
    require(summary && summary->ack == gs::AckClass::Durable &&
            runtime.activity_state().night_bathroom_visits == 1,
            "old-policy summary created a second night visit or lost its durable policy");
}

void restarted_summary_wire_to_hub_durable_journal(
        gs::host::security::OpenSslCommissioningCrypto& crypto,
        const gs::security::Key32& key) {
    MemorySlots slots;
    gs::hub::HubRuntime runtime(8, 128);
    require(runtime.journal().attach_persistence(crypto, slots, key),
            "restart-summary Hub journal persistence setup failed");
    runtime.authorize_node("policy-node", 96, false);

    gs::DomainEvent summary;
    summary.key = {"policy-node", 96, 1, "policy-device"};
    summary.kind = gs::EventKind::MotionSummary;
    summary.location = "bathroom";
    summary.occurred_at = 0;
    summary.monotonic_ms = 0;
    summary.sensor_type = gs::SensorType::Pir;
    summary.motion_aggregate = gs::DomainEvent::MotionAggregate{2, 120000, 240000};
    summary.activity_episode = gs::ActivityEpisodeBinding{
        95, 7, gs::ActivityPolicyBinding{12, 60}};
    const auto encoded = gs::transport::encode_node_message(
        gs::node_message_from_event(summary));
    require(static_cast<bool>(encoded),
            "restarted summary candidate Node wire encoding failed");
    const auto decoded = gs::transport::decode_node_message(
        encoded.frame.bytes.data(), encoded.frame.size);
    require(static_cast<bool>(decoded) && decoded.value->schema == 4,
            "restarted summary candidate Node wire decoding failed");
    require(runtime.authenticated_radio_message_callback(
                *decoded.value, "policy-node", "policy-device", 96,
                1700000100, 1, 0, 0, {}),
            "authenticated restarted summary did not reach the Hub runtime from the wire");
    const auto committed = runtime.run_state_once();
    if (!committed || committed->ack != gs::AckClass::Durable ||
        runtime.journal().size() != 1) {
        const auto ack = committed ? static_cast<unsigned>(committed->ack) : 255U;
        const auto refusal = committed
            ? static_cast<unsigned>(committed->refusal_stage) : 255U;
        throw std::runtime_error("Hub did not durably admit restarted summary before ACK; ack=" +
            std::to_string(ack) + " refusal=" + std::to_string(refusal) +
            " journal_size=" + std::to_string(runtime.journal().size()));
    }

    gs::hub::HubJournal rebooted(128);
    require(rebooted.attach_persistence(crypto, slots, key) && rebooted.size() == 1,
            "Hub journal did not recover the wire-admitted restarted summary");
    const auto records = rebooted.records();
    require(records.size() == 1 && records.front().key.str() == summary.key.str() &&
            records.front().activity_episode &&
            records.front().activity_episode->source_generation == 95 &&
            records.front().activity_episode->first_motion_sequence == 7 &&
            records.front().activity_episode->policy &&
            records.front().activity_episode->policy->version == 12 &&
            records.front().activity_episode->policy->night_visit_merge_seconds == 60 &&
            records.front().motion_aggregate &&
            records.front().motion_aggregate->additional_count == 2 &&
            records.front().motion_aggregate->first_ms == 120000 &&
            records.front().motion_aggregate->last_ms == 240000 &&
            records.front().occurred_at == 0,
            "wire admission or Hub restart changed the historical summary binding");
}

gs::DomainEvent event(std::uint64_t sequence, const char* physical) {
    gs::DomainEvent result;
    result.key = {"bathroom", 17, sequence, physical};
    result.kind = gs::EventKind::Motion;
    result.location = "Bathroom";
    result.occurred_at = 42;
    result.received_at = 43;
    result.sensor_type = gs::SensorType::Pir;
    return result;
}
}  // namespace

int main() {
    try {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        gs::security::Key32 key{};
        require(crypto.random_bytes(key.data(), key.size()), "test key generation");
        runtime_ack_mapping(crypto,key);
        versioned_visit_rule_path();
        immutable_old_visit_policy_replay();
        restarted_summary_wire_to_hub_durable_journal(crypto, key);
        MemorySlots slots;
        {
            HubJournal journal(128);
            require(journal.attach_persistence(crypto, slots, key), "empty journal load");
            require(journal.commit(event(1)) == CommitResult::Stored, "first commit");
            require(!slots.data[0].empty(), "sealed slot written");
            require(journal.commit(event(1)) == CommitResult::Duplicate, "exact dedupe");
            require(journal.commit(event(1, "device-B")) == CommitResult::Stored,
                    "replacement identity isolated");
            for (std::uint64_t sequence = 2; sequence <= 127; ++sequence)
                require(journal.commit(event(sequence)) == CommitResult::Stored,
                        "capacity minus one or capacity commit");
            require(journal.size() == 128, "capacity exactly 128");
            require(journal.commit(event(128)) == CommitResult::Full,
                    "capacity plus one rejected");
        }
        {
            HubJournal rebooted(128);
            require(rebooted.attach_persistence(crypto, slots, key), "restart load");
            require(rebooted.size() == 128 && rebooted.contains(event(1).key) &&
                    rebooted.contains(event(1, "device-B").key), "restart dedupe");
            require(rebooted.commit(event(1)) == CommitResult::Duplicate,
                    "lost ACK retry after restart");
            require(rebooted.commit(event(128)) == CommitResult::Full,
                    "full state persists");
        }
        MemorySlots bad = slots;
        bad.data[0][18] ^= 0x01;
        HubJournal corrupt(128);
        require(!corrupt.attach_persistence(crypto, bad, key) && corrupt.storage_fault(),
                "tampered record fails closed");
        require(corrupt.commit(event(200)) == CommitResult::StorageFault,
                "no ACK after corrupt load");
        gs::security::Key32 wrong = key;
        wrong[0] ^= 1;
        HubJournal wrong_key(128);
        require(!wrong_key.attach_persistence(crypto, slots, wrong),
                "wrong installation key fails closed");
        MemorySlots interrupted;
        interrupted.ambiguous_commit = true;
        HubJournal before_restart(128);
        require(before_restart.attach_persistence(crypto, interrupted, key),
                "interrupted setup");
        require(before_restart.commit(event(1)) == CommitResult::StorageFault &&
                before_restart.storage_fault(), "ambiguous commit is not ACKed");
        interrupted.ambiguous_commit = false;
        HubJournal after_restart(128);
        require(after_restart.attach_persistence(crypto, interrupted, key) &&
                after_restart.commit(event(1)) == CommitResult::Duplicate,
                "committed event recovered after ambiguous return");
        MemorySlots reducer_slots;
        {
            gs::hub::HubRuntime before_crash(4, 128);
            require(before_crash.journal().attach_persistence(crypto, reducer_slots, key),
                    "reducer crash setup");
            require(before_crash.journal().commit(event(77)) == CommitResult::Stored &&
                    !before_crash.routine_state().activity_seen,
                    "crash window did not leave committed event unapplied");
        }
        gs::hub::HubRuntime recovered(4, 128);
        recovered.authorize_node("bathroom", 17, true);
        gs::RoutineConfig window;
        window.window_id = "morning";
        window.end_at = 100;
        window.grace_end_at = 120;
        recovered.start_window(window, gs::HomeMode::Home);
        require(recovered.journal().attach_persistence(crypto, reducer_slots, key) &&
                recovered.restore_from_journal() &&
                recovered.routine_state().activity_seen &&
                recovered.routine_state().evidence_ids.size() == 1 &&
                recovered.activity_state().last_activity_event_id == event(77).key.str(),
                "committed event did not rebuild reducer state after restart");
        require(!recovered.restore_from_journal(), "journal state replayed twice");
        require(recovered.radio_callback(event(77)), "duplicate restart input rejected");
        const auto duplicate = recovered.run_state_once();
        require(duplicate && duplicate->ack == gs::AckClass::Durable &&
                !duplicate->state_changed &&
                recovered.routine_state().evidence_ids.size() == 1,
                "post-restart duplicate reapplied reducer");
        require(recovered.radio_callback(event(78)), "new event after restart rejected");
        const auto fresh = recovered.run_state_once();
        require(fresh && fresh->state_changed &&
                recovered.routine_state().evidence_ids.size() == 2,
                "new event after replay did not update reducer");
        MemorySlots summary_slots;
        auto compacted = event(300);
        compacted.kind = gs::EventKind::MotionSummary;
        compacted.motion_aggregate = gs::DomainEvent::MotionAggregate{12, 100, 900};
        {
            HubJournal summary_journal(128);
            require(summary_journal.attach_persistence(crypto, summary_slots, key) &&
                    summary_journal.commit(compacted) == CommitResult::Stored,
                    "typed summary did not commit durably");
        }
        HubJournal restored_summary(128);
        require(restored_summary.attach_persistence(crypto, summary_slots, key) &&
                restored_summary.contains(compacted.key) &&
                restored_summary.records().size() == 1 &&
                restored_summary.records().front().motion_aggregate &&
                restored_summary.records().front().motion_aggregate->additional_count == 12 &&
                restored_summary.commit(compacted) == CommitResult::Duplicate,
                "typed summary lost payload or dedupe after Hub restart");
        MemorySlots binding_slots;
        auto bound_summary = event(302);
        bound_summary.kind = gs::EventKind::MotionSummary;
        bound_summary.motion_aggregate = gs::DomainEvent::MotionAggregate{2, 120000, 240000};
        // The summary is admitted after a Node reboot. Its EventKey belongs to
        // the current session while its source generation remains the earlier
        // monotonic epoch that produced the preserved aggregate endpoints.
        bound_summary.activity_episode = gs::ActivityEpisodeBinding{
            bound_summary.key.session_id - 1, 7, gs::ActivityPolicyBinding{12, 60}};
        {
            HubJournal binding_journal(128);
            require(binding_journal.attach_persistence(crypto, binding_slots, key) &&
                    binding_journal.commit(bound_summary) == CommitResult::Stored,
                    "version-bound activity summary did not commit");
        }
        HubJournal recovered_binding(128);
        require(recovered_binding.attach_persistence(crypto, binding_slots, key) &&
                recovered_binding.records().size() == 1 &&
                recovered_binding.records().front().activity_episode &&
                recovered_binding.records().front().activity_episode->source_generation ==
                    bound_summary.key.session_id - 1 &&
                recovered_binding.records().front().activity_episode->first_motion_sequence == 7 &&
                recovered_binding.records().front().activity_episode->policy &&
                recovered_binding.records().front().activity_episode->policy->version == 12 &&
                recovered_binding.records().front().activity_episode->policy->
                    night_visit_merge_seconds == 60 &&
                recovered_binding.commit(bound_summary) == CommitResult::Duplicate,
                "Hub recovery/replay lost or changed the immutable activity binding");
        auto conflicting_policy = bound_summary;
        conflicting_policy.activity_episode->policy->night_visit_merge_seconds = 300;
        require(!recovered_binding.matches_event(conflicting_policy),
                "Hub exact-content check accepted different policy under an existing EventKey");
        MemorySlots maximum_slots;
        auto maximum_event = event(301, std::string(64, 'd').c_str());
        maximum_event.key.source_id = std::string(24, 'n');
        maximum_event.location = std::string(64, 'r');
        maximum_event.kind = gs::EventKind::MotionSummary;
        maximum_event.motion_aggregate = gs::DomainEvent::MotionAggregate{0xffffffffU, 1, 2};
        maximum_event.uncertainty_s = 0xffffffffU;
        maximum_event.battery_mv = 0xffffU;
        maximum_event.rssi_dbm = static_cast<std::int16_t>(0x7fff);
        {
            HubJournal maximum_journal(128);
            require(maximum_journal.attach_persistence(crypto, maximum_slots, key) &&
                    maximum_journal.commit(maximum_event) == CommitResult::Stored,
                    "maximum bounded event did not commit");
            // Current codec: 228-byte maximum plaintext under field bounds,
            // plus 12-byte nonce and 16-byte GCM tag = 256-byte NVS blob.
            require(maximum_slots.data[0].size() == 256,
                    "maximum event serialization size changed");
        }
        MemorySlots maximum_bound_slots;
        maximum_event.activity_episode = gs::ActivityEpisodeBinding{
            maximum_event.key.session_id, 7, gs::ActivityPolicyBinding{99, 86400}};
        Bytes maximum_bound_payload;
        require(HubJournal::encode_event_payload(maximum_event, maximum_bound_payload) &&
                maximum_bound_payload.size() <= 256,
                "maximum version-bound event exceeded the existing durable payload ceiling");
        {
            HubJournal maximum_bound_journal(128);
            require(maximum_bound_journal.attach_persistence(
                        crypto, maximum_bound_slots, key) &&
                    maximum_bound_journal.commit(maximum_event) == CommitResult::Stored &&
                    maximum_bound_slots.data[0].size() <= 12 + 256 + 16,
                    "maximum version-bound event exceeded the existing encrypted NVS slot bound");
        }
        std::cout << "P2-PERSIST-HUB-JOURNAL HOST PASS capacity=128 full=129 "
                     "replacement/dedupe/restart/tamper/write-fault/reducer-replay\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "P2-PERSIST-HUB-JOURNAL HOST FAIL " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
