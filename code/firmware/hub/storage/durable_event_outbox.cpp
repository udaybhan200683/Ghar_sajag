#include "storage/durable_event_outbox.hpp"
#include "storage/runtime_state_store.hpp"
#include <cstdio>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
#include "esp_log.h"
#endif
#endif

namespace gs::hub::storage {
namespace {
constexpr std::size_t kPrefixBytes = 20;
constexpr std::size_t kNonceBytes = 12;
constexpr std::size_t kTagBytes = 16;
constexpr std::size_t kCrcBytes = 4;
constexpr std::size_t kFrameOverheadBytes = kPrefixBytes + kNonceBytes + kTagBytes + kCrcBytes;
constexpr std::size_t kMinimumFrameBytes = kFrameOverheadBytes + 2;
constexpr std::uint8_t kFormatVersion = 1;
constexpr std::uint8_t kEventRecord = 1;
constexpr std::uint8_t kMagic[4] = {'G', 'S', 'O', 'X'};
constexpr std::uint8_t kPublicationMagic[4] = {'G', 'S', 'H', 'D'};
constexpr std::uint8_t kCompletionMagic[4] = {'G', 'S', 'C', 'R'};
constexpr std::uint8_t kCompletionPublicationMagic[4] = {'G', 'S', 'C', 'H'};
constexpr std::uint8_t kLifecycleMagic[4] = {'G', 'S', 'L', 'R'};
constexpr std::size_t kPublicationBodyBytes = 48;
constexpr std::size_t kPublicationBytes = kPublicationBodyBytes + 32;
constexpr std::size_t kLifecycleBodyBytes = 112;
constexpr std::size_t kLifecycleBytes = kLifecycleBodyBytes + 32;
constexpr std::size_t kSnapshotHeaderBytes = kLifecycleBodyBytes + 40;
constexpr std::size_t kReplayFenceBodyBytes = 120;
constexpr std::size_t kReplayFenceSnapshotHeaderBytes = kReplayFenceBodyBytes + 40;
constexpr std::size_t kIndependentCompletionHeaderBytes = kReplayFenceSnapshotHeaderBytes + 8;
constexpr std::size_t kLifecycleMaximumBytes = 8192;
constexpr std::size_t kBodyHeaderBytes = 240;
constexpr std::size_t kIndexBlockEntries = 256;
constexpr char kKeyContext[] = "GharSajag/HubOutbox/EventEncryption/v1";
constexpr char kIdentityContext[] = "GharSajag/HubOutbox/EventIdentity/v1";
constexpr char kPublicationContext[] = "GharSajag/HubOutbox/Publication/v1";
constexpr char kCompletionContext[] = "GharSajag/HubOutbox/BackendCompletion/v1";
constexpr char kCompletionPublicationContext[] = "GharSajag/HubOutbox/CompletionPublication/v1";
constexpr char kLifecycleContext[] = "GharSajag/HubOutbox/LifecycleRoot/v1";

void put_u16(security::Bytes& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
}

void put_u32(std::uint8_t* out, std::uint32_t value) {
    out[0] = static_cast<std::uint8_t>(value >> 24);
    out[1] = static_cast<std::uint8_t>(value >> 16);
    out[2] = static_cast<std::uint8_t>(value >> 8);
    out[3] = static_cast<std::uint8_t>(value);
}

void put_u64(std::uint8_t* out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        out[i] = static_cast<std::uint8_t>(value >> (56U - 8U * i));
}

std::uint16_t get_u16(const std::uint8_t* in) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(in[0]) << 8) | in[1]);
}

std::uint32_t get_u32(const std::uint8_t* in) {
    return (static_cast<std::uint32_t>(in[0]) << 24) |
           (static_cast<std::uint32_t>(in[1]) << 16) |
           (static_cast<std::uint32_t>(in[2]) << 8) | in[3];
}

std::uint64_t get_u64(const std::uint8_t* in) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value = (value << 8) | in[i];
    return value;
}

bool valid_report_reference(const durable::ReportSnapshotReference& reference) {
    return reference.bank < 3 &&
        reference.generation != 0 &&
        std::any_of(reference.digest.begin(), reference.digest.end(),
                    [](std::uint8_t b) { return b != 0; });
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t length) {
    std::uint32_t crc = 0xffffffffU;
    for (std::size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

void* allocate_index(std::size_t bytes) {
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return std::malloc(bytes);
#endif
}

void release_index(void* memory) {
#ifdef ESP_PLATFORM
    heap_caps_free(memory);
#else
    std::free(memory);
#endif
}

int compare_digest(const std::uint8_t left[32], const std::uint8_t right[32]) {
    return std::memcmp(left, right, 32);
}
}  // namespace

// One bounded ciphertext window, used only by the serialized recovery scan.
// Reset before scanning a different file or after any intervening transaction.
// Every frame still passes the same complete decode and authentication checks.
class DurableEventOutbox::RecoveryReadWindow {
public:
    explicit RecoveryReadWindow(SegmentStore& storage)
        : storage_(storage), buffer_(new (std::nothrow) std::uint8_t[capacity]) {}

    void select(std::uint16_t segment, std::uint32_t bytes, bool completion = false) {
        segment_ = segment;
        file_bytes_ = bytes;
        completion_ = completion;
        valid_ = 0;
    }

    bool read(std::uint32_t offset, std::uint8_t* output, std::size_t requested) {
        if (offset > file_bytes_ || requested > file_bytes_ - offset) return false;
        const auto exact_read = [&](std::uint8_t* destination, std::size_t length) {
            std::size_t actual = 0;
            const bool ok = completion_
                ? storage_.read_completion(offset, destination, length, actual)
                : storage_.read(segment_, offset, destination, length, actual);
            return ok && actual == length;
        };
        if (!buffer_ || requested > capacity) {
            valid_ = 0;
            return exact_read(output, requested);
        }
        if (offset >= base_) {
            const auto delta = static_cast<std::size_t>(offset - base_);
            if (delta <= valid_ && requested <= valid_ - delta) {
                storage_.recovery_cached_read();
                std::copy_n(buffer_.get() + delta, requested, output);
                return true;
            }
        }
        valid_ = 0;
        const auto length = std::min<std::size_t>(capacity, file_bytes_ - offset);
        if (!exact_read(buffer_.get(), length)) return false;
        base_ = offset;
        valid_ = length;
        std::copy_n(buffer_.get(), requested, output);
        return true;
    }

private:
    static constexpr std::size_t capacity = 1024;
    SegmentStore& storage_;
    std::unique_ptr<std::uint8_t[]> buffer_;
    std::uint32_t file_bytes_{0};
    std::uint32_t base_{0};
    std::size_t valid_{0};
    std::uint16_t segment_{0};
    bool completion_{false};
};

struct DurableEventOutbox::IndexEntry {
    std::uint8_t identity_digest[32]{};
    std::uint64_t ordinal{0};
    std::uint32_t offset{0};
    std::uint32_t frame_bytes{0};
    std::uint32_t receipt_bytes{0};
    std::uint16_t segment{0};
    bool completed{false};
    bool snapshot_completed{false};
};

bool StorageCapacityPolicy::permits(AdmissionClass admission_class,
                                    std::uint64_t charged_bytes,
                                    std::uint64_t used_bytes,
                                    std::uint64_t log_capacity_bytes) const {
    if (used_bytes > log_capacity_bytes || charged_bytes > log_capacity_bytes - used_bytes)
        return false;
    if (admission_class == AdmissionClass::Protected) return true;
    const auto remaining = log_capacity_bytes - used_bytes - charged_bytes;
    return remaining >= protected_capacity_bytes_;
}

DurableEventOutbox::DurableEventOutbox(
    SegmentStore& storage, security::CommissioningCrypto& crypto,
    const security::Key32& master_storage_key, OutboxLimits limits)
    : storage_(storage), crypto_(crypto), limits_(limits),
      capacity_policy_(limits.protected_capacity_bytes) {
    (void)derive_keys(master_storage_key);
}

DurableEventOutbox::~DurableEventOutbox() {
    for (std::size_t i = 0; i < index_block_count_; ++i) {
        crypto_.secure_zero(index_blocks_[i], kIndexBlockEntries * sizeof(IndexEntry));
        release_index(index_blocks_[i]);
    }
    if (index_blocks_ != nullptr) {
        crypto_.secure_zero(index_blocks_, index_table_capacity_ * sizeof(IndexEntry*));
        release_index(index_blocks_);
    }
    crypto_.secure_zero(event_key_.data(), event_key_.size());
    crypto_.secure_zero(identity_key_.data(), identity_key_.size());
    crypto_.secure_zero(publication_key_.data(), publication_key_.size());
    crypto_.secure_zero(completion_key_.data(), completion_key_.size());
    crypto_.secure_zero(completion_publication_key_.data(), completion_publication_key_.size());
    crypto_.secure_zero(lifecycle_key_.data(), lifecycle_key_.size());
    crypto_.secure_zero(staged_frame_digest_, sizeof(staged_frame_digest_));
    crypto_.secure_zero(staged_completion_digest_, sizeof(staged_completion_digest_));
    crypto_.secure_zero(lifecycle_report_digest_.data(), lifecycle_report_digest_.size());
    crypto_.secure_zero(lifecycle_publication_digest_, sizeof(lifecycle_publication_digest_));
}

bool DurableEventOutbox::derive_keys(const security::Key32& master_storage_key) {
    security::Key32 master = master_storage_key;
    const security::Bytes salt{'G', 'S', 'O', 'X', 1};
    const security::Bytes context(kKeyContext, kKeyContext + sizeof(kKeyContext) - 1);
    const bool event_ok = crypto_.hkdf_sha256(master, salt, context, event_key_);
    const security::Bytes identity_context(kIdentityContext,
        kIdentityContext + sizeof(kIdentityContext) - 1);
    const bool identity_ok = crypto_.hkdf_sha256(master, salt, identity_context,
                                                   identity_key_);
    const security::Bytes publication_context(kPublicationContext,
        kPublicationContext + sizeof(kPublicationContext) - 1);
    const bool publication_ok = crypto_.hkdf_sha256(master, salt,
                                                      publication_context,
                                                      publication_key_);
    const security::Bytes completion_context(kCompletionContext,
        kCompletionContext + sizeof(kCompletionContext) - 1);
    const bool completion_ok = crypto_.hkdf_sha256(master, salt, completion_context,
                                                     completion_key_);
    const security::Bytes completion_publication_context(kCompletionPublicationContext,
        kCompletionPublicationContext + sizeof(kCompletionPublicationContext) - 1);
    const bool completion_publication_ok = crypto_.hkdf_sha256(
        master, salt, completion_publication_context, completion_publication_key_);
    const security::Bytes lifecycle_context(kLifecycleContext,
        kLifecycleContext + sizeof(kLifecycleContext) - 1);
    const bool lifecycle_ok = crypto_.hkdf_sha256(master, salt, lifecycle_context,
                                                    lifecycle_key_);
    crypto_.secure_zero(master.data(), master.size());
    const auto nonzero = [](const security::Key32& key) {
        return std::any_of(key.begin(), key.end(), [](std::uint8_t value) {
            return value != 0;
        });
    };
    key_valid_ = event_ok && identity_ok && publication_ok && nonzero(event_key_) &&
                 completion_ok && completion_publication_ok && lifecycle_ok && nonzero(identity_key_) &&
                 nonzero(publication_key_) && nonzero(completion_key_) &&
                 nonzero(completion_publication_key_) && nonzero(lifecycle_key_);
    return key_valid_;
}

bool DurableEventOutbox::reserve_index(std::size_t required) {
    const auto blocks_required = (required + kIndexBlockEntries - 1) / kIndexBlockEntries;
    if (blocks_required > index_table_capacity_) {
        std::size_t next = index_table_capacity_ == 0 ? 1 : index_table_capacity_;
        while (next < blocks_required) {
            if (next > std::numeric_limits<std::size_t>::max() / 2) return false;
            next *= 2;
        }
        if (next > std::numeric_limits<std::size_t>::max() / sizeof(IndexEntry*))
            return false;
        auto** replacement = static_cast<IndexEntry**>(
            allocate_index(next * sizeof(IndexEntry*)));
        if (replacement == nullptr) return false;
        for (std::size_t i = 0; i < next; ++i)
            ::new (static_cast<void*>(replacement + i)) IndexEntry*(nullptr);
        if (index_block_count_ != 0)
            std::copy_n(index_blocks_, index_block_count_, replacement);
        if (index_blocks_ != nullptr) {
            crypto_.secure_zero(index_blocks_,
                                index_table_capacity_ * sizeof(IndexEntry*));
            release_index(index_blocks_);
        }
        index_blocks_ = replacement;
        index_table_capacity_ = next;
    }
    while (index_block_count_ < blocks_required) {
        auto* block = static_cast<IndexEntry*>(
            allocate_index(kIndexBlockEntries * sizeof(IndexEntry)));
        if (block == nullptr) return false;
        for (std::size_t i = 0; i < kIndexBlockEntries; ++i)
            ::new (static_cast<void*>(block + i)) IndexEntry{};
        index_blocks_[index_block_count_++] = block;
    }
    return true;
}

std::size_t DurableEventOutbox::index_memory_bytes() const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    return index_block_count_ * kIndexBlockEntries * sizeof(IndexEntry) +
           index_table_capacity_ * sizeof(IndexEntry*);
}

DurableEventOutbox::IndexEntry& DurableEventOutbox::entry_at(std::size_t index) {
    return index_blocks_[index / kIndexBlockEntries][index % kIndexBlockEntries];
}

const DurableEventOutbox::IndexEntry& DurableEventOutbox::entry_at(
    std::size_t index) const {
    return index_blocks_[index / kIndexBlockEntries][index % kIndexBlockEntries];
}

void DurableEventOutbox::clear_index() {
    for (std::size_t i = 0; i < index_block_count_; ++i)
        crypto_.secure_zero(index_blocks_[i], kIndexBlockEntries * sizeof(IndexEntry));
    index_size_ = 0;
    future_completion_bytes_ = 0;
}

std::size_t DurableEventOutbox::find_index(const std::uint8_t digest[32]) const {
    std::size_t first = 0;
    std::size_t count = index_size_;
    while (count != 0) {
        const auto step = count / 2;
        const auto middle = first + step;
        const int order = compare_digest(entry_at(middle).identity_digest, digest);
        if (order < 0) {
            first = middle + 1;
            count -= step + 1;
        } else {
            count = step;
        }
    }
    return first;
}

bool DurableEventOutbox::insert_index(const IndexEntry& entry) {
    if (!reserve_index(index_size_ + 1)) return false;
    const auto at = find_index(entry.identity_digest);
    if (at < index_size_ &&
        compare_digest(entry_at(at).identity_digest, entry.identity_digest) == 0)
        return false;
    for (std::size_t cursor = index_size_; cursor > at; --cursor)
        entry_at(cursor) = entry_at(cursor - 1);
    entry_at(at) = entry;
    ++index_size_;
    if (!entry.completed) future_completion_bytes_ += entry.receipt_bytes;
    return true;
}

bool DurableEventOutbox::digest_identity(const std::string& key, std::uint8_t digest[32]) {
    security::Bytes message(kIdentityContext, kIdentityContext + sizeof(kIdentityContext) - 1);
    message.insert(message.end(), key.begin(), key.end());
    security::Key32 result{};
    if (!crypto_.hmac_sha256(identity_key_, message, result)) return false;
    std::memcpy(digest, result.data(), result.size());
    crypto_.secure_zero(result.data(), result.size());
    crypto_.secure_zero(message.data(), message.size());
    return true;
}

bool DurableEventOutbox::encode_record(std::uint64_t ordinal, const std::string& key,
                                       const security::Bytes& payload,
                                       security::Bytes& frame) {
    if (!key_valid_ || key.empty() || key.size() > limits_.maximum_key_bytes ||
        payload.size() > limits_.maximum_payload_bytes || key.size() > 0xffffU ||
        payload.size() > std::numeric_limits<std::uint32_t>::max() - key.size() - 2U)
        return false;
    security::Bytes plain;
    plain.reserve(2 + key.size() + payload.size());
    put_u16(plain, static_cast<std::uint16_t>(key.size()));
    plain.insert(plain.end(), key.begin(), key.end());
    plain.insert(plain.end(), payload.begin(), payload.end());

    std::array<std::uint8_t, kPrefixBytes> prefix{};
    std::memcpy(prefix.data(), kMagic, sizeof(kMagic));
    prefix[4] = kFormatVersion;
    prefix[5] = kEventRecord;
    prefix[6] = 0;
    prefix[7] = 0;
    put_u64(prefix.data() + 8, ordinal);
    put_u32(prefix.data() + 16, static_cast<std::uint32_t>(plain.size()));

    security::Nonce12 nonce{};
    security::GcmTag tag{};
    security::Bytes cipher;
    const security::Bytes aad(prefix.begin(), prefix.end());
    if (!crypto_.random_bytes(nonce.data(), nonce.size()) ||
        !crypto_.seal_aes256_gcm(event_key_, nonce, aad, plain, cipher, tag)) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    frame.clear();
    frame.reserve(prefix.size() + nonce.size() + cipher.size() + tag.size() + kCrcBytes);
    frame.insert(frame.end(), prefix.begin(), prefix.end());
    frame.insert(frame.end(), nonce.begin(), nonce.end());
    frame.insert(frame.end(), cipher.begin(), cipher.end());
    frame.insert(frame.end(), tag.begin(), tag.end());
    const auto crc = crc32(frame.data(), frame.size());
    frame.push_back(static_cast<std::uint8_t>(crc >> 24));
    frame.push_back(static_cast<std::uint8_t>(crc >> 16));
    frame.push_back(static_cast<std::uint8_t>(crc >> 8));
    frame.push_back(static_cast<std::uint8_t>(crc));
    crypto_.secure_zero(plain.data(), plain.size());
    return true;
}

bool DurableEventOutbox::encode_publication(
    std::uint64_t ordinal, const std::uint8_t frame_digest[32],
    security::Bytes& marker) {
    if (!key_valid_ || ordinal == 0 || frame_digest == nullptr) return false;
    marker.assign(kPublicationBytes, 0);
    std::copy_n(kPublicationMagic, sizeof(kPublicationMagic), marker.begin());
    marker[4] = kFormatVersion;
    put_u64(marker.data() + 8, ordinal);
    std::copy_n(frame_digest, 32, marker.begin() + 16);
    security::Bytes authenticated(marker.begin(), marker.begin() + kPublicationBodyBytes);
    security::Key32 mac{};
    const bool ok = crypto_.hmac_sha256(publication_key_, authenticated, mac);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    if (!ok) {
        crypto_.secure_zero(mac.data(), mac.size());
        marker.clear();
        return false;
    }
    std::copy(mac.begin(), mac.end(), marker.begin() + kPublicationBodyBytes);
    crypto_.secure_zero(mac.data(), mac.size());
    return true;
}

bool DurableEventOutbox::decode_publication(
    const security::Bytes& marker, std::uint64_t& ordinal,
    std::uint8_t frame_digest[32]) {
    if (!key_valid_ || marker.size() != kPublicationBytes || frame_digest == nullptr ||
        !std::equal(std::begin(kPublicationMagic), std::end(kPublicationMagic),
                    marker.begin()) || marker[4] != kFormatVersion || marker[5] != 0 ||
        marker[6] != 0 || marker[7] != 0)
        return false;
    security::Bytes authenticated(marker.begin(), marker.begin() + kPublicationBodyBytes);
    security::Key32 expected{};
    const bool mac_ok = crypto_.hmac_sha256(publication_key_, authenticated, expected);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    const bool equal = mac_ok && crypto_.constant_time_equal(
        expected.data(), marker.data() + kPublicationBodyBytes, expected.size());
    crypto_.secure_zero(expected.data(), expected.size());
    if (!equal) return false;
    ordinal = get_u64(marker.data() + 8);
    if (ordinal == 0) return false;
    std::copy_n(marker.data() + 16, 32, frame_digest);
    return true;
}

