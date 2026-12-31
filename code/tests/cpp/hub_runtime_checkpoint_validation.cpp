// Reuse the established host flash adapter and exact event generator.
#define main prior_outbox_test_main
#include "hub_segmented_outbox_runtime_validation.cpp"
#undef main
#include "firmware/hub/runtime/hub_checkpoint_codec.hpp"
#include "firmware/hub/cloud_sync/cloud_sync.hpp"
#include "storage/runtime_state_store.hpp"
#ifndef GS_CHECKPOINT_EMBEDDED
#include "storage/rule_intent_record_codec.hpp"
#include "storage/rule_intent_ledger.hpp"
#include "storage/rule_intent_stream.hpp"
#endif
#include <atomic>
#include <chrono>
#include <fcntl.h>
#include <filesystem>
#include <future>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace {
class StateFiles : public gs::hub::storage::RuntimeStateFiles {
public:
    std::map<std::string,Bytes> files;
    std::string fail_replace;
    bool partial_append=false;
    bool corrupt_candidate_sync=false;
    std::string persist_then_fail;
    std::string fail_remove;
    std::string fail_read;
    bool halted=false;
    std::size_t writes=0;
    std::size_t reads=0;
    bool state_size(const char* n,bool& found,std::uint32_t& size) override {
        if(halted)return false;
        found=files.count(n);size=found?files[n].size():0;return true;
    }
    bool state_read(const char* n,std::uint32_t offset,std::uint8_t* out,std::size_t size) override {
        if(halted || fail_read==n || !files.count(n) || offset+size>files[n].size())return false;
        ++reads;
        std::copy_n(files[n].data()+offset,size,out);return true;
    }
    bool state_append_sync(const char* n,const Bytes& data) override {
        if(halted)return false;
        ++writes;
        const auto size=partial_append?data.size()/2:data.size();
        files[n].insert(files[n].end(),data.begin(),data.begin()+size);
        if(partial_append){partial_append=false;halted=true;return false;}
        return true;
    }
    bool state_replace(const char* n,const Bytes& data) override {
        if(halted)return false;
        if(fail_replace==n){halted=true;return false;}
        ++writes;files[n]=data;
        if(persist_then_fail==n){halted=true;return false;}
        return true;
    }
    bool state_truncate(const char* n,std::uint32_t size) override {
        if(halted || (files.count(n) && files[n].size()<size))return false;
        files[n].resize(size);return true;
    }
    bool state_capacity(std::uint64_t& total,std::uint64_t& used) override {
        total=capacity_bytes;used=0;
        for(const auto& file:files)used+=file.second.size();
        return used<=total;
    }
    bool state_remove(const char* n) override {
        if(halted || fail_remove==n){halted=true;return false;}
        files.erase(n);return true;
    }
    bool state_sync(const char* n) override {
        if(halted || !files.count(n))return false;
        if(corrupt_candidate_sync && (std::string(n)=="identity.a" ||
                                      std::string(n)=="identity.b")) {
            if(files[n].size()>8)files[n][8]^=0x40;
            corrupt_candidate_sync=false;
        }
        return true;
    }
    std::uint64_t capacity_bytes{4U*1024U*1024U};
};

class PosixStateFiles final : public gs::hub::storage::RuntimeStateFiles {
public:
    explicit PosixStateFiles(std::uint64_t capacity) : capacity_(capacity) {
        auto pattern=(std::filesystem::temp_directory_path()/"gs_identity_compaction_XXXXXX").string();
        const auto* created=::mkdtemp(pattern.data());
        if(created==nullptr)throw std::runtime_error("mkdtemp identity adapter");
        directory_=created;
    }
    ~PosixStateFiles() override { std::error_code error;std::filesystem::remove_all(directory_,error); }
    bool state_size(const char* name,bool& found,std::uint32_t& size) override {
        const auto path=path_for(name);if(path.empty())return false;
        struct stat info{};
        if(::stat(path.c_str(),&info)!=0){found=false;size=0;return errno==ENOENT;}
        if(info.st_size<0 || static_cast<std::uint64_t>(info.st_size)>UINT32_MAX)return false;
        found=true;size=static_cast<std::uint32_t>(info.st_size);return true;
    }
    bool state_read(const char* name,std::uint32_t offset,std::uint8_t* output,
                    std::size_t requested) override {
        const auto path=path_for(name);if(path.empty() || (requested && !output))return false;
        FILE* file=std::fopen(path.c_str(),"rb");if(!file)return false;
        const bool okay=std::fseek(file,static_cast<long>(offset),SEEK_SET)==0 &&
            std::fread(output,1,requested,file)==requested && std::ferror(file)==0;
        return std::fclose(file)==0 && okay;
    }
    bool state_append_sync(const char* name,const Bytes& data) override {
        const auto path=path_for(name);if(path.empty() || !can_add(data.size()))return false;
        FILE* file=std::fopen(path.c_str(),"ab");if(!file)return false;
        const bool okay=(data.empty() || std::fwrite(data.data(),1,data.size(),file)==data.size()) &&
            std::fflush(file)==0 && ::fsync(::fileno(file))==0;
        const bool closed=std::fclose(file)==0;update_peak();return okay && closed;
    }
    bool state_replace(const char* name,const Bytes& data) override {
        const auto path=path_for(name);if(path.empty() || !can_add(data.size()))return false;
        const auto temporary=path+".new";
        FILE* file=std::fopen(temporary.c_str(),"wb");if(!file)return false;
        const bool okay=(data.empty() || std::fwrite(data.data(),1,data.size(),file)==data.size()) &&
            std::fflush(file)==0 && ::fsync(::fileno(file))==0;
        const bool closed=std::fclose(file)==0;
        if(!okay || !closed || std::rename(temporary.c_str(),path.c_str())!=0)return false;
        const auto directory_fd=::open(directory_.c_str(),O_RDONLY);
        const bool synced=directory_fd>=0 && ::fsync(directory_fd)==0;
        if(directory_fd>=0)::close(directory_fd);
        update_peak();return synced;
    }
    bool state_truncate(const char* name,std::uint32_t size) override {
        const auto path=path_for(name);if(path.empty())return false;
        const auto fd=::open(path.c_str(),O_WRONLY);if(fd<0)return size==0 && errno==ENOENT;
        const bool okay=::ftruncate(fd,static_cast<off_t>(size))==0 && ::fsync(fd)==0;
        ::close(fd);return okay;
    }
    bool state_capacity(std::uint64_t& total,std::uint64_t& used) override {
        total=capacity_;used=file_bytes();update_peak();return used<=total;
    }
    bool state_remove(const char* name) override {
        const auto path=path_for(name);if(path.empty())return false;
        if(std::remove(path.c_str())==0 || errno==ENOENT){update_peak();return true;}
        return false;
    }
    bool state_sync(const char* name) override {
        const auto path=path_for(name);if(path.empty())return false;
        FILE* file=std::fopen(path.c_str(),"r+");if(!file)return false;
        const bool okay=::fsync(::fileno(file))==0;return std::fclose(file)==0 && okay;
    }
    std::uint64_t logical_file_bytes() const { return file_bytes(); }
    std::uint64_t allocated_file_bytes() const {
        std::uint64_t bytes=0;
        for(const auto& entry:std::filesystem::directory_iterator(directory_)) {
            struct stat info{};
            if(::stat(entry.path().c_str(),&info)==0 && info.st_blocks>0)
                bytes+=static_cast<std::uint64_t>(info.st_blocks)*512U;
        }
        return bytes;
    }
    std::uint64_t peak_logical_file_bytes() const { return peak_used_; }
private:
    std::string path_for(const char* name) const {
        const std::string leaf=name?name:"";
        if(leaf!="identity.log" && leaf!="identity.head" && leaf!="application.head" &&
           leaf!="identity.a" && leaf!="identity.b" && leaf!="intent.a" && leaf!="intent.b")return {};
        return directory_+"/"+leaf;
    }
    std::uint64_t file_bytes() const {
        std::uint64_t bytes=0;
        for(const auto& entry:std::filesystem::directory_iterator(directory_)) {
            std::error_code error;bytes+=std::filesystem::file_size(entry.path(),error);
            if(error)return UINT64_MAX;
        }
        return bytes;
    }
    bool can_add(std::uint64_t bytes) const {
        const auto used=file_bytes();return used<=capacity_ && bytes<=capacity_-used;
    }
    void update_peak() { peak_used_=std::max(peak_used_,file_bytes()); }
    std::string directory_;
    std::uint64_t capacity_{0},peak_used_{0};
};
using gs::hub::storage::RuntimeStateStore;

class FaultableBlobStore final : public gs::hub::durable::BlobStore {
public:
    bool read(const std::string& key, Bytes& value, bool& found) override {
        if (before_read) before_read();
        if (fail_all_reads || (fail_retirement_reads && key.rfind("ret", 0) == 0))
            return false;
        return backing.read(key, value, found);
    }
    bool write_immutable(const std::string& key, const Bytes& value) override {
        return backing.write_immutable(key, value);
    }
    bool replace(const std::string& key, const Bytes& value) override {
        return backing.replace(key, value);
    }
    bool erase_if_equals(const std::string& key, const Bytes& value) override {
        return backing.erase_if_equals(key, value);
    }
    gs::hub::durable::MemoryBlobStore backing;
    std::function<void()> before_read;
    bool fail_all_reads{false};
    bool fail_retirement_reads{false};
};

struct ReplayFenceReconcileFixture {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const gs::security::Key32 key{storage_key()};
    FaultableBlobStore blobs;
    MemorySegments segments{4U * 1024U * 1024U};
    StateFiles files;
    DurableEventOutbox outbox{segments, crypto, key};
    RuntimeStateStore runtime_state{files, crypto, key};
    OutboxJournalBackend backend{outbox};
    gs::hub::HubRuntime runtime{32, backend};
    gs::hub::durable::RetirementSnapshotRepository repository{blobs, crypto, key, 7};
    gs::hub::durable::DurableStore durable_store{blobs, crypto, key, 7};
    gs::hub::durable::RecoveryState selected_state;
    gs::hub::durable::RetirementSnapshot snapshot;
    gs::hub::durable::RetirementSnapshotReference reference;
    std::array<std::uint8_t, 32> binding_digest{};
    gs::security::Key32 report_hmac{};
    gs::transport::NodeRetirementReportV1 report;

    ReplayFenceReconcileFixture() {
        require(outbox.recover() == OutboxRecovery::Empty,
                "diagnostic fixture empty event outbox");
        require(runtime_state.recover(0), "diagnostic fixture runtime-state recovery");
        require(runtime_state.save_checkpoint(Bytes{0x47}, 0),
                "diagnostic fixture reducer checkpoint save");
        gs::hub::durable::RetirementSnapshot current;
        current.storage_epoch = 7;
        current.generation = 1;
        binding_digest.fill(0x44);
        report_hmac.fill(0x11);
        report.epoch = 7;
        report.generation = 1;
        report.current_origin_session = 10;
        report.durable_admission_highwater = 12;
        report.pending_count = 3;
        report.pending[0] = {10, 10};
        report.pending[1] = {10, 11};
        report.pending[2] = {10, 12};
        require(repository.apply_authenticated_report(current, binding_digest, 0, 3, 10,
                    report, report_hmac, snapshot) ==
                    gs::hub::durable::RetirementReportApply::Prepared,
                "diagnostic fixture production report preparation");
        require(repository.prepare_bank(snapshot, 0, reference),
                "diagnostic fixture retirement snapshot prepare");
        gs::hub::durable::Checkpoint checkpoint;
        checkpoint.storage_epoch = 7;
        checkpoint.generation = 1;
        checkpoint.report_snapshot = reference;
        require(durable_store.checkpoint(checkpoint),
                "diagnostic fixture selected checkpoint commit");
        require(durable_store.recover(selected_state) &&
                selected_state.checkpoint.report_snapshot.has_value(),
                "diagnostic fixture selected checkpoint recovery");
        runtime.bind_runtime_state(runtime_state);
    }
};

void fresh_owner_report_reconcile_test() {
    using namespace gs::hub::durable;
    using namespace gs::hub::storage;
    struct EmptyInventory final : StoreInventory {
        InventorySnapshot scan() override {
            InventorySnapshot snapshot;
            snapshot.status = InventoryStatus::Empty;
            return snapshot;
        }
    } inventory;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    FaultableBlobStore blobs;
    HubDurabilityOwner owner(blobs, inventory, crypto, key,
                             InstallationFreshness::FreshInstallation);
    require(owner.recover() == DurabilityOwnerState::Ready &&
            !owner.recovery_state()->checkpoint.report_snapshot,
            "fresh owner starts with no selected retirement report");
    RetirementSnapshot current;
    current.storage_epoch = 1;
    current.generation = 1;
    std::array<std::uint8_t, 32> binding_digest{};
    binding_digest.fill(0x44);
    gs::security::Key32 report_hmac{};
    report_hmac.fill(0x11);
    gs::transport::NodeRetirementReportV1 report;
    report.epoch = 1;
    report.generation = 1;
    report.current_origin_session = 10;
    report.durable_admission_highwater = 12;
    RetirementSnapshot candidate;
    auto* repository = owner.retirement_repository();
    require(repository->apply_authenticated_report(current, binding_digest, 0, 3, 10,
                report, report_hmac, candidate) == RetirementReportApply::Prepared,
            "authenticated first report prepares a retirement snapshot");
    RetirementSnapshotReference reference;
    require(repository->prepare_bank(candidate, 0, reference),
            "first report bank is authenticated and read back");
    RecoveryState before;
    auto* durable_store = owner.durable_store();
    require(durable_store->recover(before), "fresh selected checkpoint reload");
    auto next = before.checkpoint;
    next.generation = before.checkpoint_generation + 1;
    next.report_snapshot = reference;
    require(durable_store->checkpoint(next) &&
            !owner.recovery_state()->checkpoint.report_snapshot,
            "report checkpoint advances while owner's boot cache remains stale");

    MemorySegments segments(4U * 1024U * 1024U);
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "fresh report outbox initialized");
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0) && state.save_checkpoint(Bytes{0x47}, 0),
            "fresh report reducer checkpoint available");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    runtime.bind_durability_owner(owner);
    const auto reconciled = runtime.reconcile_replay_fence(
        *durable_store, *repository, state, 1, outbox);
    require(reconciled.succeeded() && owner.recovery_state()->checkpoint.report_snapshot &&
            owner.recovery_state()->checkpoint.report_snapshot->digest == reference.digest &&
            runtime.durable_admission_open(),
            "first in-boot report refreshes selected owner before fence binding");
    blobs.fail_all_reads = true;
    std::promise<void> refresh_started, resume_refresh, reader_started;
    auto started = refresh_started.get_future();
    auto resume = resume_refresh.get_future();
    std::once_flag pause_first_read;
    blobs.before_read = [&] {
        std::call_once(pause_first_read, [&] {
            refresh_started.set_value();
            resume.wait();
        });
    };
    auto reconciliation = std::async(std::launch::async, [&] {
        return runtime.reconcile_replay_fence(*durable_store, *repository, state, 1, outbox);
    });
    if (started.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
        resume_refresh.set_value();
        require(false, "owner reaches selected checkpoint refresh");
    }
    auto reader = std::async(std::launch::async, [&] {
        reader_started.set_value();
        return runtime.durable_admission_open();
    });
    reader_started.get_future().wait();
    const bool reader_waited = reader.wait_for(std::chrono::milliseconds(100)) ==
        std::future_status::timeout;
    resume_refresh.set_value();
    const auto failed = reconciliation.get();
    blobs.before_read = {};
    require(failed.stage == gs::hub::ReplayFenceReconcileStage::SelectedStateReload &&
            !reader.get() && reader_waited && !runtime.durable_admission_open(),
            "failed selected checkpoint refresh closes admission");
}

class ScriptedBackendTransport final : public gs::hub::CloudBackendTransport {
public:
    gs::hub::BackendCommitReply reply;
    std::size_t calls{0};
    gs::hub::BackendCommitReply submit(const gs::hub::BackendCommitRequest&) override {
        ++calls;
        return reply;
    }
};

class SparseOrdinalBackend final : public gs::hub::JournalEventBackend {
public:
    std::uint64_t highwater{0};
    std::vector<std::pair<std::uint64_t,gs::DomainEvent>> retained;
    bool healthy() const override { return true; }
    std::size_t size() const override { return static_cast<std::size_t>(highwater); }
#if defined(GS148_OLD_READER) && !defined(GS148_READER_COMMIT_HAS_PREPARED_RETRY)
    gs::hub::CommitResult commit(const gs::DomainEvent&) override {
#else
    gs::hub::CommitResult commit(const gs::DomainEvent&, bool) override {
#endif
        return gs::hub::CommitResult::StorageFault;
    }
    bool contains(const gs::EventKey& key) override {
        return std::any_of(retained.begin(),retained.end(),[&](const auto& row) {
            return row.second.key.str()==key.str();
        });
    }
    bool for_each(EventVisitor visitor,void* context) override {
        for(const auto& row:retained) if(!visitor(context,row.second)) return false;
        return true;
    }
    bool for_each_with_ordinal(OrdinalEventVisitor visitor,void* context) override {
        for(const auto& row:retained)
            if(!visitor(context,row.first,row.second)) return false;
        return true;
    }
};
gs::DomainEvent event(std::uint64_t sequence) {
    gs::DomainEvent e; e.key={"room1",42,sequence,"device-room1"};
    e.kind=gs::EventKind::Motion;e.location="bedroom";
    e.occurred_at=100+sequence;e.received_at=e.occurred_at;e.monotonic_ms=sequence*1000;
    return e;
}
#ifndef GS148_OLD_READER
static_assert(sizeof(gs::hub::CloudWorkerResult) <= 1536U,
              "three bounded CloudSync diagnostics must fit the worker result budget");
static_assert(sizeof(gs::hub::CloudWorkerSideChannelResult) <= 64U,
              "NodeHealth and rule decision results must stay compact");
#endif
void sensor_coverage_checkpoint_test() {
    gs::hub::HubRuntime runtime;
    runtime.authorize_node("room", 9, true);
    gs::hub::SensorCoverageEvidence evidence;
    evidence.state = gs::hub::SensorCoverageEvidenceState::Covered;
    evidence.reason = gs::hub::SensorCoverageReason::QualifiedSensing;
    evidence.source_generation = 9;
    evidence.report_sequence = 4;
    evidence.confirmed_at = 100;
    evidence.valid_until = 300;
    evidence.last_good_continuous_since_at = 80;
    require(runtime.observe_authenticated_sensor_evidence("room", 9, evidence),
            "current authorized Node evidence accepted");
    evidence.state = gs::hub::SensorCoverageEvidenceState::Fault;
    evidence.reason = gs::hub::SensorCoverageReason::SensorFault;
    evidence.report_sequence = 5;
    evidence.confirmed_at = 200;
    evidence.valid_until = 0;
    require(runtime.observe_authenticated_sensor_evidence("room", 9, evidence),
            "new fault supersedes prior good evidence");
    Bytes checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(runtime, checkpoint) &&
            checkpoint.size() >= 4 &&
            (static_cast<std::uint32_t>(checkpoint[0]) |
             (static_cast<std::uint32_t>(checkpoint[1]) << 8U) |
             (static_cast<std::uint32_t>(checkpoint[2]) << 16U) |
             (static_cast<std::uint32_t>(checkpoint[3]) << 24U)) & 0x800U,
            "sensor evidence uses its independent checkpoint extension bit");

    gs::hub::HubRuntime recovered;
    require(gs::hub::HubCheckpointCodec::restore(recovered, checkpoint) &&
            recovered.sensor_coverage(200) == gs::CoverageState::Fault &&
            recovered.sensor_coverage(1000) == gs::CoverageState::Fault,
            "selected restart state preserves an unresolved fault");
    const auto retained = recovered.sensor_coverage_evidence("room");
    require(retained && retained->source_generation == 9 &&
            retained->report_sequence == 5 && retained->last_good_continuous_since_at == 80 &&
            retained->last_good_valid_until == 300,
            "restart retains source ordering and exact last-good history");
    require(!recovered.observe_authenticated_sensor_evidence("room", 9,
                gs::hub::SensorCoverageEvidence{}),
            "unregistered post-restart transport cannot mutate sensing evidence");
    runtime.authorize_node("room", 10, true);
    const auto fenced_fault = runtime.sensor_coverage_evidence("room");
    require(runtime.sensor_coverage(1000) == gs::CoverageState::Fault && fenced_fault &&
            fenced_fault->source_generation == 10 && fenced_fault->report_sequence == 0,
            "new session cannot clear a fault before its first qualified recovery report");
    Bytes fault_checkpoint;
    gs::hub::HubRuntime fault_recovered;
    const bool fault_restored = gs::hub::HubCheckpointCodec::encode(runtime, fault_checkpoint) &&
        gs::hub::HubCheckpointCodec::restore(fault_recovered, fault_checkpoint);
    const auto restored_fault = fault_recovered.sensor_coverage_evidence("room");
    require(fault_restored && fault_recovered.sensor_coverage(1000) == gs::CoverageState::Fault &&
            restored_fault && restored_fault->source_generation == 10 &&
            restored_fault->report_sequence == 0,
            "selected checkpoint preserves a fault fenced into the replacement generation");
    gs::hub::SensorCoverageEvidence unknown_time;
    unknown_time.source_generation = 10; unknown_time.report_sequence = 1;
    unknown_time.state = gs::hub::SensorCoverageEvidenceState::Covered;
    unknown_time.reason = gs::hub::SensorCoverageReason::QualifiedSensing;
    require(runtime.observe_authenticated_sensor_evidence("room", 10, unknown_time),
        "fresh local recovery can have unknown UTC");
    Bytes unknown_checkpoint;
    gs::hub::HubRuntime unknown_recovered;
    require(gs::hub::HubCheckpointCodec::encode(runtime, unknown_checkpoint) &&
        gs::hub::HubCheckpointCodec::restore(unknown_recovered, unknown_checkpoint),
        "checkpoint round-trips independently qualified sensing with unknown UTC");
    const auto unknown = unknown_recovered.sensor_coverage_evidence("room");
    require(unknown && unknown->state == gs::hub::SensorCoverageEvidenceState::Covered &&
        unknown->confirmed_at == 0 && unknown->last_good_continuous_since_at == 80 &&
        unknown_recovered.sensor_coverage(1000) == gs::CoverageState::Unknown,
        "restart preserves local state without inventing absolute absence coverage");

    gs::hub::HubRuntime interval_runtime;
    interval_runtime.authorize_node("room", 11, true);
    gs::hub::SensorCoverageEvidence interval;
    interval.state = gs::hub::SensorCoverageEvidenceState::Covered;
    interval.reason = gs::hub::SensorCoverageReason::QualifiedSensing;
    interval.source_generation = 11;
    interval.report_sequence = 1;
    interval.confirmed_at = 100;
    interval.valid_until = 300;
    interval.last_good_continuous_since_at = 80;
    require(interval_runtime.observe_authenticated_sensor_evidence("room", 11, interval),
        "whole-window fixture admits its source interval");
    Bytes interval_checkpoint;
    gs::hub::HubRuntime interval_recovered;
    require(gs::hub::HubCheckpointCodec::encode(interval_runtime, interval_checkpoint) &&
        gs::hub::HubCheckpointCodec::restore(interval_recovered, interval_checkpoint) &&
        interval_recovered.sensor_coverage_evidence("room") &&
        interval_recovered.sensor_coverage_evidence("room")->last_good_continuous_since_at == 80,
        "existing 0x800 checkpoint layout preserves the interval start across restart");

}

void checkpoint_tests() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U); StateFiles files;
    DurableEventOutbox outbox(segments,crypto,key);
    require(outbox.recover()==OutboxRecovery::Empty,"empty outbox");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore state(files,crypto,key);
    gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);
    runtime.authorize_node("room1",1,true);
    require(state.recover(0),"state empty recover");
    Bytes init;require(gs::hub::HubCheckpointCodec::encode(runtime,init),"initial codec");
    require(state.save_checkpoint(init,0),"initial checkpoint save");
    require(runtime.restore_from_journal(),"fresh checkpoint initialized");
    gs::RoutineConfig window;window.window_id="morning";window.start_at=1;window.end_at=5000;window.grace_end_at=5100;
    runtime.start_window(window,gs::HomeMode::Home);
    runtime.start_activity_monitor(1);
    for(std::uint64_t seq: {1ULL,3ULL,10ULL}) {
        auto e=event(seq); runtime.authorize_node(e.key.source_id,e.key.session_id,true);
        require(runtime.radio_callback(e),"event authorized");
        const auto result=runtime.run_state_once(100);
        require(result && result->ack==gs::AckClass::Durable,"ACK after checkpoint and identity");
    }
    Bytes uninterrupted;
    require(gs::hub::HubCheckpointCodec::encode(runtime,uninterrupted),"snapshot encoded");
    // Interrupted checkpoint after both event and identity publication.
    auto e=event(11);runtime.authorize_node(e.key.source_id,e.key.session_id,true);
    require(runtime.radio_callback(e),"tail event queued");
    files.fail_replace="application.head";
    const auto result=runtime.run_state_once(101);
    require(result && result->ack==gs::AckClass::Rejected && !runtime.durable_admission_open(),"checkpoint failure no ACK");
    Bytes expected;require(gs::hub::HubCheckpointCodec::encode(runtime,expected),"expected tail state");
    files.halted=false;files.fail_replace.clear();
    RuntimeStateStore recovered(files,crypto,key);
    gs::hub::HubRuntime restarted(32,backend);restarted.bind_runtime_state(recovered);
    require(restarted.restore_from_journal(),"checkpoint plus streaming tail replay");
    Bytes actual;require(gs::hub::HubCheckpointCodec::encode(restarted,actual)&&actual==expected,"checkpoint replay equivalence");
    restarted.authorize_node(e.key.source_id,e.key.session_id,true);
    require(restarted.radio_callback(e),"lost ACK retry queues");
    const auto retry=restarted.run_state_once(999);
    require(retry && retry->ack==gs::AckClass::Durable && !retry->state_changed && retry->rule_signals.empty(),"no repeated reducer/notification effects");
    bool found=false;require(recovered.contains_identity(e.key,found)&&found,"independent identity exact");
    auto forged=e.key;forged.physical_device_id="other-owner";
    require(recovered.contains_identity(forged,found)&&!found,"physical owner scoped");
    forged=e.key;forged.session_id++;
    require(recovered.contains_identity(forged,found)&&!found,"origin session scoped");
    forged=e.key;forged.sequence=2;
    require(recovered.contains_identity(forged,found)&&!found,"sequence gap is not watermark");
    require(!restarted.node_online(e.key.source_id,1),"old boot monotonic lease not live");
    const auto writes=files.writes;require(restarted.checkpoint_state(),"unchanged checkpoint valid");
    require(files.writes==writes,"unchanged state no extra flash write");
    const auto good=files.files;
    files.files["application.head"][42]^=1;
    RuntimeStateStore corrupt(files,crypto,key);
    gs::hub::HubRuntime bad(32,backend);bad.bind_runtime_state(corrupt);
    require(!bad.restore_from_journal()&&!bad.durable_admission_open(),"corrupt checkpoint fails closed");
    files.files=good;files.files.erase("application.head");
    RuntimeStateStore missing(files,crypto,key);require(!missing.recover(4),"missing checkpoint fails closed");
    files.files=good;files.files["identity.log"][50]^=1;
    RuntimeStateStore broken_identity(files,crypto,key);require(!broken_identity.recover(4),"corrupt identity fails closed");
    files.files=good;
    RuntimeStateStore standalone(files,crypto,key);
    require(standalone.recover(4),"identity-only adapter restores without body IO");
    auto conflict=event(11);conflict.kind=gs::EventKind::DoorOpen;
    require(!standalone.verify_event_identity(conflict,4),"conflicting immutable payload rejected");
    std::cout<<"checkpoint_bytes="<<recovered.checkpoint_bytes()<<" identity_bytes="<<recovered.identity_bytes()<<" records=4\n";
}

