#pragma once
#include "storage/lifecycle_capacity.hpp"

#include "firmware/common/security/commissioning_crypto.hpp"
#include "storage/durable_transition.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#ifndef ESP_PLATFORM
#include <vector>
#include <utility>
#endif

namespace gs::hub::storage {

class RuntimeStateFiles;

enum class AdmissionClass : std::uint8_t { Ordinary, Protected };

enum class OutboxAdmission : std::uint8_t {
    Committed,
    Duplicate,
    ReserveProtected,
    CapacityExhausted,
    IdentityConflict,
    InvalidRecord,
    IndexMemoryUnavailable,
    StorageFailure,
    MetadataPublicationFailure,
    IntegrityFailure,
    RestartRequired,
    UnsupportedConfiguration,
};

// Optional local diagnostic for non-mutating admission preflight. It does not
// change durable record or wire protocol semantics.
enum class OutboxAdmissionRefusal : std::uint8_t {
    Ready,
    InvalidOrUnavailable,
    IdentityDigest,
    IdentityConflict,
    PendingOrdinal,
    ProtectedBodyReserve,
    BodyCapacity,
    ReceiptCapacity,
    IndexMemory,
    FilesystemUsage,
    SharedLifecycleCapacity,
    FilesystemWorkspace
};

enum class OutboxRecovery : std::uint8_t {
    Ready,
    Empty,
    UnsupportedConfiguration,
    StorageFailure,
    IntegrityFailure,
    IndexMemoryUnavailable,
};

enum class IdentityLookup : std::uint8_t { Found, Staged, Missing, IntegrityFailure };

// Stable, sanitized result categories for the authenticated Node retirement
// replay-fence publication path. These are diagnostics only; callers that
// need the historical bool contract can continue using publish_replay_fence.
enum class ReplayFencePublishResult : std::uint8_t {
    Published,
    AlreadyPublished,
    NotInitialized,
    OutboxFaulted,
    MutationInProgress,
    InvalidEpoch,
    InvalidReference,
    CheckpointBeyondPublished,
    StaleReferenceGeneration,
    ConflictingReferenceGeneration,
    LifecycleGenerationExhausted,
    PublicationReadFailed,
    PublicationMalformed,
    PublicationOrdinalMismatch,
    PublicationMissingForRecords,
    LifecycleRootEncodeFailed,
    LifecycleRootPublishFailed,
    LifecycleRootReadbackFailed,
    LifecycleRootMissingAfterPublish,
    LifecycleRootReadbackMismatch,
    CompletionPublicationInvalid
};

const char* replay_fence_publish_result_name(ReplayFencePublishResult result);

// SegmentStore owns the block/filesystem adapter. Append is allowed to leave a
// torn tail when it returns false; the outbox never ACKs that operation and
// requires recovery before another admission. sync() is the durability barrier.
class SegmentStore {
public:
    virtual ~SegmentStore() = default;
    virtual std::uint64_t partition_capacity_bytes() const = 0;
    virtual bool segment_size(std::uint16_t segment, bool& exists,
                              std::uint32_t& bytes) = 0;
    virtual bool read(std::uint16_t segment, std::uint32_t offset,
                      std::uint8_t* output, std::size_t requested,
                      std::size_t& actual) = 0;
    // A logical recovery read satisfied by already-read ciphertext. Target
    // providers retain their existing cooperative read cadence at this boundary.
    virtual void recovery_cached_read() {}
    virtual bool append(std::uint16_t segment, const std::uint8_t* data,
                        std::size_t length) = 0;
    virtual bool sync(std::uint16_t segment) = 0;
    // One atomically replaced, authenticated publication marker anchors the
    // latest committed ordinal to its exact encrypted record. A missing marker
    // beside any record is recovery uncertainty and must fail closed.
    virtual bool read_publication(security::Bytes& marker, bool& found) = 0;
    virtual bool publish_publication(const security::Bytes& marker) = 0;
    // Authenticated lifecycle root. It is published before reclaiming data and
    // records the external retirement proof digest and checkpoint boundary.
    virtual bool read_lifecycle_root(security::Bytes& marker, bool& found) = 0;
    virtual bool publish_lifecycle_root(const security::Bytes& marker) = 0;
    virtual bool remove_segment(std::uint16_t segment) = 0;
    // Real filesystem occupancy, including identities, checkpoints and metadata.
    // Unsupported adapters safely refuse compaction.
    virtual bool filesystem_usage(std::uint64_t& total, std::uint64_t& used) {
        total = used = 0; return false;
    }
    // Backend completion is a second append-only stream in the same filesystem.
    // Its own authenticated head makes a torn receipt invisible until published.
    virtual bool completion_size(bool& exists, std::uint32_t& bytes) = 0;
    virtual bool read_completion(std::uint32_t offset, std::uint8_t* output,
                                 std::size_t requested, std::size_t& actual) = 0;
    virtual bool append_completion(const std::uint8_t* data, std::size_t length) = 0;
    virtual bool sync_completion() = 0;
    virtual bool truncate_completion(std::uint32_t bytes) = 0;
    virtual bool read_completion_publication(security::Bytes& marker, bool& found) = 0;
    virtual bool publish_completion_publication(const security::Bytes& marker) = 0;
};

struct RetirementAuthorization {
    std::uint64_t checkpoint_boundary{0};
    std::uint64_t authenticated_report_generation{0};
    security::Key32 authenticated_report_digest{};
    // This gate is deliberately explicit. Firmware leaves it false until the
    // post-sync retention policy is approved and physically qualified.
    bool post_sync_retention_satisfied{false};
    bool (*node_retired)(void* context, std::uint64_t ordinal,
                         const std::string& canonical_event_key,
                         const security::Bytes& payload){nullptr};
    void* context{nullptr};
    bool (*authority_current)(void* context){nullptr};
    // Explicit semantic transaction, with a selected authenticated checkpoint.
    bool (*semantic_local_completed)(void* context, std::uint64_t ordinal,
        const std::string& canonical_event_key, const security::Bytes& payload){nullptr};
    security::Key32 semantic_checkpoint_digest{};
};

enum class ReclaimResult : std::uint8_t {
    Reclaimed,
    DisabledByRetentionGate,
    NoRecords,
    InsufficientWorkspace,
    PendingBackendCompletion,
    CheckpointBehind,
    MissingNodeRetirementProof,
    InvalidAuthorization,
    StorageFailure,
    IntegrityFailure,
    RestartRequired,
};

struct BodyCompactionStats {
    std::uint64_t original_body_bytes{0};
    std::uint64_t retained_body_bytes{0};
    std::uint64_t retained_records{0};
    std::uint64_t retired_records{0};
    std::uint64_t temporary_required_bytes{0};
    std::uint64_t manifest_bytes{0};
    std::uint64_t classification_frame_reads{0};
};

struct OutboxLimits {
    // The 4 MiB S3 candidate budgets 16 bounded 208 KiB event segments,
    // 512 KiB for the completion stream, and 256 KiB for filesystem overhead.
    std::uint16_t segment_count{16};
    std::uint32_t segment_bytes{208U * 1024U};
    std::uint32_t filesystem_workspace_bytes{512U * 1024U};
    // Engineering candidate only; this is not a product critical-event guarantee.
    std::uint32_t protected_capacity_bytes{512U * 1024U};
    // Product default stays fail-safe: event bodies cannot be deleted until a
    // retention policy and physical recovery qualification enable this gate.
    bool body_retirement_enabled{false};
    bool semantic_retirement_enabled{false};
    // Current target budget includes future matching completion frames.
    // Historical readers/format fixtures can keep the previous admission policy.
    bool completion_escrow_enabled{false};
    std::uint32_t protected_completion_bytes{0};
    std::uint16_t maximum_key_bytes{256};
    std::uint16_t maximum_payload_bytes{1024};
};

class StorageCapacityPolicy {
public:
    explicit StorageCapacityPolicy(std::uint32_t protected_capacity_bytes)
        : protected_capacity_bytes_(protected_capacity_bytes) {}

