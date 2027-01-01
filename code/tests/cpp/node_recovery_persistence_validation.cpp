#include "firmware/node/storage/activity_checkpoint_schedule.hpp"
#include "firmware/node/storage/node_recovery_persistence.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include "firmware/node/target/esp32c3/gs117_fixture_commissioning.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using gs::EventKind;
using gs::node::NodeRecoveryLoadStatus;
using gs::node::NodeRecoveryRepository;
using gs::node::NodeRuntime;
using gs::security::Bytes;
using gs::security::Key32;
using gs::host::security::OpenSslCommissioningCrypto;

namespace {
void require(bool okay, const char* message) {
    if (!okay) throw std::runtime_error(message);
}

class MemoryBlob final : public gs::security::SecurityBlobStore {
public:
    bool read(Bytes& out, bool& found) override {
        ++read_calls;
        if (read_error || fail_one_read) { fail_one_read = false; return false; }
        found = present;
        out = bytes;
        return true;
    }
    bool write(const Bytes& blob) override {
        ++write_calls;
        write_bytes += blob.size();
        if (persist_then_fail) {
            persist_then_fail = false;
            bytes = blob;
            present = true;
            if (lose_readback) { fail_one_read = true; lose_readback = false; }
            return false;
        }
        if (fail_next_write) {
            fail_next_write = false;
            return false;
        }
        bytes = blob;
        present = true;
        return true;
    }
    std::size_t read_calls{0};
    std::size_t write_calls{0};
    std::size_t write_bytes{0};
    Bytes bytes;
    bool present{false};
    bool read_error{false};
    bool lose_readback{false};
    bool fail_one_read{false};
    bool fail_next_write{false};
    bool persist_then_fail{false};
};

void push_u64(Bytes& out, std::uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void push_u32(Bytes& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void push_string(Bytes& out, const std::string& value) {
    out.push_back(static_cast<std::uint8_t>(value.size()));out.insert(out.end(),value.begin(),value.end());
}
void install_v2_heartbeat(OpenSslCommissioningCrypto& crypto,const Key32& key,MemoryBlob& store) {
    Bytes plain;push_string(plain,"bathroom");push_u64(plain,7);plain.push_back(0);plain.push_back(1);
    push_string(plain,"room");push_u64(plain,7);push_u64(plain,11);
    plain.push_back(static_cast<std::uint8_t>(EventKind::Heartbeat));push_u64(plain,100);push_u64(plain,200);push_u64(plain,200);
    push_u32(plain,0);plain.insert(plain.end(),10,0);
    Bytes blob{'G','S','N','R',2};push_u64(blob,1);gs::security::Nonce12 nonce{};require(crypto.random_bytes(nonce.data(),nonce.size()),"legacy fixture nonce");blob.insert(blob.end(),nonce.begin(),nonce.end());blob.push_back(static_cast<std::uint8_t>(plain.size()>>8));blob.push_back(static_cast<std::uint8_t>(plain.size()));
    Bytes aad=blob;push_string(aad,"home-a");push_string(aad,"hub-a");push_string(aad,"bathroom");Bytes cipher;gs::security::GcmTag tag{};
    require(crypto.seal_aes256_gcm(key,nonce,aad,plain,cipher,tag),"legacy v2 fixture encryption");blob.insert(blob.end(),cipher.begin(),cipher.end());blob.insert(blob.end(),tag.begin(),tag.end());store.bytes=std::move(blob);store.present=true;
}
void install_legacy_motion(OpenSslCommissioningCrypto& crypto,const Key32& key,
                           MemoryBlob& store,std::uint8_t version) {
    require(version == 1 || version == 2, "legacy fixture version");
    Bytes plain;
    push_string(plain,"bathroom"); push_u64(plain,7); // node and prior boot session
    plain.push_back(0); plain.push_back(1); // no gap marker; one pending event
    push_string(plain,"Bathroom"); push_u64(plain,7); push_u64(plain,11);
    plain.push_back(static_cast<std::uint8_t>(EventKind::Motion));
    push_u64(plain,100); push_u64(plain,200); push_u64(plain,200);
    push_u32(plain,0); plain.insert(plain.end(),2,0); // uncertainty and battery
    plain.push_back(0); plain.push_back(static_cast<std::uint8_t>(gs::SensorType::Pir));
    plain.insert(plain.end(),2,0); // semantic RSSI
    plain.push_back(0); plain.push_back(0); plain.push_back(1); // attempt, backoff, retained
    if (version >= 2) plain.push_back(0); // no motion aggregate in v2

    Bytes blob{'G','S','N','R',version}; push_u64(blob,1);
    gs::security::Nonce12 nonce{};
    require(crypto.random_bytes(nonce.data(),nonce.size()),"legacy motion nonce");
    blob.insert(blob.end(),nonce.begin(),nonce.end());
    blob.push_back(static_cast<std::uint8_t>(plain.size() >> 8));
    blob.push_back(static_cast<std::uint8_t>(plain.size()));
    Bytes aad=blob;
    for (const auto* value : {"home-a","hub-a","bathroom"}) push_string(aad,value);
    Bytes cipher; gs::security::GcmTag tag{};
    require(crypto.seal_aes256_gcm(key,nonce,aad,plain,cipher,tag),
            "legacy motion fixture encryption");
    blob.insert(blob.end(),cipher.begin(),cipher.end());
    blob.insert(blob.end(),tag.begin(),tag.end());
    store.bytes=std::move(blob); store.present=true;
}

void legacy_business_ack_retirement(OpenSslCommissioningCrypto& crypto,
                                   const Key32& key,std::uint8_t version) {
    MemoryBlob store; install_legacy_motion(crypto,key,store,version);
    NodeRecoveryRepository repo(crypto,store,key,"home-a","hub-a","bathroom");
    const auto loaded=repo.load();
    require(loaded.status==NodeRecoveryLoadStatus::Ready && loaded.state &&
            loaded.state->pending.size()==1 && loaded.state->retained.size()==1,
            "legacy retained business event did not recover");
    const gs::EventKey original{"bathroom",7,11};
    NodeRuntime restored("bathroom",8);
    require(restored.restore_recovery(*loaded.state,0),"legacy runtime restore");
    const auto resend=restored.next_message(0);
    require(resend && resend->node_id==original.source_id &&
            resend->session_id==original.session_id && resend->sequence_number==original.sequence,
            "legacy retry changed its original EventKey");
    require(!restored.acknowledge(original,gs::AckClass::Rejected) &&
            !restored.acknowledge(original,gs::AckClass::ReceivedVolatile) &&
            !restored.acknowledge({"bathroom",7,12},gs::AckClass::Durable) &&
            restored.pending()==1 && restored.persisted()==1,
            "legacy rejected, volatile, or wrong-key ACK retired retained evidence");
    require(restored.acknowledge(original,gs::AckClass::Durable) &&
            restored.pending()==0 && restored.persisted()==0,
            "matching Durable ACK did not retire legacy retained event");
    require(repo.save(restored.recovery_snapshot()),"legacy retirement persistence");
    const auto after=repo.load();
    require(after.status==NodeRecoveryLoadStatus::Ready && after.state &&
            after.state->pending.empty() && after.state->retained.empty(),
            "legacy ACK retirement was not durable after repository reload");
}

void independent_inventory_and_window(OpenSslCommissioningCrypto& crypto,
                                      const Key32& key) {
    MemoryBlob store;
    NodeRuntime writer("journal-node", 70, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    require(writer.set_retirement_epoch(4), "independent journal epoch setup");
    for (unsigned i = 0; i < 28; ++i)
        require(writer.record(EventKind::Motion, "room", i, 0).has_value(),
                "journal inventory rejected an ordinary event before its bounded capacity");
    for (unsigned i = 0; i < 4; ++i)
        require(writer.record(EventKind::DoorOpen, "door", 28 + i, 0).has_value(),
                "protected event reserve did not accept a distinct door obligation");
    auto selected = writer.recovery_snapshot();
    require(selected.retained.size() == 32 && selected.pending.size() == 16 &&
            !writer.can_admit_motion() &&
            (writer.motion_admission_blocks() & NodeRuntime::StoreCapacity) != 0 &&
            (writer.motion_admission_blocks() & NodeRuntime::RetirementCapacity) != 0,
            "bounded inventory and independent TX window did not preserve capacity reserve");
    NodeRecoveryRepository candidate(crypto, store, key, "home-a", "hub-a", "journal-node",
        gs::node::NodeRecoveryFormat::IndependentInventoryV4);
    require(candidate.save(selected) && store.bytes.size() <= 8192 &&
            store.bytes[4] == 4, "authenticated v4 candidate did not publish exact inventory");
    gs::transport::NodeRetirementReportV1 report;
    require(gs::transport::make_retirement_report(selected, report) && report.pending_count == 32 &&
            report.pending[report.pending_count - 1] ==
                gs::transport::RetirementEventKey{70, 32},
            "retirement report omitted inventory outside the RAM TX window");

    Bytes published = store.bytes;
    auto conflicting = selected;
    conflicting.retained.back().location = "changed-under-existing-EventKey";
    require(!candidate.save(conflicting) && store.bytes == published,
            "candidate changed immutable event content under an existing EventKey");
    auto advanced = selected;
    ++advanced.report_generation;
    store.fail_next_write = true;
    require(!candidate.save(advanced) && store.bytes == published,
            "pre-publication failure changed the selected candidate root");
    store.persist_then_fail = true;
    require(candidate.save(advanced) && store.bytes != published,
            "late publication error was not resolved from the authenticated selected candidate");
    selected = advanced;

    MemoryBlob tampered_store = store;
    tampered_store.bytes.back() ^= 0x80;
    const Bytes tampered_bytes = tampered_store.bytes;
    NodeRecoveryRepository tampered_reader(crypto, tampered_store, key, "home-a", "hub-a",
        "journal-node", gs::node::NodeRecoveryFormat::IndependentInventoryV4);
    require(tampered_reader.load().status == NodeRecoveryLoadStatus::Corrupt &&
            tampered_store.bytes == tampered_bytes,
            "candidate AEAD tamper did not fail closed");
    NodeRecoveryRepository wrong_authority(crypto, store, key, "home-b", "hub-a", "journal-node",
        gs::node::NodeRecoveryFormat::IndependentInventoryV4);
    require(wrong_authority.load().status == NodeRecoveryLoadStatus::Corrupt,
            "candidate checkpoint loaded under a different Home authority");

    const Bytes v4_before_legacy_read = store.bytes;
    NodeRecoveryRepository legacy_reader(crypto, store, key, "home-a", "hub-a", "journal-node");
    require(legacy_reader.load().status == NodeRecoveryLoadStatus::Corrupt &&
            !legacy_reader.save(selected) && store.bytes == v4_before_legacy_read,
            "v3 reader did not reject v4 before persistent mutation");

    const auto loaded = candidate.load();
    NodeRuntime recovered("journal-node", 71, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    const bool loaded_ok = loaded.status == NodeRecoveryLoadStatus::Ready && loaded.state;
    const bool restored_ok = loaded_ok && recovered.restore_recovery(*loaded.state, 0);
    require(loaded_ok && loaded.state->retained.size() == 32 &&
            loaded.state->pending.size() == 16 && restored_ok &&
            recovered.persisted() == 32 && recovered.pending() == 16,
            "v4 inventory/window ownership did not survive restart");
    const gs::EventKey first_motion{"journal-node", 70, 1};
    require(recovered.acknowledge(first_motion, gs::AckClass::Durable, 1000),
            "exact durable ACK did not retire first-window item");
    for (std::uint64_t sequence = 29; sequence <= 32; ++sequence)
        require(recovered.acknowledge(gs::EventKey{"journal-node", 70, sequence},
                                      gs::AckClass::Durable, 1000 + sequence),
                "priority ACK failed while draining the bounded window");
    selected = recovered.recovery_snapshot();
    require(selected.retained.size() == 27 && selected.pending.size() == 12 &&
            recovered.has_pending_key(gs::EventKey{"journal-node", 70, 13}) &&
            candidate.save(selected),
            "ACK retirement did not refill the window from retained inventory");
    const auto after_refill = candidate.load();
    NodeRuntime final_recovery("journal-node", 72, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    require(after_refill.status == NodeRecoveryLoadStatus::Ready && after_refill.state &&
            after_refill.state->retained.size() == 27 &&
            final_recovery.restore_recovery(*after_refill.state, 0) &&
            final_recovery.persisted() == 27,
            "refilled inventory or original accepted obligations were lost on restart");
}

void activity_checkpoint_candidate(OpenSslCommissioningCrypto& crypto,
                                   const Key32& key) {
    MemoryBlob store;
    NodeRuntime writer("activity-node", 80, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    require(writer.record(EventKind::Motion, "hall", 1000, 0).has_value(),
            "activity checkpoint first-event setup failed");
    gs::activity::ActivityEpisode::Checkpoint checkpoint;
    checkpoint.room = "hall";
    checkpoint.started_ms = 1000;
    checkpoint.first_repeat_ms = 1200;
    checkpoint.last_ms = 1400;
    checkpoint.repeats = 3;
    writer.set_activity_episode_checkpoint(checkpoint);

    NodeRecoveryRepository candidate(crypto, store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryActivityV5);
    require(candidate.save(writer.recovery_snapshot()) && store.bytes[4] == 5,
            "v5 activity checkpoint candidate did not publish its versioned snapshot");
    NodeRecoveryRepository v6_reader_of_v5(crypto, store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryActivityProvenanceV6);
    const auto v5_migrated_read = v6_reader_of_v5.load();
    require(v5_migrated_read.status == NodeRecoveryLoadStatus::Ready &&
            v5_migrated_read.state && v5_migrated_read.format_version == 5 &&
            v5_migrated_read.state->activity_episode &&
            v5_migrated_read.state->activity_episode->source_generation == 80,
            "v6 reader preserves v5 checkpoint source session during read-before-write migration");
    auto malformed = writer.recovery_snapshot();
    malformed.activity_episode->last_ms = -2;
    require(!candidate.save(malformed),
            "v5 rejected a non-sentinel negative activity checkpoint timestamp");
    NodeRecoveryRepository pinned_v4_reader(crypto, store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryV4);
    require(pinned_v4_reader.load().status == NodeRecoveryLoadStatus::Corrupt,
            "pinned v4 reader accepted the incompatible v5 activity extension");

    const auto loaded = candidate.load();
    NodeRuntime restarted("activity-node", 81, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    require(loaded.status == NodeRecoveryLoadStatus::Ready && loaded.state &&
            loaded.state->activity_episode && loaded.state->activity_episode->repeats == 3 &&
            restarted.restore_recovery(*loaded.state, 0) &&
            restarted.activity_episode_checkpoint() &&
            restarted.activity_episode_checkpoint()->last_ms == 1400,
            "authenticated checkpoint did not survive the NodeRuntime recovery path");

    gs::activity::ActivityCapabilities capabilities;
    capabilities.source_id = "activity-node";
    capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
    capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
    capabilities.timestamp_semantics =
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    capabilities.timestamp_resolution_ms = 1;
    capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
    gs::activity::ActivityEpisode episode;
    require(episode.initialize(capabilities) &&
            episode.restore_after_restart(*restarted.activity_episode_checkpoint()) &&
            episode.pending() && episode.pending()->aggregate.additional_count == 3 &&
            episode.pending()->aggregate.first_ms == 1200 &&
            episode.pending()->aggregate.last_ms == 1400 &&
            episode.pending()->source_generation == 80,
            "restart preserves original repeat endpoints and their source generation");

    MemoryBlob boundary_store;
    NodeRuntime boundary_writer("activity-node", 82, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    require(boundary_writer.record(EventKind::Motion, "hall", 5000, 0).has_value(),
            "visit-boundary checkpoint first Motion admitted");
    gs::activity::ActivityEpisode::Checkpoint boundary_checkpoint;
    boundary_checkpoint.room = "hall";
    boundary_checkpoint.started_ms = 5000;
    boundary_checkpoint.last_ms = 5000;
    boundary_checkpoint.pending = gs::activity::ActivityEpisode::Summary{
        "hall", gs::DomainEvent::MotionAggregate{2, 1000, 2000}};
    boundary_writer.set_activity_episode_checkpoint(boundary_checkpoint);
    NodeRecoveryRepository boundary_candidate(crypto, boundary_store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryActivityV5);
    require(boundary_candidate.save(boundary_writer.recovery_snapshot()),
            "v5 stores one pending prior summary with a durable new visit first");
    const auto boundary_loaded = boundary_candidate.load();
    NodeRuntime boundary_restarted("activity-node", 83, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    gs::activity::ActivityEpisode::Checkpoint recovered_boundary;
    require(boundary_loaded.status == NodeRecoveryLoadStatus::Ready &&
            boundary_loaded.state && boundary_loaded.state->activity_episode &&
            boundary_restarted.restore_recovery(*boundary_loaded.state, 0) &&
            boundary_restarted.activity_episode_checkpoint() &&
            boundary_restarted.activity_episode_checkpoint()->pending &&
            boundary_restarted.activity_episode_checkpoint()->started_ms == 5000 &&
            boundary_restarted.activity_episode_checkpoint()->repeats == 0,
            "v5 recovery keeps both the pending summary and new durable visit first");
    gs::activity::ActivityEpisode recovered_episode;
    require(recovered_episode.initialize(capabilities) &&
            recovered_episode.restore_after_restart(
                *boundary_restarted.activity_episode_checkpoint()) &&
            recovered_episode.pending() &&
            recovered_episode.pending()->aggregate.additional_count == 2 &&
            recovered_episode.pending()->aggregate.first_ms == 1000 &&
            recovered_episode.pending()->aggregate.last_ms == 2000 &&
            recovered_episode.pending()->source_generation == 82 &&
            recovered_episode.checkpoint().started_ms == -1,
            "restart preserves prior summary provenance while invalidating the new visit clock");

    MemoryBlob provenance_store;
    NodeRuntime provenance_writer("activity-node", 90, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    const auto first_key = provenance_writer.record(EventKind::Motion, "hall", 3000, 0);
    gs::activity::ActivityEpisode::Checkpoint provenance_checkpoint;
    provenance_checkpoint.room = "hall";
    provenance_checkpoint.started_ms = 3000;
    provenance_checkpoint.first_repeat_ms = 3300;
    provenance_checkpoint.last_ms = 3500;
    provenance_checkpoint.repeats = 4;
    provenance_writer.set_activity_episode_checkpoint(provenance_checkpoint);
    NodeRecoveryRepository provenance(crypto, provenance_store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryActivityProvenanceV6);
    require(first_key && provenance.save(provenance_writer.recovery_snapshot()) &&
            provenance.load().format_version == 6,
            "v6 publishes the activity provenance candidate without changing v5");
    NodeRecoveryRepository pinned_v5_reader(crypto, provenance_store, key, "home-a", "hub-a",
        "activity-node", gs::node::NodeRecoveryFormat::IndependentInventoryActivityV5);
    require(pinned_v5_reader.load().status == NodeRecoveryLoadStatus::Corrupt,
            "pinned v5 reader rejects the incompatible v6 provenance extension");
    const auto first_boot = provenance.load();
    NodeRuntime after_first_reboot("activity-node", 91, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    gs::activity::ActivityEpisode first_reboot_episode;
    require(first_boot.status == NodeRecoveryLoadStatus::Ready && first_boot.state &&
            first_boot.state->activity_episode &&
            first_reboot_episode.initialize(capabilities) &&
            after_first_reboot.restore_recovery(*first_boot.state, 0),
            "v6 recovery restores accepted first Motion and activity checkpoint");
    first_reboot_episode.set_source_generation(after_first_reboot.session_generation());
    require(first_reboot_episode.restore_after_restart(
                *after_first_reboot.activity_episode_checkpoint()) &&
            first_reboot_episode.pending() &&
            first_reboot_episode.pending()->aggregate.additional_count == 4 &&
            first_reboot_episode.pending()->aggregate.first_ms == 3300 &&
            first_reboot_episode.pending()->aggregate.last_ms == 3500 &&
            first_reboot_episode.pending()->source_generation == 90 &&
            after_first_reboot.recovery_snapshot().retained.size() == 1 &&
            after_first_reboot.recovery_snapshot().retained.front().key.source_id ==
                first_key->source_id &&
            after_first_reboot.recovery_snapshot().retained.front().key.session_id ==
                first_key->session_id &&
            after_first_reboot.recovery_snapshot().retained.front().key.sequence ==
                first_key->sequence,
            "first reboot keeps the exact first EventKey and original repeat interval");
    after_first_reboot.set_activity_episode_checkpoint(first_reboot_episode.checkpoint());
    require(provenance.save(after_first_reboot.recovery_snapshot()),
            "recovered historical interval is durably republished unchanged");
    const auto second_boot = provenance.load();
    NodeRuntime after_second_reboot("activity-node", 92, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    gs::activity::ActivityEpisode second_reboot_episode;
    require(second_boot.status == NodeRecoveryLoadStatus::Ready && second_boot.state &&
            second_boot.state->activity_episode &&
            after_second_reboot.restore_recovery(*second_boot.state, 0) &&
            second_reboot_episode.initialize(capabilities),
            "second reboot restores the exact accepted first Motion and provenance");
    second_reboot_episode.set_source_generation(after_second_reboot.session_generation());
    require(second_reboot_episode.restore_after_restart(
                *after_second_reboot.activity_episode_checkpoint()) &&
            second_reboot_episode.pending() &&
            second_reboot_episode.pending()->aggregate.additional_count == 4 &&
            second_reboot_episode.pending()->aggregate.first_ms == 3300 &&
            second_reboot_episode.pending()->aggregate.last_ms == 3500 &&
            second_reboot_episode.pending()->source_generation == 90 &&
            after_second_reboot.recovery_snapshot().retained.front().key.source_id ==
                first_key->source_id &&
            after_second_reboot.recovery_snapshot().retained.front().key.session_id ==
                first_key->session_id &&
            after_second_reboot.recovery_snapshot().retained.front().key.sequence ==
                first_key->sequence,
            "repeated reboot preserves the original relative interval and first EventKey");

    NodeRuntime mapped_runtime("historical-summary", 92);
    mapped_runtime.configure_source_clock({20U, 60000});
    mapped_runtime.begin_authenticated_time_session(92);
    mapped_runtime.begin_health_time_exchange(1, 100);
    const gs::transport::NodeTimeAnchor anchor{92, 1, 1, 1700000000, 100, 60000};
    require(mapped_runtime.observe_hub_time_anchor(anchor, 92, 100, 1100),
            "new boot has an independently valid current time anchor");
    const gs::DomainEvent::MotionAggregate old_boot_repeats{4, 3300, 3500};
    require(mapped_runtime.record(EventKind::MotionSummary, "hall", 3500, 0,
                24U * 60U * 60U, 0, false, gs::SensorType::Pir, 0,
                old_boot_repeats, false).has_value() &&
            mapped_runtime.recovery_snapshot().retained.back().occurred_at == 0,
            "old-boot aggregate is not rebound to a newer current-boot anchor");
}

void classified_publication_recovery(OpenSslCommissioningCrypto& crypto, const Key32& key) {
    MemoryBlob store;
    NodeRuntime runtime("classified", 100);
    require(runtime.record(EventKind::Motion, "hall", 1000, 0).has_value(), "recovery first event");
    NodeRecoveryRepository repo(crypto, store, key, "home-a", "hub-a", "classified");
    const auto state = runtime.recovery_snapshot();
    for (unsigned attempt = 0; attempt != 3; ++attempt) {
        store.fail_next_write = true;
        require(!repo.save(state) && repo.last_save_status() == gs::node::NodeRecoverySaveStatus::RetryableIo,
                "failed atomic publication remains retryable");
    }
    store.persist_then_fail = true;
    require(repo.save(state) && repo.last_save_status() == gs::node::NodeRecoverySaveStatus::Committed,
            "authenticated readback resolves lost successful response");
    const auto generation = repo.load().generation;
    const auto writes = store.write_calls;
    require(repo.save(state) && repo.load().generation == generation && store.write_calls == writes,
            "same authenticated snapshot retry must not create another write or generation");
    store.read_error = true;
    require(!repo.save(state) && repo.last_save_status() == gs::node::NodeRecoverySaveStatus::RetryableIo,
            "temporary unavailable storage is retryable without mutating publication");
    store.read_error = false;
    require(repo.save(state), "storage recovery succeeds without another motion");
    require(runtime.record(EventKind::DoorOpen, "door", 2000, 0).has_value(),
            "uncertain readback next event setup");
    const auto newer = runtime.recovery_snapshot();
    store.persist_then_fail = true; store.lose_readback = true;
    require(!repo.save(newer) && repo.last_save_status() == gs::node::NodeRecoverySaveStatus::RetryableIo,
            "successful publication with both lost response and readback remains uncertain");
    const auto uncertain_writes = store.write_calls;
    require(repo.save(newer) && store.write_calls == uncertain_writes,
            "later retry reconciles uncertain publication before another write");
    store.bytes.back() ^= 1;
    const auto corrupt = store.bytes;
    require(!repo.save(state) && repo.last_save_status() == gs::node::NodeRecoverySaveStatus::IntegrityFailure &&
            store.bytes == corrupt && store.write_calls == uncertain_writes,
            "authentication failure must preserve evidence and refuse overwrite");
}

void changed_state_after_uncertain_publication(OpenSslCommissioningCrypto& crypto,
                                                const Key32& key) {
    const auto exercise = [&](gs::node::NodeRecoveryFormat format, const char* label) {
        MemoryBlob store;
        NodeRuntime runtime("frozen", 120, 32, 16,
            gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
        require(runtime.record(EventKind::Motion, "hall", 1000, 0).has_value(), label);
        NodeRecoveryRepository repo(crypto, store, key, "home-a", "hub-a", "frozen", format);
        const auto original = runtime.recovery_snapshot();
        store.fail_next_write = true;
        require(!repo.save(original), "pre-publication fault retains original candidate");
        runtime.note_observation_gap();
        const auto changed = runtime.recovery_snapshot();
        require(repo.save(changed), "original candidate reconciles before changed gap publication");
        const auto result = repo.load();
        require(result.state && result.generation == 2 && result.state->gap_marker_required &&
                result.state->pending[0].event.key.str() == original.pending[0].event.key.str(),
                "original publication and separate gap update require distinct ordered generations");
        require(store.write_calls == 3,
                "one failed original plus original and gap writes accounted separately");

        MemoryBlob lost;
        NodeRecoveryRepository lost_repo(crypto, lost, key, "home-a", "hub-a", "frozen", format);
        lost.persist_then_fail = true; lost.lose_readback = true;
        require(!lost_repo.save(original), "unknown successful publication setup");
        require(lost_repo.save(changed) && lost.write_calls == 2 &&
                lost_repo.load().generation == 2,
                "lost-response original reconciles without republishing before gap update");
    };
    exercise(gs::node::NodeRecoveryFormat::IndependentInventoryActivityV5, "v5 frozen setup");
    exercise(gs::node::NodeRecoveryFormat::IndependentInventoryActivityProvenanceV6,
             "v6 frozen setup");
}

void default_publication_operation_cost(OpenSslCommissioningCrypto& crypto, const Key32& key) {
    MemoryBlob store;
    NodeRuntime runtime("default-cost", 130);
    require(runtime.record(EventKind::Motion, "hall", 1000, 0).has_value(), "default cost setup");
    NodeRecoveryRepository repo(crypto, store, key, "home-a", "hub-a", "default-cost");
    const auto state = runtime.recovery_snapshot();
    require(repo.save(state) && store.read_calls == 2 && store.write_calls == 1,
            "default commit uses selected-state read plus authenticated readback");
    const auto bytes = store.write_bytes;
    require(repo.save(state) && store.read_calls == 3 && store.write_calls == 1,
            "default identical retry reads once and does not write");
    std::cout << "DEFAULT_V3_IO new_commit_reads=2 writes=1 submitted_bytes=" << bytes
              << " identical_retry_reads=1 writes=0 target_latency_energy=NOT_MEASURED\n";
}

void persistence_owner_retry_schedule() {
    gs::node::PersistenceRecoverySchedule owner;
    require(!owner.pending() && owner.deadline() == -1, "healthy owner has no retry work");
    gs::Milliseconds now = 0;
    for (const auto interval : {1000, 2000, 4000, 8000, 16000, 32000, 60000, 60000}) {
        owner.defer(now);
        require(owner.pending() && owner.deadline() == now + interval &&
                !owner.due(now + interval - 1) && owner.due(now + interval),
                "owner failure retains gate and bounded non-polling retry deadline");
        now += interval;
    }
    owner.committed();
    require(!owner.pending() && !owner.due(now) && owner.deadline() == -1,
            "successful reconciled commit clears pending gate without another observation");
    owner.defer(now);
    require(owner.deadline() == now + 1000, "new failure resets bounded retry sequence");
    owner.committed();
    owner.defer(std::numeric_limits<gs::Milliseconds>::max() - 10);
    require(owner.deadline() == std::numeric_limits<gs::Milliseconds>::max(),
            "retry deadline addition saturates instead of wrapping to an immediate retry loop");
}

void checkpoint_schedule_validation() {
    gs::node::ActivityCheckpointSchedule schedule(1000);
    gs::activity::ActivityEpisode::Checkpoint checkpoint;
    schedule.committed(checkpoint);
    schedule.observe(checkpoint, 0);
    require(schedule.deadline() == -1, "clean checkpoint must not wake the node");
    checkpoint.room = "hall";
    checkpoint.started_ms = 0;
    checkpoint.first_repeat_ms = checkpoint.last_ms = 100;
    checkpoint.repeats = 1;
    schedule.observe(checkpoint, 150);
    require(schedule.deadline() == 1100 && !schedule.due(1099),
            "checkpoint uses oldest dirty occurrence rather than receipt or repeated timer reset");
    checkpoint.last_ms = 900; checkpoint.repeats = 90;
    schedule.observe(checkpoint, 900);
    require(schedule.deadline() == 1100 && schedule.due(1100),
            "continuous repeats cannot postpone checkpoint deadline");
    require(schedule.oldest_uncommitted_age(1300) == 1200 && schedule.due(1300),
            "delayed scheduling reports actual age beyond nominal interval");
    // No committed notification models failed publication: due work remains due.
    schedule.observe(checkpoint, 1400);
    require(schedule.due(1400), "failed commit must not clear dirty work");
    schedule.committed(checkpoint);
    schedule.observe(checkpoint, 1400);
    require(schedule.deadline() == -1, "successful consolidated commit removes extra wake");
    checkpoint.last_ms = 1500; checkpoint.repeats++;
    schedule.observe(checkpoint, 1500);
    require(schedule.deadline() == 2500 && !schedule.due(1500),
            "committed old repeats must not force per-observation writes");
    gs::node::ActivityCheckpointSchedule disabled(0);
    disabled.observe(checkpoint, 1500);
    require(disabled.deadline() == -1 && !disabled.due(999999),
            "zero default adds no periodic checkpoint writes");
}

void checkpoint_cadence_persistence(OpenSslCommissioningCrypto& crypto, const Key32& key) {
    MemoryBlob store;
    NodeRuntime runtime("cadence", 90, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    const auto first = runtime.record(EventKind::Motion, "hall", 0, 0);
    require(first.has_value(), "cadence durable first setup");
    gs::activity::ActivityEpisode::Checkpoint cp;
    cp.room = "hall"; cp.started_ms = cp.last_ms = 0;
    runtime.set_activity_episode_checkpoint(cp);
    NodeRecoveryRepository repo(crypto, store, key, "home-a", "hub-a", "cadence",
        gs::node::NodeRecoveryFormat::IndependentInventoryActivityV5);
    require(repo.save(runtime.recovery_snapshot()), "cadence initial publication");
    gs::node::ActivityCheckpointSchedule schedule(1000); // explicit TEST_ONLY
    schedule.committed(cp);
    const auto before = store.write_calls;
    std::size_t commits = 0;
    for (gs::Milliseconds at = 100; at <= 10000; at += 100) {
        if (!cp.repeats) cp.first_repeat_ms = at;
        ++cp.repeats; cp.last_ms = at;
        schedule.observe(cp, at);
        require(schedule.oldest_uncommitted_age(at) <= 1000,
                "bounded owner service at 100ms must meet candidate dirty-age bound");
        if (schedule.due(at)) {
            runtime.set_activity_episode_checkpoint(cp);
            require(repo.save(runtime.recovery_snapshot()), "cadence encrypted publication");
            schedule.committed(cp); ++commits;
        }
    }
    require(commits == 9 && store.write_calls - before == commits,
            "100 repeats consolidate into nine scheduled encrypted writes");
    const auto loaded = repo.load();
    require(loaded.state && loaded.state->activity_episode &&
            loaded.state->activity_episode->repeats == 99 &&
            loaded.state->activity_episode->last_ms == 9900 &&
            loaded.state->retained[0].key.str() == first->str(),
            "power cut restores exact committed repeat prefix and first identity");
    std::cout << "CHECKPOINT_COST TEST_ONLY interval_ms=1000 sample_ms=100 repeats=100 commits="
              << commits << " blob_writes=" << store.write_calls
              << " submitted_bytes=" << store.write_bytes
              << " power_cut_lost_repeats=1 lost_horizon_ms=100 erase_program_counts=NOT_MEASURED\n";
}

void default_activity_summary_durability(OpenSslCommissioningCrypto& crypto,
                                         const Key32& key) {
    MemoryBlob store;
    NodeRuntime writer("activity-default", 100, 32, 16);
    writer.set_outage_profile(true, 0);
    gs::activity::ActivityCapabilities capabilities;
    capabilities.source_id = "activity-default";
    capabilities.sensor_semantics = gs::activity::SensorSemantics::QualifiedPirMotion;
    capabilities.input_mode = gs::activity::ObservationMode::QualifiedRaw;
    capabilities.timestamp_semantics =
        gs::activity::TimestampSemantics::MonotonicMilliseconds;
    capabilities.timestamp_resolution_ms = 1;
    capabilities.delivery = gs::activity::DeliverySemantics::DurableBeforeSend;
    gs::activity::ActivityEpisode episode;
    require(episode.initialize(capabilities), "default v3 episode profile initializes");

    const gs::activity::ActivityObservation first_observation{
        "activity-default", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 1000, 1000, std::nullopt,
        gs::CoverageState::Unknown};
    require(episode.observe(first_observation, true) ==
                gs::activity::ObservationDisposition::FirstEventRequired,
            "default v3 episode requires durable first Motion");
    const auto first = writer.record(EventKind::Motion, "hall", 1000, 0);
    require(first && episode.confirm_first_after_durable_admission(first_observation, true),
            "default v3 episode starts only after first Motion admission");
    require(writer.persisted() == 1,
            "the episode has one durable first Motion before repeat aggregation");

    for (const auto at : {1200, 1400}) {
        const gs::activity::ActivityObservation repeat{
            "activity-default", "hall", gs::activity::ObservationKind::QualifiedMotion,
            gs::activity::ObservationMode::QualifiedRaw, at, at, std::nullopt,
            gs::CoverageState::Unknown};
        require(episode.observe(repeat, true) ==
                    gs::activity::ObservationDisposition::RepeatAggregated &&
                writer.persisted() == 1,
                "default v3 repeats stay in RAM without another durable event admission");
    }

    const gs::activity::ActivityObservation next_visit_observation{
        "activity-default", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 301400, 301400, std::nullopt,
        gs::CoverageState::Unknown};
    require(episode.observe(next_visit_observation, true) ==
                gs::activity::ObservationDisposition::FirstEventRequired &&
            episode.pending() &&
            episode.pending()->aggregate.additional_count == 2 &&
            episode.pending()->aggregate.first_ms == 1200 &&
            episode.pending()->aggregate.last_ms == 1400,
            "five-minute visit boundary closes the exact repeat tail");
    const auto next_visit = writer.record(EventKind::Motion, "hall", 301400, 0);
    require(next_visit &&
            episode.confirm_first_after_durable_admission(next_visit_observation, true),
            "new visit first Motion becomes durable while prior summary is pending");

    const auto aggregate = episode.pending()->aggregate;
    const auto summary = writer.record(EventKind::MotionSummary, "hall", aggregate.last_ms, 0,
        86400, 0, false, gs::SensorType::Pir, 0, aggregate);
    require(summary && summary->sequence == 3 && episode.pending(),
            "default v3 admits the closed summary after the new visit first");
    episode.summary_committed();
    const gs::activity::ActivityObservation open_repeat{
        "activity-default", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 301500, 301500, std::nullopt,
        gs::CoverageState::Unknown};
    const gs::activity::ActivityObservation open_repeat_2{
        "activity-default", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 301600, 301600, std::nullopt,
        gs::CoverageState::Unknown};
    require(episode.observe(open_repeat, true) ==
                gs::activity::ObservationDisposition::RepeatAggregated &&
            episode.observe(open_repeat_2, true) ==
                gs::activity::ObservationDisposition::RepeatAggregated,
            "new v3 open episode accumulates its repeat tail in RAM");

    NodeRecoveryRepository repository(crypto, store, key, "home-a", "hub-a",
        "activity-default");
    store.persist_then_fail = true;
    require(repository.save(writer.recovery_snapshot()) && store.bytes[4] == 3,
            "activity summary changed the default authenticated v3 writer");
    const auto loaded = repository.load();
    NodeRuntime restarted("activity-default", 101, 32, 16);
    require(loaded.status == NodeRecoveryLoadStatus::Ready && loaded.state &&
            loaded.state->pending.size() == 3 && loaded.state->retained.size() == 3 &&
            restarted.restore_recovery(*loaded.state, 0),
            "default v3 activity events did not restore across the boot boundary");
    const auto recovered = restarted.recovery_snapshot();
    const auto& recovered_summary = recovered.pending[2].event;
    require(recovered.pending[0].event.key.str() == first->str() &&
            recovered.pending[1].event.key.str() == next_visit->str() &&
            recovered_summary.key.str() == summary->str() &&
            recovered_summary.kind == EventKind::MotionSummary &&
            recovered_summary.location == "hall" && recovered_summary.monotonic_ms == 1400 &&
            recovered_summary.occurred_at == 0 && recovered_summary.uncertainty_s == 86400 &&
            recovered_summary.motion_aggregate &&
            recovered_summary.motion_aggregate->additional_count == 2 &&
            recovered_summary.motion_aggregate->first_ms == 1200 &&
            recovered_summary.motion_aggregate->last_ms == 1400 &&
            recovered.retained.size() == 3,
            "v3 reboot changed summary identity/content or lost its adjacent visit first");

    auto open_episode_snapshot = writer.recovery_snapshot();
    open_episode_snapshot.activity_episode = episode.checkpoint();
    const auto selected_v3 = store.bytes;
    require(open_episode_snapshot.activity_episode->repeats == 2 &&
            !repository.save(open_episode_snapshot) && store.bytes == selected_v3,
            "default v3 must reject an open repeat checkpoint without mutating recovery");

    MemoryBlob full_store;
    NodeRuntime full("activity-full", 200, 32, 16);
    full.set_outage_profile(true, 0);
    gs::activity::ActivityCapabilities full_capabilities = capabilities;
    full_capabilities.source_id = "activity-full";
    gs::activity::ActivityEpisode full_episode;
    require(full_episode.initialize(full_capabilities), "full-window episode initializes");
    const gs::activity::ActivityObservation full_first_observation{
        "activity-full", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 1000, 1000, std::nullopt,
        gs::CoverageState::Unknown};
    require(full_episode.observe(full_first_observation, true) ==
                gs::activity::ObservationDisposition::FirstEventRequired,
            "full-window episode first Motion requires durable admission");
    require(full.record(EventKind::Motion, "hall", 1000, 0).has_value() &&
            full_episode.confirm_first_after_durable_admission(full_first_observation, true),
            "full-window episode starts on durable first Motion");
    for (unsigned i = 0; i < 11; ++i)
        require(full.record(EventKind::Motion, "hall", 1000 + i, 0).has_value(),
                "default v3 did not fill its ordinary-motion allowance");
    for (unsigned i = 0; i < 4; ++i)
        require(full.record(EventKind::DoorOpen, "front-door", 2000 + i, 0).has_value(),
                "default v3 did not preserve its priority TX reserve");

    for (const auto at : {1200, 1400}) {
        const gs::activity::ActivityObservation repeat{
            "activity-full", "hall", gs::activity::ObservationKind::QualifiedMotion,
            gs::activity::ObservationMode::QualifiedRaw, at, at, std::nullopt,
            gs::CoverageState::Unknown};
        require(full_episode.observe(repeat, true) ==
                    gs::activity::ObservationDisposition::RepeatAggregated,
                "full-window repeat remains in the open episode");
    }
    const gs::activity::ActivityObservation full_next_visit{
        "activity-full", "hall", gs::activity::ObservationKind::QualifiedMotion,
        gs::activity::ObservationMode::QualifiedRaw, 301400, 301400, std::nullopt,
        gs::CoverageState::Unknown};
    require(full_episode.observe(full_next_visit, true) ==
                gs::activity::ObservationDisposition::FirstEventRequired &&
            full_episode.pending() && full_episode.pending()->aggregate.additional_count == 2,
            "full-window visit boundary retains the exact pending repeat summary in RAM");
    require(!full.record(EventKind::Motion, "hall", 301400, 0),
            "full v3 TX window refuses the new visit first without consuming its key");
    const auto full_pending = full_episode.pending()->aggregate;
    require(!full.record(EventKind::MotionSummary, "hall", full_pending.last_ms, 0,
                         86400, 0, false, gs::SensorType::Pir, 0, full_pending) &&
            full.gap_marker_required() && full.persisted() == 16 && full.pending() == 16,
            "full v3 TX window accepted or silently lost a closed summary");
    NodeRecoveryRepository full_repository(crypto, full_store, key, "home-a", "hub-a",
        "activity-full");
    require(full_repository.save(full.recovery_snapshot()) && full_store.bytes[4] == 3,
            "v3 refusal and gap marker were not durably published");
    const auto full_loaded = full_repository.load();
    NodeRuntime full_restart("activity-full", 201, 32, 16);
    require(full_loaded.status == NodeRecoveryLoadStatus::Ready && full_loaded.state &&
            full_loaded.state->gap_marker_required &&
            full_restart.restore_recovery(*full_loaded.state, 0) &&
            full_restart.pending() == 16 && full_restart.persisted() == 16 &&
            full_restart.gap_marker_required(),
            "v3 reboot lost accepted events or the refused-summary coverage marker");
}
}

int main() {
    try {
        OpenSslCommissioningCrypto crypto;
        Key32 wrapping_key{};
        require(crypto.random_bytes(wrapping_key.data(), wrapping_key.size()),
                "test key generation failed");
        for (const auto format : {gs::node::NodeRecoveryFormat::LegacyCoupledV3,
                                 gs::node::NodeRecoveryFormat::IndependentInventoryV4}) {
            MemoryBlob identity_store;
            NodeRuntime original("identity-node", 7);
            require(original.record(EventKind::Motion, "room", 100, 200).has_value(),
                    "identity guard fixture admission");
            const auto selected = original.recovery_snapshot();
            NodeRecoveryRepository repository(crypto, identity_store, wrapping_key,
                                              "home-a", "hub-a", "identity-node", format);
            require(repository.save(selected), "identity guard initial publication");
            const auto previous_bytes = identity_store.bytes;
            auto explicit_identity = selected;
            explicit_identity.retained[0].key.physical_device_id = "physical-node";
            explicit_identity.pending[0].event.key.physical_device_id = "physical-node";
            require(!repository.save(explicit_identity) && identity_store.bytes == previous_bytes,
                    "snapshot must reject unencoded physical identity before mutation");
            explicit_identity.retained[0].key.physical_device_id.clear();
            NodeRuntime mismatch("identity-node", 8);
            require(!mismatch.restore_recovery(explicit_identity, 0) &&
                    mismatch.pending() == 0 && mismatch.persisted() == 0,
                    "retained and TX physical identity mismatch must reject atomically");
            const auto recovered = repository.load();
            require(recovered.status == NodeRecoveryLoadStatus::Ready && recovered.state &&
                    recovered.state->pending[0].event.key.str() ==
                        selected.pending[0].event.key.str(),
                    "rejected identity change must preserve selected recoverable obligations");
        }
        MemoryBlob store;
        MemoryBlob legacy_store;install_v2_heartbeat(crypto,wrapping_key,legacy_store);
        NodeRecoveryRepository legacy_repo(crypto,legacy_store,wrapping_key,"home-a","hub-a","bathroom");
        const auto legacy=legacy_repo.load();
        require(legacy.status==NodeRecoveryLoadStatus::Ready&&legacy.state&&
                legacy.state->retirement_epoch==0&&legacy.state->durable_admission_highwater==0&&
                legacy.state->pending.size()==1&&legacy.state->pending[0].event.kind==EventKind::Heartbeat,
                "v2 migration fabricated retirement data or lost a retryable heartbeat");
        legacy_business_ack_retirement(crypto,wrapping_key,1);
        legacy_business_ack_retirement(crypto,wrapping_key,2);
        independent_inventory_and_window(crypto, wrapping_key);
        activity_checkpoint_candidate(crypto, wrapping_key);
        classified_publication_recovery(crypto, wrapping_key);
        changed_state_after_uncertain_publication(crypto, wrapping_key);
        default_publication_operation_cost(crypto, wrapping_key);
        persistence_owner_retry_schedule();
        checkpoint_schedule_validation();
        checkpoint_cadence_persistence(crypto, wrapping_key);
        default_activity_summary_durability(crypto, wrapping_key);
        NodeRuntime migrated("bathroom",8);
        require(migrated.restore_recovery(*legacy.state,0)&&migrated.set_retirement_epoch(9)&&
                legacy_repo.save(migrated.recovery_snapshot()),"v2 pending heartbeat did not migrate into v3");
        const auto migrated_state=legacy_repo.load();
        require(migrated_state.state&&migrated_state.state->retirement_epoch==9&&
                migrated_state.state->durable_admission_highwater==0&&
                migrated_state.state->pending.size()==1&&
                migrated_state.state->pending[0].event.key.session_id==7,
                "v3 migration lost old pending identity or invented current highwater");
        MemoryBlob ambiguous_store;
        NodeRuntime heartbeat_node("bathroom", 50);
        require(heartbeat_node.set_retirement_epoch(9) &&
                heartbeat_node.record(EventKind::Heartbeat, "", 101, 0).has_value(),
                "sequenced heartbeat persistence setup failed");
        NodeRecoveryRepository heartbeat_repo(crypto, ambiguous_store, wrapping_key,
                                               "home-a", "hub-a", "bathroom");
        NodeRuntime heartbeat_validation("bathroom", 51);
        require(heartbeat_validation.restore_recovery(heartbeat_node.recovery_snapshot(), 0),
                "heartbeat recovery state did not validate before persistence");
        ambiguous_store.persist_then_fail = true;
        const bool ambiguous_saved = heartbeat_repo.save(heartbeat_node.recovery_snapshot());
        const auto ambiguous_loaded = heartbeat_repo.load();
        require(ambiguous_saved,
                "persist-then-fail recovery write was not resolved by readback");
        const auto heartbeat_loaded = heartbeat_repo.load();
        NodeRuntime heartbeat_reboot("bathroom", 51);
        require(heartbeat_loaded.status == NodeRecoveryLoadStatus::Ready &&
                heartbeat_loaded.state && heartbeat_reboot.restore_recovery(*heartbeat_loaded.state, 0) &&
                heartbeat_loaded.state->durable_admission_highwater == 1 &&
                heartbeat_reboot.pending() == 1 &&
                heartbeat_reboot.recovery_snapshot().pending[0].event.kind == EventKind::Heartbeat &&
                heartbeat_reboot.recovery_snapshot().pending[0].event.key.session_id == 50 &&
                heartbeat_reboot.recovery_snapshot().durable_admission_highwater == 0,
                "heartbeat/highwater did not survive v3 persistence reboot");
        NodeRuntime original("bathroom", 7);
        const auto motion = original.record(EventKind::Motion, "Bathroom", 100, 0);
        require(motion.has_value(), "retained event setup failed");
        require(original.next_message(100).has_value(), "retry setup not due");
        original.transport_result(*motion, false, 100);
        {
            NodeRecoveryRepository repo(crypto, store, wrapping_key,
                                        "home-a", "hub-a", "bathroom");
            require(repo.load().status == NodeRecoveryLoadStatus::Missing,
                    "new store was not empty");
            require(repo.save(original.recovery_snapshot()),
                    "first encrypted recovery commit failed");
            require(store.bytes.size() < 8192 &&
                    std::search(store.bytes.begin(), store.bytes.end(),
                                "Bathroom", "Bathroom" + 8) == store.bytes.end(),
                    "recovery record exposed location plaintext or exceeded bound");
        }
        {
            NodeRecoveryRepository reopened(crypto, store, wrapping_key,
                                            "home-a", "hub-a", "bathroom");
            const auto loaded = reopened.load();
            require(loaded.status == NodeRecoveryLoadStatus::Ready &&
                    loaded.generation == 1 && loaded.state &&
                    loaded.state->pending.size() == 1 &&
                    loaded.state->retained.size() == 1 &&
                    loaded.state->pending[0].attempt == 1,
                    "encrypted recovery record did not survive reopen");
            NodeRuntime restarted("bathroom", 8);
            require(restarted.restore_recovery(*loaded.state, 0),
                    "new session could not restore persisted event");
            const auto retransmit = restarted.next_message(0);
            require(retransmit && retransmit->session_id == 7 &&
                    retransmit->sequence_number == motion->sequence,
                    "persisted in-flight event identity changed");
            store.fail_next_write = true;
            require(!reopened.save(restarted.recovery_snapshot()) &&
                    reopened.load().generation == 1,
                    "write failure replaced previous committed evidence");
            require(restarted.acknowledge(*motion, gs::AckClass::Durable),
                    "matching ACK did not retire restored evidence");
            require(reopened.save(restarted.recovery_snapshot()) &&
                    reopened.load().generation == 2 &&
                    reopened.load().state->pending.empty(),
                    "post-ACK empty state was not committed");
            require(!reopened.save(original.recovery_snapshot()) &&
                    reopened.load().generation == 2,
                    "older boot session replaced newer recovery state");
            NodeRuntime full("bathroom", 8);
            for (unsigned i = 0; i < 32; ++i)
                require(full.record(i < 28 ? EventKind::Motion : EventKind::DoorOpen,
                                    "Bathroom", i, 0).has_value(),
                        "capacity record setup failed");
            require(!full.record(EventKind::Motion, "Bathroom", 33, 0) &&
                    reopened.save(full.recovery_snapshot()) &&
                    store.bytes.size() <= 8192 &&
                    reopened.load().state->pending.size() == 32,
                    "32-event persistence boundary failed");
        }
        NodeRecoveryRepository foreign_hub(crypto, store, wrapping_key,
                                           "home-a", "hub-b", "bathroom");
        require(foreign_hub.load().status == NodeRecoveryLoadStatus::Corrupt,
                "foreign Hub opened bound recovery record");

        MemoryBlob fixture_store;
        NodeRuntime fixture_old("old-bedroom-node", 41);
        require(fixture_old.set_retirement_epoch(7) &&
                fixture_old.record(EventKind::Motion, "Bedroom", 120, 0, 0, 0,
                                   true, gs::SensorType::Pir).has_value(),
                "TEST_ONLY fixture event setup failed");
        NodeRecoveryRepository fixture_old_repo(
            crypto, fixture_store, wrapping_key, "old-test-home", "hub-old-test",
            "old-bedroom-node");
        require(fixture_old_repo.save(fixture_old.recovery_snapshot()),
                "TEST_ONLY old recovery snapshot did not persist");
        const auto fixture_prior = fixture_old_repo.load();
        const Bytes fixture_ciphertext = fixture_store.bytes;
        require(fixture_prior.status == NodeRecoveryLoadStatus::Ready &&
                fixture_prior.state && fixture_prior.state->pending.size() == 1 &&
                gs::node::target::gs117_fixture_recovery_is_disposable(
                    *fixture_prior.state),
                "owner-approved TEST_ONLY motion did not pass disposal preflight");
        NodeRecoveryRepository fixture_new_repo(
            crypto, fixture_store, wrapping_key, "new-test-home",
            "hub-e072a1d38d34", "bedroom");
        require(fixture_new_repo.load().status == NodeRecoveryLoadStatus::Corrupt,
                "new fixture Home unexpectedly opened prior Home recovery");
        gs::node::NodeRuntimeRecoveryState fresh_fixture_state;
        fresh_fixture_state.node_id = "bedroom";
        fresh_fixture_state.prior_boot_session = fixture_prior.state->prior_boot_session;
        fresh_fixture_state.report_generation = fixture_prior.state->report_generation;
        require(fixture_new_repo.initialize_after_gs117_fixture_data_retirement(
                    *fixture_prior.state, fresh_fixture_state, fixture_prior.generation,
                    fixture_ciphertext, "old-test-home", "hub-old-test"),
                "authorized empty fixture checkpoint did not replace the old Home-bound snapshot");
        const auto fixture_fresh = fixture_new_repo.load();
        require(fixture_fresh.status == NodeRecoveryLoadStatus::Ready &&
                fixture_fresh.generation == fixture_prior.generation + 1U &&
                fixture_fresh.state && fixture_fresh.state->pending.empty() &&
                fixture_fresh.state->retained.empty() &&
                fixture_fresh.state->retirement_epoch == 0 &&
                fixture_fresh.state->report_generation == fixture_prior.state->report_generation &&
                fixture_store.bytes != fixture_ciphertext &&
                fixture_new_repo.initialize_after_gs117_fixture_data_retirement(
                    *fixture_prior.state, fresh_fixture_state, fixture_prior.generation,
                    fixture_ciphertext, "old-test-home", "hub-old-test"),
                "fresh fixture checkpoint lost counters, generation, or interruption idempotency");

        MemoryBlob non_test_fixture_store;
        NodeRuntime non_test_fixture("old-bedroom-node", 51);
        require(non_test_fixture.record(EventKind::Motion, "Bedroom", 121, 0, 0, 0,
                                        false, gs::SensorType::Pir).has_value(),
                "non-test fixture record setup failed");
        NodeRecoveryRepository non_test_old_repo(
            crypto, non_test_fixture_store, wrapping_key, "old-test-home",
            "hub-old-test", "old-bedroom-node");
        require(non_test_old_repo.save(non_test_fixture.recovery_snapshot()),
                "non-test recovery snapshot did not persist");
        const auto non_test_prior = non_test_old_repo.load();
        const Bytes non_test_ciphertext = non_test_fixture_store.bytes;
        NodeRecoveryRepository non_test_new_repo(
            crypto, non_test_fixture_store, wrapping_key, "new-test-home",
            "hub-e072a1d38d34", "bedroom");
        gs::node::NodeRuntimeRecoveryState non_test_fresh_state;
        non_test_fresh_state.node_id = "bedroom";
        non_test_fresh_state.prior_boot_session = non_test_prior.state->prior_boot_session;
        non_test_fresh_state.report_generation = non_test_prior.state->report_generation;
        require(!gs::node::target::gs117_fixture_recovery_is_disposable(
                    *non_test_prior.state) &&
                !non_test_new_repo.initialize_after_gs117_fixture_data_retirement(
                    *non_test_prior.state, non_test_fresh_state,
                    non_test_prior.generation, non_test_ciphertext,
                    "old-test-home", "hub-old-test") &&
                non_test_fixture_store.bytes == non_test_ciphertext,
                "non-test event was retired by the TEST_ONLY fixture path");
        NodeRecoveryRepository wrong_fixture_hub(
            crypto, non_test_fixture_store, wrapping_key, "new-test-home",
            "hub-unregistered", "bedroom");
        require(!wrong_fixture_hub.initialize_after_gs117_fixture_data_retirement(
                    *non_test_prior.state, non_test_fresh_state,
                    non_test_prior.generation, non_test_ciphertext,
                    "old-test-home", "hub-old-test"),
                "unregistered Hub was accepted for fixture recovery rebind");
        Key32 wrong_key = wrapping_key;
        wrong_key[0] ^= 1;
        NodeRecoveryRepository wrong(crypto, store, wrong_key,
                                     "home-a", "hub-a", "bathroom");
        require(wrong.load().status == NodeRecoveryLoadStatus::Corrupt,
                "wrong wrapping key opened recovery record");
        auto tampered = store.bytes;
        store.bytes.back() ^= 1;
        NodeRecoveryRepository repo(crypto, store, wrapping_key,
                                    "home-a", "hub-a", "bathroom");
        require(repo.load().status == NodeRecoveryLoadStatus::Corrupt &&
                !repo.save(original.recovery_snapshot()),
                "tampered record was silently overwritten");
        store.bytes = tampered;
        store.read_error = true;
        require(repo.load().status == NodeRecoveryLoadStatus::IoError &&
                !repo.save(original.recovery_snapshot()),
                "read error allowed a new recovery commit");
        store.read_error = false;
        auto over_capacity = original.recovery_snapshot();
        over_capacity.pending.resize(33, over_capacity.pending.front());
        require(!repo.save(over_capacity), "over-capacity recovery state committed");
        MemoryBlob summary_store;
        NodeRuntime summary_node("bathroom", 11);
        const gs::DomainEvent::MotionAggregate aggregate{17, 200, 900};
        const auto summary = summary_node.record(EventKind::MotionSummary, "Bathroom",
            900, 0, 0, 0, false, gs::SensorType::Pir, 0, aggregate);
        require(summary.has_value(), "typed summary admission failed");
        NodeRecoveryRepository summary_repo(crypto, summary_store, wrapping_key,
                                            "home-a", "hub-a", "bathroom");
        require(summary_repo.save(summary_node.recovery_snapshot()),
                "typed summary was not encrypted and persisted");
        const auto summary_loaded = summary_repo.load();
        require(summary_loaded.status == NodeRecoveryLoadStatus::Ready &&
                summary_loaded.state && summary_loaded.state->retained.size() == 1 &&
                summary_loaded.state->retained[0].motion_aggregate &&
                summary_loaded.state->retained[0].motion_aggregate->additional_count == 17,
                "summary aggregate was not restored exactly");
        NodeRuntime summary_reboot("bathroom", 12);
        require(summary_reboot.restore_recovery(*summary_loaded.state, 1000) &&
                summary_reboot.acknowledge(*summary, gs::AckClass::Durable) &&
                summary_reboot.persisted() == 0,
                "summary identity did not survive restart and ACK retirement");
        MemoryBlob epoch_store;
        NodeRuntime epoch_node("bathroom", 21);
        require(epoch_node.record(EventKind::Motion, "Bedroom", 1, 0).has_value() &&
                epoch_node.set_retirement_epoch(9),
                "epoch recovery fixture did not admit pending motion");
        NodeRecoveryRepository epoch_repo(crypto, epoch_store, wrapping_key,
                                          "home-a", "hub-a", "bathroom");
        require(epoch_repo.save(epoch_node.recovery_snapshot()),
                "accepted Hub epoch was not persisted");
        const auto epoch_loaded = epoch_repo.load();
        NodeRuntime epoch_reboot("bathroom", 22);
        require(epoch_loaded.state && epoch_reboot.restore_recovery(*epoch_loaded.state, 0) &&
                epoch_reboot.recovery_snapshot().retirement_epoch == 9 &&
                epoch_reboot.pending() == 1,
                "normal reboot lost the accepted Hub epoch or pending EventKey");
        gs::transport::NodeRetirementReportV1 reboot_report;
        require(gs::transport::make_retirement_report(epoch_reboot.recovery_snapshot(),
                    reboot_report) && reboot_report.epoch == 9 &&
                reboot_report.pending_count == 1 &&
                reboot_report.pending[0].origin_session == 21,
                "reboot report did not include the full durable pending set");
        const auto old_recovery_ciphertext = epoch_store.bytes;
        NodeRecoveryRepository rebound_repo(crypto, epoch_store, wrapping_key,
                                            "home-a", "hub-new", "bathroom");
        require(rebound_repo.load().status == NodeRecoveryLoadStatus::Corrupt &&
                !rebound_repo.rebind_from_authenticated_previous(
                    *epoch_loaded.state, epoch_loaded.generation,
                    old_recovery_ciphertext, "home-other", "hub-a") &&
                !rebound_repo.rebind_from_authenticated_previous(
                    *epoch_loaded.state, epoch_loaded.generation,
                    Bytes{1, 2, 3}, "home-a", "hub-a") &&
                epoch_store.bytes == old_recovery_ciphertext,
                "invalid prior binding or ciphertext changed recovery storage");
        require(rebound_repo.rebind_from_authenticated_previous(
                    *epoch_loaded.state, epoch_loaded.generation,
                    old_recovery_ciphertext, "home-a", "hub-a"),
                "authenticated same-Home recovery rebind failed");
        const auto rebound = rebound_repo.load();
        require(rebound.status == NodeRecoveryLoadStatus::Ready && rebound.state &&
                rebound.generation == epoch_loaded.generation + 1 &&
                rebound.state->pending.size() == 1 &&
                rebound.state->retained.size() == 1 &&
                rebound.state->pending[0].event.key.session_id == 21 &&
                rebound.state->pending[0].event.key.sequence == 1 &&
                epoch_store.bytes != old_recovery_ciphertext,
                "rebind did not preserve the original pending EventKey and retry state");
        std::cout << "P2-PERSIST-NODE-RECOVERY HOST PASS encrypted bounded recovery\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "P2-PERSIST-NODE-RECOVERY HOST FAIL " << error.what() << '\n';
        return 1;
    }
}