#ifndef GS148_OLD_READER
void rule_decision_intent_crash_replay_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty,
            "rule decision fixture starts with empty durable outbox");
    OutboxJournalBackend backend(outbox);
    const gs::hub::CloudAuthorityBinding binding{"home-rule-test", "hub-rule-test", 7};
    const auto fixture = [&](std::uint64_t sequence) {
        auto value = event(sequence);
        value.kind = gs::EventKind::DoorOpen;
        value.sensor_type = gs::SensorType::Reed;
        value.location = "front-door";
        value.occurred_at = 1000;
        value.received_at = 1000;
        return value;
    };
    {
        RuntimeStateStore state(files, crypto, key);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "rule decision initial checkpoint restored");
        runtime.authorize_node("room1", 42, true);
        require(runtime.configure_home_activity(gs::ActivityRuleConfig{},
                    gs::HomeMode::Home, binding),
                "signed Home/epoch rule configuration checkpoints with reducer");
        runtime.start_activity_monitor(1);
        auto door_open = fixture(1);
        require(runtime.radio_callback(door_open), "rule event admitted through HubRuntime");
        // Fail only the reducer checkpoint, after the identity row and event
        // body have committed. The node must not receive a durable ACK yet.
        files.fail_replace = "application.head";
        const auto processed = runtime.run_state_once(120, &binding);
        require(processed && processed->ack == gs::AckClass::Rejected,
                "checkpoint interruption prevents application ACK");
    }
    files.halted = false;
    files.fail_replace.clear();
    RuntimeStateStore recovered_state(files, crypto, key);
    gs::hub::HubRuntime recovered(32, backend);
    recovered.bind_runtime_state(recovered_state);
    require(recovered.restore_from_journal(),
            "replay rebuilds reducer and pending publication intent from original identity context");
    const auto pending = recovered.pending_hub_rule_decisions();
    require(pending.size() == 1 && pending.front().origin_bound() &&
            pending.front().origin_binding() == binding &&
            pending.front().decision.kind == gs::RuleSignalKind::UnexpectedDoorOpen &&
            pending.front().source_event_key == fixture(1).key.str(),
            "replayed rule decision is bound to original Home/epoch and source EventKey");
    const gs::hub::HubRuleDecisionReceipt wrong_epoch{
        pending.front().decision_id(), binding.home_id, binding.hub_device_id, 8};
    require(!recovered.acknowledge_hub_rule_decision(wrong_epoch) &&
            recovered.pending_hub_rule_decisions().size() == 1,
            "receipt from a different ownership epoch cannot retire pending decision");
    const gs::hub::CloudAuthorityBinding transferred_binding{
        binding.home_id, binding.hub_device_id, binding.ownership_epoch + 1};
    gs::ActivityRuleConfig transferred_rules;
    transferred_rules.daytime_inactivity_enabled = true;
    transferred_rules.daytime_start_minute = 0;
    transferred_rules.daytime_end_minute = 1440;
    transferred_rules.daytime_inactivity_seconds = 1;
    require(recovered.configure_home_activity(transferred_rules,
                gs::HomeMode::Home, transferred_binding) &&
            !recovered.activity_state().monitoring_started_at &&
            !recovered.activity_state().door_opened_at &&
            recovered.pending_hub_rule_decisions().size() == 1 &&
            recovered.pending_hub_rule_decisions().front().origin_binding() == binding,
            "ownership-epoch change resets reducer state and retains old intent under old authority");
    RuntimeStateStore transferred_state(files, crypto, key);
    gs::hub::HubRuntime transferred(32, backend);
    transferred.bind_runtime_state(transferred_state);
    require(transferred.restore_from_journal(),
            "transferred rule authority and reducer reset survive restart");
    transferred.start_activity_monitor(500);
    transferred.authorize_node("room1", 42, true);
    auto stale_epoch_event = fixture(2);
    require(transferred.radio_callback(stale_epoch_event),
            "stale-epoch event remains durably admitted for local evidence");
    const auto stale_result = transferred.run_state_once(120, &binding);
    require(stale_result && stale_result->ack == gs::AckClass::Durable &&
            stale_result->rule_signals.empty() &&
            transferred.pending_hub_rule_decisions().size() == 1 &&
            !transferred.activity_state().door_opened_at,
            "stale Home epoch cannot advance or publish deterministic rule state");
    auto uncertain_time_event = fixture(3);
    uncertain_time_event.occurred_at = 1500;
    uncertain_time_event.received_at = 1500;
    require(transferred.radio_callback(uncertain_time_event),
            "event is durably accepted when trusted clock is unavailable");
    const auto uncertain_result = transferred.run_state_once(std::nullopt, nullptr);
    require(uncertain_result && uncertain_result->ack == gs::AckClass::Durable &&
            transferred.activity_state().last_activity_at == 1500 &&
            !transferred.activity_state().last_activity_time_trusted &&
            transferred.pending_hub_rule_decisions().size() == 1,
            "clock-uncertain event preserves chronology without trusted timer authority");
    require(transferred.activity_timers(1502, 120, true, &transferred_binding).empty() &&
            transferred.pending_hub_rule_decisions().size() == 1,
            "untrusted activity timestamp cannot create an inactivity concern after clock recovery");
    auto current_epoch_event = fixture(4);
    current_epoch_event.occurred_at = 3000;
    current_epoch_event.received_at = 3000;
    require(transferred.radio_callback(current_epoch_event),
            "current-epoch event admitted");
    const auto current_result = transferred.run_state_once(120, &transferred_binding);
    require(current_result && current_result->ack == gs::AckClass::Durable &&
            transferred.pending_hub_rule_decisions().size() == 2 &&
            transferred.pending_hub_rule_decisions().back().origin_binding() ==
                transferred_binding,
            "current-epoch event creates a separately bound Hub decision");
    const gs::hub::HubRuleDecisionReceipt committed{
        pending.front().decision_id(), binding.home_id, binding.hub_device_id,
        binding.ownership_epoch};
    require(transferred.acknowledge_hub_rule_decision(committed) &&
            transferred.pending_hub_rule_decisions().size() == 1,
            "exact backend COMMITTED receipt atomically retires checkpointed intent");
    RuntimeStateStore final_state(files, crypto, key);
    gs::hub::HubRuntime final_runtime(32, backend);
    final_runtime.bind_runtime_state(final_state);
    require(final_runtime.restore_from_journal() &&
            final_runtime.pending_hub_rule_decisions().size() == 1 &&
            final_runtime.pending_hub_rule_decisions().front().origin_binding() ==
                transferred_binding,
            "retired old intent stays retired while the new-epoch decision survives restart");
    const auto current_pending = final_runtime.pending_hub_rule_decisions();
    const auto& current_intent = current_pending.front();
    require(final_runtime.acknowledge_hub_rule_decision({current_intent.decision_id(),
                transferred_binding.home_id, transferred_binding.hub_device_id,
                transferred_binding.ownership_epoch}) &&
            final_runtime.pending_hub_rule_decisions().empty(),
            "new authority can retire only its exact committed decision");
}
#endif
#ifndef GS148_OLD_READER
void configured_activity_checkpoint_extension_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty,
            "configured activity checkpoint fixture starts empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    require(runtime.configure_home_activity(gs::ActivityRuleConfig{}, gs::HomeMode::Home),
            "unbound Home rule configuration accepted for local deterministic evaluation");
    auto unbounded_reset = gs::ActivityRuleConfig{};
    ++unbounded_reset.door_open_timeout_seconds;
    require(!runtime.configure_home_activity(unbounded_reset, gs::HomeMode::Home) &&
            runtime.configure_home_activity(gs::ActivityRuleConfig{}, gs::HomeMode::Paused),
            "legacy unbound API cannot reset policy repeatedly and still accepts immediate mode control");
    gs::security::Bytes encoded;
    require(gs::hub::HubCheckpointCodec::encode(runtime, encoded) && encoded.size() >= 4 &&
            encoded[0] == 3 && encoded[1] == 0 && encoded[2] == 0 && encoded[3] == 0,
            "explicitly configured activity state uses the extended checkpoint schema");
    gs::hub::HubRuntime recovered(32, backend);
    require(gs::hub::HubCheckpointCodec::restore(recovered, encoded),
            "extended configured activity checkpoint restores");
    runtime.start_activity_monitor(1000);
    require(gs::hub::HubCheckpointCodec::encode(runtime, encoded) &&
            gs::hub::HubCheckpointCodec::restore(recovered, encoded) &&
            recovered.activity_state().monitoring_started_at == 1000,
            "monitor anchor survives the selected checkpoint");
    recovered.start_activity_monitor(2000);
    require(recovered.activity_state().monitoring_started_at == 1000,
            "rebooted monitor start cannot create a fresh timer anchor");
    gs::security::Bytes reencoded;
    require(gs::hub::HubCheckpointCodec::encode(recovered, reencoded) &&
            reencoded.size() >= 4 && reencoded[0] == 3 && reencoded[1] == 0 &&
            reencoded[2] == 0 && reencoded[3] == 0,
            "configured-rule schema remains extended after restart without a pending intent");
}
void configurable_morning_checkpoint_test() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty,
            "configurable morning checkpoint fixture starts empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    gs::ActivityRuleConfig policy;
    policy.morning_steps = {{"bedroom", true, true}, {"bathroom", true, true},
                            {"pooja", true, false}};
    require(runtime.configure_home_activity(policy, gs::HomeMode::Home),
            "generic morning policy applies to runtime");
    runtime.authorize_node("room1", 42, false);
    auto first = event(1);
    first.location = "bedroom";
    first.occurred_at = 7 * 3600;
    first.received_at = first.occurred_at;
    require(runtime.radio_callback(first) && runtime.run_state_once(7 * 60),
            "first configured required location commits");
    require(runtime.activity_state().morning_seen_locations == std::vector<std::string>{"bedroom"},
            "partial generic morning progress is retained before checkpoint");
    gs::security::Bytes encoded;
    require(gs::hub::HubCheckpointCodec::encode(runtime, encoded) && encoded.size() >= 4 &&
            encoded[0] == 4 && encoded[1] == 0 && encoded[2] == 0 && encoded[3] == 0,
            "generic morning policy uses the additive checkpoint v4 extension");

    gs::hub::HubRuntime recovered(32, backend);
    require(gs::hub::HubCheckpointCodec::restore(recovered, encoded),
            "generic morning policy and partial progress restore");
    require(recovered.activity_state().morning_seen_locations == std::vector<std::string>{"bedroom"},
            "checkpoint preserves completed required steps across restart");
    recovered.authorize_node("room1", 42, false);
    auto second = event(2);
    second.location = "bathroom";
    second.occurred_at = 7 * 3600 + 10;
    second.received_at = second.occurred_at;
    require(recovered.radio_callback(second), "second configured location admitted after restart");
    const auto completed = recovered.run_state_once(7 * 60 + 1);
    require(completed && completed->rule_signals.size() == 1 &&
            completed->rule_signals.front().kind == gs::RuleSignalKind::MorningRoutineCompleted,
            "restored required progress completes through the configured Hub rule");

    const gs::hub::CloudAuthorityBinding binding{"home-1", "hub-1", 7};
    gs::hub::HubRuntime versioned(32, backend);
    require(versioned.configure_home_activity(policy, gs::HomeMode::Home, binding, 4),
            "authenticated household policy version is applied");
    gs::security::Bytes versioned_checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(versioned, versioned_checkpoint) &&
            versioned_checkpoint.size() >= 4 && versioned_checkpoint[0] == 5,
            "authenticated household version uses checkpoint v5");
    gs::hub::HubRuntime versioned_recovered(32, backend);
    require(gs::hub::HubCheckpointCodec::restore(versioned_recovered, versioned_checkpoint) &&
            versioned_recovered.applied_home_configuration_version() == 4 &&
            versioned_recovered.home_activity_configuration_matches(
                policy, gs::HomeMode::Home, binding, 4),
            "policy and exact applied version recover together");
    require(versioned_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 4),
            "exact same authenticated version is idempotent");
    require(!versioned_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 3),
            "stale desired policy version is rejected");
    auto conflicting_same_version = policy;
    conflicting_same_version.morning_steps[0].required = false;
    require(!versioned_recovered.configure_home_activity(
                conflicting_same_version, gs::HomeMode::Home, binding, 4),
            "same version with different policy content is rejected");
    require(versioned_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 5) &&
            versioned_recovered.applied_home_configuration_version() == 5,
            "new authenticated policy version advances monotonically");
    auto reset_rules = policy;
    ++reset_rules.door_open_timeout_seconds;
    require(!versioned_recovered.configure_home_activity(
                reset_rules, gs::HomeMode::Home, binding, 6) &&
            versioned_recovered.applied_home_configuration_version() == 5,
            "legacy versioned entry cannot bypass the trusted-day reset budget");
    gs::HomeConfig reset_policy;
    reset_policy.version = 6;
    reset_policy.home_id = binding.home_id;
    reset_policy.timezone = "Etc/UTC";
    reset_policy.mode = gs::HomeMode::Home;
    reset_policy.morning.enabled = false;
    reset_policy.activity_rules = reset_rules;
    constexpr gs::EpochSeconds reset_utc = static_cast<gs::EpochSeconds>(20000) * 86400 + 3600;
    require(versioned_recovered.apply_daily_home_policy(reset_policy, binding, reset_utc),
            "semantic rule revision applies through the shared daily policy owner");
    auto second_reset_policy = reset_policy;
    second_reset_policy.version = 7;
    ++second_reset_policy.activity_rules.daytime_inactivity_seconds;
    require(!versioned_recovered.apply_daily_home_policy(second_reset_policy, binding,
                reset_utc + 3600) &&
            versioned_recovered.applied_home_configuration_version() == 6,
            "a different rule cannot consume a second same-day Home reset");

    MemorySegments timezone_segments(4U * 1024U * 1024U);
    DurableEventOutbox timezone_outbox(timezone_segments, crypto, key);
    require(timezone_outbox.recover() == OutboxRecovery::Empty,
            "timezone policy fixture starts with an independent empty outbox");
    OutboxJournalBackend timezone_backend(timezone_outbox);
    gs::hub::HubRuntime timezone_versioned(32, timezone_backend);
    require(timezone_versioned.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 6, "Asia/Kolkata"),
            "authenticated household timezone applies with policy version");
    timezone_versioned.authorize_node("room1", 42, false);
    auto timezone_first = event(3);
    timezone_first.location = "bedroom";
    timezone_first.occurred_at = 7 * 3600;
    timezone_first.received_at = timezone_first.occurred_at;
    require(timezone_versioned.radio_callback(timezone_first),
            "timezone fixture admits a fresh source event");
    require(timezone_versioned.run_state_once(7 * 60, &binding).has_value(),
            "timezone fixture applies the fresh source event");
    require(timezone_versioned.activity_state().morning_seen_locations ==
                std::vector<std::string>{"bedroom"},
            "timezone fixture retains an active source-backed morning episode");
    gs::security::Bytes timezone_checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(timezone_versioned, timezone_checkpoint) &&
            timezone_checkpoint.size() >= 4 && timezone_checkpoint[0] == 6,
            "timezone-bound household policy uses checkpoint v6");
    gs::hub::HubRuntime timezone_recovered(32, timezone_backend);
    require(gs::hub::HubCheckpointCodec::restore(timezone_recovered, timezone_checkpoint) &&
            timezone_recovered.applied_home_configuration_version() == 6 &&
            timezone_recovered.applied_home_timezone() == "Asia/Kolkata" &&
            timezone_recovered.home_activity_configuration_matches(
                policy, gs::HomeMode::Home, binding, 6, "Asia/Kolkata"),
            "applied timezone and policy version recover together");
    require(!timezone_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 6, "Etc/UTC"),
            "same version cannot change its applied timezone");
    require(timezone_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 7, "Etc/UTC") &&
            timezone_recovered.applied_home_timezone() == "Etc/UTC" &&
            timezone_recovered.activity_state().morning_seen_locations ==
                std::vector<std::string>{"bedroom"},
            "timezone-only revision advances policy without rearming selected evidence");

    gs::hub::HubRuntime daily(32, timezone_backend);
    constexpr gs::EpochSeconds daily_utc = static_cast<gs::EpochSeconds>(20000) * 86400;
    require(daily.configure_home_activity(policy, gs::HomeMode::Home,
                                          binding, 9, "Etc/UTC"),
            "daily Morning-Check fixture has authenticated Home policy");
    gs::RoutineConfig daily_window;
    daily_window.start_at = daily_utc + 100;
    daily_window.end_at = daily_utc + 200;
    daily_window.grace_end_at = daily_utc + 230;
    auto unbudgeted_rules = policy;
    ++unbudgeted_rules.daytime_inactivity_seconds;
    daily.configure_activity_rules(unbudgeted_rules);
    require(daily.home_activity_configuration_matches(policy, gs::HomeMode::Home,
                binding, 9, "Etc/UTC") &&
            !daily.start_window(daily_window, gs::HomeMode::Home) &&
            daily.routine_state().window_id.empty(),
            "legacy setters cannot unbind or mint episodes for an authenticated Home");
    require(daily.start_daily_morning_window(daily_window, gs::HomeMode::Home,
                                             binding, 20000, daily_utc + 100),
            "trusted first local day selects an authenticated Morning-Check");
    const auto selected_daily_id = daily.routine_state().window_id;
    require(selected_daily_id.find("morning-check:") == 0 &&
            selected_daily_id.find(":20000:9") != std::string::npos &&
            daily.start_daily_morning_window(daily_window, gs::HomeMode::Home,
                                             binding, 20000, daily_utc + 120) &&
            daily.routine_state().window_id == selected_daily_id,
            "same-day retry preserves the original selected identity and version");
    auto changed_window = daily_window;
    changed_window.grace_end_at = daily_utc + 240;
    require(!daily.start_daily_morning_window(changed_window, gs::HomeMode::Home,
                                              binding, 20000, daily_utc + 150) &&
            daily.routine_state().window_id == selected_daily_id,
            "changed same-day schedule cannot create another logical window");
    require(!daily.start_daily_morning_window(daily_window, gs::HomeMode::Home,
                binding, 20001, daily_utc + 200) &&
            daily.routine_state().window_id == selected_daily_id,
            "caller cannot pair a future local day with an earlier trusted clock");
    gs::security::Bytes daily_checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(daily, daily_checkpoint),
            "selected daily identity is checkpoint-encodable");
    gs::hub::HubRuntime daily_recovered(32, timezone_backend);
    require(gs::hub::HubCheckpointCodec::restore(daily_recovered, daily_checkpoint) &&
            daily_recovered.routine_state().window_id == selected_daily_id &&
            !daily_recovered.start_daily_morning_window(daily_window,
                gs::HomeMode::Home, binding, 19999, daily_utc - 1),
            "recovery and clock rollback preserve the selected local-day floor");
    const gs::hub::CloudAuthorityBinding wrong_epoch{
        binding.home_id, binding.hub_device_id, binding.ownership_epoch + 1};
    require(!daily_recovered.start_daily_morning_window(daily_window,
                gs::HomeMode::Home, wrong_epoch, 20001, daily_utc + 86400 + 1) &&
            daily_recovered.routine_state().window_id == selected_daily_id,
            "changed Home epoch cannot inherit the selected window");
    require(daily_recovered.configure_home_activity(
                policy, gs::HomeMode::Home, binding, 10, "Etc/UTC") &&
            daily_recovered.start_daily_morning_window(daily_window,
                gs::HomeMode::Home, binding, 20000, daily_utc + 150) &&
            daily_recovered.routine_state().window_id == selected_daily_id,
            "same-day policy-version advance retains the original episode");
    auto next_daily_window = daily_window;
    next_daily_window.start_at += 86400;
    next_daily_window.end_at += 86400;
    next_daily_window.grace_end_at += 86400;
    require(daily_recovered.start_daily_morning_window(next_daily_window,
                gs::HomeMode::Home, binding, 20001, daily_utc + 86400 + 250) &&
            daily_recovered.routine_state().window_id != selected_daily_id &&
            daily_recovered.routine_state().window_id.find(":20001:10") !=
                std::string::npos &&
            !daily_recovered.start_daily_morning_window(daily_window,
                gs::HomeMode::Home, binding, 20000, daily_utc + 200),
            "next trusted local day opens once and rejects a late old day");

    gs::hub::HubRuntime long_grace(32, timezone_backend);
    require(long_grace.configure_home_activity(policy, gs::HomeMode::Home,
            binding, 11, "Etc/UTC"), "long-grace window has authenticated policy");
    auto extended_window = daily_window;
    extended_window.grace_end_at = daily_utc + 172800;
    require(long_grace.start_daily_morning_window(extended_window, gs::HomeMode::Home,
                binding, 20000, daily_utc + 100),
            "long-grace first daily identity is selected");
    auto cross_day_window = extended_window;
    cross_day_window.start_at += 86400;
    cross_day_window.end_at += 86400;
    cross_day_window.grace_end_at += 86400;
    const auto long_grace_id = long_grace.routine_state().window_id;
    require(!long_grace.start_daily_morning_window(cross_day_window, gs::HomeMode::Home,
                binding, 20001, daily_utc + 86400 + 100) &&
            long_grace.routine_state().window_id == long_grace_id,
            "a later daily window cannot replace an unresolved earlier grace period");
}
void rule_intent_field_codec_test() {
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    const gs::EventKey key{std::string(24, 'n'), maximum, maximum,
                           std::string(64, 'p')};
    require(key.str().size() == 138,
            "registered physical EventKey attains its source-path length bound");
    gs::hub::HubRuleDecisionIntent source;
    source.decision = {gs::RuleSignalKind::MorningRoutineCompleted,
        gs::RuleTone::Expected, "morning-complete:" + key.str(),
        "configured_ordered_sequence_complete", 0, true, false};
    source.decided_at = 1;
    source.source_event_key = key.str();
    source.origin_home_id = std::string(64, 'h');
    source.origin_hub_device_id = std::string(64, 'u');
    source.origin_ownership_epoch = 1;
    gs::security::Bytes source_bytes;
    require(gs::hub::HubCheckpointCodec::encode_intent(source, source_bytes) &&
            source_bytes.size() == 511 && source_bytes.size() + 41 == 552,
            "current source-backed intent attains 552 framed bytes");
    gs::hub::HubRuleDecisionIntent decoded;
    require(gs::hub::HubCheckpointCodec::decode_intent(source_bytes, decoded) &&
            decoded.decision_id() == source.decision_id() &&
            decoded.source_event_key == source.source_event_key &&
            decoded.origin_binding() == source.origin_binding() &&
            decoded.decision.reason == source.decision.reason,
            "single-intent codec preserves exact selected identity and payload");
    auto trailing = source_bytes;
    trailing.push_back(0);
    require(!gs::hub::HubCheckpointCodec::decode_intent(trailing, decoded),
            "single-intent codec rejects trailing mixed-version data");
    auto corrupt_kind = source_bytes;
    corrupt_kind[0] = 0xff;
    require(!gs::hub::HubCheckpointCodec::decode_intent(corrupt_kind, decoded),
            "single-intent codec rejects invalid rule kind");
    auto oversized = source_bytes;
    oversized.resize(gs::hub::HubCheckpointCodec::maximum_intent_plaintext_bytes + 1);
    require(!gs::hub::HubCheckpointCodec::decode_intent(oversized, decoded),
            "stream decoder rejects oversized plaintext");
    for (bool home : {false, true}) {
        auto invalid = source;
        (home ? invalid.origin_home_id : invalid.origin_hub_device_id).push_back('x');
        gs::security::Bytes rejected;
        require(!gs::hub::HubCheckpointCodec::encode_intent(invalid, rejected) && rejected.empty(),
                "stream encoder rejects oversized authority");
        // Inject a 65-byte field into the legacy layout to exercise decoding
        // independently of the rejecting standalone encoder.
        auto malformed = source_bytes;
        const auto offset = malformed.size() - 8 - 68 - (home ? 68 : 0);
        malformed[offset] = 65;
        malformed.insert(malformed.begin() + offset + 68, 'x');
        require(!gs::hub::HubCheckpointCodec::decode_intent(malformed, decoded),
                "stream decoder rejects oversized authority");
    }
    gs::hub::HubRuleDecisionIntent timer = source;
    timer.decision = {gs::RuleSignalKind::MissingMorningActivity,
        gs::RuleTone::Concern, "missing-morning:" + std::string(240, 'a'),
        "no_qualifying_evidence", 0, true, false};
    timer.source_event_key.clear();
    gs::security::Bytes timer_bytes;
    require(gs::hub::HubCheckpointCodec::encode_intent(timer, timer_bytes) &&
            timer_bytes.size() == 460 && timer_bytes.size() + 41 == 501 &&
            gs::hub::HubCheckpointCodec::decode_intent(timer_bytes, decoded) &&
            decoded.decision_id() == timer.decision_id() &&
            decoded.source_event_key.empty(),
            "timer-only decision retains exact evidence within 501 framed bytes");
#ifndef GS_CHECKPOINT_EMBEDDED
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key_material = storage_key();
    const gs::hub::CloudAuthorityBinding binding{
        std::string(64, 'h'), std::string(64, 'u'),
        std::numeric_limits<std::uint64_t>::max()};
    gs::hub::storage::RuleIntentRecordCodec::Context context;
    require(gs::hub::storage::RuleIntentRecordCodec::make_context(
                binding, crypto, key_material, context),
            "maximum authenticated Home context is encodable");
    gs::security::Bytes context_plain;
    require(gs::hub::storage::RuleIntentRecordCodec::encode_context(context, context_plain),
            "immutable authenticated Home context has an exact encoded size");
    const gs::EventKey close_key{std::string(24, 'n'), maximum, maximum - 1,
                                 std::string(64, 'q')};
    const auto close_id = close_key.str();
    const auto longest_time = std::numeric_limits<gs::EpochSeconds>::max();
    constexpr gs::EpochSeconds maximum_rule_duration = 7 * 86400;
    std::vector<gs::hub::HubRuleDecisionIntent> source_cases;
    const auto add_case = [&](gs::RuleSignalKind kind, gs::RuleTone tone,
                              std::string stable, std::string reason,
                              std::string source_key, bool resolves_prior = false) {
        gs::hub::HubRuleDecisionIntent intent;
        intent.decision = {kind, tone, std::move(stable), std::move(reason),
                           maximum_rule_duration, true, resolves_prior};
        intent.decided_at = longest_time;
        intent.source_event_key = std::move(source_key);
        intent.origin_home_id = binding.home_id;
        intent.origin_hub_device_id = binding.hub_device_id;
        intent.origin_ownership_epoch = binding.ownership_epoch;
        source_cases.push_back(std::move(intent));
    };
    const auto event_key = key.str();
    const auto resolve_context_reference = [](
            const gs::security::Bytes& reference,
            const std::vector<gs::hub::storage::RuleIntentRecordCodec::Context>& contexts,
            gs::security::Bytes& current_payload) {
        if (reference.empty() || reference.front() >= contexts.size()) return false;
        current_payload.assign(contexts[reference.front()].digest.begin(),
                               contexts[reference.front()].digest.end());
        current_payload.insert(current_payload.end(), reference.begin() + 1,
                               reference.end());
        return true;
    };
    const auto encode_uleb = [](std::uint64_t value) {
        gs::security::Bytes encoded;
        while (value >= 128U) {
            encoded.push_back(static_cast<std::uint8_t>((value & 127U) | 128U));
            value >>= 7U;
        }
        encoded.push_back(static_cast<std::uint8_t>(value));
        return encoded;
    };
    const auto decode_uleb = [](const gs::security::Bytes& input, std::size_t& at,
                                std::uint64_t& value) {
        value = 0;
        for (unsigned index = 0; index < 10 && at < input.size(); ++index) {
            const auto byte = input[at++];
            if (index == 9 && byte > 1) return false;
            value |= static_cast<std::uint64_t>(byte & 127U) << (index * 7U);
            if (!(byte & 128U)) return index == 0 || byte != 0;
        }
        return false;
    };
    const auto resolve_source_reference = [&](const gs::security::Bytes& reference,
            const auto& lookup, gs::security::Bytes& current_payload) {
        constexpr std::size_t prefix_bytes = 32;
        if (reference.size() <= prefix_bytes + 1U) return false;
        std::size_t at = prefix_bytes + 1U; // context digest and compact flags
        std::uint64_t ignored = 0, source_ordinal = 0;
        std::string exact_key;
        if (!decode_uleb(reference, at, ignored) || !decode_uleb(reference, at, ignored) ||
            !decode_uleb(reference, at, source_ordinal) ||
            !lookup(source_ordinal, exact_key) || exact_key.empty()) return false;
        current_payload.assign(reference.begin(), reference.begin() +
                               static_cast<std::ptrdiff_t>(at - encode_uleb(source_ordinal).size()));
        const auto key_length = encode_uleb(exact_key.size());
        current_payload.insert(current_payload.end(), key_length.begin(), key_length.end());
        current_payload.insert(current_payload.end(), exact_key.begin(), exact_key.end());
        current_payload.insert(current_payload.end(), reference.begin() +
            static_cast<std::ptrdiff_t>(at), reference.end());
        return true;
    };
    add_case(gs::RuleSignalKind::UnexpectedDoorOpen, gs::RuleTone::Concern,
        "unexpected-door:" + event_key, "quiet_hours", event_key);
    add_case(gs::RuleSignalKind::DoorLeftOpen, gs::RuleTone::Concern,
        "door-left-open:" + event_key, "door_open_timeout", event_key);
    add_case(gs::RuleSignalKind::DoorClosedAfterLongOpen, gs::RuleTone::Expected,
        "door-left-open:" + event_key, "door_closed", close_id, true);
    add_case(gs::RuleSignalKind::DaytimeInactivity, gs::RuleTone::Concern,
        "daytime-inactivity:" + close_id, "no_activity_threshold", close_id);
    add_case(gs::RuleSignalKind::MorningRoutineCompleted, gs::RuleTone::Expected,
        "morning-complete:" + event_key,
        "configured_ordered_sequence_complete", event_key);
    add_case(gs::RuleSignalKind::UnusualNightBathroomActivity, gs::RuleTone::Concern,
        "night-bathroom:" + event_key, "night_visit_threshold_exceeded", event_key);
    add_case(gs::RuleSignalKind::UnusualNightCommonActivity, gs::RuleTone::Concern,
        "night-common:" + event_key, "night_visit_threshold_exceeded", event_key);
    add_case(gs::RuleSignalKind::PostDoorInactivity, gs::RuleTone::Concern,
        "post-door-inactivity:" + std::to_string(longest_time),
        "no_indoor_activity_after_door_close", close_id);
    add_case(gs::RuleSignalKind::MissingMorningActivity, gs::RuleTone::Concern,
        "missing-morning:" + std::string(240, 'a'),
        "no_qualifying_evidence", {});
    require(source_cases.size() == 9, "all nine supported rule kinds have size fixtures");
    for (const auto& intent : source_cases) {
        gs::security::Bytes canonical, stored, reconstructed;
        gs::hub::storage::RuleIntentRecordCodec::Encoding encoding;
        gs::hub::HubRuleDecisionIntent roundtrip;
        const bool canonical_ok = gs::hub::HubCheckpointCodec::encode_intent(intent, canonical);
        const bool stored_ok = canonical_ok && gs::hub::storage::RuleIntentRecordCodec::encode(
            intent, &context, encoding, stored);
        const bool decoded_ok = stored_ok && gs::hub::storage::RuleIntentRecordCodec::decode(
            encoding, stored, &context, roundtrip);
        const bool reconstructed_ok = decoded_ok &&
            gs::hub::HubCheckpointCodec::encode_intent(roundtrip, reconstructed);
        gs::security::Key32 original_hmac{}, reconstructed_hmac{};
        const bool hmac_ok = reconstructed_ok &&
            crypto.hmac_sha256(key_material, canonical, original_hmac) &&
            crypto.hmac_sha256(key_material, reconstructed, reconstructed_hmac) &&
            crypto.constant_time_equal(original_hmac.data(), reconstructed_hmac.data(),
                                       original_hmac.size());
        if (!(canonical_ok && stored_ok && decoded_ok && reconstructed_ok &&
              hmac_ok && canonical == reconstructed)) {
            std::cerr << "WP1_INTENT_KIND_CODEC_FAILURE kind="
                      << static_cast<unsigned>(intent.decision.kind)
                      << " canonical_ok=" << canonical_ok
                      << " stored_ok=" << stored_ok << " decoded_ok=" << decoded_ok
                      << " reconstructed_ok=" << reconstructed_ok
                      << " hmac_ok=" << hmac_ok
                      << " canonical_bytes=" << canonical.size()
                      << " stored_bytes=" << stored.size()
                      << " reconstructed_bytes=" << reconstructed.size() << '\n';
        }
        require(canonical_ok && stored_ok && decoded_ok && reconstructed_ok &&
                hmac_ok && canonical == reconstructed,
                "maximum-field compact record reconstructs exact canonical bytes and HMAC");
        if (encoding == gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact) {
            // Format-evaluation probe only: the current stream frame already
            // authenticates its plaintext, predecessor digest, and selected
            // root. A one-byte context-table ordinal could replace the
            // repeated 32-byte context digest while retaining the exact
            // canonical payload. Do not use this as a writer format until a
            // versioned compatible reader and rollback set are qualified.
            constexpr std::size_t context_digest_bytes = 32;
            gs::security::Bytes reference_payload;
            reference_payload.push_back(0); // first authenticated context
            reference_payload.insert(reference_payload.end(),
                stored.begin() + context_digest_bytes, stored.end());
            gs::security::Bytes current_payload;
            gs::security::Bytes invalid_reference{1};
            gs::security::Bytes rejected_payload;
            const std::vector<gs::hub::storage::RuleIntentRecordCodec::Context>
                single_context_table{context};
            gs::hub::HubRuleDecisionIntent reference_roundtrip;
            gs::security::Bytes reference_canonical;
            gs::security::Key32 reference_hmac{};
            require(!resolve_context_reference(invalid_reference, single_context_table,
                                                rejected_payload),
                    "context ordinal beyond the selected context table is rejected");
            require(reference_payload.size() + 31 == stored.size() &&
                    resolve_context_reference(reference_payload, single_context_table,
                                              current_payload) &&
                    gs::hub::storage::RuleIntentRecordCodec::decode(
                        gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact,
                        current_payload, &context, reference_roundtrip) &&
                    gs::hub::HubCheckpointCodec::encode_intent(reference_roundtrip,
                                                               reference_canonical) &&
                    crypto.hmac_sha256(key_material, reference_canonical, reference_hmac) &&
                    reference_canonical == canonical &&
                    crypto.constant_time_equal(reference_hmac.data(), original_hmac.data(),
                                               original_hmac.size()),
                    "one-byte context reference candidate reconstructs exact canonical intent and HMAC");
            std::cout << "WP1_INTENT_CONTEXT_ORDINAL_CANDIDATE kind="
                      << static_cast<unsigned>(intent.decision.kind)
                      << " current_payload=" << stored.size()
                      << " ordinal_payload=" << reference_payload.size()
                      << " saved=31 canonical_hmac=EXACT bounds=PASS writer=NOT_ENABLED\n";
            if (!intent.source_event_key.empty()) {
                // Candidate-only source reference: replace the exact EventKey
                // field with a ten-byte worst-case identity ordinal. The
                // selected identity ledger remains the source of the exact key.
                std::size_t source_field = context_digest_bytes + 1U;
                std::uint64_t ignored = 0, source_length = 0;
                const bool prefix_ok = decode_uleb(stored, source_field, ignored) &&
                    decode_uleb(stored, source_field, ignored);
                const auto source_length_at = source_field;
                const bool source_length_ok = prefix_ok &&
                    decode_uleb(stored, source_field, source_length);
                const bool source_bounds_ok = source_length_ok &&
                    source_length == intent.source_event_key.size() &&
                    source_length <= stored.size() - source_field;
                constexpr std::uint64_t source_ordinal =
                    std::numeric_limits<std::uint64_t>::max();
                const auto encoded_ordinal = encode_uleb(source_ordinal);
                gs::security::Bytes source_reference;
                if (source_bounds_ok) {
                    const auto source_end = source_field +
                        static_cast<std::size_t>(source_length);
                    source_reference.insert(source_reference.end(), stored.begin(),
                        stored.begin() + static_cast<std::ptrdiff_t>(source_length_at));
                    source_reference.insert(source_reference.end(), encoded_ordinal.begin(),
                                            encoded_ordinal.end());
                    source_reference.insert(source_reference.end(), stored.begin() +
                        static_cast<std::ptrdiff_t>(source_end), stored.end());
                }
                const auto correct_lookup = [&](std::uint64_t ordinal, std::string& exact_key) {
                    if (ordinal != source_ordinal) return false;
                    exact_key = intent.source_event_key;
                    return true;
                };
                const auto wrong_lookup = [&](std::uint64_t ordinal, std::string& exact_key) {
                    if (ordinal != source_ordinal) return false;
                    exact_key = gs::EventKey("other-node", 9, 10, "other-device").str();
                    return true;
                };
                gs::security::Bytes resolved_source_payload, wrong_source_payload;
                const bool source_resolved = resolve_source_reference(source_reference,
                    correct_lookup, resolved_source_payload);
                gs::hub::HubRuleDecisionIntent source_reference_roundtrip;
                gs::security::Bytes source_reference_canonical;
                gs::security::Key32 source_reference_hmac{};
                const bool source_exact = source_resolved &&
                    gs::hub::storage::RuleIntentRecordCodec::decode(
                        gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact,
                        resolved_source_payload, &context, source_reference_roundtrip) &&
                    gs::hub::HubCheckpointCodec::encode_intent(source_reference_roundtrip,
                                                               source_reference_canonical) &&
                    crypto.hmac_sha256(key_material, source_reference_canonical,
                                       source_reference_hmac) &&
                    source_reference_canonical == canonical &&
                    crypto.constant_time_equal(source_reference_hmac.data(),
                        original_hmac.data(), original_hmac.size());
                require(source_bounds_ok && source_reference.size() + 130U == stored.size() &&
                        encoded_ordinal.size() == 10U && source_exact,
                        "ten-byte source ordinal reconstructs exact canonical intent and HMAC");
                require(resolve_source_reference(source_reference, wrong_lookup,
                                                  wrong_source_payload) &&
                        gs::hub::storage::RuleIntentRecordCodec::decode(
                            gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact,
                            wrong_source_payload, &context, source_reference_roundtrip) &&
                        gs::hub::HubCheckpointCodec::encode_intent(
                            source_reference_roundtrip, source_reference_canonical) &&
                        source_reference_canonical != canonical,
                        "wrong source ordinal cannot preserve exact canonical intent");
                gs::security::Key32 wrong_source_hmac{};
                require(crypto.hmac_sha256(key_material, source_reference_canonical,
                                           wrong_source_hmac) &&
                        !crypto.constant_time_equal(wrong_source_hmac.data(),
                            original_hmac.data(), original_hmac.size()),
                        "wrong source ordinal fails the original canonical HMAC");
                const auto missing_lookup = [](std::uint64_t, std::string&) { return false; };
                gs::security::Bytes missing_source_payload;
                require(!resolve_source_reference(source_reference, missing_lookup,
                                                   missing_source_payload),
                        "missing selected source ordinal fails closed");
                std::cout << "WP1_INTENT_SOURCE_ORDINAL_CANDIDATE kind="
                          << static_cast<unsigned>(intent.decision.kind)
                          << " source_key_bytes=" << intent.source_event_key.size()
                          << " ordinal_bytes=" << encoded_ordinal.size()
                          << " saved=130 canonical_hmac=EXACT wrong=REJECTED missing=REJECTED"
                             " writer=NOT_ENABLED\n";
            }
        }
        std::cout << "WP1_INTENT_KIND_SIZE kind="
                  << static_cast<unsigned>(intent.decision.kind)
                  << " encoding=" << (encoding ==
                      gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact
                      ? "compact" : "full")
                  << " canonical=" << canonical.size()
                  << " stored=" << stored.size()
                  << " framed=" << stored.size() +
                      gs::hub::storage::RuleIntentStream::frame_overhead
                  << " completion_escrow="
                  << gs::hub::storage::RuleIntentLedger::completion_frame_bytes
                  << " shared_context_plain=" << context_plain.size()
                  << " shared_context_frame=" << context_plain.size() +
                      gs::hub::storage::RuleIntentStream::frame_overhead
                  << '\n';
    }
    // A changed authenticated authority receives a new stream context-table
    // entry. The reference must resolve to that exact binding; selecting the
    // old entry reconstructs a different canonical HMAC and is rejected by
    // the exact comparison below.
    const gs::hub::CloudAuthorityBinding changed_binding{
        "Home-B", "Hub-B", binding.ownership_epoch - 1};
    gs::hub::storage::RuleIntentRecordCodec::Context changed_context;
    auto changed_intent = source_cases.front();
    changed_intent.origin_home_id = changed_binding.home_id;
    changed_intent.origin_hub_device_id = changed_binding.hub_device_id;
    changed_intent.origin_ownership_epoch = changed_binding.ownership_epoch;
    gs::security::Bytes changed_canonical, changed_stored;
    gs::hub::storage::RuleIntentRecordCodec::Encoding changed_encoding{};
    require(gs::hub::storage::RuleIntentRecordCodec::make_context(
                changed_binding, crypto, key_material, changed_context) &&
            gs::hub::HubCheckpointCodec::encode_intent(changed_intent, changed_canonical) &&
            gs::hub::storage::RuleIntentRecordCodec::encode(
                changed_intent, &changed_context, changed_encoding, changed_stored) &&
            changed_encoding == gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact &&
            changed_stored.size() > 32,
            "changed authority has a separately authenticated compact context");
    gs::security::Bytes changed_reference{1};
    changed_reference.insert(changed_reference.end(), changed_stored.begin() + 32,
                             changed_stored.end());
    const std::vector<gs::hub::storage::RuleIntentRecordCodec::Context> context_table{
        context, changed_context};
    const std::vector<gs::hub::storage::RuleIntentRecordCodec::Context> wrong_context_table{
        context, context};
    gs::security::Bytes resolved_payload, wrong_payload;
    gs::hub::HubRuleDecisionIntent changed_roundtrip, wrong_roundtrip;
    gs::security::Bytes changed_reconstructed, wrong_reconstructed;
    gs::security::Key32 changed_hmac{}, wrong_hmac{};
    require(changed_reference.size() + 31 == changed_stored.size() &&
            resolve_context_reference(changed_reference, context_table, resolved_payload) &&
            gs::hub::storage::RuleIntentRecordCodec::decode(
                gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact,
                resolved_payload, &changed_context, changed_roundtrip) &&
            gs::hub::HubCheckpointCodec::encode_intent(changed_roundtrip,
                                                       changed_reconstructed) &&
            crypto.hmac_sha256(key_material, changed_reconstructed, changed_hmac) &&
            changed_reconstructed == changed_canonical,
            "changed context ordinal reconstructs the exact authority-bound intent");
    require(resolve_context_reference(changed_reference, wrong_context_table, wrong_payload) &&
            gs::hub::storage::RuleIntentRecordCodec::decode(
                gs::hub::storage::RuleIntentRecordCodec::Encoding::Compact,
                wrong_payload, &context, wrong_roundtrip) &&
            gs::hub::HubCheckpointCodec::encode_intent(wrong_roundtrip,
                                                       wrong_reconstructed) &&
            crypto.hmac_sha256(key_material, wrong_reconstructed, wrong_hmac) &&
            wrong_reconstructed != changed_canonical &&
            !crypto.constant_time_equal(wrong_hmac.data(), changed_hmac.data(),
                                        changed_hmac.size()),
            "wrong context ordinal cannot preserve the original canonical HMAC");
    std::cout << "WP1_INTENT_CONTEXT_ORDINAL_CANDIDATE context_count=2"
              << " max_contexts="
              << gs::hub::storage::RuleIntentLedger::maximum_contexts
              << " changed_authority=EXACT wrong_context=REJECTED writer=NOT_ENABLED\n";
#endif
}
void rule_signal_batch_bound_test() {
    gs::ActivityRuleConfig rules;
    rules.morning_sequence_enabled = true;
    rules.morning_start_minute = 0;
    rules.morning_end_minute = 1439;
    rules.morning_sequence_window_seconds = 1;
    rules.morning_steps = {{"shared", true, true}};
    rules.night_activity_enabled = true;
    rules.night_start_minute = 0;
    rules.night_end_minute = 1439;
    rules.night_bathroom_location = "shared";
    rules.night_common_location = "shared";
    rules.night_bathroom_visit_threshold = 1;
    rules.night_common_visit_threshold = 1;
    rules.night_visit_merge_seconds = 1;

    gs::ActivityRuleState event_state;
    event_state.night_bathroom_visits = 1;
    event_state.night_common_visits = 1;
    auto motion = event(1);
    motion.kind = gs::EventKind::Motion;
    motion.location = "shared";
    motion.occurred_at = 1000;
    const auto event_decisions = gs::RulesCore::apply_activity_event(
        event_state, rules, motion, 600,
        {gs::HomeMode::Home, gs::CoverageState::Covered, true});
    require(gs::RulesCore::maximum_decisions_per_call == 3 &&
            event_decisions.size() == gs::RulesCore::maximum_decisions_per_call &&
            event_decisions[0].kind == gs::RuleSignalKind::MorningRoutineCompleted &&
            event_decisions[1].kind == gs::RuleSignalKind::UnusualNightBathroomActivity &&
            event_decisions[2].kind == gs::RuleSignalKind::UnusualNightCommonActivity,
            "one motion event is bounded at morning completion plus both night thresholds");

    gs::ActivityRuleConfig timers;
    timers.door_open_timeout_seconds = 30;
    timers.daytime_inactivity_enabled = true;
    timers.daytime_start_minute = 0;
    timers.daytime_end_minute = 1439;
    timers.daytime_inactivity_seconds = 300;
    timers.post_door_inactivity_enabled = true;
    timers.post_door_inactivity_seconds = 300;
    gs::ActivityRuleState timer_state;
    timer_state.door_opened_at = 1000;
    timer_state.door_open_event_id = "p1:n1:1";
    timer_state.monitoring_started_at = 1000;
    timer_state.last_activity_at = 1000;
    timer_state.last_activity_time_trusted = true;
    timer_state.last_activity_event_id = "p1:n1:2";
    timer_state.door_closed_at = 1000;
    const auto timer_decisions = gs::RulesCore::evaluate_activity_timers(
        timer_state, timers, 1300, 600,
        {gs::HomeMode::Home, gs::CoverageState::Covered, true}, 1000);
    const auto repeated_timers = gs::RulesCore::evaluate_activity_timers(
        timer_state, timers, 1300, 600,
        {gs::HomeMode::Home, gs::CoverageState::Covered, true}, 1000);
    require(timer_decisions.size() == gs::RulesCore::maximum_decisions_per_call &&
            timer_decisions[0].kind == gs::RuleSignalKind::DoorLeftOpen &&
            timer_decisions[1].kind == gs::RuleSignalKind::DaytimeInactivity &&
            timer_decisions[2].kind == gs::RuleSignalKind::PostDoorInactivity &&
            repeated_timers.empty(),
            "one timer pass is bounded at three anchored decisions and latches repeated evaluation");
}

