#include "storage/runtime_state_store.hpp"
#include "storage/rule_intent_stream.hpp"
#include "storage/rule_intent_ledger.hpp"
#include "storage/journal.hpp"
#include "storage/durable_event_outbox.hpp"
#include "cloud_sync/cloud_sync.hpp"
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace gs::hub::storage {
namespace {
using security::Bytes;
void u64(Bytes& b, std::uint64_t n) { for (unsigned i=0;i<8;++i) b.push_back(n>>(i*8)); }
void u32(Bytes& b, std::uint32_t n) { for (unsigned i=0;i<4;++i) b.push_back(n>>(i*8)); }
std::uint64_t get(const Bytes& b, std::size_t p) {
    std::uint64_t n=0; for(unsigned i=0;i<8;++i) n|=std::uint64_t(b[p+i])<<(8*i); return n;
}
std::uint32_t get32(const Bytes& b, std::size_t p) {
    return std::uint32_t(b[p]) | (std::uint32_t(b[p+1])<<8) |
        (std::uint32_t(b[p+2])<<16) | (std::uint32_t(b[p+3])<<24);
}
constexpr const char* kIdentities="identity.log";
constexpr const char* kHead="identity.head";
constexpr const char* kCheckpoint="application.head";
constexpr std::array<std::uint8_t, 4> kIntentSelectionMagicV8{'G','S','I',8};
constexpr std::array<std::uint8_t, 4> kIntentSelectionMagicV9{'G','S','I',9};
constexpr std::array<std::uint8_t, 4> kIntentSelectionMagic{'G','S','I',10};
constexpr std::array<std::uint8_t, 4> kSemanticSelectionMagic{'G','S','I',11};
constexpr std::array<std::uint8_t, 4> kSemanticProgressiveSelectionMagic{'G','S','I',12};
constexpr std::array<std::uint8_t, 4> kSemanticReferenceSelectionMagic{'G','S','I',13};
constexpr std::array<std::uint8_t, 4> kSemanticLineageSelectionMagic{'G','S','I',14};
constexpr std::size_t kMaximumIdentityAuthorityContexts = 64;
constexpr std::size_t kIntentSelectionBytes = 65;
constexpr std::size_t kIntentLineageSelectionBytes = kIntentSelectionBytes + 40;
bool parse_semantic_event_key(const std::string& text, EventKey& key) {
    const auto number = [&](std::size_t& at, char terminator, std::uint64_t& value) {
        if (at >= text.size()) return false;
        const auto begin = text.data() + at;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(begin, end, value);
        if (parsed.ec != std::errc{} || parsed.ptr == begin || parsed.ptr == end ||
            *parsed.ptr != terminator) return false;
        at = static_cast<std::size_t>(parsed.ptr - text.data()) + 1U;
        return true;
    };
    if (text.empty() || text[0] != 'p') return false;
    std::size_t at = 1;
    std::uint64_t physical_size = 0, source_size = 0;
    if (!number(at, ':', physical_size) || physical_size == 0 || physical_size > 64 ||
        physical_size > text.size() - at) return false;
    std::string physical = text.substr(at, static_cast<std::size_t>(physical_size));
    at += static_cast<std::size_t>(physical_size);
    if (at >= text.size() || text[at++] != 'n' ||
        !number(at, ':', source_size) || source_size == 0 || source_size > 24 ||
        source_size > text.size() - at) return false;
    std::string source = text.substr(at, static_cast<std::size_t>(source_size));
    at += static_cast<std::size_t>(source_size);
    std::uint64_t session = 0, sequence = 0;
    if (at >= text.size() || text[at++] != 's' || !number(at, 'q', session) ||
        at > text.size() || session == 0) return false;
    if (at >= text.size()) return false;
    const auto begin = text.data() + at;
    const auto parsed = std::from_chars(begin, text.data() + text.size(), sequence);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || sequence == 0)
        return false;
    key = EventKey{std::move(source), session, sequence, std::move(physical)};
    return key.str() == text;
}
void* allocate_identity_index(std::size_t bytes) {
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return std::malloc(bytes);
#endif
}
void free_identity_index(void* memory) {
#ifdef ESP_PLATFORM
    heap_caps_free(memory);
#else
    std::free(memory);
#endif
}
std::size_t digest_slot(const security::Key32& digest) {
    std::size_t value = 0;
    for (std::size_t i = 0; i < sizeof(value); ++i)
        value = (value << 8U) | digest[i];
    return value;
}
}
struct RuntimeStateStore::IdentityIndexEntry {
    security::Key32 digest{};
    std::uint64_t ordinal{0};
    std::uint32_t offset{0};
    bool occupied{false};
};
bool IdentityOwnerEvidence::authenticated() const {
    return enrollment_slot < 10 && enrollment_generation != 0 &&
        std::any_of(binding_digest.begin(), binding_digest.end(),
                    [](std::uint8_t b) { return b != 0; });
}
RuntimeStateStore::RuntimeStateStore(RuntimeStateFiles& f, security::CommissioningCrypto& c,
        const security::Key32& master, bool semantic_candidate_allowed)
    : semantic_candidate_allowed_(semantic_candidate_allowed), files_(f), crypto_(c) {
    const Bytes label{'g','s','-','r','u','n','t','i','m','e','-','v','1'};
    key_valid_=std::any_of(master.begin(),master.end(),[](std::uint8_t b){return b!=0;}) &&
        crypto_.hkdf_sha256(master,label,label,key_);
}
RuntimeStateStore::~RuntimeStateStore() {
    clear_identity_index();
    if (identity_index_ != nullptr) free_identity_index(identity_index_);
    crypto_.secure_zero(key_.data(),key_.size());
}
void RuntimeStateStore::clear_identity_index() {
    if (identity_index_ != nullptr)
        crypto_.secure_zero(identity_index_, identity_index_capacity_ * sizeof(IdentityIndexEntry));
    identity_index_size_ = 0;
}
bool RuntimeStateStore::reserve_identity_index(std::size_t required) {
    if (required > std::numeric_limits<std::size_t>::max() / 2U) return false;
    const auto minimum = std::max<std::size_t>(64U, required * 2U);
    if (identity_index_capacity_ >= minimum) return true;
    std::size_t next = identity_index_capacity_ == 0 ? 64U : identity_index_capacity_;
    while (next < minimum) {
        if (next > std::numeric_limits<std::size_t>::max() / 2U) return false;
        next *= 2U;
    }
    if (next > std::numeric_limits<std::size_t>::max() / sizeof(IdentityIndexEntry))
        return false;
    auto* replacement = static_cast<IdentityIndexEntry*>(
        allocate_identity_index(next * sizeof(IdentityIndexEntry)));
    if (replacement == nullptr) return false;
    for (std::size_t i = 0; i < next; ++i)
        ::new (static_cast<void*>(replacement + i)) IdentityIndexEntry{};
    for (std::size_t i = 0; i < identity_index_capacity_; ++i) {
        const auto& old = identity_index_[i];
        if (!old.occupied) continue;
        auto at = digest_slot(old.digest) & (next - 1U);
        while (replacement[at].occupied) at = (at + 1U) & (next - 1U);
        replacement[at] = old;
    }
    if (identity_index_ != nullptr) {
        crypto_.secure_zero(identity_index_, identity_index_capacity_ * sizeof(IdentityIndexEntry));
        free_identity_index(identity_index_);
    }
    identity_index_ = replacement;
    identity_index_capacity_ = next;
    return true;
}
bool RuntimeStateStore::insert_identity_index(const std::string& key,
        std::uint64_t ordinal, std::uint32_t offset) {
    if (key.empty() || ordinal == 0 || !reserve_identity_index(identity_index_size_ + 1U))
        return false;
    security::Key32 digest{};
    const auto key_bytes = security::Bytes(key.begin(), key.end());
    if (!crypto_.hmac_sha256(key_, key_bytes, digest)) return false;
    auto at = digest_slot(digest) & (identity_index_capacity_ - 1U);
    while (identity_index_[at].occupied) {
        if (identity_index_[at].digest == digest) {
            crypto_.secure_zero(digest.data(), digest.size());
            return false;
        }
        at = (at + 1U) & (identity_index_capacity_ - 1U);
    }
    identity_index_[at].digest = digest;
    identity_index_[at].ordinal = ordinal;
    identity_index_[at].offset = offset;
    identity_index_[at].occupied = true;
    ++identity_index_size_;
    crypto_.secure_zero(digest.data(), digest.size());
    return true;
}
bool RuntimeStateStore::find_identity_index(const std::string& key,
        std::uint64_t& ordinal, std::uint32_t& offset, bool& found) {
    ordinal = 0; offset = 0; found = false;
    if (key.empty()) return false;
    if (identity_index_size_ == 0) return true;
    security::Key32 digest{};
    const auto key_bytes = security::Bytes(key.begin(), key.end());
    if (!crypto_.hmac_sha256(key_, key_bytes, digest)) return fault();
    auto at = digest_slot(digest) & (identity_index_capacity_ - 1U);
    for (std::size_t probes = 0; probes < identity_index_capacity_; ++probes) {
        const auto& entry = identity_index_[at];
        if (!entry.occupied) break;
        if (entry.digest == digest) {
            std::string stored_key;
            std::optional<std::uint16_t> minute;
            security::Bytes frame;
            if (!record_at(entry.offset, entry.ordinal, stored_key, minute, frame,
                           nullptr,nullptr,nullptr,active_identity_file_.c_str()) ||
                stored_key != key) {
                crypto_.secure_zero(digest.data(), digest.size());
                return fault();
            }
            ordinal = entry.ordinal;
            offset = entry.offset;
            found = true;
            break;
        }
        at = (at + 1U) & (identity_index_capacity_ - 1U);
    }
    crypto_.secure_zero(digest.data(), digest.size());
    return true;
}
bool RuntimeStateStore::seal(std::uint8_t type, std::uint64_t ordinal,
        const Bytes& plain, Bytes& out) {
    if(!key_valid_) return false;
    Bytes aad{'G','S','R',1,type}; u64(aad,ordinal);
    security::Nonce12 nonce{}; security::GcmTag tag{}; Bytes cipher;
    if(!crypto_.random_bytes(nonce.data(),nonce.size()) ||
       !crypto_.seal_aes256_gcm(key_,nonce,aad,plain,cipher,tag)) return false;
    out=aad; out.insert(out.end(),nonce.begin(),nonce.end());
    out.insert(out.end(),tag.begin(),tag.end()); out.insert(out.end(),cipher.begin(),cipher.end());
    return true;
}
bool RuntimeStateStore::open(std::uint8_t type, const Bytes& blob,
        std::uint64_t& ordinal, Bytes& plain) {
    if(blob.size()<41 || blob[0]!='G'||blob[1]!='S'||blob[2]!='R'||blob[3]!=1||blob[4]!=type)
        return false;
    ordinal=get(blob,5); security::Nonce12 nonce{}; security::GcmTag tag{};
    std::copy_n(blob.begin()+13,12,nonce.begin()); std::copy_n(blob.begin()+25,16,tag.begin());
    return crypto_.open_aes256_gcm(key_,nonce,Bytes(blob.begin(),blob.begin()+13),
                                Bytes(blob.begin()+41,blob.end()),tag,plain);
}
bool RuntimeStateStore::read_object(const char* name, Bytes& out, bool& found,
                                    std::size_t maximum) {
    std::uint32_t n=0; out.clear();
    if(!files_.state_size(name,found,n)) return false;
    if(!found) return true;
    if(n==0 || n>maximum) return false;
    out.resize(n); return files_.state_read(name,0,out.data(),out.size());
}
bool RuntimeStateStore::read_checkpoint_object(Bytes& plain, std::uint64_t& boundary, bool& found) {
    Bytes blob;
    if(!read_object(kCheckpoint,blob,found,maximum_checkpoint_bytes+41)) return fault();
    if(!found) { plain.clear(); boundary=0; return true; }
    checkpoint_bytes_=blob.size();
    if (blob.size()>4 && (blob[4]==5 || blob[4]==6)) {
        // Incompatible readers reject the authenticated object type before
        // inspecting or truncating either selected ledger.
        const bool lineage=blob[4]==6;
        const auto& magic=lineage?kSemanticLineageSelectionMagic:kSemanticReferenceSelectionMagic;
        if (!semantic_candidate_allowed_ || !open(blob[4],blob,boundary,plain) ||
            plain.size()<4 || !std::equal(magic.begin(),magic.end(),plain.begin())) return fault();
        semantic_result_references_=true;
        semantic_checkpoint_lineage_=lineage;
        return true;
    }
    return open(3,blob,boundary,plain) || fault();
}
bool RuntimeStateStore::ensure_intent_stream() {
    if (!intent_stream_) intent_stream_.reset(new (std::nothrow) RuleIntentStream(files_, crypto_, key_));
    if (intent_stream_ && !intent_ledger_)
        intent_ledger_.reset(new (std::nothrow) RuleIntentLedger(*intent_stream_,crypto_,key_));
    return intent_ledger_ != nullptr;
}
void RuntimeStateStore::set_intent_selection(const IntentStreamReference& reference,
        std::uint64_t future_completion, IntentStreamLimits limits) {
    selected_intent_reference_=reference;
    intent_selected_bytes_=reference.bytes;
    intent_completion_bytes_=future_completion;
    intent_compaction_bytes_=intent_ledger_->pending_compaction_bytes();
    intent_limits_=limits;
    const auto protected_used=intent_ledger_->protected_selected_bytes()+
        intent_ledger_->protected_future_completion_bytes();
    intent_protected_remaining_bytes_=limits.protected_bytes-
        std::min<std::uint64_t>(limits.protected_bytes,protected_used);
}
bool RuntimeStateStore::decode_checkpoint_selection(Bytes& plain) {
    const bool v8 = plain.size() >= kIntentSelectionMagicV8.size() &&
        std::equal(kIntentSelectionMagicV8.begin(), kIntentSelectionMagicV8.end(), plain.begin());
    const bool v9 = plain.size() >= kIntentSelectionMagicV9.size() &&
        std::equal(kIntentSelectionMagicV9.begin(), kIntentSelectionMagicV9.end(), plain.begin());
    const bool v10 = plain.size() >= kIntentSelectionMagic.size() &&
        std::equal(kIntentSelectionMagic.begin(), kIntentSelectionMagic.end(), plain.begin());
    const bool semantic = plain.size() >= kSemanticSelectionMagic.size() &&
        std::equal(kSemanticSelectionMagic.begin(), kSemanticSelectionMagic.end(), plain.begin());
    const bool semantic_progressive = plain.size() >= kSemanticProgressiveSelectionMagic.size() &&
        std::equal(kSemanticProgressiveSelectionMagic.begin(),
                   kSemanticProgressiveSelectionMagic.end(), plain.begin());
    const bool lineage=plain.size()>=4 &&
        std::equal(kSemanticLineageSelectionMagic.begin(),kSemanticLineageSelectionMagic.end(),plain.begin());
    const bool semantic_references=lineage || (plain.size()>=4 &&
        std::equal(kSemanticReferenceSelectionMagic.begin(),kSemanticReferenceSelectionMagic.end(),plain.begin()));
    if ((semantic || semantic_progressive || semantic_references) && !semantic_candidate_allowed_) return fault();
    if (semantic_references!=semantic_result_references_ || lineage!=semantic_checkpoint_lineage_) return fault();
    if (!v8 && !v9 && !v10 && !semantic && !semantic_progressive && !semantic_references) {
        semantic_selection_ = false;
        semantic_progressive_reserve_ = false;
        selected_intent_reference_.reset();
        intent_selected_bytes_ = 0;
        intent_completion_bytes_ = 0;
        intent_protected_remaining_bytes_ = 0;
        intent_compaction_bytes_ = 0;
        intent_limits_ = {};
        return true;
    }
    const auto header_bytes=lineage?kIntentLineageSelectionBytes:kIntentSelectionBytes;
    if (plain.size() <= header_bytes) return fault();
    IntentStreamReference reference;
    reference.bank = plain[4];
    reference.bytes = get32(plain,5);
    reference.records = get(plain,9);
    std::copy_n(plain.begin()+17,32,reference.digest.begin());
    const auto future_completion = get(plain,49);
    const IntentStreamLimits limits{get32(plain,57),get32(plain,61)};
    if (future_completion > UINT32_MAX || !limits.maximum_bytes ||
        limits.protected_bytes > limits.maximum_bytes ||
        reference.bytes > limits.maximum_bytes || future_completion > limits.maximum_bytes-reference.bytes ||
        !ensure_intent_stream()) return fault();
    const bool selection_changed=!selected_intent_reference_ ||
        !(*selected_intent_reference_==reference);
    if ((selection_changed &&
         !intent_ledger_->recover(reference,(v10 || semantic || semantic_progressive || semantic_references)?10:(v9?9:8),semantic_references)) ||
        (!selection_changed && !intent_ledger_->selected_reference_matches(reference)) ||
        future_completion!=intent_ledger_->future_completion_bytes()) return fault();
    semantic_selection_ = semantic || semantic_progressive || semantic_references;
    semantic_progressive_reserve_ = semantic_progressive || semantic_references;
    set_intent_selection(reference,future_completion,limits);
    // After the authenticated selected prefix has been reconstructed, only
    // the other bank is unselected. Recover/advance already authenticated the
    // selected prefix; cleanup is needed only when a different root is first
    // adopted, not on every proof query against the same selected root.
    if (selection_changed && !inspection_only_ &&
        !intent_stream_->remove_unselected_bank(reference)) return fault();
    plain.erase(plain.begin(), plain.begin()+header_bytes);
    return true;
}
bool RuntimeStateStore::encode_checkpoint_selection(const Bytes& plain,
        const std::optional<IntentStreamReference>& reference, std::uint64_t future_completion,
        IntentStreamLimits limits, Bytes& output) {
    if (!reference) { output = plain; return true; }
    const auto header_bytes=semantic_checkpoint_lineage_?kIntentLineageSelectionBytes:kIntentSelectionBytes;
    if (plain.empty() || plain.size() > maximum_checkpoint_bytes - header_bytes ||
        future_completion > UINT32_MAX) return false;
    const auto& magic = semantic_selection_
        ? (semantic_result_references_ ? (semantic_checkpoint_lineage_?kSemanticLineageSelectionMagic:kSemanticReferenceSelectionMagic) :
            (semantic_progressive_reserve_ ? kSemanticProgressiveSelectionMagic : kSemanticSelectionMagic))
        : kIntentSelectionMagic;
    output.assign(magic.begin(), magic.end());
    output.push_back(reference->bank);
    u32(output,reference->bytes);
    u64(output,reference->records);
    output.insert(output.end(),reference->digest.begin(),reference->digest.end());
    u64(output,future_completion);
    u32(output,limits.maximum_bytes);
    u32(output,limits.protected_bytes);
    if (semantic_checkpoint_lineage_) {
        // A checkpoint may change at the same input ordinal when a result is
        // completed, a timer fires, or the selected intent bank is copied.
        // Carry the authenticated identity-compaction anchor in each successor.
        u64(output,semantic_compaction_checkpoint_boundary_);
        output.insert(output.end(),semantic_compaction_checkpoint_digest_.begin(),
                      semantic_compaction_checkpoint_digest_.end());
    }
    output.insert(output.end(),plain.begin(),plain.end());
    return true;
}
bool RuntimeStateStore::load_checkpoint(Bytes& plain, std::uint64_t& boundary, bool& found) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return read_checkpoint_object(plain,boundary,found) && decode_checkpoint_selection(plain);
}
bool RuntimeStateStore::publish_checkpoint_object(const Bytes& plain, std::uint64_t boundary) {
    if(inspection_only_ || !healthy() || plain.empty() || plain.size()>maximum_checkpoint_bytes || boundary>count_)
        return fault();
    Bytes previous; std::uint64_t old_boundary=0; bool old_found=false;
    if(!read_checkpoint_object(previous,old_boundary,old_found)) return false;
    bool head_found=false;Bytes identity_head;
    if(!read_object(kHead,identity_head,head_found,2048))return fault();
    if(count_==0 && !head_found) {
        Bytes genesis;
        if(!seal(2,0,Bytes(32,0),genesis)||!files_.state_replace(kHead,genesis)||
           !read_object(kHead,identity_head,head_found,2048)||!head_found||identity_head!=genesis)
            return fault();
        // A crash here before the first checkpoint is safely unavailable.
    }
    if(old_found && old_boundary==boundary && previous==plain) return true;
    Bytes blob,verify; bool found=false;
    if(!seal(semantic_checkpoint_lineage_?6:(semantic_result_references_?5:3),boundary,plain,blob) || !files_.state_replace(kCheckpoint,blob) ||
       !read_object(kCheckpoint,verify,found,maximum_checkpoint_bytes+41) || !found || verify!=blob)
        return fault();
    checkpoint_bytes_=blob.size(); return true;
}
bool RuntimeStateStore::save_checkpoint(const Bytes& plain, std::uint64_t boundary) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    Bytes selected;
    if (!encode_checkpoint_selection(plain, selected_intent_reference_, intent_completion_bytes_, intent_limits_, selected) ||
        !publish_checkpoint_object(selected,boundary)) return false;
    return true;
}
bool RuntimeStateStore::intent_frame_budget(const std::vector<IntentStreamFrame>& frames,
        IntentStreamLimits limits, std::uint64_t future_completion_bytes,
        std::uint64_t ordinary_growth, std::uint64_t protected_growth,
        std::uint64_t& workspace, std::uint64_t* protected_consumed,
        std::uint8_t* failed_shared_charge, IntentAdmissionFailure* failure,
        bool accepted_completion) {
    workspace=0;
    if (protected_consumed) *protected_consumed=0;
    if (failed_shared_charge) *failed_shared_charge=UINT8_MAX;
    if (failure) *failure=IntentAdmissionFailure::None;
    if (!limits.maximum_bytes || limits.protected_bytes>limits.maximum_bytes) {
        if (failure) *failure=IntentAdmissionFailure::InvalidObligation;
        return false;
    }
    auto prior = selected_intent_reference_.value_or(IntentStreamReference{});
    std::uint64_t growth = 0;
    for (const auto& frame : frames) {
        if (frame.plaintext.empty() || frame.plaintext.size() > RuleIntentStream::maximum_plaintext) {
            if (failure) *failure=IntentAdmissionFailure::InvalidObligation;
            return false;
        }
        growth += RuleIntentStream::frame_overhead + frame.plaintext.size();
        if (growth + prior.bytes > limits.maximum_bytes) {
            if (failure) *failure=IntentAdmissionFailure::StreamLimit;
            return false;
        }
    }
    if (prior.bytes>limits.maximum_bytes) {
        if (failure) *failure=IntentAdmissionFailure::StreamLimit;
        return false;
    }
    if (future_completion_bytes > limits.maximum_bytes - prior.bytes - growth) {
        if (failure) *failure=IntentAdmissionFailure::CompletionReserve;
        return false;
    }
    if (ordinary_growth && intent_ledger_->ordinary_selected_bytes()+
            intent_ledger_->ordinary_future_completion_bytes()+ordinary_growth>
            limits.maximum_bytes-limits.protected_bytes) {
        if (failure) *failure=IntentAdmissionFailure::OrdinaryReserve;
        return false;
    }
    std::uint64_t total=0,used=0;
    if (!files_.state_capacity(total,used) || used>total) {
        if (failure) *failure=IntentAdmissionFailure::SharedCapacity;
        return fault();
    }
    if (limits.maximum_bytes>total) {
        if (failure) *failure=IntentAdmissionFailure::StreamLimit;
        return false;
    }
    const auto allocation_growth = LifecycleCapacity::rounded(prior.bytes + growth) -
        LifecycleCapacity::rounded(prior.bytes);
    const auto escrow_growth = future_completion_bytes > intent_completion_bytes_ ?
        future_completion_bytes - intent_completion_bytes_ : 0;
    const auto escrow_release = intent_completion_bytes_ > future_completion_bytes ?
        intent_completion_bytes_ - future_completion_bytes : 0;
    const auto protected_used=intent_ledger_->protected_selected_bytes()+
        intent_ledger_->protected_future_completion_bytes()+protected_growth;
    if (!semantic_progressive_reserve_ && protected_used>limits.protected_bytes) {
        if (failure) *failure=IntentAdmissionFailure::ProtectedReserve;
        return false;
    }
    const auto remaining_protected=protected_used>=limits.protected_bytes
        ? 0U : limits.protected_bytes-protected_used;
    const auto protected_reserve_growth=remaining_protected>intent_protected_remaining_bytes_?
        remaining_protected-intent_protected_remaining_bytes_:0;
    const auto protected_release=intent_protected_remaining_bytes_>remaining_protected?
        intent_protected_remaining_bytes_-remaining_protected:0;
    if (protected_consumed) *protected_consumed=protected_release;
    if (lifecycle_capacity_) {
        // A transaction containing only protected result growth may consume
        // the shared protected headroom reserved for those obligations. It
        // still reserves the intent stream's own remaining floor and every
        // exact future completion frame. Mixed/ordinary growth keeps the
        // global reserve intact.
        const bool protected_admission=accepted_completion ||
            (semantic_progressive_reserve_ && protected_growth!=0 && ordinary_growth==0);
        // An exact receipt completes an existing selected obligation. The
        // important-event admission reserve may already have been used by
        // its protected source event; completion is backed by its own future
        // frame escrow and must not require that admission reserve again.
        if (!lifecycle_capacity_->permits(total,used,allocation_growth+protected_reserve_growth,
                                         protected_admission,0,0,false,true,
                                         growth,escrow_growth,escrow_release,protected_release,
                                         failed_shared_charge)) {
            if (failure) *failure=IntentAdmissionFailure::SharedCapacity;
            return false;
        }
        const auto old_copy=lifecycle_capacity_->copy_bytes();
        const auto new_copy=lifecycle_capacity_->copy_bytes(0,0,growth,
            escrow_growth,escrow_release);
        const auto old_escrow=lifecycle_capacity_->intent_completion_workspace();
        const auto new_escrow=lifecycle_capacity_->intent_completion_workspace(growth,escrow_growth,escrow_release);
        const auto increase=allocation_growth+protected_reserve_growth+new_copy+new_escrow;
        // The caller passes protected_release separately to the outbox's
        // combined preflight. Subtracting it here would credit the same
        // protected capacity twice and admit an event without enough room to
        // publish its already escrowed completion later.
        const auto existing=old_copy+old_escrow;
        workspace=increase>existing?increase-existing:0;
    } else {
        workspace=allocation_growth+LifecycleCapacity::rounded(future_completion_bytes)+
            LifecycleCapacity::rounded(prior.bytes+growth+future_completion_bytes)+remaining_protected;
        if(workspace>total-used) {
            if (failure) *failure=IntentAdmissionFailure::SharedCapacity;
            return false;
        }
    }
    return true;
}
bool RuntimeStateStore::save_checkpoint_with_intent_frames(const Bytes& plain, std::uint64_t boundary,
        const std::vector<IntentStreamFrame>& frames, IntentStreamLimits limits,
        std::uint64_t future_completion_bytes, std::uint64_t ordinary_growth,
        std::uint64_t protected_growth, bool capacity_preflighted,
        IntentSelectionFailure* failure) {
    if (failure) *failure=IntentSelectionFailure::None;
    if (inspection_only_ || !healthy() || plain.empty() ||
        plain.size() > maximum_checkpoint_bytes - (semantic_checkpoint_lineage_?kIntentLineageSelectionBytes:kIntentSelectionBytes) || boundary > count_ ||
        future_completion_bytes > UINT32_MAX || !ensure_intent_stream()) {
        if (failure) *failure=IntentSelectionFailure::Preconditions;
        return false;
    }
    auto prior=selected_intent_reference_.value_or(IntentStreamReference{});
    if (!intent_stream_->prepare_append(prior)) {
        if (failure) *failure=IntentSelectionFailure::AppendPreparation;
        return fault();
    }
    if (capacity_preflighted) {
        // HubRuntime holds the shared lifecycle lock from its exact reducer,
        // identity, body and intent preflight through publication. The bytes
        // written earlier in that transaction replace the preflight growth;
        // recharging the same future workspace here would count both copies.
        if (!limits.maximum_bytes || limits.protected_bytes>limits.maximum_bytes ||
            prior.bytes>limits.maximum_bytes) {
            if (failure) *failure=IntentSelectionFailure::CapacityStreamLimit;
            return false;
        }
        if (future_completion_bytes>UINT32_MAX ||
            future_completion_bytes>limits.maximum_bytes-prior.bytes) {
            if (failure) *failure=IntentSelectionFailure::CapacityCompletionReserve;
            return false;
        }
        std::uint64_t growth=0;
        for (const auto& frame:frames) {
            if (frame.plaintext.empty() || frame.plaintext.size()>RuleIntentStream::maximum_plaintext ||
                frame.plaintext.size()+RuleIntentStream::frame_overhead>limits.maximum_bytes-prior.bytes-growth) {
                if (failure) *failure=IntentSelectionFailure::CapacityStreamLimit;
                return false;
            }
            growth+=RuleIntentStream::frame_overhead+frame.plaintext.size();
        }
        if (future_completion_bytes>limits.maximum_bytes-prior.bytes-growth) {
            if (failure) *failure=IntentSelectionFailure::CapacityCompletionReserve;
            return false;
        }
        if (ordinary_growth && intent_ledger_->ordinary_selected_bytes()+
                intent_ledger_->ordinary_future_completion_bytes()+ordinary_growth>
                limits.maximum_bytes-limits.protected_bytes) {
            if (failure) *failure=IntentSelectionFailure::CapacityOrdinaryReserve;
            return false;
        }
        if (!semantic_progressive_reserve_ && intent_ledger_->protected_selected_bytes()+
            intent_ledger_->protected_future_completion_bytes()+protected_growth>
                limits.protected_bytes) {
            if (failure) *failure=IntentSelectionFailure::CapacityProtectedReserve;
            return false;
        }
    } else {
        std::uint64_t workspace=0;
        if (!intent_frame_budget(frames,limits,future_completion_bytes,ordinary_growth,
                                 protected_growth,workspace)) {
            if (failure) *failure=IntentSelectionFailure::Capacity;
            return false;
        }
    }
    for (const auto& frame : frames) {
        IntentStreamReference next;
        if (!intent_stream_->stage(prior,frame.kind,frame.plaintext,limits.maximum_bytes,next)) {
            if (failure) *failure=IntentSelectionFailure::FrameAppend;
            return fault();
        }
        prior = next;
    }
    Bytes selected;
    if (!encode_checkpoint_selection(plain,prior,future_completion_bytes,limits,selected)) {
        if (failure) *failure=IntentSelectionFailure::SelectionEncoding;
        return fault();
    }
    if (!publish_checkpoint_object(selected,boundary)) {
        if (failure) *failure=IntentSelectionFailure::SelectionPublication;
        return fault();
    }
    if (!intent_ledger_->advance(prior)) {
        if (failure) *failure=IntentSelectionFailure::LedgerAdvance;
        return fault();
    }
    if (intent_ledger_->future_completion_bytes()!=future_completion_bytes) {
        if (failure) *failure=IntentSelectionFailure::AccountingMismatch;
        return fault();
    }
    set_intent_selection(prior,future_completion_bytes,limits);
    return true;
}
bool RuntimeStateStore::enable_rule_intent_stream(const Bytes& plain,std::uint64_t boundary,
        const std::vector<HubRuleDecisionIntent>& legacy, IntentStreamLimits limits,
        bool semantic_candidate) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (semantic_candidate && (!semantic_candidate_allowed_ || boundary != 0 ||
        count_ != 0 || committed_highwater_ != 0 || !legacy.empty())) return false;
    if (!healthy() || selected_intent_reference_ || !ensure_intent_stream() || legacy.size()>32 ||
        !intent_ledger_->recover(IntentStreamReference{},10,semantic_candidate)) return false;
    std::vector<IntentStreamFrame> frames;std::uint64_t ordinary=0,protected_bytes=0;
    if (!intent_ledger_->prepare_additions(legacy,frames,ordinary,protected_bytes)) return false;
    semantic_selection_ = semantic_candidate;
    semantic_progressive_reserve_ = semantic_candidate;
    semantic_result_references_ = semantic_candidate;
    semantic_checkpoint_lineage_ = semantic_candidate;
    const bool saved = save_checkpoint_with_intent_frames(plain,boundary,frames,limits,
        legacy.size()*intent_ledger_->selected_completion_frame_bytes(),ordinary,protected_bytes);
    if (!saved && semantic_candidate) return fault();
    return saved;
}
bool RuntimeStateStore::save_checkpoint_with_rule_intents(const Bytes& plain,std::uint64_t boundary,
        const std::vector<HubRuleDecisionIntent>& additions) {
    return save_checkpoint_with_rule_intents_impl(plain,boundary,additions,false,nullptr);
}
bool RuntimeStateStore::save_checkpoint_with_rule_intents_preflighted(const Bytes& plain,
        std::uint64_t boundary,const std::vector<HubRuleDecisionIntent>& additions,
        IntentSelectionFailure* failure) {
    return save_checkpoint_with_rule_intents_impl(plain,boundary,additions,true,failure);
}
bool RuntimeStateStore::save_checkpoint_with_rule_intents_impl(const Bytes& plain,std::uint64_t boundary,
        const std::vector<HubRuleDecisionIntent>& additions,bool capacity_preflighted,
        IntentSelectionFailure* failure) {
    if (failure) *failure=IntentSelectionFailure::None;
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (!healthy() || !selected_intent_reference_ || additions.size()>8) {
        if (failure) *failure=IntentSelectionFailure::Preconditions;
        return false;
    }
    if(additions.empty()) return save_checkpoint(plain,boundary);
    std::vector<IntentStreamFrame> frames;std::uint64_t ordinary=0,protected_bytes=0;
    if (!intent_ledger_->prepare_additions(additions,frames,ordinary,protected_bytes)) {
        if (failure) *failure=IntentSelectionFailure::AdditionLedger;
        return false;
    }
    std::uint64_t workspace=0;
    const auto future_completion=intent_completion_bytes_+
        additions.size()*intent_ledger_->selected_completion_frame_bytes();
    if (!capacity_preflighted && !intent_frame_budget(frames,intent_limits_,future_completion,
            ordinary,protected_bytes,workspace)) {
        if (!compact_rule_intent_stream() ||
            !intent_ledger_->prepare_additions(additions,frames,ordinary,protected_bytes) ||
            !intent_frame_budget(frames,intent_limits_,future_completion,ordinary,protected_bytes,workspace)) {
            if (failure) *failure=IntentSelectionFailure::Capacity;
            return false;
        }
    }
    return save_checkpoint_with_intent_frames(plain,boundary,frames,intent_limits_,future_completion,
        ordinary,protected_bytes,capacity_preflighted,failure);
}
bool RuntimeStateStore::complete_rule_intent(const Bytes& plain,std::uint64_t boundary,
        const HubRuleDecisionReceipt& receipt,IntentSelectionFailure* failure) {
    if (failure) *failure=IntentSelectionFailure::None;
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (!healthy() || !selected_intent_reference_ || intent_completion_bytes_<intent_ledger_->selected_completion_frame_bytes()) {
        if (failure) *failure=IntentSelectionFailure::Preconditions;
        return false;
    }
    IntentStreamFrame frame;
    if (!intent_ledger_->prepare_completion(receipt,frame)) {
        if (failure) *failure=IntentSelectionFailure::AdditionLedger;
        return false;
    }
    const auto future=intent_completion_bytes_-intent_ledger_->selected_completion_frame_bytes();
    std::uint64_t workspace=0;
    if (!intent_frame_budget({frame},intent_limits_,future,0,0,workspace,
                             nullptr,nullptr,nullptr,true)) {
        if (!compact_rule_intent_stream() || !intent_ledger_->prepare_completion(receipt,frame) ||
            !intent_frame_budget({frame},intent_limits_,future,0,0,workspace,
                                  nullptr,nullptr,nullptr,true)) {
            if (failure) *failure=IntentSelectionFailure::Capacity;
            return false;
        }
    }
    return save_checkpoint_with_intent_frames(plain,boundary,{std::move(frame)},intent_limits_,future,0,0,
                                              true,failure);
}
bool RuntimeStateStore::rule_intent_admission_workspace(const std::vector<HubRuleDecisionIntent>& additions,
        std::uint64_t& workspace, std::uint64_t& protected_consumed,
        std::uint8_t* failed_shared_charge, IntentAdmissionFailure* failure) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    workspace=0;
    protected_consumed=0;
    if (failed_shared_charge) *failed_shared_charge=UINT8_MAX;
    if (failure) *failure=IntentAdmissionFailure::None;
    if (!healthy() || !selected_intent_reference_ || additions.size()>8) {
        if (failure) *failure=IntentAdmissionFailure::InvalidObligation;
        return false;
    }
    if (additions.empty()) return true;
    std::vector<IntentStreamFrame> frames;std::uint64_t ordinary=0,protected_bytes=0;
    if (!intent_ledger_->prepare_additions(additions,frames,ordinary,protected_bytes)) {
        if (failure) *failure=IntentAdmissionFailure::InvalidObligation;
        return false;
    }
    if (intent_frame_budget(frames,intent_limits_,intent_completion_bytes_+
            additions.size()*intent_ledger_->selected_completion_frame_bytes(),ordinary,protected_bytes,workspace,
            &protected_consumed,failed_shared_charge,failure)) return true;
    if (!compact_rule_intent_stream()) {
        if (failure && *failure==IntentAdmissionFailure::None)
            *failure=IntentAdmissionFailure::SharedCapacity;
        return false;
    }
    if (!intent_ledger_->prepare_additions(additions,frames,ordinary,protected_bytes)) {
        if (failure) *failure=IntentAdmissionFailure::InvalidObligation;
        return false;
    }
    return intent_frame_budget(frames,intent_limits_,intent_completion_bytes_+
            additions.size()*intent_ledger_->selected_completion_frame_bytes(),ordinary,protected_bytes,workspace,
            &protected_consumed,failed_shared_charge,failure);
}
bool RuntimeStateStore::lookup_rule_intent(const std::string& id,HubRuleDecisionIntent& intent,bool& found,bool& completed) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && selected_intent_reference_ && intent_ledger_->find(id,intent,found,completed);
}
bool RuntimeStateStore::match_rule_intent(const HubRuleDecisionIntent& intent,bool& found,
        bool& exact,bool& completed) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && selected_intent_reference_ &&
        intent_ledger_->matches(intent,found,exact,completed);
}
bool RuntimeStateStore::compact_rule_intent_stream() {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (!healthy() || !selected_intent_reference_ || !ensure_intent_stream() ||
        !intent_stream_->scan(*selected_intent_reference_)) return false;
    const auto selected_before=*selected_intent_reference_;
    Bytes plain;std::uint64_t boundary=0;bool found=false;
    if (!read_checkpoint_object(plain,boundary,found) || !found ||
        !decode_checkpoint_selection(plain) || !selected_intent_reference_ ||
        !(*selected_intent_reference_==selected_before)) return fault();
    const auto target_bank=static_cast<std::uint8_t>(1U-selected_before.bank);
    std::uint64_t candidate_bytes=0,ordinary_candidate=0,protected_candidate=0;
    if (!intent_ledger_->compacted_size(candidate_bytes,ordinary_candidate,protected_candidate) ||
        candidate_bytes>=selected_before.bytes ||
        ordinary_candidate>candidate_bytes || protected_candidate!=candidate_bytes-ordinary_candidate ||
        candidate_bytes>UINT32_MAX ||
        intent_completion_bytes_>intent_limits_.maximum_bytes-candidate_bytes ||
        ordinary_candidate+intent_ledger_->ordinary_future_completion_bytes()>
            intent_limits_.maximum_bytes-intent_limits_.protected_bytes)
        return false;
    // Truncating the inactive bank is safe while the authenticated old root
    // still selects selected_before. It also removes a prior torn candidate.
    if (!intent_stream_->begin_compaction(selected_before,target_bank)) return fault();
    std::uint64_t total=0,used=0;
    if (!files_.state_capacity(total,used) || used>total) return fault();
    const auto candidate_allocation=LifecycleCapacity::rounded(candidate_bytes);
    const auto shared_workspace=lifecycle_capacity_
        ? std::max(candidate_allocation,lifecycle_capacity_->copy_bytes())
        : candidate_allocation+16U*1024U;
    if (lifecycle_capacity_) {
        // Reclamation preserves selected obligations and consumes the copy
        // workspace already reserved for their recovery and completion.
        if (!lifecycle_capacity_->permits(total,used,shared_workspace,true,0,0,true,true)) return false;
    } else if (shared_workspace>total-used) {
        return false;
    }
    IntentStreamReference candidate;
    if (!intent_ledger_->compact_to(target_bank,intent_limits_.maximum_bytes,candidate) ||
        candidate.bytes!=candidate_bytes) return fault();
    // Compare every authenticated replacement frame with the selected live
    // ledger before publishing. Avoid simultaneously allocating two complete
    // result indexes in PSRAM.
    if (!intent_ledger_->verify_compaction(candidate) ||
        intent_ledger_->future_completion_bytes()!=intent_completion_bytes_) return fault();
    Bytes replacement;
    if (!encode_checkpoint_selection(plain,candidate,intent_completion_bytes_,intent_limits_,replacement) ||
        !publish_checkpoint_object(replacement,boundary)) return fault();
    if (!intent_ledger_->recover(candidate,10,semantic_result_references_) ||
        intent_ledger_->future_completion_bytes()!=intent_completion_bytes_) return fault();
    set_intent_selection(candidate,intent_completion_bytes_,intent_limits_);
    if (!intent_stream_->remove_unselected_bank(candidate)) return fault();
    return true;
}
bool RuntimeStateStore::pending_rule_intents(std::size_t limit,std::vector<HubRuleDecisionIntent>& out) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && selected_intent_reference_ && intent_ledger_->pending(limit,out);
}
bool RuntimeStateStore::has_pending_rule_intent_source(const std::string& source_event_key,
        bool& pending) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    pending=false;
    if (!healthy()) return false;
    if (!selected_intent_reference_) return true;
    return intent_ledger_->has_pending_source(source_event_key,pending);
}
bool RuntimeStateStore::visit_selected_intent_frames(IntentFrameVisitor visitor, void* context) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && selected_intent_reference_ && ensure_intent_stream() &&
        intent_stream_->scan(*selected_intent_reference_,visitor,context);
}
std::optional<IntentStreamReference> RuntimeStateStore::selected_intent_reference() const {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy()?selected_intent_reference_:std::nullopt;
}
bool RuntimeStateStore::semantic_selection_active() const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && semantic_selection_ && selected_intent_reference_.has_value();
}