    bool permits(AdmissionClass admission_class, std::uint64_t charged_bytes,
                 std::uint64_t used_bytes, std::uint64_t log_capacity_bytes) const;

private:
    std::uint32_t protected_capacity_bytes_;
};

// Append-only first slice of the S3 storage lifecycle. Every record contains
// the exact canonical EventKey and the caller's versioned event payload, both
// authenticated and encrypted. The reconstructible identity index is bounded
// by bytes actually stored and uses PSRAM on ESP32; event bodies are streamed.
// Backend completion is an independently published encrypted stream. Event
// bodies remain retained until a reducer checkpoint permits safe compaction.
class DurableEventOutbox {
public:
    using RecordVisitor = bool (*)(void* context, std::uint64_t ordinal,
                                   const std::string& canonical_event_key,
                                   const security::Bytes& payload);

    DurableEventOutbox(SegmentStore& storage, security::CommissioningCrypto& crypto,
                       const security::Key32& master_storage_key,
                       OutboxLimits limits = {});
    ~DurableEventOutbox();
    DurableEventOutbox(const DurableEventOutbox&) = delete;
    DurableEventOutbox& operator=(const DurableEventOutbox&) = delete;

    using InitialCandidateValidator = bool (*)(void*, std::uint64_t,
        const std::string&, const security::Bytes&, std::uint32_t,
        const durable::ReportSnapshotReference&);
    OutboxRecovery recover(InitialCandidateValidator = nullptr, void* context = nullptr);

