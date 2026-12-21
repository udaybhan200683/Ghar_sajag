#pragma once

#include "storage/runtime_state_store.hpp"

#include <algorithm>
#include <limits>

namespace gs::hub::storage {

// Authenticated append stream owned by RuntimeStateStore under its lifecycle
// lock. A reducer checkpoint selects an exact bank prefix; unselected tails
// never confer ownership. The record selector and predecessor digest are AAD.
class RuleIntentStream {
public:
    using Kind = IntentStreamKind;
    using Reference = IntentStreamReference;
    static constexpr std::size_t frame_overhead = 41;
    static constexpr std::size_t maximum_plaintext = 790;
    using Visitor = bool (*)(void*, std::uint64_t, Kind, const security::Bytes&);

    RuleIntentStream(RuntimeStateFiles& files, security::CommissioningCrypto& crypto,
                     const security::Key32& runtime_key)
        : files_(files), crypto_(crypto) {
        const security::Bytes label{'g','s','-','i','n','t','e','n','t','-','s','t','r','e','a','m',1};
        valid_ = std::any_of(runtime_key.begin(), runtime_key.end(), [](auto b) { return b != 0; }) &&
            crypto_.hkdf_sha256(runtime_key, label, label, key_);
    }
    ~RuleIntentStream() { crypto_.secure_zero(key_.data(), key_.size()); }
    RuleIntentStream(const RuleIntentStream&) = delete;
    RuleIntentStream& operator=(const RuleIntentStream&) = delete;

    // Admission and total capacity reservation belong to the enclosing owner.
    // A successfully staged frame is not selected until the checkpoint commit.
    bool stage(const Reference& prior, Kind kind, const security::Bytes& plaintext,
               std::uint32_t maximum_bytes, Reference& candidate) {
        if (!valid_ || !valid_reference(prior) || !valid_kind(kind) || plaintext.empty() ||
            plaintext.size() > maximum_plaintext || prior.records == UINT64_MAX ||
            prior.bytes > maximum_bytes || frame_overhead + plaintext.size() > maximum_bytes - prior.bytes)
            return false;
        bool found = false;
        std::uint32_t size = 0;
        if (!files_.state_size(file(prior.bank), found, size) || size != prior.bytes ||
            (!found && prior.bytes != 0)) return false;
        security::Bytes header;
        put(header, static_cast<std::uint32_t>(frame_overhead + plaintext.size()), 4);
        header.push_back(static_cast<std::uint8_t>(kind));
        put(header, prior.records + 1, 8);
        security::Nonce12 nonce{};
        security::GcmTag tag{};
        security::Bytes cipher;
        const auto aad = associated_data(prior, header);
        if (!crypto_.random_bytes(nonce.data(), nonce.size()) ||
            !crypto_.seal_aes256_gcm(key_, nonce, aad, plaintext, cipher, tag) ||
            cipher.size() != plaintext.size()) return false;
        security::Bytes frame = header;
        frame.insert(frame.end(), nonce.begin(), nonce.end());
        frame.insert(frame.end(), tag.begin(), tag.end());
        frame.insert(frame.end(), cipher.begin(), cipher.end());
        Reference next = prior;
        ++next.records;
        next.bytes += static_cast<std::uint32_t>(frame.size());
        if (!crypto_.hmac_sha256(key_, frame, next.digest) ||
            !files_.state_append_sync(file(prior.bank), frame)) return false;
        security::Bytes verify(frame.size());
        if (!files_.state_read(file(prior.bank), prior.bytes, verify.data(), verify.size()) ||
            verify != frame) return false;
        candidate = next;
        return true;
    }

    // Read only the authenticated selected prefix. A visitor may reconstruct
    // an index but its result is provisional until the final digest matches.
    bool scan(const Reference& selected, Visitor visitor = nullptr, void* context = nullptr) {
        if (!valid_ || !valid_reference(selected)) return false;
        bool found = false;
        std::uint32_t size = 0;
        if (!files_.state_size(file(selected.bank), found, size) || size < selected.bytes ||
            (!found && selected.bytes)) return false;
        Reference prior;
        prior.bank = selected.bank;
        while (prior.bytes < selected.bytes) {
            security::Bytes plaintext;
            Kind kind{};
            Reference next;
            if (!read_next(prior, selected, kind, plaintext, next)) return false;
            prior = next;
            if (prior.records > selected.records || (visitor && !visitor(context, prior.records, kind, plaintext)))
                return false;
        }
        return prior.records == selected.records && prior.digest == selected.digest;
    }

