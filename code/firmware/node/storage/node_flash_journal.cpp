#include "storage/node_flash_journal.hpp"
#include "storage/node_recovery_persistence.hpp"
#include <algorithm>
#include <limits>
#include <utility>

namespace gs::node {
namespace {
using security::Bytes;
void put(Bytes& b, std::uint64_t v, unsigned n) {
    for (unsigned i=n; i>0; --i) b.push_back(static_cast<std::uint8_t>(v >> ((i-1)*8)));
}
std::uint64_t get(const Bytes& b, std::size_t p, unsigned n) {
    std::uint64_t v=0;
    for (unsigned i=0;i<n;++i) v=(v<<8)|b[p+i];
    return v;
}
// Preserve the existing frame/reserve contract for the 24-byte wire location.
// The separately encrypted root checkpoint uses its own explicit 1055-byte bound.
constexpr std::size_t maximum_frame=192;
}
NodeFlashJournal::NodeFlashJournal(security::CommissioningCrypto& crypto,
    NodeJournalBanks& banks, security::SecurityBlobStore& roots,
    const security::Key32& key, std::string home, std::string hub,
    std::string node, std::size_t capacity, bool activity_checkpoint_candidate)
    : crypto_(crypto), banks_(banks), roots_(roots), key_(key),
      node_(std::move(node)), capacity_(capacity),
      activity_checkpoint_candidate_(activity_checkpoint_candidate) {
    if (home.empty() || hub.empty() || node_.empty() || home.size()>64 ||
        hub.size()>64 || node_.size()>64 || capacity==0 || capacity>2048 ||
        std::all_of(key.begin(),key.end(),[](auto v){return v==0;})) {
        capacity_=0; return;
    }
    authority_={'G','S','N','J',1};
    for (const auto* s : {&home,&hub,&node_}) {
        authority_.push_back(static_cast<std::uint8_t>(s->size()));
        authority_.insert(authority_.end(),s->begin(),s->end());
    }
    if (!index_.reserve(capacity_)) capacity_=0;
}
NodeFlashJournal::~NodeFlashJournal() { crypto_.secure_zero(key_.data(),key_.size()); }

bool NodeFlashJournal::seal(std::uint8_t op,const Bytes& data,Bytes& out,std::size_t limit) const {
    security::Nonce12 nonce{};
    if (!crypto_.random_bytes(nonce.data(),nonce.size())) return false;
    Bytes plain{op}; plain.insert(plain.end(),data.begin(),data.end());
    Bytes cipher; security::GcmTag tag{};
    const bool okay=crypto_.seal_aes256_gcm(key_,nonce,authority_,plain,cipher,tag);
    crypto_.secure_zero(plain.data(),plain.size());
    if (!okay || cipher.size()+30>limit) return false;
    out.clear(); put(out,cipher.size()+30,2);
    out.insert(out.end(),nonce.begin(),nonce.end());
    out.insert(out.end(),cipher.begin(),cipher.end());
    out.insert(out.end(),tag.begin(),tag.end()); return true;
}
bool NodeFlashJournal::open(const Bytes& frame,std::uint8_t& op,Bytes& data,std::size_t limit) const {
    if (frame.size()<31 || frame.size()>limit || get(frame,0,2)!=frame.size()) return false;
    security::Nonce12 nonce{}; security::GcmTag tag{};
    std::copy_n(frame.begin()+2,nonce.size(),nonce.begin());
    std::copy_n(frame.end()-tag.size(),tag.size(),tag.begin());
    Bytes cipher(frame.begin()+14,frame.end()-16), plain;
    if (!crypto_.open_aes256_gcm(key_,nonce,authority_,cipher,tag,plain) || plain.empty()) return false;
    op=plain.front(); data.assign(plain.begin()+1,plain.end());
    crypto_.secure_zero(plain.data(),plain.size()); return op==1 || op==2 || op==3;
}
bool NodeFlashJournal::root_blob(const Root& r,Bytes& b) const {
    b={'G','S','N','J',static_cast<std::uint8_t>(r.activity_format ? 2 : 1)}; b.push_back(r.bank); put(b,r.bytes,4); put(b,r.frames,4);
    put(b,r.generation,8); put(b,r.session,8); put(b,r.sequence,8);
    put(b,r.boot,8); put(b,r.report,8); put(b,r.epoch,4); b.push_back(r.gap ? 1 : 0);
    b.insert(b.end(),r.chain.begin(),r.chain.end());
    if (r.activity_format) {
        if (r.activity_cipher.size() > 1055) return false;
        put(b,r.activity_cipher.size(),2);
        b.insert(b.end(),r.activity_cipher.begin(),r.activity_cipher.end());
    }
    security::Key32 mac{};
    Bytes signed_root=authority_; signed_root.insert(signed_root.end(),b.begin(),b.end());
    if (!crypto_.hmac_sha256(key_,signed_root,mac)) return false;
    b.insert(b.end(),mac.begin(),mac.end()); return true;
}
bool NodeFlashJournal::parse_root(const Bytes& b,Root& r) const {
    const std::size_t p=5;
    if (capacity_==0 || b.size()<p+118 || b.size()>p+118+2+1055 ||
        b[0]!='G' || b[1]!='S' || b[2]!='N' || b[3]!='J' ||
        (b[4]!=1 && b[4]!=2) ||
        (b[4]==1 && b.size()!=p+118) ||
        (b[4]==2 && (!activity_checkpoint_candidate_ || b.size()<p+120))) return false;
    Bytes signed_bytes=authority_; signed_bytes.insert(signed_bytes.end(),b.begin(),b.end()-32); security::Key32 mac{};
    if (!crypto_.hmac_sha256(key_,signed_bytes,mac) ||
        !crypto_.constant_time_equal(mac.data(),b.data()+b.size()-32,32)) return false;
    r.activity_format=b[4]==2;
    if (r.activity_format) {
        const auto size=get(b,p+86,2);
        if (b.size()!=p+120+size) return false;
        r.activity_cipher.assign(b.begin()+p+88,b.end()-32);
        if (!r.activity_cipher.empty()) {
            Bytes plain; std::uint8_t op=0; NodeRuntimeRecoveryState metadata;
            if (!open(r.activity_cipher,op,plain,1055) || op!=3 ||
                !decode_node_recovery_metadata(plain,metadata) || metadata.node_id!=node_)
                return false;
        }
    }
    r.bank=b[p]; r.bytes=static_cast<std::uint32_t>(get(b,p+1,4));
    r.frames=static_cast<std::uint32_t>(get(b,p+5,4)); r.generation=get(b,p+9,8);
    r.session=get(b,p+17,8); r.sequence=get(b,p+25,8);
    r.boot=get(b,p+33,8); r.report=get(b,p+41,8);
    r.epoch=static_cast<std::uint32_t>(get(b,p+49,4));
    if (b[p+53]>1) return false;
    r.gap=b[p+53]!=0;
    std::copy_n(b.begin()+p+54,32,r.chain.begin());
    return r.bank<2 && r.bytes<=banks_.bank_capacity() && r.generation>0 &&
        r.frames<=r.bytes/31 && ((r.bytes==0)==(r.frames==0));
}
bool NodeFlashJournal::publish(const Root& next) {
    Bytes expected,actual; bool found=false;
    last_failure_=JournalFailure::Rejected;
    if (!root_blob(next,expected)) return false;
    const bool written=roots_.write(expected);
    if (written && roots_.verifies_committed_bytes()) {
        root_=next;last_failure_=JournalFailure::None;return true;
    }
    if (!roots_.read(actual,found)) {
        healthy_=false; last_failure_=JournalFailure::RetryableIo; return false;
    }
    if (!found || actual!=expected) {
        Root previous;
        const bool valid_previous=found && parse_root(actual,previous);
        healthy_=false;
        last_failure_=!written && (!found || valid_previous)
            ? JournalFailure::RetryableIo : JournalFailure::IntegrityFailure;
        return false;
    }
    root_=next; last_failure_=JournalFailure::None; return true;
}
bool NodeFlashJournal::selected() {
    Bytes expected, actual; bool found=false;
    if (!healthy_) return false;
    if (!root_blob(root_,expected)) {last_failure_=JournalFailure::Rejected;return false;}
    if (!roots_.read(actual,found)) {
        healthy_=false;last_failure_=JournalFailure::RetryableIo;return false;
    }
    if (!found || actual!=expected) {
        healthy_=false;last_failure_=JournalFailure::IntegrityFailure;return false;
    }
    return true;
}
bool NodeFlashJournal::extend(Root& next,const Bytes& frame) {
    if (frame.size()>banks_.bank_capacity()-next.bytes || next.frames==UINT32_MAX) return false;
    if (!banks_.append(next.bank,next.bytes,frame) || !banks_.sync(next.bank)) {
        healthy_=false; return false;
    }
    Bytes verify;
    if (!frame_at(next.bank,next.bytes,next.bytes+static_cast<std::uint32_t>(frame.size()),verify) || verify!=frame) {
        healthy_=false; return false;
    }
    Bytes chained(next.chain.begin(),next.chain.end());
    chained.insert(chained.end(),frame.begin(),frame.end());
    security::Key32 digest{};
    if (!crypto_.hmac_sha256(key_,chained,digest)) {healthy_=false;return false;}
    next.chain=digest; next.bytes+=static_cast<std::uint32_t>(frame.size()); ++next.frames; return true;
}
bool NodeFlashJournal::frame_at(std::uint8_t bank,std::uint32_t offset,std::uint32_t end,Bytes& out) const {
    if (offset>end || end-offset<2) return false;
    out.resize(2);
    if (!banks_.read(bank,offset,out.data(),2)) {
        last_failure_=JournalFailure::RetryableIo;return false;
    }
    const auto length=get(out,0,2);
    if (length<31 || length>maximum_frame || length>end-offset) return false;
    out.resize(static_cast<std::size_t>(length));
    if (!banks_.read(bank,offset,out.data(),out.size())) {
        last_failure_=JournalFailure::RetryableIo;return false;
    }
    return true;
}
bool NodeFlashJournal::initialize_empty() {
    Bytes prior; bool found=false;
    if (capacity_==0 || !roots_.read(prior,found) || found) return false;
    // Explicit initialization only; never invoked implicitly by recover().
    bool first=false,second=false;
    if (!banks_.empty(0,first) || !banks_.empty(1,second) || !first || !second ||
        !banks_.erase(0) || !banks_.erase(1)) return false;
    Root next; next.generation=1; next.activity_format=activity_checkpoint_candidate_;
    if (!publish(next)) return false;
    index_.clear(); healthy_=true; return true;
}
bool NodeFlashJournal::recover() {
    healthy_=false; index_.clear(); Bytes blob; bool found=false; Root selected;
    last_failure_=JournalFailure::IntegrityFailure;
    if (!roots_.read(blob,found)) {last_failure_=JournalFailure::RetryableIo;return false;}
    if (!found || !parse_root(blob,selected)) return false;
    Root scanned; scanned.bank=selected.bank;
    while (scanned.bytes<selected.bytes) {
        Bytes frame,data; std::uint8_t op=0;
        if (!frame_at(selected.bank,scanned.bytes,selected.bytes,frame) || !open(frame,op,data)) return false;
        if (op==1) {
            DomainEvent event;
            if (!decode_node_inventory_row(data,node_,event) || index_.size()>=capacity_) return false;
            const auto duplicate=std::find_if(index_.begin(),index_.end(),[&](const Row& r){return r.session==event.key.session_id && r.sequence==event.key.sequence;});
            if (duplicate!=index_.end()) return false;
            index_.push_back({event.key.session_id,event.key.sequence,scanned.bytes,
                             static_cast<std::uint16_t>(frame.size()),event.kind});
        } else if (op==2) {
            if (data.size()!=16) return false;
            const auto session=get(data,0,8),sequence=get(data,8,8);
            auto row=std::find_if(index_.begin(),index_.end(),[&](const Row& r){return r.session==session && r.sequence==sequence;});
            if (row==index_.end()) return false;
            index_.erase(row);
        } else return false;
        Bytes chained(scanned.chain.begin(),scanned.chain.end()); chained.insert(chained.end(),frame.begin(),frame.end());
        security::Key32 digest{}; if (!crypto_.hmac_sha256(key_,chained,digest)) return false;
        scanned.chain=digest; scanned.bytes+=static_cast<std::uint32_t>(frame.size()); ++scanned.frames;
    }
    if (scanned.frames!=selected.frames || scanned.chain!=selected.chain) return false;
    root_=selected; healthy_=true; copy_before_append_=true; last_failure_=JournalFailure::None; return true;
}
bool NodeFlashJournal::can_append(EventKind kind) const {
    const auto reserve=(capacity_+4)/5;
    const auto ordinary=static_cast<std::size_t>(std::count_if(index_.begin(),index_.end(),[](const Row& r){return is_ordinary_motion(r.kind);}));
    const auto protected_count=index_.size()-ordinary;
    const auto protected_slots=reserve>protected_count ? reserve-protected_count : 0;
    const auto protected_bytes=is_ordinary_motion(kind) ? protected_slots*(maximum_frame+47U) : 0;
    return healthy_ && is_business_event(kind) && index_.size()<capacity_ &&
        (!is_ordinary_motion(kind) || ordinary<capacity_-reserve) &&
        static_cast<std::uint64_t>(banks_.bank_capacity()-root_.bytes)>=
            maximum_frame + (index_.size()+1)*47U + protected_bytes && root_.generation<UINT64_MAX;
}
bool NodeFlashJournal::contains(const EventKey& key) const {
    return healthy_ && key.source_id==node_ && key.physical_device_id.empty() &&
        std::any_of(index_.begin(),index_.end(),[&](const Row& r){return r.session==key.session_id && r.sequence==key.sequence;});
}
bool NodeFlashJournal::read_at(std::size_t i,DomainEvent& out) const {
    if (!healthy_ || i>=index_.size()) return false;
    const auto& row=index_[i]; Bytes frame,data; std::uint8_t op=0;
    if (!frame_at(root_.bank,row.offset,row.offset+row.bytes,frame) || !open(frame,op,data) || op!=1 ||
        !decode_node_inventory_row(data,node_,out) || out.key.session_id!=row.session ||
        out.key.sequence!=row.sequence || out.kind!=row.kind) {healthy_=false;return false;}
    return true;
}
bool NodeFlashJournal::key_at(std::size_t i,EventKey& key,EventKind& kind) const {
    if (!healthy_ || i>=index_.size()) return false;
    key={node_,index_[i].session,index_[i].sequence}; kind=index_[i].kind; return true;
}
bool NodeFlashJournal::admission_highwater(std::uint64_t session,
                                            std::uint64_t& sequence) const {
    if (!healthy_ || session==0 || root_.session>session) return false;
    sequence=root_.session==session ? root_.sequence : 0;
    return true;
}
bool NodeFlashJournal::commit(std::uint8_t op,const Bytes& data,Root& next) {
    Bytes frame;
    if (!selected() || root_.generation==UINT64_MAX || !seal(op,data,frame)) return false;
    next.generation=root_.generation+1;
    return extend(next,frame) && publish(next);
}
bool NodeFlashJournal::append(const DomainEvent& event) {
    if (event.key.source_id!=node_ || !event.key.physical_device_id.empty()) return false;
    Bytes data; if (!encode_node_inventory_row(event,data)) return false;
    if (healthy_ && copy_before_append_ && !compact()) return false;
    if (contains(event.key)) {
        const auto row=std::find_if(index_.begin(),index_.end(),[&](const Row& r){return r.session==event.key.session_id && r.sequence==event.key.sequence;});
        DomainEvent prior; Bytes canonical;
        return read_at(static_cast<std::size_t>(row-index_.begin()),prior) && encode_node_inventory_row(prior,canonical) && canonical==data;
    }
    if (healthy_ && !can_append(event.kind) && index_.size()<capacity_) {
        std::size_t required=maximum_frame+(index_.size()+1)*47U;
        for (const auto& row:index_) required+=row.bytes;
        if (required<=banks_.bank_capacity() && !compact()) return false;
    }
    if (!can_append(event.kind) || event.key.session_id<root_.session ||
        (event.key.session_id==root_.session && event.key.sequence<=root_.sequence)) return false;
    Root next=root_; next.session=event.key.session_id; next.sequence=event.key.sequence;
    const auto offset=next.bytes;
    if (!commit(1,data,next)) return false;
    index_.push_back({event.key.session_id,event.key.sequence,offset,
        static_cast<std::uint16_t>(next.bytes-offset),event.kind}); return true;
}
bool NodeFlashJournal::retire(const EventKey& key,AckClass ack) {
    if (ack!=AckClass::Durable || !contains(key)) return false;
    if (copy_before_append_ && !compact()) return false;
    Bytes data; put(data,key.session_id,8); put(data,key.sequence,8); Root next=root_;
    if (!commit(2,data,next)) return false;
    const auto row=std::find_if(index_.begin(),index_.end(),[&](const Row& r){return r.session==key.session_id && r.sequence==key.sequence;});
    index_.erase(row); return true;
}
bool NodeFlashJournal::compact() {
    if (!selected() || root_.generation==UINT64_MAX) return false;
    Root next=root_; next.bank=static_cast<std::uint8_t>(1-root_.bank);
    next.bytes=0; next.frames=0; next.chain={}; ++next.generation;
    if (!banks_.erase(next.bank)) return false;
    Index replacement;
    if (!replacement.reserve(capacity_)) return false;
    for (std::size_t i=0;i<index_.size();++i) {
        DomainEvent event; Bytes data,frame;
        if (!read_at(i,event) || !encode_node_inventory_row(event,data) || !seal(1,data,frame)) return false;
        const auto offset=next.bytes;
        if (!extend(next,frame)) return false;
        replacement.push_back({event.key.session_id,event.key.sequence,offset,
            static_cast<std::uint16_t>(frame.size()),event.kind});
    }
    if (!publish(next)) return false;
    index_.swap(replacement); copy_before_append_=false; return true;
}
bool NodeFlashJournal::load_metadata(NodeRuntimeRecoveryState& state) const {
    if (!healthy_) return false;
    state={}; state.node_id=node_; state.prior_boot_session=std::max(root_.boot,root_.session);
    state.retirement_epoch=root_.epoch; state.report_generation=std::max(root_.report,root_.generation);
    state.durable_admission_highwater=root_.session==root_.boot ? root_.sequence : 0;
    state.gap_marker_required=root_.gap;
    if (!root_.activity_cipher.empty()) {
        Bytes plain; std::uint8_t op=0; NodeRuntimeRecoveryState metadata;
        if (!open(root_.activity_cipher,op,plain,1055) || op!=3 ||
            !decode_node_recovery_metadata(plain,metadata) || metadata.node_id!=node_)
            return false;
        state.activity_episode=std::move(metadata.activity_episode);
    }
    return true;
}
bool NodeFlashJournal::save_metadata(const NodeRuntimeRecoveryState& state) {
    // Resolve the exact earlier checkpoint publication before accepting a
    // changed request (for example, additional observation-gap evidence).
    if (uncertain_metadata_) {
        const Root frozen=*uncertain_metadata_;
        if (!healthy_ && !recover()) return false;
        Bytes requested, current;
        if (!root_blob(frozen,requested) || !root_blob(root_,current)) return false;
        if (requested!=current) {
            if (root_.generation==UINT64_MAX || root_.generation+1!=frozen.generation) {
                last_failure_=JournalFailure::IntegrityFailure;return false;
            }
            if (!publish(frozen)) return false;
        }
        uncertain_metadata_.reset();
    }
    if (!selected() || state.node_id!=node_ || !state.retained.empty() || !state.pending.empty() ||
        state.prior_boot_session<root_.boot || state.prior_boot_session==0 ||
        state.report_generation<root_.report || state.retirement_epoch<root_.epoch ||
        root_.generation==UINT64_MAX) return false;
    if (state.activity_episode && !activity_checkpoint_candidate_) return false;
    Root next=root_;
    if (activity_checkpoint_candidate_) {
        next.activity_format=true;
        if (state.activity_episode) {
            Bytes metadata;
            if (!encode_node_recovery_metadata(state,metadata)) return false;
            if (!root_.activity_cipher.empty()) {
                Bytes selected_metadata; std::uint8_t op=0;
                if (!open(root_.activity_cipher,op,selected_metadata,1055) || op!=3)
                    return false;
                if (metadata==selected_metadata && root_.boot==state.prior_boot_session &&
                    root_.epoch==state.retirement_epoch && root_.report==state.report_generation &&
                    root_.gap==state.gap_marker_required) return true;
            }
            if (!seal(3,metadata,next.activity_cipher,1055)) return false;
        } else next.activity_cipher.clear();
    }
    ++next.generation; next.boot=state.prior_boot_session;
    next.epoch=state.retirement_epoch; next.report=state.report_generation;
    next.gap=state.gap_marker_required;
    if (publish(next)) return true;
    if (last_failure_==JournalFailure::RetryableIo) uncertain_metadata_=std::move(next);
    return false;
}
} // namespace gs::node