#ifndef GS148_POLICY_V7_UNSUPPORTED
void daily_policy_checkpoint_test() {
    gs::hub::HubRuntime runtime(32, 1024);
    const gs::hub::CloudAuthorityBinding binding{"home", "hub", 1};
    gs::HomeConfig policy;
    policy.home_id = binding.home_id;
    policy.version = 1;
    policy.timezone = "Etc/UTC";
    policy.morning.start_at = 3600;
    policy.morning.end_at = 7200;
    policy.morning.grace_end_at = 7500;
    constexpr std::uint64_t day = 20000;
    constexpr gs::EpochSeconds utc = day * 86400 + 3600;
    require(runtime.apply_daily_home_policy(policy, binding, utc), "select daily policy");
    auto next = policy;
    next.version = 2;
    ++next.activity_rules.door_open_timeout_seconds;
    next.morning.grace_end_at += 60;
    next.mode = gs::HomeMode::Privacy;
    require(!runtime.apply_daily_home_policy(next, binding, utc) &&
            runtime.applied_home_configuration_version() == 1 &&
            runtime.routine_state().mode == gs::HomeMode::Privacy,
            "same-day batch defers reset but applies privacy immediately");
    gs::security::Bytes checkpoint;
    require(gs::hub::HubCheckpointCodec::encode(runtime, checkpoint) && checkpoint[0] == 7,
            "extended policy selects the versioned checkpoint");
    gs::hub::HubRuntime recovered(32, 1024);
    require(gs::hub::HubCheckpointCodec::restore(recovered, checkpoint) &&
            !recovered.apply_daily_home_policy(next, binding, utc) &&
            !recovered.apply_daily_home_policy(next, binding, utc - 86400),
            "restore preserves shared reset budget and rejects rollback day");
    require(!recovered.configure_home_activity(next.activity_rules, next.mode, binding,
                                               next.version, next.timezone),
            "legacy policy entry cannot bypass selected shared budget");
    require(recovered.apply_daily_home_policy(next, binding, utc + 86400),
            "new trusted day permits one batched revision");
    auto non_reset = next;
    ++non_reset.version;
    require(recovered.apply_daily_home_policy(non_reset, binding, utc + 86400),
            "non-reset version advances without another reset");
    auto another = non_reset;
    ++another.version;
    ++another.activity_rules.daytime_inactivity_seconds;
    require(!recovered.apply_daily_home_policy(another, binding, utc + 86400),
            "different configurable rule shares the same reset budget");
    auto window = next.morning;
    const auto midnight = static_cast<gs::EpochSeconds>(day + 1) * 86400;
    window.start_at += midnight;
    window.end_at += midnight;
    window.grace_end_at += midnight;
    require(recovered.start_daily_morning_window(window, next.mode, binding, day + 1, utc + 86400),
            "persisted schedule admits the exact daily window");
    ++window.grace_end_at;
    require(!recovered.start_daily_morning_window(window, next.mode, binding, day + 1, utc + 86400),
            "changed schedule cannot rearm the selected window");
    auto shifted = non_reset;
    ++shifted.version;
    shifted.timezone = "Asia/Kolkata";
    require(recovered.apply_daily_home_policy(shifted, binding, utc + 2 * 86400),
            "new day can select a timezone revision");
    auto shifted_again = shifted;
    ++shifted_again.version;
    ++shifted_again.activity_rules.door_open_timeout_seconds;
    const auto early_next_day = static_cast<gs::EpochSeconds>(day + 2) * 86400 + 19 * 3600;
    require(!recovered.apply_daily_home_policy(shifted_again, binding, early_next_day),
            "timezone advancement cannot spend another reset before original midnight");
    require(gs::hub::HubCheckpointCodec::encode(recovered, checkpoint) &&
            gs::hub::HubCheckpointCodec::restore(runtime, checkpoint) &&
            !runtime.apply_daily_home_policy(shifted_again, binding, early_next_day),
            "timezone reset boundary survives restart");
    require(runtime.apply_daily_home_policy(shifted_again, binding, utc + 3 * 86400),
            "natural next-day boundary permits the deferred revision");

    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "daily policy durable fixture");
    OutboxJournalBackend backend(outbox);
    RuntimeStateStore store(files, crypto, key);
    gs::hub::HubRuntime durable(32, backend);
    durable.bind_runtime_state(store);
    require(durable.restore_from_journal() && durable.apply_daily_home_policy(policy, binding, utc),
            "persist selected applied policy through authenticated checkpoint owner");
    const auto selected = files.files.at("application.head");
    files.fail_replace = "application.head";
    require(!durable.apply_daily_home_policy(next, binding, utc + 86400) &&
            files.files.at("application.head") == selected,
            "pre-publication cut retains selected applied policy bytes");
    files.fail_replace.clear();
    files.halted = false;
    RuntimeStateStore reboot_store(files, crypto, key);
    gs::hub::HubRuntime rebooted(32, backend);
    rebooted.bind_runtime_state(reboot_store);
    require(rebooted.restore_from_journal() && rebooted.applied_home_configuration_version() == 1 &&
            !rebooted.apply_daily_home_policy(next, binding, utc) &&
            rebooted.apply_daily_home_policy(next, binding, utc + 86400),
            "recovery preserves prior reset charge and permits next-day retry");
}

void source_intent_identity_ordinal_lifetime_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.body_retirement_enabled = true;
    DurableEventOutbox outbox(segments, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty,
            "source ordinal lifetime fixture starts with empty outbox");
    OutboxJournalBackend backend(outbox);
    const gs::hub::CloudAuthorityBinding binding{"home-source-ref", "hub-source-ref", 7};
    struct CapturedRows {
        std::vector<IdentityCompactionRecord> rows;
    };
    const auto capture = [](void* opaque, const IdentityCompactionRecord& record) {
        static_cast<CapturedRows*>(opaque)->rows.push_back(record);
        return true;
    };
    const auto commit_source = [](gs::hub::HubRuntime& target,
                                  const gs::EventKey& event_key) {
        gs::hub::CloudSync cloud(target.journal());
        cloud.set_connected(true, event_key.sequence);
        const gs::hub::BackendCommitReply receipt{
            gs::hub::BackendReplyStatus::Committed, event_key, true, false};
        return cloud.handle_backend_reply(event_key, receipt, event_key.sequence) ==
            gs::hub::BackendReceiptResult::Completed;
    };
    auto source = event(1);
    source.kind = gs::EventKind::DoorOpen;
    source.sensor_type = gs::SensorType::Reed;
    source.location = "front-door";
    source.occurred_at = 1000;
    source.received_at = 1000;

    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch = 7;
    snapshot.generation = 1;
    snapshot.occupancy_mask = 1;
    auto& node = snapshot.nodes[0];
    node.binding_digest.fill(0x39);
    node.enrollment_generation = 3;
    node.report_generation = 1;
    node.report_hmac.fill(0x41);
    node.current_origin_session = source.key.session_id;
    node.durable_admission_highwater = source.key.sequence;
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank = 0;
    reference.generation = 1;
    reference.digest.fill(0x42);

    std::uint64_t selected_identity_ordinal = 0;
    {
        RuntimeStateStore state(files, crypto, key);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "source ordinal runtime restores empty state");
        runtime.authorize_node(source.key.source_id, source.key.session_id, true);
        require(runtime.configure_home_activity(gs::ActivityRuleConfig{},
                    gs::HomeMode::Home, binding),
                "source ordinal fixture selects authenticated household authority");
        runtime.start_activity_monitor(1);
        require(runtime.radio_callback(source), "source event enters the durable Hub path");
        const auto processed = runtime.run_state_once(120, &binding);
        const auto pending = runtime.pending_hub_rule_decisions();
        require(processed && processed->ack == gs::AckClass::Durable && !pending.empty() &&
                pending.front().source_event_key == source.key.str(),
                "source event selects its exact rule intent before durable ACK");

        std::optional<std::uint16_t> local_minute;
        bool found = false, payload_matches = false;
        gs::hub::storage::IdentityDecisionAuthorityContext stored_authority;
        require(state.lookup_identity(source, selected_identity_ordinal, local_minute,
                    found, payload_matches, nullptr, nullptr, &stored_authority) &&
                found && payload_matches && selected_identity_ordinal != 0 &&
                stored_authority.bound() && stored_authority.home_id == binding.home_id &&
                stored_authority.hub_device_id == binding.hub_device_id &&
                stored_authority.ownership_epoch == binding.ownership_epoch,
                "selected identity ordinal is bound to the exact source and authority");

        require(outbox.publish_replay_fence(7, reference, source.key.sequence) &&
                runtime.bind_replay_fence(snapshot, 7, reference, outbox),
                "source identity retention probe selects its authenticated replay fence");
        CapturedRows retained;
        IdentityCompactionPlan plan;
        require(runtime.plan_identity_compaction(capture, &retained, plan) &&
                plan.complete && plan.retained_records == 1 && plan.fenced_records == 0 &&
                retained.rows.size() == 1 &&
                retained.rows.front().original_ordinal == selected_identity_ordinal &&
                retained.rows.front().event_key == source.key.str(),
                "selected identity row resolves ordinal to the exact key while source intent is pending");

        require(commit_source(runtime, source.key),
                "exact source COMMITTED receipt is selected");
        bool source_completed = false;
        require(outbox.backend_completed(source.key.str(), source_completed) &&
                source_completed && runtime.has_pending_hub_rule_decision_for_source(
                    source.key.str()) && runtime.journal().contains(source.key),
                "source COMMITTED does not release the identity/body while its intent is pending");
    }

    DurableEventOutbox recovered_outbox(segments, crypto, key, limits);
    require(recovered_outbox.recover() == OutboxRecovery::Ready,
            "source ordinal fixture recovers selected input and receipt");
    OutboxJournalBackend recovered_backend(recovered_outbox);
    RuntimeStateStore recovered_state(files, crypto, key);
    gs::hub::HubRuntime recovered(32, recovered_backend);
    recovered.bind_runtime_state(recovered_state);
    require(recovered.restore_from_journal(),
            "restart restores source-backed pending intent and identity row");
    recovered.authorize_node(source.key.source_id, source.key.session_id, true);
    require(recovered.bind_replay_fence(snapshot, 7, reference, recovered_outbox) &&
            recovered.has_pending_hub_rule_decision_for_source(source.key.str()),
            "pending-source retirement guard survives restart");
    std::uint64_t recovered_ordinal = 0;
    std::optional<std::uint16_t> recovered_minute;
    bool recovered_found = false, recovered_payload_matches = false;
    require(recovered_state.lookup_identity(source, recovered_ordinal, recovered_minute,
                recovered_found, recovered_payload_matches) && recovered_found &&
            recovered_payload_matches && recovered_ordinal == selected_identity_ordinal,
            "restart resolves the same exact source identity ordinal");
    CapturedRows recovered_retained;
    IdentityCompactionPlan recovered_plan;
    require(recovered.plan_identity_compaction(capture,
                &recovered_retained, recovered_plan) && recovered_plan.complete &&
            recovered_plan.retained_records == 1 && recovered_retained.rows.size() == 1 &&
            recovered_retained.rows.front().original_ordinal == recovered_ordinal &&
            recovered_retained.rows.front().event_key == source.key.str(),
            "recovered identity compaction still resolves the pending source ordinal exactly");

    const auto pending = recovered.pending_hub_rule_decisions();
    require(pending.size() == 1 && pending.front().source_event_key == source.key.str() &&
            recovered.acknowledge_hub_rule_decision({pending.front().decision_id(),
                binding.home_id, binding.hub_device_id, binding.ownership_epoch}) &&
            !recovered.has_pending_hub_rule_decision_for_source(source.key.str()),
            "exact intent completion releases only its source-retirement guard");
    std::cout << "WP1_SOURCE_IDENTITY_ORDINAL_LIFETIME ordinal=" << recovered_ordinal
              << " exact_key=PASS source_receipt=PASS pending_restart=PASS"
                 " completion_guard=PASS writer=NOT_ENABLED\n";
}
#endif
#endif
#ifndef GS_CHECKPOINT_EMBEDDED
void selected_intent_stream_checkpoint_test() {
    using Codec = gs::hub::storage::RuleIntentRecordCodec;
    using Kind = gs::hub::storage::IntentStreamKind;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    StateFiles files;
    RuntimeStateStore store(files,crypto,key);
    gs::hub::storage::LifecycleCapacity selected_budget;
    selected_budget.body_segments=0;selected_budget.report_bytes=0;
    selected_budget.allocator_bytes=0;selected_budget.checkpoint_bytes=0;
    selected_budget.publication_bytes=0;selected_budget.protected_bytes=0;
    store.bind_lifecycle_capacity(selected_budget);
    require(store.recover(0),"intent stream empty state owner");
    gs::hub::HubRuntime runtime(32,1024);
    Bytes reducer;
    require(gs::hub::HubCheckpointCodec::encode(runtime,reducer) &&
            store.save_checkpoint(reducer,0),"legacy selected checkpoint");
    const gs::hub::CloudAuthorityBinding binding{std::string(64,'h'),std::string(64,'u'),1};
    Codec::Context context, wrong;
    require(Codec::make_context(binding,crypto,key,context) &&
            Codec::make_context({"wrong",binding.hub_device_id,1},crypto,key,wrong),
            "independently authenticated compact contexts");
    StateFiles tombstone_files;
    gs::hub::storage::RuleIntentStream tombstone_stream(tombstone_files,crypto,key);
    gs::hub::storage::IntentStreamReference tombstone_empty,tombstone_v9,tombstone_v10;
    Bytes legacy_tombstone(64,0x11),classed_tombstone(65,0x33);
    std::fill(legacy_tombstone.begin()+32,legacy_tombstone.end(),0x22);
    std::fill(classed_tombstone.begin()+32,classed_tombstone.begin()+64,0x44);
    classed_tombstone[64]=0;
    require(tombstone_stream.stage(tombstone_empty,Kind::Completed,legacy_tombstone,1024,tombstone_v9) &&
            tombstone_stream.stage(tombstone_v9,Kind::Completed,classed_tombstone,1024,tombstone_v10),
            "legacy and classed tombstone stream fixture");
    gs::hub::storage::RuleIntentLedger v9_tombstone_reader(tombstone_stream,crypto,key);
    gs::hub::storage::RuleIntentLedger v10_tombstone_reader(tombstone_stream,crypto,key);
    gs::hub::storage::RuleIntentLedger v8_tombstone_reader(tombstone_stream,crypto,key);
    require(v9_tombstone_reader.recover(tombstone_v9,9) &&
            v9_tombstone_reader.pending_count()==0 &&
            v9_tombstone_reader.protected_selected_bytes()==105 &&
            v10_tombstone_reader.recover(tombstone_v10,10) &&
            v10_tombstone_reader.pending_count()==0 &&
            v10_tombstone_reader.protected_selected_bytes()==105 &&
            v10_tombstone_reader.ordinary_selected_bytes()==106 &&
            !v8_tombstone_reader.recover(tombstone_v9,8),
            "legacy v9 tombstones recover conservatively and v10 preserves explicit class");
    Bytes context_bytes;
    require(Codec::encode_context(context,context_bytes),"compact context record");
    gs::hub::HubRuleDecisionIntent intent;
    intent.source_event_key=gs::EventKey{std::string(24,'n'),UINT64_MAX,UINT64_MAX,std::string(64,'p')}.str();
    intent.decision={gs::RuleSignalKind::MorningRoutineCompleted,gs::RuleTone::Expected,
        "morning-complete:"+intent.source_event_key,"configured_ordered_sequence_complete",123,true,false};
    intent.decided_at=1700000000;
    intent.origin_home_id=binding.home_id;
    intent.origin_hub_device_id=binding.hub_device_id;
    intent.origin_ownership_epoch=binding.ownership_epoch;
    Bytes compact,canonical,reconstructed;
    Codec::Encoding encoding;
    gs::hub::HubRuleDecisionIntent decoded;
    require(gs::hub::HubCheckpointCodec::encode_intent(intent,canonical) && canonical.size()==511 &&
            Codec::encode(intent,&context,encoding,compact) && encoding==Codec::Encoding::Compact &&
            compact.size()==180 && Codec::decode(encoding,compact,&context,decoded) &&
            gs::hub::HubCheckpointCodec::encode_intent(decoded,reconstructed) && canonical==reconstructed &&
            !Codec::decode(encoding,compact,&wrong,decoded),"compact exact reconstruction and wrong-context rejection");
    require(store.enable_rule_intent_stream(reducer,0,{intent},{1024*1024,64*1024}),
            "atomic selected stream and reducer checkpoint");
    const auto first=store.selected_intent_reference();
    require(first && first->records==2 && first->bytes==context_bytes.size()+compact.size()+82,
            "exact selected frame bytes");
    require(selected_budget.intent_compaction_bytes &&
            *selected_budget.intent_compaction_bytes==first->bytes,
            "selected live payloads are the exact initial compaction candidate");
    const auto selected=files.files.at("application.head");
    auto next_intent=intent;
    next_intent.source_event_key=gs::EventKey{std::string(24,'n'),UINT64_MAX,UINT64_MAX-1,std::string(64,'p')}.str();
    next_intent.decision.stable_key="morning-complete:"+next_intent.source_event_key;
    const std::vector<gs::hub::HubRuleDecisionIntent> additional{next_intent};
    files.fail_replace="application.head";
    require(!store.save_checkpoint_with_rule_intents(reducer,0,additional) &&
            files.files.at("application.head")==selected && files.files.at("intent.a").size()>first->bytes,
            "pre-selection cut preserves old root and leaves unselected tail");
    files.fail_replace.clear();files.halted=false;
    RuntimeStateStore reboot(files,crypto,key);
    Bytes restored;std::uint64_t boundary=0;bool found=false;
    require(reboot.recover(0) && reboot.load_checkpoint(restored,boundary,found) && found &&
            restored==reducer && reboot.selected_intent_reference()==first,
            "recovery selects exact prior prefix and reducer");
    unsigned records=0;
    require(reboot.visit_selected_intent_frames([](void* p,std::uint64_t,Kind,const Bytes&) {
        ++*static_cast<unsigned*>(p);return true;
    },&records) && records==2,"only selected frames visible");
    files.persist_then_fail="application.head";
    require(!reboot.save_checkpoint_with_rule_intents(reducer,0,additional),
            "post-selection acknowledgement cut");
    files.persist_then_fail.clear();files.halted=false;
    RuntimeStateStore second(files,crypto,key);
    second.bind_lifecycle_capacity(selected_budget);
    require(second.recover(0) && second.load_checkpoint(restored,boundary,found) && restored==reducer &&
            second.selected_intent_reference()->records==3,
            "recovery selects committed successor exactly once");
    require(*selected_budget.intent_compaction_bytes==second.selected_intent_reference()->bytes,
            "recovery reconstructs the live copy candidate independently of future completion escrow");
    std::vector<gs::hub::HubRuleDecisionIntent> pending;
    require(second.pending_rule_intents(32,pending) && pending.size()==2 &&
            pending[0].decision_id()==intent.decision_id() && pending[1].decision_id()==next_intent.decision_id(),
            "selected semantic ledger preserves exact pending decisions");
    const gs::hub::HubRuleDecisionReceipt wrong_receipt{intent.decision_id(),"wrong",binding.hub_device_id,1};
    const gs::hub::HubRuleDecisionReceipt receipt{intent.decision_id(),binding.home_id,binding.hub_device_id,1};
    require(!second.complete_rule_intent(reducer,0,wrong_receipt) &&
            second.complete_rule_intent(reducer,0,receipt) &&
            !second.complete_rule_intent(reducer,0,receipt) &&
            second.pending_rule_intents(32,pending) && pending.size()==1 && pending[0].decision_id()==next_intent.decision_id(),
            "exact completion releases only the matching selected obligation");
    const auto before_compaction=second.selected_intent_reference();
    require(before_compaction && *selected_budget.intent_compaction_bytes<before_compaction->bytes &&
            *selected_budget.future_intent_completion_bytes==
                gs::hub::storage::RuleIntentLedger::completion_frame_bytes,
            "completed intent bytes do not inflate the remaining live COW candidate");
    require(before_compaction && second.compact_rule_intent_stream(),
            "copy-on-write compaction selects a verified compacted bank");
    const auto compacted=second.selected_intent_reference();
    bool found_completed=false,exact_completed=false,completed=true;
    require(compacted && compacted->bank!=before_compaction->bank && compacted->bytes<before_compaction->bytes &&
            second.pending_rule_intents(32,pending) && pending.size()==1 &&
            pending.front().decision_id()==next_intent.decision_id() &&
            second.match_rule_intent(intent,found_completed,exact_completed,completed) &&
            !found_completed && !exact_completed && !completed &&
            !second.complete_rule_intent(reducer,0,receipt),
            "compaction drops only the selected completed history and preserves pending order");
    require(compacted && *selected_budget.intent_compaction_bytes==compacted->bytes,
            "selected compaction root exactly matches the live copy reservation");
    auto conflict=intent;conflict.decision.reason="conflicting-replay";
    bool conflict_found=false,conflict_exact=true,conflict_completed=false;
    require(second.match_rule_intent(conflict,conflict_found,conflict_exact,conflict_completed) &&
            !conflict_found && !conflict_exact && !conflict_completed,
            "local completed history is absent after selected compaction");
    gs::security::Key32 selected_runtime_key{};
    const gs::security::Bytes runtime_label{'g','s','-','r','u','n','t','i','m','e','-','v','1'};
    require(crypto.hkdf_sha256(key,runtime_label,runtime_label,selected_runtime_key),
            "selected stream reader derives the runtime owner key");
    gs::hub::storage::RuleIntentStream selected_reader_stream(files,crypto,selected_runtime_key);
    gs::hub::storage::RuleIntentLedger prior_stream_reader(selected_reader_stream,crypto,selected_runtime_key);
    gs::hub::storage::RuleIntentLedger current_stream_reader(selected_reader_stream,crypto,selected_runtime_key);
    const bool selected_scan=selected_reader_stream.scan(*compacted);
    const bool prior_reader_recovered=prior_stream_reader.recover(*compacted,9);
    const bool prior_reader_pending=prior_reader_recovered && prior_stream_reader.pending(32,pending);
    const bool current_reader_recovered=current_stream_reader.recover(*compacted,10);
    std::cout<<"WP1_INTENT_COMPACT_READER v9="<<prior_reader_recovered
        <<" pending_ok="<<prior_reader_pending<<" count="<<pending.size()
        <<" v10="<<current_reader_recovered<<" scan="<<selected_scan
        <<" selected_records="<<compacted->records<<" selected_bytes="<<compacted->bytes<<'\n';
    require(selected_scan && current_reader_recovered && prior_reader_pending && pending.size()==1 &&
            pending.front().decision_id()==next_intent.decision_id(),
            "prior v9 stream reader preserves pending records when completed history is compacted away");
    StateFiles corrupt_files=files;
    const auto selected_before_restart=compacted->bank==0?"intent.a":"intent.b";
    require(corrupt_files.files.count(selected_before_restart)!=0 &&
            !corrupt_files.files[selected_before_restart].empty(),
            "compacted pending stream remains available for authentication fault injection");
    corrupt_files.files[selected_before_restart].back()^=1;
    RuntimeStateStore corrupt(corrupt_files,crypto,key);
    require(!corrupt.recover(0) && corrupt_files.files.at("application.head")==
            files.files.at("application.head"),
            "selected pending intent authentication failure preserves checkpoint authority");
    const auto compact_file=compacted->bank==0?"intent.a":"intent.b";
    const auto obsolete_file=compacted->bank==0?"intent.b":"intent.a";
    require(files.files.count(compact_file)!=0 && files.files.count(obsolete_file)==0,
            "selected compaction reclaims only the obsolete alternate bank");
    RuntimeStateStore compact_reboot(files,crypto,key);
    require(compact_reboot.recover(0) && compact_reboot.pending_rule_intents(32,pending) &&
            pending.size()==1 && pending.front().decision_id()==next_intent.decision_id() &&
            compact_reboot.match_rule_intent(intent,found_completed,exact_completed,completed) &&
            !found_completed && !exact_completed && !completed,
            "compacted pending survives restart without permanent completed history");
    const auto stable=files.files.at("application.head");
    require(compact_reboot.save_checkpoint(reducer,0) && files.files.at("application.head")==stable,
            "ordinary checkpoint retry preserves selected intent reference and bytes");
    const auto before_preselection_cut=compact_reboot.selected_intent_reference();
    files.fail_replace="application.head";
    require(!compact_reboot.compact_rule_intent_stream() &&
            files.files.at("application.head")==stable,
            "compaction cut before root publication retains old selected authority");
    files.fail_replace.clear();files.halted=false;
    RuntimeStateStore preselection_reboot(files,crypto,key);
    require(preselection_reboot.recover(0) &&
            preselection_reboot.selected_intent_reference()==before_preselection_cut &&
            preselection_reboot.pending_rule_intents(32,pending) && pending.size()==1 &&
            pending.front().decision_id()==next_intent.decision_id(),
            "recovery discards unselected compacted bank and preserves old obligations");
    const gs::hub::HubRuleDecisionReceipt next_receipt{next_intent.decision_id(),binding.home_id,
        binding.hub_device_id,binding.ownership_epoch};
    require(preselection_reboot.complete_rule_intent(reducer,0,next_receipt),
            "second exact completion establishes a fresh reclaimable frame");
    const auto before_postselection_root=files.files.at("application.head");
    files.persist_then_fail="application.head";
    require(!preselection_reboot.compact_rule_intent_stream() &&
            files.files.at("application.head")!=before_postselection_root,
            "post-publication compaction interruption leaves new root durable");
    files.persist_then_fail.clear();files.halted=false;
    RuntimeStateStore postselection_reboot(files,crypto,key);
    require(postselection_reboot.recover(0) &&
            postselection_reboot.pending_rule_intents(32,pending) && pending.empty() &&
            postselection_reboot.match_rule_intent(intent,found_completed,exact_completed,completed) &&
            !found_completed && !exact_completed && !completed &&
            postselection_reboot.match_rule_intent(next_intent,found_completed,exact_completed,completed) &&
            !found_completed && !exact_completed && !completed,
            "recovery after compacted root publication keeps exact completion but no local tombstone");
    const auto compact_ref=postselection_reboot.selected_intent_reference();
    require(compact_ref && compact_ref->bytes==0 && compact_ref->records==0 &&
            postselection_reboot.rule_intent_index_bytes()==0,
            "all-completed compaction releases durable history and selected-index allocation");
    require(postselection_reboot.save_checkpoint_with_rule_intents(reducer,0,{intent}) &&
            postselection_reboot.pending_rule_intents(32,pending) && pending.size()==1 &&
            pending.front().decision_id()==intent.decision_id() &&
            postselection_reboot.complete_rule_intent(reducer,0,receipt) &&
            postselection_reboot.compact_rule_intent_stream() &&
            postselection_reboot.rule_intent_index_bytes()==0,
            "exact duplicate can be retried through backend idempotency without unbounded local history");

    StateFiles growth_files;
    RuntimeStateStore growth(growth_files,crypto,key);
    gs::hub::HubRuntime growth_runtime(32,1024);
    Bytes growth_reducer;
    require(growth.recover(0) && gs::hub::HubCheckpointCodec::encode(growth_runtime,growth_reducer) &&
            growth.save_checkpoint(growth_reducer,0),"repeated-completion growth fixture initialized");
    const gs::hub::CloudAuthorityBinding growth_binding{"growth-home","growth-hub",1};
    std::vector<gs::hub::HubRuleDecisionIntent> growth_intents;
    for(unsigned sequence=0;sequence<80;++sequence) {
        gs::hub::HubRuleDecisionIntent value;
        value.source_event_key="growth-source-"+std::to_string(sequence);
        value.decision={gs::RuleSignalKind::MorningRoutineCompleted,gs::RuleTone::Expected,
            "growth-intent-"+std::to_string(sequence),"configured_sequence_complete",60,true,false};
        value.decided_at=1700000000+sequence;
        value.origin_home_id=growth_binding.home_id;
        value.origin_hub_device_id=growth_binding.hub_device_id;
        value.origin_ownership_epoch=growth_binding.ownership_epoch;
        growth_intents.push_back(std::move(value));
    }
    const gs::hub::storage::IntentStreamLimits growth_limits{256U*1024U,16U*1024U};
    require(growth.enable_rule_intent_stream(growth_reducer,0,
                std::vector<gs::hub::HubRuleDecisionIntent>(growth_intents.begin(),
                    growth_intents.begin()+8),growth_limits),
            "bounded first intent batch is selected");
    for(std::size_t first=8;first<growth_intents.size();first+=8) {
        const auto last=std::min(first+8,growth_intents.size());
        require(growth.save_checkpoint_with_rule_intents(growth_reducer,0,
                    std::vector<gs::hub::HubRuleDecisionIntent>(
                        growth_intents.begin()+static_cast<std::ptrdiff_t>(first),
                        growth_intents.begin()+static_cast<std::ptrdiff_t>(last))),
                "bounded intent batch extends the selected population");
    }
    const auto index_with_pending=growth.rule_intent_index_bytes();
    require(index_with_pending!=0,"pending intent index has bounded allocated bytes");
    for(const auto& value:growth_intents) {
        const gs::hub::HubRuleDecisionReceipt exact{value.decision_id(),growth_binding.home_id,
            growth_binding.hub_device_id,growth_binding.ownership_epoch};
        require(growth.complete_rule_intent(growth_reducer,0,exact),
                "exact backend completion releases one selected obligation");
    }
    require(growth.compact_rule_intent_stream() && growth.rule_intent_index_bytes()==0 &&
            growth.selected_intent_reference() && growth.selected_intent_reference()->bytes==0 &&
            growth.pending_rule_intents(32,pending) && pending.empty(),
            "eighty completion tombstones compact to an empty stream and release index memory");
    RuntimeStateStore growth_reboot(growth_files,crypto,key);
    require(growth_reboot.recover(0) && growth_reboot.rule_intent_index_bytes()==0 &&
            growth_reboot.pending_rule_intents(32,pending) && pending.empty(),
            "repeated completion compaction remains empty after restart");
    std::cout<<"WP1_INTENT_TOMBSTONE_RECLAIM completed=80 index_before="<<index_with_pending
        <<" index_after="<<growth_reboot.rule_intent_index_bytes()<<" stream_bytes_after="
        <<growth_reboot.selected_intent_reference()->bytes<<'\n';

    StateFiles limited_files;
    RuntimeStateStore limited(limited_files,crypto,key);
    gs::hub::HubRuntime limited_runtime(32,1024);
    Bytes limited_reducer;
    require(limited.recover(0) && gs::hub::HubCheckpointCodec::encode(limited_runtime,limited_reducer) &&
            limited.save_checkpoint(limited_reducer,0),"limited stream capacity fixture");
    const gs::hub::CloudAuthorityBinding limited_binding{"home","hub",1};
    const auto make_intent=[&](unsigned sequence) {
        gs::hub::HubRuleDecisionIntent value;
        value.source_event_key="timer-anchor-"+std::to_string(sequence);
        value.decision={gs::RuleSignalKind::MorningRoutineCompleted,gs::RuleTone::Expected,
            "morning-complete:"+value.source_event_key,"configured_sequence_complete",300,true,false};
        value.decided_at=1700000000+sequence;
        value.origin_home_id=limited_binding.home_id;
        value.origin_hub_device_id=limited_binding.hub_device_id;
        value.origin_ownership_epoch=limited_binding.ownership_epoch;
        return value;
    };
    const auto one=make_intent(1),two=make_intent(2),three=make_intent(3);
    const gs::hub::storage::IntentStreamLimits tight_limits{600,50};
    Bytes one_plain;Codec::Encoding one_encoding{};Bytes one_record;
    const bool one_valid=gs::hub::HubCheckpointCodec::encode_intent(one,one_plain) &&
        Codec::encode(one,nullptr,one_encoding,one_record);
    require(one_valid,"capacity fixture exact intent codec round trip input");
    std::cout << "WP1_INTENT_LIMIT_CODEC valid=" << one_valid
        << " canonical=" << one_plain.size() << " stored=" << one_record.size()
        << " frame_total=" << one_record.size()+gs::hub::storage::RuleIntentStream::frame_overhead+81 << '\n';
    const bool enabled_one=limited.enable_rule_intent_stream(limited_reducer,0,{one},tight_limits);
    const bool admitted_two=enabled_one && limited.save_checkpoint_with_rule_intents(limited_reducer,0,{two});
    const auto limited_after_two=limited.selected_intent_reference();
    if(!admitted_two) std::cout << "WP1_INTENT_LIMIT first=" << enabled_one
        << " selected_bytes=" << (limited_after_two?limited_after_two->bytes:0)
        << " pending_ok=" << limited.pending_rule_intents(32,pending) << " pending=" << pending.size()
        << " limit=" << tight_limits.maximum_bytes << '\n';
    require(admitted_two,
            "bounded stream accepts selected intents and completion escrows");
    const gs::hub::HubRuleDecisionReceipt one_receipt{one.decision_id(),limited_binding.home_id,
        limited_binding.hub_device_id,limited_binding.ownership_epoch};
    require(limited.complete_rule_intent(limited_reducer,0,one_receipt),
            "bounded stream selects exact completion");
    const auto before_auto_reclaim=limited.selected_intent_reference();
    std::uint64_t admitted_workspace=0, protected_intent_consumed=0;
    const bool automatic_workspace_ok=before_auto_reclaim &&
        limited.rule_intent_admission_workspace({three},admitted_workspace,
                                                protected_intent_consumed);
    const auto after_auto_reclaim=limited.selected_intent_reference();
    std::cout << "WP1_INTENT_AUTO_RECLAIM workspace_ok=" << automatic_workspace_ok
              << " before=" << (before_auto_reclaim?before_auto_reclaim->bytes:0)
              << " after=" << (after_auto_reclaim?after_auto_reclaim->bytes:0)
              << " workspace=" << admitted_workspace << '\n';
    require(automatic_workspace_ok,"admission reclaims completed payload when shared stream limit binds");
    require(after_auto_reclaim && after_auto_reclaim->bank!=before_auto_reclaim->bank &&
            after_auto_reclaim->bytes<before_auto_reclaim->bytes && admitted_workspace>0,
            "automatic compacted selection reduces stream before admission");
    require(limited.save_checkpoint_with_rule_intents(limited_reducer,0,{three}),
            "automatic reclamation is selected before admitting next obligation");
    RuntimeStateStore limited_reboot(limited_files,crypto,key);
    require(limited_reboot.recover(0) && limited_reboot.pending_rule_intents(32,pending) &&
            pending.size()==2 && pending[0].decision_id()==two.decision_id() &&
            pending[1].decision_id()==three.decision_id() &&
            limited_reboot.match_rule_intent(one,found_completed,exact_completed,completed) &&
            !found_completed && !exact_completed && !completed,
            "automatic reclamation preserves exact carry-in and admitted intent ledger");

    StateFiles reserve_files;
    RuntimeStateStore reserve_store(reserve_files,crypto,key);
    gs::hub::HubRuntime reserve_runtime(32,1024);
    Bytes reserve_reducer;
    require(reserve_store.recover(0) && gs::hub::HubCheckpointCodec::encode(reserve_runtime,reserve_reducer) &&
            reserve_store.save_checkpoint(reserve_reducer,0) &&
            reserve_store.enable_rule_intent_stream(reserve_reducer,0,{},
                gs::hub::storage::IntentStreamLimits{1800,800}),
            "ordinary and important intent reserve fixture");
    unsigned ordinary_admitted=0;bool ordinary_refused=false;
    for(unsigned sequence=10;sequence<80;++sequence) {
        const auto ordinary=make_intent(sequence);
        if(!reserve_store.save_checkpoint_with_rule_intents(reserve_reducer,0,{ordinary})) {
            ordinary_refused=true;break;
        }
        ++ordinary_admitted;
    }
    auto important=make_intent(99);
    important.decision.kind=gs::RuleSignalKind::DoorLeftOpen;
    important.decision.tone=gs::RuleTone::Concern;
    important.decision.stable_key="door-left-open:important-99";
    important.decision.reason="important-door-concern";
    auto resolution=make_intent(100);
    resolution.decision.kind=gs::RuleSignalKind::DoorClosedAfterLongOpen;
    resolution.decision.stable_key="door-left-open:prior-open-100";
    resolution.decision.reason="door_closed";
    resolution.decision.resolves_prior=true;
    require(ordinary_refused && ordinary_admitted>0 &&
            reserve_store.save_checkpoint_with_rule_intents(reserve_reducer,0,{important}) &&
            reserve_store.save_checkpoint_with_rule_intents(reserve_reducer,0,{resolution}) &&
            reserve_store.pending_rule_intents(32,pending) && pending.size()==ordinary_admitted+2 &&
            pending[pending.size()-2].decision_id()==important.decision_id() &&
            pending.back().decision_id()==resolution.decision_id(),
            "ordinary exhaustion preserves protected concern and expected-tone clear reserves");
    RuntimeStateStore reserve_reboot(reserve_files,crypto,key);
    require(reserve_reboot.recover(0) && reserve_reboot.pending_rule_intents(32,pending) &&
            pending.size()==ordinary_admitted+2 && pending[pending.size()-2].decision_id()==important.decision_id() &&
            pending.back().decision_id()==resolution.decision_id(),
            "reserve class and exact decision order survive restart");
    const auto ordinary_after_restart=make_intent(101);
    auto protected_after_restart=make_intent(102);
    protected_after_restart.decision.kind=gs::RuleSignalKind::UnusualNightBathroomActivity;
    protected_after_restart.decision.tone=gs::RuleTone::Concern;
    protected_after_restart.decision.stable_key="night-bathroom:protected-102";
    protected_after_restart.decision.reason="night_visit_threshold_exceeded";
    require(!reserve_reboot.save_checkpoint_with_rule_intents(reserve_reducer,0,{ordinary_after_restart}) &&
            reserve_reboot.save_checkpoint_with_rule_intents(reserve_reducer,0,{protected_after_restart}) &&
            reserve_reboot.pending_rule_intents(32,pending) && pending.size()==ordinary_admitted+3 &&
            pending.back().decision_id()==protected_after_restart.decision_id(),
            "restart reconstructs ordinary saturation while preserving important-intent admission");
    std::cout << "WP1_INTENT_RESERVE PASS ordinary_admitted=" << ordinary_admitted
              << " protected_concern=accepted expected_tone_clear=accepted\n";
}
#endif
void interruption_tests() {
    gs::host::security::OpenSslCommissioningCrypto crypto;const auto key=storage_key();
    for(const auto& failure: {std::string("append"),std::string("identity.head")}) {
        MemorySegments segments(4U*1024U*1024U); StateFiles files;
        DurableEventOutbox outbox(segments,crypto,key);require(outbox.recover()==OutboxRecovery::Empty,"empty fixture");
        OutboxJournalBackend backend(outbox);RuntimeStateStore state(files,crypto,key);
        gs::hub::HubRuntime runtime(32,backend);runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(),"initialize");auto e=event(1);runtime.authorize_node(e.key.source_id,e.key.session_id,true);
        if(failure=="append")files.partial_append=true;else files.fail_replace=failure;
        require(runtime.radio_callback(e),"queue");const auto r=runtime.run_state_once(100);
        require(r&&r->ack==gs::AckClass::Rejected&&outbox.record_count()==0,"identity interruption before body no ACK");
        files.halted=false;files.fail_replace.clear();
        RuntimeStateStore recovery(files,crypto,key);gs::hub::HubRuntime reboot(32,backend);reboot.bind_runtime_state(recovery);
        require(reboot.restore_from_journal(),"unpublished identity tail recovered");
        reboot.authorize_node(e.key.source_id,e.key.session_id,true);require(reboot.radio_callback(e),"retry");
        require(reboot.run_state_once(101)->ack==gs::AckClass::Durable,"retry commits");
    }
    // Published identity, failed event head. Recovery allows exactly one staged key.
    MemorySegments segments(4U*1024U*1024U);StateFiles files;
    DurableEventOutbox outbox(segments,crypto,key);require(outbox.recover()==OutboxRecovery::Empty,"empty");
    OutboxJournalBackend backend(outbox);RuntimeStateStore state(files,crypto,key);gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);require(runtime.restore_from_journal(),"init");
    gs::ActivityRuleConfig activity_config;
    activity_config.morning_start_minute = 0;
    activity_config.morning_end_minute = 200;
    runtime.configure_activity_rules(activity_config);
    auto first=event(1);runtime.authorize_node(first.key.source_id,first.key.session_id,true);
    require(runtime.radio_callback(first)&&runtime.run_state_once(100)->ack==gs::AckClass::Durable,"first publication");
    auto e=event(3);segments.fail_next_publication();
    require(runtime.radio_callback(e),"queue");require(runtime.run_state_once(100)->ack==gs::AckClass::Rejected,"unpublished body no ACK");
    DurableEventOutbox recovered(segments,crypto,key);require(recovered.recover()==OutboxRecovery::Ready,"body staged behind existing root");
    OutboxJournalBackend rb(recovered);RuntimeStateStore rs(files,crypto,key);gs::hub::HubRuntime rr(32,rb);rr.bind_runtime_state(rs);
    require(rr.restore_from_journal(),"staged identity recovery");rr.authorize_node(e.key.source_id,e.key.session_id,true);
    require(rr.radio_callback(e)&&rr.run_state_once(999)->ack==gs::AckClass::Durable,"original context retry");
    require(rs.identities()==2,"retry no duplicate identity");

    MemorySegments reference_segments(4U*1024U*1024U);StateFiles reference_files;
    DurableEventOutbox reference_outbox(reference_segments,crypto,key);
    require(reference_outbox.recover()==OutboxRecovery::Empty,"reference begins empty");
    OutboxJournalBackend reference_backend(reference_outbox);
    RuntimeStateStore reference_state(reference_files,crypto,key);
    gs::hub::HubRuntime reference(32,reference_backend);
    reference.bind_runtime_state(reference_state);
    require(reference.restore_from_journal(),"reference checkpoint initializes");
    reference.configure_activity_rules(activity_config);
    auto reference_first=event(1);
    reference.authorize_node(reference_first.key.source_id,reference_first.key.session_id,true);
    require(reference.radio_callback(reference_first) &&
            reference.run_state_once(100)->ack==gs::AckClass::Durable,
            "reference first event commits with original local-time context");
    reference.authorize_node(e.key.source_id,e.key.session_id,true);
    require(reference.radio_callback(e) && reference.run_state_once(100)->ack==gs::AckClass::Durable,
            "reference retry event commits with persisted local-time context");
    Bytes recovered_checkpoint, reference_checkpoint;
    std::uint64_t recovered_boundary=0, reference_boundary=0;
    bool recovered_checkpoint_found=false, reference_checkpoint_found=false;
    require(rs.load_checkpoint(recovered_checkpoint,recovered_boundary,recovered_checkpoint_found) &&
            reference_state.load_checkpoint(reference_checkpoint,reference_boundary,
                                             reference_checkpoint_found) &&
            recovered_checkpoint_found && reference_checkpoint_found &&
            recovered_boundary==reference_boundary &&
            recovered_checkpoint==reference_checkpoint,
            "retry uses the original persisted time context for reducer state");
}
void published_checkpoint_interruption() {
    gs::host::security::OpenSslCommissioningCrypto crypto;const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);StateFiles files;
    DurableEventOutbox outbox(segments,crypto,key);require(outbox.recover()==OutboxRecovery::Empty,"empty");
    OutboxJournalBackend backend(outbox);RuntimeStateStore state(files,crypto,key);gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);require(runtime.restore_from_journal(),"init");
    auto e=event(1);runtime.authorize_node(e.key.source_id,e.key.session_id,true);
    files.persist_then_fail="application.head";
    require(runtime.radio_callback(e)&&runtime.run_state_once(100)->ack==gs::AckClass::Rejected,"crash after publication before ACK");
    files.halted=false;files.persist_then_fail.clear();
    RuntimeStateStore recovered(files,crypto,key);gs::hub::HubRuntime reboot(32,backend);reboot.bind_runtime_state(recovered);
    require(reboot.restore_from_journal(),"new published checkpoint recovery");
    reboot.authorize_node(e.key.source_id,e.key.session_id,true);
    require(reboot.radio_callback(e),"retry queued");
    auto result=reboot.run_state_once(999);
    require(result && result->ack==gs::AckClass::Durable && !result->state_changed && result->rule_signals.empty(),"published state not repeated");
}