    // Startup-only preparation. The caller must own the closed admission gate
    // and provide evidence from the existing authenticated owner/checkpoint
    // stores, independently of the rejected receipt scan. Callbacks are read-only
    // and must not reenter the outbox or modify its storage.
    struct HistoricalOverlapProof {
        std::uint32_t storage_epoch{0};
        durable::ReportSnapshotReference report;
        std::uint64_t checkpoint_boundary{0}; // reducer/outbox boundary, not receipt head
        bool (*authority_current)(void*){nullptr};
        // Prove the exact accepted body and its owner and that the observed
        // completed/pending classification preserves all delivery/retirement
        // obligations. A receipt lookup alone is not independent proof.
        bool (*verify_obligation)(void*, std::uint64_t, const std::string&,
                                  const security::Bytes&, bool completed){nullptr};
        void* context{nullptr};
    };
    struct HistoricalOverlapCandidate {
        bool prepared{false};
        std::uint64_t lifecycle_generation{0};
        std::uint64_t event_head{0};
        std::uint64_t receipt_head{0};
        std::uint64_t checkpoint_boundary{0};
        std::uint64_t redundant_receipts{0};
        std::size_t completed{0};
        std::size_t pending{0};
        // Ordinal 1 starts at bit 0; supported only for unretired dense bodies.
        security::Bytes completed_bitmap;
        security::Key32 completed_binding{};
        // Binds every scanned authenticated frame and the selected roots, not
        // just the last receipt. In-memory candidate; NOT publication authority.
        security::Key32 source_binding{};
    };
    // Never writes storage or opens admission. A later publication transaction
    // must revalidate the complete candidate and the current owner proof.
    bool prepare_historical_overlap(const HistoricalOverlapProof&,
                                    HistoricalOverlapCandidate&);
    // Exclusive startup transaction. Retains a synced exact source archive
    // before selecting the existing authenticated completion snapshot format.
    // False leaves admission closed; no source deletion before selection.
    bool repair_historical_overlap(const HistoricalOverlapProof&, RuntimeStateFiles&);
#ifndef ESP_PLATFORM
    const char* host_completion_publication_rejection() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return host_completion_publication_rejection_;
    }
    // Offline qualification evidence only, never recovery authority. This
    // projects retained event ordinals from the already-validated index after
    // a complete selected receipt scan. An overlap still fails recovery.
    struct HostOverlapProjection {
        bool complete_selected_scan{false};
        std::uint64_t receipt_head{0};
        std::uint64_t event_head{0};
        std::uint64_t checkpoint_boundary{0};
        std::uint64_t first_repeat_receipt{0};
        std::uint64_t first_repeat_event{0};
        std::uint64_t repeated_receipts{0};
        std::vector<std::uint64_t> receipt_event_ordinals;
        std::vector<std::uint64_t> retained_completed;
        std::vector<std::uint64_t> retained_pending;

        // A scoped observation, not an authoritative lifecycle decision.
        // Missing ordinal/partial inventory never establishes ABSENT_PROVEN.
        enum class ReceiptEvidence { Unknown, CompletionObserved,
                                     PendingBySelectedHistory, Inconsistent };
        ReceiptEvidence evidence_for(std::uint64_t ordinal) const {
            if (!complete_selected_scan || ordinal == 0) return ReceiptEvidence::Unknown;
            const bool completed = std::binary_search(retained_completed.begin(),
                                                       retained_completed.end(), ordinal);
            const bool pending = std::binary_search(retained_pending.begin(),
                                                     retained_pending.end(), ordinal);
            if (completed && pending) return ReceiptEvidence::Inconsistent;
            if (completed) return ReceiptEvidence::CompletionObserved;
            if (pending) return ReceiptEvidence::PendingBySelectedHistory;
            return ReceiptEvidence::Unknown;
        }
    };
    HostOverlapProjection host_overlap_projection() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return host_overlap_projection_.complete_selected_scan
            ? host_overlap_projection_ : HostOverlapProjection{};
    }
