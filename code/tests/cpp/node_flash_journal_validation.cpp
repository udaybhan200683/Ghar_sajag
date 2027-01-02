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
    unsigned fail_reads_after_write=0, pending_read_failures=0;
    bool read(Bytes& out,bool& found) override {
        if(pending_read_failures) {--pending_read_failures;return false;}
        if(fail_next_read) {fail_next_read=false;out.clear();found=false;return false;}
        out=data;found=!data.empty();return true;
    }
    bool write(const Bytes& value) override {
        if(fail)return false;
        if(fail_next_write) {fail_next_write=false;return false;}
        data=value;
        pending_read_failures=fail_reads_after_write;fail_reads_after_write=0;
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
void deferred_publication_owner_recovery(host::security::OpenSslCommissioningCrypto& crypto,
                                         const security::Key32& key) {
    Banks banks(196608);RootStore roots;
    NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node",1024,true);
    require(journal.initialize_empty(),"deferred owner initialize");
    NodeRuntime owner("node",7,1024,16,NodeInventoryMode::FlashJournalCandidate,&journal);
    roots.fail_reads_after_write=2;
    require(!owner.record(EventKind::Motion,"hall",100,100) && !journal.healthy(),
            "lost publication plus failed immediate readback freezes uncertain admission");
    require(owner.recover_flash_inventory(1000) && owner.has_pending_key(EventKey{"node",7,1}),
            "owner maintenance recovers original accepted key without new motion");
    const auto next=owner.record(EventKind::DoorOpen,"hall",2000,2000);
    require(next && next->sequence==2 && owner.persisted()==2 && owner.pending()==2,
            "deferred recovery synchronizes durable highwater without reusing or skipping sequence");
    require(owner.acknowledge(EventKey{"node",7,1},AckClass::Durable,3000),
            "original recovered identity retires only on exact durable ACK");
    std::cout<<"DEFERRED_PUBLICATION_OWNER_RECOVERY PASS\n";
}

void journal_activity_checkpoint(host::security::OpenSslCommissioningCrypto& crypto,
                                 const security::Key32& key) {
    deferred_publication_owner_recovery(crypto,key);
    Banks banks(196608); RootStore roots;
    NodeFlashJournal legacy(crypto,banks,roots,key,"home","hub","node");
    require(legacy.initialize_empty(),"legacy checkpoint setup");
    NodeRuntimeRecoveryState metadata;
    metadata.node_id="node"; metadata.prior_boot_session=7;
    metadata.report_generation=1;
    activity::ActivityEpisode::Checkpoint cp;
    cp.room="private-room"; cp.started_ms=100; cp.first_repeat_ms=200;
    cp.last_ms=500; cp.repeats=4; cp.source_generation=7;
    cp.first_motion_sequence=1; cp.policy=ActivityPolicyBinding{12,60};
    metadata.activity_episode=cp;
    const auto original=roots.data;
    require(!legacy.save_metadata(metadata) && roots.data==original,
            "legacy journal must refuse unsupported activity instead of silently losing it");
    NodeFlashJournal writer(crypto,banks,roots,key,"home","hub","node",1024,true);
    require(writer.recover(),"candidate reader accepts unchanged legacy root before publication");
    auto first=event(1); first.activity_episode=ActivityEpisodeBinding{7,1,cp.policy};
    require(writer.append(first) && writer.save_metadata(metadata),"journal checkpoint publication");
    const auto selected=roots.data;
    const auto root_bytes=selected.size();
    const Bytes room(cp.room.begin(),cp.room.end());
    require(std::search(selected.begin(),selected.end(),room.begin(),room.end())==selected.end(),
            "root checkpoint preserves room confidentiality");
    NodeFlashJournal old_reader(crypto,banks,roots,key,"home","hub","node");
    require(!old_reader.recover() && roots.data==selected,
            "legacy reader refuses extended root without overwriting obligations");
    NodeFlashJournal reopened(crypto,banks,roots,key,"home","hub","node",1024,true);
    NodeRuntimeRecoveryState loaded;
    require(reopened.recover() && reopened.load_metadata(loaded) && loaded.activity_episode &&
            loaded.activity_episode->source_generation==7 && loaded.activity_episode->repeats==4 &&
            loaded.activity_episode->last_ms==500 && loaded.activity_episode->policy->version==12,
            "encrypted journal root retains complete activity provenance");
    NodeRuntime runtime("node",8,1024,16,NodeInventoryMode::FlashJournalCandidate,&reopened);
    require(runtime.restore_flash_inventory(loaded,0) && runtime.activity_episode_checkpoint() &&
            runtime.activity_episode_checkpoint()->first_motion_sequence==1,
            "actual flash runtime restoration retains checkpoint alongside full inventory");
    require(reopened.compact() && reopened.load_metadata(loaded) &&
            loaded.activity_episode->repeats==4,"compaction preserves root checkpoint");
    metadata.activity_episode->repeats=5; metadata.activity_episode->last_ms=600;
    roots.fail_next_write=true;
    require(!reopened.save_metadata(metadata),"failed checkpoint publication is not success");
    require(reopened.recover() && reopened.load_metadata(loaded) &&
            loaded.activity_episode->repeats==4,"failed publication keeps previous checkpoint");
    roots.fail_read_after_write=true;
    require(!reopened.save_metadata(metadata),"lost successful checkpoint response remains uncertain");
    require(reopened.recover() && reopened.load_metadata(loaded) &&
            loaded.activity_episode->repeats==5 && reopened.contains(first.key),
            "selected root reconciles lost response without losing original identity");
    require(reopened.last_failure()==JournalFailure::None,"successful root reconciliation clears I/O failure");
    const auto reconciled_root=roots.data;
    const auto reconciled_generation=reopened.generation();
    require(reopened.save_metadata(metadata) && roots.data==reconciled_root &&
            reopened.generation()==reconciled_generation,
            "identical retry of published checkpoint has no new root generation or ciphertext");
    auto prior_summary=activity::ActivityEpisode::Summary{};
    prior_summary.room=cp.room;
    prior_summary.aggregate={5,200,600};
    prior_summary.source_generation=7; prior_summary.first_motion_sequence=1;
    prior_summary.policy=cp.policy;
    metadata.prior_boot_session=8;
    metadata.activity_episode->pending=prior_summary;
    metadata.activity_episode->source_generation=8;
    metadata.activity_episode->started_ms=metadata.activity_episode->last_ms=800;
    metadata.activity_episode->first_repeat_ms=-1;
    metadata.activity_episode->repeats=0;
    metadata.activity_episode->policy=ActivityPolicyBinding{13,300};
    auto fresh=event(1); fresh.key.session_id=8;
    fresh.activity_episode=ActivityEpisodeBinding{8,1,metadata.activity_episode->policy};
    require(reopened.append(fresh) && reopened.save_metadata(metadata),
            "pending old summary and new durable first Motion checkpoint");
    banks.partial_erase_once=true;
    require(!reopened.compact(),"interrupted inactive-bank erase refuses publication");
    require(reopened.recover() && reopened.load_metadata(loaded) &&
            loaded.activity_episode->source_generation==8 && loaded.activity_episode->pending &&
            loaded.activity_episode->pending->source_generation==7 &&
            loaded.activity_episode->pending->aggregate.additional_count==5 &&
            reopened.contains(first.key) && reopened.contains(fresh.key),
            "erase interruption preserves pending historical summary plus new durable first");
    roots.fail_next_read=true;
    require(!reopened.recover() && reopened.last_failure()==JournalFailure::RetryableIo,
            "temporary root read is distinct from corruption");
    require(reopened.recover(),"transient root read recovers without new motion");
    roots.data.back()^=1;
    require(!reopened.recover() && reopened.last_failure()==JournalFailure::IntegrityFailure,
            "checkpoint root corruption refuses recovery and is never transient I/O");
    std::cout<<"JOURNAL_ACTIVITY_CHECKPOINT PASS root_bytes="<<root_bytes
             <<" banks_bytes="<<2*banks.bank_capacity()<<" rollback=NOT_QUALIFIED\n";
}

void activity_binding_capacity(host::security::OpenSslCommissioningCrypto& crypto,
                               const security::Key32& key) {
    constexpr std::uint64_t session = 71;
    const auto run_profile = [&](const char* name, std::uint32_t bank_bytes,
                                 bool summarized, std::uint64_t groups, std::size_t location_bytes=24) {
        Banks banks(bank_bytes);
        RootStore roots;
        NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        require(journal.initialize_empty(), "activity-binding capacity initialize");
        std::vector<DomainEvent> intended;
        intended.reserve(1024U);
        std::size_t accepted = 0;
        std::uint64_t sequence = 1;
        // Fill the protected event class first so the subsequent ordinary
        // activity test measures the full real reserve under its worst useful
        // occupancy, instead of stopping at the reserved-space preflight.
        for (unsigned door = 0; door < 205; ++door) {
            DomainEvent item;
            item.key = {"node", session, sequence++};
            item.kind = EventKind::DoorOpen;
            item.location = std::string(location_bytes, 'x');
            item.monotonic_ms = static_cast<Milliseconds>(door * 1000U);
            item.sensor_type = SensorType::Reed;
            intended.push_back(std::move(item));
        }
        if (summarized) {
            // Each AP-E group produces one durable first Motion and one
            // immutable summary. The 205 independent door rows consume the
            // protected fifth of the 1024-row inventory. The 402-group case
            // models 804 largest-Node source identities; the near-capacity
            // case adds one durable first Motion for a still-open episode.
            for (std::uint64_t group = 0; group < groups; ++group) {
                const auto first_sequence = sequence++;
                DomainEvent first;
                first.key = {"node", session, first_sequence};
                first.kind = EventKind::Motion;
                first.location = std::string(location_bytes, 'x');
                first.monotonic_ms = static_cast<Milliseconds>(group * 300000U);
                first.sensor_type = SensorType::Pir;
                first.activity_episode = gs::ActivityEpisodeBinding{
                    session, first_sequence, gs::ActivityPolicyBinding{12, 60}};
                intended.push_back(std::move(first));
                DomainEvent summary;
                summary.key = {"node", session, sequence++};
                summary.kind = EventKind::MotionSummary;
                summary.location = std::string(location_bytes, 'x');
                summary.monotonic_ms = first.monotonic_ms + 10000;
                summary.sensor_type = SensorType::Pir;
                summary.motion_aggregate = DomainEvent::MotionAggregate{
                    1, first.monotonic_ms + 5000, first.monotonic_ms + 10000};
                summary.activity_episode = gs::ActivityEpisodeBinding{
                    session, first_sequence, gs::ActivityPolicyBinding{12, 60}};
                intended.push_back(std::move(summary));
            }
            if (groups == 409) {
                DomainEvent open_first;
                open_first.key = {"node", session, sequence};
                open_first.kind = EventKind::Motion;
                open_first.location = std::string(location_bytes, 'x');
                open_first.monotonic_ms = 409U * 300000U;
                open_first.sensor_type = SensorType::Pir;
                open_first.activity_episode = gs::ActivityEpisodeBinding{
                    session, sequence, gs::ActivityPolicyBinding{12, 60}};
                intended.push_back(std::move(open_first));
            }
        } else {
            // Worst-case bounded raw fallback retains every observation and
            // its immutable source/policy binding for the 804-input Node
            // witness, plus the protected independently important allowance.
            for (std::uint64_t motion = 0; motion < 804; ++motion) {
                DomainEvent item;
                item.key = {"node", session, sequence};
                item.kind = EventKind::Motion;
                item.location = std::string(location_bytes, 'x');
                item.monotonic_ms = static_cast<Milliseconds>(motion * 1000U);
                item.sensor_type = SensorType::Pir;
                item.activity_episode = gs::ActivityEpisodeBinding{
                    session, sequence, gs::ActivityPolicyBinding{12, 60}};
                ++sequence;
                intended.push_back(std::move(item));
            }
        }
        std::size_t complete_selected_bytes=0;
        std::size_t maximum_encoded_frame=0;
        for (const auto& item : intended) {
            Bytes encoded;
            require(encode_node_inventory_row(item,encoded),"complete liability row encoding");
            complete_selected_bytes+=encoded.size()+31U;
            maximum_encoded_frame=std::max(maximum_encoded_frame,encoded.size()+31U);
        }
        for (const auto& item : intended) {
            if (!journal.append(item)) break;
            ++accepted;
        }
        const auto selected = journal.selected_bytes();
        const auto retirement_bytes = journal.size() * 47U;
        const auto remaining = bank_bytes - selected;
        NodeFlashJournal recovered(crypto,banks,roots,key,"home","hub","node");
        require(recovered.recover() && recovered.size() == accepted,
                "activity-binding capacity refusal did not recover its exact prefix");
        for (std::size_t index = 0; index < accepted; ++index) {
            DomainEvent value;
            require(recovered.read_at(index, value),
                    "activity-binding capacity record was lost at recovery");
            Bytes encoded;
            require(gs::node::encode_node_inventory_row(value, encoded),
                    "activity-binding capacity recovered a noncanonical record");
        }
        if (location_bytes==64) {
            const auto complete=complete_selected_bytes+intended.size()*47U;
            const auto aligned_bank=(complete+4095U)&~std::size_t(4095U);
            std::cout<<"activity_binding_liability profile="<<name
                     <<" location_bytes="<<location_bytes<<" intended="<<intended.size()
                     <<" selected_required="<<complete_selected_bytes
                     <<" retirement_required="<<intended.size()*47U
                     <<" complete_per_bank="<<complete
                     <<" aligned_dual_banks="<<2*aligned_bank
                     <<" available_dual_banks="<<2*bank_bytes
                     <<" maximum_encoded_frame="<<maximum_encoded_frame<<'\n';
        }
        std::cout << "activity_binding_capacity profile=" << name
                  << " bank_bytes=" << bank_bytes
                  << " total_extent_bytes=" << 2U * bank_bytes
                  << " intended=" << intended.size() << " accepted=" << accepted
                  << " selected_bytes=" << selected
                  << " future_retirement_bytes=" << retirement_bytes
                  << " selected_plus_retirement_bytes=" << selected + retirement_bytes
                  << " raw_unselected_bytes=" << remaining
                  << " index_bytes=" << recovered.index_bytes()
                  << " fit=" << (accepted == intended.size() ? "YES" : "NO") << '\n';
    };
    for (const auto bank_bytes : {188416U, 196608U}) {
        run_profile("planning-804-identity", bank_bytes, true, 402);
        run_profile("near-capacity-first-plus-summary", bank_bytes, true, 409);
        run_profile("raw-fallback-804", bank_bytes, false, 0);
    }
    run_profile("planning-804-storage-64-byte-location",196608U,true,402,64);
    run_profile("near-capacity-storage-64-byte-location",196608U,true,409,64);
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
        else if(std::string(argv[1])=="activity-checkpoint") journal_activity_checkpoint(crypto,key);
        else if(std::string(argv[1])=="activity-binding-capacity") activity_binding_capacity(crypto,key);
        else return 2;
    } else {
        journal_activity_checkpoint(crypto,key);campaign(crypto,key);capacity_profiles(crypto,key);duration_workload(crypto,key);retirement_and_copy_cuts(crypto,key);transient_storage_recovery(crypto,key);cuts(crypto,key);offline_summary(crypto,key);byte_cuts(crypto,key);
    }
    std::cout<<"NODE FLASH JOURNAL PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<"NODE FLASH JOURNAL FAIL "<<e.what()<<'\n';return 1;}}