void timer_and_scale_tests() {
    gs::host::security::OpenSslCommissioningCrypto crypto;const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);StateFiles files;
    DurableEventOutbox outbox(segments,crypto,key);require(outbox.recover()==OutboxRecovery::Empty,"empty");
    OutboxJournalBackend backend(outbox);RuntimeStateStore state(files,crypto,key);gs::hub::HubRuntime runtime(32,backend);
    runtime.bind_runtime_state(state);require(runtime.restore_from_journal(),"fresh");
    const auto fresh=files.files;
    files.files.erase("application.head");
    RuntimeStateStore lost(files,crypto,key);require(!lost.recover(0),"missing checkpoint detected before any event");
    files.files=fresh;
    RuntimeStateStore unsupported(files,crypto,key);require(unsupported.recover(0),"valid fresh restore");
    require(unsupported.save_checkpoint(Bytes{9,0,0,0},0),"authenticated unsupported schema fixture");
    gs::hub::HubRuntime wrong_schema(32,backend);wrong_schema.bind_runtime_state(unsupported);
    require(!wrong_schema.restore_from_journal()&&!wrong_schema.durable_admission_open(),"unsupported checkpoint closes admission");
    files.files=fresh;
    runtime.authorize_node("room1",42,true);
    gs::RoutineConfig config;config.window_id="timer";config.start_at=1;config.end_at=110;config.grace_end_at=120;
    runtime.start_window(config,gs::HomeMode::Home);runtime.start_activity_monitor(1);
    auto heartbeat=event(1);heartbeat.kind=gs::EventKind::Heartbeat;
    require(runtime.radio_callback(heartbeat)&&runtime.run_state_once(100)->ack==gs::AckClass::Durable,"coverage event");
    require(runtime.deadline(130,true).create,"deadline creates once");
    require(!runtime.deadline(100,false).create,"untrusted time suppresses conclusion");
    RuntimeStateStore recovered(files,crypto,key);gs::hub::HubRuntime reboot(32,backend);reboot.bind_runtime_state(recovered);
    require(reboot.restore_from_journal(),"timer checkpoint restore");
    require(!reboot.deadline(130,true).create,"deadline latch prevents repeated external effect");
#ifndef GS148_OLD_READER
    auto revised = config;
    revised.grace_end_at = 140;
    require(!reboot.start_window(revised, gs::HomeMode::Home) &&
            !reboot.deadline(140, true).create &&
            reboot.routine_state().missing_incident_created,
            "same selected window defers revised policy after restart");
#endif
    gs::hub::CoverageTracker coverage(300);coverage.require_node("room1");coverage.observe("room1",500);
    require(coverage.current(499)==gs::CoverageState::Unknown,"backward clock no invented coverage");
    require(coverage.current(801)==gs::CoverageState::Unknown,"stale coverage no activity claim");
    // No active evidence-collecting window: test scalable storage rather than
    // silently enlarge the bounded routine checkpoint schema.
    config.enabled=false;config.window_id="timer-next";
    runtime.start_window(config,gs::HomeMode::Home);
    std::uint32_t identity_at_high_records=0;
    for(std::uint64_t i=2;i<=6556;++i) {
        auto e=event(i);require(runtime.radio_callback(e),"scale queues");
        auto r=runtime.run_state_once(100);
        require(r && r->ack==gs::AckClass::Durable,"scale checkpoint admission");
        if(i==3278) identity_at_high_records=state.identity_bytes();
    }
    RuntimeStateStore scale(files,crypto,key);gs::hub::HubRuntime rr(32,backend);rr.bind_runtime_state(scale);
    require(rr.restore_from_journal(),"6556 checkpoint recovery");
    bool found=false;require(scale.contains_identity(event(129).key,found)&&found,"identity 129");
    require(scale.contains_identity(event(385).key,found)&&found,"identity 385");
    require(scale.contains_identity(event(3278).key,found)&&found,"identity 3278");
    require(scale.contains_identity(event(6556).key,found)&&found,"identity 6556");
    std::cout<<"identity_3278_bytes="<<identity_at_high_records
             <<" identity_6556_bytes="<<scale.identity_bytes()
             <<" checkpoint_bytes="<<scale.checkpoint_bytes()
             <<" outbox_index_bytes="<<outbox.index_memory_bytes()
             <<" runtime_object_bytes="<<sizeof(gs::hub::HubRuntime)<<"\n";
}

#ifndef GS148_OLD_READER
// Current-reader ACK regression uses the newer exact-content journal API.
void backend_completion_lifecycle_tests() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    DurableEventOutbox outbox(segments,crypto,key);
    require(outbox.recover()==OutboxRecovery::Empty,"completion fixture empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubJournal journal(0);
    require(journal.attach_backend(backend),"completion backend attached");
    const auto committed=event(9001);
    require(journal.commit(committed)==gs::hub::CommitResult::Stored,"completion body durable");
    gs::hub::CloudSync cloud(journal);
    cloud.set_connected(true,0);
    require(cloud.next_batch(0,4).size()==1,"pending body selected");

    ScriptedBackendTransport transport;
    transport.reply={gs::hub::BackendReplyStatus::NetworkFailure,committed.key,false,false};
    require(cloud.drive_batch(transport,"home",0,4)==1,"network attempt executed");
    bool completed=false;
    require(outbox.backend_completed(committed.key.str(),completed)&&!completed,
            "network attempt does not complete body");
    require(cloud.next_batch(1001,4).size()==1,"lost reply remains retryable");

    auto wrong=committed.key;wrong.sequence++;
    transport.reply={gs::hub::BackendReplyStatus::Committed,wrong,true,false};
    require(cloud.drive_batch(transport,"home",1001,4)==1,"wrong-key reply processed");
    require(outbox.backend_completed(committed.key.str(),completed)&&!completed,
            "wrong identity cannot complete body");

    transport.reply={gs::hub::BackendReplyStatus::Committed,committed.key,true,true};
    require(cloud.drive_batch(transport,"home",6001,4)==1,"authenticated duplicate commit retry");
    require(outbox.backend_completed(committed.key.str(),completed)&&completed,
            "exact authenticated completion published");
    const auto completion_count=outbox.backend_completed_count();
    require(completion_count == 1, "exactly one original completion");
    const auto receipt_bytes = outbox.completion_bytes();
    const auto nonce_count = segments.all_completion_nonces.size();
    Bytes original_head;
    bool found = false;
    std::size_t actual = 0;
    Bytes original_receipts(static_cast<std::size_t>(receipt_bytes));
    require(segments.read_completion_publication(original_head, found) && found &&
            segments.read_completion(0, original_receipts.data(), original_receipts.size(), actual) &&
            actual == original_receipts.size(), "capture original completion evidence");
    std::size_t extra_publications = 0;
    segments.after_completion_publication = [&]() { ++extra_publications; };
    const auto verify_repeated_acks = [&](gs::hub::CloudSync& sync, DurableEventOutbox& store,
                                          gs::hub::HubJournal& current_journal) {
        for (unsigned retry = 0; retry < 100; ++retry) {
            require(sync.handle_backend_reply(committed.key, transport.reply, 6002 + retry)==
                        gs::hub::BackendReceiptResult::Completed &&
                    store.healthy() && !current_journal.storage_fault() &&
                    store.backend_completed_count() == completion_count &&
                    store.completion_bytes() == receipt_bytes,
                    "repeated valid ACK remains an idempotent completion");
        }
        Bytes observed_head, observed_receipts(original_receipts.size());
        require(segments.read_completion_publication(observed_head, found) && found &&
                observed_head == original_head &&
                segments.read_completion(0, observed_receipts.data(), observed_receipts.size(), actual) &&
                actual == observed_receipts.size() && observed_receipts == original_receipts &&
                segments.all_completion_nonces.size() == nonce_count && extra_publications == 0 &&
                current_journal.matches_event(committed),
                "duplicate ACKs preserve completion evidence and original event content");
    };
    verify_repeated_acks(cloud, outbox, journal);
    require(cloud.next_batch(6002,4).empty(),"completed body omitted from pending sync");

    DurableEventOutbox rebooted(segments,crypto,key);
    require(rebooted.recover()==OutboxRecovery::Ready,"completion survives outbox reboot");
    OutboxJournalBackend reboot_backend(rebooted);
    gs::hub::HubJournal reboot_journal(0);
    require(reboot_journal.attach_backend(reboot_backend),"reboot completion backend attached");
    gs::hub::CloudSync reboot_cloud(reboot_journal);
    reboot_cloud.set_connected(true,6000);
    require(reboot_cloud.next_batch(6000,4).empty() &&
            reboot_journal.cloud_completed(committed.key),
            "reboot preserves completion and suppresses replay");
    verify_repeated_acks(reboot_cloud, rebooted, reboot_journal);
    segments.after_completion_publication = {};

    const auto next = event(9002);
    require(reboot_journal.commit(next) == gs::hub::CommitResult::Stored,
            "new event admitted after repeated ACKs and restart");
    const auto batch = reboot_cloud.next_batch(7000, 4);
    require(batch.size() == 1 && batch.front().key.str() == next.key.str() &&
            reboot_journal.matches_event(batch.front()),
            "new event remains eligible for delivery with original content");
    transport.reply = {gs::hub::BackendReplyStatus::Committed, next.key, true, false};
    require(reboot_cloud.drive_batch(transport, "home", 7000, 4) == 1 &&
            rebooted.healthy() && rebooted.backend_completed_count() == 2 &&
            reboot_cloud.next_batch(7001, 4).empty(),
            "unrelated event completes normally after duplicate ACKs");
    std::cout << "PASS: 100 repeated valid ACKs before and after restart, unchanged receipts, later event delivered\n";
}
#endif

void sparse_checkpoint_replay_tests() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);StateFiles files;
    DurableEventOutbox outbox(segments,crypto,key);
    require(outbox.recover()==OutboxRecovery::Empty,"sparse source empty");
    OutboxJournalBackend backend(outbox);RuntimeStateStore state(files,crypto,key);
    gs::hub::HubRuntime source(32,backend);source.bind_runtime_state(state);
    require(source.restore_from_journal(),"sparse source initialized");
    source.authorize_node("room1",42,true);
    for(std::uint64_t sequence=1;sequence<=3;++sequence) {
        auto e=event(sequence);
        e.kind=sequence==1 ? gs::EventKind::Heartbeat :
              sequence==2 ? gs::EventKind::DoorOpen : gs::EventKind::CallFamily;
        require(source.radio_callback(e)&&source.run_state_once(100)->ack==gs::AckClass::Durable,
                "checkpoint prefix event committed");
    }
    const auto prefix_segments=segments;
    const auto prefix_files=files;
    auto fourth=event(4);
    fourth.kind=gs::EventKind::DoorClosed;

    MemorySegments expected_segments=prefix_segments;StateFiles expected_files=prefix_files;
    DurableEventOutbox expected_outbox(expected_segments,crypto,key);
    require(expected_outbox.recover()==OutboxRecovery::Ready,"expected prefix recovered");
    OutboxJournalBackend expected_backend(expected_outbox);
    RuntimeStateStore expected_state(expected_files,crypto,key);
    gs::hub::HubRuntime uninterrupted(32,expected_backend);
    uninterrupted.bind_runtime_state(expected_state);
    require(uninterrupted.restore_from_journal(),"expected prefix runtime restored");
    uninterrupted.authorize_node("room1",42,true);
    require(uninterrupted.radio_callback(fourth)&&
            uninterrupted.run_state_once(100)->ack==gs::AckClass::Durable,
            "uninterrupted fourth transition");
    Bytes expected;require(gs::hub::HubCheckpointCodec::encode(uninterrupted,expected),
                           "uninterrupted checkpoint encoded");

    RuntimeStateStore staged_state(files,crypto,key);
    require(staged_state.recover(3)&&staged_state.prepare_identity(fourth,4,100)&&
            staged_state.confirm_event_publication(4),"sparse event identity committed");
    SparseOrdinalBackend sparse;
    sparse.highwater=4;sparse.retained.push_back({4,fourth});
    RuntimeStateStore sparse_state(files,crypto,key);
    gs::hub::HubRuntime recovered(32,sparse);recovered.bind_runtime_state(sparse_state);
    require(recovered.restore_from_journal(),"checkpoint plus sparse ordinal tail recovered");
    Bytes actual;require(gs::hub::HubCheckpointCodec::encode(recovered,actual)&&actual==expected,
                         "sparse replay equals uninterrupted state");

    auto gap_files=prefix_files;
    RuntimeStateStore gap_writer(gap_files,crypto,key);
    require(gap_writer.recover(3),"gap fixture recovered");
    require(gap_writer.prepare_identity(fourth,4,100)&&gap_writer.confirm_event_publication(4),
            "missing checkpoint-tail body identity committed");
    const auto fifth=event(5);
    require(gap_writer.prepare_identity(fifth,5,100)&&gap_writer.confirm_event_publication(5),
            "uncheckpointed gap identity staged");
    SparseOrdinalBackend gap;
    gap.highwater=5;gap.retained.push_back({5,fifth});
    RuntimeStateStore gap_state(gap_files,crypto,key);
    gs::hub::HubRuntime rejected(32,gap);rejected.bind_runtime_state(gap_state);
    require(!rejected.restore_from_journal()&&!rejected.durable_admission_open(),
            "uncheckpointed missing body fails closed");
}

struct NodeRetirementProof {
    std::uint64_t highwater{0};
    bool allow{true};
    std::uint32_t owner_session{42};
};
bool node_report_covers_event(void* opaque, std::uint64_t,
        const std::string& canonical_key, const Bytes& payload) {
    const auto& proof = *static_cast<NodeRetirementProof*>(opaque);
    gs::DomainEvent event;
    if (!proof.allow || !gs::hub::HubJournal::decode_event_payload(payload, event) ||
        event.key.str() != canonical_key || event.key.source_id != "room1" ||
        event.key.physical_device_id != "device-room1" || event.key.session_id != proof.owner_session ||
        event.key.sequence > proof.highwater) return false;
    return true;
}

void complete_outbox_cycle(gs::hub::HubRuntime& runtime, std::uint64_t first,
                           std::uint64_t last) {
    gs::hub::CloudSync cloud(runtime.journal());
    cloud.set_connected(true, first);
    for (std::uint64_t sequence = first; sequence <= last; ++sequence) {
        const gs::EventKey key("room1", 42, sequence, "device-room1");
        const gs::hub::BackendCommitReply receipt{
            gs::hub::BackendReplyStatus::Committed, key, true, false};
        require(cloud.handle_backend_reply(key, receipt, sequence) ==
                    gs::hub::BackendReceiptResult::Completed,
                "only exact authenticated backend receipts publish completion");
    }
}

struct RetainedIdentityCapture {
    std::vector<gs::hub::storage::IdentityCompactionRecord> records;
};
bool capture_retained_identity(void* opaque,
        const gs::hub::storage::IdentityCompactionRecord& record) {
    static_cast<RetainedIdentityCapture*>(opaque)->records.push_back(record);
    return true;
}

void identity_compaction_planning_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    OutboxLimits outbox_limits;
    outbox_limits.body_retirement_enabled=true;
    DurableEventOutbox outbox(segments, crypto, key, outbox_limits);
    require(outbox.recover() == OutboxRecovery::Empty,
            "identity plan fixture starts with empty outbox");
    RuntimeStateStore state(files, crypto, key);
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    runtime.authorize_node("room1", 42, true);
    require(runtime.restore_from_journal(), "identity plan runtime recovery");

    auto legacy = gs::domain_event_from_node_message(make_message(1), 0);
    legacy.key.physical_device_id = "device-room1";
    require(runtime.radio_callback(legacy) &&
            runtime.run_state_once(100)->ack == gs::AckClass::Durable,
            "legacy identity row admitted before owner fence and retained in plan");
    std::array<std::uint8_t, 32> binding{};
    binding.fill(0x3d);
    const auto second = make_message(2);
    require(runtime.authenticated_radio_message_callback(second, "room1", "device-room1",
                42, 0, 2000, 0, 3, binding) &&
            runtime.run_state_once(200)->ack == gs::AckClass::Durable,
            "owner-bound identity row admitted after legacy row");

    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch = 7;
    snapshot.generation = 1;
    snapshot.occupancy_mask = 1;
    auto& node = snapshot.nodes[0];
    node.binding_digest = binding;
    node.enrollment_generation = 3;
    node.report_generation = 1;
    node.report_hmac.fill(0x22);
    node.current_origin_session = 42;
    node.durable_admission_highwater = 2;
    node.pending_count = 1;
    node.pending[0] = {42, 2};
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank = 0;
    reference.generation = 1;
    reference.digest.fill(0x44);
    require(outbox.publish_replay_fence(7, reference, 2) &&
            runtime.bind_replay_fence(snapshot, 7, reference, outbox),
            "identity plan is bound to the selected durable fence");
    complete_outbox_cycle(runtime, 1, 2);

    RetainedIdentityCapture retained;
    IdentityCompactionPlan plan;
    const auto original_bytes = state.identity_bytes();
    const auto original_log = files.files.at("identity.log");
    const auto original_head = files.files.at("identity.head");
    require(runtime.plan_identity_compaction(capture_retained_identity, &retained, plan) &&
            plan.complete && plan.source_records == 2 && plan.retained_records == 2 &&
            plan.fenced_records == 0 && retained.records.size() == 2,
            "pending owner-bound and legacy rows are retained");
    require(plan.candidate_record_bytes == original_bytes &&
            retained.records[0].original_ordinal == 1 &&
            retained.records[1].original_ordinal == 2 &&
            retained.records[0].local_minute == std::optional<std::uint16_t>{100} &&
            retained.records[1].local_minute == std::optional<std::uint16_t>{200} &&
            retained.records[1].event_key == gs::EventKey(
                "room1", 42, 2, "device-room1").str() &&
            retained.records[1].owner.authenticated() &&
            retained.records[1].owner.enrollment_generation == 3 &&
            std::any_of(retained.records[1].payload_digest.begin(),
                retained.records[1].payload_digest.end(), [](std::uint8_t b) { return b != 0; }),
            "pending and legacy metadata remain ordered in planned output");

    node.pending_count = 0;
    node.durable_admission_highwater = 1;
    reference.generation = 2;
    reference.bank = 1;
    reference.digest.fill(0x55);
    snapshot.generation = 2;
    require(outbox.publish_replay_fence(7, reference, 2) &&
            runtime.bind_replay_fence(snapshot, 7, reference, outbox),
            "retirement high-water advances only through the covered prefix");
    retained.records.clear();
    require(runtime.plan_identity_compaction(capture_retained_identity, &retained, plan) &&
            plan.fenced_records == 0 && plan.retained_records == 2,
            "sequence above a gap boundary remains retained");

    node.durable_admission_highwater = 2;
    reference.generation = 3;
    reference.bank = 2;
    reference.digest.fill(0x56);
    snapshot.generation = 3;
    require(outbox.publish_replay_fence(7, reference, 2) &&
            runtime.bind_replay_fence(snapshot, 7, reference, outbox),
            "drained authenticated report advances the retirement fence");
    retained.records.clear();
    require(runtime.plan_identity_compaction(capture_retained_identity, &retained, plan) &&
            plan.complete && plan.source_records == 2 && plan.retained_records == 2 &&
            plan.fenced_records == 0 && retained.records.size() == 2 &&
            retained.records[0].original_ordinal == 1 &&
            retained.records[1].original_ordinal == 2 &&
            plan.candidate_record_bytes == plan.source_bytes,
            "eligible identity remains exact while its event body is still retained");
    require(files.files.at("identity.log") == original_log &&
            files.files.at("identity.head") == original_head &&
            state.identity_bytes() == original_bytes,
            "planning does not modify the authoritative original ledger");
    const auto successful_plan = plan;
    std::cout << "identity_plan_original_bytes=" << successful_plan.source_bytes
              << " candidate_record_bytes=" << successful_plan.candidate_record_bytes
              << " retained=" << successful_plan.retained_records
              << " fenced=" << successful_plan.fenced_records
              << " event_body_dependency=retained extra_flash_reclaimed=0\n";
    retained.records.clear();
    require(runtime.plan_identity_compaction(capture_retained_identity, &retained, plan) &&
            plan.candidate_digest == successful_plan.candidate_digest &&
            plan.source_head_digest == successful_plan.source_head_digest &&
            plan.candidate_record_bytes == successful_plan.candidate_record_bytes,
            "repeated preparation is deterministic and leaves original authoritative");

    DurableEventOutbox reboot_outbox(segments, crypto, key);
    require(reboot_outbox.recover() == OutboxRecovery::Ready,
            "identity plan reboot recovers current outbox");
    OutboxJournalBackend reboot_backend(reboot_outbox);
    RuntimeStateStore reboot_state(files, crypto, key);
    gs::hub::HubRuntime reboot_runtime(32, reboot_backend);
    reboot_runtime.bind_runtime_state(reboot_state);
    reboot_runtime.authorize_node("room1", 42, true);
    require(reboot_runtime.restore_from_journal() &&
            reboot_runtime.bind_replay_fence(snapshot, 7, reference, reboot_outbox),
            "identity plan reboot restores selected fence and exact identities");
    retained.records.clear();
    IdentityCompactionPlan reboot_plan;
    require(reboot_runtime.plan_identity_compaction(capture_retained_identity,
                &retained, reboot_plan) &&
            reboot_plan.candidate_digest == successful_plan.candidate_digest,
            "reboot reproduces the same guarded compaction plan");

    auto changed_reference = reference;
    changed_reference.generation = 4;
    changed_reference.bank = 0;
    changed_reference.digest.fill(0x66);
    struct FenceChangeContext {
        gs::hub::HubRuntime* runtime;
        DurableEventOutbox* outbox;
        gs::hub::durable::RetirementSnapshot snapshot;
        gs::hub::durable::ReportSnapshotReference reference;
        bool changed{false};
    } change{&reboot_runtime, &reboot_outbox, snapshot, changed_reference};
    auto change_fence_during_visit = [](void* opaque,
            const IdentityCompactionRecord& record) {
        auto& state = *static_cast<FenceChangeContext*>(opaque);
        if (!state.changed) {
            state.snapshot.generation = state.reference.generation;
            if (state.outbox->publish_replay_fence(7, state.reference, 2) &&
                state.runtime->bind_replay_fence(state.snapshot, 7,
                    state.reference, *state.outbox)) state.changed = true;
        }
        return state.changed && !record.event_key.empty();
    };
    require(!reboot_runtime.plan_identity_compaction(change_fence_during_visit,
                &change, reboot_plan) && change.changed && !reboot_plan.complete,
            "fence change during iteration invalidates the plan");
    require(files.files.at("identity.log") == original_log &&
            files.files.at("identity.head") == original_head,
            "invalidated plan leaves the authoritative original unchanged");

    // The plan is a lower bound on temporary bytes: any available space below
    // this amount is necessarily insufficient even before envelope overhead.
    retained.records.clear();
    require(reboot_runtime.plan_identity_compaction(capture_retained_identity,
                &retained, reboot_plan), "plan can be regenerated after fence change");
    require(reboot_plan.candidate_record_bytes > 0 &&
            reboot_plan.minimum_temporary_bytes == reboot_plan.candidate_record_bytes &&
            reboot_plan.minimum_temporary_bytes - 1U < reboot_plan.minimum_temporary_bytes,
            "temporary capacity below the record lower bound is insufficient");

    auto& corrupt_log = files.files.at("identity.log");
    corrupt_log[4] ^= 0x80;
    retained.records.clear();
    require(!reboot_runtime.plan_identity_compaction(capture_retained_identity,
                &retained, reboot_plan) && reboot_plan.blocked_records != 0,
            "corrupt authenticated identity row blocks planning");
}