    // The prior reference must come from a previously verified selected scan
    // or a staged frame in the same owner transaction.
    bool read_next(const Reference& prior, const Reference& selected, Kind& kind,
                   security::Bytes& plaintext, Reference& next) {
        if (!valid_ || prior.bank != selected.bank || prior.bytes >= selected.bytes ||
            prior.records >= selected.records) return false;
        const auto remaining = selected.bytes - prior.bytes;
        security::Bytes header(13);
        if (remaining <= frame_overhead || !files_.state_read(file(prior.bank), prior.bytes,
                header.data(), header.size())) return false;
        const auto length = get(header, 0, 4);
        const auto decoded_kind = static_cast<Kind>(header[4]);
        if (length <= frame_overhead || length > frame_overhead + maximum_plaintext ||
            length > remaining || !valid_kind(decoded_kind) || get(header, 5, 8) != prior.records + 1)
            return false;
        security::Bytes frame(static_cast<std::size_t>(length));
        if (!files_.state_read(file(prior.bank), prior.bytes, frame.data(), frame.size()) ||
            !std::equal(header.begin(), header.end(), frame.begin())) return false;
        security::Nonce12 nonce{};
        security::GcmTag tag{};
        std::copy_n(frame.begin() + 13, nonce.size(), nonce.begin());
        std::copy_n(frame.begin() + 25, tag.size(), tag.begin());
        security::Bytes decoded;
        Reference candidate = prior;
        if (!crypto_.open_aes256_gcm(key_, nonce, associated_data(prior, header),
                security::Bytes(frame.begin() + frame_overhead, frame.end()), tag, decoded) ||
            decoded.size() != length - frame_overhead ||
            !crypto_.hmac_sha256(key_, frame, candidate.digest)) return false;
        ++candidate.records;
        candidate.bytes += static_cast<std::uint32_t>(length);
        kind = decoded_kind;
        plaintext = std::move(decoded);
        next = candidate;
        return true;
    }

    // Only after checkpoint authority and the selected chain have been
    // validated may recovery discard an interrupted, unselected append tail.
    bool discard_unselected_tail(const Reference& selected) {
        if (!valid_ || !valid_reference(selected)) return false;
        bool found = false;
        std::uint32_t size = 0;
        if (!files_.state_size(file(selected.bank), found, size)) return false;
        // A clean extent needs no traversal when its reference came from the
        // enclosing owner's verified selected checkpoint.
        if (size == selected.bytes) return scan(selected);
        return found && size > selected.bytes && scan(selected) &&
            files_.state_truncate(file(selected.bank), selected.bytes);
    }
    bool prepare_append(const Reference& selected) {
        if (!valid_ || !valid_reference(selected)) return false;
        bool found = false;
        std::uint32_t size = 0;
        if (!files_.state_size(file(selected.bank), found, size)) return false;
        if (size == selected.bytes) return found || selected.bytes == 0;
        return discard_unselected_tail(selected);
    }

    // Begin a copy-on-write replacement only in the bank which is not named
    // by the authenticated selected root. The caller must keep the current
    // selected bank intact until the replacement root has been published.
    bool begin_compaction(const Reference& selected, std::uint8_t target_bank) {
        if (!valid_ || !valid_reference(selected) || target_bank > 1 ||
            target_bank == selected.bank || !scan(selected)) return false;
        return files_.state_truncate(file(target_bank), 0);
    }

    // Once the selected root and its complete frame chain have been verified,
    // the other bank is no longer authoritative and can be reclaimed. If
    // publication was interrupted, recovery still names the old bank and this
    // method removes only the incomplete candidate.
    bool remove_unselected_bank(const Reference& selected) {
        return valid_ && valid_reference(selected) && scan(selected) &&
            files_.state_remove(file(static_cast<std::uint8_t>(1U-selected.bank)));
    }

private:
    static const char* file(std::uint8_t bank) { return bank == 0 ? "intent.a" : "intent.b"; }
    static bool valid_kind(Kind kind) {
        return kind >= Kind::Context && kind <= Kind::Completed;
    }
    static bool valid_reference(const Reference& reference) {
        const bool digest_nonzero = std::any_of(reference.digest.begin(), reference.digest.end(),
                                               [](auto b) { return b != 0; });
        return reference.bank <= 1 && (reference.bytes == 0 ?
            reference.records == 0 && !digest_nonzero : reference.records != 0 && digest_nonzero &&
            reference.records <= reference.bytes / (frame_overhead + 1));
    }
    static void put(security::Bytes& data, std::uint64_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i) data.push_back(static_cast<std::uint8_t>(value >> (8U * i)));
    }
    static std::uint64_t get(const security::Bytes& data, std::size_t offset, unsigned count) {
        std::uint64_t value = 0;
        for (unsigned i = 0; i < count; ++i) value |= static_cast<std::uint64_t>(data[offset + i]) << (8U * i);
        return value;
    }
    static security::Bytes associated_data(const Reference& prior, const security::Bytes& header) {
        security::Bytes aad{'G','S','I',1,prior.bank};
        aad.insert(aad.end(), header.begin(), header.end());
        aad.insert(aad.end(), prior.digest.begin(), prior.digest.end());
        return aad;
    }
    RuntimeStateFiles& files_;
    security::CommissioningCrypto& crypto_;
    security::Key32 key_{};
    bool valid_{false};
};

} // namespace gs::hub::storage