#endif
    // Read-only pre-scan proof: recovery cleanup cannot establish emptiness.
    bool initial_storage_empty() const;
    // Only meaningful after a complete healthy scan; includes unselected tails.
    bool initial_inventory_empty() const;
    // No persistent writes. Checks current quotas/segment slack and rounded
    // filesystem workspace, reserving the reconstructible index in RAM. The
    // existing owner must serialize this check through identity/body/checkpoint
    // publication; it is not a concurrent reservation or a completion credit.
    void bind_lifecycle_capacity(LifecycleCapacity& budget) {
        lifecycle_capacity_ = &budget;
        budget.body_bytes = &capacity_budget_used_bytes_;
        budget.receipt_bytes = &completion_bytes_;
        budget.future_receipt_bytes = &future_completion_bytes_;
        budget.receipt_publication_bytes = &completion_publication_bytes_;
        budget.body_segments = limits_.segment_count;
    }
    bool admission_ready(const std::string&, const security::Bytes&, AdmissionClass,
                         std::uint64_t additional_workspace_bytes, bool prepared_retry = false,
                         OutboxAdmissionRefusal* refusal = nullptr,
                         std::uint8_t* failed_shared_charge = nullptr,
                         std::uint64_t protected_intent_consumed = 0);
    OutboxAdmission append(const std::string& canonical_event_key,
                           const security::Bytes& versioned_payload,
                           AdmissionClass admission_class, bool prepared_retry = false);
    IdentityLookup contains(const std::string& canonical_event_key, bool& found, const security::Bytes* expected_payload = nullptr);
    bool mark_backend_completed(const std::string& canonical_event_key);
    bool backend_completed(const std::string& canonical_event_key, bool& completed);
    // Atomically witnesses an already-selected authenticated NVS retirement
    // bank in the lifecycle root. Admission must remain closed until this
    // reference matches the selected NVS checkpoint after recovery.
    bool publish_replay_fence(std::uint32_t storage_epoch,
                              const durable::ReportSnapshotReference& reference,
                              std::uint64_t reducer_checkpoint_boundary);
    ReplayFencePublishResult publish_replay_fence_diagnostic(
                              std::uint32_t storage_epoch,
                              const durable::ReportSnapshotReference& reference,
                              std::uint64_t reducer_checkpoint_boundary);
    bool replay_fence_matches(std::uint32_t storage_epoch,
                              const durable::ReportSnapshotReference& reference) const;
    // Absent witness is represented by an invalid reference; faulted/uncertain
    // in-memory authority refuses inventory until reboot recovery.
    bool recovery_replay_fence(std::uint32_t&, durable::ReportSnapshotReference&) const;
    bool retirement_report_bank_mask(const durable::RecoveryState&, std::uint8_t&) const;
    // Replaces receipts with an authenticated exact completion bitmap bound to
    // retained event bodies. Does not authorize body or identity deletion.
    ReclaimResult reclaim_completion_metadata(const RetirementAuthorization& authorization);
    // Single writer operation: admission, receipts and fence publication are
    // serialized with this call. Reentrant mutation is refused during copying.
    ReclaimResult compact_event_bodies(const RetirementAuthorization& authorization,
                                      BodyCompactionStats& stats,
                                      std::uint32_t safety_reserve_bytes = 64U * 1024U);
    std::uint64_t body_retirement_boundary() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return std::max(retired_through_, body_boundary_);
    }
    bool semantic_retirement_checkpoint_digest(security::Key32&) const;
    bool semantic_body_retired_through(std::uint64_t ordinal) const;
    ReclaimResult reclaim_completed_history(const RetirementAuthorization& authorization);
    std::uint64_t retired_through() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return retired_through_;
    }
    std::size_t backend_completed_count() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return completed_count_;
    }
    bool for_each(RecordVisitor visitor, void* context);
    bool for_each_pending(RecordVisitor visitor, void* context);

    std::uint64_t record_count() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return published_ordinal_;
    }
    std::uint64_t committed_frame_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return committed_frame_bytes_;
    }
    std::uint64_t capacity_budget_used_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return capacity_budget_used_bytes_;
    }
    std::uint64_t completion_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return completion_bytes_;
    }
    bool completion_reclamation_needed() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        const auto maximum_receipt = static_cast<std::uint32_t>(limits_.maximum_key_bytes) + 62U;
        return completion_bytes_ != 0 && (maximum_receipt > limits_.filesystem_workspace_bytes ||
            completion_bytes_ > limits_.filesystem_workspace_bytes - maximum_receipt);
    }
    std::uint64_t log_capacity_bytes() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return log_capacity_bytes_;
    }
    // Allocated reconstructible index bytes (PSRAM on ESP32-S3; host heap in tests).
    std::size_t index_memory_bytes() const;
    bool healthy() const {
        auto lifecycle_lock = lock_lifecycle();
        const std::lock_guard<std::recursive_mutex> lock(mutex_);
        return initialized_ && !faulted_;
    }