ReclaimResult RuntimeStateStore::compact_semantic_input_bodies(DurableEventOutbox& outbox,
        const RetirementAuthorization& authorization, const CloudAuthorityBinding& authority,
        BodyCompactionStats& stats, std::uint32_t safety_reserve_bytes) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    stats={};
    if (!lifecycle_capacity_ || !semantic_selection_active() ||
        !authorization.node_retired || !authorization.authority_current ||
        authority.home_id.empty() || authority.hub_device_id.empty() || !authority.ownership_epoch)
        return ReclaimResult::InvalidAuthorization;
    Bytes checkpoint;
    std::uint64_t boundary=0;
    bool found=false;
    security::Key32 digest{};
    if (!read_checkpoint_object(checkpoint,boundary,found) || !found ||
        boundary!=authorization.checkpoint_boundary || boundary!=committed_highwater_ ||
        boundary!=count_ || boundary!=outbox.record_count() ||
        !crypto_.hmac_sha256(key_,checkpoint,digest) || !decode_checkpoint_selection(checkpoint) ||
        !semantic_selection_active() || !intent_stream_->scan(*selected_intent_reference_))
        return ReclaimResult::InvalidAuthorization;
    struct Context {
        RuntimeStateStore* store;
        const RetirementAuthorization* original;
        const CloudAuthorityBinding* authority;
    } context{this,&authorization,&authority};
    auto selected=authorization;
    selected.context=&context;
    selected.semantic_checkpoint_digest=digest;
    selected.authority_current=[](void* opaque) {
        auto& c=*static_cast<Context*>(opaque);
        return c.store->semantic_selection_active() && c.original->authority_current(c.original->context);
    };
    selected.node_retired=[](void* opaque,std::uint64_t ordinal,const std::string& key,const Bytes& payload) {
        auto& c=*static_cast<Context*>(opaque);
        return c.original->node_retired(c.original->context,ordinal,key,payload);
    };
    selected.semantic_local_completed=[](void* opaque,std::uint64_t ordinal,
            const std::string& key,const Bytes& payload) {
        auto& c=*static_cast<Context*>(opaque);
        DomainEvent event;
        if (!HubJournal::decode_event_payload(payload,event) || event.key.str()!=key || event.is_test ||
            event.key.physical_device_id.empty() ||
            (event.kind!=EventKind::Motion && event.kind!=EventKind::DoorOpen && event.kind!=EventKind::DoorClosed))
            return false;
        Bytes canonical;
        if (!HubJournal::encode_event_payload(event,canonical) || canonical!=payload) return false;
        std::uint64_t observed=0;
        std::optional<std::uint16_t> minute;
        bool exact_found=false,matches=false;
        IdentityOwnerEvidence owner;
        IdentityDecisionAuthorityContext bound;
        return c.store->lookup_identity(event,observed,minute,exact_found,matches,&owner,nullptr,&bound) &&
            exact_found && matches && observed==ordinal && minute.has_value() && owner.authenticated() &&
            bound.bound() && bound.home_id==c.authority->home_id &&
            bound.hub_device_id==c.authority->hub_device_id && bound.ownership_epoch==c.authority->ownership_epoch;
    };
    return outbox.compact_event_bodies(selected,stats,safety_reserve_bytes);
}