bool DurableEventOutbox::encode_completion(std::uint64_t completion_ordinal,
        std::uint64_t event_ordinal, const std::string& key, security::Bytes& frame) {
    if (!key_valid_ || completion_ordinal == 0 || event_ordinal == 0 || key.empty() ||
        key.size() > limits_.maximum_key_bytes || key.size() > 0xffffU) return false;
    security::Bytes plain;
    plain.reserve(10 + key.size());
    for (int shift = 56; shift >= 0; shift -= 8)
        plain.push_back(static_cast<std::uint8_t>(event_ordinal >> shift));
    put_u16(plain, static_cast<std::uint16_t>(key.size()));
    plain.insert(plain.end(), key.begin(), key.end());
    std::array<std::uint8_t, kPrefixBytes> prefix{};
    std::copy_n(kCompletionMagic, sizeof(kCompletionMagic), prefix.begin());
    prefix[4] = kFormatVersion;
    prefix[5] = 1;
    put_u64(prefix.data() + 8, completion_ordinal);
    put_u32(prefix.data() + 16, static_cast<std::uint32_t>(plain.size()));
    security::Nonce12 nonce{};
    security::GcmTag tag{};
    security::Bytes cipher;
    const security::Bytes aad(prefix.begin(), prefix.end());
    const bool sealed = crypto_.random_bytes(nonce.data(), nonce.size()) &&
        crypto_.seal_aes256_gcm(completion_key_, nonce, aad, plain, cipher, tag);
    crypto_.secure_zero(plain.data(), plain.size());
    if (!sealed) return false;
    frame.clear();
    frame.reserve(prefix.size() + nonce.size() + cipher.size() + tag.size() + kCrcBytes);
    frame.insert(frame.end(), prefix.begin(), prefix.end());
    frame.insert(frame.end(), nonce.begin(), nonce.end());
    frame.insert(frame.end(), cipher.begin(), cipher.end());
    frame.insert(frame.end(), tag.begin(), tag.end());
    const auto crc = crc32(frame.data(), frame.size());
    frame.push_back(static_cast<std::uint8_t>(crc >> 24));
    frame.push_back(static_cast<std::uint8_t>(crc >> 16));
    frame.push_back(static_cast<std::uint8_t>(crc >> 8));
    frame.push_back(static_cast<std::uint8_t>(crc));
    return true;
}

bool DurableEventOutbox::decode_completion(std::uint32_t offset,
        std::uint32_t frame_bytes, std::uint64_t expected_completion_ordinal,
        std::uint64_t& event_ordinal, std::string& key,
        std::uint8_t frame_digest[32], RecoveryReadWindow* window) {
    if (frame_bytes < kMinimumFrameBytes || frame_digest == nullptr) return false;
    security::Bytes frame(frame_bytes);
    std::size_t actual = 0;
    const bool read_ok = window ? window->read(offset, frame.data(), frame.size()) :
        storage_.read_completion(offset, frame.data(), frame.size(), actual) && actual == frame.size();
    if (!read_ok || std::memcmp(frame.data(), kCompletionMagic, 4) != 0 ||
        frame[4] != kFormatVersion || frame[5] != 1 || frame[6] != 0 || frame[7] != 0 ||
        get_u64(frame.data() + 8) != expected_completion_ordinal ||
        static_cast<std::uint64_t>(get_u32(frame.data() + 16)) + kFrameOverheadBytes !=
            frame_bytes || crc32(frame.data(), frame.size() - kCrcBytes) !=
                get_u32(frame.data() + frame.size() - kCrcBytes)) return false;
    const auto plain_bytes = get_u32(frame.data() + 16);
    security::Nonce12 nonce{};
    std::copy_n(frame.data() + kPrefixBytes, nonce.size(), nonce.begin());
    security::GcmTag tag{};
    std::copy_n(frame.data() + kPrefixBytes + nonce.size() + plain_bytes,
                tag.size(), tag.begin());
    const security::Bytes aad(frame.begin(), frame.begin() + kPrefixBytes);
    const security::Bytes cipher(frame.begin() + kPrefixBytes + nonce.size(),
        frame.begin() + kPrefixBytes + nonce.size() + plain_bytes);
    security::Bytes plain;
    if (!crypto_.open_aes256_gcm(completion_key_, nonce, aad, cipher, tag, plain) ||
        plain.size() < 11) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    event_ordinal = get_u64(plain.data());
    const auto key_bytes = get_u16(plain.data() + 8);
    if (event_ordinal == 0 || key_bytes == 0 || key_bytes > limits_.maximum_key_bytes ||
        static_cast<std::size_t>(key_bytes) + 10 != plain.size()) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    key.assign(reinterpret_cast<const char*>(plain.data() + 10), key_bytes);
    crypto_.secure_zero(plain.data(), plain.size());
    security::Key32 digest{};
    if (!crypto_.hmac_sha256(completion_publication_key_, frame, digest)) return false;
    std::copy(digest.begin(), digest.end(), frame_digest);
    crypto_.secure_zero(digest.data(), digest.size());
    return true;
}

bool DurableEventOutbox::encode_completion_publication(std::uint64_t ordinal,
        const std::uint8_t frame_digest[32], security::Bytes& marker) {
    if (!key_valid_ || frame_digest == nullptr) return false;
    const bool snapshot = body_manifest_ || !completion_snapshot_.empty();
    const auto body_bytes = kPublicationBodyBytes + (snapshot ? 8 : 0);
    marker.assign(body_bytes + 32, 0);
    std::copy_n(kCompletionPublicationMagic, 4, marker.begin());
    marker[4] = snapshot ? 2 : kFormatVersion;
    put_u64(marker.data() + 8, ordinal);
    std::copy_n(frame_digest, 32, marker.begin() + 16);
    if (snapshot) put_u64(marker.data() + 48, (body_manifest_ || independent_completion_generation_)
        ? completion_generation_ : lifecycle_generation_);
    security::Bytes authenticated(marker.begin(), marker.begin() + body_bytes);
    security::Key32 mac{};
    const bool okay = crypto_.hmac_sha256(completion_publication_key_, authenticated, mac);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    if (!okay) { marker.clear(); crypto_.secure_zero(mac.data(), mac.size()); return false; }
    std::copy(mac.begin(), mac.end(), marker.begin() + body_bytes);
    crypto_.secure_zero(mac.data(), mac.size());
    return true;
}

bool DurableEventOutbox::decode_completion_publication(const security::Bytes& marker,
        std::uint64_t& ordinal, std::uint8_t frame_digest[32]) {
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    bool marker_authenticated = false;
    std::uint64_t authenticated_generation = 0;
    std::uint64_t authenticated_ordinal = 0;
#define GS_COMPLETION_REJECT(reason) do { \
    ESP_LOGE("gs_outbox", "GS117_DEV_COMPLETION_PUBLICATION_REJECT reason=" reason \
        " bytes=%u snapshot_expected=%u body_manifest=%u authenticated=%u" \
        " lifecycle_generation=%llu completion_generation=%llu marker_generation=%llu marker_ordinal=%llu", \
        static_cast<unsigned>(marker.size()), \
        static_cast<unsigned>(body_manifest_ || !completion_snapshot_.empty()), \
        static_cast<unsigned>(body_manifest_), static_cast<unsigned>(marker_authenticated), \
        static_cast<unsigned long long>(lifecycle_generation_), \
        static_cast<unsigned long long>(completion_generation_), \
        static_cast<unsigned long long>(authenticated_generation), \
        static_cast<unsigned long long>(authenticated_ordinal)); \
    return false; \
} while (false)
#elif !defined(ESP_PLATFORM)
    host_completion_publication_rejection_ = nullptr;
#define GS_COMPLETION_REJECT(reason) do { host_completion_publication_rejection_ = reason; return false; } while (false)
#else
#define GS_COMPLETION_REJECT(reason) return false
#endif
    if (!key_valid_) GS_COMPLETION_REJECT("KEY_UNAVAILABLE");
    if (frame_digest == nullptr) GS_COMPLETION_REJECT("OUTPUT_INVALID");
    if (marker.size() != kPublicationBytes && marker.size() != kPublicationBytes + 8)
        GS_COMPLETION_REJECT("SIZE_INVALID");
    const bool snapshot = marker.size() == kPublicationBytes + 8 && marker[4] == 2;
    const auto body_bytes = kPublicationBodyBytes + (snapshot ? 8 : 0);
    if (!std::equal(std::begin(kCompletionPublicationMagic),
                    std::end(kCompletionPublicationMagic), marker.begin()))
        GS_COMPLETION_REJECT("MAGIC_INVALID");
    if ((!snapshot && (marker.size() != kPublicationBytes || marker[4] != kFormatVersion)))
        GS_COMPLETION_REJECT("VERSION_INVALID");
    if (marker[5] != 0 || marker[6] != 0 || marker[7] != 0)
        GS_COMPLETION_REJECT("RESERVED_INVALID");
    if (snapshot != (body_manifest_ || !completion_snapshot_.empty()))
        GS_COMPLETION_REJECT("SNAPSHOT_FORMAT_MISMATCH");
    security::Bytes authenticated(marker.begin(), marker.begin() + body_bytes);
    security::Key32 expected{};
    const bool okay = crypto_.hmac_sha256(completion_publication_key_, authenticated, expected);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    const bool valid = okay && crypto_.constant_time_equal(expected.data(),
        marker.data() + body_bytes, expected.size());
    crypto_.secure_zero(expected.data(), expected.size());
    if (!okay) GS_COMPLETION_REJECT("HMAC_COMPUTE_FAILED");
    if (!valid) GS_COMPLETION_REJECT("HMAC_MISMATCH");
    ordinal = get_u64(marker.data() + 8);
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    marker_authenticated = true;
    authenticated_ordinal = ordinal;
    authenticated_generation = snapshot ? get_u64(marker.data() + 48) : 0;
#endif
    if (snapshot) {
        const auto generation = get_u64(marker.data() + 48);
        // The empty head is published in the pending generation; the finalized
        // root advances once. Later receipt heads bind the finalized generation.
        if (body_manifest_ && generation != completion_generation_)
            GS_COMPLETION_REJECT("BODY_COMPLETION_GENERATION_MISMATCH");
        if (independent_completion_generation_ && generation != completion_generation_)
            GS_COMPLETION_REJECT("COMPLETION_GENERATION_MISMATCH");
        if (generation == 0 || (!body_manifest_ && !independent_completion_generation_ && generation != lifecycle_generation_ &&
            !(ordinal == 0 && generation < lifecycle_generation_ &&
              lifecycle_generation_ - generation == 1)))
            GS_COMPLETION_REJECT("LIFECYCLE_GENERATION_MISMATCH");
    }
    if (ordinal == 0 && std::any_of(marker.begin() + 16, marker.begin() + 48,
                                   [](std::uint8_t b) { return b != 0; }))
        GS_COMPLETION_REJECT("ZERO_ORDINAL_DIGEST_INVALID");
    std::copy_n(marker.data() + 16, 32, frame_digest);
#undef GS_COMPLETION_REJECT
    return true;
}

bool DurableEventOutbox::encode_lifecycle_root(
        std::uint64_t generation, std::uint64_t retired_through,
        std::uint64_t checkpoint_boundary, std::uint64_t report_generation,
        const security::Key32& report_digest, std::uint64_t publication_ordinal,
        const std::uint8_t publication_digest[32], bool reset_pending,
        security::Bytes& marker) {
    const bool snapshot = !reset_pending && (body_manifest_ || !completion_snapshot_.empty());
    const bool replay_fence = replay_fence_epoch_ != 0;
    const bool independent = snapshot && !body_manifest_ && independent_completion_generation_;
    if (independent && (!replay_fence || completion_generation_ == 0 ||
                        completion_generation_ > generation)) return false;
    if (!key_valid_ || generation == 0 || (!snapshot && retired_through == 0 && !replay_fence) ||
        checkpoint_boundary < retired_through || report_generation == 0 ||
        publication_ordinal < retired_through || publication_digest == nullptr ||
        std::all_of(report_digest.begin(), report_digest.end(),
                    [](std::uint8_t b) { return b == 0; })) return false;
    const auto semantic_bytes = semantic_body_manifest_ ? 32U : 0U;
    const auto header_bytes = body_manifest_ ? kBodyHeaderBytes + limits_.segment_count * 4U + semantic_bytes : independent
        ? kIndependentCompletionHeaderBytes : replay_fence
        ? (snapshot ? kReplayFenceSnapshotHeaderBytes : kReplayFenceBodyBytes)
        : (snapshot ? kSnapshotHeaderBytes : kLifecycleBodyBytes);
    const auto body_bytes = snapshot ? header_bytes + completion_snapshot_.size() : header_bytes;
    if (body_bytes + 32 > kLifecycleMaximumBytes) return false;
    marker.assign(body_bytes + 32, 0);
    std::copy_n(kLifecycleMagic, 4, marker.begin());
    marker[4] = body_manifest_ ? (semantic_body_manifest_ ? 6 : 4) : independent ? 5 : replay_fence ? 3 : (snapshot ? 2 : kFormatVersion);
    marker[5] = reset_pending ? 1 : 0;
    marker[6] = snapshot && completion_reset_pending_ ? 1 : 0;
    put_u64(marker.data() + 8, generation);
    put_u64(marker.data() + 16, retired_through);
    put_u64(marker.data() + 24, checkpoint_boundary);
    put_u64(marker.data() + 32, report_generation);
    std::copy(report_digest.begin(), report_digest.end(), marker.begin() + 40);
    put_u64(marker.data() + 72, publication_ordinal);
    std::copy_n(publication_digest, 32, marker.begin() + 80);
    if (replay_fence || body_manifest_) {
        put_u32(marker.data() + 112, replay_fence_epoch_);
        marker[116] = replay_fence_bank_;
    }
    if (snapshot) {
        const auto snapshot_offset = body_manifest_ ? kBodyHeaderBytes + limits_.segment_count * 4U + semantic_bytes : independent
            ? kIndependentCompletionHeaderBytes : replay_fence ? kReplayFenceSnapshotHeaderBytes
                                                   : kSnapshotHeaderBytes;
        const auto binding_offset = (replay_fence || body_manifest_) ? 128U : 120U;
        const auto boundary_offset = (replay_fence || body_manifest_) ? 120U : 112U;
        put_u64(marker.data() + boundary_offset, completion_snapshot_boundary_);
        std::copy(completion_snapshot_binding_.begin(), completion_snapshot_binding_.end(),
                  marker.begin() + binding_offset);
        std::copy(completion_snapshot_.begin(), completion_snapshot_.end(),
                  marker.begin() + snapshot_offset);
        if (independent) put_u64(marker.data() + 160, completion_generation_);
    }
    if (body_manifest_) {
        marker[160] = body_bank_;
        put_u32(marker.data() + 164, limits_.segment_count);
        put_u64(marker.data() + 168, body_boundary_);
        put_u64(marker.data() + 176, body_records_);
        std::copy(body_binding_.begin(), body_binding_.end(), marker.begin() + 184);
        put_u64(marker.data() + 216, snapshot_records_);
        put_u32(marker.data() + 224, limits_.segment_bytes);
        put_u64(marker.data() + 228, completion_generation_);
        for (std::size_t i = 0; i < limits_.segment_count; ++i)
            put_u32(marker.data() + kBodyHeaderBytes + i * 4, body_sizes_[i]);
        if (semantic_body_manifest_)
            std::copy(semantic_checkpoint_digest_.begin(),semantic_checkpoint_digest_.end(),
                      marker.begin()+kBodyHeaderBytes+limits_.segment_count*4U);
    }
    security::Bytes authenticated(marker.begin(), marker.begin() + body_bytes);
    security::Key32 mac{};
    const bool okay = crypto_.hmac_sha256(lifecycle_key_, authenticated, mac);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    if (!okay) {
        crypto_.secure_zero(mac.data(), mac.size());
        marker.clear();
        return false;
    }
    std::copy(mac.begin(), mac.end(), marker.begin() + body_bytes);
    crypto_.secure_zero(mac.data(), mac.size());
    return true;
}

bool DurableEventOutbox::decode_lifecycle_root(
        const security::Bytes& marker, std::uint64_t& generation,
        std::uint64_t& retired_through, std::uint64_t& checkpoint_boundary,
        std::uint64_t& report_generation, security::Key32& report_digest,
        std::uint64_t& publication_ordinal, std::uint8_t publication_digest[32],
        bool& reset_pending) {
    if (marker.size() < kLifecycleBytes || marker.size() > kLifecycleMaximumBytes)
        return false;
    const bool semantic_body = marker[4] == 6;
    if (semantic_body && !limits_.semantic_retirement_enabled) return false;
    const bool body = marker[4] == 4 || semantic_body;
    const bool independent = marker[4] == 5;
    if (independent && marker.size() < kIndependentCompletionHeaderBytes + 33) return false;
    const auto body_header = kBodyHeaderBytes + limits_.segment_count * 4U + (semantic_body ? 32U : 0U);
    if (body && (limits_.segment_count > kMaximumBodySegments ||
                 marker.size() < body_header + 32)) return false;
    const bool replay_fence = body || independent || (marker.size() >= kReplayFenceBodyBytes + 32 && marker[4] == 3);
    const bool snapshot = body || independent || (marker.size() >= kSnapshotHeaderBytes + 33 && marker[4] == 2) ||
        (replay_fence && marker.size() >= kReplayFenceSnapshotHeaderBytes + 33);
    const auto body_bytes = marker.size() - 32;
    if (!key_valid_ || publication_digest == nullptr ||
        (!snapshot && !replay_fence && marker.size() != kLifecycleBytes) ||
        (replay_fence && !snapshot && marker.size() != kReplayFenceBodyBytes + 32) ||
        !std::equal(std::begin(kLifecycleMagic), std::end(kLifecycleMagic), marker.begin()) ||
        (!snapshot && !replay_fence && marker[4] != kFormatVersion) || marker[5] > 1 ||
        marker[6] > (snapshot ? 1 : 0) || marker[7] != 0 ||
        (snapshot && marker[5] != 0)) return false;
    security::Bytes authenticated(marker.begin(), marker.begin() + body_bytes);
    security::Key32 expected{};
    const bool okay = crypto_.hmac_sha256(lifecycle_key_, authenticated, expected);
    crypto_.secure_zero(authenticated.data(), authenticated.size());
    const bool valid = okay && crypto_.constant_time_equal(expected.data(),
        marker.data() + body_bytes, expected.size());
    crypto_.secure_zero(expected.data(), expected.size());
    if (!valid) return false;
    generation = get_u64(marker.data() + 8);
    retired_through = get_u64(marker.data() + 16);
    checkpoint_boundary = get_u64(marker.data() + 24);
    report_generation = get_u64(marker.data() + 32);
    std::copy_n(marker.begin() + 40, report_digest.size(), report_digest.begin());
    publication_ordinal = get_u64(marker.data() + 72);
    std::copy_n(marker.begin() + 80, 32, publication_digest);
    reset_pending = marker[5] == 1;
    replay_fence_epoch_ = replay_fence ? get_u32(marker.data() + 112) : 0;
    replay_fence_bank_ = replay_fence ? marker[116] : 0xff;
    if (replay_fence && ((!body && replay_fence_epoch_ == 0) ||
        (replay_fence_epoch_ != 0 && replay_fence_bank_ >= 3) ||
        marker[117] != 0 || marker[118] != 0 || marker[119] != 0)) return false;
    body_manifest_ = body;
    semantic_body_manifest_ = semantic_body;
    semantic_checkpoint_digest_.fill(0);
    if (semantic_body) {
        std::copy_n(marker.begin()+body_header-32U,32,semantic_checkpoint_digest_.begin());
        if (std::all_of(semantic_checkpoint_digest_.begin(),semantic_checkpoint_digest_.end(),
                        [](std::uint8_t b){return b==0;})) return false;
    }
    independent_completion_generation_ = independent;
    if (independent) {
        completion_generation_ = get_u64(marker.data() + 160);
        if (completion_generation_ == 0 || completion_generation_ > generation ||
            (marker[6] == 1 && completion_generation_ != generation)) return false;
    }
    if (body) {
        body_bank_ = marker[160];
        body_boundary_ = get_u64(marker.data() + 168);
        body_records_ = get_u64(marker.data() + 176);
        std::copy_n(marker.begin() + 184, 32, body_binding_.begin());
        snapshot_records_ = get_u64(marker.data() + 216);
        completion_generation_ = get_u64(marker.data() + 228);
        if (body_bank_ > 1 || get_u32(marker.data() + 164) != limits_.segment_count ||
            get_u32(marker.data() + 224) != limits_.segment_bytes ||
            body_boundary_ == 0 || body_boundary_ > checkpoint_boundary ||
            body_boundary_ > publication_ordinal || marker[161] || marker[162] || marker[163] ||
            get_u32(marker.data() + 236) != 0 || completion_generation_ == 0 ||
            completion_generation_ > generation) return false;
        bool gap = false;
        for (std::size_t i = 0; i < limits_.segment_count; ++i) {
            body_sizes_[i] = get_u32(marker.data() + kBodyHeaderBytes + i * 4);
            if (body_sizes_[i] > limits_.segment_bytes || (gap && body_sizes_[i] != 0)) return false;
            gap = gap || body_sizes_[i] == 0;
        }
    }
    completion_snapshot_.clear();
    completion_snapshot_boundary_ = 0;
    completion_reset_pending_ = false;
    if (snapshot) {
        const auto snapshot_offset = body ? body_header : independent ? kIndependentCompletionHeaderBytes : replay_fence
            ? kReplayFenceSnapshotHeaderBytes : kSnapshotHeaderBytes;
        const auto binding_offset = replay_fence ? 128U : 120U;
        const auto boundary_offset = replay_fence ? 120U : 112U;
        completion_snapshot_boundary_ = get_u64(marker.data() + boundary_offset);
        if ((!body && completion_snapshot_boundary_ <= retired_through) ||
            completion_snapshot_boundary_ != publication_ordinal ||
            checkpoint_boundary < completion_snapshot_boundary_) return false;
        const auto bits = body ? snapshot_records_ : completion_snapshot_boundary_ - retired_through;
        const auto bytes = bits / 8 + (bits % 8 != 0);
        if (snapshot_offset > body_bytes || bytes != body_bytes - snapshot_offset) return false;
        completion_snapshot_.assign(marker.begin() + snapshot_offset, marker.begin() + body_bytes);
        if (bits % 8 != 0 && (completion_snapshot_.back() >> (bits % 8)) != 0) return false;
        std::copy_n(marker.begin() + binding_offset, 32, completion_snapshot_binding_.begin());
        completion_reset_pending_ = marker[6] == 1;
    }

    return generation != 0 && (snapshot || retired_through != 0 || replay_fence) &&
        checkpoint_boundary >= retired_through && report_generation != 0 &&
        publication_ordinal >= retired_through &&
        std::any_of(report_digest.begin(), report_digest.end(),
                    [](std::uint8_t b) { return b != 0; });
}

