enum class SemanticOutageProfile {
    PairedDoorSensitivity,
    MixedHighCompound
};

template<class Disk>
void semantic_repeated_outages_campaign(Disk& disk, std::uint64_t first_count, std::uint64_t second_count,
        std::uint64_t partition, const char* allocation_kind, bool expect_backpressure=false,
        gs::hub::durable::BlobStore* retirement_override=nullptr,
        std::function<void()> owner_power_cycle={},
        SemanticOutageProfile profile=SemanticOutageProfile::PairedDoorSensitivity) {
    using namespace gs::hub;
    using namespace gs::hub::storage;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    gs::security::Key32 key{};
    for (std::size_t i=0;i<key.size();++i)
        key[i]=static_cast<std::uint8_t>(0x39U+i);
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
    durable::MemoryBlobStore memory_retirement_storage;
    durable::BlobStore& retirement_storage=retirement_override
        ? *retirement_override : static_cast<durable::BlobStore&>(memory_retirement_storage);
    const auto power_cycle_owner=[&]() {
        if(owner_power_cycle) owner_power_cycle();
        else memory_retirement_storage.power_cycle();
    };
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
    rules.daytime_inactivity_enabled=profile==SemanticOutageProfile::PairedDoorSensitivity;
    rules.daytime_start_minute=0;rules.daytime_end_minute=1439;
    rules.daytime_inactivity_seconds=300;
    rules.post_door_inactivity_enabled=profile==SemanticOutageProfile::PairedDoorSensitivity;
    rules.post_door_inactivity_seconds=300;
    rules.morning_sequence_enabled=profile==SemanticOutageProfile::MixedHighCompound;
    rules.morning_start_minute=0;rules.morning_end_minute=1439;
    rules.morning_sequence_window_seconds=1;rules.morning_sequence_strict_order=true;
    rules.morning_steps={{"bathroom",true,true}};
    rules.night_activity_enabled=profile==SemanticOutageProfile::MixedHighCompound;
    rules.night_start_minute=0;rules.night_end_minute=1439;
    rules.night_bathroom_location="bathroom";rules.night_common_location="bathroom";
    rules.night_bathroom_visit_threshold=0;rules.night_common_visit_threshold=0;
    rules.night_visit_merge_seconds=1;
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
        // A fresh boot consumes the root selected by the caller. Only a later
        // runtime restart should tear down and reinitialize the separate NVS
        // owner store.
        if(!fresh) power_cycle_owner();
        durable::RecoveryState owner;
        const bool owner_recovered=selected_retirement.recover(owner);
        const bool selected_reference_matches=owner_recovered && owner.checkpoint.report_snapshot &&
            owner.checkpoint.report_snapshot->bank==reference.bank &&
            owner.checkpoint.report_snapshot->generation==reference.generation &&
            owner.checkpoint.report_snapshot->digest==reference.digest;
        const bool report_loaded=report_repository.load(reference,report);
        if(!owner_recovered || !selected_reference_matches || !report_loaded)
            std::cerr << "WP1_OWNER_ROOT_RECOVERY fresh=" << fresh
                      << " nvs=" << static_cast<bool>(retirement_override)
                      << " recovered=" << owner_recovered
                      << " has_reference=" << owner.checkpoint.report_snapshot.has_value()
                      << " selected_match=" << selected_reference_matches
                      << " report_loaded=" << report_loaded << '\n';
        require(owner_recovered && selected_reference_matches && report_loaded,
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
        gs::NodeMessage message;
        message.sequence_number=sequences[slot]+1;
        message.sensor_type=gs::SensorType::Reed;
        message.location="bedroom";
        message.time_uncertainty_ms=250;
        message.battery_mv=2970;
        message.rssi_dbm=-47;
        message.node_id=logical[slot];message.session_id=session;
        const bool mixed_door=profile==SemanticOutageProfile::MixedHighCompound && ordinal%10U==0;
        message.event_type=profile==SemanticOutageProfile::MixedHighCompound
            ? (mixed_door?gs::EventKind::DoorOpen:gs::EventKind::Motion)
            : (ordinal%2U?gs::EventKind::DoorClosed:gs::EventKind::DoorOpen);
        message.sensor_type=profile==SemanticOutageProfile::MixedHighCompound && !mixed_door
            ? gs::SensorType::Pir : gs::SensorType::Reed;
        message.location=profile==SemanticOutageProfile::MixedHighCompound
            ? (mixed_door?"door":"bathroom") : std::string(64,'z');
        message.occurred_at=at-30*60*60;message.monotonic_ms=static_cast<gs::Milliseconds>(at)*1000U;
        const auto enqueue=[&]() {
            return runtime->authenticated_radio_message_callback(message,logical[slot],physical[slot],session,
                at,static_cast<std::uint64_t>(at)*1000U,slot,9,owners[slot]);
        };
        const auto prior_records=outbox->record_count();
        require(enqueue(),"full-outage arrival enters authenticated ingress");
        const auto local_minute=profile==SemanticOutageProfile::MixedHighCompound && mixed_door
            ? 120U : 600U;
        auto result=runtime->run_state_once(local_minute,&authority);
        if(result && result->ack!=gs::AckClass::Durable) {
            const auto prior=outbox->record_count();
            require(!state->has_prepared_identity() && runtime->durable_admission_open(),"safe deferral leaves prior selection intact");
            maintenance();require(outbox->record_count()==prior && enqueue(),"reclaimed capacity retries original input");
            result=runtime->run_state_once(local_minute,&authority);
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
        const auto timer_at=profile==SemanticOutageProfile::MixedHighCompound && mixed_door
            ? at+30 : at;
        const auto due=gs::RulesCore::evaluate_activity_timers(candidate,rules,timer_at,local_minute,
            {gs::HomeMode::Home,gs::CoverageState::Covered,true});
        auto timers=runtime->activity_timers(timer_at,local_minute,true,&authority);
        if(timers.empty() && !due.empty()) {
            maintenance();
            timers=runtime->activity_timers(timer_at,local_minute,true,&authority);
        }
        require(timers.size()==due.size() && std::equal(timers.begin(),timers.end(),due.begin(),
                [](const auto& a,const auto& b) { return a.kind==b.kind && a.stable_key==b.stable_key; }),
                "all independently due timer results selected without silent deferral");
        remember(timers,timer_at,{});
        if((ordinal+1U)%512U==0) maintenance();
        return true;
    };
    struct Authority final : CloudAuthoritySource {
        CloudAuthorityBinding binding{"Home-A","Hub-A",7};
        bool current_binding(CloudAuthorityBinding& out) override {out=binding;return true;}
        bool original_event_owned(const gs::DomainEvent&,const CloudAuthorityBinding& current) override {return current==binding;}
    } current_authority;
    struct Transport final : CloudBackendTransport {
        gs::hub::storage::RuntimeStateStore& state;
        const std::map<std::string,HubRuleDecisionIntent>& expected;
        std::map<std::string,std::string>& committed;
        Transport(gs::hub::storage::RuntimeStateStore& s,
            const std::map<std::string,HubRuleDecisionIntent>& e,
            std::map<std::string,std::string>& c):state(s),expected(e),committed(c) {}
        BackendCommitReply submit(const BackendCommitRequest&) override {return {};}
        HubRuleDecisionReply accept(const CloudAuthorityBinding& binding,
                const std::string& id,const std::string& payload) {
            const auto it=expected.find(id);
            if(it==expected.end() || !(it->second.origin_binding()==binding)) return {};
            const auto canonical=HubRuleDecisionRequest{it->second.decision,
                it->second.decided_at,it->second.source_event_key}.json_body();
            if(canonical!=payload) return {HubRuleDecisionReplyStatus::Conflict,false};
            const auto inserted=committed.emplace(id,payload);
            if(!inserted.second && inserted.first->second!=payload)
                return {HubRuleDecisionReplyStatus::Conflict,false};
            return {HubRuleDecisionReplyStatus::Committed,!inserted.second};
        }
        HubRuleDecisionReply submit_hub_rule_decision(const CloudAuthorityBinding& binding,
                const HubRuleDecisionRequest& request) override {
            return accept(binding,request.decision_id(),request.json_body());
        }
#ifndef ESP_PLATFORM
        HubRuleDecisionReply submit_host_semantic_hub_rule_decision(
                const CloudAuthorityBinding& binding,
                const HostSemanticHubRuleDecisionRequest& request) override {
            const auto id=request.decision.decision_id();
            if(request.version!=1 || !request.local_completion ||
               request.local_completion->selected_decision_id!=id ||
               !state.verify_host_semantic_local_completion_proof(*request.local_completion)) return {};
            return accept(binding,id,request.decision.json_body());
        }
#endif
    };
    constexpr gs::EpochSeconds start=1800000000;
    constexpr std::uint64_t continuing_count=12;
    const auto drain=[&](std::size_t retain) {
        bool continuing_arrivals=false;
        Transport transport(*state,expected,committed);
#ifndef ESP_PLATFORM
        CloudSyncWorker worker(runtime->journal(),*runtime,current_authority,transport);
#endif
        while(expected.size()-committed.size()>retain) {
            const auto limit=std::min<std::size_t>(8,expected.size()-committed.size()-retain);
#ifndef ESP_PLATFORM
            require(worker.refresh_hub_rule_decision_snapshot(),"selected backend proof window refreshes");
            const auto result=worker.run_host_semantic_hub_rule_decision_once(true,0,limit);
            std::vector<HubRuleDecisionReceipt> receipts;
            require(result.completed==limit && worker.take_hub_rule_decision_receipts(receipts) && receipts.size()==limit,
                    "exact backend model commits bounded pending results");
            for(const auto& receipt:receipts) {
                require(runtime->acknowledge_hub_rule_decision(receipt),"exact semantic receipt durably selected");
                worker.finish_hub_rule_decision_receipt(receipt,true);
            }
#else
            const auto pending=runtime->pending_hub_rule_decisions(limit);
            require(pending.size()==limit,"selected exact result batch available for backend model");
            for(const auto& intent:pending) {
                const auto request=HubRuleDecisionRequest{intent.decision,intent.decided_at,intent.source_event_key};
                const auto reply=transport.submit_hub_rule_decision(intent.origin_binding(),request);
                require(reply.status==HubRuleDecisionReplyStatus::Committed,
                        "combined-store backend model commits exact result identity and payload");
                const HubRuleDecisionReceipt receipt{intent.decision_id(),intent.origin_home_id,
                    intent.origin_hub_device_id,intent.origin_ownership_epoch};
                require(runtime->acknowledge_hub_rule_decision(receipt),
                        "combined-store exact result completion is selected durably");
            }
#endif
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
        std::cout<<"WP1_FULL_REPEATED_BACKPRESSURE workload="
            <<(profile==SemanticOutageProfile::MixedHighCompound?"mixed-high-compound":"paired-door-sensitivity")
            <<" inputs="<<accepted_keys.size()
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
    std::cout<<"WP1_FULL_REPEATED_OUTAGES workload="
        <<(profile==SemanticOutageProfile::MixedHighCompound?"mixed-high-compound":"paired-door-sensitivity")
        <<" inputs="<<accepted_keys.size()<<" first_inputs="<<first_count
        <<" second_inputs="<<second_count<<" recovery_arrivals="<<continuing_count<<" first_results="
        <<first_results<<" carry_in=32 second_results="<<second_results<<" recovery_results="
        <<expected.size()-first_results-second_results<<" exact_committed="<<committed.size()
        <<" retired_bodies="<<retired_bodies<<" allocation_kind="<<allocation_kind<<" peak_allocation="<<disk.peak_observed_bytes
        <<" duration_seconds_each=172800 restarts=3 raw_receipts=0 PASS\n";
}