bool RuntimeStateStore::semantic_input_proof(const std::string& event_key,
        SemanticInputProof& proof) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    proof = {};
    if (!healthy() || event_key.empty() || !selected_intent_reference_) return false;
    Bytes checkpoint;
    std::uint64_t boundary = 0;
    bool found = false;
    if (!read_checkpoint_object(checkpoint, boundary, found) || !found) return false;
    // Authenticate the entire selection, including the intent root and reducer.
    security::Key32 checkpoint_digest{};
    if (!crypto_.hmac_sha256(key_, checkpoint, checkpoint_digest) ||
        !decode_checkpoint_selection(checkpoint) || !selected_intent_reference_ ||
        !ensure_intent_stream() ||
        !intent_ledger_->selected_reference_matches(*selected_intent_reference_)) return false;
    std::uint64_t ordinal = 0;
    std::uint32_t offset = 0;
    if (!find_identity_index(event_key, ordinal, offset, found) || !found ||
        ordinal == 0 || ordinal > boundary) return false;
    SemanticInputProof selected;
    Bytes frame;
    if (!record_at(offset, ordinal, selected.canonical_event_key, selected.local_minute,
                   frame, &selected.payload_digest, &selected.owner, nullptr,
                   active_identity_file_.c_str(), &selected.authority) ||
        selected.canonical_event_key != event_key || !selected.owner.authenticated() ||
        !selected.authority.bound()) return false;
    selected.event_ordinal = ordinal;
    selected.checkpoint_boundary = boundary;
    selected.checkpoint_digest = checkpoint_digest;
    proof = std::move(selected);
    return true;
}

bool RuntimeStateStore::verify_semantic_input_proof(const SemanticInputProof& proof) {
    SemanticInputProof current;
    return proof.version == 1 && semantic_input_proof(proof.canonical_event_key, current) &&
        current.event_ordinal == proof.event_ordinal &&
        current.checkpoint_boundary == proof.checkpoint_boundary &&
        current.local_minute == proof.local_minute &&
        current.owner.enrollment_slot == proof.owner.enrollment_slot &&
        current.owner.enrollment_generation == proof.owner.enrollment_generation &&
        current.owner.binding_digest == proof.owner.binding_digest &&
        current.authority.home_id == proof.authority.home_id &&
        current.authority.hub_device_id == proof.authority.hub_device_id &&
        current.authority.ownership_epoch == proof.authority.ownership_epoch &&
        current.authority.decided_at_utc == proof.authority.decided_at_utc &&
        crypto_.constant_time_equal(current.payload_digest.data(), proof.payload_digest.data(),
                                    proof.payload_digest.size()) &&
        crypto_.constant_time_equal(current.checkpoint_digest.data(), proof.checkpoint_digest.data(),
                                    proof.checkpoint_digest.size());
}

#ifndef ESP_PLATFORM
bool RuntimeStateStore::host_semantic_local_completion_proof(
        const HubRuleDecisionIntent& requested_intent,
        std::uint64_t expected_checkpoint_boundary,
        HostSemanticLocalCompletionProof& proof) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    proof = {};
    const auto requested_id=requested_intent.decision_id();
    if (!healthy() || requested_id.empty() || requested_id.size()>256 ||
        !requested_intent.origin_bound() ||
        !selected_intent_reference_ || !intent_ledger_)
        return false;

    // Resolve the exact durable intent first. A proof of a selected root alone
    // does not establish that the request being sent is one of that root's
    // exact pending or completed obligations.
    HubRuleDecisionIntent selected_intent;
    bool intent_found=false,intent_completed=false;
    if (!intent_ledger_->find(requested_id,selected_intent,intent_found,intent_completed) ||
        !intent_found || selected_intent.decision_id()!=requested_id) return false;
    Bytes requested_payload,selected_payload;
    security::Key32 selected_decision_digest{};
    if (!HubCheckpointCodec::encode_intent(requested_intent,requested_payload) ||
        !HubCheckpointCodec::encode_intent(selected_intent,selected_payload) ||
        requested_payload!=selected_payload ||
        !crypto_.hmac_sha256(key_,selected_payload,selected_decision_digest)) return false;

    // Re-read the authenticated checkpoint and selected intent root together.
    // A source-backed identity is eligible only when its exact ordinal is
    // inside that selected reducer boundary. Timer-only outputs instead bind
    // their exact selected intent payload, authority and current checkpoint.
    Bytes reducer_checkpoint;
    std::uint64_t checkpoint_boundary=0;
    bool checkpoint_found=false;
    if (!read_checkpoint_object(reducer_checkpoint,checkpoint_boundary,checkpoint_found) ||
        !checkpoint_found || checkpoint_boundary != expected_checkpoint_boundary ||
        !decode_checkpoint_selection(reducer_checkpoint)) return false;
    std::uint64_t ordinal=0;
    security::Key32 input_digest{};
    IdentityOwnerEvidence owner{};
    IdentityDecisionAuthorityContext decision_authority{
        selected_intent.origin_home_id,selected_intent.origin_hub_device_id,
        selected_intent.origin_ownership_epoch,selected_intent.decided_at};
    const auto& canonical_event_key=selected_intent.source_event_key;
    if (!canonical_event_key.empty()) {
        std::uint32_t offset=0;
        bool found=false;
        if (!find_identity_index(canonical_event_key,ordinal,offset,found) || !found ||
            ordinal==0 || ordinal>checkpoint_boundary) return false;
        std::string selected_key;
        std::optional<std::uint16_t> local_minute;
        IdentityDecisionAuthorityContext input_authority{};
        Bytes identity_frame;
        if (!record_at(offset,ordinal,selected_key,local_minute,identity_frame,
                       &input_digest,&owner,nullptr,active_identity_file_.c_str(),
                       &input_authority) || selected_key!=canonical_event_key ||
            !owner.authenticated() || !input_authority.bound() ||
            input_authority.home_id!=selected_intent.origin_home_id ||
            input_authority.hub_device_id!=selected_intent.origin_hub_device_id ||
            input_authority.ownership_epoch!=selected_intent.origin_ownership_epoch)
            return false;
        decision_authority=input_authority;
    }

    const auto selected_intents=selected_intent_reference_;
    if (!selected_intents || !ensure_intent_stream() ||
        !intent_ledger_->selected_reference_matches(*selected_intents)) return fault();

    const auto append_u8=[](Bytes& out,std::uint8_t value) { out.push_back(value); };
    const auto append_u32=[](Bytes& out,std::uint32_t value) {
        for (unsigned n=0;n<4;++n) out.push_back(static_cast<std::uint8_t>(value>>(8U*n)));
    };
    const auto append_u64=[](Bytes& out,std::uint64_t value) {
        for (unsigned n=0;n<8;++n) out.push_back(static_cast<std::uint8_t>(value>>(8U*n)));
    };
    const auto append_text=[&](Bytes& out,const std::string& value) {
        if (value.size()>UINT16_MAX) return false;
        out.push_back(static_cast<std::uint8_t>(value.size()));
        out.push_back(static_cast<std::uint8_t>(value.size()>>8U));
        out.insert(out.end(),value.begin(),value.end());
        return true;
    };
    const auto append_root=[&](Bytes& out) {
        append_u8(out,selected_intents.has_value()?1U:0U);
        if (!selected_intents) return;
        append_u8(out,selected_intents->bank);
        append_u32(out,selected_intents->bytes);
        append_u64(out,selected_intents->records);
        out.insert(out.end(),selected_intents->digest.begin(),selected_intents->digest.end());
    };

    Bytes checkpoint_material{'G','S','L','C',1};
    append_u64(checkpoint_material,checkpoint_boundary);
    if (reducer_checkpoint.size()>UINT32_MAX) return false;
    append_u32(checkpoint_material,static_cast<std::uint32_t>(reducer_checkpoint.size()));
    checkpoint_material.insert(checkpoint_material.end(),reducer_checkpoint.begin(),
                               reducer_checkpoint.end());
    append_root(checkpoint_material);
    security::Key32 checkpoint_digest{};
    if (!crypto_.hmac_sha256(key_,checkpoint_material,checkpoint_digest)) return fault();

    proof.version=1;
    proof.selected_decision_id=requested_id;
    proof.selected_decision_completed=intent_completed;
    proof.event_ordinal=ordinal;
    proof.canonical_event_key=canonical_event_key;
    proof.checkpoint_boundary=checkpoint_boundary;
    proof.node_owner=owner;
    proof.decision_authority=decision_authority;
    proof.input_payload_digest=input_digest;
    proof.selected_decision_payload_digest=selected_decision_digest;
    proof.selected_checkpoint_digest=checkpoint_digest;
    proof.selected_intents=selected_intents;

    Bytes proof_material{'G','S','L','P'};
    append_u32(proof_material,proof.version);
    if (!append_text(proof_material,proof.selected_decision_id)) return false;
    append_u8(proof_material,proof.selected_decision_completed?1U:0U);
    append_u64(proof_material,proof.event_ordinal);
    if (!append_text(proof_material,proof.canonical_event_key)) return false;
    append_u64(proof_material,proof.checkpoint_boundary);
    append_u8(proof_material,proof.node_owner.enrollment_slot);
    append_u32(proof_material,proof.node_owner.enrollment_generation);
    proof_material.insert(proof_material.end(),proof.node_owner.binding_digest.begin(),
                          proof.node_owner.binding_digest.end());
    if (!append_text(proof_material,proof.decision_authority.home_id) ||
        !append_text(proof_material,proof.decision_authority.hub_device_id)) return false;
    append_u64(proof_material,proof.decision_authority.ownership_epoch);
    append_u64(proof_material,static_cast<std::uint64_t>(proof.decision_authority.decided_at_utc));
    proof_material.insert(proof_material.end(),proof.input_payload_digest.begin(),
                          proof.input_payload_digest.end());
    proof_material.insert(proof_material.end(),proof.selected_decision_payload_digest.begin(),
                          proof.selected_decision_payload_digest.end());
    proof_material.insert(proof_material.end(),proof.selected_checkpoint_digest.begin(),
                          proof.selected_checkpoint_digest.end());
    append_root(proof_material);
    if (!crypto_.hmac_sha256(key_,proof_material,proof.proof_digest)) {
        proof={};
        return fault();
    }
    crypto_.secure_zero(checkpoint_material.data(),checkpoint_material.size());
    crypto_.secure_zero(proof_material.data(),proof_material.size());
    return true;
}

