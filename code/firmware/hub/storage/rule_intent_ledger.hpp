#pragma once

#include "storage/rule_intent_record_codec.hpp"
#include "storage/rule_intent_stream.hpp"

#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <array>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace gs::hub::storage {

// Reconstructible selected index. Exact payloads stay on flash; only bounded
// publication batches and authenticated context records are decoded in RAM.
// The existing state owner serializes every call with checkpoint publication.
class RuleIntentLedger {
public:
    static constexpr std::uint64_t completion_frame_bytes = RuleIntentStream::frame_overhead + 40;
    static constexpr std::size_t maximum_contexts = 64;
    RuleIntentLedger(RuleIntentStream& stream, security::CommissioningCrypto& crypto,
                     const security::Key32& key) : stream_(stream), crypto_(crypto), key_(key) {}
    ~RuleIntentLedger() {
        release_entries();
        release(digest_index_);
        if(source_index_) crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(source_index_),
                source_index_capacity_*sizeof(SourceEntry));
        release(source_index_);
        crypto_.secure_zero(key_.data(),key_.size());
    }
    RuleIntentLedger(const RuleIntentLedger&) = delete;
    RuleIntentLedger& operator=(const RuleIntentLedger&) = delete;

    bool recover(const IntentStreamReference& selected, std::uint8_t tombstone_version = 10,
                 bool source_reference_format = false) {
        if (tombstone_version < 8 || tombstone_version > 10) return false;
        // Recovery can follow a compaction which removed many completed
        // decisions. Drop the old high-water index before reconstructing the
        // selected prefix so local metadata follows current obligations.
        release_entries();size_=0;pending_=0;
        ordinary_selected_bytes_=0;protected_selected_bytes_=0;
        ordinary_pending_=0;protected_pending_=0;
        release(digest_index_);digest_index_=nullptr;digest_index_capacity_=0;
        if(source_index_) crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(source_index_),
                source_index_capacity_*sizeof(SourceEntry));
        release(source_index_);source_index_=nullptr;source_index_capacity_=0;
        source_index_size_=0;source_index_tombstones_=0;
        contexts_.clear(); context_frame_bytes_.clear(); current_context_=no_context;
        pending_context_frame_bytes_=0;
        pending_payload_frame_bytes_=0;copy_context_frame_bytes_=0;
        compact_tail_=no_entry;
        selected_={}; selected_.bank=selected.bank;
        tombstone_version_=tombstone_version;
        source_reference_format_=source_reference_format;
        return advance(selected);
    }
    // The root is already authenticated and selected by RuntimeStateStore.
    bool advance(const IntentStreamReference& selected) {
        if (selected.bank != selected_.bank || selected.bytes < selected_.bytes) return false;
        while (selected_.bytes < selected.bytes) {
            IntentStreamKind kind{};
            security::Bytes plaintext;
            IntentStreamReference next;
            if (!stream_.read_next(selected_,selected,kind,plaintext,next) ||
                !apply(kind,plaintext,selected_,next,selected)) return false;
            selected_=next;
        }
        return selected_==selected && pending_context_frame_bytes_==0;
    }
    std::size_t pending_count() const { return pending_; }
    bool selected_reference_matches(const IntentStreamReference& selected) const {
        return selected_==selected && pending_context_frame_bytes_==0;
    }
    // Upper bound for the actual alternate-bank candidate: unresolved payload
    // frames plus the selected context runs needed to replay them. Completed
    // tombstones and future completion escrow are not copied by compact_to().
    std::uint64_t pending_compaction_bytes() const {
        return pending_==0?0:pending_payload_frame_bytes_+copy_context_frame_bytes_;
    }
    std::uint64_t selected_completion_frame_bytes() const {
        return source_reference_format_ ? RuleIntentStream::frame_overhead+8U : completion_frame_bytes;
    }
    std::uint64_t future_completion_bytes() const { return pending_ * selected_completion_frame_bytes(); }
    std::uint64_t ordinary_selected_bytes() const { return ordinary_selected_bytes_; }
    std::uint64_t protected_selected_bytes() const { return protected_selected_bytes_; }
    std::uint64_t ordinary_future_completion_bytes() const { return ordinary_pending_*selected_completion_frame_bytes(); }
    std::uint64_t protected_future_completion_bytes() const { return protected_pending_*selected_completion_frame_bytes(); }
    std::size_t index_bytes() const {
        return capacity_ * sizeof(Entry) + entry_blocks_.capacity()*sizeof(Entry*) +
            digest_index_capacity_ * sizeof(std::uint32_t) +
            source_index_capacity_ * sizeof(SourceEntry);
    }

    bool find(const std::string& id, HubRuleDecisionIntent& intent, bool& found, bool& completed) {
        found=false;completed=false;
        security::Key32 digest{};
        if (!id_digest(id,digest)) return false;
        std::size_t n=0; bool digest_found=false;
        if (!find_digest(digest,n,digest_found)) return false;
        if (digest_found) {
            const auto& entry=entry_at(n);
            if (!entry.has_payload) {
                found=true;completed=true;return false;
            }
            if (!read(entry,selected_,intent) || intent.decision_id()!=id) return false;
            found=true;completed=entry.completed;return true;
        }
        return true;
    }
    // Exact replay matching remains possible after compaction has replaced a
    // completed payload with keyed identity and payload digests. The canonical
    // payload digest includes its original authority and timestamps.
    bool matches(const HubRuleDecisionIntent& expected, bool& found,
                 bool& exact, bool& completed) {
        found=false;exact=false;completed=false;
        const auto id=expected.decision_id();
        security::Key32 id_hash{},payload_hash{};
        Bytes canonical;
        if (id.empty() || !id_digest(id,id_hash) ||
            !HubCheckpointCodec::encode_intent(expected,canonical) ||
            !crypto_.hmac_sha256(key_,canonical,payload_hash)) return false;
        std::size_t n=0; bool digest_found=false;
        if (!find_digest(id_hash,n,digest_found)) return false;
        if (digest_found) {
            const auto& entry=entry_at(n);
            found=true;completed=entry.completed;
            if (!crypto_.constant_time_equal(entry.payload_digest.data(),payload_hash.data(),payload_hash.size()))
                return true;
            if (entry.has_payload) {
                HubRuleDecisionIntent selected;
                if (!read(entry,selected_,selected) || selected.decision_id()!=id) return false;
            }
            exact=true;return true;
        }
        return true;
    }
    bool pending(std::size_t limit, std::vector<HubRuleDecisionIntent>& out) {
        out.clear();
        limit=std::min<std::size_t>(limit,32);
        for (std::size_t n=0;n<size_ && out.size()<limit;++n) {
            if (entry_at(n).completed) continue;
            HubRuleDecisionIntent intent;
            if (!read(entry_at(n),selected_,intent)) {out.clear();return false;}
            out.push_back(std::move(intent));
        }
        return true;
    }

    // Body retirement must preserve the exact source event while any selected
    // rule decision still depends on its COMMITTED evidence. This is a
    // maintenance-path query, not part of per-event admission or publication.
    bool has_pending_source(const std::string& source_event_key, bool& pending) {
        pending=false;
        if (source_event_key.empty()) return true;
        SourceDigest digest{};std::size_t slot=0;bool found=false;
        if(!source_digest(source_event_key,digest) || !find_source(digest,slot,found)) return false;
        pending=found && source_index_[slot].pending_count!=0;
        return true;
    }

    bool prepare_additions(const std::vector<HubRuleDecisionIntent>& additions,
                           std::vector<IntentStreamFrame>& frames, std::uint64_t& ordinary_growth,
                           std::uint64_t& protected_growth) {
        frames.clear();
        ordinary_growth=0;
        protected_growth=0;
        if (additions.size()>std::numeric_limits<std::size_t>::max()-size_ ||
            additions.size()>std::numeric_limits<std::size_t>::max()-source_index_size_ ||
            !reserve(size_+additions.size()) ||
            !reserve_source_index(source_index_size_+additions.size())) return false;
        std::optional<RuleIntentRecordCodec::Context> context;
        if (current_context_!=no_context) context=contexts_[current_context_];
        std::size_t new_contexts=0;
        std::set<std::string> staged_ids;
        for (const auto& intent:additions) {
            const auto first_frame=frames.size();
            bool found=false,exact=false,completed=false;
            if (!staged_ids.insert(intent.decision_id()).second ||
                !matches(intent,found,exact,completed) || found) return false;
            Bytes payload;
            RuleIntentRecordCodec::Encoding encoding;
            if (intent.origin_bound() && (!context || !(context->binding==intent.origin_binding())) &&
                contexts_.size()+new_contexts<maximum_contexts) {
                RuleIntentRecordCodec::Context next;
                Bytes context_bytes, compact, full;
                RuleIntentRecordCodec::Encoding candidate_encoding;
                if (!RuleIntentRecordCodec::make_context(intent.origin_binding(),crypto_,key_,next) ||
                    !RuleIntentRecordCodec::encode_context(next,context_bytes) ||
                    !RuleIntentRecordCodec::encode(intent,&next,candidate_encoding,compact) ||
                    !HubCheckpointCodec::encode_intent(intent,full)) return false;
                if (candidate_encoding==RuleIntentRecordCodec::Encoding::Compact &&
                    compact.size()+context_bytes.size()+RuleIntentStream::frame_overhead<full.size()) {
                    frames.push_back({IntentStreamKind::Context,std::move(context_bytes)});
                    context=std::move(next);++new_contexts;
                }
            }
            if (source_reference_format_ && intent.origin_bound() &&
                contexts_.size()+new_contexts<maximum_contexts) {
                RuleIntentRecordCodec::Context next;
                if (context && context->binding==intent.origin_binding()) next=*context;
                else if (!RuleIntentRecordCodec::make_context(intent.origin_binding(),crypto_,key_,next)) return false;
                if (RuleIntentRecordCodec::extend_source_context(next,intent.source_event_key,crypto_,key_)) {
                    Bytes context_bytes, compact;
                    RuleIntentRecordCodec::Encoding next_encoding;
                    if (!RuleIntentRecordCodec::encode_context(next,context_bytes) ||
                        !RuleIntentRecordCodec::encode(intent,&next,next_encoding,compact)) return false;
                    if (next_encoding==RuleIntentRecordCodec::Encoding::Compact) {
                        // Replace an authority-only context staged for this
                        // same result. Every selected context must have a user.
                        if (frames.size()>first_frame) {
                            frames.pop_back();--new_contexts;
                        }
                        frames.push_back({IntentStreamKind::Context,std::move(context_bytes)});
                        context=std::move(next);++new_contexts;
                    }
                }
            }
            if (!RuleIntentRecordCodec::encode(intent,context?&*context:nullptr,encoding,payload)) return false;
            frames.push_back({encoding==RuleIntentRecordCodec::Encoding::Full?
                IntentStreamKind::Full:IntentStreamKind::Compact,std::move(payload)});
            auto liability=selected_completion_frame_bytes();
            for (auto n=first_frame;n<frames.size();++n)
                liability+=RuleIntentStream::frame_overhead+frames[n].plaintext.size();
            if (protected_intent(intent)) protected_growth+=liability;
            else ordinary_growth+=liability;
        }
        return true;
    }

    bool prepare_completion(const HubRuleDecisionReceipt& receipt, IntentStreamFrame& frame) {
        security::Key32 digest{};
        if (!id_digest(receipt.decision_id,digest)) return false;
        std::size_t n=0;bool found=false;
        if(!find_digest(digest,n,found) || !found) return false;
        {
            auto& entry=entry_at(n);
            if (entry.completed) return false;
            HubRuleDecisionIntent intent;
            if (!read(entry,selected_,intent) || intent.decision_id()!=receipt.decision_id ||
                !intent.origin_bound() || intent.origin_home_id!=receipt.home_id ||
                intent.origin_hub_device_id!=receipt.hub_device_id ||
                intent.origin_ownership_epoch!=receipt.ownership_epoch) return false;
            Bytes exact;
            security::Key32 payload_digest{};
            if (!HubCheckpointCodec::encode_intent(intent,exact) ||
                !crypto_.hmac_sha256(key_,exact,payload_digest) ||
                !crypto_.constant_time_equal(payload_digest.data(),entry.payload_digest.data(),payload_digest.size())) return false;
            frame.kind=IntentStreamKind::Completed;
            frame.plaintext.clear();
            for(unsigned i=0;i<8;++i) frame.plaintext.push_back((entry.before.records+1)>>(8U*i));
            // The new completion frame references the exact, immutable
            // earlier frame in this authenticated bank prefix. Its full
            // canonical payload HMAC is recomputed and checked on recovery.
            if (!source_reference_format_)
                frame.plaintext.insert(frame.plaintext.end(),payload_digest.begin(),payload_digest.end());
            return true;
        }
        return false;
    }

    bool compacted_size(std::uint64_t& bytes, std::uint64_t& ordinary_bytes,
                        std::uint64_t& protected_bytes) {
        bytes=0;ordinary_bytes=0;protected_bytes=0;
        std::optional<security::Key32> active_context;
        for(std::size_t n=0;n<size_;++n) {
            const auto& entry=entry_at(n);
            // A completed frame has an exact authenticated backend COMMITTED
            // receipt in selected state. The backend's durable unique
            // decision identity/payload fingerprint remains the long-term
            // duplicate/conflict authority, so local compaction need not keep
            // an unbounded lifetime tombstone for it.
            if(entry.completed) continue;
            std::uint64_t add=0;
            IntentStreamKind kind{};Bytes payload;IntentStreamReference after;
            if(!entry.has_payload || !stream_.read_next(entry.before,selected_,kind,payload,after) ||
               (kind!=IntentStreamKind::Full && kind!=IntentStreamKind::Compact)) return false;
            if(kind==IntentStreamKind::Compact) {
                if(entry.context==no_context || entry.context>=contexts_.size()) return false;
                const auto& context=contexts_[entry.context];
                if(!active_context || *active_context!=context.digest) {
                    Bytes context_bytes;
                    if(!RuleIntentRecordCodec::encode_context(context,context_bytes)) return false;
                    const auto context_frame=RuleIntentStream::frame_overhead+context_bytes.size();
                    add+=context_frame;
                    active_context=context.digest;
                }
            }
            add+=RuleIntentStream::frame_overhead+payload.size();
            if(bytes>UINT32_MAX-add)return false;
            bytes+=add;
            if(entry.protected_intent) protected_bytes+=add;
            else ordinary_bytes+=add;
        }
        return bytes==pending_compaction_bytes();
    }

    bool compact_to(std::uint8_t target_bank, std::uint32_t maximum_bytes,
                    IntentStreamReference& compacted) {
        if(target_bank>1 || target_bank==selected_.bank ||
           !stream_.begin_compaction(selected_,target_bank)) return false;
        IntentStreamReference candidate;candidate.bank=target_bank;
        std::optional<security::Key32> active_context;
        for(std::size_t n=0;n<size_;++n) {
            const auto& entry=entry_at(n);
            if(entry.completed) continue;
            IntentStreamFrame frame{};
            IntentStreamReference after;
            if(!entry.has_payload || !stream_.read_next(entry.before,selected_,frame.kind,frame.plaintext,after) ||
               (frame.kind!=IntentStreamKind::Full && frame.kind!=IntentStreamKind::Compact)) return false;
            if(frame.kind==IntentStreamKind::Compact) {
                if(entry.context==no_context || entry.context>=contexts_.size()) return false;
                const auto& context=contexts_[entry.context];
                if(!active_context || *active_context!=context.digest) {
                    Bytes encoded;
                    if(!RuleIntentRecordCodec::encode_context(context,encoded)) return false;
                    IntentStreamReference next;
                    if(!stream_.stage(candidate,IntentStreamKind::Context,encoded,maximum_bytes,next)) return false;
                    candidate=next;active_context=context.digest;
                }
            }
            IntentStreamReference next;
            if(!stream_.stage(candidate,frame.kind,frame.plaintext,maximum_bytes,next)) return false;
            candidate=next;
        }
        compacted=candidate;
        return compacted.bytes==pending_compaction_bytes();
    }

    // Verify the replacement against the already authenticated old ledger in
    // FIFO order. No second full result index is needed before publication.
    bool verify_compaction(const IntentStreamReference& candidate) {
        if (candidate.bank==selected_.bank || candidate.bytes!=pending_compaction_bytes()) return false;
        IntentStreamReference cursor;cursor.bank=candidate.bank;
        std::optional<security::Key32> active_context;
        std::size_t verified=0;
        const auto expect_frame=[&](IntentStreamKind expected_kind,const Bytes& expected_payload) {
            IntentStreamKind kind{};Bytes payload;IntentStreamReference next;
            if (!stream_.read_next(cursor,candidate,kind,payload,next) ||
                kind!=expected_kind || payload!=expected_payload) return false;
            cursor=next;
            return true;
        };
        for (std::size_t n=0;n<size_;++n) {
            const auto& entry=entry_at(n);
            if (entry.completed) continue;
            IntentStreamKind kind{};Bytes payload;IntentStreamReference after;
            if (!entry.has_payload || !stream_.read_next(entry.before,selected_,kind,payload,after) ||
                (kind!=IntentStreamKind::Full && kind!=IntentStreamKind::Compact)) return false;
            if (kind==IntentStreamKind::Compact) {
                if (entry.context>=contexts_.size()) return false;
                const auto& context=contexts_[entry.context];
                if (!active_context || *active_context!=context.digest) {
                    Bytes encoded;
                    if (!RuleIntentRecordCodec::encode_context(context,encoded) ||
                        !expect_frame(IntentStreamKind::Context,encoded)) return false;
                    active_context=context.digest;
                }
            }
            if (!expect_frame(kind,payload)) return false;
            ++verified;
        }
        return verified==pending_ && cursor==candidate;
    }