private:
    // Serialize index and durable publication across the owner and CloudSync.
    // Visitors and recovery may reenter this instance on the same task.
    mutable std::recursive_mutex mutex_;
#ifndef ESP_PLATFORM
    HostOverlapProjection host_overlap_projection_;
#endif
    struct IndexEntry;
    class RecoveryReadWindow;
    static constexpr std::size_t kMaximumBodySegments = 32;
    std::uint16_t physical_segment(std::uint16_t logical) const {
        return static_cast<std::uint16_t>(body_bank_ * limits_.segment_count + logical);
    }
    bool fold_body_binding(security::Key32& binding, std::uint16_t logical,
                           std::uint32_t offset, const security::Bytes& frame);
    bool cleanup_inactive_body_bank();
    bool body_manifest_{false};
    bool semantic_body_manifest_{false};
    security::Key32 semantic_checkpoint_digest_{};
    bool compacting_{false};
    std::uint8_t body_bank_{0};
    std::uint64_t body_boundary_{0};
    std::uint64_t body_records_{0};
    security::Key32 body_binding_{};
    std::array<std::uint32_t, kMaximumBodySegments> body_sizes_{};
    std::uint64_t snapshot_records_{0};
    std::uint64_t completion_generation_{0};
    bool independent_completion_generation_{false};

    bool derive_keys(const security::Key32& master_storage_key);
    bool completion_admission_workspace(std::size_t key_bytes, AdmissionClass,
                                        std::uint64_t& workspace) const;
    OutboxAdmission admission_position(std::size_t frame_bytes, AdmissionClass,
        std::uint16_t& segment, std::uint32_t& offset, std::uint64_t& charge) const;
    bool reserve_index(std::size_t required);
    IndexEntry& entry_at(std::size_t index);
    const IndexEntry& entry_at(std::size_t index) const;
    void clear_index();
    bool insert_index(const IndexEntry& entry);
    std::size_t find_index(const std::uint8_t digest[32]) const;
    bool digest_identity(const std::string& key, std::uint8_t digest[32]);
    bool encode_completion(std::uint64_t completion_ordinal,
                           std::uint64_t event_ordinal, const std::string& key,
                           security::Bytes& frame);
    bool decode_completion(std::uint32_t offset, std::uint32_t frame_bytes,
                           std::uint64_t expected_completion_ordinal,
                           std::uint64_t& event_ordinal, std::string& key,
                           std::uint8_t frame_digest[32],
                           RecoveryReadWindow* window = nullptr);
    bool encode_completion_publication(std::uint64_t ordinal,
                                       const std::uint8_t frame_digest[32],
                                       security::Bytes& marker);
    bool decode_completion_publication(const security::Bytes& marker,
                                       std::uint64_t& ordinal,
                                       std::uint8_t frame_digest[32]);
    bool encode_lifecycle_root(std::uint64_t generation, std::uint64_t retired_through,
                               std::uint64_t checkpoint_boundary,
                               std::uint64_t report_generation,
                               const security::Key32& report_digest,
                               std::uint64_t publication_ordinal,
                               const std::uint8_t publication_digest[32], bool reset_pending,
                               security::Bytes& marker);
    bool decode_lifecycle_root(const security::Bytes& marker, std::uint64_t& generation,
                               std::uint64_t& retired_through,
                               std::uint64_t& checkpoint_boundary,
                               std::uint64_t& report_generation,
                               security::Key32& report_digest,
                               std::uint64_t& publication_ordinal,
                               std::uint8_t publication_digest[32], bool& reset_pending);
    bool reset_completion_stream();
    bool complete_pending_reclaim();
    bool complete_pending_completion_reclaim();
    bool snapshot_completed(std::uint64_t ordinal) const;
    bool fold_snapshot_binding(security::Key32& binding, std::uint64_t ordinal,
                               const std::string& key, const security::Bytes& payload);
    security::Bytes completion_snapshot_;
    std::uint64_t completion_snapshot_boundary_{0};
    security::Key32 completion_snapshot_binding_{};
    bool completion_reset_pending_{false};
    std::uint32_t replay_fence_epoch_{0};
    std::uint8_t replay_fence_bank_{0xff};
    bool publish_completion_through(std::uint64_t ordinal,
                                    const std::uint8_t frame_digest[32]);
    bool encode_record(std::uint64_t ordinal, const std::string& key,
                       const security::Bytes& payload, security::Bytes& frame);
    bool encode_publication(std::uint64_t ordinal,
                            const std::uint8_t frame_digest[32],
                            security::Bytes& marker);
    bool decode_publication(const security::Bytes& marker,
                            std::uint64_t& ordinal,
                            std::uint8_t frame_digest[32]);
    bool publish_through(std::uint64_t ordinal,
                         const std::uint8_t frame_digest[32]);
    bool decode_record(std::uint16_t segment, std::uint32_t offset,
                       std::uint32_t frame_bytes, std::uint64_t expected_ordinal,
                       IndexEntry* index_entry, std::string& key,
                       security::Bytes& payload,
                       std::uint8_t frame_digest[32] = nullptr,
                       security::Bytes* verified_frame = nullptr,
                       RecoveryReadWindow* window = nullptr);
    OutboxRecovery recover_impl(InitialCandidateValidator, void*,
                                const HistoricalOverlapProof*, HistoricalOverlapCandidate*);
    bool visit_selected_records(RecordVisitor, void*);
    OutboxRecovery fail(OutboxRecovery result);

    LifecycleCapacity* lifecycle_capacity_{nullptr};
    std::unique_lock<std::recursive_mutex> lock_lifecycle() const {
        return lifecycle_capacity_
            ? std::unique_lock<std::recursive_mutex>(lifecycle_capacity_->mutex)
            : std::unique_lock<std::recursive_mutex>();
    }
    SegmentStore& storage_;