bool RuntimeStateStore::verify_host_semantic_local_completion_proof(
        const HostSemanticLocalCompletionProof& proof) {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (proof.version != 1) return false;
    HubRuleDecisionIntent selected_intent;
    bool found=false,completed=false;
    if (proof.selected_decision_id.empty() ||
        !intent_ledger_ || !intent_ledger_->find(proof.selected_decision_id,
            selected_intent,found,completed) || !found || completed!=proof.selected_decision_completed)
        return false;
    HostSemanticLocalCompletionProof current;
    if (!host_semantic_local_completion_proof(selected_intent,
            proof.checkpoint_boundary,current)) return false;
    return current.version==proof.version &&
        current.selected_decision_id==proof.selected_decision_id &&
        current.selected_decision_completed==proof.selected_decision_completed &&
        current.event_ordinal==proof.event_ordinal &&
        current.canonical_event_key==proof.canonical_event_key &&
        current.checkpoint_boundary==proof.checkpoint_boundary &&
        current.node_owner.enrollment_slot==proof.node_owner.enrollment_slot &&
        current.node_owner.enrollment_generation==proof.node_owner.enrollment_generation &&
        current.node_owner.binding_digest==proof.node_owner.binding_digest &&
        current.decision_authority.home_id==proof.decision_authority.home_id &&
        current.decision_authority.hub_device_id==proof.decision_authority.hub_device_id &&
        current.decision_authority.ownership_epoch==proof.decision_authority.ownership_epoch &&
        current.decision_authority.decided_at_utc==proof.decision_authority.decided_at_utc &&
        current.selected_intents==proof.selected_intents &&
        crypto_.constant_time_equal(current.input_payload_digest.data(),
                                    proof.input_payload_digest.data(),
                                    current.input_payload_digest.size()) &&
        crypto_.constant_time_equal(current.selected_decision_payload_digest.data(),
                                    proof.selected_decision_payload_digest.data(),
                                    current.selected_decision_payload_digest.size()) &&
        crypto_.constant_time_equal(current.selected_checkpoint_digest.data(),
                                    proof.selected_checkpoint_digest.data(),
                                    current.selected_checkpoint_digest.size()) &&
        crypto_.constant_time_equal(current.proof_digest.data(),proof.proof_digest.data(),
                                    current.proof_digest.size());
}
#endif
std::size_t RuntimeStateStore::rule_intent_index_bytes() const {
    auto lifecycle_lock=lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && intent_ledger_ ? intent_ledger_->index_bytes() : 0;
}
std::uint32_t RuntimeStateStore::identity_limit_bytes() const {
#ifndef ESP_PLATFORM
    return host_identity_limit_bytes_;
#else
    return maximum_identity_bytes;
#endif
}
#ifndef ESP_PLATFORM
bool RuntimeStateStore::set_host_identity_limit_for_test(std::uint32_t bytes) {
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (ready_ || bytes < maximum_identity_bytes) return false;
    host_identity_limit_bytes_ = bytes;
    return true;
}
#endif
bool RuntimeStateStore::record_at(std::uint32_t offset, std::uint64_t expected,
        std::string& key, std::optional<std::uint16_t>& minute, Bytes& frame,
        security::Key32* event_digest, IdentityOwnerEvidence* owner,
        std::uint64_t* actual_ordinal, const char* file,
        IdentityDecisionAuthorityContext* decision_authority,
        std::vector<IdentityAuthorityContextEntry>* contexts,
        std::uint16_t* authority_encoded_bytes) {
    std::uint8_t prefix[4]{};
    if(!files_.state_read(file,offset,prefix,4)) return false;
    const std::uint32_t n=std::uint32_t(prefix[0])|(std::uint32_t(prefix[1])<<8)|
        (std::uint32_t(prefix[2])<<16)|(std::uint32_t(prefix[3])<<24);
    const auto identity_limit=identity_limit_bytes();
    if(n<44 || n>764 || offset>identity_limit-n-4) return false;
    frame.resize(n+4); std::copy_n(prefix,4,frame.begin());
    if(!files_.state_read(file,offset+4,frame.data()+4,n)) return false;
    std::uint64_t ordinal=0; Bytes plain;
    if(!open(1,Bytes(frame.begin()+4,frame.end()),ordinal,plain)||
       (expected!=0 && ordinal!=expected)||plain.size()<35)
        return false;
    if(actual_ordinal)*actual_ordinal=ordinal;
    if (decision_authority != nullptr) *decision_authority = {};
    if (authority_encoded_bytes != nullptr) *authority_encoded_bytes = 0;
    const bool owner_format = (plain[0] & 0x80U) != 0;
    const bool decision_context_format = (plain[0] & 0x40U) != 0;
    const bool compact_key_format = (plain[0] & 0x20U) != 0;
    const bool source_context_format = (plain[0] & 0x04U) != 0;
    const bool context_anchor_format = (plain[0] & 0x08U) != 0;
    const bool context_reference_format = (plain[0] & 0x10U) != 0;
    if ((plain[0] & 0x02U) != 0 ||
        (context_anchor_format && context_reference_format) ||
        ((context_anchor_format || context_reference_format) &&
         (!decision_context_format || !owner_format)) ||
        (source_context_format && !(context_anchor_format || context_reference_format)) ||
        (decision_context_format && !owner_format))
        return false;
    auto* registry = contexts != nullptr ? contexts : &identity_authority_contexts_;
    const auto m=std::uint16_t(plain[1])|(std::uint16_t(plain[2])<<8);
    const bool has_minute = (plain[0] & 1U) != 0;
    if(has_minute && m>=1440) return false;
    minute=has_minute ? std::optional<std::uint16_t>(m) : std::nullopt;
    if(event_digest)std::copy_n(plain.begin()+3,32,event_digest->begin());
    std::size_t key_offset = 35;
    if (owner != nullptr) *owner = {};
    IdentityOwnerEvidence parsed_owner{};
    IdentityDecisionAuthorityContext parsed_authority{};
    if (source_context_format && context_reference_format) {
        if (!compact_key_format || plain.size()!=35U+17U) return false;
        const auto context_id=plain[key_offset++];
        const auto sequence=get(plain,key_offset);key_offset+=8U;
        const auto decided_at=static_cast<EpochSeconds>(get(plain,key_offset));key_offset+=8U;
        if (context_id==0 || context_id>registry->size() || context_id>64U || sequence==0)
            return false;
        const auto& context=(*registry)[context_id-1U];
        if (context.id!=context_id || context.source_id.empty() ||
            context.physical_device_id.empty() || context.origin_session==0) return false;
        parsed_owner=context.owner;
        parsed_authority.home_id=context.home_id;
        parsed_authority.hub_device_id=context.hub_device_id;
        parsed_authority.ownership_epoch=context.ownership_epoch;
        parsed_authority.decided_at_utc=decided_at;
        if (!parsed_authority.bound()) return false;
        key=EventKey{context.source_id,context.origin_session,sequence,
                     context.physical_device_id}.str();
        if (key.empty() || key.size()>256U) return false;
        if (owner!=nullptr) *owner=parsed_owner;
        if (decision_authority!=nullptr) *decision_authority=parsed_authority;
        if (authority_encoded_bytes!=nullptr) *authority_encoded_bytes=17U;
        return true;
    }
    if (owner_format) {
        if (plain.size() < 72) return false;
        parsed_owner.enrollment_slot = plain[35];
        parsed_owner.enrollment_generation = static_cast<std::uint32_t>(plain[36]) |
            (static_cast<std::uint32_t>(plain[37]) << 8) |
            (static_cast<std::uint32_t>(plain[38]) << 16) |
            (static_cast<std::uint32_t>(plain[39]) << 24);
        std::copy_n(plain.begin() + 40, 32, parsed_owner.binding_digest.begin());
        if (parsed_owner.enrollment_slot == 0xff) {
            if (parsed_owner.enrollment_generation != 0 || std::any_of(
                    parsed_owner.binding_digest.begin(), parsed_owner.binding_digest.end(),
                    [](std::uint8_t b) { return b != 0; })) return false;
        } else if (!parsed_owner.authenticated()) return false;
        if (owner != nullptr) *owner = parsed_owner;
        key_offset = 72;
    }
    if (decision_context_format && context_reference_format) {
        if (plain.size() < key_offset + 9U) return false;
        const auto context_id = plain[key_offset++];
        if (context_id == 0 || context_id > registry->size() || context_id > 64U)
            return false;
        const auto& context = (*registry)[context_id - 1U];
        if (context.id != context_id) return false;
        parsed_authority.home_id = context.home_id;
        parsed_authority.hub_device_id = context.hub_device_id;
        parsed_authority.ownership_epoch = context.ownership_epoch;
        parsed_authority.decided_at_utc = static_cast<EpochSeconds>(get(plain, key_offset));
        key_offset += 8U;
        if (!parsed_authority.bound()) return false;
    } else if (decision_context_format) {
        if (plain.size() < key_offset + 19) return false;
        std::size_t at = key_offset;
        if (plain[at++] != 1) return false;
        const auto home_size = plain[at++];
        if (home_size == 0 || home_size > 64 || at + home_size + 1 > plain.size())
            return false;
        parsed_authority.home_id.assign(plain.begin() + at, plain.begin() + at + home_size);
        at += home_size;
        const auto hub_size = plain[at++];
        if (hub_size == 0 || hub_size > 64 || at + hub_size + 16 > plain.size())
            return false;
        parsed_authority.hub_device_id.assign(plain.begin() + at, plain.begin() + at + hub_size);
        at += hub_size;
        parsed_authority.ownership_epoch = get(plain, at);
        at += 8;
        parsed_authority.decided_at_utc = static_cast<EpochSeconds>(get(plain, at));
        at += 8;
        if (!parsed_authority.bound()) return false;
        key_offset = at;
        if (context_anchor_format && !source_context_format) {
            if (key_offset >= plain.size()) return false;
            const auto context_id = plain[key_offset++];
            if (context_id == 0 || context_id > 64U) return false;
            IdentityAuthorityContextEntry context;
            context.id=context_id;context.home_id=parsed_authority.home_id;
            context.hub_device_id=parsed_authority.hub_device_id;
            context.ownership_epoch=parsed_authority.ownership_epoch;
            if (context_id <= registry->size()) {
                const auto& prior = (*registry)[context_id - 1U];
                if (prior.id != context.id || prior.home_id != context.home_id ||
                    prior.hub_device_id != context.hub_device_id ||
                    prior.ownership_epoch != context.ownership_epoch) return false;
            } else {
                if (context_id != registry->size() + 1U ||
                    registry->size() >= kMaximumIdentityAuthorityContexts) return false;
                registry->push_back(std::move(context));
            }
        }
    }
    if (decision_authority!=nullptr) *decision_authority=parsed_authority;
    if (!compact_key_format) {
        key.assign(plain.begin()+key_offset,plain.end());
        return !key.empty() && key.size()<=256;
    }
    // Compact candidate stores exact EventKey components rather than the
    // longer decimal canonical spelling. Reconstruct through EventKey::str()
    // so existing HMAC, dedupe and backend contracts still see identical bytes.
    if (key_offset + 2U > plain.size()) return false;
    const auto physical_size = plain[key_offset++];
    if (physical_size > 64U || key_offset + physical_size + 1U > plain.size())
        return false;
    std::string physical(plain.begin() + key_offset,
                         plain.begin() + key_offset + physical_size);
    key_offset += physical_size;
    const auto source_size = plain[key_offset++];
    if (source_size == 0 || source_size > 24U ||
        key_offset + source_size + 16U + (source_context_format && context_anchor_format ? 1U : 0U) != plain.size())
        return false;
    std::string source(plain.begin() + key_offset,
                       plain.begin() + key_offset + source_size);
    key_offset += source_size;
    const auto session = get(plain, key_offset);
    const auto sequence = get(plain, key_offset + 8U);
    if (session == 0 || sequence == 0) return false;
    key = EventKey{source, session, sequence, physical}.str();
    if (source_context_format && context_anchor_format) {
        const auto context_id=plain.back();
        if (context_id==0 || context_id>64U) return false;
        IdentityAuthorityContextEntry context;
        context.id=context_id;context.source_id=source;
        context.physical_device_id=physical;
        context.origin_session=session;context.owner=parsed_owner;
        context.home_id=parsed_authority.home_id;
        context.hub_device_id=parsed_authority.hub_device_id;
        context.ownership_epoch=parsed_authority.ownership_epoch;
        if (context_id<=registry->size()) {
            const auto& prior=(*registry)[context_id-1U];
            if (prior.id!=context.id || prior.source_id!=context.source_id ||
                prior.physical_device_id!=context.physical_device_id ||
                prior.origin_session!=context.origin_session ||
                prior.owner.enrollment_slot!=context.owner.enrollment_slot ||
                prior.owner.enrollment_generation!=context.owner.enrollment_generation ||
                prior.owner.binding_digest!=context.owner.binding_digest ||
                prior.home_id!=context.home_id || prior.hub_device_id!=context.hub_device_id ||
                prior.ownership_epoch!=context.ownership_epoch) return false;
        } else {
            if (context_id!=registry->size()+1U ||
                registry->size()>=kMaximumIdentityAuthorityContexts) return false;
            registry->push_back(context);
        }
        const auto compact_key_bytes=2U+physical.size()+source.size()+16U;
        if (authority_encoded_bytes!=nullptr)
            *authority_encoded_bytes=static_cast<std::uint16_t>(37U+
                (19U+context.home_id.size()+context.hub_device_id.size())+
                compact_key_bytes+1U);
    } else if (parsed_authority.bound() && compact_key_format) {
        const auto key_bytes=2U+physical.size()+source.size()+16U;
        const auto authority_bytes=context_reference_format ? 9U :
            (19U+parsed_authority.home_id.size()+parsed_authority.hub_device_id.size());
        if (authority_encoded_bytes!=nullptr)
            *authority_encoded_bytes=static_cast<std::uint16_t>(37U+authority_bytes+key_bytes+
                (context_anchor_format ? 1U : 0U));
    }
    return !key.empty() && key.size()<=256;
}
bool RuntimeStateStore::inspect_initial(const DomainEvent* event, Bytes& checkpoint,
        bool& checkpoint_found, IdentityOwnerEvidence& owner) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (!key_valid_) return false;
    Bytes head, plain; bool found=false; std::uint64_t ordinal=0, boundary=0;
    if (!read_object(kHead,head,found,2048) ||
        (found && (!open(2,head,ordinal,plain) || plain.size()!=32)) ||
        ordinal!=(event ? 1U : 0U) || (event && !found)) return false;
    bool exists=false; std::uint32_t size=0;
    if (!files_.state_size(kIdentities,exists,size)) return false;
    if (event) {
        Bytes frame,payload; std::string canonical;
        std::optional<std::uint16_t> minute; security::Key32 digest{}, payload_digest{};
        if (!exists || !record_at(0,1,canonical,minute,frame,&payload_digest,&owner) ||
            frame.size()!=size || canonical!=event->key.str() || !owner.authenticated() ||
            !crypto_.hmac_sha256(key_,frame,digest) ||
            !crypto_.constant_time_equal(digest.data(),plain.data(),32) ||
            !HubJournal::encode_event_payload(*event,payload) ||
            !crypto_.hmac_sha256(key_,payload,digest) ||
            !crypto_.constant_time_equal(digest.data(),payload_digest.data(),32)) return false;
    } else if (size!=0 || (found && std::any_of(plain.begin(),plain.end(),
                   [](std::uint8_t b){ return b!=0; }))) return false;
    for (const auto* name : {"identity.a","identity.b"}) {
        if (!files_.state_size(name,exists,size) || size!=0) return false;
    }
    if (!load_checkpoint(checkpoint,boundary,checkpoint_found) || boundary!=0 ||
        (event && !checkpoint_found)) return false;
    return true;
}