bool DurableEventOutbox::reset_completion_stream() {
    if (!storage_.truncate_completion(0)) return false;
    bool exists=false;
    std::uint32_t bytes=0;
    // A semantic-only stream may never have received a raw backend receipt.
    // The target treats truncation of an absent file to zero as successful.
    // Verify that no receipt bytes remain and sync an existing extent.
    return storage_.completion_size(exists,bytes) && bytes==0 &&
           (!exists || storage_.sync_completion());
}

bool DurableEventOutbox::complete_pending_reclaim() {
    if (!lifecycle_reset_pending_) return true;
    if (lifecycle_generation_ == 0 || retired_through_ == 0 ||
        lifecycle_publication_ordinal_ != retired_through_ ||
        published_ordinal_ != retired_through_) return false;
    std::uint8_t empty_digest[32]{};
    security::Bytes empty_completion_head;
    if (!encode_completion_publication(0, empty_digest, empty_completion_head) ||
        !storage_.publish_completion_publication(empty_completion_head) ||
        !reset_completion_stream()) return false;
    completion_publication_bytes_=empty_completion_head.size();
    for (std::uint16_t segment = 0; segment < limits_.segment_count; ++segment)
        if (!storage_.remove_segment(segment)) return false;
    security::Bytes root;
    if (lifecycle_generation_ == std::numeric_limits<std::uint64_t>::max() ||
        !encode_lifecycle_root(lifecycle_generation_ + 1, retired_through_,
            lifecycle_checkpoint_boundary_, lifecycle_report_generation_,
            lifecycle_report_digest_, lifecycle_publication_ordinal_,
            lifecycle_publication_digest_, false, root) ||
        !storage_.publish_lifecycle_root(root)) return false;
    security::Bytes verified;
    bool found = false;
    if (!storage_.read_lifecycle_root(verified, found) || !found || verified != root)
        return false;
    ++lifecycle_generation_;
    lifecycle_reset_pending_ = false;
    return true;
}

bool DurableEventOutbox::publish_completion_through(std::uint64_t ordinal,
        const std::uint8_t frame_digest[32]) {
    security::Bytes marker;
    if (!encode_completion_publication(ordinal, frame_digest, marker) ||
        !storage_.publish_completion_publication(marker)) return false;
    security::Bytes observed;
    bool found = false;
    std::uint64_t observed_ordinal = 0;
    std::uint8_t observed_digest[32]{};
    const bool read = storage_.read_completion_publication(observed, found);
    const bool valid = read && found && observed == marker &&
        decode_completion_publication(observed, observed_ordinal, observed_digest) &&
        observed_ordinal == ordinal && crypto_.constant_time_equal(
            observed_digest, frame_digest, sizeof(observed_digest));
    crypto_.secure_zero(observed_digest, sizeof(observed_digest));
    if (!valid) return false;
    published_completion_ordinal_ = ordinal;
    completion_publication_bytes_=marker.size();
    crypto_.secure_zero(staged_completion_digest_, sizeof(staged_completion_digest_));
    staged_completion_event_ordinal_ = 0;
    staged_completion_bytes_ = 0;
    return true;
}

bool DurableEventOutbox::publish_through(
    std::uint64_t ordinal, const std::uint8_t frame_digest[32]) {
    security::Bytes marker;
    if (!encode_publication(ordinal, frame_digest, marker) ||
        !storage_.publish_publication(marker))
        return false;
    security::Bytes observed;
    bool found = false;
    if (!storage_.read_publication(observed, found) || !found || observed != marker)
        return false;
    std::uint64_t observed_ordinal = 0;
    std::uint8_t observed_digest[32]{};
    const bool valid = decode_publication(observed, observed_ordinal, observed_digest) &&
        observed_ordinal == ordinal &&
        crypto_.constant_time_equal(observed_digest, frame_digest, sizeof(observed_digest));
    crypto_.secure_zero(observed_digest, sizeof(observed_digest));
    if (!valid) return false;
    published_ordinal_ = ordinal;
    crypto_.secure_zero(staged_frame_digest_, sizeof(staged_frame_digest_));
    return true;
}

bool DurableEventOutbox::decode_record(std::uint16_t segment, std::uint32_t offset,
                                       std::uint32_t frame_bytes,
                                       std::uint64_t expected_ordinal,
                                       IndexEntry* index_entry, std::string& key,
                                       security::Bytes& payload,
                                       std::uint8_t frame_digest[32],
                                       security::Bytes* verified_frame, RecoveryReadWindow* window) {
    if (frame_bytes < kMinimumFrameBytes) return false;
    security::Bytes frame(frame_bytes);
    std::size_t actual = 0;
    const bool read_ok = window ? window->read(offset, frame.data(), frame.size()) :
        storage_.read(segment, offset, frame.data(), frame.size(), actual) && actual == frame.size();
    if (!read_ok) return false;
    if (std::memcmp(frame.data(), kMagic, sizeof(kMagic)) != 0 ||
        frame[4] != kFormatVersion || frame[5] != kEventRecord ||
        frame[6] != 0 || frame[7] != 0 ||
        get_u64(frame.data() + 8) != expected_ordinal ||
        static_cast<std::uint64_t>(get_u32(frame.data() + 16)) +
            kFrameOverheadBytes != frame_bytes)
        return false;
    const auto expected_crc = get_u32(frame.data() + frame.size() - kCrcBytes);
    if (crc32(frame.data(), frame.size() - kCrcBytes) != expected_crc) return false;

    const auto plain_bytes = get_u32(frame.data() + 16);
    security::Nonce12 nonce{};
    std::copy_n(frame.data() + kPrefixBytes, nonce.size(), nonce.data());
    security::GcmTag tag{};
    std::copy_n(frame.data() + kPrefixBytes + nonce.size() + plain_bytes,
                tag.size(), tag.data());
    const security::Bytes aad(frame.begin(), frame.begin() + kPrefixBytes);
    const security::Bytes cipher(frame.begin() + kPrefixBytes + nonce.size(),
                                 frame.begin() + kPrefixBytes + nonce.size() + plain_bytes);
    security::Bytes plain;
    if (!crypto_.open_aes256_gcm(event_key_, nonce, aad, cipher, tag, plain) ||
        plain.size() < 2) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    const auto key_bytes = get_u16(plain.data());
    if (key_bytes == 0 || key_bytes > limits_.maximum_key_bytes ||
        key_bytes > plain.size() - 2) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    key.assign(reinterpret_cast<const char*>(plain.data() + 2), key_bytes);
    payload.assign(plain.begin() + 2 + key_bytes, plain.end());
    crypto_.secure_zero(plain.data(), plain.size());
    if (payload.size() > limits_.maximum_payload_bytes) {
        crypto_.secure_zero(payload.data(), payload.size());
        return false;
    }
    security::Key32 record_digest{};
    if (!crypto_.hmac_sha256(publication_key_, frame, record_digest)) return false;
    if (frame_digest != nullptr)
        std::copy(record_digest.begin(), record_digest.end(), frame_digest);
    if (index_entry != nullptr) {
        *index_entry = {};
        if (!digest_identity(key, index_entry->identity_digest)) {
            crypto_.secure_zero(record_digest.data(), record_digest.size());
            return false;
        }
        index_entry->ordinal = expected_ordinal;
        index_entry->offset = offset;
        index_entry->frame_bytes = frame_bytes;
        index_entry->receipt_bytes = static_cast<std::uint32_t>(kFrameOverheadBytes + 10U + key.size());
        index_entry->segment = segment;
    }
    crypto_.secure_zero(record_digest.data(), record_digest.size());
    if (verified_frame != nullptr) *verified_frame = std::move(frame);
    return true;
}

OutboxRecovery DurableEventOutbox::fail(OutboxRecovery result) {
    faulted_ = true;
    initialized_ = true;
    return result;
}

OutboxRecovery DurableEventOutbox::recover(InitialCandidateValidator validate_initial,
        void* initial_context) {
    return recover_impl(validate_initial, initial_context, nullptr, nullptr);
}

bool DurableEventOutbox::prepare_historical_overlap(const HistoricalOverlapProof& proof,
        HistoricalOverlapCandidate& candidate) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    candidate = {};
    // Do not invalidate a healthy runtime or recurse through a proof callback.
    if (compacting_ || (initialized_ && !faulted_) || !proof.authority_current ||
        !proof.verify_obligation || proof.storage_epoch == 0 ||
        !valid_report_reference(proof.report)) return false;
    (void)recover_impl(nullptr, nullptr, &proof, &candidate);
    return candidate.prepared;
}

// The archive is evidence, not a new selector or an authorization source.
// Use the existing selected snapshot transaction only after its exact source
// has been copied, synced and re-read. An interrupted archive append is
// resumed only if every already written byte agrees with the same source.
bool DurableEventOutbox::repair_historical_overlap(const HistoricalOverlapProof& proof,
        RuntimeStateFiles& archive) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    HistoricalOverlapCandidate candidate;
    if (!prepare_historical_overlap(proof, candidate) ||
        candidate.checkpoint_boundary != candidate.event_head ||
        candidate.lifecycle_generation > std::numeric_limits<std::uint64_t>::max()-2)
        return false;
    security::Bytes publication, root, head;
    bool found=false; std::uint32_t receipt_bytes=0;
    if (!storage_.read_publication(publication,found) || !found ||
        !storage_.read_lifecycle_root(root,found) || !found ||
        !storage_.read_completion_publication(head,found) || !found ||
        !storage_.completion_size(found,receipt_bytes) || !found ||
        receipt_bytes != completion_bytes_ || receipt_bytes == 0) return false;
    char name[40]{};
    const auto named=std::snprintf(name,sizeof(name),"overlap.%016llx",
        static_cast<unsigned long long>(candidate.lifecycle_generation));
    if (named!=24) return false;
    security::Bytes header(96,0);
    header[0]='G'; header[1]='S'; header[2]='H'; header[3]='A'; header[4]=1;
    put_u64(header.data()+8,candidate.lifecycle_generation);
    put_u64(header.data()+16,candidate.event_head);
    put_u64(header.data()+24,candidate.receipt_head);
    put_u64(header.data()+32,candidate.checkpoint_boundary);
    put_u32(header.data()+40,static_cast<std::uint32_t>(publication.size()));
    put_u32(header.data()+44,static_cast<std::uint32_t>(root.size()));
    put_u32(header.data()+48,static_cast<std::uint32_t>(head.size()));
    put_u32(header.data()+52,static_cast<std::uint32_t>(candidate.completed_bitmap.size()));
    put_u32(header.data()+56,receipt_bytes);
    std::copy(candidate.source_binding.begin(),candidate.source_binding.end(),header.begin()+64);
    for (const auto* part : {&publication,&root,&head,&candidate.completed_bitmap})
        header.insert(header.end(),part->begin(),part->end());
    security::Key32 mac{};
    if (!crypto_.hmac_sha256(lifecycle_key_,header,mac)) return false;
    header.insert(header.end(),mac.begin(),mac.end());
    crypto_.secure_zero(mac.data(),mac.size());
    const auto expected_wide=static_cast<std::uint64_t>(header.size())+receipt_bytes;
    if (expected_wide>UINT32_MAX) return false;
    const auto expected=static_cast<std::uint32_t>(expected_wide);
    std::uint32_t existing=0; std::uint64_t total=0,used=0;
    // Conservative extra workspace for snapshot/head COW and filesystem metadata.
    constexpr std::uint64_t reserve=32U*1024U;
    if (!archive.state_size(name,found,existing) || (!found && existing!=0) ||
        existing>expected || !archive.state_capacity(total,used) || used>total ||
        static_cast<std::uint64_t>(expected-existing)+reserve>total-used) return false;
    const auto copy_pass=[&](bool append_missing) {
        std::uint32_t offset=0;
        const auto chunk=[&](const std::uint8_t* data,std::size_t n) {
            const auto saved=std::min<std::size_t>(n,existing>offset?existing-offset:0);
            security::Bytes check(saved);
            if (saved && (!archive.state_read(name,offset,check.data(),saved) ||
                !std::equal(check.begin(),check.end(),data))) return false;
            if (saved<n && (!append_missing ||
                !archive.state_append_sync(name,security::Bytes(data+saved,data+n)))) return false;
            offset+=static_cast<std::uint32_t>(n);
            return true;
        };
        constexpr std::size_t block=1024;
        for (std::size_t i=0;i<header.size();) {
            const auto n=std::min(block,header.size()-i);
            if (!chunk(header.data()+i,n)) return false;
            i+=n;
        }
        security::Bytes bytes(block);
        for (std::uint32_t pos=0;pos<receipt_bytes;) {
            const auto n=std::min<std::size_t>(block,receipt_bytes-pos);
            std::size_t actual=0;
            if (!storage_.read_completion(pos,bytes.data(),n,actual) || actual!=n ||
                !chunk(bytes.data(),n)) return false;
            pos+=static_cast<std::uint32_t>(n);
        }
        return offset==expected;
    };
    if (!copy_pass(true) || !archive.state_sync(name) ||
        !archive.state_size(name,found,existing) || !found || existing!=expected ||
        !copy_pass(false)) return false;
    HistoricalOverlapCandidate verified;
    if (!prepare_historical_overlap(proof,verified) ||
        verified.source_binding!=candidate.source_binding ||
        verified.completed_binding!=candidate.completed_binding ||
        verified.completed_bitmap!=candidate.completed_bitmap ||
        !copy_pass(false) || !proof.authority_current(proof.context)) return false;
    // The complete source has remained selected under exclusive startup ownership.
    security::Bytes observed;
    std::uint64_t ordinal=0; std::uint8_t digest[32]{};
    if (!storage_.read_publication(observed,found) || !found || observed!=publication ||
        !decode_publication(observed,ordinal,digest) || ordinal!=verified.event_head ||
        !storage_.read_lifecycle_root(observed,found) || !found || observed!=root ||
        !storage_.read_completion_publication(observed,found) || !found || observed!=head)
        return false;
    completion_snapshot_=verified.completed_bitmap;
    completion_snapshot_binding_=verified.completed_binding;
    completion_snapshot_boundary_=verified.event_head;
    completion_reset_pending_=true;
    if (independent_completion_generation_) completion_generation_ = lifecycle_generation_ + 1U;
    security::Bytes next;
    if (!encode_lifecycle_root(lifecycle_generation_+1U,retired_through_,
            verified.checkpoint_boundary,lifecycle_report_generation_,lifecycle_report_digest_,
            ordinal,digest,false,next) || !proof.authority_current(proof.context) ||
        !storage_.publish_lifecycle_root(next) ||
        !storage_.read_lifecycle_root(observed,found) || !found || observed!=next) return false;
    // A committed pending snapshot is already understood by the existing
    // reader, which finishes the reset and revalidates it before readiness.
    // Never retry a possibly committed write in this call on error.
    if (recover()!=OutboxRecovery::Ready || !healthy() ||
        published_ordinal_!=verified.event_head || completed_count_!=verified.completed ||
        completion_snapshot_!=verified.completed_bitmap || published_completion_ordinal_!=0) {
        fail(OutboxRecovery::IntegrityFailure);
        return false;
    }
    return true;
}

OutboxRecovery DurableEventOutbox::recover_impl(InitialCandidateValidator validate_initial,
        void* initial_context, const HistoricalOverlapProof* proof,
        HistoricalOverlapCandidate* candidate) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
#ifndef ESP_PLATFORM
    host_overlap_projection_ = {};
    host_completion_publication_rejection_ = nullptr;
    HostOverlapProjection projection_candidate;