void identity_generation_compaction_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    const auto classify=[](void*,const IdentityCompactionRecord& record) {
        return (record.original_ordinal==1 || record.original_ordinal==3)
            ? IdentityCompactionDisposition::Fenced : IdentityCompactionDisposition::Retain;
    };
    const auto authority_ok=[](void*) { return true; };
    gs::security::Key32 fence_digest{};fence_digest[0]=0x71;
    IdentityOwnerEvidence owner;owner.enrollment_slot=0;owner.enrollment_generation=9;
    owner.binding_digest[0]=0x44;

    StateFiles files;
    RuntimeStateStore state(files,crypto,key);
    require(state.recover(0),"compaction source recovery");
    for(std::uint64_t ordinal=1;ordinal<=3;++ordinal)
        require(state.prepare_identity(event(ordinal),ordinal,
            static_cast<std::uint16_t>(ordinal),&owner),"compaction identity append");
    require(state.confirm_event_publication(3),"compaction source publication");
    require(state.save_checkpoint(Bytes{1,2,3},3),"compaction checkpoint prerequisite");
    std::uint64_t total=0,used_before=0,used_after=0;
    require(files.state_capacity(total,used_before),"capacity before compaction");
    const auto original_bytes=state.identity_bytes();
    IdentityCompactionPlan plan;
    require(state.compact_identity(classify,nullptr,Bytes{'R','F',1},7,4,0,fence_digest,
                authority_ok,nullptr,4096,plan),"identity generation cutover");
    require(plan.complete && plan.retained_records==1 && plan.fenced_records==2,
            "mixed generation classification");
    require(state.identity_bytes()<original_bytes,"compacted generation is smaller");
    bool found=false;
    require(state.contains_identity(event(1).key,found)&&!found,"fenced identity omitted");
    require(state.contains_identity(event(2).key,found)&&found,"required identity retained");
    require(state.contains_identity(event(3).key,found)&&!found,"second fenced identity omitted");
    std::optional<std::uint16_t> minute;
    require(state.identity_context(event(2).key,2,minute)&&minute==2,
            "sparse original ordinal and timing retained");
    require(files.state_capacity(total,used_after)&&used_after<used_before,
            "host storage adapter reports released file capacity");
    require(files.files.count("identity.log")==0 && files.files.count("identity.a")==1,
            "new generation authoritative and old file removed");
    RuntimeStateStore reboot(files,crypto,key);
    require(reboot.recover(3),"compacted generation reboot");
    require(reboot.compaction_authority_matches(7,4,0,fence_digest),
            "reboot preserves fence authority binding");
    auto conflicting_fence_digest=fence_digest;conflicting_fence_digest[0]^=0x80;
    require(!reboot.compaction_authority_matches(7,3,0,fence_digest) &&
            !reboot.compaction_authority_matches(8,4,0,fence_digest) &&
            !reboot.compaction_authority_matches(7,4,0,conflicting_fence_digest),
            "stale generation, different epoch, or conflicting NVS fence fails closed");
    require(reboot.identity_context(event(2).key,2,minute)&&minute==2,
            "reboot sparse ordinal lookup");
    StateFiles corrupt_root_files=files;
    corrupt_root_files.files.at("identity.head")[45]^=0x80;
    RuntimeStateStore corrupt_root(corrupt_root_files,crypto,key);
    require(!corrupt_root.recover(3),"corrupt compacted authority root fails closed");

    const auto crash_case=[&](const std::string& point,bool root_published) {
        StateFiles crash_files;
        RuntimeStateStore writer(crash_files,crypto,key);
        require(writer.recover(0),"crash source recover");
        for(std::uint64_t ordinal=1;ordinal<=3;++ordinal)
            require(writer.prepare_identity(event(ordinal),ordinal,{},&owner),"crash source append");
        require(writer.confirm_event_publication(3),"crash source highwater");
        require(writer.save_checkpoint(Bytes{4,5,6},3),"crash source checkpoint");
        if(point=="during_candidate")crash_files.partial_append=true;
        if(point=="candidate_corrupt")crash_files.corrupt_candidate_sync=true;
        if(point=="before_root")crash_files.fail_replace="identity.head";
        if(point=="after_root")crash_files.persist_then_fail="identity.head";
        if(point=="during_cleanup")crash_files.fail_remove="identity.log";
        IdentityCompactionPlan interrupted;
        require(!writer.compact_identity(classify,nullptr,Bytes{'R','F',1},7,4,0,
                    fence_digest,authority_ok,nullptr,4096,interrupted),
                "crash cut returns interrupted operation");
        crash_files.halted=false;crash_files.fail_replace.clear();
        crash_files.persist_then_fail.clear();crash_files.fail_remove.clear();
        RuntimeStateStore recovered(crash_files,crypto,key);
        require(recovered.recover(3),"interrupted compaction recovers deterministically");
        require(recovered.contains_identity(event(2).key,found)&&found,
                "recovery preserves required exact identity");
        require(recovered.contains_identity(event(1).key,found)&&
                    found==!root_published,
                "authority selection follows durable root publication");
        if(root_published)
            require(recovered.identity_bytes()<original_bytes,
                    "published generation survives cleanup interruption");
    };
    crash_case("during_candidate",false);
    crash_case("candidate_corrupt",false);
    crash_case("before_root",false);
    crash_case("after_root",true);
    crash_case("during_cleanup",true);

    StateFiles limited;
    RuntimeStateStore limited_state(limited,crypto,key);
    require(limited_state.recover(0),"limited source recover");
    for(std::uint64_t ordinal=1;ordinal<=3;++ordinal)
        require(limited_state.prepare_identity(event(ordinal),ordinal,{},&owner),
                "limited source append");
    require(limited_state.confirm_event_publication(3) &&
            limited_state.save_checkpoint(Bytes{9},3),"limited source checkpoint");
    std::uint64_t limited_total=0,limited_used=0;
    require(limited.state_capacity(limited_total,limited_used),"limited capacity read");
    limited.capacity_bytes=limited_used+1;
    require(!limited_state.compact_identity(classify,nullptr,Bytes{'R','F',1},7,4,0,
                fence_digest,authority_ok,nullptr,4096,plan),
            "insufficient temporary capacity fails before staging");
    require(limited.files.count("identity.log")==1,"capacity failure preserves source ledger");
    std::cout << "identity_generation_original_bytes=" << original_bytes
              << " compacted_bytes=" << state.identity_bytes()
              << " host_used_before=" << used_before << " host_used_after=" << used_after
              << " host_file_bytes_recovered=" << (used_before-used_after) << '\n';
}

void concurrent_identity_publication_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    StateFiles files;
    RuntimeStateStore state(files, crypto, storage_key());
    IdentityOwnerEvidence owner;
    owner.enrollment_slot = 2;
    owner.enrollment_generation = 9;
    owner.binding_digest[0] = 0x73;
    require(state.recover(0) && state.prepare_identity(event(1), 1, {}, &owner) &&
            state.confirm_event_publication(1), "concurrency seed");
    const auto lookup = [&] {
        std::uint64_t ordinal = 0;
        std::optional<std::uint16_t> minute;
        bool found = false, matches = false;
        IdentityOwnerEvidence actual;
        return state.lookup_identity(event(1), ordinal, minute, found, matches, &actual) &&
            found && matches && ordinal == 1 && actual.binding_digest == owner.binding_digest &&
            actual.enrollment_slot == 2 && actual.enrollment_generation == 9;
    };
    std::atomic<bool> writing{true};
    std::promise<void> first_lookup;
    auto first_lookup_done = first_lookup.get_future();
    auto reader = std::async(std::launch::async, [&] {
        const bool seeded = lookup();
        first_lookup.set_value();
        if (!seeded) return false;
        do {
            if (!lookup()) return false;
        } while (writing.load());
        return true;
    });
    first_lookup_done.wait();
    bool appended = true;
    for (std::uint64_t ordinal = 2; ordinal <= 80 && appended; ++ordinal)
        appended = state.prepare_identity(event(ordinal), ordinal, {}, &owner) &&
            state.confirm_event_publication(ordinal);
    writing = false;
    require(reader.get() && appended, "identity lookup during index growth");
    require(state.save_checkpoint(Bytes{1}, 80), "compaction checkpoint");

    struct Pause {
        std::promise<void> entered;
        std::shared_future<void> resume;
        bool paused{false};
    };
    std::promise<void> resume;
    Pause pause{{}, resume.get_future().share()};
    auto entered = pause.entered.get_future();
    const auto classify = [](void* opaque, const IdentityCompactionRecord& row) {
        auto& pause = *static_cast<Pause*>(opaque);
        if (!pause.paused) {
            pause.paused = true;
            pause.entered.set_value();
            pause.resume.wait();
        }
        return row.original_ordinal == 1 ? IdentityCompactionDisposition::Retain :
            IdentityCompactionDisposition::Fenced;
    };
    gs::security::Key32 fence{}; fence[0] = 1;
    auto compaction = std::async(std::launch::async, [&] {
        IdentityCompactionPlan plan;
        return state.compact_identity(classify, &pause, Bytes{'R','F',1}, 7, 4, 0,
            fence, [](void*) { return true; }, nullptr, 4096, plan) &&
            plan.retained_records == 1 && plan.fenced_records == 79;
    });
    const bool entered_compaction = entered.wait_for(std::chrono::seconds(5)) ==
        std::future_status::ready;
    std::promise<void> look_started;
    auto started = look_started.get_future();
    auto during_cutover = std::async(std::launch::async, [&] {
        look_started.set_value();
        return lookup();
    });
    started.wait();
    const bool serialized = during_cutover.wait_for(std::chrono::milliseconds(50)) ==
        std::future_status::timeout;
    resume.set_value();
    const bool compacted = compaction.get();
    const bool reader_valid = during_cutover.get();
    require(entered_compaction && serialized && compacted && reader_valid,
            "identity lookup must wait for complete compaction publication");
    std::cout << "PASS: concurrent identity growth and generation cutover\n";
}

void cloudsync_generation_provenance_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0), "cloud provenance identity recovery");
    auto original = event(1);
    IdentityOwnerEvidence owner;
    owner.enrollment_slot = 2;
    owner.enrollment_generation = 9;
    owner.binding_digest[0] = 0x73;
    require(state.prepare_identity(original, 1, {}, &owner) &&
            state.confirm_event_publication(1) &&
            state.save_checkpoint(gs::security::Bytes{0x01}, 1),
            "cloud provenance durable owner source");
    HubJournal journal(8);
    require(journal.commit(original) == CommitResult::Stored, "cloud provenance event journal");
    HubRuntime runtime;
    runtime.bind_runtime_state(state);
    CloudSync cloud(journal, runtime);
    auto request = cloud.request_for("home-1", original);
    require(request && request->cloudsync_version == 2 &&
            request->node_enrollment_generation == 9,
            "CloudSync reads original owner generation");
    const auto wire = request->json_body();
    require(wire.find("\"cloudsync_version\":2") != std::string::npos &&
            wire.find("\"node_enrollment_generation\":9") != std::string::npos &&
            wire.find("\"event_sequence\":1") != std::string::npos,
            "versioned CloudSync provenance retains exact EventKey");

    RuntimeStateStore restored(files, crypto, key);
    require(restored.recover(1), "cloud provenance identity restart");
    HubRuntime rebooted_runtime;
    rebooted_runtime.bind_runtime_state(restored);
    CloudSync rebooted_cloud(journal, rebooted_runtime);
    const auto replay = rebooted_cloud.request_for("home-1", original);
    require(replay && replay->node_enrollment_generation == 9 &&
            replay->json_body() == wire,
            "retry after reboot preserves original generation and request");

    HubRuntime without_identity;
    CloudSync fail_closed(journal, without_identity);
    require(!fail_closed.request_for("home-1", original),
            "secure CloudSync refuses event without authenticated owner provenance");
}

#ifndef GS148_OLD_READER
void cloudsync_worker_authority_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    struct Slots final : JournalSlotStore {
        std::array<Bytes, 128> events{}, completions{};
        std::size_t completed{0};
        bool fail_completion_writes{false};
        bool read(std::size_t i, Bytes& blob, bool& found) override {
            blob = events.at(i); found = !blob.empty(); return true;
        }
        bool write(std::size_t i, const Bytes& blob) override {
            if (!events.at(i).empty()) return false;
            events[i] = blob; return true;
        }
        bool read_completion(std::size_t i, Bytes& blob, bool& found) override {
            blob = completions.at(i); found = !blob.empty(); return true;
        }
        bool write_completion(std::size_t i, const Bytes& blob) override {
            if (fail_completion_writes) return false;
            if (!completions.at(i).empty()) return false;
            completions[i] = blob; ++completed; return true;
        }
    } slots;
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"home-1", "hub-1", 3};
        std::string original_key;
        bool available{false}, owned{false};
        bool current_binding(CloudAuthorityBinding& output) override {
            if (!available) return false;
            output = binding; return true;
        }
        bool original_event_owned(const gs::DomainEvent& item,
                                  const CloudAuthorityBinding& requested) override {
            return owned && requested == binding && item.key.str() == original_key;
        }
    } authority;
    struct Transport final : CloudBackendTransport {
        Authority& authority;
        std::vector<std::string> bodies;
        enum class Reply { Lost, WrongKey, AuthenticationFailure, TransientFailure,
                           Committed, ChangeOwner } reply{Reply::Lost};
        explicit Transport(Authority& source) : authority(source) {}
        BackendCommitReply submit(const BackendCommitRequest& request) override {
            bodies.push_back(request.json_body());
            if (reply == Reply::Lost) return {BackendReplyStatus::NetworkFailure,
                                              request.event.key, false, false};
            if (reply == Reply::ChangeOwner) {
                authority.binding.ownership_epoch++;
                return {BackendReplyStatus::Committed, request.event.key, true, false};
            }
            if (reply == Reply::AuthenticationFailure)
                return {BackendReplyStatus::AuthenticationFailure,
                        request.event.key, false, false};
            if (reply == Reply::TransientFailure)
                return {BackendReplyStatus::TransientFailure,
                        request.event.key, false, false};
            auto key = request.event.key;
            if (reply == Reply::WrongKey) key.sequence++;
            return {BackendReplyStatus::Committed, key, true, reply == Reply::Committed};
        }
    } transport(authority);

    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0), "worker identity ledger starts clean");
    const auto original = event(1);
    IdentityOwnerEvidence owner;
    owner.enrollment_slot = 2;
    owner.enrollment_generation = 9;
    owner.binding_digest[0] = 0x73;
    require(state.prepare_identity(original, 1, {}, &owner) &&
            state.confirm_event_publication(1) &&
            state.save_checkpoint(gs::security::Bytes{0x01}, 1),
            "worker has authenticated original owner generation");
    authority.original_key = original.key.str();
    HubJournal journal(128);
    require(journal.attach_persistence(crypto, slots, key) &&
            journal.commit(original) == CommitResult::Stored,
            "worker starts with a durable original event");
    HubRuntime runtime;
    runtime.bind_runtime_state(state);
    CloudSyncWorker worker(journal, runtime, authority, transport);
    require(worker.run_once(false, 0).state == CloudWorkerState::Offline &&
            worker.run_once(true, 0).state == CloudWorkerState::AuthorityUnavailable &&
            transport.bodies.empty(), "offline or missing credential authority sends nothing");
    authority.available = true;
    auto blocked = worker.run_once(true, 0);
    require(blocked.refused_original == 1 && transport.bodies.empty() &&
            !journal.cloud_completed(original.key) && blocked.event_diagnostic_count == 1 &&
            blocked.event_diagnostics[0].key.str() == original.key.str() &&
            blocked.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::OriginalOwnershipRejected &&
            !blocked.event_diagnostics[0].ownership_validated &&
            !blocked.event_diagnostics[0].submission_attempted,
            "wrong original owner cannot upload or complete retained data");
    authority.owned = true;
    auto first = worker.run_once(true, 0);
    require(first.submitted == 1 && first.completed == 0 &&
            !journal.cloud_completed(original.key) && slots.completed == 0 &&
            first.event_diagnostics[0].key.str() == original.key.str() &&
            first.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::NetworkOrTransportFailure &&
            first.event_diagnostics[0].submission_attempted &&
            !first.event_diagnostics[0].authenticated_receipt &&
            first.event_diagnostics[0].retry_deadline_ms == 1000,
            "lost HTTP response retains durable original event");
    const auto deferred = worker.run_once(true, 999);
    require(deferred.submitted == 0 && deferred.event_diagnostic_count == 1 &&
            deferred.selection_reason == CloudSelectionReason::DeferredByRetryDeadline &&
            deferred.event_diagnostics[0].key.str() == original.key.str() &&
            deferred.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::DeferredRetryDeadline &&
            deferred.event_diagnostics[0].retry_remaining_ms == 1,
            "bounded retry deadline prevents early resend");
    transport.reply = Transport::Reply::WrongKey;
    const auto wrong_receipt = worker.run_once(true, 1000);
    require(wrong_receipt.submitted == 1 && !journal.cloud_completed(original.key) &&
            wrong_receipt.event_diagnostics[0].key.str() == original.key.str() &&
            wrong_receipt.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::InvalidOrMismatchedReceipt &&
            !wrong_receipt.event_diagnostics[0].authenticated_receipt,
            "wrong EventKey cannot complete original event");
    require(transport.bodies.size() == 2 && transport.bodies[0] == transport.bodies[1] &&
            transport.bodies[0].find("\"cloudsync_version\":2") != std::string::npos &&
            transport.bodies[0].find("\"node_enrollment_generation\":9") != std::string::npos,
            "retry preserves original request, time and owner generation");
    transport.reply = Transport::Reply::AuthenticationFailure;
    const auto authentication_failure = worker.run_once(true, 6000);
    require(authentication_failure.submitted == 1 &&
            authentication_failure.event_diagnostics[0].key.str() == original.key.str() &&
            authentication_failure.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::AuthenticationFailure &&
            !authentication_failure.event_diagnostics[0].authenticated_receipt,
            "authentication failure is identified without accepting a receipt");
    transport.reply = Transport::Reply::TransientFailure;
    const auto backend_transient = worker.run_once(true, 36000);
    require(backend_transient.submitted == 1 &&
            backend_transient.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::BackendTransientFailure,
            "backend transient failure has a distinct diagnostic reason");
    transport.reply = Transport::Reply::ChangeOwner;
    const auto ownership_changed_during_submit = worker.run_once(true, 156000);
    require(ownership_changed_during_submit.submitted == 1 &&
            ownership_changed_during_submit.event_diagnostics[0].key.str() == original.key.str() &&
            ownership_changed_during_submit.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::OriginalOwnershipRejected &&
            !journal.cloud_completed(original.key) && slots.completed == 0 &&
            worker.run_once(true, 156001).state == CloudWorkerState::AuthorityChanged,
            "ownership transition during a committed response cannot close local event");
    require(transport.bodies.size() == 5 && transport.bodies[4] == transport.bodies[0],
            "uncertain ownership response preserves the exact original request");

    // A new trusted installation source may resume only under the original
    // unchanged binding, after an exact backend duplicate COMMITTED response.
    HubJournal rebooted(128);
    require(rebooted.attach_persistence(crypto, slots, key) &&
            !rebooted.cloud_completed(original.key),
            "reboot after lost/ambiguous reply retains cloud obligation");
    RuntimeStateStore restored(files, crypto, key);
    require(restored.recover(1), "worker restart restores original owner ledger");
    HubRuntime rebooted_runtime;
    rebooted_runtime.bind_runtime_state(restored);
    Authority recovered_authority;
    recovered_authority.binding = {"home-1", "hub-1", 3};
    recovered_authority.original_key = original.key.str();
    recovered_authority.available = recovered_authority.owned = true;
    Transport recovered_transport(recovered_authority);
    recovered_transport.reply = Transport::Reply::Committed;
    CloudSyncWorker recovered_worker(rebooted, rebooted_runtime,
                                      recovered_authority, recovered_transport);
    const auto recovered = recovered_worker.run_once(true, 156002);
    require(recovered.submitted == 1 && recovered.completed == 1 &&
            slots.completed == 1 && rebooted.cloud_completed(original.key) &&
            recovered_transport.bodies[0] == transport.bodies[0] &&
            recovered.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::AuthenticatedCompletion &&
            recovered.event_diagnostics[0].authenticated_receipt,
            "authenticated duplicate COMMITTED durably retires exact event after reboot");
    HubJournal final_boot(128);
    require(final_boot.attach_persistence(crypto, slots, key) &&
            final_boot.cloud_completed(original.key) && slots.completed == 1,
            "completion survives another reboot without duplicate local effect");

    const auto no_pending = recovered_worker.run_once(true, 156003);
    require(no_pending.state == CloudWorkerState::Ready && no_pending.submitted == 0 &&
            no_pending.selection_reason == CloudSelectionReason::NoEligiblePendingEvent &&
            no_pending.pending_examined == 0 && no_pending.event_diagnostic_count == 0,
            "empty selector result is distinct from a deferred pending EventKey");

    const auto construction_rejected = event(2);
    require(rebooted.commit(construction_rejected) == CommitResult::Stored,
            "request-construction rejection fixture is durably pending");
    recovered_authority.original_key = construction_rejected.key.str();
    const auto rejected_request = recovered_worker.run_once(true, 156004);
    require(rejected_request.state == CloudWorkerState::Ready &&
            rejected_request.submitted == 0 && rejected_request.refused_original == 1 &&
            rejected_request.event_diagnostic_count == 1 &&
            rejected_request.event_diagnostics[0].key.str() == construction_rejected.key.str() &&
            rejected_request.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::RequestConstructionRejected &&
            rejected_request.event_diagnostics[0].ownership_validated &&
            !rejected_request.event_diagnostics[0].enrollment_validated &&
            !rejected_request.event_diagnostics[0].submission_attempted,
            "request construction rejection identifies the original EventKey before I/O");

    require(restored.prepare_identity(construction_rejected, 2, {}, &owner) &&
            restored.confirm_event_publication(2) &&
            restored.save_checkpoint(gs::security::Bytes{0x02}, 2),
            "request-construction fixture receives original enrollment provenance");
    recovered_transport.reply = Transport::Reply::Committed;
    slots.fail_completion_writes = true;
    const auto completion_failure = recovered_worker.run_once(true, 156005);
    require(completion_failure.state == CloudWorkerState::StorageFault &&
            completion_failure.submitted == 1 && completion_failure.completed == 0 &&
            completion_failure.event_diagnostic_count == 1 &&
            completion_failure.event_diagnostics[0].key.str() == construction_rejected.key.str() &&
            completion_failure.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::DurableCompletionFailure &&
            completion_failure.event_diagnostics[0].authenticated_receipt &&
            completion_failure.event_diagnostics[0].submission_attempted &&
            !rebooted.cloud_completed(construction_rejected.key) && slots.completed == 1,
            "authenticated receipt with failed local completion persistence stays pending");
    std::cout << "GS148-CLOUD-WORKER-001 PASS\n";
}