bool RuntimeStateStore::recover(std::uint64_t published_event_highwater,
        InitialEmptyValidator validate_empty, void* context) {
    return recover_impl(published_event_highwater, validate_empty, context, false);
}

bool RuntimeStateStore::prepare_overlap_inventory(std::uint64_t highwater) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (highwater == 0 || (ready_ && !faulted_ && !inspection_only_)) return false;
    return recover_impl(highwater, nullptr, nullptr, true);
}

bool RuntimeStateStore::overlap_inventory_current() {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    Bytes head; bool found=false, exists=false; std::uint32_t size=0;
    return inspection_only_ && healthy() &&
        read_object(kHead,head,found,2048) && found && head==inspection_head_ &&
        files_.state_size(active_identity_file_.c_str(),exists,size) && exists && size==bytes_;
}

bool RuntimeStateStore::recover_impl(std::uint64_t published_event_highwater,
        InitialEmptyValidator validate_empty, void* context, bool inspection) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    const bool prior_semantic_roots_bound=semantic_identity_roots_bound_;
    const auto prior_replay_epoch=replay_epoch_;
    const auto prior_replay_generation=replay_generation_;
    const auto prior_replay_bank=replay_bank_;
    const auto prior_replay_digest=replay_digest_;
    const auto prior_manifest_digest=semantic_manifest_digest_;
    const auto prior_checkpoint_boundary=semantic_compaction_checkpoint_boundary_;
    const auto prior_checkpoint_digest=semantic_compaction_checkpoint_digest_;
    const auto prior_replay_fences=semantic_replay_fences_;
    const auto prior_replay_fence_count=semantic_replay_fence_count_;
    inspection_only_=inspection;
    inspection_head_.clear();
    // Evaluate the owner proof before ordinary recovery can truncate a tail.
    const bool proven_empty = validate_empty && published_event_highwater==0 &&
        validate_empty(context);
    if (validate_empty && !proven_empty) return fault();
    ready_=false; faulted_=false; count_=0; bytes_=0; cursor_ordinal_=0; cursor_offset_=0;
    semantic_selection_=false;
    semantic_progressive_reserve_=false;
    semantic_result_references_=false;
    semantic_checkpoint_lineage_=false;
    identity_authority_contexts_.clear();
    selected_intent_reference_.reset();
    intent_selected_bytes_=0;intent_completion_bytes_=0;intent_protected_remaining_bytes_=0;
    intent_compaction_bytes_=0;
    intent_limits_={};
    active_slot_=0;active_identity_file_="identity.log";compacted_=false;
    replay_epoch_=replay_generation_=0;replay_bank_=0;replay_digest_.fill(0);
    compacted_plan_digest_.fill(0);
    semantic_identity_compaction_=false;semantic_identity_source_context_compaction_=false;
    semantic_identity_roots_bound_=false;
    semantic_manifest_digest_.fill(0);semantic_compaction_checkpoint_boundary_=0;
    semantic_compaction_checkpoint_digest_.fill(0);semantic_replay_fences_={};
    semantic_replay_fence_count_=0;
    clear_identity_index();
    if(!key_valid_) return fault();
    // Reject candidate state before identity tail truncation or bank cleanup.
    Bytes selected_checkpoint;
    std::uint64_t selected_boundary=0;
    bool selected_found=false;
    if (!read_checkpoint_object(selected_checkpoint,selected_boundary,selected_found)) return false;
    const bool selected_semantic_v11 = selected_found &&
        selected_checkpoint.size()>=kSemanticSelectionMagic.size() &&
        std::equal(kSemanticSelectionMagic.begin(),kSemanticSelectionMagic.end(),
                   selected_checkpoint.begin());
    const bool selected_semantic_v12 = selected_found &&
        selected_checkpoint.size()>=kSemanticProgressiveSelectionMagic.size() &&
        std::equal(kSemanticProgressiveSelectionMagic.begin(),
                   kSemanticProgressiveSelectionMagic.end(),selected_checkpoint.begin());
    if ((selected_semantic_v11 || selected_semantic_v12) && !semantic_candidate_allowed_)
        return fault();
    Bytes head,plain; bool found=false,exists=false; std::uint32_t size=0;
    if(!read_object(kHead,head,found,2048)) return fault();
    if(found) {
        std::uint64_t head_ordinal=0;
        if(open(4,head,head_ordinal,plain)) {
            if (plain.size()<5) return fault();
            const auto root_version = plain[3];
            const bool semantic_root = plain.size()>=203 &&
                (root_version==2 || root_version==3 || root_version==4);
            if ((!semantic_root && (plain.size()!=130 || plain[3]!=1)) ||
               plain[0]!='G' || plain[1]!='I' || plain[2]!='C' ||
               plain[4]<1 || plain[4]>2 || head_ordinal==0 ||
               get(plain,5)!=head_ordinal) return fault();
            if (semantic_root && !semantic_candidate_allowed_) return fault();
            active_slot_=plain[4];
            active_identity_file_=active_slot_==1 ? "identity.a" : "identity.b";
            count_=head_ordinal;bytes_=get32(plain,13);
            replay_epoch_=get(plain,49);replay_generation_=get(plain,57);replay_bank_=plain[65];
            std::copy_n(plain.begin()+66,32,replay_digest_.begin());
            std::copy_n(plain.begin()+98,32,compacted_plan_digest_.begin());
            compacted_=true;
            semantic_identity_compaction_=semantic_root;
            semantic_identity_source_context_compaction_=semantic_root && root_version>=4;
            if (semantic_root) {
                std::copy_n(plain.begin()+130,32,semantic_manifest_digest_.begin());
                semantic_compaction_checkpoint_boundary_=get(plain,162);
                std::copy_n(plain.begin()+170,32,semantic_compaction_checkpoint_digest_.begin());
                const auto fence_count=plain[202];
                if (fence_count>semantic_replay_fences_.size()) return fault();
                semantic_replay_fence_count_=fence_count;
                std::size_t at=203;
                for (std::size_t i=0;i<fence_count;++i) {
                    if (at>=plain.size()) return fault();
                    const auto physical_size=plain[at++];
                    if (physical_size==0 || physical_size>64 || physical_size>plain.size()-at)
                        return fault();
                    auto& fence=semantic_replay_fences_[i];
                    fence.physical_device_id.assign(plain.begin()+at,plain.begin()+at+physical_size);
                    at+=physical_size;
                    if (at>=plain.size()) return fault();
                    const auto source_size=plain[at++];
                    if (source_size==0 || source_size>24 || source_size>plain.size()-at)
                        return fault();
                    fence.source_id.assign(plain.begin()+at,plain.begin()+at+source_size);
                    at+=source_size;
                    if (plain.size()-at<16) return fault();
                    fence.origin_session=get(plain,at);at+=8;
                    fence.durable_admission_highwater=get(plain,at);at+=8;
                    if (fence.origin_session==0 || fence.durable_admission_highwater==0)
                        return fault();
                    if (root_version>=3) {
                        if (plain.size()-at<37) return fault();
                        fence.enrollment_slot=plain[at++];
                        fence.enrollment_generation=get32(plain,at);at+=4;
                        std::copy_n(plain.begin()+at,32,fence.owner_binding_digest.begin());at+=32;
                        const bool owner_unknown=fence.enrollment_slot==0xff;
                        const bool owner_digest_empty=std::all_of(
                            fence.owner_binding_digest.begin(),fence.owner_binding_digest.end(),
                            [](std::uint8_t value){return value==0;});
                        if ((owner_unknown && (fence.enrollment_generation!=0 || !owner_digest_empty)) ||
                            (!owner_unknown && (fence.enrollment_slot>=10 ||
                             fence.enrollment_generation==0 || owner_digest_empty))) return fault();
                    } else {
                        fence.enrollment_slot=0xff;
                    }
                    for (std::size_t previous=0;previous<i;++previous) {
                        const auto& prior=semantic_replay_fences_[previous];
                        if (prior.enrollment_slot==0xff && fence.enrollment_slot==0xff &&
                            prior.physical_device_id==fence.physical_device_id &&
                            prior.source_id==fence.source_id) return fault();
                        if (prior.enrollment_slot!=0xff && fence.enrollment_slot!=0xff &&
                            prior.enrollment_slot==fence.enrollment_slot) return fault();
                    }
                }
                if (at!=plain.size() || semantic_compaction_checkpoint_boundary_==0 ||
                    std::all_of(semantic_manifest_digest_.begin(),semantic_manifest_digest_.end(),
                        [](std::uint8_t value){return value==0;}) ||
                    std::all_of(semantic_compaction_checkpoint_digest_.begin(),
                        semantic_compaction_checkpoint_digest_.end(),
                        [](std::uint8_t value){return value==0;}) ||
                    !selected_found || selected_boundary<semantic_compaction_checkpoint_boundary_)
                    return fault();
                if (!checkpoint_matches_identity_anchor(selected_checkpoint,selected_boundary)) return fault();
                // Startup binds the cross-root selection before runtime replay.
                // Runtime replay re-authenticates this same state root; retain
                // that binding only when the selected report, manifest,
                // checkpoint anchor, and replay floors are unchanged.
                semantic_identity_roots_bound_=prior_semantic_roots_bound &&
                    prior_replay_epoch==replay_epoch_ &&
                    prior_replay_generation==replay_generation_ &&
                    prior_replay_bank==replay_bank_ &&
                    prior_replay_digest==replay_digest_ &&
                    prior_manifest_digest==semantic_manifest_digest_ &&
                    prior_checkpoint_boundary==semantic_compaction_checkpoint_boundary_ &&
                    prior_checkpoint_digest==semantic_compaction_checkpoint_digest_ &&
                    prior_replay_fence_count==semantic_replay_fence_count_;
                for (std::size_t i=0;semantic_identity_roots_bound_ &&
                     i<semantic_replay_fence_count_;++i) {
                    const auto& prior=prior_replay_fences[i];
                    const auto& current=semantic_replay_fences_[i];
                    semantic_identity_roots_bound_=prior.physical_device_id==current.physical_device_id &&
                        prior.source_id==current.source_id && prior.origin_session==current.origin_session &&
                        prior.durable_admission_highwater==current.durable_admission_highwater &&
                        prior.enrollment_slot==current.enrollment_slot &&
                        prior.enrollment_generation==current.enrollment_generation &&
                        prior.owner_binding_digest==current.owner_binding_digest;
                }
            }
        } else {
            if(!open(2,head,count_,plain)||plain.size()!=32) return fault();
            active_slot_=0;active_identity_file_="identity.log";
        }
    }
    if(!files_.state_size(active_identity_file_.c_str(),exists,size))return fault();
    if(found) {
        if(count_<published_event_highwater || count_-published_event_highwater>1 ||
           (!exists && (bytes_!=0 || count_!=0))) return fault();
        std::uint32_t offset=0;std::uint64_t previous=0,actual=0;
        Bytes frame;std::string key;std::optional<std::uint16_t> minute;
        security::Key32 digest{},expected_tail{};
        if(compacted_)std::copy_n(plain.begin()+17,32,expected_tail.begin());
        if(compacted_) {
            const auto row_limit=bytes_;
            if(size<row_limit || size-row_limit>768)return fault();
            while(offset<row_limit) {
                if(!record_at(offset,0,key,minute,frame,nullptr,nullptr,&actual,
                              active_identity_file_.c_str()) || actual<=previous ||
                   actual>count_ || !insert_identity_index(key,actual,offset))return fault();
                previous=actual;offset+=static_cast<std::uint32_t>(frame.size());
            }
            if(offset!=row_limit || (row_limit!=0 && previous==0) ||
               (row_limit==0 && std::any_of(expected_tail.begin(),expected_tail.end(),
                    [](std::uint8_t b){return b!=0;})))return fault();
            if(row_limit!=0 && (!crypto_.hmac_sha256(key_,frame,digest) ||
               !crypto_.constant_time_equal(digest.data(),expected_tail.data(),32)))return fault();
            if(size>row_limit && (inspection ||
                !files_.state_truncate(active_identity_file_.c_str(),row_limit))) return fault();
            if(compacted_ && previous<count_) {
                // The final identity may have been fenced. The root's high-water
                // still preserves the reducer/event ordinal domain.
            }
        } else {
            for(std::uint64_t ordinal=1;ordinal<=count_;++ordinal) {
                if(!record_at(offset,ordinal,key,minute,frame,nullptr,nullptr,&actual,
                              active_identity_file_.c_str()) || actual!=ordinal ||
                   !insert_identity_index(key,actual,offset))return fault();
                previous=actual;offset+=static_cast<std::uint32_t>(frame.size());
            }
            bytes_=offset;
            if(size<bytes_ || size-bytes_>768)return fault();
            if(previous!=0 && (!crypto_.hmac_sha256(key_,frame,digest) ||
               !crypto_.constant_time_equal(digest.data(),plain.data(),32)))return fault();
            if(size>bytes_ && (inspection ||
                !files_.state_truncate(active_identity_file_.c_str(),bytes_))) return fault();
        }
    } else if(published_event_highwater!=0) {
        // Only an explicit retained-body migration may create the independent ledger.
        return fault();
    }
    if(!found && exists) {
        if(inspection || published_event_highwater!=0 || size>768 ||
           !files_.state_truncate(active_identity_file_.c_str(),0))return fault();
    }
    if(!decode_checkpoint_selection(selected_checkpoint) || selected_boundary>published_event_highwater ||
       (!selected_found && (count_!=0 || (found && !proven_empty)))) return fault();
    const auto boundary=selected_boundary;
    const auto cp=selected_found;
    if (inspection) {
        if (!found || !cp || boundary!=published_event_highwater ||
            count_!=published_event_highwater || identity_index_size_!=count_) return fault();
        inspection_head_=head;
        committed_highwater_=published_event_highwater; ready_=true;
        return overlap_inventory_current() || fault();
    }
    committed_highwater_=published_event_highwater; ready_=true;
    if (selected_intent_reference_ && !intent_stream_->prepare_append(*selected_intent_reference_))
        return fault();
    // Non-authoritative candidate files are safe to remove only after the
    // selected generation has been authenticated and indexed successfully.
    if(compacted_ && !semantic_identity_compaction_) {
        if(active_slot_!=1 && !files_.state_remove("identity.a"))return fault();
        if(active_slot_!=2 && !files_.state_remove("identity.b"))return fault();
        if(!files_.state_remove(kIdentities))return fault();
    } else if(!compacted_) {
        if(!files_.state_remove("identity.a") || !files_.state_remove("identity.b"))
            return fault();
    }
    return true;
}
bool RuntimeStateStore::admission_workspace(const DomainEvent& event,
        std::uint64_t ordinal, std::size_t checkpoint_size, std::uint64_t& workspace,
        const IdentityDecisionAuthorityContext* decision_authority,
        const IdentityOwnerEvidence* owner) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    workspace = 0;
    if (!healthy() || ordinal == 0 || checkpoint_size > maximum_checkpoint_bytes)
        return false;
    const auto canonical = event.key.str();
    const auto identity_limit=identity_limit_bytes();
    if (canonical.empty() || canonical.size() > 256 || bytes_ > identity_limit)
        return false;
    const auto rounded = [](std::uint64_t n) { return (n + 4095U) / 4096U * 4096U; };
    workspace = rounded(checkpoint_size + 41U);
    if (ordinal > count_) {
        const bool compact_key=semantic_selection_ && event.key.source_id.size()<=24U &&
            event.key.physical_device_id.size()<=64U && event.key.session_id!=0 &&
            event.key.sequence!=0;
        const std::uint64_t key_bytes=compact_key
            ? 2U+event.key.physical_device_id.size()+event.key.source_id.size()+16U
            : canonical.size();
        std::uint64_t authority_bytes=0;
        bool source_context_reference=false;
        const bool source_context_mode=semantic_selection_ &&
            semantic_identity_source_context_compaction_ && decision_authority!=nullptr;
        if (decision_authority != nullptr) {
            if (!decision_authority->bound() || decision_authority->home_id.size() > 64 ||
                decision_authority->hub_device_id.size() > 64) return false;
            authority_bytes=19U+decision_authority->home_id.size()+
                decision_authority->hub_device_id.size();
            if (semantic_selection_ && semantic_identity_compaction_) {
                const auto matching=std::find_if(identity_authority_contexts_.begin(),
                    identity_authority_contexts_.end(),[&](const auto& context) {
                        return context.home_id==decision_authority->home_id &&
                            context.hub_device_id==decision_authority->hub_device_id &&
                            context.ownership_epoch==decision_authority->ownership_epoch &&
                            (!semantic_identity_source_context_compaction_ ||
                             (context.source_id==event.key.source_id &&
                              context.physical_device_id==event.key.physical_device_id &&
                              context.origin_session==event.key.session_id &&
                              context.owner.enrollment_slot==(owner?owner->enrollment_slot:0xff) &&
                              context.owner.enrollment_generation==(owner?owner->enrollment_generation:0) &&
                              context.owner.binding_digest==(owner?owner->binding_digest:
                                  std::array<std::uint8_t,32>{})));
                    });
                if (matching!=identity_authority_contexts_.end()) {
                    source_context_reference=semantic_identity_source_context_compaction_;
                    authority_bytes=source_context_reference?17U:9U;
                } else if (identity_authority_contexts_.size()<kMaximumIdentityAuthorityContexts) {
                    if (semantic_identity_source_context_compaction_)
                        authority_bytes=37U+key_bytes+authority_bytes+1U;
                    else ++authority_bytes; // New authority-only anchor.
                } else if (semantic_identity_source_context_compaction_) {
                    authority_bytes=37U+key_bytes+authority_bytes;
                }
            }
        }
        const std::uint64_t row_bytes = source_context_mode
            ? 80U+authority_bytes : 117U+key_bytes+authority_bytes;
        if (count_ == UINT64_MAX || ordinal != count_ + 1U ||
            row_bytes > identity_limit - bytes_ || row_bytes > 768U) return false;
        workspace += rounded(bytes_ + row_bytes) - rounded(bytes_) + 4096U;
        if (lifecycle_capacity_) {
            const bool important = !is_ordinary_motion(event.kind);
            if (!important && lifecycle_capacity_->protected_identity_bytes >
                    identity_limit - bytes_ - row_bytes) return false;
            workspace += lifecycle_capacity_->copy_bytes(0, row_bytes) -
                         lifecycle_capacity_->copy_bytes();
        }
        if (!reserve_identity_index(identity_index_size_ + 1U)) return false;
    }
    std::uint64_t total = 0, used = 0;
    if (!files_.state_capacity(total, used) || used > total) return fault();
    return workspace <= total - used;
}