#endif
    security::Key32 source_binding{}, scanned_body_binding{};
    const auto bind_source = [&](std::uint8_t tag, const std::uint8_t* data,
                                 std::size_t bytes) {
        // Domain-separate this transient commitment from all persisted formats.
        constexpr char domain[] = "GS117/OverlapCandidate/v1";
        security::Bytes input(domain, domain + sizeof(domain) - 1);
        input.insert(input.end(), source_binding.begin(), source_binding.end());
        input.push_back(tag);
        if (bytes != 0) input.insert(input.end(), data, data + bytes);
        security::Key32 next{};
        const bool ok = crypto_.hmac_sha256(lifecycle_key_, input, next);
        crypto_.secure_zero(input.data(), input.size());
        if (ok) source_binding = next;
        crypto_.secure_zero(next.data(), next.size());
        return ok;
    };
    const auto integrity_failure = [this](unsigned source_line) {
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        // The matching source/artifact maps the line to the exact rejected condition.
        ESP_LOGE("gs_outbox", "GS117_DEV_OUTBOX_REJECT line=%u published=%llu retired=%llu "
                 "body_boundary=%llu checkpoint_boundary=%llu indexed=%u completion_published=%llu",
                 source_line, static_cast<unsigned long long>(published_ordinal_),
                 static_cast<unsigned long long>(retired_through_),
                 static_cast<unsigned long long>(body_boundary_),
                 static_cast<unsigned long long>(lifecycle_checkpoint_boundary_),
                 static_cast<unsigned>(index_size_),
                 static_cast<unsigned long long>(published_completion_ordinal_));
#else
        (void)source_line;
#endif
        return fail(OutboxRecovery::IntegrityFailure);
    };
    if (compacting_) return OutboxRecovery::StorageFailure;
    body_manifest_ = false;
    semantic_body_manifest_ = false;
    semantic_checkpoint_digest_.fill(0);
    independent_completion_generation_ = false;
    body_bank_ = 0;
    body_boundary_ = body_records_ = snapshot_records_ = completion_generation_ = 0;
    body_binding_.fill(0);
    body_sizes_.fill(0);
    replay_fence_epoch_ = 0;
    replay_fence_bank_ = 0xff;
    initialized_ = false;
    faulted_ = false;
    has_records_ = false;
    committed_frame_bytes_ = 0;
    capacity_budget_used_bytes_ = 0;
    completion_bytes_ = 0;
    next_completion_ordinal_ = 1;
    published_completion_ordinal_ = 0;
    staged_completion_event_ordinal_ = 0;
    staged_completion_offset_ = 0;
    staged_completion_bytes_ = 0;
    completed_count_ = 0;
    crypto_.secure_zero(staged_completion_digest_, sizeof(staged_completion_digest_));
    completion_snapshot_.clear();
    completion_snapshot_boundary_ = 0;
    completion_snapshot_binding_.fill(0);
    completion_reset_pending_ = false;
    next_ordinal_ = 1;
    published_ordinal_ = 0;
    retired_through_ = 0;
    lifecycle_generation_ = 0;
    lifecycle_checkpoint_boundary_ = 0;
    lifecycle_report_generation_ = 0;
    lifecycle_publication_ordinal_ = 0;
    lifecycle_reset_pending_ = false;
    crypto_.secure_zero(lifecycle_report_digest_.data(), lifecycle_report_digest_.size());
    crypto_.secure_zero(lifecycle_publication_digest_, sizeof(lifecycle_publication_digest_));
    crypto_.secure_zero(staged_frame_digest_, sizeof(staged_frame_digest_));
    append_segment_ = 0;
    append_offset_ = 0;
    clear_index();
    if (!key_valid_ || limits_.segment_count == 0 || limits_.segment_bytes == 0 ||
        limits_.maximum_key_bytes == 0 ||
        limits_.segment_count > std::numeric_limits<std::uint64_t>::max() /
                                    limits_.segment_bytes)
        return fail(OutboxRecovery::UnsupportedConfiguration);
    log_capacity_bytes_ = static_cast<std::uint64_t>(limits_.segment_count) *
                          limits_.segment_bytes;
    const auto partition_bytes = storage_.partition_capacity_bytes();
    if (log_capacity_bytes_ > partition_bytes ||
        limits_.filesystem_workspace_bytes > partition_bytes - log_capacity_bytes_ ||
        limits_.protected_capacity_bytes > log_capacity_bytes_ ||
        (limits_.completion_escrow_enabled &&
         limits_.protected_completion_bytes > limits_.filesystem_workspace_bytes))
        return fail(OutboxRecovery::UnsupportedConfiguration);

    security::Bytes publication;
    bool publication_found = false;
    if (!storage_.read_publication(publication, publication_found))
        return fail(OutboxRecovery::StorageFailure);
    std::uint64_t publication_ordinal = 0;
    std::uint8_t publication_digest[32]{};
    if (publication_found && !decode_publication(publication, publication_ordinal,
                                                  publication_digest))
        return integrity_failure(__LINE__);

    security::Bytes lifecycle_root;
    bool lifecycle_found = false;
    if (!storage_.read_lifecycle_root(lifecycle_root, lifecycle_found))
        return fail(OutboxRecovery::StorageFailure);
    if (lifecycle_found && !decode_lifecycle_root(lifecycle_root,
            lifecycle_generation_, retired_through_, lifecycle_checkpoint_boundary_,
            lifecycle_report_generation_, lifecycle_report_digest_,
            lifecycle_publication_ordinal_, lifecycle_publication_digest_,
            lifecycle_reset_pending_))
        return integrity_failure(__LINE__);
    if (retired_through_ > publication_ordinal ||
        (lifecycle_found && ((replay_fence_epoch_ == 0 && lifecycle_publication_ordinal_ !=
             ((body_manifest_ || !completion_snapshot_.empty()) ? completion_snapshot_boundary_ : retired_through_)) ||
         lifecycle_publication_ordinal_ > publication_ordinal ||
         (lifecycle_publication_ordinal_ == publication_ordinal &&
          !crypto_.constant_time_equal(lifecycle_publication_digest_, publication_digest,
                                       sizeof(publication_digest))))) ||
        (!lifecycle_found && retired_through_ != 0))
        return integrity_failure(__LINE__);
    published_ordinal_ = publication_ordinal;
    if (proof) {
        // First supported repair scope: retained, dense event bodies with an
        // exact selected replay fence. Never finish an existing reset while
        // preparing a read-only candidate; the normal reader owns that path.
        if (!candidate || !publication_found || !lifecycle_found || body_manifest_ ||
            retired_through_ != 0 || lifecycle_reset_pending_ || completion_reset_pending_ ||
            replay_fence_epoch_ != proof->storage_epoch || replay_fence_bank_ != proof->report.bank ||
            lifecycle_report_generation_ != proof->report.generation ||
            lifecycle_report_digest_ != proof->report.digest ||
            proof->checkpoint_boundary < published_ordinal_ ||
            proof->checkpoint_boundary < lifecycle_checkpoint_boundary_ ||
            !bind_source(1, publication.data(), publication.size()) ||
            !bind_source(2, lifecycle_root.data(), lifecycle_root.size()))
            return integrity_failure(__LINE__);
    }
    if (lifecycle_reset_pending_ && !complete_pending_reclaim())
        return fail(OutboxRecovery::StorageFailure);

    // The selected completion head depends on the authenticated lifecycle
    // root, not on the event scan. Reject an invalid head before spending
    // potentially minutes opening and authenticating event frames. A pending
    // completion reset is different: its transaction replaces the head after
    // validating the event snapshot, so defer that read until it finishes.
    security::Bytes completion_publication;
    bool completion_publication_found = false;
    std::uint64_t completion_publication_ordinal = 0;
    std::uint8_t completion_publication_digest[32]{};
    const bool completion_head_read_early = !completion_reset_pending_;
    if (completion_head_read_early) {
        if (!storage_.read_completion_publication(completion_publication,
                                                   completion_publication_found))
            return fail(OutboxRecovery::StorageFailure);
        if ((!completion_snapshot_.empty() && !completion_publication_found) ||
            (completion_publication_found && !decode_completion_publication(
                completion_publication, completion_publication_ordinal,
                completion_publication_digest)))
            return integrity_failure(__LINE__);
    }
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    ESP_LOGI("gs_outbox", "GS117_DEV_NATIVE_STAGE stage=completion_head_preflight early=%u found=%u reset_pending=%u",
        static_cast<unsigned>(completion_head_read_early),
        static_cast<unsigned>(completion_publication_found),
        static_cast<unsigned>(completion_reset_pending_));
#endif

    std::int32_t last_existing = -1;
    bool gap = false;
    std::uint64_t physical_file_bytes = 0;
    // Recovery owns the serialized store throughout this inventory and scan.
    // Keep the validated lengths for the supported body-bank segment count;
    // larger legacy configurations retain their existing stat path.
    std::array<std::uint32_t, kMaximumBodySegments> recovery_sizes{};
    const bool cache_sizes = limits_.segment_count <= recovery_sizes.size();
    for (std::uint16_t segment = 0; segment < limits_.segment_count; ++segment) {
        bool exists = false;
        std::uint32_t bytes = 0;
        if (!storage_.segment_size(physical_segment(segment), exists, bytes))
            return fail(OutboxRecovery::StorageFailure);
        if (body_manifest_ && bytes < body_sizes_[segment])
            return integrity_failure(__LINE__);
        if (!exists) { gap = true; continue; }
        if (gap || bytes > limits_.segment_bytes)
            return integrity_failure(__LINE__);
        last_existing = segment;
        physical_file_bytes += bytes;
        if (cache_sizes) recovery_sizes[segment] = bytes;
    }

    security::Key32 recovered_snapshot_binding{};
    bool snapshot_anchor_seen = body_manifest_ || completion_snapshot_.empty();
    security::Key32 recovered_body_binding{};
    std::uint64_t recovered_body_records = 0;
    std::uint64_t recovered_snapshot_records = 0;
    std::uint64_t expected_ordinal = retired_through_ + 1U;
    bool torn_tail = false;
    bool last_segment_torn_tail = false;
    std::uint64_t last_torn_ordinal = 0;
    bool publication_record_seen = false;
    RecoveryReadWindow read_window(storage_);
    for (std::int32_t segment_i = 0; segment_i <= last_existing; ++segment_i) {
        const auto segment = static_cast<std::uint16_t>(segment_i);
        bool exists = false;
        std::uint32_t bytes = 0;
        if (cache_sizes) {
            bytes = recovery_sizes[segment];
        } else if (!storage_.segment_size(physical_segment(segment), exists, bytes) || !exists) {
            return fail(OutboxRecovery::StorageFailure);
        }
        read_window.select(physical_segment(segment), bytes);
        std::uint32_t offset = 0;
        while (offset < bytes) {
            const auto remaining = bytes - offset;
            if (remaining < kPrefixBytes) {
                torn_tail = true;
                last_segment_torn_tail = segment_i == last_existing;
                last_torn_ordinal = std::max(last_torn_ordinal, expected_ordinal);
                break;
            }
            std::array<std::uint8_t, kPrefixBytes> prefix{};
            if (!read_window.read(offset, prefix.data(), prefix.size()))
                return fail(OutboxRecovery::StorageFailure);
            if (std::memcmp(prefix.data(), kMagic, sizeof(kMagic)) != 0 ||
                prefix[4] != kFormatVersion || prefix[5] != kEventRecord ||
                prefix[6] != 0 || prefix[7] != 0 ||
                get_u64(prefix.data() + 8) == 0)
                return integrity_failure(__LINE__);
            const auto record_ordinal = get_u64(prefix.data() + 8);
            const bool in_manifest = body_manifest_ && offset < body_sizes_[segment];
            if (in_manifest) {
                if (record_ordinal < expected_ordinal || record_ordinal > body_boundary_)
                    return integrity_failure(__LINE__);
                expected_ordinal = record_ordinal;
            } else {
                if (body_manifest_ && expected_ordinal <= body_boundary_)
                    expected_ordinal = body_boundary_ + 1;
                if (record_ordinal != expected_ordinal)
                    return integrity_failure(__LINE__);
            }
            const auto plain_bytes = get_u32(prefix.data() + 16);
            const std::uint64_t frame_size_wide =
                static_cast<std::uint64_t>(plain_bytes) + kFrameOverheadBytes;
            if (plain_bytes < 3 || plain_bytes >
                    static_cast<std::uint32_t>(limits_.maximum_key_bytes) +
                    limits_.maximum_payload_bytes + 2U ||
                frame_size_wide > limits_.segment_bytes)
                return integrity_failure(__LINE__);
            const auto frame_size = static_cast<std::uint32_t>(frame_size_wide);
            if (in_manifest && frame_size > body_sizes_[segment] - offset)
                return integrity_failure(__LINE__);
            if (frame_size > remaining) {
                torn_tail = true;
                last_segment_torn_tail = segment_i == last_existing;
                last_torn_ordinal = std::max(last_torn_ordinal, expected_ordinal);
                break;
            }
            IndexEntry entry;
            std::string key;
            security::Bytes payload;
            security::Bytes verified_frame;
            std::uint8_t frame_digest[32]{};
            if (!decode_record(physical_segment(segment), offset, frame_size, expected_ordinal,
                               &entry, key, payload, frame_digest,
                               in_manifest ? &verified_frame : nullptr, &read_window))
                return integrity_failure(__LINE__);
            if (proof && (!bind_source(3, frame_digest, sizeof(frame_digest)) ||
                !fold_snapshot_binding(scanned_body_binding, expected_ordinal, key, payload))) {
                crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                crypto_.secure_zero(payload.data(), payload.size());
                return integrity_failure(__LINE__);
            }
            if (!body_manifest_ && !completion_snapshot_.empty() && expected_ordinal == completion_snapshot_boundary_) {
                if (!crypto_.constant_time_equal(frame_digest, lifecycle_publication_digest_, 32))
                    return integrity_failure(__LINE__);
                snapshot_anchor_seen = true;
            }
            if (in_manifest) {
                // Bind the exact ciphertext already read and authenticated by decode_record.
                // Avoid a second file read and allocation for every manifest record.
                if (!fold_body_binding(recovered_body_binding, segment, offset, verified_frame))
                    return integrity_failure(__LINE__);
                ++recovered_body_records;
            }
            const auto snapshot_position = recovered_snapshot_records;
            if (body_manifest_ && expected_ordinal <= completion_snapshot_boundary_)
                ++recovered_snapshot_records;
            const bool completed_bit = body_manifest_
                ? (expected_ordinal <= completion_snapshot_boundary_ &&
                   snapshot_position < snapshot_records_ &&
                   (completion_snapshot_[snapshot_position / 8] & (1U << (snapshot_position % 8))) != 0)
                : snapshot_completed(expected_ordinal);
            if (completed_bit) {
                if (!fold_snapshot_binding(recovered_snapshot_binding, expected_ordinal, key, payload))
                    return integrity_failure(__LINE__);
                entry.completed = true;
                entry.snapshot_completed = true;
                ++completed_count_;
            }
            if (publication_found && expected_ordinal == publication_ordinal) {
                if (!crypto_.constant_time_equal(frame_digest, publication_digest,
                                                  sizeof(frame_digest))) {
                    crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                    crypto_.secure_zero(payload.data(), payload.size());
                    return integrity_failure(__LINE__);
                }
                publication_record_seen = true;
            }
            if (expected_ordinal > publication_ordinal)
                std::copy(frame_digest, frame_digest + sizeof(frame_digest),
                          staged_frame_digest_);
            crypto_.secure_zero(frame_digest, sizeof(frame_digest));
            const auto identity_at = find_index(entry.identity_digest);
            if (identity_at < index_size_ &&
                compare_digest(entry_at(identity_at).identity_digest,
                               entry.identity_digest) == 0) {
                crypto_.secure_zero(payload.data(), payload.size());
                return integrity_failure(__LINE__);
            }
            if (!insert_index(entry)) {
                crypto_.secure_zero(payload.data(), payload.size());
                return fail(OutboxRecovery::IndexMemoryUnavailable);
            }
            crypto_.secure_zero(payload.data(), payload.size());
            ++expected_ordinal;
            committed_frame_bytes_ += frame_size;
            offset += frame_size;
        }
    }
    if (body_manifest_) {
        if (recovered_body_records != body_records_ || recovered_body_binding != body_binding_ ||
            recovered_snapshot_records != snapshot_records_)
            return integrity_failure(__LINE__);
        expected_ordinal = std::max(expected_ordinal, body_boundary_ + 1);
    }
    next_ordinal_ = expected_ordinal;
    const auto complete_records = expected_ordinal - 1;
    if (!publication_found) {
        // Without an authenticated publication record, even a well-formed
        // event could have been acknowledged before its marker disappeared.
        if (complete_records != 0 && (!validate_initial || complete_records!=1 ||
            lifecycle_reset_pending_ || completion_reset_pending_ ||
            retired_through_!=0 || lifecycle_checkpoint_boundary_!=0 || body_manifest_ ||
            !completion_snapshot_.empty() || body_boundary_!=0 || index_size_!=1 ||
            (lifecycle_found && replay_fence_epoch_==0)))
            return integrity_failure(__LINE__);
    } else if (publication_ordinal > complete_records ||
               (publication_ordinal > std::max(retired_through_, body_boundary_) && !publication_record_seen) ||
               complete_records - publication_ordinal > 1) {
        return integrity_failure(__LINE__);
    }
    if (lifecycle_found && publication_ordinal == retired_through_ &&
        !crypto_.constant_time_equal(lifecycle_publication_digest_, publication_digest,
                                     sizeof(publication_digest)))
        return integrity_failure(__LINE__);
    // Quarantined prefixes before that record still belong to its expected
    // ordinal. They carry no authority and remain charged to capacity. An
    // additional transaction tail after it is rejected, including at genesis.
    // A single complete record beyond the publication marker can only be the
    // interrupted next admission. Keep its identity so an exact Node retry can
    // finish publication; never expose it to replay or ACK it as committed.
    if (complete_records > publication_ordinal && torn_tail &&
        last_torn_ordinal > complete_records)
        return integrity_failure(__LINE__);
    published_ordinal_ = publication_found ? publication_ordinal : 0;
    has_records_ = published_ordinal_ > retired_through_;
    if (last_existing < 0) {
        append_segment_ = 0;
        append_offset_ = 0;
        capacity_budget_used_bytes_ = 0;
    } else {
        const auto last = static_cast<std::uint16_t>(last_existing);
        bool exists = false;
        std::uint32_t bytes = 0;
        if (!storage_.segment_size(physical_segment(last), exists, bytes) || !exists)
            return fail(OutboxRecovery::StorageFailure);
        capacity_budget_used_bytes_ =
            static_cast<std::uint64_t>(last) * limits_.segment_bytes;
        if (last_segment_torn_tail) {
            capacity_budget_used_bytes_ += limits_.segment_bytes;
            append_segment_ = static_cast<std::uint16_t>(last + 1U);
            append_offset_ = 0;
        } else if (bytes == limits_.segment_bytes) {
            capacity_budget_used_bytes_ += limits_.segment_bytes;
            append_segment_ = static_cast<std::uint16_t>(last + 1U);
            append_offset_ = 0;
        } else {
            capacity_budget_used_bytes_ += bytes;
            append_segment_ = last;
            append_offset_ = bytes;
        }
    }

    if (!snapshot_anchor_seen || (!completion_snapshot_.empty() &&
        recovered_snapshot_binding != completion_snapshot_binding_))
        return integrity_failure(__LINE__);
    if (proof && completion_reset_pending_) return integrity_failure(__LINE__);
    if (completion_reset_pending_ && !complete_pending_completion_reclaim())
        return fail(OutboxRecovery::StorageFailure);

    bool completion_exists = false;
    std::uint32_t completion_file_bytes = 0;
    if (!storage_.completion_size(completion_exists, completion_file_bytes))
        return fail(OutboxRecovery::StorageFailure);
    if (!completion_exists && completion_file_bytes != 0)
        return integrity_failure(__LINE__);
    if (completion_file_bytes > limits_.filesystem_workspace_bytes)
        return fail(OutboxRecovery::UnsupportedConfiguration);
    completion_bytes_ = completion_file_bytes;
    if (!completion_head_read_early &&
        !storage_.read_completion_publication(completion_publication,
                                               completion_publication_found))
        return fail(OutboxRecovery::StorageFailure);
    completion_publication_bytes_=completion_publication_found?
        completion_publication.size():0;
    if (!publication_found && complete_records==1) {
        if (completion_file_bytes!=0 || completion_publication_found)
            return integrity_failure(__LINE__);
        // No hidden compaction generation may be erased or adopted while
        // proving a native first transaction. Inspect before ordinary cleanup.
        for (std::uint16_t n=0;n<limits_.segment_count;++n) {
            bool exists=false; std::uint32_t size=0;
            if (!storage_.segment_size(static_cast<std::uint16_t>(limits_.segment_count+n),exists,size))
                return fail(OutboxRecovery::StorageFailure);
            if (size!=0) return integrity_failure(__LINE__);
        }
        const auto& entry=entry_at(0);
        std::string key; security::Bytes payload;
        durable::ReportSnapshotReference witness;
        if (replay_fence_epoch_!=0) {
            witness.bank=replay_fence_bank_;
            witness.generation=lifecycle_report_generation_;
            std::copy_n(lifecycle_report_digest_.begin(),32,witness.digest.begin());
        }
        if (!decode_record(entry.segment,entry.offset,entry.frame_bytes,1,nullptr,key,payload) ||
            !validate_initial(initial_context,1,key,payload,replay_fence_epoch_,witness))
            return integrity_failure(__LINE__);
        crypto_.secure_zero(payload.data(),payload.size());
    }
    if (!completion_snapshot_.empty() && !completion_publication_found)
        return integrity_failure(__LINE__);
    if (!completion_head_read_early && completion_publication_found && !decode_completion_publication(
            completion_publication, completion_publication_ordinal,
            completion_publication_digest))
        return integrity_failure(__LINE__);
    if (proof && (!completion_publication_found ||
        !bind_source(4, completion_publication.data(), completion_publication.size())))
        return integrity_failure(__LINE__);
    std::uint32_t completion_offset = 0;
    std::uint32_t published_completion_bytes = 0;
    std::uint64_t complete_completion_records = 0;
    bool completion_publication_record_seen = false;
    bool completion_torn_tail = false;
    // An overlap never becomes authoritative recovery in this reader.
    bool completion_overlap_seen = false;
    std::uint64_t redundant_receipts = 0;
    read_window.select(0, completion_file_bytes, true);
    while (completion_offset < completion_file_bytes) {
        const auto remaining = completion_file_bytes - completion_offset;
        if (remaining < kPrefixBytes) { completion_torn_tail = true; break; }
        std::array<std::uint8_t, kPrefixBytes> prefix{};
        if (!read_window.read(completion_offset, prefix.data(), prefix.size()))
            return fail(OutboxRecovery::StorageFailure);
        if (std::memcmp(prefix.data(), kCompletionMagic, 4) != 0 ||
            prefix[4] != kFormatVersion || prefix[5] != 1 || prefix[6] != 0 ||
            prefix[7] != 0 || get_u64(prefix.data() + 8) != complete_completion_records + 1)
            return integrity_failure(__LINE__);
        const auto plain_bytes = get_u32(prefix.data() + 16);
        const std::uint64_t frame_size_wide = plain_bytes + kFrameOverheadBytes;
        if (plain_bytes < 11 || plain_bytes > limits_.maximum_key_bytes + 10U ||
            frame_size_wide > completion_file_bytes - completion_offset) {
            completion_torn_tail = true;
            break;
        }
        const auto frame_size = static_cast<std::uint32_t>(frame_size_wide);
        std::uint64_t event_ordinal = 0;
        std::string event_key;
        std::uint8_t frame_digest[32]{};
        if (!decode_completion(completion_offset, frame_size,
                complete_completion_records + 1, event_ordinal, event_key, frame_digest, &read_window))
            return integrity_failure(__LINE__);
        std::uint8_t identity_digest[32]{};
        if (event_ordinal > published_ordinal_ ||
            !digest_identity(event_key, identity_digest)) {
            crypto_.secure_zero(frame_digest, sizeof(frame_digest));
            return integrity_failure(__LINE__);
        }
        const auto identity_at = find_index(identity_digest);
        if (identity_at >= index_size_ || compare_digest(
                entry_at(identity_at).identity_digest, identity_digest) != 0) {
            crypto_.secure_zero(identity_digest, sizeof(identity_digest));
            crypto_.secure_zero(frame_digest, sizeof(frame_digest));
            return integrity_failure(__LINE__);
        }
        crypto_.secure_zero(identity_digest, sizeof(identity_digest));
        auto& event_entry = entry_at(identity_at);
        std::string stored_key;
        security::Bytes event_payload;
        if (event_entry.ordinal != event_ordinal ||
            !decode_record(event_entry.segment, event_entry.offset, event_entry.frame_bytes,
                           event_entry.ordinal, nullptr, stored_key, event_payload) ||
            stored_key != event_key) {
            crypto_.secure_zero(event_payload.data(), event_payload.size());
            crypto_.secure_zero(frame_digest, sizeof(frame_digest));
            return integrity_failure(__LINE__);
        }
        crypto_.secure_zero(event_payload.data(), event_payload.size());
        const auto completion_record_ordinal = complete_completion_records + 1;
        if (completion_publication_found &&
            completion_record_ordinal == completion_publication_ordinal) {
            if (!crypto_.constant_time_equal(frame_digest,
                    completion_publication_digest, sizeof(frame_digest))) {
                crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                return integrity_failure(__LINE__);
            }
            completion_publication_record_seen = true;
        }
        if (completion_record_ordinal <= completion_publication_ordinal) {
            if (proof && !bind_source(5, frame_digest, sizeof(frame_digest))) {
                crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                return integrity_failure(__LINE__);
            }
#ifndef ESP_PLATFORM
            projection_candidate.receipt_event_ordinals.push_back(event_ordinal);
#endif
            if (event_entry.completed) {
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
                ESP_LOGE("gs_outbox", "GS117_DEV_OUTBOX_OVERLAP origin=%s generation=%llu "
                         "receipt_position=%llu decoded_head=%llu",
                         event_entry.snapshot_completed ? "lifecycle_snapshot" : "earlier_receipt",
                         static_cast<unsigned long long>(lifecycle_generation_),
                         static_cast<unsigned long long>(completion_record_ordinal),
                         static_cast<unsigned long long>(completion_publication_ordinal));
#endif
                // Ordinary Release recovery retains its immediate rejection.
                // Explicit read-only preparation may inspect the suffix on target.
#if defined(ESP_PLATFORM) && !(defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
                if (!proof) {
                    crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                    return integrity_failure(__LINE__);
                }
#endif
                if (event_entry.snapshot_completed) {
                    crypto_.secure_zero(frame_digest, sizeof(frame_digest));
                    return integrity_failure(__LINE__);
                }
#ifndef ESP_PLATFORM
                if (projection_candidate.repeated_receipts == 0) {
                    projection_candidate.first_repeat_receipt = completion_record_ordinal;
                    projection_candidate.first_repeat_event = event_ordinal;
                }
                ++projection_candidate.repeated_receipts;
#endif
                ++redundant_receipts;
                completion_overlap_seen = true;
            } else {
                event_entry.completed = true;
                future_completion_bytes_ -= event_entry.receipt_bytes;
                ++completed_count_;
            }
            published_completion_bytes = completion_offset + frame_size;
        } else if (completion_record_ordinal == completion_publication_ordinal + 1 &&
                   staged_completion_event_ordinal_ == 0) {
            staged_completion_event_ordinal_ = event_ordinal;
            staged_completion_offset_ = completion_offset;
            staged_completion_bytes_ = frame_size;
            if (!event_entry.completed) future_completion_bytes_ -= event_entry.receipt_bytes;
            std::copy_n(frame_digest, sizeof(staged_completion_digest_),
                        staged_completion_digest_);
        } else {
            crypto_.secure_zero(frame_digest, sizeof(frame_digest));
            return integrity_failure(__LINE__);
        }
        crypto_.secure_zero(frame_digest, sizeof(frame_digest));
        ++complete_completion_records;
        completion_offset += frame_size;
    }
    if ((!completion_publication_found && completion_publication_ordinal != 0) ||
        (completion_publication_found &&
         (completion_publication_ordinal > complete_completion_records ||
          (completion_publication_ordinal != 0 && !completion_publication_record_seen) ||
          complete_completion_records - completion_publication_ordinal > 1)))
        return integrity_failure(__LINE__);
    if (completion_overlap_seen) {
        // No tail truncation, cleanup, publication, or admission after an
        // overlap. Frame/head validation is not proof of the obligations.
        if (proof) {
            if (!completion_publication_found || !completion_publication_record_seen ||
                completion_torn_tail || complete_completion_records != completion_publication_ordinal ||
                torn_tail || complete_records != published_ordinal_ || index_size_ != published_ordinal_ ||
                published_ordinal_ == 0 || completed_count_ > index_size_)
                return integrity_failure(__LINE__);
            const auto bitmap_bytes = published_ordinal_ / 8 + (published_ordinal_ % 8 != 0);
            if (bitmap_bytes > kLifecycleMaximumBytes - kReplayFenceSnapshotHeaderBytes - 32)
                return fail(OutboxRecovery::UnsupportedConfiguration);

            HistoricalOverlapCandidate prepared;
            prepared.lifecycle_generation = lifecycle_generation_;
            prepared.event_head = published_ordinal_;
            prepared.receipt_head = completion_publication_ordinal;
            prepared.checkpoint_boundary = proof->checkpoint_boundary;
            prepared.redundant_receipts = redundant_receipts;
            prepared.completed_bitmap.assign(static_cast<std::size_t>(bitmap_bytes), 0);
            struct CandidateVisit {
                DurableEventOutbox* outbox;
                const HistoricalOverlapProof* proof;
                HistoricalOverlapCandidate* result;
                security::Key32 body_binding{};
                std::uint64_t seen{0};
            } state{this, proof, &prepared, {}, 0};
            const auto verify = [](void* opaque, std::uint64_t ordinal, const std::string& key,
                                   const security::Bytes& payload) -> bool {
                auto& state = *static_cast<CandidateVisit*>(opaque);
                auto& outbox = *state.outbox;
                if (ordinal != ++state.seen || ordinal > state.result->event_head) return false;
                security::Key32 digest{};
                if (!outbox.digest_identity(key, digest.data())) return false;
                const auto at = outbox.find_index(digest.data());
                if (at >= outbox.index_size_ || compare_digest(
                        outbox.entry_at(at).identity_digest, digest.data()) != 0 ||
                    outbox.entry_at(at).ordinal != ordinal) return false;
                const bool completed = outbox.entry_at(at).completed;
                if (!outbox.fold_snapshot_binding(state.body_binding, ordinal, key, payload) ||
                    !state.proof->verify_obligation(state.proof->context, ordinal, key, payload, completed))
                    return false;
                if (completed) {
                    if (!outbox.fold_snapshot_binding(state.result->completed_binding,
                                                      ordinal, key, payload)) return false;
                    const auto bit = ordinal - 1;
                    state.result->completed_bitmap[bit / 8] |= static_cast<std::uint8_t>(1U << (bit % 8));
                    ++state.result->completed;
                } else ++state.result->pending;
                return true;
            };
            // Prevent reentrant recovery while the owner verifies the inventory.
            struct MutationGuard {
                bool& busy;
                explicit MutationGuard(bool& flag) : busy(flag) { busy = true; }
                ~MutationGuard() { busy = false; }
            } mutation_guard(compacting_);
            if (!proof->authority_current(proof->context) || !visit_selected_records(verify, &state) ||
                state.seen != published_ordinal_ || state.body_binding != scanned_body_binding ||
                prepared.completed != completed_count_ ||
                prepared.completed + prepared.pending != index_size_ ||
                !proof->authority_current(proof->context)) return integrity_failure(__LINE__);
            // Reject changed selectors before exposing the transient candidate.
            security::Bytes observed;
            bool found = false;
            std::uint32_t observed_bytes = 0;
            if (!storage_.read_publication(observed, found) || !found || observed != publication ||
                !storage_.read_lifecycle_root(observed, found) || !found || observed != lifecycle_root ||
                !storage_.read_completion_publication(observed, found) || !found ||
                observed != completion_publication || !storage_.completion_size(found, observed_bytes) ||
                !found || observed_bytes != completion_file_bytes) return integrity_failure(__LINE__);
            std::uint8_t boundary[8]{};
            put_u64(boundary, proof->checkpoint_boundary);
            if (!bind_source(6, boundary, sizeof(boundary)) ||
                !bind_source(7, prepared.completed_bitmap.data(), prepared.completed_bitmap.size()))
                return integrity_failure(__LINE__);
            prepared.source_binding = source_binding;
            prepared.prepared = true;
            *candidate = std::move(prepared);
            // Even a fully prepared candidate has no publication or ACK rights.
            return integrity_failure(__LINE__);
        }
#ifndef ESP_PLATFORM
        // Only expose an exact published-stream projection. No staged or torn
        // tail, missing head, or partial result can qualify this evidence.
        // Retained ordinals are not a retirement proof or backend reconciliation.
        if (completion_publication_found && completion_publication_record_seen &&
            !completion_torn_tail && !torn_tail && complete_records == published_ordinal_ &&
            complete_completion_records == completion_publication_ordinal) {
            auto& projection = projection_candidate;
            projection.receipt_head = completion_publication_ordinal;
            projection.event_head = published_ordinal_;
            projection.checkpoint_boundary = lifecycle_checkpoint_boundary_;
            for (std::size_t i = 0; i < index_size_; ++i) {
                const auto& entry = entry_at(i);
                auto& ordinals = entry.completed ? projection.retained_completed
                                                 : projection.retained_pending;
                ordinals.push_back(entry.ordinal);
            }
            std::sort(projection.retained_completed.begin(), projection.retained_completed.end());
            std::sort(projection.retained_pending.begin(), projection.retained_pending.end());
            projection.complete_selected_scan = true;
            host_overlap_projection_ = std::move(projection_candidate);
        }
#endif
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        ESP_LOGE("gs_outbox", "GS117_DEV_OUTBOX_OVERLAP_SCAN selected_head=%llu "
                 "frames_scanned=%llu head_seen=%u torn_tail=%u recovery=REJECTED",
                 static_cast<unsigned long long>(completion_publication_ordinal),
                 static_cast<unsigned long long>(complete_completion_records),
                 static_cast<unsigned>(completion_publication_record_seen),
                 static_cast<unsigned>(completion_torn_tail));
#endif
        return integrity_failure(__LINE__);
    }
    // Preparation is never an alternative normal recovery path. In particular
    // it cannot truncate an unpublished tail or clean an inactive bank.
    if (proof) return integrity_failure(__LINE__);
    if (completion_torn_tail) {
        // Drop only unpublished tail bytes. The authenticated completion head
        // continues to cover every accepted backend receipt.
        const auto truncate_to = staged_completion_event_ordinal_ != 0
            ? staged_completion_offset_ + staged_completion_bytes_
            : published_completion_bytes;
        if (truncate_to > completion_file_bytes ||
            !storage_.truncate_completion(truncate_to) || !storage_.sync_completion())
            return fail(OutboxRecovery::StorageFailure);
        completion_file_bytes = truncate_to;
        completion_bytes_ = truncate_to;
    }
    published_completion_ordinal_ = completion_publication_found
        ? completion_publication_ordinal : 0;
    next_completion_ordinal_ = published_completion_ordinal_ + 1;
    if (staged_completion_event_ordinal_ != 0)
        next_completion_ordinal_ = published_completion_ordinal_ + 1;
    else if (complete_completion_records != published_completion_ordinal_)
        return integrity_failure(__LINE__);
    (void)physical_file_bytes;  // Kept separate from logical budget for future health reporting.
    std::uint64_t cleanup_total = 0, cleanup_used = 0;
    if ((body_manifest_ || storage_.filesystem_usage(cleanup_total, cleanup_used)) &&
        !cleanup_inactive_body_bank()) return fail(OutboxRecovery::StorageFailure);
    initialized_ = true;
    return has_records_ ? OutboxRecovery::Ready : OutboxRecovery::Empty;
}

