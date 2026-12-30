#include "firmware/node/storage/node_flash_journal.hpp"
#include "firmware/node/runtime/node_runtime.hpp"
#include "firmware/node/storage/node_recovery_persistence.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <set>
#include <chrono>
using namespace gs;
using namespace gs::node;
using security::Bytes;
namespace {
void require(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
struct Banks : NodeJournalBanks {
    std::vector<std::uint8_t> data[2];
    std::uint32_t capacity;
    bool fail_append=false,fail_sync=false;
    bool partial_erase_once=false;
    std::optional<std::size_t> erase_prefix_once;
    std::size_t partial_append_once=0;
    explicit Banks(std::uint32_t bytes):capacity(bytes) {}
    std::uint32_t bank_capacity() const override {return capacity;}
    bool read(std::uint8_t bank,std::uint32_t offset,std::uint8_t* out,std::size_t bytes) override {
        if(bank>1 || offset>data[bank].size() || bytes>data[bank].size()-offset)return false;
        std::copy_n(data[bank].begin()+offset,bytes,out);return true;
    }
    bool append(std::uint8_t bank,std::uint32_t offset,const Bytes& bytes) override {
        if(bank>1 || offset!=data[bank].size() || bytes.size()>capacity-offset)return false;
        if(partial_append_once!=0) {
            const auto count=std::min(partial_append_once,bytes.size());
            data[bank].insert(data[bank].end(),bytes.begin(),bytes.begin()+count);
            partial_append_once=0;
            return false;
        }
        if(fail_append)return false;
        data[bank].insert(data[bank].end(),bytes.begin(),bytes.end());return true;
    }
    bool sync(std::uint8_t) override {return !fail_sync;}
    bool erase(std::uint8_t bank) override {
        if(erase_prefix_once) {
            std::fill_n(data[bank].begin(),std::min(*erase_prefix_once,data[bank].size()),0xff);
            erase_prefix_once.reset();
            return false;
        }
        if(partial_erase_once) {
            partial_erase_once=false;
            const auto count=data[bank].size()/2;
            data[bank].erase(data[bank].begin(),data[bank].begin()+count);
            return false;
        }
        data[bank].clear();return true;
    }
    bool empty(std::uint8_t bank,bool& result) override {result=data[bank].empty();return true;}
};
struct RootStore : security::SecurityBlobStore {
    Bytes data; bool fail=false,late=false,fail_next_read=false,fail_read_after_write=false;
    bool fail_next_write=false;
    bool read(Bytes& out,bool& found) override {
        if(fail_next_read) {fail_next_read=false;out.clear();found=false;return false;}
        out=data;found=!data.empty();return true;
    }
    bool write(const Bytes& value) override {
        if(fail)return false;
        if(fail_next_write) {fail_next_write=false;return false;}
        data=value;
        if(fail_read_after_write) {fail_read_after_write=false;fail_next_read=true;}
        return !late;
    }
};
DomainEvent event(std::uint64_t seq,EventKind kind=EventKind::Motion) {
    return {{"node",7,seq},kind,"room",static_cast<Milliseconds>(seq*1000),
            static_cast<EpochSeconds>(seq),static_cast<EpochSeconds>(seq),0,3800,false};
}
void campaign(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    Banks banks(256*1024);RootStore roots;
    NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
    require(journal.initialize_empty(),"initialize fresh journal");
    NodeRuntime runtime("node",7,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
    for(unsigned i=0;i<804;++i)
        require(runtime.record(EventKind::Motion,"room",i*1000,i).has_value(),"804 skew witness admission");
    require(runtime.persisted()==804 && runtime.pending()<16 && journal.size()==804,"bounded TX independent inventory");
    require(journal.index_bytes()<=1024*32,"bounded numeric index");
    const auto selected=roots.data;
    auto conflict=event(1);conflict.location="conflict";
    require(!journal.append(conflict) && roots.data==selected,"conflicting retry cannot publish");
    std::size_t drained=0;
    while(runtime.pending()) {
        auto key=runtime.oldest_pending_key();require(key.has_value(),"pending key");
        require(!runtime.acknowledge(*key,AckClass::ReceivedVolatile),"volatile ACK cannot retire business inventory");
        require(runtime.acknowledge(*key,AckClass::Durable,1000000),"durable ACK/refill");++drained;
    }
    require(drained==804 && journal.size()==0,"exact full drain");
    require(journal.compact() && journal.selected_bytes()==0,"physical bank reclamation");
    require(!journal.append(event(1)),"retired replay rejected after compaction");
    NodeFlashJournal recovered(crypto,banks,roots,key,"home","hub","node");
    require(recovered.recover() && recovered.size()==0 && !recovered.append(event(1)),"replay fence survives restart");
    for(unsigned i=805;i<825;++i)require(recovered.append(event(i)),"reusable admission after GC");
    require(recovered.compact(),"live copy compaction");
    NodeFlashJournal remount(crypto,banks,roots,key,"home","hub","node");
    require(remount.recover() && remount.size()==20,"live records recover after compact");
    DomainEvent first;require(remount.read_at(0,first) && first.key.sequence==805,"exact chronological record");
    std::cout<<"journal skew=804 drained="<<drained<<" index_bytes="<<journal.index_bytes()
             <<" live_after_refill="<<remount.size()<<" selected_bytes="<<remount.selected_bytes()<<'\n';
}
void capacity_profiles(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    for (const auto bank_bytes : {64U*1024,128U*1024,184U*1024,188U*1024,192U*1024,256U*1024}) {
        Banks banks(bank_bytes); RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"profile initialize");
        unsigned accepted=0;
        for (unsigned i=1;i<=1024;++i) {
            auto observation=event(i,i<=819 ? EventKind::MotionSummary : EventKind::DoorOpen);
            observation.location=std::string(24,'x');
            if(i<=819) observation.motion_aggregate=DomainEvent::MotionAggregate{2,
                static_cast<Milliseconds>(i*1000),static_cast<Milliseconds>(i*1000+10)};
            if(!journal.append(observation)) break;
            ++accepted;
        }
        std::cout<<"capacity bank_bytes="<<bank_bytes<<" total_extent_bytes="<<2*bank_bytes
                 <<" accepted="<<accepted<<" selected_bytes="<<journal.selected_bytes()
                 <<" retirement_reserve="<<47*journal.size()<<" index_bytes="<<journal.index_bytes()<<'\n';
        if(bank_bytes>=188U*1024)require(accepted==1024,"1024 exact max-wire-location workload");
        NodeFlashJournal recovered(crypto,banks,roots,key,"home","hub","node");
        require(recovered.recover() && recovered.size()==accepted,"pressure restart exact population");
        NodeRuntimeRecoveryState metadata;
        require(recovered.load_metadata(metadata),"load bounded metadata");
        NodeRuntime reboot("node",8,1024,16,NodeInventoryMode::FlashJournalCandidate,&recovered);
        require(reboot.restore_flash_inventory(metadata,100) && reboot.persisted()==accepted &&
                reboot.pending()<=16,"streaming runtime restart/refill");
        require(recovered.save_metadata(reboot.recovery_metadata()),"selected boot/report metadata");
        for(unsigned i=0;i<accepted;++i) {
            auto key=reboot.oldest_pending_key();require(key.has_value(),"pressure drain retains TX work");
            require(reboot.acknowledge(*key,AckClass::Durable,200),"completion reserve permits full exact drain");
        }
        require(recovered.size()==0 && recovered.compact(),"pressure drain reusable extents");
    }
}
void duration_workload(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    const unsigned populations[]{804,284,284,283,283,282};
    std::size_t total=0;
    const auto started=std::chrono::steady_clock::now();
    for (unsigned source=0;source<6;++source) {
        const auto node="source-"+std::to_string(source);
        Banks banks(256*1024); RootStore roots;
        NodeFlashJournal first(crypto,banks,roots,key,"home","hub",node);
        require(first.initialize_empty(),"duration initialize");
        NodeRuntime earlier(node,7,1024,16,NodeInventoryMode::FlashJournalCandidate,&first);
        std::set<EventKey> accepted,completed;
        for(unsigned i=0;i<20;++i) {
            auto id=earlier.record(EventKind::Motion,"room",i*1000,1000+i);
            require(id.has_value(),"earlier outage admission");accepted.insert(*id);
        }
        for(unsigned i=0;i<10;++i) {
            auto id=earlier.oldest_pending_key();require(id.has_value(),"partial earlier drain");
            require(earlier.acknowledge(*id,AckClass::Durable,100000),"earlier exact ACK");
            completed.insert(*id);
        }
        require(first.save_metadata(earlier.recovery_metadata()),"earlier runtime metadata");
        NodeFlashJournal second(crypto,banks,roots,key,"home","hub",node);
        NodeRuntimeRecoveryState metadata;
        require(second.recover() && second.load_metadata(metadata),"duration restart");
        NodeRuntime outage(node,8,1024,16,NodeInventoryMode::FlashJournalCandidate,&second);
        require(outage.restore_flash_inventory(metadata,0),"duration inventory refill");
        const unsigned burst_size=10;
        const unsigned burst_count=(populations[source]+burst_size-1)/burst_size;
        for(unsigned i=0;i<populations[source];++i) {
            const auto burst=i/burst_size;
            const auto within_burst=i%burst_size;
            const auto at=static_cast<Milliseconds>(
                108000000ULL*burst/burst_count+within_burst*1000ULL);
            auto id=outage.record(EventKind::Motion,"room",at,100000+at/1000);
            require(id.has_value(),"30h outage skew admission"); accepted.insert(*id);
        }
        require(second.save_metadata(outage.recovery_metadata()),"30h selected runtime metadata");
        NodeFlashJournal recovered(crypto,banks,roots,key,"home","hub",node);
        require(recovered.recover() && recovered.load_metadata(metadata),"30h recovered roots");
        NodeRuntime draining(node,9,1024,16,NodeInventoryMode::FlashJournalCandidate,&recovered);
        require(draining.restore_flash_inventory(metadata,0),"30h restored TX");
        unsigned arrivals=0,drained=0;
        while(draining.pending()) {
            const auto id=draining.oldest_pending_key(); require(id.has_value(),"drain progress");
            draining.transport_result(*id,true,drained*1000);
            require(!draining.acknowledge(*id,AckClass::ReceivedVolatile),"MAC and volatile ACK preserve durable inventory");
            require(draining.acknowledge(*id,AckClass::Durable,drained*1000),"duration exact ACK");
            require(completed.insert(*id).second,"no duplicate accepted logical completion");
            require(!draining.acknowledge(*id,AckClass::Durable,drained*1000),"duplicate ACK no second retirement");
            ++drained;
            if(arrivals<12 && drained%10==0) {
                auto fresh=draining.record(arrivals%3 ? EventKind::Motion : EventKind::DoorOpen,
                    "room",drained*1000,300000+drained);
                require(fresh.has_value(),"continuing arrivals during drain");
                accepted.insert(*fresh);++arrivals;
            }
        }
        require(accepted.size()==completed.size() && std::equal(accepted.begin(),accepted.end(),completed.begin(),
            [](const EventKey& a,const EventKey& b){return a.str()==b.str();}) && recovered.size()==0 && recovered.compact(),"exact duration accepted ledger reconciliation");
        require(draining.recovery_metadata().retained.empty(),"bounded metadata carries no full inventory payloads");
        total+=accepted.size();
    }
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"duration nodes=6 simulated_outage_ms=108000000 ordinary_inputs=2220 earlier_inputs=120"
             <<" burst_size=10 genuine_carry_in=60 continuing_inputs=72 reconciled="<<total
             <<" elapsed_host_ms="<<elapsed<<" physical_retention=NOT_QUALIFIED\n";
}
void retirement_and_copy_cuts(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    Banks banks(256*1024); RootStore roots;
    NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
    require(journal.initialize_empty(),"retirement cut initialize");
    NodeRuntime runtime("node",7,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
    auto id=runtime.record(EventKind::Motion,"room",100,100);
    require(id.has_value(),"retirement cut accepted input");
    const auto before=roots.data;roots.fail=true;
    require(!runtime.acknowledge(*id,AckClass::Durable) && runtime.has_pending_key(*id) &&
            roots.data==before,"failed durable retirement retains original TX obligation");
    roots.fail=false;
    NodeFlashJournal reboot(crypto,banks,roots,key,"home","hub","node");
    require(reboot.recover() && reboot.contains(*id),"failed retirement survives restart");
    roots.fail=true;
    require(!reboot.compact() && roots.data==before,"copy publication cut preserves previous selection");
    roots.fail=false;
    NodeFlashJournal after_copy(crypto,banks,roots,key,"home","hub","node");
    require(after_copy.recover() && after_copy.contains(*id) && after_copy.compact(),"recover after copy publication cut");
    banks.fail_sync=true;
    require(!after_copy.append(event(2)) && !after_copy.healthy(),"sync failure cannot accept input");
    banks.fail_sync=false;
    NodeFlashJournal after_sync(crypto,banks,roots,key,"home","hub","node");
    require(after_sync.recover() && after_sync.size()==1 && after_sync.append(event(2)),"sync cut recovery discards unselected tail safely");
    RootStore incompatible; incompatible.data={'G','S','N','R',5};
    NodeRecoveryRepository old_reader(crypto,incompatible,key,"home","hub","node");
    const auto marker=incompatible.data;
    require(old_reader.load().status==NodeRecoveryLoadStatus::Corrupt && incompatible.data==marker,
            "v3 reader rejects journal marker before mutation");
    Banks orphaned(256*1024);RootStore absent;
    orphaned.data[0]={1,2,3};
    NodeFlashJournal missing(crypto,orphaned,absent,key,"home","hub","node");
    require(!missing.recover() && !missing.initialize_empty() && orphaned.data[0]==Bytes({1,2,3}),
            "missing root never permits erasing nonempty extents");
}
void transient_storage_recovery(host::security::OpenSslCommissioningCrypto& crypto,
                                const security::Key32& key) {
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"transient ACK initialize");
        NodeRuntime runtime("node",7,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
        auto id=runtime.record(EventKind::Motion,"room",100,100);
        require(id.has_value() && runtime.pending()==1,"transient ACK retained input");
        roots.fail_next_read=true;
        require(runtime.acknowledge(*id,AckClass::Durable,200),
                "selected-root read fault recovers and retries exact Durable ACK");
        require(journal.healthy() && journal.size()==0 && runtime.pending()==0 &&
                runtime.stats().durable_acks==1,"ACK recovery releases only selected result");
    }
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"retryable ACK publication initialize");
        NodeRuntime runtime("node",8,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
        auto id=runtime.record(EventKind::Motion,"room",250,250);
        require(id.has_value(),"retryable ACK publication input retained");
        roots.fail_next_write=true;
        require(runtime.acknowledge(*id,AckClass::Durable,275),
                "one failed retirement publication is selected again and retried");
        require(journal.healthy() && journal.size()==0 && runtime.pending()==0 &&
                runtime.stats().durable_acks==1,"retryable ACK publication retires exactly once");
    }
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"lost ACK response initialize");
        NodeRuntime runtime("node",10,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
        auto id=runtime.record(EventKind::DoorOpen,"hall",350,350);
        require(id.has_value(),"lost ACK response input retained");
        roots.late=true;
        require(runtime.acknowledge(*id,AckClass::Durable,375),
                "root-committed ACK with lost API reply recovers exact retirement");
        require(journal.healthy() && journal.size()==0 && runtime.pending()==0 &&
                runtime.stats().durable_acks==1,"lost ACK response does not replay or double count");
    }
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"partial append initialize");
        NodeRuntime runtime("node",9,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
        banks.partial_append_once=19;
        auto id=runtime.record(EventKind::Motion,"room",300,300);
        require(id.has_value() && id->sequence==1,
                "partial frame program recovers and retries the same identity");
        require(journal.healthy() && journal.size()==1 && runtime.pending()==1 &&
                runtime.next_sequence()==2,"partial frame leaves one accepted obligation");
        DomainEvent selected;
        require(journal.read_at(0,selected) && selected.key.str()==id->str() &&
                selected.monotonic_ms==300,"partial append retry preserves exact payload");
    }
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(),"lost publication initialize");
        NodeRuntime runtime("node",11,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
        roots.fail_read_after_write=true;
        auto id=runtime.record(EventKind::DoorOpen,"hall",400,400);
        require(id.has_value() && id->sequence==1,
                "lost root readback recovers exact committed admission");
        require(journal.size()==1 && runtime.persisted()==1 && runtime.pending()==1 &&
                runtime.next_sequence()==2,"lost response has one logical queue entry");
    }
    {
        Banks banks(64*1024);RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty() && journal.append(event(1)),
                "partial erase fixture selected root");
        banks.data[1]={0,0,0,0,0,0,0,0};
        const auto selected_root=roots.data;
        banks.partial_erase_once=true;
        require(!journal.compact() && roots.data==selected_root,
                "partial inactive-bank erase leaves selected root intact");
        NodeFlashJournal remount(crypto,banks,roots,key,"home","hub","node");
        require(remount.recover() && remount.size()==1 && remount.compact() &&
                remount.size()==1,"recovery retries erase before publishing replacement");
    }
    std::cout<<"transient storage recovery=PASS ack_retry=PASS lost_ack_reply=PASS "
             <<"partial_append=PASS lost_root_readback=PASS partial_erase=PASS\n";
}
void offline_summary(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    Banks banks(256*1024); RootStore roots;
    NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
    require(journal.initialize_empty(),"offline summary initialize");
    NodeRuntime runtime("node",7,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
    runtime.set_outage_profile(true,0);
    for(unsigned i=0;i<16;++i)
        require(runtime.record(EventKind::DoorOpen,"hall",i*1000,0).has_value(),"fill bounded TX including important reserve");
    // Episode closure itself remains covered by the portable activity tests.
    // This fixture starts with its closed, immutable summary and qualifies
    // the journal/TX/restart boundary without duplicating the episode engine.
    const DomainEvent::MotionAggregate summary{2,21000,22000};
    const auto id=runtime.record(EventKind::MotionSummary,"hall",
        summary.last_ms,0,86400,0,false,SensorType::Pir,0,summary);
    require(id.has_value() && runtime.pending()==16 && runtime.persisted()==17,
        "offline summary durable behind full bounded TX window");
    require(journal.save_metadata(runtime.recovery_metadata()),"commit summary recovery metadata");
    NodeFlashJournal reboot(crypto,banks,roots,key,"home","hub","node");
    require(reboot.recover() && reboot.size()==17,"closed outage summary survives restart");
    DomainEvent selected;
    require(reboot.read_at(16,selected) && selected.key.str()==id->str() &&
        selected.occurred_at==0 && selected.uncertainty_s==86400 &&
        selected.motion_aggregate && selected.motion_aggregate->additional_count==2 &&
        selected.motion_aggregate->first_ms==21000 && selected.motion_aggregate->last_ms==22000,
        "summary preserves exact identity unknown epoch and original aggregate endpoints");
    std::cout<<"OFFLINE_SUMMARY PASS retained=17 tx=16 original_time=UNKNOWN\n";
}
void byte_cuts(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    Banks measured(256*1024); RootStore measured_roots;
    NodeFlashJournal sizing(crypto,measured,measured_roots,key,"home","hub","node");
    require(sizing.initialize_empty() && sizing.append(event(1)),"byte cut sizing");
    const auto first_bytes=sizing.selected_bytes();
    require(sizing.append(event(2)),"byte cut append sizing");
    const auto append_bytes=sizing.selected_bytes()-first_bytes;
    const auto before_retire=sizing.selected_bytes();
    require(sizing.retire(event(1).key,AckClass::Durable),"byte cut retirement sizing");
    const auto retire_bytes=sizing.selected_bytes()-before_retire;
    std::size_t tested=0;
    for(const bool retirement : {false,true}) {
        const auto limit=retirement ? retire_bytes : append_bytes;
        for(std::size_t prefix=0;prefix<limit;++prefix) {
            Banks banks(256*1024); RootStore roots;
            NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
            require(journal.initialize_empty() && journal.append(event(1)),"byte cut initialize");
            const auto root_before=roots.data;
            banks.fail_append=prefix==0;
            banks.partial_append_once=prefix;
            const bool accepted=retirement ? journal.retire(event(1).key,AckClass::Durable)
                                           : journal.append(event(2));
            require(!accepted && roots.data==root_before,"every incomplete frame preserves selected root");
            banks.fail_append=false;
            NodeFlashJournal reboot(crypto,banks,roots,key,"home","hub","node");
            require(reboot.recover() && reboot.size()==1 && reboot.contains(event(1).key),
                    "torn frame recovery preserves prior exact obligation");
            require(retirement ? reboot.retire(event(1).key,AckClass::Durable)
                               : reboot.append(event(2)),"retry safely reclaims unselected torn tail");
            NodeFlashJournal final(crypto,banks,roots,key,"home","hub","node");
            require(final.recover() && final.size()==(retirement ? 0U : 2U),
                    "torn frame retry publishes exact final inventory");
            ++tested;
        }
    }
    std::size_t erase_cuts=0;
    for(std::size_t prefix=0;prefix<=first_bytes;++prefix) {
        Banks banks(256*1024); RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty() && journal.append(event(1)) && journal.compact(),
                "erase cut keeps occupied previous bank");
        const auto root_before=roots.data;
        banks.erase_prefix_once=prefix;
        require(!journal.compact() && roots.data==root_before,
                "interrupted inactive erase cannot publish new selection");
        NodeFlashJournal reboot(crypto,banks,roots,key,"home","hub","node");
        require(reboot.recover() && reboot.size()==1 && reboot.contains(event(1).key) &&
                reboot.compact(),"erase cut preserves selected data and permits safe reuse");
        ++erase_cuts;
    }
    std::cout<<"BYTE_CUTS PASS append_bytes="<<append_bytes<<" retirement_bytes="
             <<retire_bytes<<" interrupted_prefixes="<<tested
             <<" occupied_erase_prefixes="<<erase_cuts<<'\n';
}
void cuts(host::security::OpenSslCommissioningCrypto& crypto,const security::Key32& key) {
    Banks banks(128*1024);RootStore roots;
    NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
    require(journal.initialize_empty() && journal.append(event(1)),"cut fixture");
    roots.fail=true;
    require(!journal.append(event(2)) && !journal.healthy(),"failed selection faults owner");
    roots.fail=false;
    NodeFlashJournal reboot(crypto,banks,roots,key,"home","hub","node");
    require(reboot.recover() && reboot.size()==1,"unselected append not accepted after restart");
    require(reboot.compact() && reboot.append(event(2)),"discard unselected tail through verified copy");
    roots.late=true;
    require(reboot.append(event(3)),"lost publication response resolved by exact readback");

    // A stale instance must not erase the bank selected by a successor owner.
    NodeFlashJournal stale(crypto,banks,roots,key,"home","hub","node");
    require(stale.recover(),"stale owner fixture");
    require(reboot.append(event(4)),"successor publication");
    const auto successor_root=roots.data;
    require(!stale.compact() && roots.data==successor_root,"stale root cannot reclaim selected state");
    NodeFlashJournal wrong(crypto,banks,roots,key,"other-home","hub","node");
    require(!wrong.recover(),"authority mismatch rejected");
    const auto selected=roots.data;roots.data.back()^=1;
    NodeFlashJournal tampered(crypto,banks,roots,key,"home","hub","node");
    require(!tampered.recover(),"tampered selected root rejected");roots.data=selected;
    for(auto& bank:banks.data)if(!bank.empty())bank.back()^=1;
    NodeFlashJournal damaged(crypto,banks,roots,key,"home","hub","node");
    require(!damaged.recover(),"selected ciphertext corruption rejected");
}
}
int main(int argc,char** argv){try{
    if(argc>2) return 2;
    host::security::OpenSslCommissioningCrypto crypto;security::Key32 key{};key.fill(7);
    if(argc==2) {
        if(std::string(argv[1])=="offline-summary") offline_summary(crypto,key);
        else if(std::string(argv[1])=="byte-cuts") byte_cuts(crypto,key);
        else if(std::string(argv[1])=="duration-30h") duration_workload(crypto,key);
        else return 2;
    } else {
        campaign(crypto,key);capacity_profiles(crypto,key);duration_workload(crypto,key);retirement_and_copy_cuts(crypto,key);transient_storage_recovery(crypto,key);cuts(crypto,key);offline_summary(crypto,key);byte_cuts(crypto,key);
    }
    std::cout<<"NODE FLASH JOURNAL PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<"NODE FLASH JOURNAL FAIL "<<e.what()<<'\n';return 1;}}