bool RuntimeStateStore::prepare_identity(const DomainEvent& event, std::uint64_t ordinal,
                                         std::optional<std::uint16_t> minute,
                                         const IdentityOwnerEvidence* owner,
                                         const IdentityDecisionAuthorityContext* decision_authority) {
    // Semantic selections use the already-supported lossless binary EventKey
    // representation. Legacy v6/32 source-COMMITTED selections keep their
    // established canonical-key row encoding.
    return prepare_identity_impl(event, ordinal, minute, owner, decision_authority,
                                 semantic_selection_);
}
bool RuntimeStateStore::prepare_identity_compact_key_candidate(const DomainEvent& event,
        std::uint64_t ordinal, std::optional<std::uint16_t> minute,
        const IdentityOwnerEvidence* owner,
        const IdentityDecisionAuthorityContext* decision_authority) {
    return prepare_identity_impl(event, ordinal, minute, owner, decision_authority, true);
}
bool RuntimeStateStore::prepare_identity_impl(const DomainEvent& event, std::uint64_t ordinal,
        std::optional<std::uint16_t> minute, const IdentityOwnerEvidence* owner,
        const IdentityDecisionAuthorityContext* decision_authority, bool compact_key_candidate) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    const auto& key=event.key;
    if(inspection_only_ || !healthy() || !ordinal || (minute && *minute>=1440) ||
       (owner != nullptr && !owner->authenticated()) ||
       (decision_authority != nullptr && (!decision_authority->bound() ||
        decision_authority->home_id.size() > 64 || decision_authority->hub_device_id.size() > 64))) return false;
    if(ordinal<=count_) {
        std::optional<std::uint16_t> existing;
        IdentityDecisionAuthorityContext existing_authority;
        if (!identity_context(key,ordinal,existing,&event,&existing_authority) ||
            !verify_event_identity(event,ordinal)) return false;
        return decision_authority == nullptr ||
            (existing_authority.home_id == decision_authority->home_id &&
             existing_authority.hub_device_id == decision_authority->hub_device_id &&
             existing_authority.ownership_epoch == decision_authority->ownership_epoch &&
             existing_authority.decided_at_utc == decision_authority->decided_at_utc);
        // Retry uses the original decision context; accepted bytes are immutable.
    }
    if(ordinal!=count_+1) return fault();
    const auto canonical=key.str();
    if(canonical.empty() || canonical.size()>256) return false;
    if (compact_key_candidate && (key.source_id.empty() || key.source_id.size() > 24 ||
        key.physical_device_id.size() > 64 || key.session_id == 0 || key.sequence == 0))
        return false;
    if(!reserve_identity_index(identity_index_size_ + 1U)) return false;
    const bool has_decision_authority = decision_authority != nullptr;
    const bool has_owner_format = true; // Preserve the established authenticated owner-row layout.
    const IdentityOwnerEvidence empty_owner{};
    const auto& stored_owner=owner!=nullptr?*owner:empty_owner;
    const bool source_context_encoding=semantic_selection_ &&
        semantic_identity_source_context_compaction_ && has_decision_authority;
    bool use_context_reference=false, use_context_anchor=false;
    std::uint8_t authority_context_id=0;
    if (semantic_selection_ && semantic_identity_compaction_ && has_decision_authority) {
        for (const auto& context : identity_authority_contexts_) {
            if (context.home_id==decision_authority->home_id &&
                context.hub_device_id==decision_authority->hub_device_id &&
                context.ownership_epoch==decision_authority->ownership_epoch &&
                (!semantic_identity_source_context_compaction_ ||
                 (context.source_id==key.source_id &&
                  context.physical_device_id==key.physical_device_id &&
                  context.origin_session==key.session_id &&
                  context.owner.enrollment_slot==stored_owner.enrollment_slot &&
                  context.owner.enrollment_generation==stored_owner.enrollment_generation &&
                  context.owner.binding_digest==stored_owner.binding_digest))) {
                use_context_reference=true;
                authority_context_id=context.id;
                break;
            }
        }
        if (!use_context_reference &&
            identity_authority_contexts_.size()<kMaximumIdentityAuthorityContexts) {
            use_context_anchor=true;
            authority_context_id=static_cast<std::uint8_t>(identity_authority_contexts_.size()+1U);
        }
    }
    Bytes plain{static_cast<std::uint8_t>((has_owner_format ? 0x80U : 0U) |
                    (has_decision_authority ? 0x40U : 0U) |
                    (use_context_anchor ? 0x08U : 0U) |
                    (use_context_reference ? 0x10U : 0U) |
                    ((source_context_encoding && (use_context_anchor || use_context_reference))
                        ? 0x04U : 0U) |
                    (minute.has_value() ? 1U : 0U)),
                std::uint8_t(minute.value_or(0)),
                std::uint8_t(minute.value_or(0)>>8)},blob,frame;
    if (compact_key_candidate) plain[0] |= 0x20U;
    Bytes payload;security::Key32 digest_of_event{};
    if(!HubJournal::encode_event_payload(event,payload)||
       !crypto_.hmac_sha256(key_,payload,digest_of_event))return fault();
    crypto_.secure_zero(payload.data(),payload.size());
    plain.insert(plain.end(),digest_of_event.begin(),digest_of_event.end());
    const auto key_bytes = compact_key_candidate
        ? 2U + key.physical_device_id.size() + key.source_id.size() + 16U
        : canonical.size();
    std::uint64_t context_storage_bytes=0;
    if (source_context_encoding && use_context_reference) {
        plain.push_back(authority_context_id);
        u64(plain,key.sequence);
        u64(plain,static_cast<std::uint64_t>(decision_authority->decided_at_utc));
        context_storage_bytes=17U;
    } else {
        if (has_owner_format) {
            plain.push_back(stored_owner.enrollment_slot);
            for (unsigned i = 0; i < 4; ++i)
                plain.push_back(static_cast<std::uint8_t>(stored_owner.enrollment_generation >> (i * 8U)));
            plain.insert(plain.end(), stored_owner.binding_digest.begin(), stored_owner.binding_digest.end());
        }
        if (has_decision_authority && use_context_reference) {
            // GIC3 authority-only context reference compatibility.
            plain.push_back(authority_context_id);
            u64(plain,static_cast<std::uint64_t>(decision_authority->decided_at_utc));
            context_storage_bytes=9U;
        } else if (has_decision_authority) {
            plain.push_back(1);
            plain.push_back(static_cast<std::uint8_t>(decision_authority->home_id.size()));
            plain.insert(plain.end(), decision_authority->home_id.begin(), decision_authority->home_id.end());
            plain.push_back(static_cast<std::uint8_t>(decision_authority->hub_device_id.size()));
            plain.insert(plain.end(), decision_authority->hub_device_id.begin(),
                         decision_authority->hub_device_id.end());
            u64(plain, decision_authority->ownership_epoch);
            u64(plain, static_cast<std::uint64_t>(decision_authority->decided_at_utc));
            if (use_context_anchor && !source_context_encoding) plain.push_back(authority_context_id);
        }
        if (compact_key_candidate) {
            plain.push_back(static_cast<std::uint8_t>(key.physical_device_id.size()));
            plain.insert(plain.end(), key.physical_device_id.begin(), key.physical_device_id.end());
            plain.push_back(static_cast<std::uint8_t>(key.source_id.size()));
            plain.insert(plain.end(), key.source_id.begin(), key.source_id.end());
            u64(plain, key.session_id);
            u64(plain, key.sequence);
        } else {
            plain.insert(plain.end(),canonical.begin(),canonical.end());
        }
        if (source_context_encoding) {
            context_storage_bytes=37U+key_bytes+19U+decision_authority->home_id.size()+
                decision_authority->hub_device_id.size()+(use_context_anchor?1U:0U);
            if (use_context_anchor) plain.push_back(authority_context_id);
        } else if (has_decision_authority && !use_context_reference) {
            context_storage_bytes=19U+decision_authority->home_id.size()+
                decision_authority->hub_device_id.size()+(use_context_anchor?1U:0U);
        }
    }
    if (lifecycle_capacity_) {
        const std::uint64_t row_bytes = source_context_encoding
            ? 80U+context_storage_bytes : 117U+key_bytes+context_storage_bytes;
        const bool important = !is_ordinary_motion(event.kind);
        std::uint64_t total = 0, used = 0;
        const auto identity_limit=identity_limit_bytes();
        if (bytes_ > identity_limit || row_bytes > identity_limit - bytes_ ||
            (!important && lifecycle_capacity_->protected_identity_bytes >
                identity_limit - bytes_ - row_bytes) ||
            !files_.state_capacity(total, used) ||
            !lifecycle_capacity_->permits(total, used,
                LifecycleCapacity::rounded(bytes_ + row_bytes) -
                LifecycleCapacity::rounded(bytes_) + 4096U,
                important, 0, row_bytes)) return false;
    }
    if(!seal(1,ordinal,plain,blob)) return fault();
    const auto n=blob.size(); frame={std::uint8_t(n),std::uint8_t(n>>8),std::uint8_t(n>>16),std::uint8_t(n>>24)};
    frame.insert(frame.end(),blob.begin(),blob.end());
    if(frame.size()>768U || frame.size()>identity_limit_bytes()-bytes_) return false;
    security::Key32 digest{}; Bytes head;
    if(!crypto_.hmac_sha256(key_,frame,digest)||
       !seal(2,ordinal,Bytes(digest.begin(),digest.end()),head)||
       !files_.state_append_sync(active_identity_file_.c_str(),frame)) return fault();
    Bytes verify; std::string exact; std::optional<std::uint16_t> m;
    IdentityDecisionAuthorityContext verified_context;
    if(!record_at(bytes_,ordinal,exact,m,verify,nullptr,nullptr,nullptr,
                  active_identity_file_.c_str(),&verified_context)||verify!=frame) return fault();
    if(compacted_) {
        const auto root_version=semantic_identity_source_context_compaction_?4U:
            (semantic_identity_compaction_?3U:1U);
        Bytes root{'G','I','C',static_cast<std::uint8_t>(root_version),active_slot_};u64(root,ordinal);
        u32(root,bytes_+static_cast<std::uint32_t>(frame.size()));
        root.insert(root.end(),digest.begin(),digest.end());
        u64(root,replay_epoch_);u64(root,replay_generation_);root.push_back(replay_bank_);
        root.insert(root.end(),replay_digest_.begin(),replay_digest_.end());
        root.insert(root.end(),compacted_plan_digest_.begin(),compacted_plan_digest_.end());
        if(semantic_identity_compaction_) {
            root.insert(root.end(),semantic_manifest_digest_.begin(),semantic_manifest_digest_.end());
            u64(root,semantic_compaction_checkpoint_boundary_);
            root.insert(root.end(),semantic_compaction_checkpoint_digest_.begin(),
                        semantic_compaction_checkpoint_digest_.end());
            root.push_back(semantic_replay_fence_count_);
            for(std::size_t i=0;i<semantic_replay_fence_count_;++i) {
                const auto& fence=semantic_replay_fences_[i];
                root.push_back(static_cast<std::uint8_t>(fence.physical_device_id.size()));
                root.insert(root.end(),fence.physical_device_id.begin(),fence.physical_device_id.end());
                root.push_back(static_cast<std::uint8_t>(fence.source_id.size()));
                root.insert(root.end(),fence.source_id.begin(),fence.source_id.end());
                u64(root,fence.origin_session);u64(root,fence.durable_admission_highwater);
                root.push_back(fence.enrollment_slot);
                u32(root,fence.enrollment_generation);
                root.insert(root.end(),fence.owner_binding_digest.begin(),
                            fence.owner_binding_digest.end());
            }
        }
        if(!seal(4,ordinal,root,head))return fault();
    }
    if(!files_.state_replace(kHead,head)) return fault();
    bool found=false;
    if(!read_object(kHead,verify,found,2048)||!found||verify!=head) return fault();
    if(!insert_identity_index(canonical, ordinal, bytes_)) return fault();
    count_=ordinal; bytes_+=frame.size(); return true;
}
bool RuntimeStateStore::identity_context(const EventKey& key, std::uint64_t ordinal,
        std::optional<std::uint16_t>& minute, const DomainEvent* expected_event,
        IdentityDecisionAuthorityContext* decision_authority, IdentityOwnerEvidence* owner) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if(!healthy() || ordinal==0 || ordinal>count_) return false;
    std::uint64_t indexed_ordinal=0;std::uint32_t offset=0;bool found=false;
    if(!find_identity_index(key.str(),indexed_ordinal,offset,found))return false;
    if(!found || indexed_ordinal!=ordinal)return false;
    Bytes frame;std::string exact;security::Key32 expected{};
    if (owner!=nullptr) *owner={};
    if(!record_at(offset,ordinal,exact,minute,frame,&expected,owner,nullptr,
                  active_identity_file_.c_str(),decision_authority))return fault();
    if(expected_event){
        Bytes payload;security::Key32 digest{};
        if(!HubJournal::encode_event_payload(*expected_event,payload)||
           !crypto_.hmac_sha256(key_,payload,digest))return fault();
        crypto_.secure_zero(payload.data(),payload.size());
        if(!crypto_.constant_time_equal(digest.data(),expected.data(),32))return fault();
    }
    cursor_ordinal_=ordinal; cursor_offset_=offset+static_cast<std::uint32_t>(frame.size());
    return exact==key.str() || fault();
}
bool RuntimeStateStore::lookup_identity(const DomainEvent& event, std::uint64_t& ordinal,
        std::optional<std::uint16_t>& local_minute, bool& found, bool& payload_matches,
        IdentityOwnerEvidence* owner, security::Key32* payload_digest,
        IdentityDecisionAuthorityContext* decision_authority) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    ordinal = 0;
    local_minute.reset();
    found = false;
    payload_matches = false;
    if (owner != nullptr) *owner = {};
    if (payload_digest != nullptr) payload_digest->fill(0);
    if (decision_authority != nullptr) *decision_authority = {};
    if (!healthy()) return false;
    Bytes event_payload;
    security::Key32 expected_digest{};
    if (!HubJournal::encode_event_payload(event, event_payload) ||
        !crypto_.hmac_sha256(key_, event_payload, expected_digest)) {
        crypto_.secure_zero(event_payload.data(), event_payload.size());
        return fault();
    }
    crypto_.secure_zero(event_payload.data(), event_payload.size());
    std::uint32_t offset = 0;
    if (!find_identity_index(event.key.str(), ordinal, offset, found)) {
        crypto_.secure_zero(expected_digest.data(), expected_digest.size());
        return false;
    }
    if (!found) {
        crypto_.secure_zero(expected_digest.data(), expected_digest.size());
        return true;
    }
    Bytes frame;
    std::string exact;
    std::optional<std::uint16_t> minute;
    security::Key32 stored_digest{};
    if (!record_at(offset, ordinal, exact, minute, frame, &stored_digest, owner,nullptr,
                   active_identity_file_.c_str(), decision_authority) ||
        exact != event.key.str()) {
        crypto_.secure_zero(expected_digest.data(), expected_digest.size());
        crypto_.secure_zero(stored_digest.data(), stored_digest.size());
        return fault();
    }
    local_minute = minute;
    if (payload_digest != nullptr) *payload_digest = stored_digest;
    payload_matches = crypto_.constant_time_equal(expected_digest.data(),
                                                   stored_digest.data(),
                                                   expected_digest.size());
    crypto_.secure_zero(expected_digest.data(), expected_digest.size());
    crypto_.secure_zero(stored_digest.data(), stored_digest.size());
    return true;
}
bool RuntimeStateStore::contains_identity(const EventKey& key, bool& found) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    found=false; if(!healthy()) return false;
    std::uint64_t ordinal=0;std::uint32_t offset=0;
    return find_identity_index(key.str(),ordinal,offset,found);
}
bool RuntimeStateStore::confirm_event_publication(std::uint64_t boundary) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if(inspection_only_ || !healthy() || boundary<committed_highwater_ || boundary>count_)return fault();
    committed_highwater_=boundary;return true;
}
bool RuntimeStateStore::verify_event_identity(const DomainEvent& event, std::uint64_t ordinal) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if(!healthy() || ordinal==0 || ordinal>count_)return false;
    std::uint32_t offset=0;std::uint64_t indexed_ordinal=0;bool found=false;
    if(!find_identity_index(event.key.str(),indexed_ordinal,offset,found))return false;
    if(!found || indexed_ordinal!=ordinal)return false;
    Bytes frame;std::string exact;
    std::optional<std::uint16_t> minute;security::Key32 digest{},expected{};
    if(!record_at(offset,ordinal,exact,minute,frame,&expected,nullptr,nullptr,
                  active_identity_file_.c_str()))return fault();
    Bytes payload;
    if(exact!=event.key.str() || !HubJournal::encode_event_payload(event,payload)||
       !crypto_.hmac_sha256(key_,payload,digest))return fault();
    crypto_.secure_zero(payload.data(),payload.size());
    return crypto_.constant_time_equal(digest.data(),expected.data(),32) || fault();
}
bool RuntimeStateStore::plan_identity_compaction(
        IdentityCompactionClassifier classify,
        IdentityCompactionRetainedVisitor visit_retained,
        void* context, IdentityCompactionPlan& plan) {
    return plan_identity_compaction(classify,visit_retained,context,plan,nullptr,nullptr);
}
bool RuntimeStateStore::plan_identity_compaction(
        IdentityCompactionClassifier classify,
        IdentityCompactionRetainedVisitor visit_retained,
        void* context, IdentityCompactionPlan& plan,
        IdentityReplayFenceClassifier classify_fence, void* fence_context) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    plan = {};
    if (!healthy() || classify == nullptr || visit_retained == nullptr) return false;
    if (semantic_identity_compaction_) {
        for (std::size_t i=0;i<semantic_replay_fence_count_;++i) {
            const auto& prior=semantic_replay_fences_[i];
            const auto disposition=classify_fence
                ? classify_fence(fence_context,prior)
                : IdentityReplayFenceDisposition::Retain;
            if (disposition==IdentityReplayFenceDisposition::Invalid) {
                plan.blocked_records=1;
                return false;
            }
            if (disposition==IdentityReplayFenceDisposition::Superseded) continue;
            if (plan.replay_fence_count>=plan.replay_fences.size()) {
                plan.blocked_records=1;
                return false;
            }
            plan.replay_fences[plan.replay_fence_count++]=prior;
        }
    }
    bool head_found = false, log_found = false;
    Bytes source_head;
    std::uint32_t log_size = 0;
    if (!read_object(kHead, source_head, head_found, 2048) ||
        !files_.state_size(active_identity_file_.c_str(), log_found, log_size) ||
        log_size != bytes_ || (count_ != 0 && (!head_found || !log_found))) {
        plan.blocked_records = 1;
        return fault();
    }
    if (!crypto_.hmac_sha256(key_, source_head, plan.source_head_digest)) return fault();
    plan.source_records = identity_index_size_;
    plan.source_bytes = bytes_;
    Bytes chain{'G','S','I','C',1};
    chain.insert(chain.end(), plan.source_head_digest.begin(), plan.source_head_digest.end());
    if (!crypto_.hmac_sha256(key_, chain, plan.candidate_digest)) return fault();

    std::uint32_t offset = 0;
    std::uint64_t retained_source_bytes=0;
    std::vector<IdentityAuthorityContextEntry> planned_authority_contexts;
    if (semantic_selection_) planned_authority_contexts.reserve(8);
    for (std::uint64_t row = 0; row < identity_index_size_; ++row) {
        IdentityCompactionRecord record;
        Bytes frame;
        std::uint64_t ordinal=0;
        if (!record_at(offset, compacted_ ? 0 : row+1, record.event_key,
                       record.local_minute, frame, &record.payload_digest,
                       &record.owner,&ordinal,active_identity_file_.c_str(),
                       &record.decision_authority, nullptr,
                       &record.authority_encoded_bytes) ||
            ordinal==0 || ordinal>count_) {
            plan.blocked_records = 1;
            crypto_.secure_zero(chain.data(), chain.size());
            return fault();
        }
        record.original_ordinal = ordinal;
        record.encoded_bytes = static_cast<std::uint32_t>(frame.size());
        offset += record.encoded_bytes;
        const auto disposition = classify(context, record);
        if (disposition == IdentityCompactionDisposition::Blocked) {
            ++plan.blocked_records;
            crypto_.secure_zero(chain.data(), chain.size());
            return false;
        }
        if (disposition == IdentityCompactionDisposition::Fenced) {
            if (semantic_selection_) {
                EventKey key;
                if (!parse_semantic_event_key(record.event_key, key)) {
                    ++plan.blocked_records;
                    crypto_.secure_zero(chain.data(), chain.size());
                    return false;
                }
                std::size_t fence_index=0;
                while (fence_index<plan.replay_fence_count) {
                    const auto& prior=plan.replay_fences[fence_index];
                    if (prior.enrollment_slot==record.owner.enrollment_slot &&
                        prior.enrollment_generation==record.owner.enrollment_generation &&
                        prior.owner_binding_digest==record.owner.binding_digest) break;
                    ++fence_index;
                }
                if (fence_index==plan.replay_fence_count) {
                    if (plan.replay_fence_count==plan.replay_fences.size()) {
                        ++plan.blocked_records;
                        crypto_.secure_zero(chain.data(),chain.size());
                        return false;
                    }
                    auto& fence=plan.replay_fences[plan.replay_fence_count++];
                    fence.physical_device_id=key.physical_device_id;
                    fence.source_id=key.source_id;
                    fence.origin_session=key.session_id;
                    fence.durable_admission_highwater=key.sequence;
                    fence.enrollment_slot=record.owner.enrollment_slot;
                    fence.enrollment_generation=record.owner.enrollment_generation;
                    fence.owner_binding_digest=record.owner.binding_digest;
                } else {
                    auto& fence=plan.replay_fences[fence_index];
                    if (fence.physical_device_id!=key.physical_device_id ||
                        fence.source_id!=key.source_id) {
                        ++plan.blocked_records;
                        crypto_.secure_zero(chain.data(),chain.size());
                        return false;
                    }
                    if (key.session_id>fence.origin_session) {
                        fence.origin_session=key.session_id;
                        fence.durable_admission_highwater=key.sequence;
                    } else if (key.session_id==fence.origin_session) {
                        fence.durable_admission_highwater=std::max(
                            fence.durable_admission_highwater,key.sequence);
                    }
                }
            }
            ++plan.fenced_records;
            continue;
        }
        if (disposition==IdentityCompactionDisposition::Revoked) {
            ++plan.revoked_records;
            continue;
        }
        std::uint32_t candidate_encoded_bytes=record.encoded_bytes;
        if (semantic_selection_) {
            if (record.authority_encoded_bytes>record.encoded_bytes) {
                ++plan.blocked_records;
                crypto_.secure_zero(chain.data(),chain.size());
                return fault();
            }
            auto authority_bytes=std::uint64_t{0};
            if (record.decision_authority.bound()) {
                EventKey source_key;
                if (!parse_semantic_event_key(record.event_key,source_key)) {
                    ++plan.blocked_records;
                    crypto_.secure_zero(chain.data(),chain.size());
                    return false;
                }
                std::uint8_t context_id=0;
                for (const auto& candidate_context:planned_authority_contexts) {
                    if (candidate_context.source_id==source_key.source_id &&
                        candidate_context.physical_device_id==source_key.physical_device_id &&
                        candidate_context.origin_session==source_key.session_id &&
                        candidate_context.owner.enrollment_slot==record.owner.enrollment_slot &&
                        candidate_context.owner.enrollment_generation==record.owner.enrollment_generation &&
                        candidate_context.owner.binding_digest==record.owner.binding_digest &&
                        candidate_context.home_id==record.decision_authority.home_id &&
                        candidate_context.hub_device_id==record.decision_authority.hub_device_id &&
                        candidate_context.ownership_epoch==record.decision_authority.ownership_epoch) {
                        context_id=candidate_context.id;
                        break;
                    }
                }
                if (context_id!=0) {
                    authority_bytes=17U;
                    ++plan.authority_context_references;
                } else {
                    const auto compact_key_bytes=2U+source_key.physical_device_id.size()+
                        source_key.source_id.size()+16U;
                    authority_bytes=37U+compact_key_bytes+
                        19U+record.decision_authority.home_id.size()+
                        record.decision_authority.hub_device_id.size();
                    if (planned_authority_contexts.size()<kMaximumIdentityAuthorityContexts) {
                        ++authority_bytes; // Anchor id follows the exact EventKey components.
                        const auto next_id=static_cast<std::uint8_t>(planned_authority_contexts.size()+1U);
                        IdentityAuthorityContextEntry next;
                        next.id=next_id;next.source_id=source_key.source_id;
                        next.physical_device_id=source_key.physical_device_id;
                        next.origin_session=source_key.session_id;next.owner=record.owner;
                        next.home_id=record.decision_authority.home_id;
                        next.hub_device_id=record.decision_authority.hub_device_id;
                        next.ownership_epoch=record.decision_authority.ownership_epoch;
                        planned_authority_contexts.push_back(std::move(next));
                    }
                }
            }
            const auto base_bytes=record.encoded_bytes-record.authority_encoded_bytes;
            if (authority_bytes>UINT32_MAX-base_bytes) {
                ++plan.blocked_records;
                crypto_.secure_zero(chain.data(),chain.size());
                return fault();
            }
            candidate_encoded_bytes=static_cast<std::uint32_t>(base_bytes+authority_bytes);
        }
        if (candidate_encoded_bytes > UINT32_MAX - plan.candidate_record_bytes ||
            !visit_retained(context, record)) {
            ++plan.blocked_records;
            crypto_.secure_zero(chain.data(), chain.size());
            return false;
        }
        ++plan.retained_records;
        plan.candidate_record_bytes += candidate_encoded_bytes;
        retained_source_bytes+=record.encoded_bytes;

        Bytes next(plan.candidate_digest.begin(), plan.candidate_digest.end());
        u64(next, record.original_ordinal);
        u64(next, plan.retained_records);
        for (unsigned i = 0; i < 4; ++i)
            next.push_back(static_cast<std::uint8_t>(record.encoded_bytes >> (i * 8U)));
        next.push_back(static_cast<std::uint8_t>(record.event_key.size() >> 8U));
        next.push_back(static_cast<std::uint8_t>(record.event_key.size()));
        next.insert(next.end(), record.event_key.begin(), record.event_key.end());
        next.push_back(record.local_minute ? 1 : 0);
        const auto minute = record.local_minute.value_or(0);
        next.push_back(static_cast<std::uint8_t>(minute));
        next.push_back(static_cast<std::uint8_t>(minute >> 8U));
        next.insert(next.end(), record.payload_digest.begin(), record.payload_digest.end());
        next.push_back(record.owner.enrollment_slot);
        for (unsigned i = 0; i < 4; ++i)
            next.push_back(static_cast<std::uint8_t>(record.owner.enrollment_generation >> (i * 8U)));
        next.insert(next.end(), record.owner.binding_digest.begin(), record.owner.binding_digest.end());
        next.push_back(record.decision_authority.bound() ? 1 : 0);
        if (record.decision_authority.bound()) {
            next.push_back(static_cast<std::uint8_t>(record.decision_authority.home_id.size()));
            next.insert(next.end(), record.decision_authority.home_id.begin(),
                        record.decision_authority.home_id.end());
            next.push_back(static_cast<std::uint8_t>(record.decision_authority.hub_device_id.size()));
            next.insert(next.end(), record.decision_authority.hub_device_id.begin(),
                        record.decision_authority.hub_device_id.end());
            u64(next, record.decision_authority.ownership_epoch);
            u64(next, static_cast<std::uint64_t>(record.decision_authority.decided_at_utc));
        }
        if (!crypto_.hmac_sha256(key_, next, plan.candidate_digest)) {
            crypto_.secure_zero(chain.data(), chain.size());
            crypto_.secure_zero(next.data(), next.size());
            return fault();
        }
        crypto_.secure_zero(next.data(), next.size());
    }
    for (std::size_t i=0;i<plan.replay_fence_count;++i) {
        const auto& fence=plan.replay_fences[i];
        Bytes next(plan.candidate_digest.begin(),plan.candidate_digest.end());
        next.push_back(static_cast<std::uint8_t>(fence.physical_device_id.size()));
        next.insert(next.end(),fence.physical_device_id.begin(),fence.physical_device_id.end());
        next.push_back(static_cast<std::uint8_t>(fence.source_id.size()));
        next.insert(next.end(),fence.source_id.begin(),fence.source_id.end());
        u64(next,fence.origin_session);u64(next,fence.durable_admission_highwater);
        next.push_back(fence.enrollment_slot);
        u32(next,fence.enrollment_generation);
        next.insert(next.end(),fence.owner_binding_digest.begin(),fence.owner_binding_digest.end());
        if (!crypto_.hmac_sha256(key_,next,plan.candidate_digest)) {
            crypto_.secure_zero(chain.data(),chain.size());
            crypto_.secure_zero(next.data(),next.size());
            return fault();
        }
        crypto_.secure_zero(next.data(),next.size());
    }
    bool final_head_found = false, final_log_found = false;
    Bytes final_head;
    std::uint32_t final_log_size = 0;
    security::Key32 final_head_digest{};
    const bool stable = read_object(kHead, final_head, final_head_found, 2048) &&
        files_.state_size(active_identity_file_.c_str(), final_log_found, final_log_size) &&
        final_head_found == head_found && final_log_found == log_found &&
        final_log_size == log_size && final_head == source_head &&
        crypto_.hmac_sha256(key_, final_head, final_head_digest) &&
        crypto_.constant_time_equal(final_head_digest.data(),
            plan.source_head_digest.data(), plan.source_head_digest.size());
    crypto_.secure_zero(chain.data(), chain.size());
    crypto_.secure_zero(final_head_digest.data(), final_head_digest.size());
    if (!stable || offset != bytes_ ||
        plan.retained_records + plan.fenced_records + plan.revoked_records != plan.source_records) {
        ++plan.blocked_records;
        return fault();
    }
    plan.authority_context_count=static_cast<std::uint8_t>(planned_authority_contexts.size());
    if (semantic_selection_ && retained_source_bytes>plan.candidate_record_bytes)
        plan.authority_context_saved_bytes=retained_source_bytes-plan.candidate_record_bytes;
    plan.minimum_temporary_bytes = plan.candidate_record_bytes;
    plan.complete = true;
    return true;
}