private:
    using Bytes=security::Bytes;
    using SourceDigest=std::array<std::uint8_t,16>;
    struct SourceEntry {
        SourceDigest digest{};
        std::uint32_t pending_count{0};
        std::uint8_t state{0}; // 0 empty, 1 occupied, 2 deleted probe-chain marker
    };
    static constexpr std::uint32_t no_context=UINT32_MAX;
    static constexpr std::size_t no_entry=std::numeric_limits<std::size_t>::max();
    static constexpr std::size_t no_source_slot=std::numeric_limits<std::size_t>::max();
    struct Entry {
        IntentStreamReference before;
        security::Key32 digest{};
        security::Key32 payload_digest{};
        std::uint32_t context{no_context};
        std::uint64_t storage_bytes{0};
        std::uint64_t payload_frame_bytes{0};
        std::size_t previous_compact{no_entry};
        std::size_t next_compact{no_entry};
        bool context_linked{false};
        bool completed{false};
        bool has_payload{true};
        // Unknown v9 tombstones are conservatively assigned to the protected
        // class. New v10 tombstones carry this class explicitly.
        bool protected_intent{true};
    };
    static bool protected_intent(const HubRuleDecisionIntent& intent) {
        // All current concern alerts and every prior-alert resolution retain
        // protected capacity. Current non-concern routine outcomes are
        // ordinary; an expected-tone incident resolution remains protected.
        return intent.decision.tone == RuleTone::Concern || intent.decision.resolves_prior;
    }
    static void* allocate(std::size_t bytes) {
#ifdef ESP_PLATFORM
        return heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
        return std::malloc(bytes);
#endif
    }
    static void release(void* memory) {
#ifdef ESP_PLATFORM
        heap_caps_free(memory);
#else
        std::free(memory);
#endif
    }
    static std::uint64_t digest_hash(const security::Key32& digest) {
        // The keyed HMAC digest remains the identity authority. This hash
        // chooses only a RAM bucket; equality compares all authenticated bytes.
        std::uint64_t hash=1469598103934665603ULL;
        for(const auto byte:digest) { hash^=byte; hash*=1099511628211ULL; }
        return hash;
    }
    bool reserve_digest_index(std::size_t wanted) {
        if(wanted>std::numeric_limits<std::uint32_t>::max()) return false;
        if(digest_index_capacity_!=0 && wanted<=digest_index_capacity_/2) return true;
        if(wanted>std::numeric_limits<std::size_t>::max()/2) return false;
        std::size_t next=128;
        const auto minimum=wanted*2;
        while(next<minimum) {
            if(next>std::numeric_limits<std::size_t>::max()/2) return false;
            next*=2;
        }
        if(next>std::numeric_limits<std::size_t>::max()/sizeof(std::uint32_t)) return false;
        auto* replacement=static_cast<std::uint32_t*>(allocate(next*sizeof(std::uint32_t)));
        if(!replacement) return false;
        std::memset(replacement,0,next*sizeof(std::uint32_t));
        for(std::size_t index=0;index<size_;++index) {
            auto bucket=static_cast<std::size_t>(digest_hash(entry_at(index).digest)&(next-1));
            bool inserted=false;
            for(std::size_t probe=0;probe<next;++probe) {
                if(replacement[bucket]==0) {
                    replacement[bucket]=static_cast<std::uint32_t>(index+1);
                    inserted=true;break;
                }
                const auto prior=static_cast<std::size_t>(replacement[bucket]-1U);
                if(prior>=size_ || entry_at(prior).digest==entry_at(index).digest) {
                    release(replacement);return false;
                }
                bucket=(bucket+1)&(next-1);
            }
            if(!inserted) { release(replacement);return false; }
        }
        release(digest_index_);
        digest_index_=replacement;digest_index_capacity_=next;
        return true;
    }
    bool find_digest(const security::Key32& digest,std::size_t& index,bool& found) const {
        index=0;found=false;
        if(digest_index_capacity_==0) return size_==0;
        auto bucket=static_cast<std::size_t>(digest_hash(digest)&(digest_index_capacity_-1));
        for(std::size_t probe=0;probe<digest_index_capacity_;++probe) {
            const auto stored=digest_index_[bucket];
            if(stored==0) return true;
            const auto selected=static_cast<std::size_t>(stored-1U);
            if(selected>=size_) return false;
            if(entry_at(selected).digest==digest) { index=selected;found=true;return true; }
            bucket=(bucket+1)&(digest_index_capacity_-1);
        }
        return false;
    }
    bool insert_digest(const security::Key32& digest,std::size_t index) {
        if(digest_index_capacity_==0 || index>=std::numeric_limits<std::uint32_t>::max()) return false;
        auto bucket=static_cast<std::size_t>(digest_hash(digest)&(digest_index_capacity_-1));
        for(std::size_t probe=0;probe<digest_index_capacity_;++probe) {
            auto& stored=digest_index_[bucket];
            if(stored==0) { stored=static_cast<std::uint32_t>(index+1);return true; }
            const auto selected=static_cast<std::size_t>(stored-1U);
            if(selected>=size_ || entry_at(selected).digest==digest) return false;
            bucket=(bucket+1)&(digest_index_capacity_-1);
        }
        return false;
    }
    bool source_digest(const std::string& source,SourceDigest& digest) {
        // This rebuildable lookup is only an eligibility accelerator. A
        // truncated-digest collision can conservatively retain another
        // source's identity; it cannot authorize retirement or affect any
        // persisted identity, proof, or result obligation.
        if(source.empty() || source.size()>256) return false;
        Bytes canonical{'g','s','-','r','u','l','e','-','s','o','u','r','c','e',1};
        canonical.insert(canonical.end(),source.begin(),source.end());
        security::Key32 full{};
        const bool okay=crypto_.hmac_sha256(key_,canonical,full);
        crypto_.secure_zero(canonical.data(),canonical.size());
        if(!okay) return false;
        std::copy_n(full.begin(),digest.size(),digest.begin());
        crypto_.secure_zero(full.data(),full.size());
        return true;
    }
    static std::uint64_t source_hash(const SourceDigest& digest) {
        std::uint64_t hash=1469598103934665603ULL;
        for(const auto byte:digest) { hash^=byte; hash*=1099511628211ULL; }
        return hash;
    }
    bool find_source(const SourceDigest& digest,std::size_t& slot,bool& found) const {
        slot=no_source_slot;found=false;
        if(source_index_capacity_==0) return source_index_size_==0;
        auto bucket=static_cast<std::size_t>(source_hash(digest)&(source_index_capacity_-1));
        auto first_deleted=no_source_slot;
        for(std::size_t probe=0;probe<source_index_capacity_;++probe) {
            const auto& entry=source_index_[bucket];
            if(entry.state==0) {
                slot=first_deleted==no_source_slot?bucket:first_deleted;
                return true;
            }
            if(entry.state==2) {
                if(first_deleted==no_source_slot) first_deleted=bucket;
            } else if(entry.state==1 && entry.digest==digest) {
                slot=bucket;found=true;return true;
            } else if(entry.state!=1) return false;
            bucket=(bucket+1)&(source_index_capacity_-1);
        }
        if(first_deleted!=no_source_slot) { slot=first_deleted;return true; }
        return false;
    }
    bool reserve_source_index(std::size_t wanted) {
        if(wanted==0 && source_index_size_==0) return true;
        if(wanted>std::numeric_limits<std::uint32_t>::max()) return false;
        const auto used_slots=source_index_size_+source_index_tombstones_;
        if(source_index_capacity_!=0 && wanted<=source_index_capacity_/2 &&
           used_slots+1<=source_index_capacity_/2) return true;
        std::size_t next=source_index_capacity_==0?128:source_index_capacity_;
        if(wanted>std::numeric_limits<std::size_t>::max()/2) return false;
        const auto minimum=wanted*2;
        while(next<minimum) {
            if(next>std::numeric_limits<std::size_t>::max()/2) return false;
            next*=2;
        }
        if(next<128) next=128;
        if(next>std::numeric_limits<std::size_t>::max()/sizeof(SourceEntry)) return false;
        auto* replacement=static_cast<SourceEntry*>(allocate(next*sizeof(SourceEntry)));
        if(!replacement) return false;
        for(std::size_t n=0;n<next;++n) ::new (replacement+n) SourceEntry{};
        std::size_t inserted=0;
        for(std::size_t n=0;n<source_index_capacity_;++n) {
            const auto& old=source_index_[n];
            if(old.state!=1) continue;
            auto bucket=static_cast<std::size_t>(source_hash(old.digest)&(next-1));
            bool placed=false;
            for(std::size_t probe=0;probe<next;++probe) {
                if(replacement[bucket].state==0) {
                    replacement[bucket]=old;placed=true;++inserted;break;
                }
                if(replacement[bucket].digest==old.digest) {
                    crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(replacement),next*sizeof(SourceEntry));
                    release(replacement);return false;
                }
                bucket=(bucket+1)&(next-1);
            }
            if(!placed) {
                crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(replacement),next*sizeof(SourceEntry));
                release(replacement);return false;
            }
        }
        if(inserted!=source_index_size_) {
            crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(replacement),next*sizeof(SourceEntry));
            release(replacement);return false;
        }
        if(source_index_) crypto_.secure_zero(reinterpret_cast<std::uint8_t*>(source_index_),
                source_index_capacity_*sizeof(SourceEntry));
        release(source_index_);
        source_index_=replacement;source_index_capacity_=next;source_index_tombstones_=0;
        return true;
    }
    bool add_pending_source(const std::string& source) {
        if(source.empty()) return true;
        SourceDigest digest{};std::size_t slot=0;bool found=false;
        if(!source_digest(source,digest) || !find_source(digest,slot,found)) return false;
        if(found) {
            if(source_index_[slot].pending_count==UINT32_MAX) return false;
            ++source_index_[slot].pending_count;return true;
        }
        if(!reserve_source_index(source_index_size_+1) || !find_source(digest,slot,found) || found ||
           slot==no_source_slot) return false;
        auto& entry=source_index_[slot];
        if(entry.state==2) --source_index_tombstones_;
        entry.digest=digest;entry.pending_count=1;entry.state=1;++source_index_size_;
        return true;
    }
    bool remove_pending_source(const std::string& source) {
        if(source.empty()) return true;
        SourceDigest digest{};std::size_t slot=0;bool found=false;
        if(!source_digest(source,digest) || !find_source(digest,slot,found) || !found ||
           source_index_[slot].pending_count==0) return false;
        auto& entry=source_index_[slot];
        --entry.pending_count;
        if(entry.pending_count==0) {
            crypto_.secure_zero(entry.digest.data(),entry.digest.size());
            entry.state=2;--source_index_size_;++source_index_tombstones_;
        }
        return true;
    }
    // Allocate bounded index blocks so growth needs neither a double-sized
    // contiguous PSRAM buffer nor a copy of every live result entry.
    static constexpr std::size_t entries_per_block=64;
    void release_entries() {
        for (auto* block:entry_blocks_) release(block);
        std::vector<Entry*>().swap(entry_blocks_);
        capacity_=0;
    }
    Entry& entry_at(std::size_t index) {
        return entry_blocks_[index/entries_per_block][index%entries_per_block];
    }
    const Entry& entry_at(std::size_t index) const {
        return entry_blocks_[index/entries_per_block][index%entries_per_block];
    }
    bool reserve(std::size_t wanted) {
        if (wanted>std::numeric_limits<std::uint32_t>::max()) return false;
        while (capacity_<wanted) {
            if (capacity_>std::numeric_limits<std::size_t>::max()-entries_per_block) return false;
            auto* block=static_cast<Entry*>(allocate(entries_per_block*sizeof(Entry)));
            if (!block) return false;
            for (std::size_t i=0;i<entries_per_block;++i) ::new (block+i) Entry{};
            entry_blocks_.push_back(block);
            capacity_+=entries_per_block;
        }
        return true;
    }
    bool remove_pending_from_compaction(std::size_t index) {
        if(index>=size_)return false;
        auto& entry=entry_at(index);
        if(entry.completed || entry.payload_frame_bytes>pending_payload_frame_bytes_)return false;
        pending_payload_frame_bytes_-=entry.payload_frame_bytes;
        if(!entry.context_linked)return true;
        if(entry.context>=context_frame_bytes_.size())return false;
        const auto previous=entry.previous_compact;
        const auto next=entry.next_compact;
        if(previous!=no_entry && (previous>=size_ || !entry_at(previous).context_linked))return false;
        if(next!=no_entry && (next>=size_ || !entry_at(next).context_linked))return false;
        const bool entry_starts_run=previous==no_entry || entry_at(previous).context!=entry.context;
        if(entry_starts_run) {
            const auto amount=context_frame_bytes_[entry.context];
            if(amount>copy_context_frame_bytes_)return false;
            copy_context_frame_bytes_-=amount;
        }
        if(next!=no_entry) {
            const auto next_context=entry_at(next).context;
            if(next_context>=context_frame_bytes_.size())return false;
            const bool old_next_starts_run=next_context!=entry.context;
            if(old_next_starts_run) {
                const auto amount=context_frame_bytes_[next_context];
                if(amount>copy_context_frame_bytes_)return false;
                copy_context_frame_bytes_-=amount;
            }
            const bool new_next_starts_run=previous==no_entry ||
                entry_at(previous).context!=next_context;
            if(new_next_starts_run)copy_context_frame_bytes_+=context_frame_bytes_[next_context];
        }
        if(previous!=no_entry)entry_at(previous).next_compact=next;
        if(next!=no_entry)entry_at(next).previous_compact=previous;
        else compact_tail_=previous;
        entry.previous_compact=no_entry;entry.next_compact=no_entry;entry.context_linked=false;
        return true;
    }
    bool id_digest(const std::string& id, security::Key32& digest) {
        if (id.empty() || id.size()>256) return false;
        Bytes bytes{'g','s','-','i','n','t','e','n','t','-','i','d',1};
        bytes.insert(bytes.end(),id.begin(),id.end());
        return crypto_.hmac_sha256(key_,bytes,digest);
    }
    bool read(const Entry& entry,const IntentStreamReference& selected,HubRuleDecisionIntent& out) {
        IntentStreamKind kind{};Bytes payload;IntentStreamReference after;
        if (!stream_.read_next(entry.before,selected,kind,payload,after)) return false;
        if (entry.context!=no_context && entry.context>=contexts_.size()) return false;
        const auto* context=entry.context==no_context?nullptr:&contexts_[entry.context];
        if (kind!=IntentStreamKind::Full && kind!=IntentStreamKind::Compact) return false;
        return RuleIntentRecordCodec::decode(kind==IntentStreamKind::Full?
            RuleIntentRecordCodec::Encoding::Full:RuleIntentRecordCodec::Encoding::Compact,payload,context,out);
    }
    bool apply(IntentStreamKind kind,const Bytes& payload,const IntentStreamReference& before,
               const IntentStreamReference& after,const IntentStreamReference& selected) {
        if (kind==IntentStreamKind::Context) {
            if (pending_context_frame_bytes_!=0) return false;
            RuleIntentRecordCodec::Context context;
            if (!RuleIntentRecordCodec::decode_context(payload,crypto_,key_,context) ||
                (!source_reference_format_ && !context.source_prefixes.empty())) return false;
            const auto frame_bytes=after.bytes-before.bytes;
            for(std::size_t n=0;n<contexts_.size();++n) if(contexts_[n].digest==context.digest) {
                if (!(contexts_[n].binding==context.binding) ||
                    contexts_[n].source_prefixes!=context.source_prefixes || n>=context_frame_bytes_.size() ||
                    context_frame_bytes_[n]!=frame_bytes) return false;
                current_context_=static_cast<std::uint32_t>(n);
                pending_context_frame_bytes_=frame_bytes;
                return true;
            }
            if(contexts_.size()>=maximum_contexts) return false;
            current_context_=static_cast<std::uint32_t>(contexts_.size());
            contexts_.push_back(std::move(context));
            context_frame_bytes_.push_back(frame_bytes);
            pending_context_frame_bytes_=frame_bytes;
            return true;
        }
        if (kind==IntentStreamKind::Completed) {
            if ((payload.size()==64 && tombstone_version_>=9) ||
                (payload.size()==65 && tombstone_version_>=10)) {
                if (pending_context_frame_bytes_!=0) return false;
                Entry entry;
                std::copy_n(payload.begin(),32,entry.digest.begin());
                std::copy_n(payload.begin()+32,32,entry.payload_digest.begin());
                entry.protected_intent = payload.size()==64 || payload[64]!=0;
                if(payload.size()==65 && payload[64]>1) return false;
                entry.storage_bytes=after.bytes-before.bytes;
                entry.completed=true;entry.has_payload=false;
                if(!std::any_of(entry.digest.begin(),entry.digest.end(),[](auto value){return value!=0;}) ||
                   !std::any_of(entry.payload_digest.begin(),entry.payload_digest.end(),[](auto value){return value!=0;}) ||
                   size_>=std::numeric_limits<std::uint32_t>::max() ||
                   !reserve(size_+1) || !reserve_digest_index(size_+1)) return false;
                std::size_t existing=0;bool found=false;
                if(!find_digest(entry.digest,existing,found) || found) return false;
                auto& selected_bytes=entry.protected_intent?protected_selected_bytes_:ordinary_selected_bytes_;
                if(entry.storage_bytes>UINT64_MAX-selected_bytes) return false;
                const auto index=size_;
                entry_at(index)=entry;
                if(!insert_digest(entry.digest,index)) return false;
                selected_bytes+=entry.storage_bytes;
                ++size_;return true;
            }
            if(payload.size()!=(source_reference_format_?8U:40U)) return false;
            if (pending_context_frame_bytes_!=0) return false;
            std::uint64_t original=0;
            for(unsigned i=0;i<8;++i) original|=static_cast<std::uint64_t>(payload[i])<<(8U*i);
            if(!original || original>=after.records) return false;
            std::size_t low=0,high=size_;
            while(low<high) {
                const auto middle=low+(high-low)/2;
                if(entry_at(middle).before.records+1<original) low=middle+1;
                else high=middle;
            }
            if(low<size_ && entry_at(low).before.records+1==original) {
                const auto n=low;
                auto& entry=entry_at(n);
                HubRuleDecisionIntent intent;Bytes exact;security::Key32 digest{};
                if(entry.completed || !read(entry,selected,intent) ||
                   !HubCheckpointCodec::encode_intent(intent,exact) || !crypto_.hmac_sha256(key_,exact,digest) ||
                   !crypto_.constant_time_equal(digest.data(),entry.payload_digest.data(),digest.size()) ||
                   (!source_reference_format_ && !crypto_.constant_time_equal(
                       digest.data(),payload.data()+8,digest.size()))) return false;
                if(!remove_pending_source(intent.source_event_key)) return false;
                if(!remove_pending_from_compaction(n))return false;
                auto& selected_bytes=entry.protected_intent?protected_selected_bytes_:ordinary_selected_bytes_;
                auto& pending=entry.protected_intent?protected_pending_:ordinary_pending_;
                const auto completion_bytes=after.bytes-before.bytes;
                if(pending==0 || completion_bytes>UINT64_MAX-selected_bytes) return false;
                entry.payload_digest=digest;entry.completed=true;
                entry.storage_bytes+=completion_bytes;selected_bytes+=completion_bytes;
                --pending;--pending_;return true;
            }
            return false;
        }
        if(kind!=IntentStreamKind::Full && kind!=IntentStreamKind::Compact) return false;
        if (pending_context_frame_bytes_!=0 && kind!=IntentStreamKind::Compact) return false;
        HubRuleDecisionIntent intent;
        const auto* context=current_context_==no_context?nullptr:&contexts_[current_context_];
        if(!RuleIntentRecordCodec::decode(kind==IntentStreamKind::Full?
            RuleIntentRecordCodec::Encoding::Full:RuleIntentRecordCodec::Encoding::Compact,payload,context,intent)) return false;
        Entry entry;entry.before=before;entry.context=kind==IntentStreamKind::Compact?current_context_:no_context;
        entry.storage_bytes=after.bytes-before.bytes+pending_context_frame_bytes_;
        pending_context_frame_bytes_=0;
        entry.protected_intent=protected_intent(intent);
        Bytes canonical;
        if(!id_digest(intent.decision_id(),entry.digest) ||
           !HubCheckpointCodec::encode_intent(intent,canonical) ||
           !crypto_.hmac_sha256(key_,canonical,entry.payload_digest) ||
           size_>=std::numeric_limits<std::uint32_t>::max() || !reserve(size_+1) ||
           !reserve_digest_index(size_+1)) return false;
        std::size_t existing=0;bool found=false;
        if(!find_digest(entry.digest,existing,found) || found) return false;
        auto& selected_bytes=entry.protected_intent?protected_selected_bytes_:ordinary_selected_bytes_;
        auto& class_pending=entry.protected_intent?protected_pending_:ordinary_pending_;
        if(entry.storage_bytes>UINT64_MAX-selected_bytes || class_pending==UINT64_MAX) return false;
        entry.payload_frame_bytes=after.bytes-before.bytes;
        if(entry.payload_frame_bytes>UINT64_MAX-pending_payload_frame_bytes_)return false;
        const auto index=size_;
        if(kind==IntentStreamKind::Compact) {
            if(entry.context>=context_frame_bytes_.size())return false;
            entry.previous_compact=compact_tail_;
            entry.context_linked=true;
            if(compact_tail_==no_entry || entry_at(compact_tail_).context!=entry.context) {
                if(context_frame_bytes_[entry.context]>UINT64_MAX-copy_context_frame_bytes_)return false;
                copy_context_frame_bytes_+=context_frame_bytes_[entry.context];
            }
            if(compact_tail_!=no_entry)entry_at(compact_tail_).next_compact=index;
            compact_tail_=index;
        }
        pending_payload_frame_bytes_+=entry.payload_frame_bytes;
        const auto entry_index=size_;
        entry_at(entry_index)=entry;
        if(!insert_digest(entry.digest,entry_index)) return false;
        if(!add_pending_source(intent.source_event_key)) return false;
        selected_bytes+=entry.storage_bytes;
        ++class_pending;++size_;++pending_;return true;
    }
    RuleIntentStream& stream_;
    security::CommissioningCrypto& crypto_;
    security::Key32 key_{};
    IntentStreamReference selected_{};
    std::vector<RuleIntentRecordCodec::Context> contexts_;
    std::uint32_t current_context_{no_context};
    std::uint64_t pending_context_frame_bytes_{0};
    std::uint64_t pending_payload_frame_bytes_{0};
    std::uint64_t copy_context_frame_bytes_{0};
    std::vector<std::uint64_t> context_frame_bytes_;
    std::size_t compact_tail_{no_entry};
    std::vector<Entry*> entry_blocks_;
    std::size_t size_{0},capacity_{0},pending_{0};
    std::uint32_t* digest_index_{nullptr};
    std::size_t digest_index_capacity_{0};
    SourceEntry* source_index_{nullptr};
    std::size_t source_index_capacity_{0},source_index_size_{0},source_index_tombstones_{0};
    std::uint64_t ordinary_selected_bytes_{0},protected_selected_bytes_{0};
    std::uint64_t ordinary_pending_{0},protected_pending_{0};
    std::uint8_t tombstone_version_{10};
    bool source_reference_format_{false};
};

} // namespace gs::hub::storage