#ifndef ESP_PLATFORM
    const char* host_completion_publication_rejection_{nullptr};
#endif
    security::CommissioningCrypto& crypto_;
    OutboxLimits limits_;
    StorageCapacityPolicy capacity_policy_;
    security::Key32 event_key_{};
    security::Key32 identity_key_{};
    security::Key32 publication_key_{};
    security::Key32 completion_key_{};
    security::Key32 completion_publication_key_{};
    security::Key32 lifecycle_key_{};
    IndexEntry** index_blocks_{nullptr};
    std::size_t index_size_{0};
    std::size_t index_block_count_{0};
    std::size_t index_table_capacity_{0};
    std::uint64_t log_capacity_bytes_{0};
    std::uint64_t committed_frame_bytes_{0};
    std::uint64_t capacity_budget_used_bytes_{0};
    std::uint64_t next_ordinal_{1};
    std::uint64_t published_ordinal_{0};
    std::uint64_t retired_through_{0};
    std::uint64_t lifecycle_generation_{0};
    std::uint64_t lifecycle_checkpoint_boundary_{0};
    std::uint64_t lifecycle_report_generation_{0};
    security::Key32 lifecycle_report_digest_{};
    std::uint64_t lifecycle_publication_ordinal_{0};
    std::uint8_t lifecycle_publication_digest_[32]{};
    bool lifecycle_reset_pending_{false};
    std::uint64_t completion_bytes_{0};
    std::uint64_t future_completion_bytes_{0};
    std::uint64_t completion_publication_bytes_{0};
    std::uint64_t next_completion_ordinal_{1};
    std::uint64_t published_completion_ordinal_{0};
    std::uint64_t staged_completion_event_ordinal_{0};
    std::uint32_t staged_completion_offset_{0};
    std::uint32_t staged_completion_bytes_{0};
    std::uint8_t staged_completion_digest_[32]{};
    std::size_t completed_count_{0};
    std::uint8_t staged_frame_digest_[32]{};
    std::uint16_t append_segment_{0};
    std::uint32_t append_offset_{0};
    bool initialized_{false};
    bool faulted_{false};
    bool has_records_{false};
    bool key_valid_{false};
};

}  // namespace gs::hub::storage