bool RuntimeStateStore::compact_identity(IdentityCompactionClassifier classify,
        void* classifier_context,
        const security::Bytes& replay_authority, std::uint64_t replay_epoch,
        std::uint64_t replay_generation, std::uint8_t replay_bank,
        const security::Key32& replay_digest,
        IdentityCompactionAuthorityValidator authority_current,
        void* authority_context, std::uint32_t safety_reserve_bytes,
        IdentityCompactionPlan& result,
        const security::Key32* semantic_manifest_digest,
        IdentityReplayFenceClassifier classify_fence, void* fence_context) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    result={};
    if (inspection_only_) return false;
#if defined(ESP_PLATFORM) && (!defined(CONFIG_GS_IDENTITY_COMPACTION_ENABLED) || \
                              !CONFIG_GS_IDENTITY_COMPACTION_ENABLED)
    (void)classify;(void)classifier_context;(void)replay_authority;(void)replay_epoch;(void)replay_generation;
    (void)replay_bank;(void)replay_digest;(void)authority_current;(void)authority_context;
    (void)safety_reserve_bytes;(void)semantic_manifest_digest;
    return false;
#endif
    if(!healthy() || classify==nullptr || replay_authority.empty() ||
       replay_generation==0 || replay_epoch==0 || replay_bank>=3 ||
       std::all_of(replay_digest.begin(),replay_digest.end(),[](std::uint8_t b){return b==0;}))
        return false;
    const bool semantic=semantic_selection_active();
    if (semantic != (semantic_manifest_digest!=nullptr) ||
        (semantic && std::all_of(semantic_manifest_digest->begin(),semantic_manifest_digest->end(),
                                 [](std::uint8_t value){return value==0;}))) return false;
    Bytes selected_checkpoint;
    std::uint64_t checkpoint_boundary=0;
    bool checkpoint_found=false;
    security::Key32 checkpoint_digest{};
    if (semantic && (!read_checkpoint_object(selected_checkpoint,checkpoint_boundary,checkpoint_found) ||
        !checkpoint_found || checkpoint_boundary!=count_ || committed_highwater_!=count_ ||
        !crypto_.hmac_sha256(key_,selected_checkpoint,checkpoint_digest))) return false;
    struct ClassifierOnly { IdentityCompactionClassifier classifier; void* context; } classifier_only{
        classify,classifier_context};
    const auto dispatch_classifier=[](void* opaque,const IdentityCompactionRecord& record) {
        auto& dispatch=*static_cast<ClassifierOnly*>(opaque);
        return dispatch.classifier(dispatch.context,record);
    };
    const auto noop=[](void*,const IdentityCompactionRecord&){return true;};
    IdentityCompactionPlan expected;
    if(!plan_identity_compaction(dispatch_classifier,noop,&classifier_only,expected,
            classify_fence,fence_context))return false;
    std::uint64_t total=0,used=0;
    const auto reserve=std::max(safety_reserve_bytes,
        minimum_compaction_safety_reserve_bytes);
    const std::uint64_t semantic_root_workspace=semantic ? 2048U : 0U;
    const std::uint64_t required_temporary=
        static_cast<std::uint64_t>(expected.candidate_record_bytes)+reserve+semantic_root_workspace;
    if(required_temporary>UINT32_MAX || !files_.state_capacity(total,used) ||
       used>total || required_temporary>total-used)return false;
    if (lifecycle_capacity_ && !lifecycle_capacity_->permits(total, used,
            required_temporary, false, 0, 0, true)) return false;
    expected.minimum_temporary_bytes=static_cast<std::uint32_t>(required_temporary);
    expected.temporary_safety_reserve_bytes=reserve;
    const std::uint8_t candidate_slot=active_slot_==1 ? 2 : 1;
    const char* candidate_file=candidate_slot==1 ? "identity.a" : "identity.b";
    if(!files_.state_remove(candidate_file) || !files_.state_replace(candidate_file,Bytes{}))
        return false;
    struct CopyContext { RuntimeStateStore* store; const char* file;
        IdentityCompactionClassifier classifier; void* classifier_context;
        std::vector<IdentityAuthorityContextEntry> contexts; } copy{
            this,candidate_file,classify,classifier_context,{}};
    if (semantic) copy.contexts.reserve(8);
    const auto classify_copy=[](void* opaque,const IdentityCompactionRecord& record) {
        auto& context=*static_cast<CopyContext*>(opaque);
        return context.classifier(context.classifier_context,record);
    };
    const auto append_retained=[](void* opaque,const IdentityCompactionRecord& record) {
        auto& context=*static_cast<CopyContext*>(opaque);
        std::uint64_t indexed=0;std::uint32_t offset=0;bool found=false;
        if(!context.store->find_identity_index(record.event_key,indexed,offset,found) ||
           !found || indexed!=record.original_ordinal)return false;
        Bytes frame;
        if (!context.store->semantic_selection_) {
            std::string key;std::optional<std::uint16_t> minute;std::uint64_t actual=0;
            if(!context.store->record_at(offset,indexed,key,minute,frame,nullptr,nullptr,&actual,
                        context.store->active_identity_file_.c_str()) || actual!=indexed ||
               key!=record.event_key || minute!=record.local_minute ||
               frame.size()!=record.encoded_bytes)return false;
        } else {
            EventKey exact_key;
            if (!parse_semantic_event_key(record.event_key,exact_key)) return false;
            std::uint8_t context_id=0;
            for (const auto& candidate_context:context.contexts) {
                if (candidate_context.source_id==exact_key.source_id &&
                    candidate_context.physical_device_id==exact_key.physical_device_id &&
                    candidate_context.origin_session==exact_key.session_id &&
                    candidate_context.owner.enrollment_slot==record.owner.enrollment_slot &&
                    candidate_context.owner.enrollment_generation==record.owner.enrollment_generation &&
                    candidate_context.owner.binding_digest==record.owner.binding_digest &&
                    candidate_context.home_id==record.decision_authority.home_id &&
                    candidate_context.hub_device_id==record.decision_authority.hub_device_id &&
                    candidate_context.ownership_epoch==record.decision_authority.ownership_epoch) {
                    context_id=candidate_context.id;
                    break;
                }
            }
            const bool source_context_reference=record.decision_authority.bound() && context_id!=0;
            const bool source_context_anchor=record.decision_authority.bound() && context_id==0 &&
                context.contexts.size()<kMaximumIdentityAuthorityContexts;
            if (source_context_anchor)
                context_id=static_cast<std::uint8_t>(context.contexts.size()+1U);
            Bytes plain{static_cast<std::uint8_t>(0x80U|0x20U|
                    (record.decision_authority.bound()?0x40U:0U) |
                    (source_context_reference?0x04U|0x10U:0U) |
                    (source_context_anchor?0x04U|0x08U:0U) |
                    (record.local_minute?1U:0U)),
                static_cast<std::uint8_t>(record.local_minute.value_or(0)),
                static_cast<std::uint8_t>(record.local_minute.value_or(0)>>8U)};
            plain.insert(plain.end(),record.payload_digest.begin(),record.payload_digest.end());
            std::uint16_t new_context_bytes=0;
            if (source_context_reference) {
                plain.push_back(context_id);
                u64(plain,exact_key.sequence);
                u64(plain,static_cast<std::uint64_t>(record.decision_authority.decided_at_utc));
                new_context_bytes=17;
            } else {
                plain.push_back(record.owner.enrollment_slot);
                for(unsigned i=0;i<4;++i)plain.push_back(
                    static_cast<std::uint8_t>(record.owner.enrollment_generation>>(i*8U)));
                plain.insert(plain.end(),record.owner.binding_digest.begin(),
                             record.owner.binding_digest.end());
                if (record.decision_authority.bound()) {
                    plain.push_back(1);
                    plain.push_back(static_cast<std::uint8_t>(record.decision_authority.home_id.size()));
                    plain.insert(plain.end(),record.decision_authority.home_id.begin(),
                                 record.decision_authority.home_id.end());
                    plain.push_back(static_cast<std::uint8_t>(record.decision_authority.hub_device_id.size()));
                    plain.insert(plain.end(),record.decision_authority.hub_device_id.begin(),
                                 record.decision_authority.hub_device_id.end());
                    u64(plain,record.decision_authority.ownership_epoch);
                    u64(plain,static_cast<std::uint64_t>(record.decision_authority.decided_at_utc));
                }
                plain.push_back(static_cast<std::uint8_t>(exact_key.physical_device_id.size()));
                plain.insert(plain.end(),exact_key.physical_device_id.begin(),exact_key.physical_device_id.end());
                plain.push_back(static_cast<std::uint8_t>(exact_key.source_id.size()));
                plain.insert(plain.end(),exact_key.source_id.begin(),exact_key.source_id.end());
                u64(plain,exact_key.session_id);u64(plain,exact_key.sequence);
                if (source_context_anchor) {
                    plain.push_back(context_id);
                    IdentityAuthorityContextEntry next;
                    next.id=context_id;next.source_id=exact_key.source_id;
                    next.physical_device_id=exact_key.physical_device_id;
                    next.origin_session=exact_key.session_id;next.owner=record.owner;
                    next.home_id=record.decision_authority.home_id;
                    next.hub_device_id=record.decision_authority.hub_device_id;
                    next.ownership_epoch=record.decision_authority.ownership_epoch;
                    context.contexts.push_back(std::move(next));
                }
                if (record.decision_authority.bound()) {
                    const auto compact_key_bytes=2U+exact_key.physical_device_id.size()+
                        exact_key.source_id.size()+16U;
                    new_context_bytes=static_cast<std::uint16_t>(37U+compact_key_bytes+
                        19U+record.decision_authority.home_id.size()+
                        record.decision_authority.hub_device_id.size()+
                        (source_context_anchor?1U:0U));
                }
            }
            Bytes blob;
            if (!context.store->seal(1,indexed,plain,blob) || blob.size()>UINT32_MAX) return false;
            frame.reserve(blob.size()+4U);
            u32(frame,static_cast<std::uint32_t>(blob.size()));
            frame.insert(frame.end(),blob.begin(),blob.end());
            const auto expected_size=record.encoded_bytes-record.authority_encoded_bytes+
                new_context_bytes;
            if (frame.size()!=expected_size) return false;
        }
        return context.store->files_.state_append_sync(context.file,frame);
    };
    IdentityCompactionPlan written;
    const bool staged=plan_identity_compaction(classify_copy,append_retained,&copy,written,
            classify_fence,fence_context) &&
        written.source_head_digest==expected.source_head_digest &&
        written.candidate_digest==expected.candidate_digest &&
        written.candidate_record_bytes==expected.candidate_record_bytes &&
        written.retained_records==expected.retained_records &&
        written.fenced_records==expected.fenced_records &&
        written.revoked_records==expected.revoked_records;
    if(!staged || !files_.state_sync(candidate_file))return false;

    bool candidate_found=false;std::uint32_t candidate_size=0;
    if(!files_.state_size(candidate_file,candidate_found,candidate_size) || !candidate_found ||
       candidate_size!=expected.candidate_record_bytes)return false;
    // Re-read every candidate frame and compare its authenticated logical
    // identity, owner, payload and authority with the retained source stream.
    // Semantic rows may use a compact context reference, so byte equality is
    // neither expected nor required.
    struct VerifyContext { RuntimeStateStore* store; const char* file; std::uint32_t offset{0};
        IdentityCompactionClassifier classifier; void* classifier_context;
        std::vector<IdentityAuthorityContextEntry> contexts; } verify{
            this,candidate_file,0,classify,classifier_context,{}};
    if (semantic) verify.contexts.reserve(8);
    const auto classify_verify=[](void* opaque,const IdentityCompactionRecord& record) {
        auto& context=*static_cast<VerifyContext*>(opaque);
        return context.classifier(context.classifier_context,record);
    };
    const auto verify_retained=[](void* opaque,const IdentityCompactionRecord& record) {
        auto& context=*static_cast<VerifyContext*>(opaque);
        std::uint64_t indexed=0;std::uint32_t source_offset=0;bool found=false;
        if(!context.store->find_identity_index(record.event_key,indexed,source_offset,found) ||
           !found || indexed!=record.original_ordinal)return false;
        Bytes source,candidate;std::string source_key,candidate_key;
        std::optional<std::uint16_t> source_minute,candidate_minute;std::uint64_t actual=0;
        security::Key32 source_digest{},candidate_digest{};
        IdentityOwnerEvidence source_owner{},candidate_owner{};
        IdentityDecisionAuthorityContext source_authority{},candidate_authority{};
        if(!context.store->record_at(source_offset,indexed,source_key,source_minute,source,
                &source_digest,&source_owner,&actual,context.store->active_identity_file_.c_str(),
                &source_authority) ||
           actual!=indexed ||
           !context.store->record_at(context.offset,0,candidate_key,candidate_minute,candidate,
                &candidate_digest,&candidate_owner,&actual,context.file,&candidate_authority,
                &context.contexts) || actual!=indexed ||
           candidate_key!=record.event_key || candidate_minute!=record.local_minute ||
           source_digest!=candidate_digest ||
           source_owner.enrollment_slot!=candidate_owner.enrollment_slot ||
           source_owner.enrollment_generation!=candidate_owner.enrollment_generation ||
           source_owner.binding_digest!=candidate_owner.binding_digest ||
           source_authority.home_id!=candidate_authority.home_id ||
           source_authority.hub_device_id!=candidate_authority.hub_device_id ||
           source_authority.ownership_epoch!=candidate_authority.ownership_epoch ||
           source_authority.decided_at_utc!=candidate_authority.decided_at_utc)return false;
        context.offset+=static_cast<std::uint32_t>(candidate.size());return true;
    };
    IdentityCompactionPlan verified;
    if(!plan_identity_compaction(classify_verify,verify_retained,&verify,verified,
            classify_fence,fence_context) ||
       verified.candidate_digest!=expected.candidate_digest ||
       verified.retained_records!=expected.retained_records ||
       verified.fenced_records!=expected.fenced_records ||
       verified.revoked_records!=expected.revoked_records ||
       verify.offset!=candidate_size || !authority_current ||
       !authority_current(authority_context))return false;

    // The candidate carries the original ordinal domain. The encrypted root
    // atomically switches the active generation and binds it to both the
    // exact source plan and the authenticated replay-fence publication.
    Bytes root_plain{'G','I','C',static_cast<std::uint8_t>(semantic?4:1),candidate_slot};u64(root_plain,count_);
    u32(root_plain,candidate_size);
    security::Key32 tail_digest{};
    if(candidate_size!=0) {
        Bytes last;std::uint32_t at=0;std::string key;std::optional<std::uint16_t> minute;
        std::vector<IdentityAuthorityContextEntry> tail_contexts;
        if (semantic) tail_contexts.reserve(8);
        while(at<candidate_size) {
            if(!record_at(at,0,key,minute,last,nullptr,nullptr,nullptr,candidate_file,
                          nullptr,&tail_contexts))return false;
            at+=static_cast<std::uint32_t>(last.size());
        }
        if(at!=candidate_size || !crypto_.hmac_sha256(key_,last,tail_digest))return fault();
    }
    root_plain.insert(root_plain.end(),tail_digest.begin(),tail_digest.end());
    u64(root_plain,replay_epoch);u64(root_plain,replay_generation);root_plain.push_back(replay_bank);
    root_plain.insert(root_plain.end(),replay_digest.begin(),replay_digest.end());
    root_plain.insert(root_plain.end(),expected.candidate_digest.begin(),expected.candidate_digest.end());
    if (semantic) {
        root_plain.insert(root_plain.end(),semantic_manifest_digest->begin(),semantic_manifest_digest->end());
        u64(root_plain,checkpoint_boundary);
        root_plain.insert(root_plain.end(),checkpoint_digest.begin(),checkpoint_digest.end());
        root_plain.push_back(expected.replay_fence_count);
        for (std::size_t i=0;i<expected.replay_fence_count;++i) {
            const auto& fence=expected.replay_fences[i];
            root_plain.push_back(static_cast<std::uint8_t>(fence.physical_device_id.size()));
            root_plain.insert(root_plain.end(),fence.physical_device_id.begin(),fence.physical_device_id.end());
            root_plain.push_back(static_cast<std::uint8_t>(fence.source_id.size()));
            root_plain.insert(root_plain.end(),fence.source_id.begin(),fence.source_id.end());
            u64(root_plain,fence.origin_session);u64(root_plain,fence.durable_admission_highwater);
            root_plain.push_back(fence.enrollment_slot);
            u32(root_plain,fence.enrollment_generation);
            root_plain.insert(root_plain.end(),fence.owner_binding_digest.begin(),
                              fence.owner_binding_digest.end());
        }
    }
    Bytes root;Bytes observed;bool root_found=false;
    if(!seal(4,count_,root_plain,root) || root.size()>UINT32_MAX ||
       !files_.state_replace(kHead,root) ||
       !read_object(kHead,observed,root_found,2048) || !root_found || observed!=root ||
       !authority_current(authority_context))return fault();
    expected.semantic_root_bytes=static_cast<std::uint32_t>(root.size());
    if(!recover(committed_highwater_))return false;
    result=expected;
    return true;
}
bool RuntimeStateStore::compaction_authority_matches(std::uint64_t replay_epoch,
        std::uint64_t replay_generation, std::uint8_t replay_bank,
        const security::Key32& replay_digest) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if(!compacted_)return true;
    if(replay_epoch==0 || replay_epoch!=replay_epoch_ || replay_generation<replay_generation_)
        return false;
    if(replay_generation==replay_generation_)
        return replay_bank==replay_bank_ && replay_digest==replay_digest_;
    // Replay-fence generations are monotonic in the authenticated lifecycle
    // root; a later generation cannot retract previously proven retirement.
    return replay_bank<3 && std::any_of(replay_digest.begin(),replay_digest.end(),
                                         [](std::uint8_t b){return b!=0;});
}

