#pragma once

#include "storage/rule_intent_record_codec.hpp"
#include "storage/rule_intent_stream.hpp"

#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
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
    ~RuleIntentLedger() { release(entries_); crypto_.secure_zero(key_.data(),key_.size()); }
    RuleIntentLedger(const RuleIntentLedger&) = delete;
    RuleIntentLedger& operator=(const RuleIntentLedger&) = delete;

    bool recover(const IntentStreamReference& selected, std::uint8_t tombstone_version = 10) {
        if (tombstone_version < 8 || tombstone_version > 10) return false;
        // Recovery can follow a compaction which removed many completed
        // decisions. Drop the old high-water index before reconstructing the
        // selected prefix so local metadata follows current obligations.
        release(entries_);entries_=nullptr;size_=0;capacity_=0;pending_=0;
        contexts_.clear(); context_frame_bytes_.clear(); current_context_=no_context;
        pending_context_frame_bytes_=0;
        pending_payload_frame_bytes_=0;copy_context_frame_bytes_=0;
        compact_tail_=no_entry;
        selected_={}; selected_.bank=selected.bank;
        tombstone_version_=tombstone_version;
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
    // Upper bound for the actual alternate-bank candidate: unresolved payload
    // frames plus the selected context runs needed to replay them. Completed
    // tombstones and future completion escrow are not copied by compact_to().
    std::uint64_t pending_compaction_bytes() const {
        return pending_==0?0:pending_payload_frame_bytes_+copy_context_frame_bytes_;
    }
    std::uint64_t future_completion_bytes() const { return pending_ * completion_frame_bytes; }
    std::uint64_t ordinary_selected_bytes() const {
        std::uint64_t bytes=0;
        for(std::size_t n=0;n<size_;++n) if(!entries_[n].protected_intent) bytes+=entries_[n].storage_bytes;
        return bytes;
    }
    std::uint64_t protected_selected_bytes() const {
        std::uint64_t bytes=0;
        for(std::size_t n=0;n<size_;++n) if(entries_[n].protected_intent) bytes+=entries_[n].storage_bytes;
        return bytes;
    }
    std::uint64_t ordinary_future_completion_bytes() const {
        std::uint64_t count=0;
        for(std::size_t n=0;n<size_;++n)
            if(!entries_[n].completed && !entries_[n].protected_intent) ++count;
        return count*completion_frame_bytes;
    }
    std::uint64_t protected_future_completion_bytes() const {
        std::uint64_t count=0;
        for(std::size_t n=0;n<size_;++n)
            if(!entries_[n].completed && entries_[n].protected_intent) ++count;
        return count*completion_frame_bytes;
    }
    std::size_t index_bytes() const { return capacity_ * sizeof(Entry); }

    bool find(const std::string& id, HubRuleDecisionIntent& intent, bool& found, bool& completed) {
        found=false;completed=false;
        security::Key32 digest{};
        if (!id_digest(id,digest)) return false;
        for (std::size_t n=0;n<size_;++n) {
            const auto& entry=entries_[n];
            if (entry.digest != digest) continue;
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
        for (std::size_t n=0;n<size_;++n) {
            const auto& entry=entries_[n];
            if (entry.digest!=id_hash) continue;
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
            if (entries_[n].completed) continue;
            HubRuleDecisionIntent intent;
            if (!read(entries_[n],selected_,intent)) {out.clear();return false;}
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
        for (std::size_t n=0;n<size_;++n) {
            const auto& entry=entries_[n];
            if (entry.completed) continue;
            HubRuleDecisionIntent intent;
            if (!entry.has_payload || !read(entry,selected_,intent)) return false;
            if (intent.source_event_key==source_event_key) {
                pending=true;
                return true;
            }
        }
        return true;
    }

    bool prepare_additions(const std::vector<HubRuleDecisionIntent>& additions,
                           std::vector<IntentStreamFrame>& frames, std::uint64_t& ordinary_growth,
                           std::uint64_t& protected_growth) {
        frames.clear();
        ordinary_growth=0;
        protected_growth=0;
        if (!reserve(size_+additions.size())) return false;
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
            if (!RuleIntentRecordCodec::encode(intent,context?&*context:nullptr,encoding,payload)) return false;
            frames.push_back({encoding==RuleIntentRecordCodec::Encoding::Full?
                IntentStreamKind::Full:IntentStreamKind::Compact,std::move(payload)});
            auto liability=completion_frame_bytes;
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
        for (std::size_t n=0;n<size_;++n) {
            auto& entry=entries_[n];
            if (entry.completed) continue;
            if (entry.digest!=digest) continue;
            HubRuleDecisionIntent intent;
            if (!read(entry,selected_,intent) || intent.decision_id()!=receipt.decision_id ||
                !intent.origin_bound() || intent.origin_home_id!=receipt.home_id ||
                intent.origin_hub_device_id!=receipt.hub_device_id ||
                intent.origin_ownership_epoch!=receipt.ownership_epoch) return false;
            Bytes exact;
            security::Key32 payload_digest{};
            if (!HubCheckpointCodec::encode_intent(intent,exact) ||
                !crypto_.hmac_sha256(key_,exact,payload_digest)) return false;
            frame.kind=IntentStreamKind::Completed;
            frame.plaintext.clear();
            for(unsigned i=0;i<8;++i) frame.plaintext.push_back((entry.before.records+1)>>(8U*i));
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
            const auto& entry=entries_[n];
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
            const auto& entry=entries_[n];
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

private:
    using Bytes=security::Bytes;
    static constexpr std::uint32_t no_context=UINT32_MAX;
    static constexpr std::size_t no_entry=std::numeric_limits<std::size_t>::max();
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
    bool reserve(std::size_t wanted) {
        if (wanted<=capacity_) return true;
        if (capacity_>std::numeric_limits<std::size_t>::max()/2) return false;
        const auto capacity=std::max<std::size_t>(64,std::max(wanted,capacity_*2));
        if (capacity>std::numeric_limits<std::size_t>::max()/sizeof(Entry)) return false;
        auto* replacement=static_cast<Entry*>(allocate(capacity*sizeof(Entry)));
        if (!replacement) return false;
        for (std::size_t i=0;i<capacity;++i) ::new (replacement+i) Entry{};
        if (size_) std::copy_n(entries_,size_,replacement);
        release(entries_);entries_=replacement;capacity_=capacity;return true;
    }
    bool remove_pending_from_compaction(std::size_t index) {
        if(index>=size_)return false;
        auto& entry=entries_[index];
        if(entry.completed || entry.payload_frame_bytes>pending_payload_frame_bytes_)return false;
        pending_payload_frame_bytes_-=entry.payload_frame_bytes;
        if(!entry.context_linked)return true;
        if(entry.context>=context_frame_bytes_.size())return false;
        const auto previous=entry.previous_compact;
        const auto next=entry.next_compact;
        if(previous!=no_entry && (previous>=size_ || !entries_[previous].context_linked))return false;
        if(next!=no_entry && (next>=size_ || !entries_[next].context_linked))return false;
        const bool entry_starts_run=previous==no_entry || entries_[previous].context!=entry.context;
        if(entry_starts_run) {
            const auto amount=context_frame_bytes_[entry.context];
            if(amount>copy_context_frame_bytes_)return false;
            copy_context_frame_bytes_-=amount;
        }
        if(next!=no_entry) {
            const auto next_context=entries_[next].context;
            if(next_context>=context_frame_bytes_.size())return false;
            const bool old_next_starts_run=next_context!=entry.context;
            if(old_next_starts_run) {
                const auto amount=context_frame_bytes_[next_context];
                if(amount>copy_context_frame_bytes_)return false;
                copy_context_frame_bytes_-=amount;
            }
            const bool new_next_starts_run=previous==no_entry ||
                entries_[previous].context!=next_context;
            if(new_next_starts_run)copy_context_frame_bytes_+=context_frame_bytes_[next_context];
        }
        if(previous!=no_entry)entries_[previous].next_compact=next;
        if(next!=no_entry)entries_[next].previous_compact=previous;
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
            if (!RuleIntentRecordCodec::decode_context(payload,crypto_,key_,context)) return false;
            const auto frame_bytes=after.bytes-before.bytes;
            for(std::size_t n=0;n<contexts_.size();++n) if(contexts_[n].digest==context.digest) {
                if (!(contexts_[n].binding==context.binding) || n>=context_frame_bytes_.size() ||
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
                   !reserve(size_+1)) return false;
                for(std::size_t n=0;n<size_;++n) if(entries_[n].digest==entry.digest) return false;
                entries_[size_++]=entry;return true;
            }
            if(payload.size()!=40) return false;
            if (pending_context_frame_bytes_!=0) return false;
            std::uint64_t original=0;
            for(unsigned i=0;i<8;++i) original|=static_cast<std::uint64_t>(payload[i])<<(8U*i);
            if(!original || original>=after.records) return false;
            for(std::size_t n=0;n<size_;++n) if(entries_[n].before.records+1==original) {
                auto& entry=entries_[n];
                HubRuleDecisionIntent intent;Bytes exact;security::Key32 digest{};
                if(entry.completed || !read(entry,selected,intent) ||
                   !HubCheckpointCodec::encode_intent(intent,exact) || !crypto_.hmac_sha256(key_,exact,digest) ||
                   !crypto_.constant_time_equal(digest.data(),payload.data()+8,digest.size())) return false;
                if(!remove_pending_from_compaction(n))return false;
                entry.payload_digest=digest;entry.completed=true;
                entry.storage_bytes+=after.bytes-before.bytes;--pending_;return true;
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
           !crypto_.hmac_sha256(key_,canonical,entry.payload_digest) || !reserve(size_+1)) return false;
        for(std::size_t n=0;n<size_;++n) if(entries_[n].digest==entry.digest) return false;
        entry.payload_frame_bytes=after.bytes-before.bytes;
        if(entry.payload_frame_bytes>UINT64_MAX-pending_payload_frame_bytes_)return false;
        const auto index=size_;
        if(kind==IntentStreamKind::Compact) {
            if(entry.context>=context_frame_bytes_.size())return false;
            entry.previous_compact=compact_tail_;
            entry.context_linked=true;
            if(compact_tail_==no_entry || entries_[compact_tail_].context!=entry.context) {
                if(context_frame_bytes_[entry.context]>UINT64_MAX-copy_context_frame_bytes_)return false;
                copy_context_frame_bytes_+=context_frame_bytes_[entry.context];
            }
            if(compact_tail_!=no_entry)entries_[compact_tail_].next_compact=index;
            compact_tail_=index;
        }
        pending_payload_frame_bytes_+=entry.payload_frame_bytes;
        entries_[size_++]=entry;++pending_;return true;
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
    Entry* entries_{nullptr};
    std::size_t size_{0},capacity_{0},pending_{0};
    std::uint8_t tombstone_version_{10};
};

} // namespace gs::hub::storage