bool DurableEventOutbox::initial_storage_empty() const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!key_valid_ || limits_.segment_count==0 || limits_.segment_bytes==0 ||
        limits_.segment_count>std::numeric_limits<std::uint16_t>::max()/2U) return false;
    for (std::uint16_t n=0;n<2U*limits_.segment_count;++n) {
        bool exists=false; std::uint32_t size=0;
        if (!storage_.segment_size(n,exists,size) || size!=0) return false;
    }
    bool found=false; std::uint32_t size=0; security::Bytes marker;
    return storage_.completion_size(found,size) && size==0 &&
        storage_.read_publication(marker,found) && !found &&
        storage_.read_completion_publication(marker,found) && !found &&
        storage_.read_lifecycle_root(marker,found) && !found;
}

bool DurableEventOutbox::initial_inventory_empty() const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!(healthy() && index_size_==0 && next_ordinal_==1 && published_ordinal_==0 &&
        capacity_budget_used_bytes_==0 && completion_bytes_==0 && published_completion_ordinal_==0 &&
        lifecycle_generation_==0 && !body_manifest_ && retired_through_==0)) return false;
    for (std::uint16_t n=0;n<limits_.segment_count;++n) {
        bool exists=false; std::uint32_t size=0;
        if (!storage_.segment_size(static_cast<std::uint16_t>(limits_.segment_count+n),exists,size) || size!=0)
            return false;
    }
    return true;
}

OutboxAdmission DurableEventOutbox::admission_position(std::size_t frame_bytes,
        AdmissionClass admission_class, std::uint16_t& segment,
        std::uint32_t& offset, std::uint64_t& charge) const {
    if (frame_bytes > limits_.segment_bytes || append_offset_ > limits_.segment_bytes)
        return OutboxAdmission::InvalidRecord;
    segment = append_segment_; offset = append_offset_; charge = frame_bytes;
    if (frame_bytes > limits_.segment_bytes - offset) {
        charge += limits_.segment_bytes - offset;
        ++segment; offset = 0;
    }
    if (segment >= limits_.segment_count || capacity_budget_used_bytes_ > log_capacity_bytes_ ||
        charge > log_capacity_bytes_ - capacity_budget_used_bytes_)
        return OutboxAdmission::CapacityExhausted;
    return capacity_policy_.permits(admission_class, charge,
        capacity_budget_used_bytes_, log_capacity_bytes_)
        ? OutboxAdmission::Committed : OutboxAdmission::ReserveProtected;
}

bool DurableEventOutbox::completion_admission_workspace(std::size_t key_bytes,
        AdmissionClass admission_class, std::uint64_t& workspace) const {
    workspace = 0;
    if (!limits_.completion_escrow_enabled) return true;
    const auto future = future_completion_bytes_ + kFrameOverheadBytes + 10U + key_bytes;
    const auto limit = static_cast<std::uint64_t>(limits_.filesystem_workspace_bytes);
    if (completion_bytes_ > limit || future > limit - completion_bytes_)
        return false;
    const auto total = completion_bytes_ + future;
    if (admission_class != AdmissionClass::Protected &&
        limits_.protected_completion_bytes > limit - total) return false;
    const auto rounded = [](std::uint64_t n) { return (n + 4095U) / 4096U * 4096U; };
    // Current receipt blocks are already included in filesystem usage. Keep
    // space for the remaining frames and one atomic completion-head replacement.
    const auto protected_bytes = admission_class == AdmissionClass::Protected
        ? 0U : limits_.protected_completion_bytes;
    workspace = rounded(total + protected_bytes) - rounded(completion_bytes_) + 4096U;
    return true;
}

bool DurableEventOutbox::admission_ready(const std::string& canonical_key,
        const security::Bytes& payload, AdmissionClass admission_class,
        std::uint64_t workspace, bool prepared_retry,
        OutboxAdmissionRefusal* refusal, std::uint8_t* failed_shared_charge,
        std::uint64_t protected_intent_consumed) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (refusal) *refusal=OutboxAdmissionRefusal::Ready;
    if (failed_shared_charge) *failed_shared_charge=UINT8_MAX;
    const auto reject=[&](OutboxAdmissionRefusal reason) {
        if (refusal) *refusal=reason;
        return false;
    };
    if (!healthy() || compacting_ || canonical_key.empty() ||
        canonical_key.size() > limits_.maximum_key_bytes ||
        payload.size() > limits_.maximum_payload_bytes)
        return reject(OutboxAdmissionRefusal::InvalidOrUnavailable);
    std::uint8_t digest[32]{};
    if (!digest_identity(canonical_key, digest)) {
        faulted_ = true;
        return reject(OutboxAdmissionRefusal::IdentityDigest);
    }
    const auto at = find_index(digest);
    const bool existing = at < index_size_ &&
        compare_digest(entry_at(at).identity_digest, digest) == 0;
    crypto_.secure_zero(digest, sizeof(digest));
    std::uint64_t body_growth = 0;
    std::uint64_t receipt_workspace = 0;
    const auto rounded = [](std::uint64_t n) { return (n + 4095U) / 4096U * 4096U; };
    if (existing) {
        const auto& row = entry_at(at);
        std::string key; security::Bytes stored;
        const bool decoded = decode_record(row.segment, row.offset, row.frame_bytes,
            row.ordinal, nullptr, key, stored);
        const bool matches = decoded && key == canonical_key && stored == payload;
        crypto_.secure_zero(stored.data(), stored.size());
        if (!decoded || key != canonical_key) faulted_ = true;
        if (!matches) return reject(OutboxAdmissionRefusal::IdentityConflict);
        if (row.ordinal <= published_ordinal_) return true;
        if (row.ordinal != published_ordinal_ + 1U || next_ordinal_ != row.ordinal + 1U)
            return reject(OutboxAdmissionRefusal::PendingOrdinal);
        // The complete unpublished body is already charged. Only its head and
        // the remaining runtime checkpoint need workspace for exact retry.
    } else {
        if (next_ordinal_ != published_ordinal_ + 1U)
            return reject(OutboxAdmissionRefusal::PendingOrdinal);
        const std::size_t frame_bytes = 54U + canonical_key.size() + payload.size();
        std::uint16_t segment = 0; std::uint32_t offset = 0; std::uint64_t charge = 0;
        const auto position=admission_position(frame_bytes, admission_class, segment, offset, charge);
        if (position!=OutboxAdmission::Committed)
            return reject(position==OutboxAdmission::ReserveProtected
                ? OutboxAdmissionRefusal::ProtectedBodyReserve
                : OutboxAdmissionRefusal::BodyCapacity);
        body_growth = rounded(offset + frame_bytes) - rounded(offset);
        // An authenticated, already prepared identity must retain its exact
        // legacy retry path even if the new admission budget is exhausted.
        if (!prepared_retry && !completion_admission_workspace(
                canonical_key.size(), admission_class, receipt_workspace))
            return reject(OutboxAdmissionRefusal::ReceiptCapacity);
        if (!reserve_index(index_size_ + 1U))
            return reject(OutboxAdmissionRefusal::IndexMemory);
    }
    std::uint64_t total = 0, used = 0;
    if (!storage_.filesystem_usage(total, used) || used > total)
        return reject(OutboxAdmissionRefusal::FilesystemUsage);
    // One replacement event head, plus future receipt frames and head space.
    const std::uint64_t own_workspace = body_growth + 4096U + receipt_workspace;
    std::uint8_t failed_charge=UINT8_MAX;
    if (lifecycle_capacity_ && !existing && !prepared_retry &&
        !lifecycle_capacity_->permits(total, used, own_workspace + workspace,
            admission_class == AdmissionClass::Protected,
            54U + canonical_key.size() + payload.size(), 0, false, false,
            0,0,0,protected_intent_consumed,&failed_charge)) {
        if (failed_shared_charge) *failed_shared_charge=failed_charge;
        return reject(OutboxAdmissionRefusal::SharedLifecycleCapacity);
    }
    if (own_workspace > total-used || workspace > total-used-own_workspace)
        return reject(OutboxAdmissionRefusal::FilesystemWorkspace);
    return true;
}