void cloudsync_recovery_retry_deadline_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    struct Slots final : JournalSlotStore {
        std::array<Bytes, 128> events{}, completions{};
        std::size_t completion_writes{0};
        bool read(std::size_t index, Bytes& blob, bool& found) override {
            blob = events.at(index); found = !blob.empty(); return true;
        }
        bool write(std::size_t index, const Bytes& blob) override {
            if (!events.at(index).empty()) return false;
            events[index] = blob; return true;
        }
        bool read_completion(std::size_t index, Bytes& blob, bool& found) override {
            blob = completions.at(index); found = !blob.empty(); return true;
        }
        bool write_completion(std::size_t index, const Bytes& blob) override {
            if (!completions.at(index).empty()) return false;
            completions[index] = blob; ++completion_writes; return true;
        }
    } slots;
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"home-1", "hub-1", 3};
        std::set<std::string> owned_keys;
        bool available{true};
        bool current_binding(CloudAuthorityBinding& output) override {
            if (!available) return false;
            output = binding;
            return true;
        }
        bool original_event_owned(const gs::DomainEvent& item,
                                  const CloudAuthorityBinding& requested) override {
            return requested == binding && owned_keys.count(item.key.str()) != 0;
        }
    } authority;
    struct Transport final : CloudBackendTransport {
        std::size_t event_a_failures{0};
        bool outage{false};
        std::map<std::string, BackendReplyStatus> overrides;
        std::set<std::string> committed_keys;
        std::map<std::string, std::string> original_bodies;
        std::vector<gs::EventKey> submitted_keys;
        BackendCommitReply submit(const BackendCommitRequest& request) override {
            submitted_keys.push_back(request.event.key);
            const auto id = request.event.key.str();
            const auto body = request.json_body();
            const auto prior = original_bodies.emplace(id, body);
            require(prior.second || prior.first->second == body, "immutable original body on retry");
            if (outage) return {BackendReplyStatus::NetworkFailure, request.event.key, false, false};
            const auto scripted = overrides.find(id);
            if (scripted != overrides.end()) {
                if (scripted->second == BackendReplyStatus::Committed) {
                    auto wrong = request.event.key;
                    ++wrong.sequence;
                    return {BackendReplyStatus::Committed, wrong, true, false};
                }
                return {scripted->second, request.event.key,
                        scripted->second == BackendReplyStatus::Conflict, false};
            }
            if (request.event.key.sequence == 1 && event_a_failures < 5) {
                ++event_a_failures;
                return {BackendReplyStatus::NetworkFailure, request.event.key, false, false};
            }
            const bool duplicate = !committed_keys.insert(id).second;
            return {BackendReplyStatus::Committed, request.event.key, true, duplicate};
        }
    } transport;

    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0), "baseline identity ledger starts clean");
    const auto event_a = event(1);
    const auto event_b = event(2);
    IdentityOwnerEvidence owner;
    owner.enrollment_slot = 2;
    owner.enrollment_generation = 9;
    owner.binding_digest[0] = 0x73;
    require(state.prepare_identity(event_a, 1, {}, &owner) &&
            state.confirm_event_publication(1) &&
            state.save_checkpoint(gs::security::Bytes{0x01}, 1),
            "Event A original owner provenance is durable");
    authority.owned_keys.insert(event_a.key.str());

    HubJournal journal(128);
    require(journal.attach_persistence(crypto, slots, key) &&
            journal.commit(event_a) == CommitResult::Stored,
            "Event A is durably admitted before retry characterization");
    HubRuntime runtime;
    runtime.bind_runtime_state(state);
    CloudSyncWorker worker(journal, runtime, authority, transport);

    const std::array<gs::Milliseconds, 5> failure_times{0, 1000, 6000, 36000, 156000};
    const std::array<gs::Milliseconds, 5> expected_deadlines{1000, 6000, 36000, 156000, 456000};
    for (std::size_t index = 0; index < failure_times.size(); ++index) {
        const auto failed = worker.run_once(true, failure_times[index], 4, false);
        require(failed.state == CloudWorkerState::Ready && failed.submitted == 1 &&
                failed.event_diagnostic_count == 1 &&
                failed.event_diagnostics[0].reason ==
                    CloudEventDiagnosticReason::NetworkOrTransportFailure &&
                failed.event_diagnostics[0].key.str() == event_a.key.str() &&
                failed.event_diagnostics[0].submission_attempted &&
                failed.event_diagnostics[0].retry_deadline_ms == expected_deadlines[index],
                "worker records exact Event A transport failure and retry deadline");
    }
    require(transport.event_a_failures == 5 && !journal.cloud_completed(event_a.key) &&
            journal.pending_cloud(4).size() == 1,
            "five failures leave Event A durable and uncompleted");

    const auto disconnected = worker.run_once(false, 157000, 4, false);
    require(disconnected.state == CloudWorkerState::Offline,
            "local disconnect is reported using the actual worker state");
    const auto restored_without_candidate = worker.run_once(true, 158000, 4, false);
    require(restored_without_candidate.state == CloudWorkerState::Ready &&
            restored_without_candidate.submitted == 0 &&
            restored_without_candidate.selection_reason ==
                CloudSelectionReason::DeferredByRetryDeadline &&
            restored_without_candidate.event_diagnostic_count == 1 &&
            restored_without_candidate.event_diagnostics[0].key.str() == event_a.key.str() &&
            restored_without_candidate.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::DeferredRetryDeadline &&
            restored_without_candidate.event_diagnostics[0].retry_failure_count == 4 &&
            restored_without_candidate.event_diagnostics[0].retry_deadline_ms == 456000 &&
            restored_without_candidate.event_diagnostics[0].retry_remaining_ms == 298000,
            "restored local route leaves Event A deferred at its per-event deadline");

    require(state.prepare_identity(event_b, 2, {}, &owner) &&
            state.confirm_event_publication(2) &&
            state.save_checkpoint(gs::security::Bytes{0x02}, 2),
            "Event B original owner provenance is durable at admission");
    authority.owned_keys.insert(event_b.key.str());
    require(journal.commit(event_b) == CommitResult::Stored,
            "Event B is durably admitted after local connectivity restoration");
    const auto event_b_delivery = worker.run_once(true, 159000, 4, false);
    require(event_b_delivery.state == CloudWorkerState::Ready &&
            event_b_delivery.submitted == 1 && event_b_delivery.completed == 1 &&
            event_b_delivery.verified_recovery && event_b_delivery.recovery_generation == 1 &&
            event_b_delivery.event_diagnostic_count == 2 &&
            event_b_delivery.event_diagnostics[0].key.str() == event_a.key.str() &&
            event_b_delivery.event_diagnostics[0].reason ==
                CloudEventDiagnosticReason::DeferredRetryDeadline &&
            event_b_delivery.event_diagnostics[1].key.str() == event_b.key.str() &&
            event_b_delivery.event_diagnostics[1].reason ==
                CloudEventDiagnosticReason::AuthenticatedCompletion &&
            event_b_delivery.event_diagnostics[1].authenticated_receipt &&
            journal.cloud_completed(event_b.key) && !journal.cloud_completed(event_a.key) &&
            slots.completion_writes == 1,
            "Event B verifies recovery while Event A remains durable");
    require(event_b_delivery.event_diagnostics[0].retry_deadline_ms == 456000 &&
            transport.submitted_keys.back().str() == event_b.key.str(),
            "the successful request and deferred diagnostic retain exact original keys");

    const auto recovered = worker.run_once(true, 164000, 4, false);
    require(recovered.submitted == 1 && recovered.completed == 1 &&
            recovered.accelerated_attempts == 1 && recovered.recovery_generation == 1 &&
            !recovered.verified_recovery &&
            recovered.event_diagnostics[recovered.event_diagnostic_count - 1].key.str() == event_a.key.str() &&
            recovered.event_diagnostics[recovered.event_diagnostic_count - 1].reason ==
                CloudEventDiagnosticReason::AuthenticatedCompletion &&
            recovered.event_diagnostics[recovered.event_diagnostic_count - 1].authenticated_receipt &&
            journal.cloud_completed(event_a.key) && slots.completion_writes == 2,
            "Event A completes through bounded promotion with one durable completion");
    const auto after_completion = worker.run_once(true, 164001, 4, false);
    require(after_completion.submitted == 0 &&
            after_completion.selection_reason == CloudSelectionReason::NoEligiblePendingEvent &&
            slots.completion_writes == 2 && transport.submitted_keys.size() == 7,
            "completed EventKeys cause no duplicate submission or completion write");
    std::cout << "RECOVERY CORRECTION PASS: original_deadline=456000ms "
                 "Event_B_verified_at=159000ms Event_A_completed_at=164000ms\n";

    // Six independently identified Nodes, a busy node with seven events and
    // five quiet nodes. The route stays available during the backend outage.
    std::vector<gs::DomainEvent> backlog;
    std::uint64_t ordinal = 2;
    const auto admit = [&](std::size_t node, bool urgent = false) {
        auto item = event(++ordinal);
        item.key.source_id = "room" + std::to_string(node + 1);
        item.key.physical_device_id = "device-room" + std::to_string(node + 1);
        if (urgent) item.kind = gs::EventKind::CallFamily;
        auto node_owner = owner;
        node_owner.enrollment_slot = static_cast<std::uint16_t>(node + 2);
        node_owner.binding_digest[0] = static_cast<std::uint8_t>(0x73 + node);
        require(state.prepare_identity(item, ordinal, {}, &node_owner) &&
                state.confirm_event_publication(ordinal) &&
                state.save_checkpoint(gs::security::Bytes{0x03}, ordinal) &&
                journal.commit(item) == CommitResult::Stored, "six-node durable admission");
        authority.owned_keys.insert(item.key.str());
        return item;
    };
    for (std::size_t node = 0; node < 6; ++node)
        for (std::size_t i = 0; i < (node == 0 ? 7U : 1U); ++i)
            backlog.push_back(admit(node, node == 5));
    transport.outage = true;
    for (auto time : failure_times) {
        const auto pass = worker.run_once(true, 200000 + time, 16, false);
        require(pass.submitted == backlog.size() && pass.completed == 0 &&
                pass.delivery_interrupted && pass.recovery_generation == 1,
                "backend failure while Wi-Fi remains available");
    }
    require(journal.pending_cloud(16).size() == backlog.size(), "all six-node events retained");
    require(worker.run_once(true, 385999, 4, false).submitted == 0,
            "probe cannot bypass pacing");
    const auto failed_probe = worker.run_once(true, 386000, 4, false);
    require(failed_probe.recovery_probes == 1 && failed_probe.submitted == 1 &&
            failed_probe.completed == 0 && failed_probe.recovery_generation == 1,
            "bounded failed probe cannot establish recovery");
    const auto failed_key = transport.submitted_keys.back().str();
    require(worker.run_once(false, 386001, 4, false).state == CloudWorkerState::Offline &&
            worker.run_once(true, 386002, 4, false).submitted == 0 &&
            worker.run_once(true, 415999, 4, false).submitted == 0,
            "route flapping cannot reset the probe budget");
    transport.outage = false;
    const auto probe = worker.run_once(true, 416000, 4, false);
    require(probe.recovery_probes == 1 && probe.completed == 1 && probe.verified_recovery &&
            probe.recovery_generation == 2 && transport.submitted_keys.back().str() != failed_key,
            "all-deferred probe rotates and establishes verified recovery");
    std::size_t promoted = 0;
    std::set<std::string> recovered_nodes{transport.submitted_keys.back().physical_device_id};
    for (std::size_t i = 0; i < backlog.size() - 2; ++i) {
        const auto fresh = admit(0);
        const auto time = 421000 + static_cast<gs::Milliseconds>(i) * 5000;
        const auto pass = worker.run_once(true, time, 4, false);
        require(pass.accelerated_attempts == 1 && pass.recovery_generation == 2 &&
                !pass.verified_recovery && journal.cloud_completed(fresh.key),
                "one promotion per paced pass while fresh traffic progresses");
        ++promoted;
        for (const auto& item : backlog)
            if (journal.cloud_completed(item.key)) recovered_nodes.insert(item.key.physical_device_id);
        require(worker.run_once(true, time + 1, 4, false).accelerated_attempts == 0,
                "notifications cannot multiply promotion rate");
    }
    require(promoted == 10 && journal.pending_cloud(16).size() == 1 &&
            recovered_nodes.size() >= 5, "positive net drain with six-node uneven backlog");
    require(worker.run_once(true, 686000, 4, false).completed == 1 &&
            journal.pending_cloud(16).empty(), "failed probe key completes at normal deadline");
    require(slots.completion_writes == ordinal && transport.committed_keys.size() == ordinal,
            "all six-node events have exactly one durable backend and local completion");
    std::cout << "GS117 SIX NODE RECOVERY PASS backlog=12 fresh=10 probes=2 promotions=10 "
                 "ordinary_failed_probe_deadline=686000ms\n";

    const auto transient = admit(0);
    const auto auth = admit(1);
    const auto invalid = admit(2);
    const auto conflict = admit(3);
    transport.overrides[transient.key.str()] = BackendReplyStatus::TransientFailure;
    transport.overrides[auth.key.str()] = BackendReplyStatus::AuthenticationFailure;
    transport.overrides[invalid.key.str()] = BackendReplyStatus::Committed;
    transport.overrides[conflict.key.str()] = BackendReplyStatus::Conflict;
    const auto categorised = worker.run_once(true, 700000, 4, false);
    require(categorised.submitted == 4 && categorised.completed == 0 &&
            categorised.recovery_generation == 2 && categorised.delivery_interrupted,
            "authentication, mismatched COMMITTED and conflict cannot establish recovery");
    const auto witness = admit(4);
    const auto verified = worker.run_once(true, 700100, 4, false);
    require(verified.completed == 1 && verified.verified_recovery &&
            verified.recovery_generation == 3 && journal.cloud_completed(witness.key),
            "fresh authenticated exact receipt establishes a new recovery generation");
    transport.overrides.clear();
    const auto category_promotion = worker.run_once(true, 700200, 4, false);
    require(category_promotion.accelerated_attempts == 1 && category_promotion.completed == 1 &&
            journal.cloud_completed(transient.key) && !journal.cloud_completed(auth.key) &&
            !journal.cloud_completed(invalid.key) && !journal.cloud_completed(conflict.key),
            "only positive transient metadata authorizes promotion");
    const auto due = worker.run_once(true, 701000, 4, false);
    require(due.completed == 2 && due.accelerated_attempts == 0 &&
            due.recovery_generation == 3 && journal.cloud_completed(auth.key) &&
            journal.cloud_completed(invalid.key) && !journal.cloud_completed(conflict.key),
            "ordinary deadlines and permanent conflict hint remain intact");
    require(slots.completion_writes == ordinal - 1 &&
            transport.committed_keys.size() == ordinal - 1,
            "exactly one local and backend completion except durable permanent conflict");
    worker.set_diagnostic_capture(false);
    const auto no_detail = worker.run_once(true, 701001, 4, false);
    require(no_detail.event_diagnostic_count == 0 && no_detail.permanent_conflict_hints == 1 &&
            no_detail.submitted == 0, "disabled detail preserves selector behavior");
    std::cout << "GS117 RECOVERY CATEGORY FENCES PASS\n";
    // Repeat with the same worker, journal and retry cache. The permanent
    // conflict remains pending throughout. Successful ordinary deliveries
    // establish exactly one generation after each explicit interruption.
    gs::Milliseconds selection_total = 0, submission_total = 0;
    for (std::size_t cycle = 0; cycle < 12; ++cycle) {
        const auto retry = admit(cycle % 6);
        const auto time = 800000 + static_cast<gs::Milliseconds>(cycle) * 60000;
        transport.outage = true;
        const auto failed = worker.run_once(true, time, 4, false);
        require(failed.submitted == 1 && failed.delivery_interrupted &&
                failed.recovery_generation == cycle + 3, "repeated interruption maintains generation");
        transport.outage = false;
        const auto fresh = admit((cycle + 1) % 6);
        const auto witness_result = worker.run_once(true, time + 100, 4, false);
        const auto promoted_result = worker.run_once(true, time + 200, 4, false);
        require(witness_result.verified_recovery && witness_result.recovery_generation == cycle + 4 &&
                promoted_result.accelerated_attempts == 1 && !promoted_result.verified_recovery &&
                promoted_result.recovery_generation == cycle + 4 &&
                journal.cloud_completed(retry.key) && journal.cloud_completed(fresh.key) &&
                journal.pending_cloud(16).size() == 1 && slots.completion_writes == ordinal - 1,
                "repeated recovery preserves completion and permanent pending obligation");
        selection_total += failed.selection_ms + witness_result.selection_ms + promoted_result.selection_ms;
        submission_total += failed.submission_ms + witness_result.submission_ms + promoted_result.submission_ms;
    }
    std::cout << "GS117 REPEATED RECOVERY PASS cycles=12 selection_total_ms=" << selection_total
              << " scripted_submission_total_ms=" << submission_total << '\n';

    // Characterize a promotion selected behind an urgent ordinary event.
    const auto deferred = admit(0);
    transport.outage = true;
    for (auto time : {1500000, 1501000, 1506000})
        require(worker.run_once(true, time, 4, false).submitted == 1,
                "promotion characterization establishes deferred event");
    transport.outage = false;
    const auto recovery_witness = admit(1);
    require(worker.run_once(true, 1506100, 4, false).verified_recovery &&
            journal.cloud_completed(recovery_witness.key), "recovery witness completes");
    const auto urgent = admit(2, true);
    transport.overrides[urgent.key.str()] = BackendReplyStatus::NetworkFailure;
    const auto skipped = worker.run_once(true, 1506200, 4, false);
    require(skipped.selection_reason == CloudSelectionReason::AcceleratedRetry &&
            skipped.submitted == 1 && skipped.accelerated_attempts == 0 &&
            transport.submitted_keys.back().str() == urgent.key.str() &&
            !journal.cloud_completed(deferred.key),
            "earlier urgent failure skips selected promotion before submission");
    transport.overrides.clear();
    require(worker.run_once(true, 1507200, 4, false).verified_recovery &&
            journal.cloud_completed(urgent.key), "urgent retry proves recovery again");
    const auto still_deferred = worker.run_once(true, 1511200, 4, false);
    require(still_deferred.submitted == 0 && !journal.cloud_completed(deferred.key),
            "unsubmitted promotion is consumed until ordinary deadline");
    require(worker.run_once(true, 1536000, 4, false).completed == 1 &&
            journal.cloud_completed(deferred.key), "ordinary deadline preserves delivery");
    std::cout << "GS117 SKIPPED PROMOTION CHARACTERIZATION PASS selected_not_submitted=YES "
                 "ordinary_deadline=1536000ms\n";

    // Fill the bounded conflict hint cache and force eviction. A new transient
    // failure cannot authorize early eligibility once conflict history was lost.
    transport.overrides[conflict.key.str()] = BackendReplyStatus::Conflict;
    std::vector<gs::DomainEvent> conflicts{conflict};
    for (std::size_t i = 0; i < CloudSync::kMaximumRetryEntries; ++i) {
        const auto item = admit(i % 6);
        conflicts.push_back(item);
        transport.overrides[item.key.str()] = BackendReplyStatus::Conflict;
    }
    const gs::Milliseconds eviction_time = 1600000;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto pass = worker.run_once(true, eviction_time + i, 16, false);
        require(pass.submitted == 16 && pass.completed == 0,
                "bounded permanent conflict hints filled with original durable events");
    }
    const auto unknown = admit(4);
    transport.overrides[unknown.key.str()] = BackendReplyStatus::NetworkFailure;
    const auto unknown_failure = worker.run_once(true, eviction_time + 10, 16, false);
    require(unknown_failure.delivery_interrupted && !journal.cloud_completed(unknown.key),
            "positive temporary failure after conflict hint eviction remains durable");
    const auto new_witness = admit(5);
    const auto eviction_recovery = worker.run_once(true, eviction_time + 100, 16, false);
    require(eviction_recovery.verified_recovery && journal.cloud_completed(new_witness.key),
            "normal exact completion still proves recovery after cache eviction");
    const auto no_unsafe_promotion = worker.run_once(true, eviction_time + 200, 16, false);
    require(no_unsafe_promotion.accelerated_attempts == 0 &&
            !journal.cloud_completed(unknown.key), "evicted permanent hint cannot authorize early retry");
    transport.overrides.erase(unknown.key.str());
    // Existing bounded hints may be evicted by another normal conflict retry.
    // Even then the worker must never count unknown metadata as acceleration.
    const auto ordinary_retry = worker.run_once(true, eviction_time + 300210, 16, false);
    require(ordinary_retry.completed == 1 && journal.cloud_completed(unknown.key) &&
            std::all_of(conflicts.begin(), conflicts.end(), [&](const gs::DomainEvent& item) {
                return !journal.cloud_completed(item.key);
            }), "ordinary transient deadline proceeds while all conflicts stay durable");
    require(slots.completion_writes == ordinal - conflicts.size() &&
            transport.committed_keys.size() == ordinal - conflicts.size(),
            "conflict cache eviction creates no duplicate or lost completion");
    std::cout << "GS117 CONFLICT CACHE EVICTION PASS conflicts=" << conflicts.size() << '\n';




}

void cloudsync_worker_batch_head_of_line_characterization_test() {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    struct Slots final : JournalSlotStore {
        std::array<Bytes, 128> events{}, completions{};
        bool read(std::size_t index, Bytes& blob, bool& found) override {
            blob = events.at(index); found = !blob.empty(); return true;
        }
        bool write(std::size_t index, const Bytes& blob) override {
            if (!events.at(index).empty()) return false;
            events[index] = blob; return true;
        }
        bool read_completion(std::size_t index, Bytes& blob, bool& found) override {
            blob = completions.at(index); found = !blob.empty(); return true;
        }
        bool write_completion(std::size_t index, const Bytes& blob) override {
            if (!completions.at(index).empty()) return false;
            completions[index] = blob; return true;
        }
    } slots;
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"home-1", "hub-1", 3};
        std::set<std::string> owned;
        bool current_binding(CloudAuthorityBinding& output) override {
            output = binding; return true;
        }
        bool original_event_owned(const gs::DomainEvent& item,
                                  const CloudAuthorityBinding& expected) override {
            return expected == binding && owned.count(item.key.str()) != 0;
        }
    } authority;

    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    StateFiles files;
    RuntimeStateStore state(files, crypto, key);
    require(state.recover(0), "batch characterization owner ledger starts clean");
    IdentityOwnerEvidence owner;
    owner.enrollment_slot = 2;
    owner.enrollment_generation = 9;
    owner.binding_digest[0] = 0x73;

    HubJournal journal(128);
    require(journal.attach_persistence(crypto, slots, key),
            "batch characterization uses the durable journal fixture");
    std::array<gs::DomainEvent, 5> admitted{};
    for (std::size_t index = 0; index < admitted.size(); ++index) {
        admitted[index] = event(index + 1);
        const auto generation = static_cast<std::uint64_t>(index + 1);
        require(state.prepare_identity(admitted[index], generation, {}, &owner) &&
                state.confirm_event_publication(generation) &&
                state.save_checkpoint(gs::security::Bytes{0x31}, generation),
                "batch event retains authenticated original-owner evidence");
        authority.owned.insert(admitted[index].key.str());
        if (index < 4)
            require(journal.commit(admitted[index]) == CommitResult::Stored,
                    "four original events are durably pending before worker pass");
    }

    struct Transport final : CloudBackendTransport {
        HubJournal& journal;
        const gs::DomainEvent& late_event;
        bool inject_during_first_submit{true};
        std::vector<gs::EventKey> submitted;
        Transport(HubJournal& owner_journal, const gs::DomainEvent& late)
            : journal(owner_journal), late_event(late) {}
        BackendCommitReply submit(const BackendCommitRequest& request) override {
            submitted.push_back(request.event.key);
            // Admit a fresh event synchronously during transport I/O, so the
            // test exercises the worker's real preselected-batch lifetime
            // without depending on wall-clock scheduling.
            if (inject_during_first_submit) {
                inject_during_first_submit = false;
                require(journal.commit(late_event) == CommitResult::Stored,
                        "late event is admitted during the first transport call");
            }
            return {BackendReplyStatus::NetworkFailure, request.event.key, false, false};
        }
    } transport(journal, admitted[4]);

    HubRuntime runtime;
    runtime.bind_runtime_state(state);
    CloudSyncWorker worker(journal, runtime, authority, transport);
    const auto result = worker.run_once(true, 0, 4, false);
    require(result.submitted == 4 && result.delivery_interrupted &&
            result.pending_examined == 4 && result.eligible == 4 &&
            transport.submitted.size() == 4 &&
            std::none_of(transport.submitted.begin(), transport.submitted.end(),
                [&](const gs::EventKey& submitted) {
                    return submitted.str() == admitted[4].key.str();
                }) && journal.pending_cloud(16).size() == 5 &&
            !journal.cloud_completed(admitted[4].key),
            "preselected failed batch finishes before a newly admitted exact key can be selected");
    std::cout << "GS117 BASELINE WORKER BATCH CHARACTERIZATION PASS selected=4 "
                 "transient_failures=4 late_event_admitted_during_submit=YES "
                 "late_event_submitted_in_same_pass=NO selection_ms="
              << result.selection_ms << " submission_ms=" << result.submission_ms << '\n';
}
#endif

void runtime_identity_compaction_and_replay_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    MemorySegments segments(4U*1024U*1024U);
    StateFiles files;
    OutboxLimits limits;limits.body_retirement_enabled=true;
    DurableEventOutbox outbox(segments,crypto,key,limits);
    require(outbox.recover()==OutboxRecovery::Empty,"runtime compaction empty outbox");
    RuntimeStateStore state(files,crypto,key);
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32,backend);runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),"runtime compaction initial restore");
    runtime.authorize_node("room1",42,true);
    std::array<std::uint8_t,32> binding{};binding.fill(0x5a);
    const auto message=make_message(1);
    require(runtime.authenticated_radio_message_callback(message,"room1","device-room1",
                42,0,1000,0,9,binding) &&
            runtime.run_state_once(100)->ack==gs::AckClass::Durable,
            "owner-authenticated event committed before retirement");

    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch=7;snapshot.generation=1;snapshot.occupancy_mask=1;
    auto& node=snapshot.nodes[0];node.binding_digest=binding;
    node.enrollment_generation=9;node.report_generation=1;node.report_hmac.fill(0x22);
    node.current_origin_session=42;node.durable_admission_highwater=1;
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank=0;reference.generation=1;reference.digest.fill(0x45);
    require(outbox.publish_replay_fence(7,reference,1) &&
            runtime.bind_replay_fence(snapshot,7,reference,outbox),
            "runtime compaction binds authenticated retirement snapshot");
    complete_outbox_cycle(runtime,1,1);
    NodeRetirementProof proof{1,true,42};
    RetirementAuthorization authorization;
    authorization.checkpoint_boundary=1;authorization.authenticated_report_generation=1;
    authorization.authenticated_report_digest=reference.digest;
    authorization.post_sync_retention_satisfied=true;
    authorization.node_retired=node_report_covers_event;authorization.context=&proof;
    require(outbox.reclaim_completed_history(authorization)==ReclaimResult::Reclaimed,
            "host fixture retires completed event body before identity compaction");
    RetainedIdentityCapture retained;IdentityCompactionPlan plan;
    auto candidate_event=gs::domain_event_from_node_message(message,0);
    candidate_event.key.physical_device_id="device-room1";
    const auto eligibility=runtime.identity_retirement_eligibility(candidate_event,0,9,binding);
    const bool planned=runtime.plan_identity_compaction(capture_retained_identity,&retained,plan);
    if(!planned || plan.fenced_records!=1)
        std::cerr << "DEBUG compaction eligible=" << static_cast<int>(eligibility)
                  << " planned=" << planned << " retained=" << plan.retained_records
                  << " fenced=" << plan.fenced_records << " body="
                  << runtime.journal().contains(candidate_event.key) << " cloud="
                  << runtime.journal().cloud_completed(candidate_event.key)
                  << " owner_generation=" << state.identities() << '\n';
    require(planned &&
            plan.retained_records==0 && plan.fenced_records==1,
            "retired body and authenticated proof make identity compaction eligible");
    require(runtime.compact_identity_generation(4096,plan) &&
            plan.retained_records==0 && plan.fenced_records==1 &&
            state.identity_bytes()==0,"runtime publishes empty fenced identity generation");
    require(!runtime.authenticated_radio_message_callback(message,"room1","device-room1",
                42,0,2000,0,9,binding),
            "stale exact EventKey rejected after source identity deletion");

    DurableEventOutbox reboot_outbox(segments,crypto,key,limits);
    const auto recovered_outbox=reboot_outbox.recover();
    require(recovered_outbox==OutboxRecovery::Empty || recovered_outbox==OutboxRecovery::Ready,
            "replay-fenced retired outbox recovers");
    OutboxJournalBackend reboot_backend(reboot_outbox);
    RuntimeStateStore reboot_state(files,crypto,key);
    gs::hub::HubRuntime reboot(32,reboot_backend);reboot.bind_runtime_state(reboot_state);
    require(reboot.bind_replay_fence(snapshot,7,reference,reboot_outbox) &&
            reboot.restore_from_journal(),"compacted authority recovers after reboot");
    require(!reboot.authenticated_radio_message_callback(message,"room1","device-room1",
                42,0,3000,0,9,binding),
            "reboot preserves stale EventKey replay suppression");
}

void identity_generation_filesystem_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    PosixStateFiles files(2U*1024U*1024U);
    RuntimeStateStore state(files,crypto,key);
    require(state.recover(0),"filesystem adapter initial recovery");
    IdentityOwnerEvidence owner;owner.enrollment_slot=0;owner.enrollment_generation=17;
    owner.binding_digest[0]=0x91;
    constexpr std::uint64_t workload=1200;
    for(std::uint64_t ordinal=1;ordinal<=workload;++ordinal)
        require(state.prepare_identity(event(ordinal),ordinal,
            static_cast<std::uint16_t>(ordinal%1440),&owner),"filesystem identity workload append");
    require(state.confirm_event_publication(workload) &&
            state.save_checkpoint(Bytes{0x21,0x22},workload),
            "filesystem workload publication and checkpoint");
    const auto original_logical=state.identity_bytes();
    const auto original_allocated=files.allocated_file_bytes();
    const auto before_used=files.logical_file_bytes();
    const auto classifier=[](void*,const IdentityCompactionRecord& record) {
        return record.original_ordinal%2==0 ? IdentityCompactionDisposition::Fenced
                                             : IdentityCompactionDisposition::Retain;
    };
    const auto authority_ok=[](void*) { return true; };
    gs::security::Key32 fence_digest{};fence_digest[0]=0x62;
    IdentityCompactionPlan first;
    require(state.compact_identity(classifier,nullptr,Bytes{'R','F',1},7,5,1,fence_digest,
                authority_ok,nullptr,32U*1024U,first),"filesystem compact first generation");
    const auto compacted_logical=state.identity_bytes();
    const auto compacted_allocated=files.allocated_file_bytes();
    const auto compacted_used=files.logical_file_bytes();
    require(first.retained_records==workload/2 && first.fenced_records==workload/2 &&
            compacted_logical<original_logical && compacted_allocated<original_allocated &&
            compacted_used<before_used,
            "real host filesystem allocated capacity falls after source unlink");
    RuntimeStateStore reboot(files,crypto,key);
    require(reboot.recover(workload),"filesystem compacted generation recovery");
    bool found=false;
    require(reboot.contains_identity(event(2).key,found)&&!found &&
            reboot.contains_identity(event(3).key,found)&&found,
            "filesystem reboot preserves sparse exact-key membership");
    require(reboot.prepare_identity(event(workload+1),workload+1,{},&owner) &&
            reboot.confirm_event_publication(workload+1) &&
            reboot.save_checkpoint(Bytes{0x23},workload+1),
            "append and refill after compacted recovery");
    IdentityCompactionPlan second;
    require(reboot.compact_identity(classifier,nullptr,Bytes{'R','F',1},7,6,0,fence_digest,
                authority_ok,nullptr,32U*1024U,second),"repeated filesystem compaction");
    RuntimeStateStore final_reboot(files,crypto,key);
    require(final_reboot.recover(workload+1) &&
            final_reboot.contains_identity(event(workload+1).key,found)&&found,
            "repeated compact/reboot/refill retains newest event");
    std::cout << "filesystem_identity_original_logical=" << original_logical
              << " compacted_logical=" << compacted_logical
              << " allocated_before=" << original_allocated
              << " allocated_after=" << compacted_allocated
              << " allocated_recovered=" << (original_allocated-compacted_allocated)
              << " temporary_peak_logical=" << files.peak_logical_file_bytes()
              << " temporary_amplification=" << (files.peak_logical_file_bytes()-before_used)
              << '\n';
}

void identity_generation_multiwindow_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key=storage_key();
    StateFiles files;
    auto state=std::make_unique<RuntimeStateStore>(files,crypto,key);
    require(state->recover(0),"multiwindow identity initial recovery");
    const auto fence_everything=[](void*,const IdentityCompactionRecord&) {
        return IdentityCompactionDisposition::Fenced;
    };
    const auto authority_ok=[](void*) { return true; };
    gs::security::Key32 digest{};digest[0]=0x39;
    constexpr std::uint64_t per_window=6000;
    constexpr std::uint64_t windows=2;
    std::uint64_t cumulative=0,peak_logical=0;
    for(std::uint64_t window=0;window<windows;++window) {
        const auto first=cumulative+1;
        const auto last=cumulative+per_window;
        for(std::uint64_t ordinal=first;ordinal<=last;++ordinal)
            require(state->prepare_identity(event(ordinal),ordinal,{},nullptr),
                    "multiwindow identity refill");
        cumulative=last;
        require(state->confirm_event_publication(cumulative) &&
                state->save_checkpoint(Bytes{0x31,0x32},cumulative),
                "multiwindow identity lifecycle checkpoint");
        peak_logical=std::max<std::uint64_t>(peak_logical,state->identity_bytes());
        require(state->identity_bytes()<=RuntimeStateStore::maximum_identity_bytes,
                "single lifecycle window stays within identity limit");
        IdentityCompactionPlan plan;
        require(state->compact_identity(fence_everything,nullptr,Bytes{'R','F',1},7,
                    window+1,static_cast<std::uint8_t>(window%3),digest,
                    authority_ok,nullptr,4096,plan) && plan.complete &&
                plan.fenced_records==per_window && plan.retained_records==0 &&
                state->identity_bytes()==0,
                "replay-fenced generation fully compacts before next refill");
        RuntimeStateStore reboot(files,crypto,key);
        require(reboot.recover(cumulative) && reboot.identity_bytes()==0,
                "empty compacted identity generation recovers between windows");
        state=std::make_unique<RuntimeStateStore>(files,crypto,key);
        require(state->recover(cumulative),"new store instance opens latest generation");
    }
    require(cumulative==12000 && cumulative>6556,
            "cumulative identity admissions exceed prior 6,556-row limit");
    std::cout << "identity_multiwindow_cumulative=" << cumulative
              << " per_window_peak_logical=" << peak_logical
              << " identity_generation_bytes_after=" << state->identity_bytes() << '\n';
}

void replay_fence_and_eligibility_tests() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    DurableEventOutbox outbox(segments, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "replay fence empty outbox");
    RuntimeStateStore state(files, crypto, key);
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    runtime.authorize_node("room1", 42, true);
    require(runtime.restore_from_journal(), "replay fence runtime recovery");

    std::array<std::uint8_t, 32> binding_digest{};
    binding_digest.fill(0x2d);
    const auto message = make_message(1);
    require(runtime.authenticated_radio_message_callback(message, "room1", "device-room1",
                42, 0, 1000, 0, 3, binding_digest), "authenticated owner event accepted");
    const auto processed = runtime.run_state_once();
    require(processed && processed->ack == gs::AckClass::Durable,
            "event and identity are durable before ACK");
    gs::hub::durable::RetirementSnapshot snapshot;
    snapshot.storage_epoch = 7;
    snapshot.generation = 2;
    snapshot.occupancy_mask = 1;
    auto& node = snapshot.nodes[0];
    node.binding_digest = binding_digest;
    node.enrollment_generation = 3;
    node.current_origin_session = 42;
    node.durable_admission_highwater = 3;
    auto exact = gs::domain_event_from_node_message(message, 0);
    exact.key.physical_device_id = "device-room1";
    require(runtime.identity_retirement_eligibility(exact, 0, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "missing persisted Node retirement proof fails closed");
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank = 1;
    reference.generation = 2;
    reference.digest.fill(0x5a);
    require(outbox.publish_replay_fence(snapshot.storage_epoch, reference, 1) &&
            runtime.bind_replay_fence(snapshot, snapshot.storage_epoch, reference, outbox),
            "selected retirement reference is witnessed by lifecycle root");

    std::array<std::uint8_t, 32> wrong_binding{};
    wrong_binding.fill(0xee);
    require(runtime.identity_retirement_eligibility(exact, 0, 3, wrong_binding) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "retirement eligibility requires the authenticated owner binding digest");
    require(runtime.identity_retirement_eligibility(exact, 0, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "missing durable backend completion blocks identity eligibility");
    complete_outbox_cycle(runtime, 1, 1);
    require(runtime.identity_retirement_eligibility(exact, 0, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::EligibleWithDurableReplayFence,
            "exact completed identity with checkpoint, retirement and replay fence is eligible");
    DurableEventOutbox owner_reboot_outbox(segments, crypto, key);
    require(owner_reboot_outbox.recover() == OutboxRecovery::Ready,
            "replay fence recovers before restart eligibility check");
    OutboxJournalBackend owner_reboot_backend(owner_reboot_outbox);
    RuntimeStateStore owner_reboot_state(files, crypto, key);
    gs::hub::HubRuntime owner_reboot_runtime(32, owner_reboot_backend);
    owner_reboot_runtime.bind_runtime_state(owner_reboot_state);
    require(owner_reboot_runtime.restore_from_journal() &&
            owner_reboot_runtime.bind_replay_fence(snapshot, snapshot.storage_epoch,
                reference, owner_reboot_outbox) &&
            owner_reboot_runtime.identity_retirement_eligibility(exact, 0, 3,
                binding_digest) ==
                gs::hub::IdentityRetirementEligibility::EligibleWithDurableReplayFence,
            "restart preserves authenticated identity owner and eligibility proof");
    auto wrong_session = exact;
    wrong_session.key.session_id = 41;
    require(runtime.identity_retirement_eligibility(wrong_session, 0, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "wrong original EventKey session is not eligible");
    require(runtime.authenticated_radio_message_callback(message, "room1", "device-room1",
                42, 0, 2000, 0, 3, binding_digest),
            "retained exact duplicate keeps ordinary duplicate handling");
    const auto duplicate = runtime.run_state_once();
    require(duplicate && duplicate->ack == gs::AckClass::Durable && !duplicate->state_changed,
            "exact retry after fence does not reapply effects");

    auto stale = make_message(3);
    require(!runtime.authenticated_radio_message_callback(stale, "room1", "device-room1",
                42, 0, 3000, 0, 3, binding_digest),
            "covered retired key without retained identity is rejected before admission");
    require(runtime.identity_retirement_eligibility(exact, 1, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible &&
            runtime.identity_retirement_eligibility(exact, 0, 4, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "wrong owner slot or stale enrollment generation fails eligibility closed");

    snapshot.generation = 3;
    snapshot.nodes[0].pending_count = 1;
    snapshot.nodes[0].pending[0] = {42, 1};
    reference.generation = 3;
    reference.bank = 2;
    reference.digest.fill(0x6b);
    require(outbox.publish_replay_fence(snapshot.storage_epoch, reference, 1) &&
            runtime.bind_replay_fence(snapshot, snapshot.storage_epoch, reference, outbox),
            "pending exception is published in next bounded fence snapshot");
    require(runtime.identity_retirement_eligibility(exact, 0, 3, binding_digest) ==
                gs::hub::IdentityRetirementEligibility::NotEligible,
            "pending exact key blocks identity eligibility");

    Bytes first_root;
    bool root_found = false;
    require(segments.read_lifecycle_root(first_root, root_found) && root_found,
            "bounded replay fence lifecycle root exists");
    for (std::uint64_t generation = 4; generation <= 20; ++generation) {
        snapshot.generation = generation;
        reference.generation = generation;
        reference.bank = static_cast<std::uint8_t>(generation % 3U);
        reference.digest.fill(static_cast<std::uint8_t>(generation));
        require(outbox.publish_replay_fence(snapshot.storage_epoch, reference, 1) &&
                runtime.bind_replay_fence(snapshot, snapshot.storage_epoch, reference, outbox),
                "bounded NVS bank rotation and fence advance");
        Bytes observed;
        require(segments.read_lifecycle_root(observed, root_found) && root_found &&
                observed.size() == first_root.size(),
                "repeated fence advances reuse fixed-size lifecycle metadata");
    }

    DurableEventOutbox recovered(segments, crypto, key);
    require(recovered.recover() == OutboxRecovery::Ready &&
            recovered.replay_fence_matches(snapshot.storage_epoch, reference),
            "replay fence authority survives restart");
}

void replay_fence_publication_cut_tests() {
    using namespace gs::hub::storage;
    for (bool fail_after_write : {false, true}) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        MemorySegments segments(4U * 1024U * 1024U);
        DurableEventOutbox outbox(segments, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty, "fence cut starts empty");
        gs::hub::durable::ReportSnapshotReference reference;
        reference.bank = 0;
        reference.generation = 1;
        reference.digest.fill(0x3c);
        segments.fail_lifecycle_publication_after_write_once = fail_after_write;
        segments.fail_lifecycle_publication_once = !fail_after_write;
        require(outbox.publish_replay_fence_diagnostic(9, reference, 0) ==
                    ReplayFencePublishResult::LifecycleRootPublishFailed &&
                !outbox.healthy() && outbox.record_count() == 0,
                "ambiguous lifecycle publication has a stable failure category and closes mutation");
        DurableEventOutbox rebooted(segments, crypto, key);
        const auto recovered = rebooted.recover();
        require(recovered == OutboxRecovery::Empty,
                "publication cut recovers without fabricated outbox data");
        require(rebooted.replay_fence_matches(9, reference) == fail_after_write,
                "pre-publication cut keeps old authority; post-publication cut selects new fence");
    }
}

void replay_fence_diagnostic_tests() {
    using namespace gs::hub::storage;
    using gs::hub::ReplayFenceReconcileStage;
    using gs::hub::storage::ReplayFencePublishResult;

    require(gs::hub::replay_fence_reconcile_stage_id(ReplayFenceReconcileStage::SelectedStateReload) ==
                std::string("RPF01") &&
            gs::hub::replay_fence_reconcile_stage_id(ReplayFenceReconcileStage::OutboxPublication) ==
                std::string("RPF06") &&
            gs::hub::replay_fence_reconcile_stage_id(ReplayFenceReconcileStage::RuntimeBinding) ==
                std::string("RPF07") &&
            gs::hub::replay_fence_reconcile_stage_id(ReplayFenceReconcileStage::DependenciesUnavailable) ==
                std::string("RPF08"),
            "replay-fence failure stages retain stable externally visible IDs");
    require(replay_fence_publish_result_name(ReplayFencePublishResult::LifecycleRootPublishFailed) ==
                std::string("FENCE_ROOT_PUBLISH_FAILED") &&
            gs::hub::replay_fence_bind_result_name(gs::hub::ReplayFenceBindResult::SnapshotEpochMismatch) ==
                std::string("SNAPSHOT_EPOCH_MISMATCH"),
            "publication and runtime-binding diagnostics retain sanitized categories");

    {
        ReplayFenceReconcileFixture fixture;
        gs::hub::durable::RetirementSnapshot duplicate_candidate;
        require(fixture.repository.apply_authenticated_report(
                    fixture.snapshot, fixture.binding_digest, 0, 3, 10,
                    fixture.report, fixture.report_hmac, duplicate_candidate) ==
                    gs::hub::durable::RetirementReportApply::Duplicate,
                "valid repeated authenticated report is classified as duplicate");
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.succeeded() && result.publication == ReplayFencePublishResult::Published &&
                fixture.outbox.replay_fence_matches(7, fixture.reference),
                "valid selected report publishes and binds the exact replay fence");
        const auto duplicate = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(duplicate.succeeded() &&
                duplicate.publication == ReplayFencePublishResult::AlreadyPublished,
                "duplicate selected state is idempotent and reports already-published fence");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.blobs.fail_all_reads = true;
        const auto result = fixture.runtime.reconcile_replay_fence(
            fixture.durable_store, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::SelectedStateReload &&
                fixture.outbox.healthy() && fixture.outbox.record_count() == 0,
                "selected checkpoint reload failure is diagnosed before outbox mutation");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.blobs.fail_retirement_reads = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::SnapshotReload &&
                fixture.outbox.healthy(),
                "selected authenticated retirement snapshot reload failure has its own stage");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.files.fail_read = "application.head";
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::ReducerCheckpointReload &&
                fixture.outbox.healthy(),
                "reducer checkpoint read failure has its own stage");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.files.files.erase("application.head");
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::ReducerCheckpointMissing,
                "missing reducer checkpoint differs from checkpoint read failure");
    }
    {
        ReplayFenceReconcileFixture fixture;
        auto selected = fixture.selected_state;
        selected.checkpoint.report_snapshot.reset();
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            selected, fixture.repository, fixture.runtime_state, 7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::SnapshotReferenceMissing,
                "selected checkpoint without retirement reference is diagnosed");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.segments.fail_read_publication_once = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::OutboxPublication &&
                result.publication == ReplayFencePublishResult::PublicationReadFailed &&
                fixture.outbox.healthy(),
                "event-publication read failure is distinguished without changing stored state");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.segments.fail_lifecycle_publication_once = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::OutboxPublication &&
                result.publication == ReplayFencePublishResult::LifecycleRootPublishFailed &&
                !fixture.outbox.healthy() && fixture.outbox.record_count() == 0,
                "lifecycle root publication failure remains fail-closed without retiring events");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.segments.fail_read_lifecycle_root_once = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::OutboxPublication &&
                result.publication == ReplayFencePublishResult::LifecycleRootReadbackFailed &&
                !fixture.outbox.healthy(),
                "lifecycle readback I/O failure is distinct and fences further mutation");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.segments.report_lifecycle_root_missing_once = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::OutboxPublication &&
                result.publication == ReplayFencePublishResult::LifecycleRootMissingAfterPublish &&
                !fixture.outbox.healthy(),
                "missing lifecycle readback is distinct from read I/O failure");
    }
    {
        ReplayFenceReconcileFixture fixture;
        fixture.segments.corrupt_lifecycle_root_readback_once = true;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            7, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::OutboxPublication &&
                result.publication == ReplayFencePublishResult::LifecycleRootReadbackMismatch &&
                !fixture.outbox.healthy(),
                "lifecycle readback integrity mismatch is distinct and fail-closed");
    }
    {
        ReplayFenceReconcileFixture fixture;
        const auto result = fixture.runtime.reconcile_selected_replay_fence(
            fixture.selected_state, fixture.repository, fixture.runtime_state,
            8, fixture.outbox);
        require(result.stage == ReplayFenceReconcileStage::RuntimeBinding &&
                result.binding == gs::hub::ReplayFenceBindResult::SnapshotEpochMismatch &&
                !fixture.runtime.durable_admission_open() &&
                fixture.outbox.record_count() == 0,
                "snapshot and installation epoch disagreement prevents runtime admission");
    }

    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    gs::hub::durable::RetirementSnapshotReference ref;
    ref.bank = 0;
    ref.generation = 1;
    ref.digest.fill(0x72);
    {
        MemorySegments segments(4U * 1024U * 1024U);
        DurableEventOutbox not_initialized(segments, crypto, key);
        require(not_initialized.publish_replay_fence_diagnostic(7, ref, 0) ==
                    ReplayFencePublishResult::NotInitialized,
                "uninitialized outbox returns stable diagnostic category");
    }
    {
        MemorySegments segments(4U * 1024U * 1024U);
        DurableEventOutbox outbox(segments, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty, "precondition fixture recovers");
        auto invalid = ref;
        invalid.bank = 0xff;
        require(outbox.publish_replay_fence_diagnostic(7, invalid, 0) ==
                    ReplayFencePublishResult::InvalidReference &&
                outbox.publish_replay_fence_diagnostic(0, ref, 0) ==
                    ReplayFencePublishResult::InvalidEpoch,
                "invalid reference and zero epoch have distinct stable categories");
        segments.fail_read_publication_once = true;
        require(outbox.publish_replay_fence_diagnostic(7, ref, 0) ==
                    ReplayFencePublishResult::PublicationReadFailed,
                "publication-head read failure has stable diagnostic category");
        segments.set_publication(Bytes{0x01, 0x02});
        require(outbox.publish_replay_fence_diagnostic(7, ref, 0) ==
                    ReplayFencePublishResult::PublicationMalformed,
                "malformed publication head has stable diagnostic category");
    }
}

