// Same saved v1 bytes, actual historical and corrected production readers.
// GS148_OLD_READER selects startup wiring and test coverage appropriate to the old interface;
// old production translation units/codecs come from the pinned Git baseline.
#define GS_CHECKPOINT_EMBEDDED
#include "hub_runtime_checkpoint_validation.cpp"
#include "hub_first_event_recovery_cases.inc"
#ifndef GS148_EXPECTED_GSI_CHECKPOINT_TYPE
#define GS148_EXPECTED_GSI_CHECKPOINT_TYPE 6
#endif
#ifndef GS148_EXPECTED_IDENTITY_ROOT_VERSION
#define GS148_EXPECTED_IDENTITY_ROOT_VERSION 4
#endif
#ifndef GS148_OLD_READER
#include "firmware/hub/storage/native_recovery_policy.hpp"
#include "firmware/hub/storage/legacy_transition.hpp"
#endif
#include "firmware/node/storage/node_recovery_persistence.hpp"
#include "firmware/node/runtime/node_runtime.hpp"
#include <sstream>
namespace {
bool v5_state(const std::string& name) { return name.rfind("fd06-v5-", 0) == 0; }
bool later_receipt_state(const std::string& name) {
    return name != "fd06-repaired" && name != "fd06-v5-empty";
}
void blob_out(std::ostream& file,const Bytes& bytes) {
    const std::uint32_t size=bytes.size();file.write(reinterpret_cast<const char*>(&size),sizeof(size));
    file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
}
Bytes blob_in(std::ifstream& file) {
    std::uint32_t size=0;file.read(reinterpret_cast<char*>(&size),sizeof(size));
    require(file.good() && size<=4U*1024U*1024U,"bounded host snapshot read");
    Bytes bytes(size);file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
    require(file.good(),"complete host snapshot read");return bytes;
}
void snapshot_bytes(FirstFixture& f,std::ostream& file,bool absent_head) {
    blob_out(file,Bytes(f.binding.hub_public_key.begin(),f.binding.hub_public_key.end()));
    blob_out(file,Bytes(f.binding.device_public_key.begin(),f.binding.device_public_key.end()));
    blob_out(file,f.registry_blob.bytes);
    for (const auto* prefix:{"cp","sel","ret"}) for (unsigned n=0;n<(std::string(prefix)=="ret"?3U:2U);++n) {
        Bytes bytes;bool found=false;require(f.inventory.blobs.read(std::string(prefix)+std::to_string(n),bytes,found),"NVS snapshot");
        file.put(found?1:0);blob_out(file,bytes);
    }
    const std::uint32_t count=f.files.state.files.size();file.write(reinterpret_cast<const char*>(&count),sizeof(count));
    for (const auto& state:f.files.state.files) {
        blob_out(file,Bytes(state.first.begin(),state.first.end()));blob_out(file,state.second);
    }
    for (std::uint16_t n=0;n<32;++n) {
        bool found=false;std::uint32_t size=0;require(f.files.segment_size(n,found,size),"segment snapshot size");
        Bytes bytes(size);std::size_t actual=0;
        require(f.files.read(n,0,bytes.data(),bytes.size(),actual) && actual==size,"segment snapshot bytes");
        file.put(found?1:0);blob_out(file,bytes);
    }
    for (unsigned n=0;n<4;++n) {
        Bytes bytes;bool found=false;
        if (n==0) {require(f.files.read_publication(bytes,found),"head snapshot");if(absent_head){found=false;bytes.clear();}}
        if (n==1) require(f.files.read_lifecycle_root(bytes,found),"lifecycle snapshot");
        if (n==2) {std::uint32_t size=0;require(f.files.completion_size(found,size),"completion size");bytes.resize(size);std::size_t actual=0;
            require(f.files.read_completion(0,bytes.data(),bytes.size(),actual) && actual==size,"completion snapshot");}
        if (n==3) require(f.files.read_completion_publication(bytes,found),"completion head snapshot");
        file.put(found?1:0);blob_out(file,bytes);
    }
    require(file.good(),"complete snapshot serialization");
}
[[maybe_unused]] void snapshot(FirstFixture& f,const std::string& path,bool absent_head) {
    std::ofstream file(path,std::ios::binary);require(file.good(),"host snapshot output");
    snapshot_bytes(f,file,absent_head);
}
std::string persisted_bytes(FirstFixture& f) {
    std::ostringstream output(std::ios::binary);
    snapshot_bytes(f,output,false);
    return output.str();
}
#ifndef GS148_OLD_READER
template<class Recover>
bool transition_recover(FirstFixture& f, Recover recover) {
    using namespace gs::hub::storage;
    constexpr char qualified[]="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    const auto before=persisted_bytes(f);
    TransitionImage running{TransitionImageState::Confirmed,true,{}};
    running.digest.fill(0xbb);
    TransitionImage peer{TransitionImageState::Confirmed,true,{}};
    unsigned calls=0;
    bool ready=false;
    const auto startup=[&] { ++calls; ready=recover(); };
    const auto held=[&] {
        require(start_after_legacy_transition(qualified,running,peer,startup)==
                LegacyTransitionBoot::RecoveryOnly && calls==0 &&
                persisted_bytes(f)==before,"held transition preserves every persisted fixture byte");
    };
    held();
    peer.state=TransitionImageState::Failed;
    held();
    peer.digest=running.digest;
    peer.verified=false;
    held();
    held();
    peer.verified=true;
    peer.state=TransitionImageState::Confirmed;
    require(start_after_legacy_transition(qualified,running,peer,startup)==
            LegacyTransitionBoot::CompatiblePair && calls==1,"verified paired reader runs startup");
    std::cout<<"F09 transition held_boots=4 byte_preservation=PASS startup=1\n";
    return ready;
}
#endif
void load_snapshot(FirstFixture& f,const std::string& path) {
    std::ifstream file(path,std::ios::binary);require(file.good(),"host snapshot input");
    const auto hub=blob_in(file),node=blob_in(file);
    require(hub.size()==65 && node.size()==65,"snapshot public identities");
    std::copy(hub.begin(),hub.end(),f.binding.hub_public_key.begin());
    std::copy(node.begin(),node.end(),f.binding.device_public_key.begin());
    f.registry_blob.bytes=blob_in(file);
    f.registry_repository=std::make_unique<gs::hub::HubRegistryRepository>(f.crypto,f.registry_blob,f.key,
        "home","hub",f.binding.hub_public_key,10,16);
    for (const auto* prefix:{"cp","sel","ret"}) for(unsigned n=0;n<(std::string(prefix)=="ret"?3U:2U);++n) {
        const bool found=file.get()==1;const auto bytes=blob_in(file);const auto name=std::string(prefix)+std::to_string(n);
        if(found) require(f.inventory.blobs.replace(name,bytes),"restore NVS v1 bytes");
        else {Bytes old;bool exists=false;require(f.inventory.blobs.read(name,old,exists),"existing fixture NVS");
            if(exists) require(f.inventory.blobs.erase_if_equals(name,old),"remove constructor-only fixture record");}
    }
    f.files.state.files.clear();std::uint32_t count=0;file.read(reinterpret_cast<char*>(&count),sizeof(count));
    require(count<64,"bounded state fixture inventory");
    for(unsigned n=0;n<count;++n) {const auto name=blob_in(file),bytes=blob_in(file);f.files.state.files[std::string(name.begin(),name.end())]=bytes;}
    for(std::uint16_t n=0;n<32;++n) {const bool found=file.get()==1;const auto bytes=blob_in(file);
        if(found) require(f.files.segments.append(n,bytes.data(),bytes.size()),"restore encrypted body bytes");}
    for(unsigned n=0;n<4;++n) {const bool found=file.get()==1;const auto bytes=blob_in(file);if(!found)continue;
        if(n==0) require(f.files.segments.publish_publication(bytes),"restore selected head");
        if(n==1) require(f.files.segments.publish_lifecycle_root(bytes),"restore lifecycle");
        if(n==2) require(f.files.segments.append_completion(bytes.data(),bytes.size()),"restore completion");
        if(n==3) require(f.files.segments.publish_completion_publication(bytes),"restore completion head");}
    require(file.peek()==std::char_traits<char>::eof(),"no unparsed host snapshot tail");
}
#ifndef GS148_OLD_READER
void export_projection(const std::string& node_path,const std::string& cloud_path) {
    FirstFixture f;require(f.boot(),"Node/Hub first-event fixture");
    gs::node::NodeRuntime node("room1",42);
    FirstRegistryBlob retained;
    gs::node::NodeRecoveryRepository repository(f.crypto,retained,f.key,"home","hub","room1");
    const auto key=node.record(gs::EventKind::Motion,"bedroom",1000,1800000001,0,2970,false,gs::SensorType::Pir,-47);
    require(key.has_value() && repository.save(node.recovery_snapshot()),"C3 retained durable event before radio exposure");
    const auto message=node.next_message(1000);require(message.has_value(),"C3 actual first wire payload");
    f.files.target="publication";f.files.phase="before-write";
    const auto refused=f.send(*message);
    require(refused && refused->ack==gs::AckClass::Rejected && node.pending()==1,"no first-event Durable ACK");
    require(f.boot() && f.boot(),"two S3 boots preserve original C3 event");
    gs::hub::CloudSync pending_cloud(f.runtime->journal(),*f.runtime);
    pending_cloud.set_connected(true,1);require(pending_cloud.next_batch(1).empty(),"no pending cloud delivery");
    const auto saved=repository.load();require(saved.state.has_value(),"encrypted C3 recovery snapshot");
    gs::node::NodeRuntime rebooted("room1",43);
    require(rebooted.restore_recovery(*saved.state,2000),"C3 reboot keeps original EventKey/payload");
    const auto retry=rebooted.next_message(2000);
    require(retry && retry->session_id==message->session_id && retry->sequence_number==message->sequence_number &&
        retry->occurred_at==message->occurred_at,"exact retained wire identity after C3 reboot");
    const auto durable=f.send(*retry,999);
    require(durable && durable->ack==gs::AckClass::Durable && durable->state_changed && rebooted.pending()==1,
        "corrected S3 publication/checkpoint precede deliberately lost first ACK");
    require(f.boot(),"S3 reboot after lost ACK");
    const auto duplicate=f.send(*retry);
    require(duplicate && duplicate->ack==gs::AckClass::Durable && !duplicate->state_changed,
        "actual Node retry after lost ACK has no duplicate reducer effect");
    const auto retire=[&](const gs::NodeMessage& value) {
        gs::NodeAckMessage ack;ack.node_id=value.node_id;ack.session_id=value.session_id;
        ack.sequence_number=value.sequence_number;ack.ack_type=gs::AckClass::Durable;
        const auto encoded=gs::transport::encode_node_ack(ack);
        gs::security::SecureFrame secured;gs::transport::EncodedFrame opened;
        require(encoded && f.rx->seal(gs::security::RuntimeDirection::Downlink,encoded.frame,secured) &&
            f.tx->open(gs::security::RuntimeDirection::Downlink,secured,opened),"authenticated Durable ACK downlink");
        const auto decoded=gs::transport::decode_node_ack(opened.bytes.data(),opened.size);
        require(decoded && rebooted.acknowledge({decoded.value->node_id,decoded.value->session_id,
            decoded.value->sequence_number},decoded.value->ack_type) &&
            repository.save(rebooted.recovery_snapshot()),"C3 retirement only after authenticated application ACK");
    };
    retire(*retry);require(rebooted.pending()==0,"retired C3 original pending set empty");
    const auto next=rebooted.record(gs::EventKind::Motion,"bedroom",3000,1800000002,0,2970,false,gs::SensorType::Pir,-47);
    require(next.has_value() && repository.save(rebooted.recovery_snapshot()),"fresh second C3 event durably retained");
    const auto second=rebooted.next_message(3000);require(second.has_value(),"second C3 message");
    const auto admitted=f.send(*second);require(admitted && admitted->ack==gs::AckClass::Durable,"second ordinary S3 event");
    retire(*second);
    gs::hub::CloudSync cloud(f.runtime->journal(),*f.runtime);cloud.set_connected(true,3000);
    const auto batch=cloud.next_batch(3000);require(batch.size()==2,"only two committed original caregiver events");
    std::ofstream requests(cloud_path);
    requests<<'[';
    for(std::size_t i=0;i<batch.size();++i) {
        const auto request=cloud.request_for("home",batch[i]);require(request.has_value(),"production CloudSync owner serializer");
        if(i) requests<<',';
        requests<<request->json_body();
    }
    requests<<"]\n";require(requests.good(),"CloudSync exports complete committed requests");
    std::ofstream evidence(node_path);
    evidence<<"{\"original_event_key\":\""<<key->str()<<"\",\"original_occurred_at\":1800000001,"
        <<"\"pending_before_retry\":true,\"retired_after_authenticated_ack\":true,\"committed_events\":2}\n";
    require(evidence.good(),"Node/Hub recovery projection evidence");
    std::cout<<"GS148-ARCH-007/009/051 PASS production_c3_s3_recovery=1 lost_ack=1 committed_events=2\n";
}
// The selected report is independently persisted by the actual repository.
// The receipt overlap is deliberately constructed only in the host adapter.
// No fixture bypasses the maintained native startup owner checks.
void seed_overlap(FirstFixture& f, bool multiple, unsigned rejection) {
    using namespace gs::hub::durable;
    require(f.boot(),"FD06 native fixture boot");
    for (std::uint64_t n=1;n<=4;++n) {
        const auto admitted=f.send(make_message(n));
        require(admitted && admitted->ack==gs::AckClass::Durable,"FD06 authenticated admission");
    }
    gs::hub::storage::IdentityOwnerEvidence owner;
    require(FirstFixture::resolve(&f,first_event(1),owner),"FD06 authenticated registry owner");
    RecoveryState selected;
    require(f.owner->durable_store()->recover(selected),"FD06 selected NVS state");
    RetirementSnapshot report;
    report.storage_epoch=1;
    report.generation=selected.checkpoint.report_snapshot ? selected.checkpoint.report_snapshot->generation+1 : 1;
    report.occupancy_mask=static_cast<std::uint16_t>(1U<<owner.enrollment_slot);
    auto& node=report.nodes[owner.enrollment_slot];
    node.binding_digest=owner.binding_digest;
    node.enrollment_generation=owner.enrollment_generation;
    node.current_origin_session=42;
    node.report_generation=report.generation;
    node.report_hmac.fill(8);
    node.durable_admission_highwater=4;
    // Node pending E1 is deliberately incompatible with completion substitution.
    if (rejection==1) {node.pending_count=1;node.pending[0]={42,1};}
    if (rejection==2) ++node.enrollment_generation;
    RetirementSnapshotReference reference;
    require(f.owner->retirement_repository()->prepare_bank(report,selected.recovery_report_bank_mask,reference),
            "FD06 independent selected report bank");
    auto cp=selected.checkpoint;
    ++cp.generation;cp.report_snapshot=reference;
    require(f.owner->durable_store()->checkpoint(cp) &&
            f.outbox->publish_replay_fence(1,reference,4),"FD06 checkpoint and outbox witness");
    // Build valid encrypted receipt frames at their original receipt ordinals,
    // then combine them into the selected overlapping history. All event keys
    // come from the actual admitted native fixture; no fabricated MAC or key.
    const auto seed=f.files.segments;
    const auto frame=[&](const std::vector<unsigned>& order, Bytes& head) {
        auto image=seed;
        DurableEventOutbox writer(image,f.crypto,f.key);
        require(writer.recover()==OutboxRecovery::Ready,"FD06 receipt control reader");
        std::uint32_t offset=0;
        for (const auto n:order) {
            offset=static_cast<std::uint32_t>(writer.completion_bytes());
            require(writer.mark_backend_completed(first_event(n).key.str()),"FD06 valid control receipt");
        }
        Bytes tail(static_cast<std::size_t>(writer.completion_bytes())-offset);
        std::size_t got=0;bool found=false;
        require(image.read_completion(offset,tail.data(),tail.size(),got) && got==tail.size() &&
                image.read_completion_publication(head,found) && found,"FD06 selected receipt frame");
        return tail;
    };
    Bytes head, stream;
    const auto append=[&](const std::vector<unsigned>& order) {
        const auto tail=frame(order,head);stream.insert(stream.end(),tail.begin(),tail.end());
    };
    append({1});append({2,1});
    if (multiple) {append({2,3,1});append({1,2,4,3});}
    else append({2,1,3});
    require(f.files.segments.append_completion(stream.data(),stream.size()) &&
            f.files.segments.publish_completion_publication(head),"FD06 selected overlap fixture");
    if (rejection==3) {
        // Corrupt the final selected receipt, not an unselected tail.
        require(f.files.segments.truncate_completion(static_cast<std::uint32_t>(stream.size()-1)),
                "FD06 missing selected suffix");
    }
    if (rejection==4) f.files.state.files["identity.log"].push_back(0x55);
    if (rejection==5) {
        std::uint64_t total=0,used=0;
        require(f.files.filesystem_usage(total,used) && total>used+1024U,
                "FD06 fixture workspace accounting");
        f.files.segments.additional_usage=total-used-1024U;
    }
}
void verify_overlap_sets(FirstFixture& f, bool later) {
    require(f.outbox->record_count()==4 && f.state->identities()==4,"FD06 exact retained inventory");
    for (unsigned n=1;n<=4;++n) {
        bool done=false;
        require(f.outbox->backend_completed(first_event(n).key.str(),done) &&
                done==(n==1 || n==3 || (later && n==2)),"FD06 exact completion set");
    }
}
void native_lifecycle_policy_tests() {
    using namespace gs::hub::storage;
    NativeWriterGate gate;
    unsigned writes=0;
    const auto write=[&] { if(!gate.authorize_write())return false; ++writes;return true; };
    require(!write() && !gate.allows_write(),"DG supervisor cannot write closed gate");
    {
        NativeWriterGate::Lease first(gate), second(gate);
        require(static_cast<bool>(first) && !static_cast<bool>(second) && write() && gate.mutation_attempted(),
                "DG exclusive writer lease rejects simultaneous attempt");
    }
    require(!write() && writes==1,"DG lease unwind closes actual mutation gate seam");
    for(unsigned cycle=0;cycle<1000;++cycle) {
        NativeWriterGate::Lease lease(gate);
        require(static_cast<bool>(lease) && !gate.mutation_attempted(),"DG attempt scope reset");
    }
    require(!gate.allows_write(),"DG repeated lease lifetime stable");
    NativeRecoveryLifecycle life;
    RecoveryMarker a{},b{},c{},d{};a[0]=1;b[0]=2;c[0]=3;d[0]=4;
    require(!life.validated(false) && life.validated(true),"DG startup only actual validation opens");
    life.finish_failed(NativeFailure::Native,true,a,100);
    require(life.degraded() && !life.validated(true) && !life.schedule(true,a),"DG unchanged and timer cannot reopen");
    require(!life.observation_due(29999) && life.observation_due(30100) && !life.observation_due(30101),
            "DG bounded observation cadence");
    require(!life.schedule(false,b) && life.schedule(true,b) && !life.schedule(true,c) && !life.validated(false),
            "DG one in flight, invalid evidence and failed validation stay closed");
    life.finish_failed(NativeFailure::Fence,true,c,30200);
    require(!life.schedule(true,a) && !life.schedule(true,b) && !life.schedule(true,c),
            "DG stale and self-generated markers suppressed");
    require(life.schedule(true,d) && life.validated(true) && life.running() &&
            life.first_failure()==NativeFailure::Native && life.current_failure()==NativeFailure::None,
            "DG successful revalidation retains first fault");
    life.finish_failed(NativeFailure::Native,true,d,40000,true);
    require(!life.schedule(true,d,false) && life.schedule(true,d,true),"DG resolved explicit transient one attempt");
    life.finish_failed(NativeFailure::Native,true,d,40100,true);
    require(!life.schedule(true,d,true),"DG transient does not amplify unchanged marker retries");
    NativeRecoveryLifecycle unknown;
    unknown.finish_failed(NativeFailure::Native,false,{},0);
    require(!unknown.schedule(false,a) && !unknown.schedule(true,a) && unknown.schedule(true,b),
            "DG first available marker only establishes baseline");
    NativeRecoveryLifecycle limited;
    limited.finish_failed(NativeFailure::Native,true,a,0);
    for(unsigned i=2;i<=NativeRecoveryLifecycle::marker_capacity;++i) {
        auto token=a;token[0]=static_cast<std::uint8_t>(i);
        require(limited.schedule(true,token),"DG new marker within bounded history");
        limited.finish_failed(NativeFailure::Native,true,token,i);
    }
    auto overflow=a;overflow[0]=static_cast<std::uint8_t>(NativeRecoveryLifecycle::marker_capacity+1);
    require(!limited.schedule(true,overflow) && limited.saturated() && limited.degraded(),"DG history exhaustion fail closed");
    // Successfully resolved failures must not consume the entire boot's
    // recovery capacity. The history still bounds each unresolved episode.
    NativeRecoveryLifecycle recurrent;
    require(recurrent.validated(true),"DG recurrent initial validation");
    for(unsigned i=1;i<=2*NativeRecoveryLifecycle::marker_capacity;++i) {
        RecoveryMarker token{};token[0]=static_cast<std::uint8_t>(i);
        recurrent.finish_failed(NativeFailure::Native,true,token,i,true);
        require(!recurrent.schedule(true,token) && recurrent.schedule(true,token,true) &&
                !recurrent.validated(false) && recurrent.validated(true) && !recurrent.saturated(),
                "DG independent resolved episode preserves recovery progress");
    }
    recurrent.finish_failed(NativeFailure::Native,true,d,100,true);
    require(recurrent.schedule(true,d,true) && recurrent.validated(true),
            "DG same marker resolved after healthy operation");
    recurrent.finish_failed(NativeFailure::Native,true,d,101,true);
    require(recurrent.schedule(true,d,true),"DG successful validation restores transient budget");
    recurrent.finish_failed(NativeFailure::Native,true,d,102,true);
    require(!recurrent.schedule(true,d,true) && !recurrent.validated(true) && recurrent.degraded() &&
            recurrent.first_failure()==NativeFailure::Native,"DG unresolved transient remains bounded and closed");
    IndependentHealthSequence health;
    require(health.accept(4,1,100) && !health.accept(4,1,101) && !health.accept(3,5,102) &&
            !health.accept(4,2,99) && health.accept(4,2,103) && health.accept(5,1,104) &&
            life.degraded() && !gate.allows_write(),"DG independent liveness never grants admission/write");
    NativeRecoveryReadBudget budget;std::uint64_t now=0;unsigned calls=0,pauses=0;
    const auto clock=[&]{return now;};const auto pause=[&]{++pauses;now+=1000;errno=EIO;};
    const auto failed=[](int rc){return rc!=0;};
    budget.begin(now);
    const auto transient=[&]{++calls;errno=calls==1?EINTR:EAGAIN;return calls<3?-1:0;};
    require(budget.read_only(transient,failed,pause,clock)==0 && calls==3 && budget.retries()==2,"DG shared transient success");
    const auto unavailable=[&]{++calls;errno=EAGAIN;return -1;};
    require(budget.read_only(unavailable,failed,pause,clock)==-1 && calls==5 && budget.retries()==3 &&
            budget.terminal_transient(errno),"DG shared transient exhaustion");
    budget.begin(now);
    for(int error:{ENOENT,EIO,EINVAL,0}) {
        const auto before=calls;const auto hard=[&]{++calls;errno=error;return -1;};
        require(budget.read_only(hard,failed,pause,clock)==-1 && calls==before+1 && errno==error &&
                budget.retries()==0 && !budget.terminal_transient(errno),"DG hard failure no retry");
    }
    const auto ok=[] {return 0;};budget.begin(now);const auto before=pauses;
    for(unsigned i=0;i<NativeRecoveryReadBudget::operations_per_pause;++i)
        require(budget.read_only(ok,failed,pause,clock)==0,"DG reads complete");
    require(pauses==before+1 && budget.pauses()==1,"DG cooperative operation boundary");
    now+=NativeRecoveryReadBudget::pause_interval_us;
    require(budget.read_only(ok,failed,pause,clock)==0 && budget.pauses()==2,"DG cooperative elapsed boundary");
    require(budget.pause_elapsed_us()==2000 && budget.read_elapsed_us()==0,
            "DG measured pause time excludes stat/open operation time");
    const auto timed_read=[&]{now+=700;return 0;};
    require(budget.read_only(timed_read,failed,pause,clock)==0 &&
            budget.read_elapsed_us()==700 && budget.max_operation_us()==700 &&
            budget.pause_elapsed_us()==2000,"DG stat/open elapsed accounting");
    budget.end();const auto count=calls;const auto old_pauses=pauses;
    require(budget.read_only(unavailable,failed,pause,clock)==-1 && calls==count+1 && pauses==old_pauses,
            "DG normal steady state unchanged");
    std::cout<<"GS117 FD06 SUPERVISOR_POLICY PASS writer_lease=1 marker_history=1 transient_budget=1 independent_health_sequence=1 cooperative_pause=1\n";
}
void owner_overlap_tests() {
    native_lifecycle_policy_tests();
    for (unsigned kind=0;kind<=5;++kind) {
        FirstFixture f;seed_overlap(f,kind==0,kind);
        auto original=f.files.state.files;
        Bytes head,root,receipts;bool found=false;std::uint32_t size=0;std::size_t got=0;
        require(f.files.read_lifecycle_root(root,found) && found &&
                f.files.read_completion_publication(head,found) && found &&
                f.files.completion_size(found,size) && found,"FD06 capture selected source");
        receipts.resize(size);
        require(f.files.read_completion(0,receipts.data(),size,got) && got==size,"FD06 capture receipts");
        const bool ready=f.boot(false,true);
        require(ready==(kind==0),"FD06 actual startup owner classification");
        if (kind==0) {
            require(f.runtime->durable_admission_open(),"FD06 full replay before admission");
            verify_overlap_sets(f,false);
            require(f.boot(false,true),"FD06 repeated repaired boot");
            verify_overlap_sets(f,false);
            require(f.outbox->mark_backend_completed(first_event(2).key.str()) && f.boot(false,true),
                    "FD06 subsequent completion across reboot");
            verify_overlap_sets(f,true);
            f.rejoin();
            const auto next=f.send(make_message(5));
            require(next && next->ack==gs::AckClass::Durable && f.outbox->record_count()==5,
                    "FD06 subsequent authenticated durable event");
        } else {
            require(!f.boot(false,true),"FD06 deterministic rejection remains closed on repeated boot");
            Bytes observed,after(size);bool exists=false;
            require((!f.runtime || !f.runtime->durable_admission_open()) &&
                    (!f.outbox || !f.outbox->healthy()) &&
                    f.files.state.files==original &&
                    f.files.read_lifecycle_root(observed,exists) && exists && observed==root &&
                    f.files.read_completion_publication(observed,exists) && exists && observed==head &&
                    f.files.read_completion(0,after.data(),size,got) && got==size && after==receipts,
                    "FD06 rejected boot preserves selected evidence and closes admission");
        }
    }
    std::cout<<"GS117 FD06 NATIVE_OWNER PASS multiple_overlap=1 rejection_cases=5 subsequent_durable=1\n";
}
gs::hub::durable::ReportSnapshotReference select_next_report(FirstFixture& f) {
    using namespace gs::hub::durable;
    RecoveryState selected;
    require(f.owner->durable_store()->recover(selected) && selected.checkpoint.report_snapshot,
            "F09 selected checkpoint");
    RetirementSnapshot report;
    require(f.owner->retirement_repository()->load(*selected.checkpoint.report_snapshot, report),
            "F09 selected retirement report");
    ++report.generation;
    RetirementSnapshotReference reference;
    require(f.owner->retirement_repository()->prepare_bank(report, selected.recovery_report_bank_mask, reference),
            "F09 next report bank");
    auto checkpoint=selected.checkpoint;
    ++checkpoint.generation;
    checkpoint.report_snapshot=reference;
    require(f.owner->durable_store()->checkpoint(checkpoint), "F09 checkpoint selection");
    return reference;
}
std::uint8_t selected_identity_root_version(FirstFixture& f);
void write_state(const std::string& name,const std::string& path) {
    FirstFixture f;bool absent=false;
    if(name=="identity-gic1-selected") {
        using namespace gs::hub::storage;
        require(f.boot() && f.send(make_message(1))->ack==gs::AckClass::Durable,
                "GIC1 legacy identity writer admits one exact event");
        using namespace gs::hub::durable;
        RecoveryState selected_owner;
        require(f.owner->durable_store()->recover(selected_owner) &&
                selected_owner.storage_epoch!=0,
                "GIC1 writer reads the authenticated selected owner checkpoint");
        RetirementSnapshot report;
        report.storage_epoch=selected_owner.storage_epoch;
        report.generation=selected_owner.checkpoint.report_snapshot
            ? selected_owner.checkpoint.report_snapshot->generation+1U : 1U;
        report.occupancy_mask=1;
        const auto enrolled=f.registry.find("device-room1");
        require(enrolled && enrolled->enrollment_slot<f.registry.enrollment_slots().size(),
                "GIC1 report source remains enrolled");
        const auto& descriptor=f.registry.enrollment_slots()[enrolled->enrollment_slot];
        auto& report_node=report.nodes[enrolled->enrollment_slot];
        report_node.binding_digest=descriptor.owner_digest;
        report_node.enrollment_generation=descriptor.generation;
        report_node.report_generation=report.generation;
        report_node.report_hmac.fill(0x41);
        report_node.current_origin_session=42;
        report_node.durable_admission_highwater=1;
        RetirementSnapshotReference reference;
        require(f.owner->retirement_repository()->prepare_bank(
                    report,selected_owner.recovery_report_bank_mask,reference),
                "GIC1 writer persists the authenticated Node report bank");
        auto owner_checkpoint=selected_owner.checkpoint;
        ++owner_checkpoint.generation;
        owner_checkpoint.report_snapshot=reference;
        require(f.owner->durable_store()->checkpoint(owner_checkpoint) &&
                f.owner->recover()==DurabilityOwnerState::Ready &&
                f.outbox->publish_replay_fence(selected_owner.storage_epoch,reference,1) &&
                f.runtime->bind_replay_fence(report,selected_owner.storage_epoch,reference,*f.outbox),
                "GIC1 writer binds its root to the selected authenticated report");
        const auto retain_all=[](void*,const IdentityCompactionRecord&) {
            return IdentityCompactionDisposition::Retain;
        };
        const auto authority_current=[](void*) { return true; };
        IdentityCompactionPlan plan;
        require(f.state->compact_identity(retain_all,nullptr,Bytes{'R','F',1},
                    selected_owner.storage_epoch,reference.generation,reference.bank,
                    reference.digest,authority_current,nullptr,4096,plan) && plan.retained_records==1,
                "GIC1 identity compaction publishes its selected generation");
        const auto root_version=selected_identity_root_version(f);
        require(root_version==1,"GIC1 writer authenticates the expected compact root version");
        snapshot(f,path,false);
        return;
    }
#ifndef GS148_POLICY_V7_UNSUPPORTED
    if (name == "policy-v7") {
        require(f.boot(), "policy-v7 writer boot");
        require(f.send(make_message(1))->ack == gs::AckClass::Durable,
                "policy-v7 retains original source event");
        gs::HomeConfig policy;
        policy.version = 1;
        policy.home_id = "home";
        policy.timezone = "Etc/UTC";
        policy.morning.start_at = 3600;
        policy.morning.end_at = 7200;
        policy.morning.grace_end_at = 7500;
        require(f.runtime->apply_daily_home_policy(policy, {"home", "hub", 1},
                    20000LL * 86400 + 3600), "policy-v7 selected application checkpoint");
        snapshot(f, path, false);
        return;
    }
#endif
#if !defined(GS148_OLD_READER) && !defined(GS148_INTENT_STREAM_UNSUPPORTED)
    if (name == "intent-stream-selected") {
        require(f.boot(), "selected intent stream fixture boot");
        require(f.send(make_message(1))->ack == gs::AckClass::Durable,
                "selected intent stream source event is durable");
        const auto source = first_event(1).key.str();
        gs::hub::HubRuleDecisionIntent intent;
        intent.source_event_key = source;
        intent.decision = {gs::RuleSignalKind::MorningRoutineCompleted,
            gs::RuleTone::Expected, "morning-complete:" + source,
            "configured_sequence_complete", 0, true, false};
        intent.decided_at = 1730000000;
        intent.origin_home_id = "home";
        intent.origin_hub_device_id = "hub";
        intent.origin_ownership_epoch = 1;
        Bytes checkpoint;
        require(gs::hub::HubCheckpointCodec::encode(*f.runtime, checkpoint) &&
                f.state->enable_rule_intent_stream(checkpoint, 1, {intent},
                    {1024U * 1024U, 64U * 1024U}),
                "atomically select reducer and extended intent prefix");
        snapshot(f, path, false);
        return;
    }
    if (name == "semantic-candidate-selected" || name == "semantic-gsi14-selected") {
        require(f.boot(true, false, true), "semantic candidate writer boot");
        require(f.runtime->enable_rule_intent_stream(
                    {1024U * 1024U, 64U * 1024U}, true),
                "fresh authenticated semantic selection precedes semantic input");
        Bytes initial_reducer;
        require(gs::hub::HubCheckpointCodec::encode(*f.runtime,initial_reducer) &&
                initial_reducer.size()>=4 &&
                (std::uint32_t(initial_reducer[0]) |
                 (std::uint32_t(initial_reducer[1])<<8U) |
                 (std::uint32_t(initial_reducer[2])<<16U) |
                 (std::uint32_t(initial_reducer[3])<<24U)) & 0x200U,
                "GSI13 seed carries independent-door dependency state");
        gs::ActivityRuleConfig rules;
        rules.quiet_start_minute = 0;
        rules.quiet_end_minute = 0;
        rules.door_open_timeout_seconds = 30;
        rules.daytime_inactivity_enabled = true;
        rules.daytime_start_minute = 0;
        rules.daytime_end_minute = 0;
        rules.daytime_inactivity_seconds = 300;
        rules.morning_sequence_enabled = false;
        rules.night_activity_enabled = false;
        f.runtime->configure_activity_rules(rules);
        auto message = make_message(1);
        message.event_type = gs::EventKind::DoorOpen;
        message.sensor_type = gs::SensorType::Reed;
        message.location = "bedroom";
        const gs::hub::CloudAuthorityBinding authority{"home", "hub", 1};
        const auto result = f.send(message, 173, nullptr, nullptr, &authority);
        require(result && result->ack == gs::AckClass::Durable &&
                !result->rule_signals.empty() && f.state->semantic_selection_active(),
                "authenticated HubRuntime input selects independent semantic result");
        const auto source = result->key.str();
        const auto pending = f.runtime->pending_hub_rule_decisions(32);
        require(pending.size() == result->rule_signals.size() && !pending.empty(),
                "GSI14 selected result obligations remain independently pending");
        for (const auto& intent : pending)
            require(intent.source_event_key == source && intent.origin_home_id == "home" &&
                    intent.origin_hub_device_id == "hub" && intent.origin_ownership_epoch == 1,
                    "GSI14 selected state preserves exact result provenance and authority");
        bool found = false;
        std::uint32_t size = 0;
        require(f.files.state_size("application.head", found, size) && found && size > 41,
                "GSI14 selected application checkpoint exists");
        Bytes selected(size);
        require(f.files.state_read("application.head", 0, selected.data(), selected.size()) &&
                selected[4] == GS148_EXPECTED_GSI_CHECKPOINT_TYPE,
                "candidate writer selected its authenticated GSI checkpoint type");
        snapshot(f, path, false);
        return;
    }
#endif
    if (name=="legacy-819" || name=="legacy-819-bad-head" || name=="legacy-819-v5") {
        using namespace gs::hub::storage;
        DurableEventOutbox writer(f.files,f.crypto,f.key);
        require(writer.recover()==OutboxRecovery::Empty,"F09 819 fixture empty");
        gs::hub::durable::ReportSnapshotReference reference;
        reference.bank=0;reference.generation=1;reference.digest.fill(0x31);
        for (unsigned n=1;n<=819;++n) {
            const auto event=first_event(n);
            Bytes payload;
            require(gs::hub::HubJournal::encode_event_payload(event,payload) &&
                    writer.append(event.key.str(),payload,AdmissionClass::Protected)==
                        OutboxAdmission::Committed,"F09 exact synthetic event append");
            if(n==818) {
                require(writer.publish_replay_fence(7,reference,818) &&
                        writer.mark_backend_completed(first_event(1).key.str()),
                        "F09 legacy 818 checkpoint and one receipt");
                if(name=="legacy-819-v5") {
                    RetirementAuthorization authorization;
                    authorization.checkpoint_boundary=818;
                    authorization.authenticated_report_generation=reference.generation;
                    authorization.authenticated_report_digest=reference.digest;
                    authorization.node_retired=[](void*,std::uint64_t,const std::string&,const Bytes&) {
                        return true;
                    };
                    require(writer.reclaim_completion_metadata(authorization)==ReclaimResult::Reclaimed,
                            "F09 819 eligible legacy receipt snapshot");
                }
            }
        }
        if(name=="legacy-819-v5") {
            ++reference.generation;reference.bank=1;reference.digest.fill(0x32);
            require(writer.publish_replay_fence(7,reference,818),"F09 819 successor fence");
            Bytes root;bool found=false;
            require(f.files.read_lifecycle_root(root,found) && found && root.size()>4 && root[4]==5,
                    "F09 actual selected v5");
        }
        if(name=="legacy-819-bad-head") {
            Bytes head;bool found=false;
            require(f.files.read_completion_publication(head,found) && found,
                    "F09 invalid synthetic head source");
            head.back()^=1U;
            require(f.files.segments.publish_completion_publication(head),"F09 invalid head");
        }
        snapshot(f,path,false);return;
    }
    if (name=="fd06-v4-eligible") {
        using namespace gs::hub::storage;
        seed_overlap(f,false,0);
        require(f.boot(false,true), "F09 v4 healthy source");
        const auto selected=f.owner->recovery_state();
        require(selected && selected->checkpoint.report_snapshot, "F09 v4 selected report");
        RetirementAuthorization authorization;
        authorization.checkpoint_boundary=4;
        authorization.authenticated_report_generation=selected->checkpoint.report_snapshot->generation;
        authorization.authenticated_report_digest=selected->checkpoint.report_snapshot->digest;
        // This is an explicitly eligible synthetic control, with only event 1
        // retired. The ordinary product retention configuration is unchanged.
        authorization.post_sync_retention_satisfied=true;
        authorization.authority_current=[](void*) { return true; };
        authorization.node_retired=[](void*,std::uint64_t ordinal,const std::string& key,const Bytes&) {
            return ordinal==1 && key==first_event(1).key.str();
        };
        OutboxLimits limits;
        limits.body_retirement_enabled=true;
        DurableEventOutbox writer(f.files,f.crypto,f.key,limits);
        require(writer.recover()==OutboxRecovery::Ready, "F09 v4 eligible recovery");
        BodyCompactionStats stats;
        require(writer.compact_event_bodies(authorization,stats)==ReclaimResult::Reclaimed &&
                stats.retired_records==1 && stats.retained_records==3,
                "F09 v4 existing compaction publishes exact eligible inventory");
        require(writer.publish_replay_fence(1,select_next_report(f),4) &&
                writer.mark_backend_completed(first_event(2).key.str()) &&
                writer.publish_replay_fence(1,select_next_report(f),4),
                "F09 v4 ordinary fences and completion update");
        Bytes root;bool found=false;
        require(f.files.read_lifecycle_root(root,found) && found && root.size()>4 && root[4]==4,
                "F09 v4 actual selected format");
        snapshot(f,path,false);return;
    }
    if (name=="fd06-repaired" || name=="fd06-repaired-later" || v5_state(name)) {
        seed_overlap(f,false,0);
        require(f.boot(false,true),"FD06 repaired snapshot writer");
        const bool later=later_receipt_state(name);
        if (later && name!="fd06-v5-repeat") require(f.outbox->mark_backend_completed(first_event(2).key.str()) &&
                           f.boot(false,true),"FD06 later receipt snapshot writer");
        if (v5_state(name)) {
            const auto advance = [&](const std::string& cut) {
                const auto reference=select_next_report(f);
                if (!cut.empty()) { f.files.target="lifecycle"; f.files.phase=cut; }
                const bool published=f.outbox->publish_replay_fence(1,reference,4);
                require(published==cut.empty(), "v5 compatibility fence migration through maintained writer");
                if (!cut.empty()) {
                    require(!f.outbox->healthy() && f.files.halted, "v5 interrupted writer fails closed");
                    f.files.reset();
                }
                Bytes root; bool found=false;
                require(f.files.read_lifecycle_root(root,found) && found && root.size()>4 &&
                        root[4]==(cut=="before-rename" ? 3 : 5),
                        "v5 compatibility actual selected root format");
            };
            if (name=="fd06-v5-cut-before" || name=="fd06-v5-cut-after") {
                advance(name=="fd06-v5-cut-before" ? "before-rename" : "after-rename");
                snapshot(f,path,false);return;
            }
            advance("");
            require(f.boot(false),"v5 compatibility current native owner reboot");
            if (name=="fd06-v5-repeat") {
                require(f.outbox->mark_backend_completed(first_event(2).key.str()), "v5 completion after migration");
                advance("");
                require(f.boot(false), "v5 repeated fence reboot");
            }
        }
        verify_overlap_sets(f,later);snapshot(f,path,false);return;
    }
    if (name=="empty-interrupted") {
        DurableEventOutbox outbox(f.files,f.crypto,f.key);require(outbox.recover()==OutboxRecovery::Empty,"empty outbox");
        RuntimeStateStore state(f.files,f.crypto,f.key);OutboxJournalBackend backend(outbox);
        gs::hub::HubRuntime runtime(32,backend);runtime.bind_runtime_state(state);runtime.bind_durability_owner(*f.owner);
        f.files.target="application.head";f.files.phase="before-write";
        require(!runtime.restore_from_journal(),"interrupted initial checkpoint");f.files.reset();
    } else {
        require(f.boot(),"writer native boot");
        if(name=="prepared" || name=="pending" || name=="pending-two-boots" || name=="published") {
            f.files.target=name=="prepared"?"body":name=="published"?"application.head":"publication";
            f.files.phase="before-write";
            const auto result=f.send(make_message(1));require(result && result->ack==gs::AckClass::Rejected,"writer interrupted event");
            f.files.reset();
            if(name=="pending-two-boots") require(f.boot() && f.boot(),"fixed pending reader repeated boot");
        } else if(name!="empty") {
            require(f.send(make_message(1))->ack==gs::AckClass::Durable,"writer committed first event");
            if(name=="populated-missing-head") {require(f.send(make_message(2))->ack==gs::AckClass::Durable,"second populated event");absent=true;}
            if(name=="acked-missing-head") absent=true;
        }
        if(name=="malformed-head") require(f.files.segments.publish_publication(Bytes{0}),"malformed authority");
        if(name=="pending-missing-checkpoint") {
            // Transform the retained selected state into the exact unauthorised
            // combination; this is test fault injection, never production repair.
            absent=true;f.files.state.files.erase("application.head");
        }
    }
    snapshot(f,path,absent);
}
#endif

[[maybe_unused]] std::string pending_intent_digest(FirstFixture& f) {
    auto pending=f.runtime->pending_hub_rule_decisions(96);
    std::vector<Bytes> rows;
    rows.reserve(pending.size());
    const auto append_u64=[](Bytes& out,std::uint64_t value) {
        for(unsigned i=0;i<8;++i) out.push_back(static_cast<std::uint8_t>(value>>(i*8U)));
    };
    const auto append_text=[](Bytes& out,const std::string& value) {
        const auto size=static_cast<std::uint32_t>(value.size());
        for(unsigned i=0;i<4;++i) out.push_back(static_cast<std::uint8_t>(size>>(i*8U)));
        out.insert(out.end(),value.begin(),value.end());
    };
    for(const auto& intent:pending) {
        Bytes row;
        append_text(row,intent.decision_id());
        append_text(row,intent.source_event_key);
        append_u64(row,static_cast<std::uint64_t>(intent.decided_at));
        append_text(row,intent.origin_home_id);
        append_text(row,intent.origin_hub_device_id);
        append_u64(row,intent.origin_ownership_epoch);
        row.push_back(static_cast<std::uint8_t>(intent.decision.kind));
        row.push_back(static_cast<std::uint8_t>(intent.decision.tone));
        append_text(row,intent.decision.stable_key);
        append_text(row,intent.decision.reason);
        append_u64(row,static_cast<std::uint64_t>(intent.decision.duration_seconds));
        row.push_back(intent.decision.create?1U:0U);
        row.push_back(intent.decision.resolves_prior?1U:0U);
        rows.push_back(std::move(row));
    }
    std::sort(rows.begin(),rows.end());
    Bytes inventory;
    for(const auto& row:rows) {
        const auto size=static_cast<std::uint32_t>(row.size());
        for(unsigned i=0;i<4;++i) inventory.push_back(static_cast<std::uint8_t>(size>>(i*8U)));
        inventory.insert(inventory.end(),row.begin(),row.end());
    }
    Key32 digest{};
    require(f.crypto.hmac_sha256(f.key,inventory,digest),"pending result inventory authentication");
    static constexpr char hex[]="0123456789abcdef";
    std::string result;
    result.reserve(digest.size()*2U);
    for(const auto value:digest) {
        result.push_back(hex[value>>4U]);
        result.push_back(hex[value&0x0fU]);
    }
    return result;
}
[[maybe_unused]] std::uint8_t selected_identity_root_version(FirstFixture& f) {
    bool found=false;
    std::uint32_t size=0;
    require(f.files.state_size("identity.head",found,size) && found && size>=41,
            "authenticated identity-root object exists");
    Bytes blob(size);
    require(f.files.state_read("identity.head",0,blob.data(),blob.size()) &&
            blob[0]=='G' && blob[1]=='S' && blob[2]=='R' && blob[3]==1 && blob[4]==4,
            "identity root uses the expected encrypted object envelope");
    gs::security::Nonce12 nonce{};
    gs::security::GcmTag tag{};
    std::copy_n(blob.begin()+13,nonce.size(),nonce.begin());
    std::copy_n(blob.begin()+25,tag.size(),tag.begin());
    const Bytes runtime_label{'g','s','-','r','u','n','t','i','m','e','-','v','1'};
    gs::security::Key32 runtime_key{};
    require(f.crypto.hkdf_sha256(f.key,runtime_label,runtime_label,runtime_key),
            "runtime identity-root key derives from the fixture master");
    Bytes plaintext;
    const bool decrypted=f.crypto.open_aes256_gcm(runtime_key,nonce,
                Bytes(blob.begin(),blob.begin()+13),Bytes(blob.begin()+41,blob.end()),tag,plaintext);
    require(decrypted && plaintext.size()>=5 && plaintext[0]=='G' &&
            plaintext[1]=='I' && plaintext[2]=='C',
            "identity-root plaintext authenticates and carries a GIC version");
    f.crypto.secure_zero(runtime_key.data(),runtime_key.size());
    return plaintext[3];
}
[[maybe_unused]] void write_pinned_gic1_state(const std::string& path) {
    using namespace gs::hub::storage;
    using namespace gs::hub::durable;
    FirstFixture f;
    require(f.boot() && f.send(make_message(1))->ack==gs::AckClass::Durable,
            "pinned GIC1 writer admits one exact event");
    RecoveryState selected_owner;
    require(f.owner->durable_store()->recover(selected_owner) && selected_owner.storage_epoch!=0,
            "pinned GIC1 writer reads the authenticated owner checkpoint");
    RetirementSnapshot report;
    report.storage_epoch=selected_owner.storage_epoch;
    report.generation=selected_owner.checkpoint.report_snapshot
        ? selected_owner.checkpoint.report_snapshot->generation+1U : 1U;
    report.occupancy_mask=1;
    const auto enrolled=f.registry.find("device-room1");
    require(enrolled && enrolled->enrollment_slot<f.registry.enrollment_slots().size(),
            "pinned GIC1 report source remains enrolled");
    const auto& descriptor=f.registry.enrollment_slots()[enrolled->enrollment_slot];
    auto& report_node=report.nodes[enrolled->enrollment_slot];
    report_node.binding_digest=descriptor.owner_digest;
    report_node.enrollment_generation=descriptor.generation;
    report_node.report_generation=report.generation;
    report_node.report_hmac.fill(0x41);
    report_node.current_origin_session=42;
    report_node.durable_admission_highwater=1;
    RetirementSnapshotReference reference;
    require(f.owner->retirement_repository()->prepare_bank(
                report,selected_owner.recovery_report_bank_mask,reference),
            "pinned GIC1 writer persists the authenticated Node report bank");
    auto owner_checkpoint=selected_owner.checkpoint;
    ++owner_checkpoint.generation;
    owner_checkpoint.report_snapshot=reference;
    require(f.owner->durable_store()->checkpoint(owner_checkpoint) &&
            f.owner->recover()==DurabilityOwnerState::Ready &&
            f.outbox->publish_replay_fence(selected_owner.storage_epoch,reference,1) &&
            f.runtime->bind_replay_fence(report,selected_owner.storage_epoch,reference,*f.outbox),
            "pinned GIC1 writer binds the selected report and replay fence");
    const auto retain_all=[](void*,const IdentityCompactionRecord&) {
        return IdentityCompactionDisposition::Retain;
    };
    const auto authority_current=[](void*) { return true; };
    IdentityCompactionPlan plan;
    require(f.state->compact_identity(retain_all,nullptr,Bytes{'R','F',1},
                selected_owner.storage_epoch,reference.generation,reference.bank,
                reference.digest,authority_current,nullptr,4096,plan) && plan.retained_records==1,
            "pinned GIC1 writer publishes its selected identity generation");
    require(selected_identity_root_version(f)==1,
            "pinned writer authenticates the exact GIC1 root version");
    snapshot(f,path,false);
}
#ifdef GS148_READER_SEMANTIC_CANDIDATE_API
void write_pinned_semantic_identity_root(const std::string& path) {
    using namespace gs::hub::storage;
    using namespace gs::hub::durable;
    FirstFixture f;
    require(f.boot(true,false,true,true),
            "pinned semantic identity-root writer enables its supported candidate reader");
    require(f.runtime->enable_rule_intent_stream({1024U*1024U,64U*1024U},true),
            "pinned semantic identity-root writer selects its supported semantic stream");
    gs::ActivityRuleConfig rules;
    rules.quiet_start_minute=0;
    rules.quiet_end_minute=0;
    rules.door_open_timeout_seconds=30;
    rules.daytime_inactivity_enabled=true;
    rules.daytime_start_minute=0;
    rules.daytime_end_minute=0;
    rules.daytime_inactivity_seconds=300;
    rules.morning_sequence_enabled=false;
    rules.night_activity_enabled=false;
    f.runtime->configure_activity_rules(rules);
    auto message=make_message(1);
    message.event_type=gs::EventKind::DoorOpen;
    message.sensor_type=gs::SensorType::Reed;
    message.location="bedroom";
    const gs::hub::CloudAuthorityBinding authority{"home","hub",1};
    const auto result=f.send(message,173,nullptr,nullptr,&authority);
    require(result && result->ack==gs::AckClass::Durable &&
            !result->rule_signals.empty() && f.state->semantic_selection_active(),
            "pinned semantic root keeps one authenticated input and its independent result");
    const auto pending=f.runtime->pending_hub_rule_decisions(32);
    require(!pending.empty() && pending.size()==result->rule_signals.size() &&
            pending.front().source_event_key==result->key.str() &&
            pending.front().origin_home_id=="home" &&
            pending.front().origin_hub_device_id=="hub" &&
            pending.front().origin_ownership_epoch==1,
            "pinned semantic root preserves exact pending result provenance");

    RecoveryState selected_owner;
    require(f.owner->durable_store()->recover(selected_owner) && selected_owner.storage_epoch!=0,
            "pinned semantic root reads the selected owner checkpoint");
    RetirementSnapshot report;
    report.storage_epoch=selected_owner.storage_epoch;
    report.generation=selected_owner.checkpoint.report_snapshot
        ? selected_owner.checkpoint.report_snapshot->generation+1U : 1U;
    report.occupancy_mask=1;
    const auto enrolled=f.registry.find("device-room1");
    require(enrolled && enrolled->enrollment_slot<f.registry.enrollment_slots().size(),
            "pinned semantic root source remains enrolled");
    const auto& descriptor=f.registry.enrollment_slots()[enrolled->enrollment_slot];
    auto& report_node=report.nodes[enrolled->enrollment_slot];
    report_node.binding_digest=descriptor.owner_digest;
    report_node.enrollment_generation=descriptor.generation;
    report_node.report_generation=report.generation;
    report_node.report_hmac.fill(0x42);
    report_node.current_origin_session=message.session_id;
    report_node.durable_admission_highwater=message.sequence_number;
    RetirementSnapshotReference reference;
    require(f.owner->retirement_repository()->prepare_bank(
                report,selected_owner.recovery_report_bank_mask,reference),
            "pinned semantic root publishes its authenticated Node report bank");
    auto owner_checkpoint=selected_owner.checkpoint;
    ++owner_checkpoint.generation;
    owner_checkpoint.report_snapshot=reference;
    require(f.owner->durable_store()->checkpoint(owner_checkpoint) &&
            f.owner->recover()==DurabilityOwnerState::Ready &&
            f.outbox->publish_replay_fence(selected_owner.storage_epoch,reference,1) &&
            f.runtime->bind_replay_fence(report,selected_owner.storage_epoch,reference,*f.outbox),
            "pinned semantic root binds exact selected report and replay fence");
    BodyCompactionStats body_stats;
    const auto bodies=f.runtime->compact_semantic_input_bodies(*f.outbox,authority,body_stats);
    require(bodies==ReclaimResult::Reclaimed && body_stats.retired_records==1 &&
            body_stats.retained_records==0,
            "pinned semantic root selects body retirement only after local proof and Node retirement");
    const auto retain_all=[](void*,const IdentityCompactionRecord&) {
        return true;
    };
    IdentityCompactionPlan plan;
    require(f.runtime->plan_identity_compaction(retain_all,nullptr,plan) &&
            plan.retained_records==1,
            "pinned semantic root plans one exact retained identity under selected replay fence");
    require(f.runtime->compact_identity_generation(4096,plan),
            "pinned semantic root publishes the authenticated manifest-bound identity generation");
    require(selected_identity_root_version(f)==GS148_EXPECTED_IDENTITY_ROOT_VERSION,
            "pinned semantic writer authenticates its exact GIC root version");
    snapshot(f,path,false);
}
#endif
}
int main(int argc,char** argv) {
    try {
        if(argc==5 && std::string(argv[1])=="upgrade") {
#ifndef GS148_OLD_READER
            require(std::string(argv[2])=="semantic-compatible-upgrade",
                    "bounded compatible software transition case");
            FirstFixture f;load_snapshot(f,argv[3]);
            require(f.boot(true,false,true,true),
                    "GSI14 reader opens the selected compatible GSI13 semantic state");
            require(f.state->semantic_selection_active(),
                    "compatible semantic selection remains selected during upgrade");
            const auto independent_doors_selected=[&]() {
                Bytes reducer;
                if (!gs::hub::HubCheckpointCodec::encode(*f.runtime,reducer) || reducer.size()<4) return false;
                const auto wire=std::uint32_t(reducer[0]) | (std::uint32_t(reducer[1])<<8U) |
                    (std::uint32_t(reducer[2])<<16U) | (std::uint32_t(reducer[3])<<24U);
                return (wire&0x200U)!=0;
            };
            require(independent_doors_selected(),
                    "GSI14 reader restores the GSI13 independent-door dependency flag");
            std::uint32_t selected_size=0;bool selected_found=false;
            require(f.files.state_size("application.head",selected_found,selected_size) &&
                    selected_found && selected_size>5,
                    "compatible GSI13 checkpoint is present before update");
            Bytes selected(selected_size);
            require(f.files.state_read("application.head",0,selected.data(),selected.size()) &&
                    (selected[4]==5 || selected[4]==6),
                    "current code opens the selected compatible checkpoint format");
            const auto selected_type=selected[4];
            const auto before=f.runtime->pending_hub_rule_decisions(96);
            require(!before.empty(),"pre-upgrade accepted result obligations are selected");
            const auto before_digest=pending_intent_digest(f);
            gs::hub::CloudAuthorityBinding authority{"home","hub",1};
            auto next=make_message(2);
            next.event_type=gs::EventKind::DoorOpen;
            next.sensor_type=gs::SensorType::Reed;
            next.location="hallway";
            const auto processed=f.send(next,174,nullptr,nullptr,&authority);
            require(processed && processed->ack==gs::AckClass::Durable &&
                    f.state->identities()==2 && f.outbox->record_count()==2,
                    "GSI14 code durably accepts a new input without selecting GSI14 lineage");
            require(independent_doors_selected(),
                    "compatible update preserves independent-door dependency after an opening");
            auto close=make_message(3);
            close.event_type=gs::EventKind::DoorClosed;
            close.sensor_type=gs::SensorType::Reed;
            close.location="hallway";
            const auto resolved=f.send(close,176,nullptr,nullptr,&authority);
            require(resolved && resolved->ack==gs::AckClass::Durable &&
                    f.state->identities()==3 && f.outbox->record_count()==3,
                    "compatible update durably selects the same-source close resolution");
            require(independent_doors_selected(),
                    "compatible update preserves independent-door dependency after resolution");
            using namespace gs::hub::durable;
            RecoveryState selected_owner;
            require(f.owner->durable_store()->recover(selected_owner) &&
                    selected_owner.storage_epoch!=0,
                    "compatible upgrade reads the authenticated selected owner checkpoint");
            RetirementSnapshot report;
            report.storage_epoch=selected_owner.storage_epoch;
            if(selected_owner.checkpoint.report_snapshot) {
                require(f.owner->retirement_repository()->load(
                            *selected_owner.checkpoint.report_snapshot,report),
                        "compatible upgrade loads the selected retirement report");
                ++report.generation;
            } else {
                report.generation=1;
            }
            report.occupancy_mask=1;
            const auto enrolled=f.registry.find("device-room1");
            require(enrolled && enrolled->enrollment_slot<f.registry.enrollment_slots().size(),
                    "compatible update source remains enrolled");
            const auto& descriptor=f.registry.enrollment_slots()[enrolled->enrollment_slot];
            auto& report_node=report.nodes[enrolled->enrollment_slot];
            report_node.binding_digest=descriptor.owner_digest;
            report_node.enrollment_generation=descriptor.generation;
            report_node.report_generation=1;report_node.report_hmac.fill(0x62);
            report_node.current_origin_session=f.transport_session;
            report_node.durable_admission_highwater=3;
            RetirementSnapshotReference reference;
            require(f.owner->retirement_repository()->prepare_bank(
                        report,selected_owner.recovery_report_bank_mask,reference),
                    "compatible upgrade durably writes authenticated Node retirement report");
            auto owner_checkpoint=selected_owner.checkpoint;
            ++owner_checkpoint.generation;
            owner_checkpoint.report_snapshot=reference;
            require(f.owner->durable_store()->checkpoint(owner_checkpoint) &&
                    f.owner->recover()==DurabilityOwnerState::Ready,
                    "compatible upgrade selects the authenticated retirement report root");
            require(f.outbox->publish_replay_fence(selected_owner.storage_epoch,reference,3) &&
                    f.runtime->bind_replay_fence(report,selected_owner.storage_epoch,reference,*f.outbox),
                    "compatible update selects the authenticated report and replay floor");
            gs::hub::storage::BodyCompactionStats body_stats;
            const auto body_result=f.runtime->compact_semantic_input_bodies(
                *f.outbox,authority,body_stats);
            std::size_t selected_bodies=0;
            const auto count_body=[](void* opaque,std::uint64_t,const std::string&,
                    const gs::security::Bytes&) {
                ++*static_cast<std::size_t*>(opaque);return true;
            };
            const bool body_inventory_read=f.outbox->for_each(count_body,&selected_bodies);
            if(body_result!=gs::hub::storage::ReclaimResult::Reclaimed ||
                    body_stats.retired_records!=3 || body_stats.retained_records!=0 ||
                    !body_inventory_read || selected_bodies!=0)
                std::cerr<<"GSI14_BODY_RETIREMENT diagnostic result="
                         <<static_cast<unsigned>(body_result)
                         <<" retired="<<body_stats.retired_records
                         <<" retained="<<body_stats.retained_records
                         <<" pending="<<f.runtime->pending_hub_rule_decisions(96).size()
                         <<" highwater="<<f.outbox->record_count()
                         <<" bodies="<<selected_bodies<<'\n';
            require(body_result==gs::hub::storage::ReclaimResult::Reclaimed &&
                    body_stats.retired_records==3 && body_stats.retained_records==0 &&
                    body_inventory_read && selected_bodies==0,
                    "compatible update retires three locally completed bodies after close resolution");
            bool raw_receipt=false;
            require(f.outbox->backend_completed(first_event(1).key.str(),raw_receipt) && !raw_receipt,
                    "semantic body retirement does not synthesize a raw source receipt");
            const auto retain_identity=[](void*,const gs::hub::storage::IdentityCompactionRecord&) {
                return true;
            };
            gs::hub::storage::IdentityCompactionPlan identity_plan;
            require(f.runtime->plan_identity_compaction(retain_identity,nullptr,identity_plan) &&
                    identity_plan.retained_records==2 && identity_plan.authority_context_count>0,
                    "compatible update plans bounded GIC4 context references");
            const bool compacted=f.runtime->compact_identity_generation(4096,identity_plan);
            if(!compacted)
                std::cerr<<"GSI14_GIC4_COMPACTION diagnostic healthy="<<f.state->healthy()
                         <<" active="<<f.state->semantic_identity_compaction_active()
                         <<" identities="<<f.state->identities()
                         <<" complete="<<identity_plan.complete
                         <<" retained="<<identity_plan.retained_records
                         <<" fenced="<<identity_plan.fenced_records
                         <<" contexts="<<static_cast<unsigned>(identity_plan.authority_context_count)
                         <<" root_bytes="<<identity_plan.semantic_root_bytes<<'\n';
            require(compacted,
                    "compatible update publishes authenticated GIC4 identity state");
            require(f.state->identities()==2,
                    "GIC4 retains the two input identities still required after replay fencing");
            const auto after=f.runtime->pending_hub_rule_decisions(96);
            for(const auto& prior:before) {
                const auto found=std::find_if(after.begin(),after.end(),[&](const auto& current) {
                    return current.decision_id()==prior.decision_id() &&
                           current.source_event_key==prior.source_event_key &&
                           current.decided_at==prior.decided_at &&
                           current.decision.kind==prior.decision.kind &&
                           current.decision.tone==prior.decision.tone &&
                           current.decision.stable_key==prior.decision.stable_key &&
                           current.decision.reason==prior.decision.reason &&
                           current.decision.duration_seconds==prior.decision.duration_seconds &&
                           current.decision.create==prior.decision.create &&
                           current.decision.resolves_prior==prior.decision.resolves_prior &&
                           current.origin_home_id==prior.origin_home_id &&
                           current.origin_hub_device_id==prior.origin_hub_device_id &&
                           current.origin_ownership_epoch==prior.origin_ownership_epoch;
                });
                require(found!=after.end(),"accepted pre-upgrade result remains exact after update");
            }
            require(f.files.state_size("application.head",selected_found,selected_size) &&
                    selected_found,"compatible selected checkpoint remains present after update");
            selected.resize(selected_size);
            require(f.files.state_read("application.head",0,selected.data(),selected.size()) &&
                    selected[4]==selected_type,
                    "compatible update preserves the selected checkpoint format for the prior reader");
            const auto digest=pending_intent_digest(f);
            require(after.size()>=before.size(),
                    "updated result ledger retains all prior accepted obligations");
            std::cout<<"GSI14_COMPATIBLE_UPDATE inputs=3 pending="<<after.size()
                     <<" checkpoint_type="<<static_cast<unsigned>(selected_type)
                     <<" pending_digest="<<digest<<" previous_digest="<<before_digest<<'\n';
            snapshot(f,argv[4],false);
            return 0;
#else
            throw std::runtime_error("pinned readers cannot write compatible updates");
#endif
        }
        if(argc==5 && std::string(argv[1])=="first-boot-snapshot") {
            FirstFixture fixture;
            load_snapshot(fixture,argv[3]);
            require(fixture.boot(false),"first recovery must succeed before export");
            snapshot(fixture,argv[4],false);
            return 0;
        }
        require(argc==4,"reader arguments: write/probe state snapshot");
#ifndef GS148_OLD_READER
        if(std::string(argv[1])=="projection") {export_projection(argv[2],argv[3]);return 0;}
#ifdef GS148_READER_SEMANTIC_CANDIDATE_API
        if(std::string(argv[1])=="write" &&
           std::string(argv[2])=="semantic-identity-root-selected") {
            write_pinned_semantic_identity_root(argv[3]);return 0;
        }
#endif
        if(std::string(argv[1])=="write") {write_state(argv[2],argv[3]);return 0;}
        if(std::string(argv[1])=="fd06-owner") {owner_overlap_tests();return 0;}
#else
        if(std::string(argv[1])=="write" && std::string(argv[2])=="identity-gic1-selected") {
            write_pinned_gic1_state(argv[3]);return 0;
        }
#ifdef GS148_READER_SEMANTIC_CANDIDATE_API
        if(std::string(argv[1])=="write" &&
           std::string(argv[2])=="semantic-identity-root-selected") {
            write_pinned_semantic_identity_root(argv[3]);return 0;
        }
#endif
#endif
        const bool continue_root=std::string(argv[1])=="continue-root";
        const bool transition=std::string(argv[1])=="transition-probe" || continue_root;
        require(std::string(argv[1])=="probe" || transition,"reader mode");
        FirstFixture f;load_snapshot(f,argv[3]);
        const std::string name=argv[2];
        const auto boot=[&] {
#ifndef GS148_OLD_READER
            if(transition) return transition_recover(f,[&] {
                return f.boot(false, false, name=="semantic-gsi14-selected" ||
                    name=="semantic-candidate-selected" ||
                    name=="semantic-identity-root-selected" ||
                    name=="semantic-compatible-upgrade",
                    name=="semantic-compatible-upgrade" ||
                    name=="semantic-identity-root-selected");
            });
#endif
            return f.boot(false, false, transition && (name=="semantic-gsi14-selected" ||
                name=="semantic-candidate-selected" ||
                name=="semantic-identity-root-selected" ||
                name=="semantic-compatible-upgrade"),
                transition && (name=="semantic-compatible-upgrade" ||
                               name=="semantic-identity-root-selected"));
        };
#ifndef GS148_OLD_READER
        if (name == "policy-v7") {
            const auto before = f.files.state.files.at("application.head");
            const bool first = boot();
            const bool second = boot();
            require(first == second && f.files.state.files.at("application.head") == before,
                    "policy-v7 repeated reader preserves selected checkpoint");
            if (second) require(f.runtime->applied_home_configuration_version() == 1 &&
                f.outbox->record_count() == 1 && f.state->identities() == 1,
                "policy-v7 exact selected policy and source inventory");
            std::cout << "GS148 READER " << name << " " << (second ? "READY" : "FAIL_CLOSED")
                      << " public=" << (second ? 1 : 0) << " identities=" << (second ? 1 : 0)
                      << " boots=2\n";
            return second ? 0 : 2;
        }
#endif
#if !defined(GS148_OLD_READER) && !defined(GS148_INTENT_STREAM_UNSUPPORTED)
        if (name == "intent-stream-selected") {
            const bool first = boot();
            const bool second = boot();
            require(first == second, "selected intent stream reader reboot classification");
            if (second) {
                const auto pending = f.runtime->pending_hub_rule_decisions(32);
                const auto source = first_event(1).key.str();
                require(f.outbox->record_count() == 1 && f.state->identities() == 1 &&
                        pending.size() == 1 && pending[0].source_event_key == source &&
                        pending[0].decision_id() == "morning-complete:" + source &&
                        pending[0].origin_home_id == "home" &&
                        pending[0].origin_hub_device_id == "hub" &&
                        pending[0].origin_ownership_epoch == 1,
                        "selected stream exact source authority and pending intent");
            }
            std::cout << "GS148 READER " << name << " "
                      << (second ? "READY" : "FAIL_CLOSED")
                      << " public=" << (second ? 1 : 0)
                      << " identities=" << (second ? 1 : 0) << " boots=2\n";
            return second ? 0 : 2;
        }
#endif
        if (name=="semantic-identity-root-selected") {
            const auto before=persisted_bytes(f);
            const bool first=boot();
            require(persisted_bytes(f)==before,
                    "first semantic root boot preserves every selected storage byte");
            const bool second=boot();
            require(persisted_bytes(f)==before && first==second,
                    "semantic root reboot classification and selected bytes remain stable");
            if (!second) {
                std::cout<<"GS148 READER semantic-identity-root-selected FAIL_CLOSED"
                         <<" public=0 identities=0 boots=2 byte_preservation=PASS\n";
                return 2;
            }
            const auto pending=f.runtime->pending_hub_rule_decisions(32);
            std::size_t selected_bodies=0;
            const auto count_body=[](void* opaque,std::uint64_t,const std::string&,
                    const gs::security::Bytes&) {
                ++*static_cast<std::size_t*>(opaque);return true;
            };
            require(f.outbox->for_each(count_body,&selected_bodies) &&
                    f.outbox->record_count()==1 && selected_bodies==0 && f.state->identities()==1 &&
                    f.state->semantic_selection_active() && pending.size()==1 &&
                    pending.front().source_event_key==first_event(1).key.str() &&
                    pending.front().origin_home_id=="home" &&
                    pending.front().origin_hub_device_id=="hub" &&
                    pending.front().origin_ownership_epoch==1,
                    "semantic identity-root reader restores exact input and result authority");
            require(persisted_bytes(f)==before,
                    "semantic identity-root reader preserves selected authenticated bytes");
            std::cout<<"GS148 READER semantic-identity-root-selected READY public=0 identities=1"
                     <<" pending=1 boots=2\n";
#ifndef GS148_OLD_READER
            if (continue_root) {
                const auto previous=pending.front();
                require(f.runtime->durable_admission_open(),"recovered root admission is open");
                f.rejoin();
                require(f.runtime->durable_admission_open(),"authenticated rejoin preserves admission");
                auto message=make_message(2);
                message.event_type=gs::EventKind::DoorClosed;
                message.sensor_type=gs::SensorType::Reed;
                message.location="bedroom";
                message.occurred_at=message.occurred_at.value()+60;
                message.monotonic_ms+=60000;
                const gs::hub::CloudAuthorityBinding authority{"home","hub",1};
                bool ingress_rejected=false;
                const auto result=f.send(message,174,nullptr,&ingress_rejected,&authority);
                if (!result || result->ack!=gs::AckClass::Durable || result->rule_signals.empty())
                    std::cerr<<"CONTINUE_ROOT result="<<bool(result)
                             <<" ingress_rejected="<<ingress_rejected
                             <<" admission_open="<<f.runtime->durable_admission_open()
                             <<" healthy="<<f.state->healthy()
                             <<" ack="<<(result?static_cast<int>(result->ack):-1)
                             <<" refusal="<<(result?static_cast<int>(result->refusal_stage):-1)
                             <<" signals="<<(result?result->rule_signals.size():0)<<'\n';
                require(result && result->ack==gs::AckClass::Durable &&
                        !result->rule_signals.empty(),
                        "current reader continues the recovered opening episode");
                const auto after=f.runtime->pending_hub_rule_decisions(32);
                const auto digest=pending_intent_digest(f);
                require(after.size()>pending.size() && boot() &&
                        pending_intent_digest(f)==digest,
                        "continued processing preserves exact pending ledger on restart");
                bool found=false,exact=false,completed=false;
                require(f.state->match_rule_intent(previous,found,exact,completed) &&
                        found && exact && !completed,
                        "earlier accepted result remains independently owed");
                bool raw=false;
                require(f.outbox->backend_completed(previous.source_event_key,raw) && !raw,
                        "continued processing does not fabricate raw receipt");
                std::cout<<"GS148 CONTINUE_ROOT PASS pending="<<after.size()
                         <<" digest="<<digest<<"\n";
            }
#endif
            return 0;
        }
        if (name == "semantic-gsi14-selected" || name == "semantic-candidate-selected" ||
            name == "semantic-compatible-upgrade") {
            const auto before = persisted_bytes(f);
            const bool first = boot();
            const bool second = boot();
            require(first == second, "semantic candidate reader classification is stable across restart");
#ifdef GS148_OLD_READER
            require(!second, "default-disabled historical reader rejects candidate state");
#else
            if (second) {
                const auto pending = f.runtime->pending_hub_rule_decisions(32);
                const bool upgraded=name=="semantic-compatible-upgrade";
                std::size_t selected_bodies=0;
                const auto count_body=[](void* opaque,std::uint64_t,const std::string&,
                        const gs::security::Bytes&) {
                    ++*static_cast<std::size_t*>(opaque);return true;
                };
                const bool body_inventory_read=f.outbox->for_each(count_body,&selected_bodies);
                if (f.outbox->record_count() != (upgraded?3U:1U) ||
                    f.state->identities() != (upgraded?2U:1U) ||
                    !f.state->semantic_selection_active() || pending.empty() ||
                    !body_inventory_read || selected_bodies!=(upgraded?0U:1U) ||
                    (upgraded && !f.state->semantic_identity_compaction_active()))
                    std::cerr << "GSI14_EXACT_INVENTORY records=" << f.outbox->record_count()
                              << " bodies=" << selected_bodies
                              << " identities=" << f.state->identities()
                              << " semantic=" << f.state->semantic_selection_active()
                              << " pending=" << pending.size() << '\n';
                require(f.outbox->record_count() == (upgraded?3U:1U) &&
                        f.state->identities() == (upgraded?2U:1U) &&
                        f.state->semantic_selection_active() && !pending.empty() &&
                        body_inventory_read && selected_bodies==(upgraded?0U:1U),
                        "compatible semantic reader restores exact input and pending-result inventory");
                for (const auto& intent : pending) {
                    const auto source_one=first_event(1).key.str();
                    const auto source_two=first_event(2).key.str();
                    const auto source_three=first_event(3).key.str();
                    require((intent.source_event_key == source_one ||
                            (upgraded && (intent.source_event_key==source_two ||
                                          intent.source_event_key==source_three))) &&
                            intent.origin_home_id == "home" &&
                            intent.origin_hub_device_id == "hub" &&
                            intent.origin_ownership_epoch == 1,
                            "compatible semantic reader restores exact result source and authority");
                }
                if(upgraded) {
                    for(std::uint64_t sequence=1;sequence<=3;++sequence) {
                        bool completed=true;
                        require(f.outbox->backend_completed(first_event(sequence).key.str(),completed) &&
                                !completed,
                                "GIC4 rollback state has no fabricated raw source receipt");
                    }
                }
                if(upgraded)
                    std::cout<<"GS148 READER semantic-compatible-upgrade READY public=0 identities=2"
                             <<" pending="<<pending.size()<<" pending_digest="
                             <<pending_intent_digest(f)<<" boots=2\n";
            } else {
                require(persisted_bytes(f) == before,
                        "default-disabled semantic reader rejects before persistent mutation");
            }
#endif
            if (!second)
                require(persisted_bytes(f) == before,
                        "incompatible semantic reader rejects before persistent mutation");
#if defined(GS148_OLD_READER)
            constexpr std::size_t pending_count = 0;
#else
            const auto pending_count = second
                ? f.runtime->pending_hub_rule_decisions(32).size() : 0;
#endif
            if(name!="semantic-compatible-upgrade")
                std::cout << "GS148 READER " << name << " "
                          << (second ? "READY" : "FAIL_CLOSED")
                          << " public=" << (second ? f.outbox->record_count() : 0)
                          << " identities=" << (second ? f.state->identities() : 0)
                          << " pending=" << pending_count
                          << " boots=2\n";
            return second ? 0 : 2;
        }
        if(name=="legacy-819" || name=="legacy-819-bad-head" || name=="legacy-819-v5") {
            using namespace gs::hub::storage;
            bool ready=false;
            const auto before=persisted_bytes(f);
            const auto recover=[&] {
                DurableEventOutbox reader(f.files,f.crypto,f.key);
                ready=reader.recover()==OutboxRecovery::Ready;
                require(persisted_bytes(f)==before,"F09 stable raw 819 snapshot preserves bytes");
                if (!ready) return false;
                require(reader.record_count()==819 && reader.backend_completed_count()==1,
                        "F09 exact 819 count");
                std::map<std::string, Bytes> selected_payloads;
                require(reader.for_each([](void* context, std::uint64_t ordinal,
                                           const std::string& key,
                                           const Bytes& payload) {
                    auto& ledger = *static_cast<std::map<std::string, Bytes>*>(context);
                    return ordinal == ledger.size() + 1U &&
                        ledger.emplace(key, payload).second;
                }, &selected_payloads) && selected_payloads.size() == 819,
                        "F09 exact selected 819 payload ledger");
                for(unsigned n=1;n<=819;++n) {
                    const auto event=first_event(n);
                    Bytes payload;
                    bool found=false,completed=false;
                    require(gs::hub::HubJournal::encode_event_payload(event,payload) &&
                            reader.contains(event.key.str(),found)==IdentityLookup::Found && found &&
                            selected_payloads.at(event.key.str()) == payload &&
                            reader.backend_completed(event.key.str(),completed) && completed==(n==1),
                            "F09 819 exact identity, payload and completion obligation");
                }
                return true;
            };
            bool first_ready=false;
            for(unsigned i=0;i<2;++i) {
#ifndef GS148_OLD_READER
                if(transition) (void)transition_recover(f,recover);
                else
#endif
                    (void)recover();
                if(i==0) first_ready=ready;
                else require(first_ready==ready,"F09 raw 819 reboot classification idempotent");
            }
            std::cout<<"GS148 READER "<<name<<" "<<(ready?"READY":"FAIL_CLOSED")
                <<" public="<<(ready?819:0)<<" identities="<<(ready?819:0)<<" boots=2\n";
            return ready?0:2;
        }
        if(name=="fd06-v4-eligible") {
            // Qualify the persisted outbox format directly. The fixture's
            // synthetic retirement proof is not a product owner qualification.
            for(unsigned boot=0;boot<2;++boot) {
                DurableEventOutbox reader(f.files,f.crypto,f.key);
                // record_count() is the published ordinal, including retired
                // ordinals. Verify the three retained identities separately.
                const auto recover=[&]{return reader.recover()==OutboxRecovery::Ready;};
                bool ready;
#ifndef GS148_OLD_READER
                if(transition) ready=transition_recover(f,recover);
                else
#endif
                    ready=recover();
                require(ready && reader.record_count()==4 &&
                        reader.backend_completed_count()==2, "F09 v4 exact retained inventory");
                for(unsigned n=1;n<=4;++n) {
                    bool retained=false,done=false;
                    const auto key=first_event(n).key.str();
                    const auto lookup=reader.contains(key,retained);
                    require(lookup==(n==1 ? gs::hub::storage::IdentityLookup::Missing : gs::hub::storage::IdentityLookup::Found) &&
                            retained==(n!=1), "F09 v4 exact retained identity");
                    if(retained) require(reader.backend_completed(key,done) && done==(n==2 || n==3),
                                         "F09 v4 exact completion obligation");
                }
            }
            std::cout<<"GS148 READER "<<name<<" READY retained=3 completed=2 boots=2\n";
            return 0;
        }
        const bool repaired=name=="fd06-repaired" || name=="fd06-repaired-later" || v5_state(name);
        const auto source_state=f.files.state.files;
        Bytes selected_root, selected_head;
        bool root_found=false, head_found=false;
        if(v5_state(name))
            require(f.files.read_lifecycle_root(selected_root,root_found) && root_found &&
                    f.files.read_completion_publication(selected_head,head_found) && head_found,
                    "v5 source roots captured before reader boot");
        const bool first=boot();
        if (name=="fd06-v5-cut-before") {
            Bytes root,head; bool has_root=false,has_head=false;
            require(f.files.read_lifecycle_root(root,has_root) && f.files.read_completion_publication(head,has_head),"first boot roots");
            std::cerr<<"lifecycle root changed="<<(root!=selected_root)<<" completion head changed="<<(head!=selected_head)<<"\n";
            const auto generation=[](const Bytes& data, std::size_t offset) {
                require(offset+8<=data.size(),"complete generation field");
                std::uint64_t value=0;
                for(unsigned i=0;i<8;++i) value=(value<<8)|data[offset+i];
                return value;
            };
            for(const Bytes* value:{&selected_root,&root}) {
                std::cerr<<"format="<<unsigned(value->at(4))
                         <<" generation="<<generation(*value,8)
                         <<" checkpoint="<<generation(*value,24)
                         <<" report_generation="<<generation(*value,32)
                         <<" bank="<<unsigned(value->at(116))
                         <<" reset_pending="<<unsigned(value->at(6))<<"\n";
            }
            std::cerr<<"completion_generation="<<generation(head,48)
                     <<" receipt_ordinal="<<generation(head,8)<<"\n";
            for (const auto& entry:source_state) {
                const auto found=f.files.state.files.find(entry.first);
                if (found==f.files.state.files.end())
                    std::cerr<<"first boot removed "<<entry.first<<"\n";
                else if (found->second!=entry.second)
                    std::cerr<<"first boot changed "<<entry.first<<"\n";
            }
            for (const auto& entry:f.files.state.files)
                if (!source_state.count(entry.first))
                    std::cerr<<"first boot created "<<entry.first<<"\n";
        }
        const bool second=boot();
        if (first!=second)
            std::cerr<<"recovery readiness first="<<first<<" second="<<second<<"\n";
        require(first==second,"reader reboot classification idempotent");
        if (repaired) {
            unsigned archives=0;
            for (const auto& entry:source_state) {
                if (entry.first.rfind("overlap.",0)!=0) continue;
                ++archives;
                const auto actual=f.files.state.files.find(entry.first);
                require(actual!=f.files.state.files.end() && actual->second==entry.second,
                        "FD06 historical reader preserves source archive");
            }
            require(archives==1,"FD06 exactly one preserved source archive");
            if (second) {
                for (unsigned n=1;n<=4;++n) {
                    bool done=false;
                    require(f.outbox->backend_completed(first_event(n).key.str(),done) &&
                            done==(n==1 || n==3 || (later_receipt_state(name) && n==2)),
                            "FD06 historical reader exact completion set");
                }
            } else {
                require(!f.runtime || !f.runtime->durable_admission_open(),"FD06 historical reader fails closed");
                if(v5_state(name)) {
                    Bytes observed;bool found=false;
                    require(f.files.read_lifecycle_root(observed,found) && found && observed==selected_root &&
                            f.files.read_completion_publication(observed,found) && found && observed==selected_head,
                            "unsupported reader preserves selected v5 root and completion publication");
                }
            }
            std::cout<<"FD06 archive_preserved=1 obligations="<<(second?"EXACT":"CLOSED")<<'\n';
        }
        std::cout<<"GS148 READER "<<argv[2]<<" "<<(second?"READY":"FAIL_CLOSED")
            <<" public="<<(second?f.outbox->record_count():0)<<" identities="<<(second?f.state->identities():0)<<" boots=2\n";
        return second?0:2;
    } catch(const std::exception& error) {std::cerr<<"reader fixture FAIL: "<<error.what()<<'\n';return 1;}
}