OutboxAdmission DurableEventOutbox::append(
    const std::string& canonical_event_key, const security::Bytes& versioned_payload,
    AdmissionClass admission_class, bool prepared_retry) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_ || faulted_ || compacting_) return OutboxAdmission::RestartRequired;
    if (canonical_event_key.empty() || canonical_event_key.size() > limits_.maximum_key_bytes ||
        versioned_payload.size() > limits_.maximum_payload_bytes)
        return OutboxAdmission::InvalidRecord;

    std::uint8_t digest[32]{};
    if (!digest_identity(canonical_event_key, digest)) {
        faulted_ = true;
        return OutboxAdmission::StorageFailure;
    }
    const auto identity_at = find_index(digest);
    if (identity_at < index_size_ &&
        compare_digest(entry_at(identity_at).identity_digest, digest) == 0) {
        std::string stored_key;
        security::Bytes stored_payload;
        const auto& existing = entry_at(identity_at);
        if (!decode_record(existing.segment, existing.offset, existing.frame_bytes,
                           existing.ordinal, nullptr, stored_key, stored_payload)) {
            crypto_.secure_zero(stored_payload.data(), stored_payload.size());
            faulted_ = true;
            return OutboxAdmission::IntegrityFailure;
        }
        if (stored_key != canonical_event_key) {
            crypto_.secure_zero(stored_payload.data(), stored_payload.size());
            faulted_ = true;
            return OutboxAdmission::IntegrityFailure;
        }
        if (stored_payload != versioned_payload) {
            crypto_.secure_zero(stored_payload.data(), stored_payload.size());
            return OutboxAdmission::IdentityConflict;
        }
        crypto_.secure_zero(stored_payload.data(), stored_payload.size());
        if (existing.ordinal <= published_ordinal_)
            return OutboxAdmission::Duplicate;
        if (existing.ordinal != published_ordinal_ + 1 ||
            next_ordinal_ != existing.ordinal + 1)
            return OutboxAdmission::RestartRequired;
        // A recovered frame may have persisted despite a failed barrier. Verify
        // the same immutable bytes after a fresh sync before publishing it.
        std::uint8_t readback_digest[32]{};
        if (!storage_.sync(existing.segment) ||
            !decode_record(existing.segment,existing.offset,existing.frame_bytes,
                existing.ordinal,nullptr,stored_key,stored_payload,readback_digest) ||
            stored_key!=canonical_event_key || stored_payload!=versioned_payload ||
            !crypto_.constant_time_equal(readback_digest,staged_frame_digest_,32)) {
            crypto_.secure_zero(stored_payload.data(),stored_payload.size());
            faulted_=true;
            return OutboxAdmission::IntegrityFailure;
        }
        crypto_.secure_zero(stored_payload.data(),stored_payload.size());
        if (!publish_through(existing.ordinal, staged_frame_digest_)) {
            faulted_ = true;
            return OutboxAdmission::MetadataPublicationFailure;
        }
        has_records_ = true;
        return OutboxAdmission::Committed;
    }
    if (!reserve_index(index_size_ + 1)) return OutboxAdmission::IndexMemoryUnavailable;
    if (next_ordinal_ != published_ordinal_ + 1)
        return OutboxAdmission::RestartRequired;

    security::Bytes frame;
    if (!encode_record(next_ordinal_, canonical_event_key, versioned_payload, frame))
        return OutboxAdmission::InvalidRecord;
    if (frame.size() > limits_.segment_bytes) return OutboxAdmission::InvalidRecord;

    std::uint16_t target_segment = 0;
    std::uint32_t target_offset = 0;
    std::uint64_t charge = 0;
    const auto capacity = admission_position(frame.size(), admission_class,
        target_segment, target_offset, charge);
    if (capacity != OutboxAdmission::Committed) return capacity;

    if (limits_.completion_escrow_enabled && !prepared_retry) {
        std::uint64_t receipt_workspace = 0;
        if (!completion_admission_workspace(canonical_event_key.size(), admission_class,
                                           receipt_workspace))
            return OutboxAdmission::CapacityExhausted;
        const auto rounded = [](std::uint64_t n) { return (n + 4095U) / 4096U * 4096U; };
        const auto body_growth = rounded(target_offset + frame.size()) - rounded(target_offset);
        std::uint64_t total = 0, used = 0;
        if (!storage_.filesystem_usage(total, used) || used > total ||
            body_growth + 4096U + receipt_workspace > total - used ||
            (lifecycle_capacity_ && !lifecycle_capacity_->permits(total, used,
                body_growth + 4096U + receipt_workspace,
                admission_class == AdmissionClass::Protected, frame.size(), 0, false, false)))
            return OutboxAdmission::CapacityExhausted;
    }

    const auto target_offset32 = static_cast<std::uint32_t>(target_offset);
    if (!storage_.append(physical_segment(target_segment), frame.data(), frame.size())) {
        faulted_ = true;
        return OutboxAdmission::RestartRequired;
    }
    if (!storage_.sync(physical_segment(target_segment))) {
        faulted_ = true;
        return OutboxAdmission::RestartRequired;
    }

    IndexEntry entry;
    std::string verified_key;
    security::Bytes verified_payload;
    std::uint8_t frame_digest[32]{};
    if (!decode_record(physical_segment(target_segment), target_offset32,
                       static_cast<std::uint32_t>(frame.size()), next_ordinal_,
                       &entry, verified_key, verified_payload, frame_digest) ||
        verified_key != canonical_event_key || verified_payload != versioned_payload ||
        compare_digest(entry.identity_digest, digest) != 0 ||
        !insert_index(entry)) {
        crypto_.secure_zero(frame_digest, sizeof(frame_digest));
        crypto_.secure_zero(verified_payload.data(), verified_payload.size());
        faulted_ = true;
        return OutboxAdmission::RestartRequired;
    }
    crypto_.secure_zero(verified_payload.data(), verified_payload.size());
    std::copy(frame_digest, frame_digest + sizeof(frame_digest), staged_frame_digest_);
    append_segment_ = target_segment;
    append_offset_ = target_offset32 + static_cast<std::uint32_t>(frame.size());
    capacity_budget_used_bytes_ += charge;
    committed_frame_bytes_ += frame.size();
    ++next_ordinal_;
    has_records_ = true;
    if (append_offset_ == limits_.segment_bytes) {
        ++append_segment_;
        append_offset_ = 0;
    }
    if (!publish_through(entry.ordinal, frame_digest)) {
        crypto_.secure_zero(frame_digest, sizeof(frame_digest));
        faulted_ = true;
        return OutboxAdmission::MetadataPublicationFailure;
    }
    crypto_.secure_zero(frame_digest, sizeof(frame_digest));
    return OutboxAdmission::Committed;
}

IdentityLookup DurableEventOutbox::contains(const std::string& canonical_event_key,
                                             bool& found, const security::Bytes* expected_payload) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    found = false;
    if (!initialized_ || faulted_ || canonical_event_key.empty() ||
        canonical_event_key.size() > limits_.maximum_key_bytes)
        return IdentityLookup::IntegrityFailure;
    std::uint8_t digest[32]{};
    if (!digest_identity(canonical_event_key, digest)) {
        faulted_ = true;
        return IdentityLookup::IntegrityFailure;
    }
    const auto at = find_index(digest);
    if (at >= index_size_ || compare_digest(entry_at(at).identity_digest, digest) != 0)
        return IdentityLookup::Missing;
    std::string stored_key;
    security::Bytes payload;
    const auto& entry = entry_at(at);
    if (!decode_record(entry.segment, entry.offset, entry.frame_bytes,
                       entry.ordinal, nullptr, stored_key, payload) ||
        stored_key != canonical_event_key) {
        crypto_.secure_zero(payload.data(), payload.size());
        faulted_ = true;
        return IdentityLookup::IntegrityFailure;
    }
    const bool matches = expected_payload == nullptr || payload == *expected_payload;
    crypto_.secure_zero(payload.data(), payload.size());
    found = matches;
    return entry.ordinal <= published_ordinal_ ? IdentityLookup::Found
                                               : IdentityLookup::Staged;
}

bool DurableEventOutbox::backend_completed(const std::string& canonical_event_key,
                                            bool& completed) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    completed = false;
    if (!initialized_ || faulted_ || canonical_event_key.empty() ||
        canonical_event_key.size() > limits_.maximum_key_bytes) return false;
    std::uint8_t digest[32]{};
    if (!digest_identity(canonical_event_key, digest)) { faulted_ = true; return false; }
    const auto at = find_index(digest);
    const bool found = at < index_size_ &&
        compare_digest(entry_at(at).identity_digest, digest) == 0;
    crypto_.secure_zero(digest, sizeof(digest));
    if (!found) return true;
    const auto& entry = entry_at(at);
    std::string stored_key;
    security::Bytes payload;
    if (!decode_record(entry.segment, entry.offset, entry.frame_bytes, entry.ordinal,
                       nullptr, stored_key, payload) || stored_key != canonical_event_key) {
        crypto_.secure_zero(payload.data(), payload.size());
        faulted_ = true;
        return false;
    }
    crypto_.secure_zero(payload.data(), payload.size());
    completed = entry.completed && entry.ordinal <= published_ordinal_;
    return true;
}

bool DurableEventOutbox::recovery_replay_fence(std::uint32_t& epoch,
        durable::ReportSnapshotReference& reference) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    epoch = 0; reference = {};
    if (!healthy()) return false;
    if (replay_fence_epoch_ != 0) {
        epoch = replay_fence_epoch_; reference.bank = replay_fence_bank_;
        reference.generation = lifecycle_report_generation_;
        reference.digest = lifecycle_report_digest_;
        return valid_report_reference(reference);
    }
    return true;
}

bool DurableEventOutbox::retirement_report_bank_mask(const durable::RecoveryState& state,
        std::uint8_t& mask) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    mask = state.recovery_report_bank_mask;
    std::uint32_t epoch = 0; durable::ReportSnapshotReference witness;
    if (!recovery_replay_fence(epoch, witness) || (mask & ~std::uint8_t{7}) != 0)
        return false;
    if (!valid_report_reference(witness)) return true;
    const auto& selected = state.checkpoint.report_snapshot;
    if (epoch != state.storage_epoch || !selected || !valid_report_reference(*selected) ||
        witness.generation > selected->generation ||
        (witness.generation == selected->generation &&
         (witness.bank != selected->bank || witness.digest != selected->digest))) return false;
    mask |= static_cast<std::uint8_t>(1U << witness.bank);
    return true;
}

bool DurableEventOutbox::replay_fence_matches(std::uint32_t storage_epoch,
        const durable::ReportSnapshotReference& reference) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    return initialized_ && !faulted_ && valid_report_reference(reference) && storage_epoch != 0 &&
        replay_fence_epoch_ == storage_epoch && replay_fence_bank_ == reference.bank &&
        lifecycle_report_generation_ == reference.generation &&
        lifecycle_report_digest_ == reference.digest;
}

bool DurableEventOutbox::semantic_retirement_checkpoint_digest(security::Key32& digest) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    digest.fill(0);
    if (!initialized_ || faulted_ || !semantic_body_manifest_ || body_boundary_ == 0 ||
        std::all_of(semantic_checkpoint_digest_.begin(), semantic_checkpoint_digest_.end(),
                    [](std::uint8_t value) { return value == 0; })) return false;
    digest = semantic_checkpoint_digest_;
    return true;
}

bool DurableEventOutbox::semantic_body_retired_through(std::uint64_t ordinal) const {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    return initialized_ && !faulted_ && semantic_body_manifest_ && ordinal != 0 &&
        ordinal <= body_boundary_;
}

bool DurableEventOutbox::publish_replay_fence(std::uint32_t storage_epoch,
        const durable::ReportSnapshotReference& reference,
        std::uint64_t reducer_checkpoint_boundary) {
    const auto result = publish_replay_fence_diagnostic(storage_epoch, reference,
                                                        reducer_checkpoint_boundary);
    return result == ReplayFencePublishResult::Published ||
           result == ReplayFencePublishResult::AlreadyPublished;
}

ReplayFencePublishResult DurableEventOutbox::publish_replay_fence_diagnostic(
        std::uint32_t storage_epoch,
        const durable::ReportSnapshotReference& reference,
        std::uint64_t reducer_checkpoint_boundary) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_) return ReplayFencePublishResult::NotInitialized;
    if (faulted_) return ReplayFencePublishResult::OutboxFaulted;
    if (compacting_) return ReplayFencePublishResult::MutationInProgress;
    if (storage_epoch == 0) return ReplayFencePublishResult::InvalidEpoch;
    if (replay_fence_epoch_ != 0 && replay_fence_epoch_ != storage_epoch)
        return ReplayFencePublishResult::ConflictingReferenceGeneration;
    if (!valid_report_reference(reference)) return ReplayFencePublishResult::InvalidReference;
    if (reducer_checkpoint_boundary > published_ordinal_)
        return ReplayFencePublishResult::CheckpointBeyondPublished;
    if (reference.generation < lifecycle_report_generation_)
        return ReplayFencePublishResult::StaleReferenceGeneration;
    if (reference.generation == lifecycle_report_generation_ &&
        lifecycle_report_generation_ != 0 &&
        (reference.digest != lifecycle_report_digest_ ||
         (replay_fence_epoch_ != 0 &&
          (replay_fence_epoch_ != storage_epoch || replay_fence_bank_ != reference.bank))))
        return ReplayFencePublishResult::ConflictingReferenceGeneration;
    if (lifecycle_generation_ == std::numeric_limits<std::uint64_t>::max())
        return ReplayFencePublishResult::LifecycleGenerationExhausted;
    if (replay_fence_matches(storage_epoch, reference))
        return ReplayFencePublishResult::AlreadyPublished;
    security::Bytes publication;
    bool publication_found = false;
    std::uint64_t ordinal = 0;
    std::uint8_t digest[32]{};
    if (!storage_.read_publication(publication, publication_found))
        return ReplayFencePublishResult::PublicationReadFailed;
    if (publication_found) {
        if (!decode_publication(publication, ordinal, digest))
            return ReplayFencePublishResult::PublicationMalformed;
        if (ordinal != published_ordinal_)
            return ReplayFencePublishResult::PublicationOrdinalMismatch;
    } else if (published_ordinal_ != 0) {
        return ReplayFencePublishResult::PublicationMissingForRecords;
    }
    // Upgrade only a healthy legacy snapshot while the selected completion
    // head still satisfies the old generation contract. The new binding and
    // fence are selected together by one authenticated root publication.
    if (!body_manifest_ && !completion_snapshot_.empty() && !independent_completion_generation_) {
        security::Bytes head;
        bool head_found = false;
        std::uint64_t head_ordinal = 0;
        std::uint8_t head_digest[32]{};
        const bool valid_head = !completion_reset_pending_ &&
            storage_.read_completion_publication(head, head_found) && head_found &&
            decode_completion_publication(head, head_ordinal, head_digest) &&
            head_ordinal == published_completion_ordinal_;
        crypto_.secure_zero(head_digest, sizeof(head_digest));
        if (!valid_head) {
            faulted_ = true;
            return ReplayFencePublishResult::CompletionPublicationInvalid;
        }
        completion_generation_ = get_u64(head.data() + 48);
        independent_completion_generation_ = true;
    }
    replay_fence_epoch_ = storage_epoch;
    replay_fence_bank_ = reference.bank;
    security::Bytes root, observed;
    bool found = false;
    const auto boundary = std::max(lifecycle_checkpoint_boundary_, reducer_checkpoint_boundary);
    const auto anchor = (body_manifest_ || !completion_snapshot_.empty())
        ? completion_snapshot_boundary_ : published_ordinal_;
    if (anchor != published_ordinal_)
        std::copy_n(lifecycle_publication_digest_, sizeof(digest), digest);
    if (!encode_lifecycle_root(lifecycle_generation_ + 1U, retired_through_, boundary,
            reference.generation, reference.digest, anchor, digest, false, root)) {
        faulted_ = true;
        return ReplayFencePublishResult::LifecycleRootEncodeFailed;
    }
    if (!storage_.publish_lifecycle_root(root)) {
        // A publication may have reached storage despite a failed readback.
        // Recover before accepting another admission.
        faulted_ = true;
        return ReplayFencePublishResult::LifecycleRootPublishFailed;
    }
    if (!storage_.read_lifecycle_root(observed, found)) {
        faulted_ = true;
        return ReplayFencePublishResult::LifecycleRootReadbackFailed;
    }
    if (!found) {
        faulted_ = true;
        return ReplayFencePublishResult::LifecycleRootMissingAfterPublish;
    }
    if (observed != root) {
        faulted_ = true;
        return ReplayFencePublishResult::LifecycleRootReadbackMismatch;
    }
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    ESP_LOGI("gs_outbox", "GS117_DEV_NATIVE_LIFECYCLE_WRITE stage=replay_fence old_generation=%llu new_generation=%llu snapshot=%u body_manifest=%u checkpoint=%llu completion_head=%llu",
        static_cast<unsigned long long>(lifecycle_generation_),
        static_cast<unsigned long long>(lifecycle_generation_ + 1U),
        static_cast<unsigned>(!completion_snapshot_.empty()),
        static_cast<unsigned>(body_manifest_), static_cast<unsigned long long>(boundary),
        static_cast<unsigned long long>(published_completion_ordinal_));
#endif
    ++lifecycle_generation_;
    lifecycle_checkpoint_boundary_ = boundary;
    lifecycle_report_generation_ = reference.generation;
    lifecycle_report_digest_ = reference.digest;
    lifecycle_publication_ordinal_ = anchor;
    std::copy_n(digest, sizeof(lifecycle_publication_digest_), lifecycle_publication_digest_);
    return ReplayFencePublishResult::Published;
}