void segmented_lifecycle_reuse_tests() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.segment_count = 16;
    limits.segment_bytes = 16U * 1024U;
    limits.filesystem_workspace_bytes = 128U * 1024U;
    limits.protected_capacity_bytes = 0;
    limits.body_retirement_enabled = true;  // Host-only approved retention gate fixture.

    for (std::uint64_t cycle = 0; cycle < 3; ++cycle) {
        const std::uint64_t first = cycle * 100U + 1U;
        const std::uint64_t last = first + 99U;
        DurableEventOutbox outbox(segments, crypto, key, limits);
        const auto recovery = outbox.recover();
        if (recovery != OutboxRecovery::Empty || outbox.record_count() != first - 1U ||
            outbox.retired_through() != first - 1U)
            std::cerr << "refill recovery cycle=" << cycle << " status=" << int(recovery)
                      << " count=" << outbox.record_count() << " retired="
                      << outbox.retired_through() << '\n';
        require(recovery == OutboxRecovery::Empty &&
                outbox.record_count() == first - 1U &&
                outbox.retired_through() == first - 1U,
                "outbox recovers before each refill cycle");
        RuntimeStateStore state(files, crypto, key);
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "runtime restores checkpoint before refill");
        runtime.authorize_node("room1", 42, true);
        for (std::uint64_t sequence = first; sequence <= last; ++sequence) {
            const auto message = make_message(sequence);
            require(runtime.authenticated_radio_message_callback(message, "room1",
                        "device-room1", 42, 0, sequence * 1000U),
                    "Node event enters authenticated production runtime path");
            const auto processed = runtime.run_state_once(100);
            require(processed && processed->ack == gs::AckClass::Durable,
                    "runtime ACK follows event, identity and reducer checkpoint publication");
        }
        require(outbox.record_count() == last && outbox.capacity_budget_used_bytes() != 0,
                "refill cycle stores exact event bodies in segment capacity");

        NodeRetirementProof node_proof{last, true};
        RetirementAuthorization authorization;
        authorization.checkpoint_boundary = last;
        authorization.authenticated_report_generation = cycle + 1;
        authorization.authenticated_report_digest.fill(
            static_cast<std::uint8_t>(0x41U + cycle));
        authorization.post_sync_retention_satisfied = true;
        authorization.node_retired = node_report_covers_event;
        authorization.context = &node_proof;
        require(outbox.reclaim_completed_history(authorization) ==
                    ReclaimResult::PendingBackendCompletion,
                "Node report and checkpoint cannot retire backend-pending bodies");

        complete_outbox_cycle(runtime, first, last);
        authorization.post_sync_retention_satisfied = false;
        require(outbox.reclaim_completed_history(authorization) ==
                    ReclaimResult::DisabledByRetentionGate,
                "default post-sync retention gate blocks deletion");
        authorization.post_sync_retention_satisfied = true;
        node_proof.allow = false;
        require(outbox.reclaim_completed_history(authorization) ==
                    ReclaimResult::MissingNodeRetirementProof,
                "missing authenticated Node retirement coverage blocks deletion");
        node_proof.allow = true;
        if (cycle == 0) segments.fail_remove_once = true;
        const auto reclaimed = outbox.reclaim_completed_history(authorization);
        if (cycle == 0) {
            require(reclaimed == ReclaimResult::RestartRequired,
                    "interruption after lifecycle-root publication is not reported complete");
        } else {
            require(reclaimed == ReclaimResult::Reclaimed,
                    "completed/checkpointed/Node-retired bodies are reclaimed");
        }
    }

    // The first reclamation was interrupted after publishing the lifecycle root.
    // Recovery completes completion-log reset and segment removal idempotently.
    DurableEventOutbox recovered(segments, crypto, key, limits);
    require(recovered.recover() == OutboxRecovery::Empty &&
            recovered.record_count() == 300 && recovered.retired_through() == 300 &&
            recovered.capacity_budget_used_bytes() == 0 && recovered.completion_bytes() == 0,
            "recovery finishes pending lifecycle transaction and restores capacity");
    RuntimeStateStore state(files, crypto, key);
    OutboxJournalBackend backend(recovered);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(),
            "retired body prefix restores from checkpoint and exact identity log");
    runtime.authorize_node("room1", 42, true);
    const auto old_retry = make_message(17);
    require(runtime.authenticated_radio_message_callback(old_retry, "room1",
                "device-room1", 42, 0, 999999) ,
            "retry after body retirement reaches identity ledger");
    const auto duplicate = runtime.run_state_once(100);
    require(duplicate && duplicate->ack == gs::AckClass::Durable &&
            !duplicate->state_changed && runtime.journal().size() == 300,
            "retired-body retry is ACKed from exact identity without reapplying effects");
}

void lifecycle_publication_cut_tests() {
    using namespace gs::hub::storage;
    for (unsigned cut = 0; cut < 3; ++cut) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        MemorySegments segments(4U * 1024U * 1024U);
        StateFiles files;
        OutboxLimits limits;
        limits.protected_capacity_bytes = 0;
        limits.body_retirement_enabled = true;
        DurableEventOutbox outbox(segments, crypto, key, limits);
        require(outbox.recover() == OutboxRecovery::Empty, "cut fixture starts empty");
        RuntimeStateStore state(files, crypto, key);
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "cut fixture runtime recovers");
        runtime.authorize_node("room1", 42, true);
        for (std::uint64_t sequence = 1; sequence <= 2; ++sequence) {
            const auto message = make_message(sequence);
            require(runtime.authenticated_radio_message_callback(message, "room1",
                        "device-room1", 42, 0, sequence * 1000U) &&
                    runtime.run_state_once(100)->ack == gs::AckClass::Durable,
                    "cut fixture event admission is durable");
        }
        complete_outbox_cycle(runtime, 1, 2);

        NodeRetirementProof node_proof{2, true};
        RetirementAuthorization authorization;
        authorization.checkpoint_boundary = 2;
        authorization.authenticated_report_generation = 1;
        authorization.authenticated_report_digest.fill(0x73);
        authorization.post_sync_retention_satisfied = true;
        authorization.node_retired = node_report_covers_event;
        authorization.context = &node_proof;
        if (cut == 0) segments.fail_lifecycle_publication_once = true;
        if (cut == 1) segments.fail_lifecycle_publication_after_write_once = true;
        if (cut == 2) segments.fail_truncate_after_write_once = true;
        const auto result = outbox.reclaim_completed_history(authorization);
        require(result != ReclaimResult::Reclaimed,
                "injected lifecycle cut cannot report reclamation complete");

        // Stop using the failed instance immediately, then recover through the
        // production outbox API as after a power interruption.
        DurableEventOutbox recovered(segments, crypto, key, limits);
        const auto recovery = recovered.recover();
        const bool recovered_valid = recovery == OutboxRecovery::Ready ||
            (cut != 0 && recovery == OutboxRecovery::Empty);
        if (!recovered_valid)
            std::cerr << "lifecycle_cut=" << cut << " recovery="
                      << static_cast<unsigned>(recovery) << "\n";
        require(recovered_valid,
                "lifecycle cut recovers a valid committed generation");
        if (cut == 0) {
            require(recovered.retired_through() == 0 && recovered.record_count() == 2 &&
                    recovered.capacity_budget_used_bytes() != 0 &&
                    recovered.backend_completed_count() == 2,
                    "pre-publication failure preserves all completed bodies");
        } else {
            require(recovered.retired_through() == 2 && recovered.record_count() == 2 &&
                    recovered.capacity_budget_used_bytes() == 0 &&
                    recovered.backend_completed_count() == 0,
                    "published lifecycle root completes reset and body reclaim on restart");
        }
    }
}

void high_volume_lifecycle_test() {
    using namespace gs::hub::storage;
    constexpr std::uint64_t count = 3278;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    OutboxLimits limits;
    limits.protected_capacity_bytes = 0;
    limits.body_retirement_enabled = true;  // Deterministic host authorization fixture.
    DurableEventOutbox outbox(segments, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "HIGH lifecycle starts empty");
    RuntimeStateStore state(files, crypto, key);
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.bind_runtime_state(state);
    require(runtime.restore_from_journal(), "HIGH lifecycle runtime restores");
    runtime.authorize_node("room1", 42, true);
    for (std::uint64_t sequence = 1; sequence <= count; ++sequence) {
        auto fixture_event = event(sequence);
        switch (sequence % 8U) {
            case 0: fixture_event.kind = gs::EventKind::Motion; break;
            case 1: fixture_event.kind = gs::EventKind::DoorOpen;
                    fixture_event.sensor_type = gs::SensorType::Reed; break;
            case 2: fixture_event.kind = gs::EventKind::DoorClosed;
                    fixture_event.sensor_type = gs::SensorType::Reed; break;
            case 3: fixture_event.kind = gs::EventKind::CallFamily;
                    fixture_event.sensor_type = gs::SensorType::Button; break;
            case 4: fixture_event.kind = gs::EventKind::OkPressed;
                    fixture_event.sensor_type = gs::SensorType::Button; break;
            case 5: fixture_event.kind = gs::EventKind::Gap;
                    fixture_event.sensor_type = gs::SensorType::System; break;
            case 6: fixture_event.kind = gs::EventKind::Heartbeat;
                    fixture_event.sensor_type = gs::SensorType::Heartbeat; break;
            default:
                fixture_event.kind = gs::EventKind::MotionSummary;
                fixture_event.sensor_type = gs::SensorType::Pir;
                fixture_event.motion_aggregate = gs::DomainEvent::MotionAggregate{
                    3, fixture_event.monotonic_ms - 1500, fixture_event.monotonic_ms};
                break;
        }
        const auto message = gs::node_message_from_event(fixture_event);
        require(runtime.authenticated_radio_message_callback(message, "room1",
                    "device-room1", 42, 0, sequence * 1000U),
                "HIGH mixed exact event admitted through authenticated runtime path");
        const auto processed = runtime.run_state_once(100);
        require(processed && processed->ack == gs::AckClass::Durable,
                "HIGH Durable ACK follows event publication");
    }
    bool first_identity_found = false;
    bool last_identity_found = false;
    require(outbox.record_count() == count && state.identity_bytes() != 0 &&
            state.contains_identity(event(1).key, first_identity_found) && first_identity_found &&
            state.contains_identity(event(count).key, last_identity_found) && last_identity_found,
            "HIGH body and independent identities both retained");
    const auto high_event_bytes = outbox.capacity_budget_used_bytes();

    gs::hub::CloudSync cloud(runtime.journal());
    cloud.set_connected(true, count);
    for (std::uint64_t sequence = 1; sequence <= count; ++sequence) {
        const auto event_key = event(sequence).key;
        const gs::hub::BackendCommitReply receipt{
            gs::hub::BackendReplyStatus::Committed, event_key, true, false};
        require(cloud.handle_backend_reply(event_key, receipt, sequence) ==
                    gs::hub::BackendReceiptResult::Completed,
                "HIGH event retirement requires exact authenticated backend receipt");
    }
    const auto high_completion_bytes = outbox.completion_bytes();

    NodeRetirementProof node_proof{count, true};
    RetirementAuthorization authorization;
    authorization.checkpoint_boundary = count;
    authorization.authenticated_report_generation = 1;
    authorization.authenticated_report_digest.fill(0x65);
    authorization.post_sync_retention_satisfied = true;
    authorization.node_retired = node_report_covers_event;
    authorization.context = &node_proof;
    require(outbox.reclaim_completed_history(authorization) == ReclaimResult::Reclaimed &&
            outbox.retired_through() == count && outbox.capacity_budget_used_bytes() == 0,
            "HIGH completed history reclaims physical segment capacity");

    const auto refill = make_message(count + 1);
    require(runtime.authenticated_radio_message_callback(refill, "room1",
                "device-room1", 42, 0, (count + 1U) * 1000U) &&
            runtime.run_state_once(100)->ack == gs::AckClass::Durable &&
            outbox.record_count() == count + 1U && outbox.capacity_budget_used_bytes() != 0,
            "HIGH reclaimed capacity accepts a new durable event");
    std::cout << "high_lifecycle_records=" << count
              << " event_bytes_before_reclaim=" << high_event_bytes
              << " retained_identity_bytes=" << state.identity_bytes()
              << " completion_bytes_before_reclaim=" << high_completion_bytes
              << " completion_bytes_after_reclaim=" << outbox.completion_bytes()
              << " refill_bytes=" << outbox.capacity_budget_used_bytes() << "\n";
}

void incremental_completion_reuse_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments segments(4U * 1024U * 1024U);
    StateFiles files;
    std::uint64_t cumulative = 0;
    constexpr std::uint64_t total = 6556;
    for (std::uint64_t window = 0; cumulative < total; ++window) {
        DurableEventOutbox outbox(segments, crypto, key);
        require(outbox.recover() == (window == 0 ? OutboxRecovery::Empty : OutboxRecovery::Ready),
                "incremental window recovers retained mixed history");
        RuntimeStateStore state(files, crypto, key);
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "incremental reducer checkpoint restores");
        runtime.authorize_node("room1", 42, true);
        if (window != 0) {
            require(outbox.backend_completed_count() == cumulative, "snapshot completions survive reboot");
            const auto duplicate = make_message(2);
            require(runtime.authenticated_radio_message_callback(duplicate, "room1", "device-room1",
                        42, 0, 999999) && !runtime.run_state_once(100)->state_changed,
                    "ACK-loss duplicate after compaction does not reapply reducer effect");
            gs::hub::CloudSync cloud(runtime.journal());
            cloud.set_connected(true, 0);
            const auto pending = cloud.next_batch(0, total + 1);
            require(pending.size() == (window == 1 ? 2U : 1U) && pending.front().key.sequence == 1,
                    "reboot selects only pending event; completed backend operations are suppressed");
        }
        const auto count = std::min<std::uint64_t>(window == 0 ? 5589 : 500, total - cumulative);
        const auto first = cumulative + 2;
        const auto last = cumulative + count + 1;
        for (auto sequence = window == 0 ? 1 : first; sequence <= last; ++sequence) {
            const auto message = make_message(sequence);
            require(runtime.authenticated_radio_message_callback(message, "room1", "device-room1",
                        42, 0, sequence * 1000) &&
                    runtime.run_state_once(100)->ack == gs::AckClass::Durable,
                    "refill appends authenticated bodies and exact identities without deleting any");
        }
        complete_outbox_cycle(runtime, first, last);
        cumulative += count;
        if (window == 0) {
            const auto extra = make_message(last + 1);
            require(runtime.authenticated_radio_message_callback(extra, "room1", "device-room1", 42,
                        0, (last + 1) * 1000) && runtime.run_state_once(100)->ack == gs::AckClass::Durable,
                    "append pending body beside a full completion stream");
            require(outbox.completion_reclamation_needed() &&
                    !outbox.mark_backend_completed(event(last + 1).key.str()) && outbox.healthy(),
                    "receipt stream is actually full before capacity reclamation");
        }
        const auto body_bytes = outbox.committed_frame_bytes();
        const auto identity_bytes = state.identity_bytes();
        bool exists = false;
        std::uint32_t before = 0, after = 0;
        require(segments.completion_size(exists, before) && exists && before == outbox.completion_bytes(),
                "measure actual adapter receipt bytes before reclaim");
        NodeRetirementProof proof{last, true};
        RetirementAuthorization authorization;
        authorization.checkpoint_boundary = outbox.record_count();
        authorization.authenticated_report_generation = window + 1;
        authorization.authenticated_report_digest.fill(static_cast<std::uint8_t>(0x71 + window));
        authorization.node_retired = node_report_covers_event;
        authorization.context = &proof;
        if (window == 0) {
            proof.allow = false;
            require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::MissingNodeRetirementProof &&
                    outbox.completion_bytes() == before, "missing retirement proof preserves authoritative receipts");
            proof.allow = true;
            proof.owner_session = 41;
            require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::MissingNodeRetirementProof,
                    "stale owner generation in Node proof cannot replace an exact completion");
            proof.owner_session = 42;
            proof.highwater = last - 1;
            require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::MissingNodeRetirementProof,
                    "incomplete report cannot substitute a later completion");
            proof.highwater = last;
            --authorization.checkpoint_boundary;
            require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::CheckpointBehind,
                    "checkpoint dependency must cover snapshot boundary");
            ++authorization.checkpoint_boundary;
        } else {
            --authorization.authenticated_report_generation;
            require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::InvalidAuthorization,
                    "same generation with different report digest cannot replace ownership fence");
            if (window > 1) {
                --authorization.authenticated_report_generation;
                require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::InvalidAuthorization,
                        "stale report generation cannot replace retirement fence");
                ++authorization.authenticated_report_generation;
            }
            ++authorization.authenticated_report_generation;
        }
        require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::Reclaimed,
                "mixed pending and completed history reclaims receipts with body deletion disabled");
        require(segments.completion_size(exists, after) && after == 0 && outbox.completion_bytes() == 0 &&
                outbox.backend_completed_count() == cumulative && outbox.retired_through() == 0 &&
                outbox.committed_frame_bytes() == body_bytes && state.identity_bytes() == identity_bytes,
                "actual writable receipt bytes recovered; bodies and identity evidence stay intact");
        Bytes root; bool found = false;
        require(segments.read_lifecycle_root(root, found) && found && root.size() < 1100,
                "replacement root has bounded compact actual byte size");
        std::cout << "incremental_window=" << window << " cumulative_completions=" << cumulative
                  << " completion_bytes_before=" << before << " completion_bytes_after=" << after
                  << " lifecycle_root_bytes=" << root.size() << " retained_body_bytes=" << body_bytes
                  << " retained_identity_bytes=" << identity_bytes << "\n";
    }
    require(!segments.reused_completion_nonce && segments.all_completion_nonces.size() == total,
            "completion nonce uniqueness survives ordinal reuse across reclamation windows");
    DurableEventOutbox reboot(segments, crypto, key);
    require(reboot.recover() == OutboxRecovery::Ready && reboot.backend_completed_count() == total,
            "6556 cumulative completions recover after repeated append, compact and refill");
}