bool RuntimeStateStore::semantic_identity_compaction_active() const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    return healthy() && semantic_identity_compaction_;
}

bool RuntimeStateStore::checkpoint_matches_identity_anchor(const Bytes& checkpoint,
        std::uint64_t boundary) {
    if (boundary<semantic_compaction_checkpoint_boundary_) return false;
    security::Key32 digest{};
    if (!crypto_.hmac_sha256(key_,checkpoint,digest)) return false;
    if (boundary==semantic_compaction_checkpoint_boundary_ &&
        digest==semantic_compaction_checkpoint_digest_) return true;
    if (!semantic_checkpoint_lineage_)
        return boundary>semantic_compaction_checkpoint_boundary_;
    return checkpoint.size()>kIntentLineageSelectionBytes &&
        get(checkpoint,kIntentSelectionBytes)==semantic_compaction_checkpoint_boundary_ &&
        crypto_.constant_time_equal(checkpoint.data()+kIntentSelectionBytes+8,
            semantic_compaction_checkpoint_digest_.data(),semantic_compaction_checkpoint_digest_.size());
}

bool RuntimeStateStore::semantic_identity_roots_match(const security::Key32& manifest_digest) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    if (!healthy() || !semantic_identity_compaction_ || !semantic_selection_ ||
        selected_intent_reference_ == std::nullopt || manifest_digest != semantic_manifest_digest_)
        return false;
    Bytes checkpoint;
    std::uint64_t boundary=0;
    bool found=false;
    if (!read_checkpoint_object(checkpoint,boundary,found) || !found ||
        !checkpoint_matches_identity_anchor(checkpoint,boundary)) return false;
    if (!semantic_identity_roots_bound_) {
        if ((active_slot_!=1 && !files_.state_remove("identity.a")) ||
            (active_slot_!=2 && !files_.state_remove("identity.b")) ||
            !files_.state_remove(kIdentities)) return false;
        semantic_identity_roots_bound_=true;
    }
    return true;
}

bool RuntimeStateStore::semantic_replay_fence_rejects(const EventKey& key,
        std::uint8_t enrollment_slot, std::uint32_t enrollment_generation,
        const std::array<std::uint8_t,32>& owner_binding_digest, bool& reject) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(state_mutex_);
    reject=false;
    if (!healthy()) return false;
    if (!semantic_identity_compaction_) return true;
    if (!semantic_identity_roots_bound_) return false;
    std::uint64_t ordinal=0;
    std::uint32_t offset=0;
    bool found=false;
    if (!find_identity_index(key.str(),ordinal,offset,found)) return false;
    if (found) return true;
    for (std::size_t i=0;i<semantic_replay_fence_count_;++i) {
        const auto& fence=semantic_replay_fences_[i];
        if (fence.physical_device_id!=key.physical_device_id || fence.source_id!=key.source_id)
            continue;
        // GIC v2 floors did not bind the enrollment owner and remain
        // conservative. GIC v3 floors apply to exactly one owner generation.
        if (fence.enrollment_slot!=0xff) {
            if (fence.enrollment_slot!=enrollment_slot) continue;
            if (enrollment_generation<fence.enrollment_generation ||
                (enrollment_generation==fence.enrollment_generation &&
                 fence.owner_binding_digest!=owner_binding_digest)) {
                reject=true;
                return true;
            }
            if (enrollment_generation>fence.enrollment_generation) continue;
        }
        reject=key.session_id<fence.origin_session ||
            (key.session_id==fence.origin_session &&
             key.sequence<=fence.durable_admission_highwater);
        return true;
    }
    return true;
}
} // namespace gs::hub::storage