const char* replay_fence_publish_result_name(ReplayFencePublishResult result) {
    switch (result) {
        case ReplayFencePublishResult::Published: return "PUBLISHED";
        case ReplayFencePublishResult::AlreadyPublished: return "ALREADY_PUBLISHED";
        case ReplayFencePublishResult::NotInitialized: return "OUTBOX_NOT_INITIALIZED";
        case ReplayFencePublishResult::OutboxFaulted: return "OUTBOX_FAULTED";
        case ReplayFencePublishResult::MutationInProgress: return "MUTATION_IN_PROGRESS";
        case ReplayFencePublishResult::InvalidEpoch: return "INVALID_EPOCH";
        case ReplayFencePublishResult::InvalidReference: return "INVALID_REFERENCE";
        case ReplayFencePublishResult::CheckpointBeyondPublished: return "CHECKPOINT_BEYOND_PUBLISHED";
        case ReplayFencePublishResult::StaleReferenceGeneration: return "STALE_REFERENCE_GENERATION";
        case ReplayFencePublishResult::ConflictingReferenceGeneration: return "CONFLICTING_REFERENCE_GENERATION";
        case ReplayFencePublishResult::LifecycleGenerationExhausted: return "LIFECYCLE_GENERATION_EXHAUSTED";
        case ReplayFencePublishResult::PublicationReadFailed: return "EVENT_PUBLICATION_READ_FAILED";
        case ReplayFencePublishResult::PublicationMalformed: return "EVENT_PUBLICATION_INVALID";
        case ReplayFencePublishResult::PublicationOrdinalMismatch: return "EVENT_PUBLICATION_ORDINAL_MISMATCH";
        case ReplayFencePublishResult::PublicationMissingForRecords: return "EVENT_PUBLICATION_MISSING";
        case ReplayFencePublishResult::LifecycleRootEncodeFailed: return "FENCE_ROOT_ENCODE_FAILED";
        case ReplayFencePublishResult::LifecycleRootPublishFailed: return "FENCE_ROOT_PUBLISH_FAILED";
        case ReplayFencePublishResult::LifecycleRootReadbackFailed: return "FENCE_ROOT_READBACK_FAILED";
        case ReplayFencePublishResult::LifecycleRootMissingAfterPublish: return "FENCE_ROOT_READBACK_MISSING";
        case ReplayFencePublishResult::LifecycleRootReadbackMismatch: return "FENCE_ROOT_READBACK_MISMATCH";
        case ReplayFencePublishResult::CompletionPublicationInvalid: return "COMPLETION_PUBLICATION_INVALID";
    }
    return "UNKNOWN";
}

bool DurableEventOutbox::mark_backend_completed(const std::string& canonical_event_key) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_ || faulted_ || compacting_ || canonical_event_key.empty() ||
        canonical_event_key.size() > limits_.maximum_key_bytes) return false;
    std::uint8_t digest[32]{};
    if (!digest_identity(canonical_event_key, digest)) { faulted_ = true; return false; }
    const auto at = find_index(digest);
    if (at >= index_size_ || compare_digest(entry_at(at).identity_digest, digest) != 0) {
        crypto_.secure_zero(digest, sizeof(digest));
        return false;
    }
    crypto_.secure_zero(digest, sizeof(digest));
    auto& event_entry = entry_at(at);
    if (event_entry.ordinal > published_ordinal_) return false;
    std::string stored_key;
    security::Bytes payload;
    const bool exact = decode_record(event_entry.segment, event_entry.offset,
        event_entry.frame_bytes, event_entry.ordinal, nullptr, stored_key, payload) &&
        stored_key == canonical_event_key;
    crypto_.secure_zero(payload.data(), payload.size());
    if (!exact) { faulted_ = true; return false; }
    if (event_entry.completed) return true;

    if (staged_completion_event_ordinal_ != 0) {
        if (staged_completion_event_ordinal_ != event_entry.ordinal) return false;
        std::uint64_t staged_event_ordinal = 0;
        std::string staged_key;
        std::uint8_t staged_digest[32]{};
        const bool staged_valid = decode_completion(staged_completion_offset_,
            staged_completion_bytes_, published_completion_ordinal_ + 1,
            staged_event_ordinal, staged_key, staged_digest) &&
            staged_event_ordinal == event_entry.ordinal && staged_key == canonical_event_key &&
            crypto_.constant_time_equal(staged_digest, staged_completion_digest_,
                                        sizeof(staged_digest));
        crypto_.secure_zero(staged_digest, sizeof(staged_digest));
        if (!staged_valid || !publish_completion_through(
                published_completion_ordinal_ + 1, staged_completion_digest_)) {
            faulted_ = true;
            return false;
        }
        event_entry.completed = true;
        ++completed_count_;
        return true;
    }

    security::Bytes frame;
    const auto completion_ordinal = published_completion_ordinal_ + 1;
    if (!encode_completion(completion_ordinal, event_entry.ordinal,
                           canonical_event_key, frame)) return false;
    if (frame.size() > limits_.filesystem_workspace_bytes ||
        completion_bytes_ > limits_.filesystem_workspace_bytes - frame.size())
        return false;
    if (!storage_.append_completion(frame.data(), frame.size()) ||
        !storage_.sync_completion()) {
        faulted_ = true;
        return false;
    }
    std::uint64_t verified_event_ordinal = 0;
    std::string verified_key;
    std::uint8_t frame_digest[32]{};
    if (!decode_completion(static_cast<std::uint32_t>(completion_bytes_),
            static_cast<std::uint32_t>(frame.size()), completion_ordinal,
            verified_event_ordinal, verified_key, frame_digest) ||
        verified_event_ordinal != event_entry.ordinal || verified_key != canonical_event_key) {
        crypto_.secure_zero(frame_digest, sizeof(frame_digest));
        faulted_ = true;
        return false;
    }
    staged_completion_event_ordinal_ = event_entry.ordinal;
    staged_completion_offset_ = static_cast<std::uint32_t>(completion_bytes_);
    staged_completion_bytes_ = static_cast<std::uint32_t>(frame.size());
    std::copy_n(frame_digest, sizeof(staged_completion_digest_), staged_completion_digest_);
    completion_bytes_ += frame.size();
    future_completion_bytes_ -= event_entry.receipt_bytes;
    const bool published = publish_completion_through(completion_ordinal, frame_digest);
    crypto_.secure_zero(frame_digest, sizeof(frame_digest));
    if (!published) { faulted_ = true; return false; }
    event_entry.completed = true;
    ++completed_count_;
    return true;
}

bool DurableEventOutbox::snapshot_completed(std::uint64_t ordinal) const {
    if (ordinal <= retired_through_ || ordinal > completion_snapshot_boundary_) return false;
    if (body_manifest_) {
        for (std::size_t i = 0; i < index_size_; ++i)
            if (entry_at(i).ordinal == ordinal) return entry_at(i).snapshot_completed;
        return false;
    }
    const auto bit = ordinal - retired_through_ - 1;
    return (completion_snapshot_[bit / 8] & (1U << (bit % 8))) != 0;
}

bool DurableEventOutbox::fold_snapshot_binding(security::Key32& binding,
        std::uint64_t ordinal, const std::string& key, const security::Bytes& payload) {
    // Bind every completed bit to its immutable ordinal, exact EventKey (which
    // carries owner generation) and exact versioned effect payload. Streaming
    // HMAC chaining keeps scratch memory bounded by one event.
    security::Bytes input(40, 0);
    std::copy(binding.begin(), binding.end(), input.begin());
    put_u64(input.data() + 32, ordinal);
    put_u16(input, static_cast<std::uint16_t>(key.size()));
    input.insert(input.end(), key.begin(), key.end());
    input.insert(input.end(), payload.begin(), payload.end());
    security::Key32 next{};
    const bool okay = crypto_.hmac_sha256(lifecycle_key_, input, next);
    crypto_.secure_zero(input.data(), input.size());
    if (okay) binding = next;
    crypto_.secure_zero(next.data(), next.size());
    return okay;
}

bool DurableEventOutbox::complete_pending_completion_reclaim() {
    if (!completion_reset_pending_) return true;
    // The authenticated snapshot is already authoritative. A crash at any step
    // below restarts this same transaction before accepting further receipts.
    if (body_manifest_ || independent_completion_generation_) completion_generation_ = lifecycle_generation_;
    std::uint8_t empty_digest[32]{};
    security::Bytes empty_head;
    if (!encode_completion_publication(0, empty_digest, empty_head) ||
        !storage_.publish_completion_publication(empty_head) ||
        !reset_completion_stream()) return false;
    completion_publication_bytes_=empty_head.size();
    completion_reset_pending_ = false;
    security::Bytes root, observed;
    bool found = false;
    if (lifecycle_generation_ == std::numeric_limits<std::uint64_t>::max() ||
        !encode_lifecycle_root(lifecycle_generation_ + 1, retired_through_,
            lifecycle_checkpoint_boundary_, lifecycle_report_generation_,
            lifecycle_report_digest_, lifecycle_publication_ordinal_,
            lifecycle_publication_digest_, false, root) ||
        !storage_.publish_lifecycle_root(root) ||
        !storage_.read_lifecycle_root(observed, found) || !found || observed != root) {
        completion_reset_pending_ = true;
        return false;
    }
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    ESP_LOGI("gs_outbox", "GS117_DEV_NATIVE_LIFECYCLE_WRITE stage=completion_reset_final old_generation=%llu new_generation=%llu body_manifest=%u completion_generation=%llu",
        static_cast<unsigned long long>(lifecycle_generation_),
        static_cast<unsigned long long>(lifecycle_generation_ + 1U),
        static_cast<unsigned>(body_manifest_), static_cast<unsigned long long>(completion_generation_));
#endif
    ++lifecycle_generation_;
    completion_bytes_ = 0;
    published_completion_ordinal_ = 0;
    next_completion_ordinal_ = 1;
    return true;
}

ReclaimResult DurableEventOutbox::reclaim_completion_metadata(
        const RetirementAuthorization& authorization) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_ || faulted_ || compacting_) return ReclaimResult::RestartRequired;
    if (completion_bytes_ == 0) return ReclaimResult::NoRecords;
    if (staged_completion_event_ordinal_ != 0) return ReclaimResult::RestartRequired;
    // Revalidate the authoritative receipt stream before replacing it. Detected
    // corruption must not disappear merely because a RAM completion bit survived.
    const auto recovery = recover();
    if (recovery != OutboxRecovery::Ready)
        return recovery == OutboxRecovery::StorageFailure ? ReclaimResult::StorageFailure
                                                         : ReclaimResult::IntegrityFailure;
    if (authorization.checkpoint_boundary < published_ordinal_ ||
        authorization.checkpoint_boundary < lifecycle_checkpoint_boundary_)
        return ReclaimResult::CheckpointBehind;
    if (authorization.authenticated_report_generation == 0 ||
        (replay_fence_epoch_ != 0 &&
         (authorization.authenticated_report_generation != lifecycle_report_generation_ ||
          authorization.authenticated_report_digest != lifecycle_report_digest_)) ||
        authorization.authenticated_report_generation < lifecycle_report_generation_ ||
        (authorization.authenticated_report_generation == lifecycle_report_generation_ &&
         authorization.authenticated_report_digest != lifecycle_report_digest_) ||
        std::all_of(authorization.authenticated_report_digest.begin(),
                    authorization.authenticated_report_digest.end(),
                    [](std::uint8_t b) { return b == 0; }) || !authorization.node_retired)
        return ReclaimResult::InvalidAuthorization;
    const auto bits = body_manifest_ ? index_size_ : published_ordinal_ - retired_through_;
    const auto bytes = bits / 8 + (bits % 8 != 0);
    const auto snapshot_header = body_manifest_ ? kBodyHeaderBytes + limits_.segment_count * 4U : independent_completion_generation_
        ? kIndependentCompletionHeaderBytes : replay_fence_epoch_ != 0
        ? kReplayFenceSnapshotHeaderBytes : kSnapshotHeaderBytes;
    if ((!body_manifest_ && bytes == 0) || bytes > kLifecycleMaximumBytes - snapshot_header - 32 ||
        lifecycle_generation_ > std::numeric_limits<std::uint64_t>::max() - 2)
        return ReclaimResult::InvalidAuthorization;
    for (std::size_t i = 0; i < index_size_; ++i)
        if (entry_at(i).ordinal > published_ordinal_) return ReclaimResult::RestartRequired;

    struct SnapshotContext {
        DurableEventOutbox* outbox;
        const RetirementAuthorization* authorization;
        security::Bytes bitmap;
        security::Key32 binding{};
        std::size_t completed{0};
        bool missing_proof{false};
        std::uint64_t position{0};
    } state{this, &authorization, security::Bytes(static_cast<std::size_t>(bytes), 0), {}, 0, false};
    const auto collect = [](void* opaque, std::uint64_t ordinal,
            const std::string& key, const security::Bytes& payload) -> bool {
        auto& state = *static_cast<SnapshotContext*>(opaque);
        bool completed = false;
        if (!state.outbox->backend_completed(key, completed)) return false;
        const auto position = state.position++;
        if (!completed) return true;
        // Previously published snapshot bits retain their original report proof.
        // Newly substituted receipts must have exact authenticated Node proof.
        if (!state.outbox->snapshot_completed(ordinal) &&
            !state.authorization->node_retired(state.authorization->context, ordinal, key, payload)) {
            state.missing_proof = true;
            return false;
        }
        const auto bit = state.outbox->body_manifest_ ? position : ordinal - state.outbox->retired_through_ - 1;
        state.bitmap[bit / 8] |= static_cast<std::uint8_t>(1U << (bit % 8));
        ++state.completed;
        return state.outbox->fold_snapshot_binding(state.binding, ordinal, key, payload);
    };
    if (!for_each(collect, &state) || state.completed != completed_count_)
        return state.missing_proof ? ReclaimResult::MissingNodeRetirementProof
                                   : ReclaimResult::IntegrityFailure;
    security::Bytes publication;
    bool found = false;
    std::uint64_t ordinal = 0;
    std::uint8_t digest[32]{};
    if (!storage_.read_publication(publication, found)) return ReclaimResult::StorageFailure;
    if (!found || !decode_publication(publication, ordinal, digest) || ordinal != published_ordinal_)
        return ReclaimResult::IntegrityFailure;

    snapshot_records_ = state.position;
    completion_snapshot_ = std::move(state.bitmap);
    completion_snapshot_binding_ = state.binding;
    completion_snapshot_boundary_ = published_ordinal_;
    completion_reset_pending_ = true;
    if (independent_completion_generation_) completion_generation_ = lifecycle_generation_ + 1U;
    security::Bytes root, observed;
    if (!encode_lifecycle_root(lifecycle_generation_ + 1, retired_through_,
            authorization.checkpoint_boundary, authorization.authenticated_report_generation,
            authorization.authenticated_report_digest, ordinal, digest, false, root) ||
        !storage_.publish_lifecycle_root(root) ||
        !storage_.read_lifecycle_root(observed, found) || !found || observed != root) {
        // Publication may have reached flash even if the adapter reports failure.
        faulted_ = true;
        return ReclaimResult::RestartRequired;
    }
    ++lifecycle_generation_;
    lifecycle_checkpoint_boundary_ = authorization.checkpoint_boundary;
    lifecycle_report_generation_ = authorization.authenticated_report_generation;
    lifecycle_report_digest_ = authorization.authenticated_report_digest;
    lifecycle_publication_ordinal_ = ordinal;
    std::copy_n(digest, 32, lifecycle_publication_digest_);
    if (!complete_pending_completion_reclaim()) {
        faulted_ = true;
        return ReclaimResult::RestartRequired;
    }
    return ReclaimResult::Reclaimed;
}

bool DurableEventOutbox::fold_body_binding(security::Key32& binding,
        std::uint16_t logical, std::uint32_t offset, const security::Bytes& frame) {
    security::Bytes input(38, 0);
    std::copy(binding.begin(), binding.end(), input.begin());
    input[32] = static_cast<std::uint8_t>(logical >> 8);
    input[33] = static_cast<std::uint8_t>(logical);
    put_u32(input.data() + 34, offset);
    input.insert(input.end(), frame.begin(), frame.end());
    security::Key32 next{};
    const bool okay = crypto_.hmac_sha256(lifecycle_key_, input, next);
    crypto_.secure_zero(input.data(), input.size());
    if (okay) binding = next;
    crypto_.secure_zero(next.data(), next.size());
    return okay;
}

bool DurableEventOutbox::cleanup_inactive_body_bank() {
    if (!limits_.body_retirement_enabled) return true;
    if (limits_.segment_count > kMaximumBodySegments) return false;
    const auto inactive = static_cast<std::uint16_t>((1U - body_bank_) * limits_.segment_count);
    for (std::uint16_t i = 0; i < limits_.segment_count; ++i)
        if (!storage_.remove_segment(static_cast<std::uint16_t>(inactive + i))) return false;
    return true;
}