void completion_overlap_recovery_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments flash(4U * 1024U * 1024U);
    DurableEventOutbox outbox(flash, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "overlap fixture empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.authorize_node("room1", 42, true);
    admit(runtime, 1);
    admit(runtime, 2);

    const auto first = event(1).key.str();
    const auto second = event(2).key.str();
    auto left = flash;
    auto right = flash;
    DurableEventOutbox left_writer(left, crypto, key), right_writer(right, crypto, key);
    require(left_writer.recover() == OutboxRecovery::Ready &&
            right_writer.recover() == OutboxRecovery::Ready &&
            left_writer.mark_backend_completed(first) &&
            right_writer.mark_backend_completed(second), "independent completion prefixes");
    auto duplicate = left;
    const auto offset = static_cast<std::uint32_t>(right_writer.completion_bytes());
    require(right_writer.mark_backend_completed(first), "independent second receipt");
    Bytes suffix(right_writer.completion_bytes() - offset), head;
    std::size_t actual = 0;
    bool found = false;
    require(right.read_completion(offset, suffix.data(), suffix.size(), actual) &&
            actual == suffix.size() && duplicate.append_completion(suffix.data(), suffix.size()) &&
            right.read_completion_publication(head, found) && found &&
            duplicate.publish_completion_publication(head), "synthetic authenticated duplicate stream");
    DurableEventOutbox duplicate_reader(duplicate, crypto, key);
    require(duplicate_reader.recover() == OutboxRecovery::IntegrityFailure,
            "two published receipts for one event fail closed");
    RetirementAuthorization blocked_authority;
    require(duplicate_reader.reclaim_completion_metadata(blocked_authority) ==
                ReclaimResult::RestartRequired &&
            !duplicate_reader.mark_backend_completed(second),
            "a faulted receipt stream cannot be reclaimed or advanced");
    Bytes observed_head, observed_suffix(suffix.size());
    std::uint32_t duplicate_bytes = 0;
    require(duplicate.completion_size(found, duplicate_bytes) && found &&
            duplicate_bytes == offset + suffix.size() &&
            duplicate.read_completion(offset, observed_suffix.data(), observed_suffix.size(), actual) &&
            actual == suffix.size() && observed_suffix == suffix &&
            duplicate.read_completion_publication(observed_head, found) && found &&
            observed_head == head,
            "rejected history retains its receipt tail and authenticated head");
    DurableEventOutbox duplicate_reopened(duplicate, crypto, key);
    require(duplicate_reopened.recover() == OutboxRecovery::IntegrityFailure,
            "reopening cannot turn invalid published history into pending events");

    // A valid older backup cannot substitute for the selected publication.
    // Use a copy of the prefix while keeping the authenticated latest head.
    auto missing_published_suffix = left;
    require(missing_published_suffix.publish_completion_publication(head),
            "fixture binds older receipt bytes to the latest published head");
    DurableEventOutbox incomplete_reader(missing_published_suffix, crypto, key);
    require(incomplete_reader.recover() == OutboxRecovery::IntegrityFailure,
            "older receipt prefix cannot satisfy the selected completion head");
    bool first_completed = false, second_completed = true;
    require(left_writer.backend_completed(first, first_completed) && first_completed &&
            left_writer.backend_completed(second, second_completed) && !second_completed,
            "older valid history has its own exact completed and pending obligations");

    auto snapshot_stream = flash;
    DurableEventOutbox snapshot_writer(snapshot_stream, crypto, key);
    require(snapshot_writer.recover() == OutboxRecovery::Ready &&
            snapshot_writer.mark_backend_completed(second), "independent snapshot prefix");
    NodeRetirementProof proof{2, true};
    RetirementAuthorization authority;
    authority.checkpoint_boundary = 2;
    authority.authenticated_report_generation = 1;
    authority.authenticated_report_digest.fill(0x61);
    authority.node_retired = node_report_covers_event;
    authority.context = &proof;
    require(left_writer.reclaim_completion_metadata(authority) == ReclaimResult::Reclaimed &&
            snapshot_writer.reclaim_completion_metadata(authority) == ReclaimResult::Reclaimed &&
            snapshot_writer.mark_backend_completed(first), "independent snapshot histories");
    Bytes root;
    require(left.read_lifecycle_root(root, found) && found &&
            snapshot_stream.publish_lifecycle_root(root), "synthetic snapshot and receipt overlap");
    DurableEventOutbox snapshot_reader(snapshot_stream, crypto, key);
    require(snapshot_reader.recover() == OutboxRecovery::IntegrityFailure,
            "overlapping authenticated snapshot and published receipt fail closed");
    // Exercise the field-shaped case: an overlap before the selected head,
    // with a further committed receipt and a separate pending obligation.
    // This is a host-only qualification fixture, not a recovery implementation.
    {
        MemorySegments seed(4U * 1024U * 1024U);
        DurableEventOutbox seed_writer(seed, crypto, key);
        require(seed_writer.recover() == OutboxRecovery::Empty, "suffix fixture empty");
        OutboxJournalBackend seed_backend(seed_writer);
        gs::hub::HubRuntime seed_runtime(32, seed_backend);
        seed_runtime.authorize_node("room1", 42, true);
        for (std::uint64_t seq = 1; seq <= 4; ++seq) admit(seed_runtime, seq);

        auto prefix = seed;
        auto reference = seed;
        DurableEventOutbox prefix_writer(prefix, crypto, key);
        DurableEventOutbox reference_writer(reference, crypto, key);
        const auto one = event(1).key.str(), two = event(2).key.str();
        const auto three = event(3).key.str(), four = event(4).key.str();
        require(prefix_writer.recover() == OutboxRecovery::Ready &&
                reference_writer.recover() == OutboxRecovery::Ready &&
                prefix_writer.mark_backend_completed(one) &&
                reference_writer.mark_backend_completed(two), "suffix fixture prefixes");
        const auto prefix_bytes = static_cast<std::uint32_t>(reference_writer.completion_bytes());
        require(prefix_writer.completion_bytes() == prefix_bytes &&
                reference_writer.mark_backend_completed(one), "suffix fixture overlap receipt");
        const auto overlap_end = static_cast<std::uint32_t>(reference_writer.completion_bytes());
        require(reference_writer.mark_backend_completed(three), "suffix fixture later receipt");
        const auto full_bytes = static_cast<std::uint32_t>(reference_writer.completion_bytes());
        require(full_bytes > overlap_end && overlap_end > prefix_bytes,
                "fixture includes a published suffix beyond the duplicate");
        Bytes tail(full_bytes - prefix_bytes), selected_head;
        std::size_t read = 0;
        bool present = false;
        require(reference.read_completion(prefix_bytes, tail.data(), tail.size(), read) &&
                read == tail.size() && reference.read_completion_publication(selected_head, present) &&
                present, "suffix fixture selected receipt history");

        // The independently valid reference has three completed identities and
        // one pending identity. It is a control, not a substitute for the bad history.
        DurableEventOutbox reference_reader(reference, crypto, key);
        require(reference_reader.recover() == OutboxRecovery::Ready &&
                reference_reader.record_count() == 4 && reference_reader.backend_completed_count() == 3,
                "valid reference preserves exact obligations");
        bool pending_completed = true;
        require(reference_reader.backend_completed(four, pending_completed) && !pending_completed,
                "valid reference retains the fourth event pending");
#ifndef GS148_OLD_READER
        require(!reference_reader.host_overlap_projection().complete_selected_scan,
                "normal recovery exposes no overlap projection");
#endif

        auto verify_rejection = [&](MemorySegments& image, std::size_t expected_size,
                                    [[maybe_unused]] bool complete_selected_scan,
                                    std::size_t expected_read_end = 0) {
            Bytes before(expected_size), after(expected_size), observed_head;
            std::uint32_t stored_size = 0;
            require(image.completion_size(present, stored_size) && present && stored_size == expected_size &&
                    image.read_completion(0, before.data(), before.size(), read) && read == before.size(),
                    "capture complete synthetic receipt bytes before recovery");
            // Measure only the actual recovery reader, not the fixture's
            // before/after byte captures. A complete suffix must be inspected.
            std::size_t recovery_read_end = 0;
            image.on_completion_read = [&](std::uint32_t at, std::size_t count) {
                recovery_read_end = std::max(recovery_read_end,
                    static_cast<std::size_t>(at) + count);
            };
            DurableEventOutbox reader(image, crypto, key);
            const auto result = reader.recover();
            image.on_completion_read = {};
            require(result == OutboxRecovery::IntegrityFailure && !reader.healthy(),
                    "ambiguous published history must remain closed under current policy");
            const auto required_end = expected_read_end ? expected_read_end : expected_size;
            // The bounded reader may fetch the fixture's single trailing byte.
            // The projection assertions below still require exact decoded
            // selected-history coverage and forbid authority for a torn tail.
            require(recovery_read_end == required_end ||
                    (expected_read_end && expected_size == required_end + 1 &&
                     recovery_read_end == expected_size),
                    "diagnostic recovery covers published suffix within the exact fixture extent");
#ifndef GS148_OLD_READER
            // The pinned compatibility reader predates this host-only API.
            const auto projection = reader.host_overlap_projection();
            require(projection.complete_selected_scan == complete_selected_scan,
                    "projection requires exact selected receipt coverage");
            using ReceiptEvidence = DurableEventOutbox::HostOverlapProjection::ReceiptEvidence;
            require(projection.evidence_for(0) == ReceiptEvidence::Unknown &&
                    projection.evidence_for(99) == ReceiptEvidence::Unknown,
                    "out-of-scope ordinal cannot establish absence or completion");
            if (complete_selected_scan) {
                require(projection.evidence_for(1) == ReceiptEvidence::CompletionObserved &&
                        projection.evidence_for(3) == ReceiptEvidence::CompletionObserved &&
                        projection.evidence_for(2) == ReceiptEvidence::PendingBySelectedHistory &&
                        projection.evidence_for(4) == ReceiptEvidence::PendingBySelectedHistory,
                        "selected history preserves pending obligations; no authority inferred");
                auto conflicting_projection = projection;
                conflicting_projection.retained_pending.insert(
                    conflicting_projection.retained_pending.begin(), 1);
                require(conflicting_projection.evidence_for(1) == ReceiptEvidence::Inconsistent,
                        "conflicting projected evidence cannot imply completion");
                require(projection.receipt_head == 3 && projection.event_head == 4 &&
                        projection.repeated_receipts == 1 &&
                        projection.first_repeat_receipt == 2 && projection.first_repeat_event == 1 &&
                        projection.receipt_event_ordinals == std::vector<std::uint64_t>{1, 1, 3} &&
                        projection.retained_completed == std::vector<std::uint64_t>{1, 3} &&
                        projection.retained_pending == std::vector<std::uint64_t>{2, 4},
                        "selected stream 1,1,3 projects exact retained sets; never copy the control");
                require(reader.recover() == OutboxRecovery::IntegrityFailure && !reader.healthy(),
                        "repeated diagnostic recovery still rejects overlap");
                const auto repeated = reader.host_overlap_projection();
                require(repeated.complete_selected_scan &&
                        repeated.receipt_head == projection.receipt_head &&
                        repeated.event_head == projection.event_head &&
                        repeated.checkpoint_boundary == projection.checkpoint_boundary &&
                        repeated.repeated_receipts == projection.repeated_receipts &&
                        repeated.receipt_event_ordinals == projection.receipt_event_ordinals &&
                        repeated.retained_completed == projection.retained_completed &&
                        repeated.retained_pending == projection.retained_pending,
                        "repeated scan produces the same non-authoritative projection");
            } else {
                require(projection.evidence_for(1) == ReceiptEvidence::Unknown &&
                        projection.receipt_event_ordinals.empty() &&
                        projection.retained_completed.empty() && projection.retained_pending.empty() &&
                        projection.receipt_head == 0 && projection.repeated_receipts == 0,
                        "partial or missing selected history exposes no projected obligations");
            }
#endif
            require(!reader.mark_backend_completed(four), "no completion mutation after rejection");
            require(image.completion_size(present, stored_size) && present && stored_size == expected_size &&
                    image.read_completion(0, after.data(), after.size(), read) && read == after.size() &&
                    after == before && image.read_completion_publication(observed_head, present) &&
                    present && observed_head == selected_head,
                    "rejected history preserves every supplied receipt and selected head");
        };
        auto full = prefix;
        require(full.append_completion(tail.data(), tail.size()) &&
                full.publish_completion_publication(selected_head), "complete overlap with suffix");
        verify_rejection(full, full_bytes, true);

        auto missing_suffix = prefix;
        const auto partial_size = overlap_end - prefix_bytes;
        require(missing_suffix.append_completion(tail.data(), partial_size) &&
                missing_suffix.publish_completion_publication(selected_head), "missing committed suffix fixture");
        verify_rejection(missing_suffix, overlap_end, false);

#ifndef GS148_OLD_READER
        // A separately prepared synthetic owner witness and exact body inventory
        // exercise the production-capable read-only candidate stage. No fixture
        // callback is a substitute for the actual boot-time authenticated owner.
        auto proof_seed = seed;
        DurableEventOutbox proof_seed_writer(proof_seed, crypto, key);
        require(proof_seed_writer.recover() == OutboxRecovery::Ready, "proof seed ready");
        gs::hub::durable::ReportSnapshotReference report;
        report.bank = 0; report.generation = 9; report.digest.fill(0x61);
        require(proof_seed_writer.publish_replay_fence(7, report, 4), "selected owner witness");
        Bytes proof_root;
        require(proof_seed.read_lifecycle_root(proof_root, present) && present,
                "capture synthetic owner root");
        auto proof_image = full;
        require(proof_image.publish_lifecycle_root(proof_root), "bind synthetic owner root");
        struct ProofInventory {
            std::vector<std::pair<std::string, Bytes>> bodies;
            bool current{true};
            bool missing{false};
            bool expire_during_scan{false};
        } inventory;
        const auto collect_body = [](void* opaque, std::uint64_t ordinal,
                const std::string& key, const Bytes& payload) {
            auto& rows = static_cast<ProofInventory*>(opaque)->bodies;
            if (ordinal != rows.size() + 1) return false;
            rows.emplace_back(key, payload);
            return true;
        };
        require(proof_seed_writer.for_each(collect_body, &inventory) && inventory.bodies.size() == 4,
                "exact fixture body evidence");
        DurableEventOutbox::HistoricalOverlapProof proof;
        proof.storage_epoch = 7; proof.report = report; proof.checkpoint_boundary = 4;
        proof.context = &inventory;
        proof.authority_current = [](void* opaque) {
            return static_cast<ProofInventory*>(opaque)->current;
        };
        proof.verify_obligation = [](void* opaque, std::uint64_t ordinal,
                const std::string& key, const Bytes& payload, bool completed) {
            auto& inventory = *static_cast<ProofInventory*>(opaque);
            if (inventory.expire_during_scan) inventory.current = false;
            if (ordinal == 0 || ordinal > inventory.bodies.size() || inventory.missing) return false;
            const auto& body = inventory.bodies[ordinal - 1];
            return body.first == key && body.second == payload && completed == (ordinal == 1 || ordinal == 3);
        };
        DurableEventOutbox::HistoricalOverlapCandidate candidate;
        DurableEventOutbox proof_reader(proof_image, crypto, key);
        Bytes before_receipts(full_bytes), after_receipts(full_bytes), before_publication, observed;
        require(proof_image.read_completion(0, before_receipts.data(), before_receipts.size(), read) &&
                read == before_receipts.size() && proof_image.read_publication(before_publication, present) &&
                present, "capture source before preparation");
        const auto lifecycle_writes = proof_image.lifecycle_publish_count;
        const auto read_bodies = [](MemorySegments& image) {
            std::vector<Bytes> bodies;
            for (std::uint16_t n = 0; n < 32; ++n) {
                bool exists = false;
                std::uint32_t size = 0;
                std::size_t actual = 0;
                require(image.segment_size(n, exists, size), "fixture segment inventory");
                Bytes bytes(size);
                if (size != 0) require(image.read(n, 0, bytes.data(), size, actual) &&
                                        actual == size, "fixture exact segment read");
                // Include presence, including an existing empty segment.
                bytes.insert(bytes.begin(), exists ? 1 : 0);
                bodies.push_back(std::move(bytes));
            }
            return bodies;
        };
        const auto original_bodies = read_bodies(proof_image);
        require(proof_reader.prepare_historical_overlap(proof, candidate) && candidate.prepared &&
                candidate.event_head == 4 && candidate.receipt_head == 3 &&
                candidate.checkpoint_boundary == 4 && candidate.redundant_receipts == 1 &&
                candidate.completed == 2 && candidate.pending == 2 &&
                candidate.completed_bitmap == Bytes{0x05} && !proof_reader.healthy() &&
                !proof_reader.mark_backend_completed(four), "exact prepared bitmap remains non-authoritative");
        const auto binding = candidate.source_binding;
        require(proof_reader.prepare_historical_overlap(proof, candidate) &&
                candidate.source_binding == binding && !proof_reader.healthy(), "stable prepared source binding");
        require(!proof_seed_writer.prepare_historical_overlap(proof, candidate) &&
                !candidate.prepared && proof_seed_writer.healthy(), "healthy reader stays healthy");
        auto missing_callback = proof; missing_callback.verify_obligation = nullptr;
        require(!proof_reader.prepare_historical_overlap(missing_callback, candidate) &&
                !candidate.prepared, "missing proof callback rejects");
        auto wrong_epoch = proof; ++wrong_epoch.storage_epoch;
        require(!proof_reader.prepare_historical_overlap(wrong_epoch, candidate) && !candidate.prepared,
                "wrong owner epoch rejects and clears prior candidate");
        auto wrong_report = proof; wrong_report.report.digest[0] ^= 1;
        require(!proof_reader.prepare_historical_overlap(wrong_report, candidate) && !candidate.prepared,
                "wrong report rejects");
        auto behind = proof; --behind.checkpoint_boundary;
        require(!proof_reader.prepare_historical_overlap(behind, candidate) && !candidate.prepared,
                "reducer checkpoint coverage cannot be replaced by receipt head");
        inventory.missing = true;
        require(!proof_reader.prepare_historical_overlap(proof, candidate) && !candidate.prepared,
                "missing independent obligation proof rejects");
        inventory.missing = false; inventory.expire_during_scan = true;
        require(!proof_reader.prepare_historical_overlap(proof, candidate) && !candidate.prepared,
                "owner proof expiring during verification rejects");
        inventory.current = true; inventory.expire_during_scan = false;
        require(proof_image.lifecycle_publish_count == lifecycle_writes &&
                proof_image.read_publication(observed, present) && present && observed == before_publication &&
                proof_image.read_lifecycle_root(observed, present) && present && observed == proof_root &&
                proof_image.read_completion_publication(observed, present) && present && observed == selected_head &&
                proof_image.read_completion(0, after_receipts.data(), after_receipts.size(), read) &&
                read == after_receipts.size() && before_receipts == after_receipts &&
                read_bodies(proof_image) == original_bodies && !proof_reader.healthy(),
                "preparation never changes selected source or opens admission");

        // Inspect an independently authenticated dense identity ledger without
        // truncating tails, removing inactive candidates or publishing state.
        StateFiles identity_files;
        gs::hub::storage::RuntimeStateStore identity_writer(identity_files,crypto,key);
        gs::hub::storage::IdentityOwnerEvidence identity_owner;
        identity_owner.enrollment_slot=0; identity_owner.enrollment_generation=9;
        identity_owner.binding_digest.fill(0x63);
        require(identity_writer.recover(0),"inspection source recovery");
        for (std::uint64_t n=1;n<=4;++n) {
            gs::DomainEvent accepted;
            require(gs::hub::HubJournal::decode_event_payload(inventory.bodies[n-1].second,accepted) &&
                    identity_writer.prepare_identity(accepted,n,{},&identity_owner) &&
                    identity_writer.confirm_event_publication(n),"independent identity row publication");
        }
        require(identity_writer.save_checkpoint(Bytes{0x31},4),"inspection checkpoint");
        identity_files.files["identity.a"]=Bytes{0x42};
        const auto original_identity=identity_files.files;
        gs::hub::storage::RuntimeStateStore inspector(identity_files,crypto,key);
        require(inspector.prepare_overlap_inventory(4) && inspector.overlap_inventory_current() &&
                identity_files.files==original_identity,"strict inspection preserves every source file");
        require(!inspector.save_checkpoint(Bytes{0x32},4) &&
                identity_files.files==original_identity,"read-only inspection cannot save state");
        identity_files.files["identity.log"].push_back(0x55);
        const auto torn_identity=identity_files.files;
        gs::hub::storage::RuntimeStateStore torn_inspector(identity_files,crypto,key);
        require(!torn_inspector.prepare_overlap_inventory(4) && identity_files.files==torn_identity,
                "strict inspection rejects rather than truncates an identity tail");

        // Use actual archive and selected-root transaction with synthetic proof;
        // the original fixture stays unchanged for the rejection tests below.
        for (unsigned cut=0;cut<9;++cut) {
            auto repaired_image=proof_image;
            StateFiles archive_files;
            DurableEventOutbox repaired(repaired_image,crypto,key);
            if (cut==1) archive_files.capacity_bytes=1024;
            if (cut==2) archive_files.partial_append=true;
            if (cut==3) repaired_image.fail_lifecycle_publication_once=true;
            if (cut==4) repaired_image.fail_lifecycle_publication_after_write_once=true;
            if (cut==5) repaired_image.fail_next_completion_publication();
            if (cut==6) repaired_image.fail_truncate_after_write_once=true;
            if (cut==7 || cut==8) {
                repaired_image.fail_lifecycle_at=repaired_image.lifecycle_publish_count+2;
                repaired_image.fail_lifecycle_at_after_write=(cut==8);
            }
            const bool first=repaired.repair_historical_overlap(proof,archive_files);
            require(first==(cut==0),"overlap repair initial cut result");
            if (cut!=0) {
                require(!repaired.healthy(),"interrupted repair remains closed");
                if (cut==1 || cut==2 || cut==3) {
                    Bytes intact(before_receipts.size()); std::size_t got=0;
                    require(repaired_image.read_completion(0,intact.data(),intact.size(),got) &&
                            got==intact.size() && intact==before_receipts,
                            "preselection failure retains original receipt stream");
                }
                archive_files.halted=false; archive_files.capacity_bytes=4U*1024U*1024U;
                DurableEventOutbox reboot(repaired_image,crypto,key);
                if (reboot.recover()!=OutboxRecovery::Ready)
                    require(reboot.repair_historical_overlap(proof,archive_files),
                            "same source resumes verified repair after interruption");
                require(reboot.healthy(),"reboot repaired reader healthy");
            }
            require(archive_files.files.size()==1,"single source archive retained");
            const auto& saved=archive_files.files.begin()->second;
            require(saved.size()>before_receipts.size() &&
                    std::equal(before_receipts.begin(),before_receipts.end(),
                               saved.end()-before_receipts.size()),"archive exact original receipts");
            require(read_bodies(repaired_image)==original_bodies,"repair preserves all bodies");
            DurableEventOutbox reopened(repaired_image,crypto,key);
            require(reopened.recover()==OutboxRecovery::Ready && reopened.healthy(),"repaired snapshot replay");
            for (std::uint64_t n=1;n<=4;++n) {
                bool completed=false;
                require(reopened.backend_completed(inventory.bodies[n-1].first,completed) &&
                        completed==(n==1 || n==3),"repair preserves exact pending/completed obligations");
            }
            const auto saved_before=saved;
            require(reopened.mark_backend_completed(inventory.bodies[1].first),"later completion after repair");
            DurableEventOutbox later(repaired_image,crypto,key);
            bool completed=false;
            require(later.recover()==OutboxRecovery::Ready &&
                    later.backend_completed(inventory.bodies[1].first,completed) && completed &&
                    archive_files.files.begin()->second==saved_before,"later receipt retains archive and survives reboot");
        }
        std::cout << "PASS: source-preserving overlap publication, eight interruption/resource cases and subsequent receipt\n";
        auto proof_missing = missing_suffix;
        require(proof_missing.publish_lifecycle_root(proof_root), "partial proof image root");
        DurableEventOutbox proof_missing_reader(proof_missing, crypto, key);
        require(!proof_missing_reader.prepare_historical_overlap(proof, candidate) && !candidate.prepared,
                "independent proof cannot replace missing selected receipts");
        // Stage an additional unpublished event in a separate synthetic image.
        auto staged_body = proof_seed;
        DurableEventOutbox staging_writer(staged_body, crypto, key);
        require(staging_writer.recover() == OutboxRecovery::Ready, "staged body seed ready");
        const auto staged_event = event(5);
        Bytes staged_payload;
        require(gs::hub::HubJournal::encode_event_payload(staged_event, staged_payload),
                "encode staged body fixture");
        staged_body.fail_next_publication();
        require(staging_writer.append(staged_event.key.str(), staged_payload, AdmissionClass::Ordinary) !=
                    gs::hub::storage::OutboxAdmission::Committed && !staging_writer.healthy(),
                "create unpublished body fixture");
        require(staged_body.append_completion(before_receipts.data(), before_receipts.size()) &&
                staged_body.publish_completion_publication(selected_head), "stage overlap receipts");
        const auto staged_source = read_bodies(staged_body);
        DurableEventOutbox staged_reader(staged_body, crypto, key);
        require(!staged_reader.prepare_historical_overlap(proof, candidate) && !candidate.prepared &&
                !staged_reader.healthy() && read_bodies(staged_body) == staged_source,
                "unpublished event cannot enter prepared obligations");
        require(staged_reader.recover() == OutboxRecovery::IntegrityFailure &&
                !staged_reader.host_overlap_projection().complete_selected_scan,
                "host projection excludes an unpublished body");
        std::cout << "PASS: bounded overlap candidate, exact independent obligations, source binding and closed admission\n";

        // Negative cases use only the existing in-memory synthetic adapter.
        // No mutated field image or new recovery authority is involved.
        auto invalid_head = full;
        auto wrong_head = selected_head;
        require(!wrong_head.empty(), "fixture has selected head bytes");
        wrong_head.back() ^= 1;
        require(invalid_head.publish_completion_publication(wrong_head),
                "synthetic invalid head fixture");
        DurableEventOutbox invalid_head_reader(invalid_head, crypto, key);
        require(invalid_head_reader.recover() == OutboxRecovery::IntegrityFailure &&
                !invalid_head_reader.healthy() &&
                !invalid_head_reader.host_overlap_projection().complete_selected_scan,
                "invalid selected head exposes no projected obligations");
        auto invalid_receipt = full;
        invalid_receipt.corrupt_completion_receipt();
        DurableEventOutbox invalid_receipt_reader(invalid_receipt, crypto, key);
        require(invalid_receipt_reader.recover() == OutboxRecovery::IntegrityFailure &&
                !invalid_receipt_reader.healthy() &&
                !invalid_receipt_reader.host_overlap_projection().complete_selected_scan,
                "invalid receipt exposes no projected obligations");
        auto torn_tail = full;
        const std::uint8_t tail_byte = 0;
        require(torn_tail.append_completion(&tail_byte, 1), "synthetic unpublished torn tail");
        verify_rejection(torn_tail, full_bytes + 1U, false, full_bytes);

        // Existing in-memory fixture only: make the selected suffix disappear
        // between calls and require the previous projection to be invalidated.
        auto stale_projection = full;
        DurableEventOutbox stale_reader(stale_projection, crypto, key);
        require(stale_reader.recover() == OutboxRecovery::IntegrityFailure &&
                stale_reader.host_overlap_projection().complete_selected_scan,
                "fixture establishes a prior complete overlap projection");
        require(stale_projection.truncate_completion(static_cast<std::uint32_t>(overlap_end)),
                "synthetic fixture removes the published suffix only");
        require(stale_reader.recover() == OutboxRecovery::IntegrityFailure &&
                !stale_reader.host_overlap_projection().complete_selected_scan &&
                stale_reader.host_overlap_projection().retained_completed.empty(),
                "a failed re-scan never reuses stale projected obligations");
#endif
        std::cout << "PASS: published overlap with later receipt and missing suffix remain preserved\n";
    }
    std::cout << "PASS: duplicate completion stream and snapshot overlap rejected\n";
}

#ifndef GS148_OLD_READER
void pending_traversal_serializes_admission_characterization_test() {
    using namespace gs::hub::storage;
    using Clock = std::chrono::steady_clock;
    for (std::size_t count : {0U, 1U, 8U, 24U}) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        MemorySegments flash(4U * 1024U * 1024U);
        DurableEventOutbox outbox(flash, crypto, storage_key());
        require(outbox.recover() == OutboxRecovery::Empty, "traversal fixture empty");
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.authorize_node("room1", 42, true);
        for (std::size_t i = 1; i <= count; ++i) admit(runtime, i);
        std::promise<void> entered, resume, admission_started;
        auto resumed = resume.get_future();
        struct Gate {
            std::promise<void>& entered;
            std::future<void>& resumed;
            std::size_t visited{0};
        } gate{entered, resumed};
        const auto visitor = [](void* opaque, const gs::DomainEvent&) {
            auto& g = *static_cast<Gate*>(opaque);
            if (g.visited++ == 0) {
                g.entered.set_value();
                g.resumed.wait();
            }
            return true;
        };
        if (count == 0) {
            require(runtime.journal().for_each_pending(visitor, &gate) && gate.visited == 0,
                    "empty pending traversal returns immediately");
            admit(runtime, 1);
            continue;
        }
        auto reader = std::async(std::launch::async, [&] {
            return runtime.journal().for_each_pending(visitor, &gate);
        });
        if (entered.get_future().wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
            resume.set_value();
            require(false, "pending traversal reaches callback");
        }
        auto writer = std::async(std::launch::async, [&] {
            const auto start = Clock::now();
            admission_started.set_value();
            admit(runtime, count + 1);
            return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
        });
        admission_started.get_future().wait();
        const bool waited = writer.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout;
        resume.set_value();
        const auto wait_ms = writer.get();
        require(reader.get() && waited && gate.visited == count &&
                outbox.record_count() == count + 1,
                "admission waits behind pending traversal, then commits exactly once");
        std::cout << "GS117 OUTBOX TRAVERSAL CONTENTION HOST PASS pending=" << count
                  << " injected_pause_ms=100 admission_elapsed_ms=" << wait_ms << '\n';
    }
}
#endif

void completion_reclamation_serializes_cloud_writer_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    MemorySegments flash(4U * 1024U * 1024U);
    DurableEventOutbox outbox(flash, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "concurrent completion fixture empty");
    OutboxJournalBackend backend(outbox);
    gs::hub::HubRuntime runtime(32, backend);
    runtime.authorize_node("room1", 42, true);
    admit(runtime, 1);
    admit(runtime, 2);
    require(outbox.mark_backend_completed(event(1).key.str()), "publish first completion");

    std::promise<void> snapshot_entered, resume_snapshot, writer_entered;
    auto resume = resume_snapshot.get_future();
    struct Gate {
        std::promise<void>& entered;
        std::future<void>& resume;
    } gate{snapshot_entered, resume};
    RetirementAuthorization authority;
    authority.checkpoint_boundary = 2;
    authority.authenticated_report_generation = 1;
    authority.authenticated_report_digest.fill(0x61);
    authority.context = &gate;
    authority.node_retired = [](void* opaque, std::uint64_t, const std::string&, const Bytes&) {
        auto& gate = *static_cast<Gate*>(opaque);
        gate.entered.set_value();
        gate.resume.wait();
        return true;
    };
    auto reclaim = std::async(std::launch::async, [&] {
        return outbox.reclaim_completion_metadata(authority);
    });
    if (snapshot_entered.get_future().wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
        resume_snapshot.set_value();
        require(false, "snapshot reaches retirement proof");
    }
    auto writer = std::async(std::launch::async, [&] {
        writer_entered.set_value();
        return outbox.mark_backend_completed(event(2).key.str());
    });
    writer_entered.get_future().wait();
    const bool writer_waited = writer.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout;
    resume_snapshot.set_value();
    require(reclaim.get() == ReclaimResult::Reclaimed && writer.get() && writer_waited,
            "CloudSync publication waits until the owner finishes snapshot replacement");
    DurableEventOutbox reopened(flash, crypto, key);
    require(reopened.recover() == OutboxRecovery::Ready &&
            reopened.record_count() == 2 && reopened.backend_completed_count() == 2,
            "reboot preserves snapshot completion and the later receipt exactly once");
    std::cout << "PASS: concurrent completion waits for snapshot replacement and replays exactly once\n";
}

void completion_serializes_event_insertion_test() {
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    const std::string domain = "GharSajag/HubOutbox/EventIdentity/v1";
    const Bytes context(domain.begin(), domain.end());
    Key32 identity_key{};
    require(crypto.hkdf_sha256(key, Bytes{'G', 'S', 'O', 'X', 1}, context, identity_key),
            "derive fixture index key");
    const auto digest_for = [&](std::uint64_t sequence) {
        const auto identity = event(sequence).key.str();
        Bytes input = context;
        input.insert(input.end(), identity.begin(), identity.end());
        Key32 digest{};
        require(crypto.hmac_sha256(identity_key, input, digest), "compute fixture index order");
        return digest;
    };
    const bool first_sorts_before_second = digest_for(1) < digest_for(2);
    const auto existing = first_sorts_before_second ? 2U : 1U;
    const auto incoming = first_sorts_before_second ? 1U : 2U;

    MemorySegments flash(4U * 1024U * 1024U);
    DurableEventOutbox outbox(flash, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "index insertion fixture empty");
    OutboxJournalBackend backend(outbox);
    const auto append = [&](std::uint64_t sequence) {
        return backend.commit(event(sequence)) == gs::hub::CommitResult::Stored;
    };
    require(append(existing), "publish event before competing index insertion");

    std::promise<void> receipt_published, resume_completion, owner_entered;
    auto resume = resume_completion.get_future();
    flash.after_completion_publication = [&] {
        receipt_published.set_value();
        resume.wait();
    };
    const auto completed_key = event(existing).key.str();
    auto completion = std::async(std::launch::async, [&] {
        return outbox.mark_backend_completed(completed_key);
    });
    if (receipt_published.get_future().wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
        resume_completion.set_value();
        require(false, "reach durable receipt publication");
    }
    auto writer = std::async(std::launch::async, [&] {
        owner_entered.set_value();
        return append(incoming);
    });
    owner_entered.get_future().wait();
    const bool owner_waited = writer.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout;
    resume_completion.set_value();
    require(completion.get() && writer.get(), "both outbox writers finish");
    flash.after_completion_publication = {};
    const auto bytes_before_retry = outbox.completion_bytes();
    require(outbox.mark_backend_completed(completed_key), "retry exact completion");
    require(outbox.completion_bytes() == bytes_before_retry,
            "retry after a competing insertion does not append a second receipt");
    DurableEventOutbox reopened(flash, crypto, key);
    require(reopened.recover() == OutboxRecovery::Ready &&
            reopened.record_count() == 2 && reopened.backend_completed_count() == 1,
            "event insertion and receipt retry preserve one exact completion after reboot");
    bool existing_completed = false, incoming_completed = true;
    require(reopened.backend_completed(completed_key, existing_completed) && existing_completed &&
            reopened.backend_completed(event(incoming).key.str(), incoming_completed) && !incoming_completed,
            "only the original event is completed after reopening");
    const auto receipt_bytes = reopened.completion_bytes();
    const auto receipt_nonces = flash.all_completion_nonces.size();
    require(reopened.mark_backend_completed(completed_key) &&
            reopened.completion_bytes() == receipt_bytes &&
            flash.all_completion_nonces.size() == receipt_nonces,
            "repeating completion after reboot does not append a receipt");
    require(owner_waited, "event insertion waits for exact completion to finish");
    std::cout << "PASS: event insertion cannot shift the completion writer's index entry\n";
}

void incremental_completion_cut_tests() {
    using namespace gs::hub::storage;
    for (unsigned cut = 0; cut < 6; ++cut) {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = storage_key();
        MemorySegments segments(4U * 1024U * 1024U);
        StateFiles files;
        DurableEventOutbox outbox(segments, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty, "incremental crash fixture empty");
        RuntimeStateStore state(files, crypto, key);
        OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        require(runtime.restore_from_journal(), "incremental crash fixture checkpoint");
        runtime.authorize_node("room1", 42, true);
        for (std::uint64_t sequence = 1; sequence <= 3; ++sequence) {
            require(runtime.radio_callback(event(sequence)) && runtime.run_state_once(100)->ack == gs::AckClass::Durable,
                    "mixed crash events durably admitted");
        }
        gs::hub::CloudSync cloud(runtime.journal()); cloud.set_connected(true, 0);
        auto wrong = event(2).key; wrong.session_id = 41;
        require(cloud.handle_backend_reply(event(2).key,
                    {gs::hub::BackendReplyStatus::Committed, wrong, true, false}, 0) !=
                    gs::hub::BackendReceiptResult::Completed,
                "wrong owner generation receipt cannot set snapshot bit");
        wrong = event(2).key; wrong.sequence = 3;
        require(cloud.handle_backend_reply(event(2).key,
                    {gs::hub::BackendReplyStatus::Committed, wrong, true, false}, 0) !=
                    gs::hub::BackendReceiptResult::Completed, "wrong-key receipt rejected");
        complete_outbox_cycle(runtime, 2, 2);
        NodeRetirementProof proof{3, true};
        RetirementAuthorization authorization;
        authorization.checkpoint_boundary = 3;
        authorization.authenticated_report_generation = 1;
        authorization.authenticated_report_digest.fill(0x61);
        authorization.node_retired = node_report_covers_event; authorization.context = &proof;
        const auto body_bytes = outbox.committed_frame_bytes();
        if (cut == 0) segments.fail_lifecycle_publication_once = true;
        if (cut == 1) segments.fail_lifecycle_publication_after_write_once = true;
        if (cut == 2) segments.fail_next_completion_publication();
        if (cut == 3) segments.fail_truncate_after_write_once = true;
        if (cut == 4) segments.fail_lifecycle_at = 2;
        if (cut == 5) { segments.fail_lifecycle_at = 2; segments.fail_lifecycle_at_after_write = true; }
        require(outbox.reclaim_completion_metadata(authorization) == ReclaimResult::RestartRequired &&
                !outbox.healthy(), "ambiguous completion compaction requires recovery");
        DurableEventOutbox recovered(segments, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready && recovered.backend_completed_count() == 1 &&
                recovered.committed_frame_bytes() == body_bytes && recovered.retired_through() == 0,
                "each completion publication cut preserves completed effect and pending bodies");
        bool completed = false;
        require(recovered.backend_completed(event(2).key.str(), completed) && completed &&
                recovered.backend_completed(event(1).key.str(), completed) && !completed &&
                recovered.backend_completed(event(3).key.str(), completed) && !completed,
                "cut recovery restores exact mixed completion identities");
        require(recovered.mark_backend_completed(event(2).key.str()) && recovered.backend_completed_count() == 1,
                "duplicate completion after crash is idempotent");
        require(recovered.mark_backend_completed(event(3).key.str()) && recovered.backend_completed_count() == 2,
                "recovered capacity accepts new completion receipt");
        if (cut == 0) require(recovered.reclaim_completion_metadata(authorization) == ReclaimResult::Reclaimed,
                              "prepublication failure can retry safely");
        if (cut != 0) require(recovered.reclaim_completion_metadata(authorization) == ReclaimResult::Reclaimed,
                              "repeated compaction joins snapshot with new receipt");
        Bytes root; bool found = false;
        require(segments.read_lifecycle_root(root, found) && found, "snapshot present");
        if (cut == 0) {
            auto reused_segments = segments;
            OutboxLimits host_limits; host_limits.body_retirement_enabled = true;
            DurableEventOutbox reused(reused_segments, crypto, key, host_limits);
            require(reused.recover() == OutboxRecovery::Ready &&
                    reused.mark_backend_completed(event(1).key.str()) &&
                    ([&]() { auto body_authorization = authorization;
                        body_authorization.post_sync_retention_satisfied = true;
                        return reused.reclaim_completed_history(body_authorization); })() == ReclaimResult::Reclaimed,
                    "host-only body retirement supersedes completion snapshot safely");
            OutboxJournalBackend reuse_backend(reused);
            gs::hub::HubJournal reuse_journal(0);
            require(reuse_journal.attach_backend(reuse_backend) &&
                    reuse_journal.commit(event(4)) == gs::hub::CommitResult::Stored &&
                    reused.mark_backend_completed(event(4).key.str()),
                    "segment reuse preserves monotonic event ordinals after snapshot retirement");
            proof.highwater = 4;
            auto next_authorization = authorization;
            next_authorization.post_sync_retention_satisfied = true;
            next_authorization.checkpoint_boundary = 4;
            next_authorization.authenticated_report_generation = 2;
            next_authorization.authenticated_report_digest.fill(0x62);
            require(reused.reclaim_completion_metadata(next_authorization) == ReclaimResult::Reclaimed,
                    "receipt snapshot can restart after segment reuse with a nonzero retired prefix");
            DurableEventOutbox reuse_reboot(reused_segments, crypto, key, host_limits);
            require(reuse_reboot.recover() == OutboxRecovery::Ready && reuse_reboot.retired_through() == 3 &&
                    reuse_reboot.record_count() == 4 && reuse_reboot.backend_completed_count() == 1,
                    "nonzero-prefix snapshot and reused segment recover exact completion");
        }
        auto missing_root = segments;
        missing_root.forget_lifecycle_root();
        DurableEventOutbox no_root(missing_root, crypto, key);
        require(no_root.recover() == OutboxRecovery::IntegrityFailure,
                "missing completion snapshot cannot turn completed effects into pending retries");
        auto missing_head = segments;
        missing_head.forget_completion_head();
        DurableEventOutbox no_head(missing_head, crypto, key);
        require(no_head.recover() == OutboxRecovery::IntegrityFailure,
                "missing generation-bound head fails closed beside a snapshot");
        require(recovered.mark_backend_completed(event(1).key.str()), "new receipt after snapshot");
        auto missing_root_with_receipt = segments;
        missing_root_with_receipt.forget_lifecycle_root();
        DurableEventOutbox missing_with_tail(missing_root_with_receipt, crypto, key);
        require(missing_with_tail.recover() == OutboxRecovery::IntegrityFailure,
                "appended heads also require their exact snapshot generation");
        segments.corrupt_completion_receipt();
        require(recovered.reclaim_completion_metadata(authorization) == ReclaimResult::IntegrityFailure,
                "compaction revalidates durable receipts; corrupt evidence cannot be hidden by RAM bits");
        root.back() ^= 1;
        require(segments.publish_lifecycle_root(root), "inject corrupted root");
        DurableEventOutbox corrupt(segments, crypto, key);
        require(corrupt.recover() == OutboxRecovery::IntegrityFailure,
                "corrupt completion snapshot cannot fall back to empty log");
    }
    std::cout << "incremental_crash_cuts=6 wrong_key_and_owner=PASS missing_proof=PASS\n";
}

}
#ifdef GS_CHECKPOINT_EMBEDDED
int checkpoint_fixture_main(int argc, char** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc == 2 && std::string(argv[1]) == "--sensor-coverage") {
            sensor_coverage_checkpoint_test();
            std::cout << "GS-D035-COVERAGE-CHECKPOINT PASS\n";
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--identity-generation") {
            identity_generation_compaction_test();
            runtime_identity_compaction_and_replay_test();
            identity_generation_filesystem_test();
            identity_generation_multiwindow_test();
            cloudsync_generation_provenance_test();
            std::cout << "PASS: durable identity generation compaction and replay protection\n";
            return 0;
        }
#ifndef GS148_OLD_READER
        if (argc == 2 && std::string(argv[1]) == "--identity-concurrency") {
            concurrent_identity_publication_test();
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--cloud-worker") {
            cloudsync_worker_authority_test();
            cloudsync_recovery_retry_deadline_test();
            cloudsync_worker_batch_head_of_line_characterization_test();
            return 0;
        }
#endif
        if (argc == 2 && std::string(argv[1]) == "--completion-overlap") {
            completion_overlap_recovery_test();
            completion_reclamation_serializes_cloud_writer_test();
            return 0;
        }
#ifndef GS148_OLD_READER
        if (argc == 2 && std::string(argv[1]) == "--pending-traversal-contention") {
            pending_traversal_serializes_admission_characterization_test();
            return 0;
        }
#endif
        if (argc == 2 && std::string(argv[1]) == "--completion-index-insertion") {
            completion_serializes_event_insertion_test();
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--incremental-completion") {
            completion_overlap_recovery_test();
            completion_reclamation_serializes_cloud_writer_test();
            completion_serializes_event_insertion_test();
#ifndef GS148_OLD_READER
            backend_completion_lifecycle_tests();
#endif
            incremental_completion_reuse_test(); incremental_completion_cut_tests();
            std::cout << "PASS: incremental completion reclamation, mixed replay and crash recovery\n";
            return 0;
        }
checkpoint_tests();interruption_tests();published_checkpoint_interruption();timer_and_scale_tests();
#ifndef GS148_OLD_READER
        rule_decision_intent_crash_replay_test();
        rule_intent_field_codec_test();
        rule_signal_batch_bound_test();
#ifndef GS148_POLICY_V7_UNSUPPORTED
        daily_policy_checkpoint_test();
        source_intent_identity_ordinal_lifetime_test();
#endif
#ifndef GS_CHECKPOINT_EMBEDDED
        selected_intent_stream_checkpoint_test();
#endif
        configured_activity_checkpoint_extension_test();
        configurable_morning_checkpoint_test();
        backend_completion_lifecycle_tests();
#endif
        sparse_checkpoint_replay_tests();
        segmented_lifecycle_reuse_tests();
        identity_compaction_planning_test();
        identity_generation_compaction_test();
        cloudsync_generation_provenance_test();
        concurrent_identity_publication_test();
#ifndef GS148_OLD_READER
        cloudsync_worker_authority_test();
        cloudsync_recovery_retry_deadline_test();
        cloudsync_worker_batch_head_of_line_characterization_test();
#endif
        runtime_identity_compaction_and_replay_test();
        identity_generation_filesystem_test();
        replay_fence_and_eligibility_tests();
        replay_fence_publication_cut_tests();
        replay_fence_diagnostic_tests();
        fresh_owner_report_reconcile_test();
        lifecycle_publication_cut_tests();
        high_volume_lifecycle_test();
        std::cout<<"PASS: runtime checkpoint, replay, exact identity, crash boundaries\n";return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