ReclaimResult DurableEventOutbox::compact_event_bodies(
        const RetirementAuthorization& authorization, BodyCompactionStats& stats,
        std::uint32_t safety_reserve_bytes) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    stats = {};
    if (!initialized_ || faulted_ || compacting_) return ReclaimResult::RestartRequired;
    if (!limits_.body_retirement_enabled || !authorization.post_sync_retention_satisfied)
        return ReclaimResult::DisabledByRetentionGate;
    if (limits_.segment_count > kMaximumBodySegments || !authorization.node_retired ||
        !authorization.authority_current || !authorization.authority_current(authorization.context))
        return ReclaimResult::InvalidAuthorization;
    // Reconstruct from durable receipt and event heads. RAM flags never replace
    // authenticated completion evidence, and a staged append cannot be collected.
    const auto recovered = recover();
    if (recovered != OutboxRecovery::Ready && recovered != OutboxRecovery::Empty)
        return recovered == OutboxRecovery::StorageFailure ? ReclaimResult::StorageFailure
                                                           : ReclaimResult::IntegrityFailure;
    const bool semantic = authorization.semantic_local_completed != nullptr;
    if (semantic && (!limits_.semantic_retirement_enabled || replay_fence_epoch_ == 0 || retired_through_ != 0 ||
        (body_manifest_ && !semantic_body_manifest_) ||
        std::all_of(authorization.semantic_checkpoint_digest.begin(),authorization.semantic_checkpoint_digest.end(),
                    [](std::uint8_t b){return b==0;}))) return ReclaimResult::InvalidAuthorization;
    if (!semantic && semantic_body_manifest_) return ReclaimResult::InvalidAuthorization;
    if (index_size_ == 0) return ReclaimResult::NoRecords;
    if (next_ordinal_ != published_ordinal_ + 1 || staged_completion_event_ordinal_ != 0)
        return ReclaimResult::RestartRequired;
    if (authorization.checkpoint_boundary < published_ordinal_ ||
        authorization.checkpoint_boundary < lifecycle_checkpoint_boundary_)
        return ReclaimResult::CheckpointBehind;
    if (authorization.authenticated_report_generation == 0 ||
        (replay_fence_epoch_ != 0 &&
         (authorization.authenticated_report_generation != lifecycle_report_generation_ ||
          authorization.authenticated_report_digest != lifecycle_report_digest_)) ||
        authorization.authenticated_report_generation < lifecycle_report_generation_ ||
        (authorization.authenticated_report_generation == lifecycle_report_generation_ &&
         authorization.authenticated_report_digest != lifecycle_report_digest_) ||
        std::all_of(authorization.authenticated_report_digest.begin(),
                    authorization.authenticated_report_digest.end(), [](std::uint8_t b) { return b == 0; }) ||
        lifecycle_generation_ > std::numeric_limits<std::uint64_t>::max() - 2)
        return ReclaimResult::InvalidAuthorization;

    // This is a synchronous operation in the Hub's serialized storage owner.
    // Refuse reentrant mutation from callbacks; no heap-sized ledger is copied.
    struct WriterGuard {
        bool& busy;
        explicit WriterGuard(bool& value) : busy(value) { busy = true; }
        ~WriterGuard() { busy = false; }
    } guard(compacting_);
    security::Bytes original_root, original_head, original_completion_head;
    bool root_found = false, head_found = false, completion_head_found = false;
    if (!storage_.read_lifecycle_root(original_root, root_found) ||
        !storage_.read_publication(original_head, head_found) || !head_found ||
        !storage_.read_completion_publication(original_completion_head, completion_head_found))
        return ReclaimResult::StorageFailure;

    struct Pass {
        DurableEventOutbox* outbox;
        const RetirementAuthorization* authorization;
        BodyCompactionStats stats{};
        security::Key32 source_binding{}, body_binding{}, completion_binding{};
        std::array<std::uint32_t, kMaximumBodySegments> sizes{};
        security::Bytes bitmap{};
        Pass(DurableEventOutbox* box, const RetirementAuthorization* auth) : outbox(box), authorization(auth) {}
        std::uint16_t segment{0};
        std::uint32_t offset{0};
        std::uint8_t bank{0};
        bool copy{false};
    };
    const auto candidate_bank = static_cast<std::uint8_t>(1U - body_bank_);
    const auto visit = [](void* opaque, std::uint64_t ordinal,
                          const std::string& key, const security::Bytes& payload) -> bool {
        auto& pass = *static_cast<Pass*>(opaque);
        auto& outbox = *pass.outbox;
        if (!pass.authorization->authority_current(pass.authorization->context)) return false;
        std::uint8_t digest[32]{};
        if (!outbox.digest_identity(key, digest)) return false;
        const auto at = outbox.find_index(digest);
        if (at >= outbox.index_size_ || compare_digest(outbox.entry_at(at).identity_digest, digest) != 0)
            return false;
        const auto& entry = outbox.entry_at(at);
        if (entry.ordinal != ordinal) return false;
        security::Bytes frame(entry.frame_bytes);
        std::size_t actual = 0;
        if (!outbox.storage_.read(entry.segment, entry.offset, frame.data(), frame.size(), actual) ||
            actual != frame.size()) return false;
        ++pass.stats.classification_frame_reads;
        const bool semantic = pass.authorization->semantic_local_completed != nullptr;
        // A semantic manifest removes only source bodies without raw receipts.
        // Previously completed bodies stay selected, preserving receipt meaning.
        const bool completed = semantic ? (!entry.completed &&
            pass.authorization->semantic_local_completed(pass.authorization->context,ordinal,key,payload))
            : entry.completed;
        const bool retire = completed && ordinal <= pass.authorization->checkpoint_boundary &&
            pass.authorization->node_retired(pass.authorization->context, ordinal, key, payload);
        // Bind all source bytes, completion state and eligibility decisions.
        // A proof or source change during copy cannot silently remove a body.
        security::Bytes classified = frame;
        classified.push_back(entry.completed ? 1 : 0);
        classified.push_back(retire ? 1 : 0);
        if (!outbox.fold_body_binding(pass.source_binding, entry.segment, entry.offset, classified))
            return false;
        pass.stats.original_body_bytes += frame.size();
        if (retire) { ++pass.stats.retired_records; return true; }
        if (frame.size() > outbox.limits_.segment_bytes - pass.offset) {
            ++pass.segment;
            pass.offset = 0;
        }
        if (pass.segment >= outbox.limits_.segment_count) return false;
        const auto bit = pass.stats.retained_records++;
        if (bit % 8 == 0) {
            if (pass.bitmap.size() >= kLifecycleMaximumBytes - kBodyHeaderBytes -
                    outbox.limits_.segment_count * 4U - 32) return false;
            pass.bitmap.push_back(0);
        }
        if (entry.completed) {
            pass.bitmap[bit / 8] |= static_cast<std::uint8_t>(1U << (bit % 8));
            if (!outbox.fold_snapshot_binding(pass.completion_binding, ordinal, key, payload)) return false;
        }
        if (!outbox.fold_body_binding(pass.body_binding, pass.segment, pass.offset, frame)) return false;
        if (pass.copy) {
            const auto physical = static_cast<std::uint16_t>(pass.bank * outbox.limits_.segment_count + pass.segment);
            // Copy ciphertext unchanged: no new encryption with an old nonce.
            if (!outbox.storage_.append(physical, frame.data(), frame.size())) return false;
        }
        pass.offset += static_cast<std::uint32_t>(frame.size());
        pass.sizes[pass.segment] = pass.offset;
        pass.stats.retained_body_bytes += frame.size();
        return true;
    };
    Pass planned{this, &authorization};
    if (!for_each(visit, &planned)) return ReclaimResult::IntegrityFailure;
    stats = planned.stats;
    if (stats.retired_records == 0) return ReclaimResult::NoRecords;
    const auto root_bytes = kBodyHeaderBytes + limits_.segment_count * 4U + planned.bitmap.size() + 32 + (semantic ? 32U : 0U);
    stats.manifest_bytes=root_bytes;
    if (root_bytes > kLifecycleMaximumBytes) return ReclaimResult::InsufficientWorkspace;
    // Two root writes plus rounded file blocks and explicit caller reserve.
    // LittleFS reports block occupancy; POSIX tests measure st_blocks separately.
    stats.temporary_required_bytes = 2U * kLifecycleMaximumBytes;
    for (std::size_t i = 0; i < limits_.segment_count; ++i)
        if (planned.sizes[i] != 0)
            stats.temporary_required_bytes += ((planned.sizes[i] + 4095ULL) / 4096ULL) * 4096ULL;
    std::uint64_t total = 0, used = 0;
    const auto reserve = std::max(safety_reserve_bytes, limits_.protected_capacity_bytes);
    if (!storage_.filesystem_usage(total, used) || used > total ||
        reserve > total - used ||
        stats.temporary_required_bytes > total - used - reserve)
        return ReclaimResult::InsufficientWorkspace;
    if (lifecycle_capacity_ && !lifecycle_capacity_->permits(total, used,
            stats.temporary_required_bytes, false, 0, 0, true))
        return ReclaimResult::InsufficientWorkspace;
    if (!cleanup_inactive_body_bank()) return ReclaimResult::StorageFailure;

    Pass copied{this, &authorization};
    copied.copy = true;
    copied.bank = candidate_bank;
    if (!for_each(visit, &copied)) { faulted_ = true; return ReclaimResult::RestartRequired; }
    for (std::uint16_t i = 0; i < limits_.segment_count; ++i) {
        if (copied.sizes[i] != 0 &&
            !storage_.sync(static_cast<std::uint16_t>(candidate_bank * limits_.segment_count + i))) {
            faulted_ = true; return ReclaimResult::RestartRequired;
        }
    }
    // Revisit the complete source and reclassify with current authority. Verify
    // candidate ciphertext, sizes and AEAD against the original retained frames.
    Pass verified{this, &authorization};
    if (!for_each(visit, &verified) || planned.source_binding != copied.source_binding ||
        planned.source_binding != verified.source_binding || planned.body_binding != copied.body_binding ||
        planned.body_binding != verified.body_binding || planned.sizes != copied.sizes ||
        planned.bitmap != copied.bitmap || planned.completion_binding != copied.completion_binding) {
        faulted_ = true; return ReclaimResult::RestartRequired;
    }
    security::Key32 candidate_binding{};
    std::uint64_t candidate_records = 0;
    for (std::uint16_t i = 0; i < limits_.segment_count; ++i) {
        const auto physical = static_cast<std::uint16_t>(candidate_bank * limits_.segment_count + i);
        bool exists = false;
        std::uint32_t bytes = 0;
        if (!storage_.segment_size(physical, exists, bytes) || bytes != planned.sizes[i] ||
            exists != (bytes != 0)) { faulted_ = true; return ReclaimResult::RestartRequired; }
        std::uint32_t offset = 0;
        while (offset < bytes) {
            std::array<std::uint8_t, kPrefixBytes> prefix{};
            std::size_t actual = 0;
            if (!storage_.read(physical, offset, prefix.data(), prefix.size(), actual) || actual != prefix.size()) {
                faulted_ = true; return ReclaimResult::RestartRequired;
            }
            const auto length = static_cast<std::uint64_t>(get_u32(prefix.data() + 16)) + kFrameOverheadBytes;
            if (length > bytes - offset || length < kMinimumFrameBytes) {
                faulted_ = true; return ReclaimResult::RestartRequired;
            }
            security::Bytes frame(static_cast<std::size_t>(length)), payload;
            std::string key;
            if (!storage_.read(physical, offset, frame.data(), frame.size(), actual) || actual != frame.size() ||
                !decode_record(physical, offset, static_cast<std::uint32_t>(length),
                    get_u64(prefix.data() + 8), nullptr, key, payload) ||
                !fold_body_binding(candidate_binding, i, offset, frame)) {
                faulted_ = true; return ReclaimResult::RestartRequired;
            }
            crypto_.secure_zero(payload.data(), payload.size());
            offset += static_cast<std::uint32_t>(length);
            ++candidate_records;
        }
    }
    security::Bytes observed;
    bool found = false;
    if (candidate_binding != planned.body_binding || candidate_records != stats.retained_records ||
        !authorization.authority_current(authorization.context) ||
        !storage_.read_lifecycle_root(observed, found) || found != root_found || observed != original_root ||
        !storage_.read_publication(observed, found) || !found || observed != original_head ||
        !storage_.read_completion_publication(observed, found) || found != completion_head_found ||
        observed != original_completion_head) {
        faulted_ = true; return ReclaimResult::RestartRequired;
    }
    std::uint64_t ordinal = 0;
    std::uint8_t publication_digest[32]{};
    if (!decode_publication(original_head, ordinal, publication_digest) || ordinal != published_ordinal_) {
        faulted_ = true; return ReclaimResult::RestartRequired;
    }
    const bool had_semantic_manifest = semantic_body_manifest_;
    body_manifest_ = true;
    semantic_body_manifest_=semantic;
    if (semantic && !had_semantic_manifest)
        semantic_checkpoint_digest_=authorization.semantic_checkpoint_digest;
    stats.classification_frame_reads+=copied.stats.classification_frame_reads+verified.stats.classification_frame_reads;
    independent_completion_generation_ = false;
    body_bank_ = candidate_bank;
    body_boundary_ = published_ordinal_;
    body_records_ = stats.retained_records;
    body_binding_ = planned.body_binding;
    body_sizes_ = planned.sizes;
    snapshot_records_ = stats.retained_records;
    completion_snapshot_ = std::move(planned.bitmap);
    completion_snapshot_binding_ = planned.completion_binding;
    completion_snapshot_boundary_ = published_ordinal_;
    completion_reset_pending_ = true;
    completion_generation_ = lifecycle_generation_ + 1;
    security::Bytes root;
    if (!encode_lifecycle_root(lifecycle_generation_ + 1, retired_through_,
            authorization.checkpoint_boundary, authorization.authenticated_report_generation,
            authorization.authenticated_report_digest, ordinal, publication_digest, false, root) ||
        !storage_.publish_lifecycle_root(root) ||
        !storage_.read_lifecycle_root(observed, found) || !found || observed != root) {
        // A failed return may follow a durable rename. Recover before mutation.
        faulted_ = true; return ReclaimResult::RestartRequired;
    }
    // Recovery verifies the selected candidate before receipt reset and unlink.
    compacting_ = false;
    const auto result = recover();
    if (result != OutboxRecovery::Ready && result != OutboxRecovery::Empty)
        return ReclaimResult::RestartRequired;
    return ReclaimResult::Reclaimed;
}

ReclaimResult DurableEventOutbox::reclaim_completed_history(
        const RetirementAuthorization& authorization) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_ || faulted_ || compacting_) return ReclaimResult::RestartRequired;
    if (body_manifest_ || authorization.semantic_local_completed) {
        BodyCompactionStats stats;
        return compact_event_bodies(authorization, stats);
    }
    if (!limits_.body_retirement_enabled || !authorization.post_sync_retention_satisfied)
        return ReclaimResult::DisabledByRetentionGate;
    if (index_size_ == 0 || published_ordinal_ <= retired_through_)
        return ReclaimResult::NoRecords;
    if (authorization.checkpoint_boundary < published_ordinal_ ||
        authorization.checkpoint_boundary < lifecycle_checkpoint_boundary_)
        return ReclaimResult::CheckpointBehind;
    if (authorization.authenticated_report_generation == 0 ||
        (replay_fence_epoch_ != 0 &&
         (authorization.authenticated_report_generation != lifecycle_report_generation_ ||
          authorization.authenticated_report_digest != lifecycle_report_digest_)) ||
        authorization.authenticated_report_generation < lifecycle_report_generation_ ||
        (authorization.authenticated_report_generation == lifecycle_report_generation_ &&
         authorization.authenticated_report_digest != lifecycle_report_digest_) ||
        std::all_of(authorization.authenticated_report_digest.begin(),
                    authorization.authenticated_report_digest.end(),
                    [](std::uint8_t b) { return b == 0; }) ||
        authorization.node_retired == nullptr)
        return ReclaimResult::InvalidAuthorization;

    for (std::size_t i = 0; i < index_size_; ++i) {
        const auto& entry = entry_at(i);
        if (entry.ordinal > published_ordinal_) return ReclaimResult::IntegrityFailure;
        if (!entry.completed) return ReclaimResult::PendingBackendCompletion;
    }
    struct ProofContext {
        const RetirementAuthorization* authorization;
        std::uint64_t visited{0};
        bool valid{true};
    } proof{&authorization};
    const auto check_proof = [](void* opaque, std::uint64_t ordinal,
            const std::string& key, const security::Bytes& payload) -> bool {
        auto& state = *static_cast<ProofContext*>(opaque);
        ++state.visited;
        if (!state.authorization->node_retired(state.authorization->context,
                                                ordinal, key, payload)) {
            state.valid = false;
            return false;
        }
        return true;
    };
    if (!for_each(check_proof, &proof))
        return proof.valid ? ReclaimResult::IntegrityFailure
                           : ReclaimResult::MissingNodeRetirementProof;
    if (!proof.valid || proof.visited != index_size_)
        return proof.valid ? ReclaimResult::IntegrityFailure
                           : ReclaimResult::MissingNodeRetirementProof;

    security::Bytes publication;
    bool publication_found = false;
    std::uint64_t publication_ordinal = 0;
    std::uint8_t publication_digest[32]{};
    if (!storage_.read_publication(publication, publication_found))
        return ReclaimResult::StorageFailure;
    if (!publication_found || !decode_publication(publication, publication_ordinal,
                                                   publication_digest) ||
        publication_ordinal != published_ordinal_) {
        crypto_.secure_zero(publication_digest, sizeof(publication_digest));
        return ReclaimResult::IntegrityFailure;
    }
    if (lifecycle_generation_ == std::numeric_limits<std::uint64_t>::max()) {
        crypto_.secure_zero(publication_digest, sizeof(publication_digest));
        return ReclaimResult::InvalidAuthorization;
    }
    security::Bytes root;
    const auto next_generation = lifecycle_generation_ + 1U;
    if (!encode_lifecycle_root(next_generation, published_ordinal_,
            authorization.checkpoint_boundary,
            authorization.authenticated_report_generation,
            authorization.authenticated_report_digest, publication_ordinal,
            publication_digest, true, root) || !storage_.publish_lifecycle_root(root)) {
        crypto_.secure_zero(publication_digest, sizeof(publication_digest));
        return ReclaimResult::StorageFailure;
    }
    security::Bytes verified_root;
    bool found = false;
    std::uint64_t generation = 0, retired = 0, boundary = 0, report_generation = 0,
                  root_publication = 0;
    security::Key32 report_digest{};
    std::uint8_t root_publication_digest[32]{};
    bool pending = false;
    const bool published = storage_.read_lifecycle_root(verified_root, found) && found &&
        verified_root == root && decode_lifecycle_root(verified_root, generation, retired,
            boundary, report_generation, report_digest, root_publication,
            root_publication_digest, pending) && generation == next_generation &&
        retired == published_ordinal_ && boundary == authorization.checkpoint_boundary &&
        report_generation == authorization.authenticated_report_generation &&
        report_digest == authorization.authenticated_report_digest && pending &&
        root_publication == publication_ordinal &&
        crypto_.constant_time_equal(root_publication_digest, publication_digest,
                                    sizeof(publication_digest));
    if (published)
        std::copy_n(root_publication_digest, sizeof(lifecycle_publication_digest_),
                    lifecycle_publication_digest_);
    crypto_.secure_zero(report_digest.data(), report_digest.size());
    crypto_.secure_zero(root_publication_digest, sizeof(root_publication_digest));
    crypto_.secure_zero(publication_digest, sizeof(publication_digest));
    if (!published) {
        faulted_ = true;
        return ReclaimResult::RestartRequired;
    }
    lifecycle_generation_ = generation;
    retired_through_ = retired;
    lifecycle_checkpoint_boundary_ = boundary;
    lifecycle_report_generation_ = report_generation;
    lifecycle_report_digest_ = authorization.authenticated_report_digest;
    lifecycle_publication_ordinal_ = root_publication;
    lifecycle_reset_pending_ = true;
    completion_snapshot_.clear();
    completion_snapshot_boundary_ = 0;
    completion_reset_pending_ = false;
    independent_completion_generation_ = false;
    if (!complete_pending_reclaim()) {
        faulted_ = true;
        return ReclaimResult::RestartRequired;
    }
    clear_index();
    committed_frame_bytes_ = 0;
    capacity_budget_used_bytes_ = 0;
    append_segment_ = 0;
    append_offset_ = 0;
    next_ordinal_ = published_ordinal_ + 1U;
    has_records_ = false;
    completed_count_ = 0;
    completion_bytes_ = 0;
    next_completion_ordinal_ = 1;
    published_completion_ordinal_ = 0;
    staged_completion_event_ordinal_ = 0;
    staged_completion_offset_ = 0;
    staged_completion_bytes_ = 0;
    crypto_.secure_zero(staged_completion_digest_, sizeof(staged_completion_digest_));
    return ReclaimResult::Reclaimed;
}

bool DurableEventOutbox::for_each_pending(RecordVisitor visitor, void* context) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!healthy() || visitor == nullptr) return false;
    std::vector<IndexEntry> pending;
    for (std::size_t i = 0; i < index_size_; ++i) {
        const auto& entry = entry_at(i);
        if (!entry.completed && entry.ordinal <= published_ordinal_)
            pending.push_back(entry);
    }
    std::sort(pending.begin(), pending.end(), [](const auto& left, const auto& right) {
        return left.ordinal < right.ordinal;
    });
    for (const auto& entry : pending) {
        std::string key;
        security::Bytes payload;
        const bool ok = decode_record(entry.segment, entry.offset, entry.frame_bytes,
                                      entry.ordinal, nullptr, key, payload) &&
                        visitor(context, entry.ordinal, key, payload);
        crypto_.secure_zero(payload.data(), payload.size());
        if (!ok) return false;
    }
    return true;
}

bool DurableEventOutbox::for_each(RecordVisitor visitor, void* context) {
    auto lifecycle_lock = lock_lifecycle();
    const std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_ || faulted_ || visitor == nullptr) return false;
    return visit_selected_records(visitor, context);
}

// Private iterator: normal callers keep the healthy gate; candidate preparation
// uses it only after the complete read-only scan while holding the owner lock.
bool DurableEventOutbox::visit_selected_records(RecordVisitor visitor, void* context) {
    std::uint64_t ordinal = retired_through_ + 1U;
    for (std::uint16_t segment = 0; segment < limits_.segment_count; ++segment) {
        bool exists = false;
        std::uint32_t bytes = 0;
        if (!storage_.segment_size(physical_segment(segment), exists, bytes)) return false;
        if (!exists) break;
        std::uint32_t offset = 0;
        bool partial_tail = false;
        while (offset < bytes) {
            if (bytes - offset < kPrefixBytes) {
                partial_tail = true;
                break;
            }
            std::array<std::uint8_t, kPrefixBytes> prefix{};
            std::size_t actual = 0;
            if (!storage_.read(physical_segment(segment), offset, prefix.data(), prefix.size(), actual) ||
                actual != prefix.size()) return false;
            const auto record_ordinal = get_u64(prefix.data() + 8);
            if (body_manifest_ && offset < body_sizes_[segment]) {
                if (record_ordinal < ordinal || record_ordinal > body_boundary_) return false;
                ordinal = record_ordinal;
            } else {
                if (body_manifest_) ordinal = std::max(ordinal, body_boundary_ + 1);
                if (record_ordinal != ordinal) return false;
            }
            const auto plain_bytes = get_u32(prefix.data() + 16);
            const std::uint64_t frame_size_wide = plain_bytes + kFrameOverheadBytes;
            if (frame_size_wide > bytes - offset) {
                partial_tail = true;
                break;
            }
            const auto frame_size = static_cast<std::uint32_t>(frame_size_wide);
            std::string key;
            security::Bytes payload;
            if (ordinal > published_ordinal_) return true;
            if (!decode_record(physical_segment(segment), offset, frame_size, ordinal, nullptr, key, payload) ||
                !visitor(context, ordinal, key, payload)) {
                crypto_.secure_zero(payload.data(), payload.size());
                return false;
            }
            crypto_.secure_zero(payload.data(), payload.size());
            offset += frame_size;
            ++ordinal;
        }
        (void)partial_tail;  // Recovery already proved this is only an uncommitted tail.
    }
    if (body_manifest_) ordinal = std::max(ordinal, body_boundary_ + 1);
    return ordinal == published_ordinal_ + 1;
}

}  // namespace gs::hub::storage
