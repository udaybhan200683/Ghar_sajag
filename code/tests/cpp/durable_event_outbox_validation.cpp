#include "firmware/hub/storage/legacy_transition.hpp"
#include "firmware/hub/storage/durable_event_outbox.hpp"
#include "firmware/hub/storage/native_recovery_policy.hpp"
#include "firmware/hub/storage/journal.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using gs::security::Bytes;
using gs::security::Key32;
using gs::hub::storage::AdmissionClass;
using gs::hub::storage::DurableEventOutbox;
using gs::hub::storage::IdentityLookup;
using gs::hub::storage::OutboxAdmission;
using gs::hub::storage::OutboxLimits;
using gs::hub::storage::OutboxRecovery;
using gs::hub::storage::SegmentStore;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class MemorySegments final : public SegmentStore {
public:
    explicit MemorySegments(std::uint64_t capacity, std::size_t count = 16)
        : capacity_(capacity), files_(count), exists_(count, false) {}

    std::uint64_t partition_capacity_bytes() const override { return capacity_; }
    bool segment_size(std::uint16_t segment, bool& exists,
                      std::uint32_t& bytes) override {
        ++segment_stat_calls;
        if (segment >= files_.size()) return false;
        exists = exists_[segment];
        bytes = static_cast<std::uint32_t>(files_[segment].size());
        return true;
    }
    bool read(std::uint16_t segment, std::uint32_t offset,
              std::uint8_t* output, std::size_t requested,
              std::size_t& actual) override {
        ++segment_read_calls;
        if (segment_read_calls == fail_segment_read_at) { actual = 0; return false; }
        if (segment >= files_.size()) return false;
        const auto& file = files_[segment];
        if (offset > file.size()) { actual = 0; return true; }
        actual = std::min(requested, file.size() - offset);
        if (segment_read_calls == short_segment_read_at && actual != 0) --actual;
        std::copy_n(file.data() + offset, actual, output);
        segment_read_bytes += actual;
        return true;
    }
    void recovery_cached_read() override { ++cached_read_boundaries; }
    bool append(std::uint16_t segment, const std::uint8_t* data,
                std::size_t length) override {
        if (segment >= files_.size()) return false;
        exists_[segment] = true;
        if (partial_append_once) {
            const auto partial = std::min(partial_append_bytes, length);
            files_[segment].insert(files_[segment].end(), data, data + partial);
            partial_append_once = false;
            return false;
        }
        files_[segment].insert(files_[segment].end(), data, data + length);
        body_write_bytes += length;
        return true;
    }
    bool sync(std::uint16_t segment) override {
        if (segment >= files_.size()) return false;
        if (sync_failure_once) { sync_failure_once = false; return false; }
        return true;
    }
    bool read_publication(Bytes& marker, bool& found) override {
        found = publication_found_;
        marker = publication_;
        return true;
    }
    bool publish_publication(const Bytes& marker) override {
        if (publication_failure_once) {
            publication_failure_once = false;
            return false;
        }
        publication_ = marker;
        publication_found_ = true;
        return true;
    }
    bool read_lifecycle_root(Bytes& marker, bool& found) override {
        marker = lifecycle_root_; found = lifecycle_root_found_; return true;
    }
    bool publish_lifecycle_root(const Bytes& marker) override {
        if (lifecycle_failure_before_write) {
            lifecycle_failure_before_write = false;
            return false;
        }
        if (lifecycle_failure_after_write) {
            lifecycle_failure_after_write = false;
            lifecycle_root_ = marker; lifecycle_root_found_ = true;
            root_write_bytes += marker.size();
            return false;
        }
        lifecycle_root_ = marker; lifecycle_root_found_ = true;
        root_write_bytes += marker.size();
        return true;
    }
    bool remove_segment(std::uint16_t segment) override {
        if (segment >= files_.size()) return false;
        files_[segment].clear(); exists_[segment] = false; return true;
    }
    bool completion_size(bool& exists, std::uint32_t& bytes) override {
        exists = completion_found_;
        bytes = static_cast<std::uint32_t>(completion_.size());
        return true;
    }
    bool read_completion(std::uint32_t offset, std::uint8_t* output,
                         std::size_t requested, std::size_t& actual) override {
        ++completion_read_calls;
        if (completion_read_calls == fail_completion_read_at) { actual = 0; return false; }
        if (offset > completion_.size()) { actual = 0; return true; }
        actual = std::min(requested, completion_.size() - offset);
        if (completion_read_calls == short_completion_read_at && actual != 0) --actual;
        if (actual != 0) std::copy_n(completion_.data() + offset, actual, output);
        completion_read_bytes += actual;
        return true;
    }
    bool append_completion(const std::uint8_t* data, std::size_t length) override {
        if (completion_append_failure_once) {
            completion_append_failure_once = false;
            return false;
        }
        completion_.insert(completion_.end(), data, data + length);
        receipt_write_bytes += length;
        completion_found_ = true;
        return true;
    }
    bool sync_completion() override { return true; }
    bool truncate_completion(std::uint32_t bytes) override {
        if (bytes > completion_.size()) return false;
        completion_.resize(bytes);
        completion_found_ = !completion_.empty();
        return true;
    }
    bool read_completion_publication(Bytes& marker, bool& found) override {
        if (completion_publication_read_failure_once) {
            completion_publication_read_failure_once = false;
            return false;
        }
        marker = completion_publication_;
        found = completion_publication_found_;
        return true;
    }
    bool publish_completion_publication(const Bytes& marker) override {
        if (completion_publication_failure_once) {
            completion_publication_failure_once = false;
            return false;
        }
        completion_publication_ = marker;
        completion_publication_found_ = true;
        completion_head_write_bytes += marker.size();
        if (completion_publication_failure_after_write) {
            completion_publication_failure_after_write = false;
            return false;
        }
        return true;
    }
    void corrupt(std::uint16_t segment, std::size_t offset) {
        files_.at(segment).at(offset) ^= 0x80U;
    }
    void remove_publication() { publication_.clear(); publication_found_ = false; }
    void corrupt_publication() { publication_.at(20) ^= 0x80U; }

    bool same_persisted_bytes(const MemorySegments& other) const {
        return files_ == other.files_ && exists_ == other.exists_ &&
               publication_ == other.publication_ && publication_found_ == other.publication_found_ &&
               lifecycle_root_ == other.lifecycle_root_ && lifecycle_root_found_ == other.lifecycle_root_found_ &&
               completion_ == other.completion_ && completion_found_ == other.completion_found_ &&
               completion_publication_ == other.completion_publication_ &&
               completion_publication_found_ == other.completion_publication_found_;
    }

    bool partial_append_once{false};
    std::size_t partial_append_bytes{0};
    bool sync_failure_once{false};
    bool publication_failure_once{false};
    bool completion_append_failure_once{false};
    bool completion_publication_failure_once{false};
    bool completion_publication_failure_after_write{false};
    bool completion_publication_read_failure_once{false};
    bool lifecycle_failure_before_write{false}, lifecycle_failure_after_write{false};
    std::uint64_t segment_stat_calls{0}, segment_read_calls{0}, completion_read_calls{0};
    std::uint64_t cached_read_boundaries{0}, segment_read_bytes{0}, completion_read_bytes{0};
    std::uint64_t fail_segment_read_at{0}, short_segment_read_at{0};
    std::uint64_t fail_completion_read_at{0}, short_completion_read_at{0};
    std::uint64_t body_write_bytes{0}, root_write_bytes{0}, receipt_write_bytes{0},
                  completion_head_write_bytes{0};

private:
    std::uint64_t capacity_;
    std::vector<Bytes> files_;
    std::vector<bool> exists_;
    Bytes publication_;
    bool publication_found_{false};
    Bytes lifecycle_root_;
    bool lifecycle_root_found_{false};
    Bytes completion_;
    bool completion_found_{false};
    Bytes completion_publication_;
    bool completion_publication_found_{false};
};

Key32 test_key() {
    Key32 key{};
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] = static_cast<std::uint8_t>(0x71U + i);
    return key;
}

bool make_event(std::uint64_t sequence, std::string& key, Bytes& payload) {
    gs::DomainEvent event;
    event.key = gs::EventKey("room" + std::to_string(sequence % 6U), 301, sequence,
                             "node-device-" + std::to_string(sequence % 6U));
    event.location = "room" + std::to_string(sequence % 6U);
    event.monotonic_ms = static_cast<gs::Milliseconds>(sequence * 1100U);
    event.occurred_at = static_cast<gs::EpochSeconds>(1800000000U + sequence);
    event.received_at = event.occurred_at;
    event.battery_mv = 2900;
    event.sensor_type = gs::SensorType::Pir;
    switch (sequence % 8U) {
        case 0: event.kind = gs::EventKind::Motion; break;
        case 1: event.kind = gs::EventKind::DoorOpen; event.sensor_type = gs::SensorType::Reed; break;
        case 2: event.kind = gs::EventKind::DoorClosed; event.sensor_type = gs::SensorType::Reed; break;
        case 3: event.kind = gs::EventKind::CallFamily; event.sensor_type = gs::SensorType::Button; break;
        case 4: event.kind = gs::EventKind::OkPressed; event.sensor_type = gs::SensorType::Button; break;
        case 5: event.kind = gs::EventKind::Gap; event.sensor_type = gs::SensorType::System; break;
        case 6: event.kind = gs::EventKind::Heartbeat; event.sensor_type = gs::SensorType::Heartbeat; break;
        default:
            event.kind = gs::EventKind::MotionSummary;
            event.motion_aggregate = gs::DomainEvent::MotionAggregate{
                3, event.monotonic_ms - 1500, event.monotonic_ms};
            break;
    }
    key = event.key.str();
    return gs::hub::HubJournal::encode_event_payload(event, payload);
}

struct VisitState { std::uint64_t count{0}; bool valid{true}; };
struct CountState { std::uint64_t count{0}; bool ordered{true}; };

bool count_visit(void* context, std::uint64_t ordinal, const std::string&,
                 const Bytes&) {
    auto& state = *static_cast<CountState*>(context);
    state.ordered = state.ordered && ordinal == state.count + 1;
    ++state.count;
    return state.ordered;
}

bool validate_visit(void* context, std::uint64_t ordinal, const std::string& key,
                    const Bytes& payload) {
    auto& state = *static_cast<VisitState*>(context);
    std::string expected_key;
    Bytes expected_payload;
    state.valid = state.valid && ordinal == state.count + 1 &&
                  make_event(ordinal, expected_key, expected_payload) &&
                  key == expected_key && payload == expected_payload;
    ++state.count;
    return state.valid;
}

std::uint64_t scalable_append_and_reboot(
    gs::host::security::OpenSslCommissioningCrypto& crypto, const Key32& key,
    std::uint64_t& completed_count, std::uint64_t& completion_bytes) {
    MemorySegments flash(4U * 1024U * 1024U);
    OutboxLimits limits;
    DurableEventOutbox outbox(flash, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "fresh outbox recovery");
    constexpr std::uint64_t checkpoints[] = {129, 385, 728, 3278, 6556};
    std::size_t checkpoint = 0;
    for (std::uint64_t sequence = 1; sequence <= checkpoints[4]; ++sequence) {
        std::string event_key;
        Bytes payload;
        require(make_event(sequence, event_key, payload), "encode test event");
        const auto admitted = outbox.append(event_key, payload, AdmissionClass::Protected);
        if (admitted != OutboxAdmission::Committed) {
            std::cerr << "append failure sequence=" << sequence << " result="
                      << static_cast<unsigned>(admitted) << " records="
                      << outbox.record_count() << " used="
                      << outbox.capacity_budget_used_bytes() << " capacity="
                      << outbox.log_capacity_bytes() << "\n";
            require(false, "append exceeded byte-backed capacity before stress target");
        }
        if (sequence == checkpoints[checkpoint]) {
            require(outbox.record_count() == sequence, "count checkpoint mismatch");
            ++checkpoint;
        }
    }
    require(outbox.committed_frame_bytes() < outbox.log_capacity_bytes(),
            "stress frame size should remain within byte capacity");

    std::string retry_key;
    Bytes retry_payload;
    require(make_event(385, retry_key, retry_payload), "encode retry fixture");
    DurableEventOutbox rebooted(flash, crypto, key, limits);
    require(rebooted.recover() == OutboxRecovery::Ready &&
            rebooted.record_count() == checkpoints[4], "recover 6,556 exact records");
    require(rebooted.append(retry_key, retry_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Duplicate,
            "lost-ACK retry must deduplicate after reboot");
    bool found = false;
    require(rebooted.contains(retry_key, found) == IdentityLookup::Found && found,
            "recovered identity index lookup");
    require(rebooted.contains(retry_key, found, &retry_payload) == IdentityLookup::Found && found,
            "indexed exact lookup matches the authenticated body after restart");
    retry_payload.push_back(0x55);
    require(rebooted.contains(retry_key, found, &retry_payload) == IdentityLookup::Found && !found,
            "indexed exact lookup rejects changed payload under the original key");
    require(rebooted.append(retry_key, retry_payload, AdmissionClass::Protected) ==
                OutboxAdmission::IdentityConflict,
            "same EventKey with changed payload must not be accepted");

    VisitState visited;
    require(rebooted.for_each(validate_visit, &visited) && visited.valid &&
            visited.count == checkpoints[4], "stream iteration preserves ordered exact payloads");

    for (std::uint64_t sequence = 1; sequence <= checkpoints[4]; ++sequence) {
        std::string completed_key;
        Bytes payload;
        require(make_event(sequence, completed_key, payload), "completion event fixture");
        if (!rebooted.mark_backend_completed(completed_key)) break;
        ++completed_count;
    }
    CountState pending{completed_count};
    require(rebooted.for_each_pending(count_visit, &pending) && pending.ordered &&
            pending.count == checkpoints[4],
            "pending iteration skips committed history while preserving order");
    completion_bytes = rebooted.completion_bytes();
    require(completed_count > 0 && completed_count < checkpoints[4] &&
            completion_bytes <= limits.filesystem_workspace_bytes && rebooted.healthy(),
            "completion stream rejects safely at its bounded workspace capacity");
    std::string blocked_key;
    Bytes blocked_payload;
    require(make_event(completed_count + 1, blocked_key, blocked_payload),
            "blocked completion fixture");
    const auto before_reject_bytes = rebooted.completion_bytes();
    require(!rebooted.mark_backend_completed(blocked_key) &&
            rebooted.completion_bytes() == before_reject_bytes && rebooted.healthy(),
            "repeated completion rejection performs no further append");
    DurableEventOutbox completion_reboot(flash, crypto, key, limits);
    require(completion_reboot.recover() == OutboxRecovery::Ready &&
            completion_reboot.backend_completed_count() == completed_count,
            "completion prefix survives reboot after capacity rejection");
    bool completed = false;
    require(completion_reboot.backend_completed(blocked_key, completed) && !completed,
            "capacity-rejected completion remains pending after reboot");
    return rebooted.committed_frame_bytes();
}

void capacity_reserve(gs::host::security::OpenSslCommissioningCrypto& crypto,
                      const Key32& key) {
    MemorySegments flash(512U * 1024U, 8);
    OutboxLimits limits;
    limits.segment_count = 8;
    limits.segment_bytes = 64U * 1024U;
    limits.filesystem_workspace_bytes = 0;
    limits.protected_capacity_bytes = 64U * 1024U;
    DurableEventOutbox outbox(flash, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "reserve fixture initialization");
    std::uint64_t sequence = 1;
    OutboxAdmission result = OutboxAdmission::Committed;
    while (result == OutboxAdmission::Committed) {
        std::string event_key;
        Bytes payload;
        require(make_event(sequence, event_key, payload), "reserve fixture event");
        result = outbox.append(event_key, payload, AdmissionClass::Ordinary);
        if (result == OutboxAdmission::Committed) ++sequence;
    }
    require(result == OutboxAdmission::ReserveProtected,
            "ordinary admission must stop at the configured byte reserve");
    std::string critical_key;
    Bytes critical_payload;
    require(make_event(sequence, critical_key, critical_payload), "protected event fixture");
    require(outbox.append(critical_key, critical_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "protected-class event may consume candidate reserve");
    ++sequence;
    OutboxAdmission final_result = OutboxAdmission::Committed;
    while (final_result == OutboxAdmission::Committed) {
        std::string final_key;
        Bytes final_payload;
        require(make_event(sequence, final_key, final_payload), "capacity edge fixture");
        final_result = outbox.append(final_key, final_payload, AdmissionClass::Protected);
        if (final_result == OutboxAdmission::Committed) ++sequence;
    }
    require(final_result == OutboxAdmission::CapacityExhausted,
            "protected admission must stop at physical byte capacity");
    std::string rejected_key;
    Bytes rejected_payload;
    require(make_event(sequence + 1, rejected_key, rejected_payload), "full rejection fixture");
    require(outbox.append(rejected_key, rejected_payload, AdmissionClass::Ordinary) ==
                OutboxAdmission::CapacityExhausted,
            "full capacity must be distinguished from reserve protection");
}

void interrupted_write_and_sync(gs::host::security::OpenSslCommissioningCrypto& crypto,
                                const Key32& key) {
    OutboxLimits limits;
    limits.segment_count = 4;
    limits.segment_bytes = 2048;
    limits.filesystem_workspace_bytes = 0;
    limits.protected_capacity_bytes = 0;

    MemorySegments torn_flash(8192, 4);
    DurableEventOutbox writer(torn_flash, crypto, key, limits);
    require(writer.recover() == OutboxRecovery::Empty, "torn-write fixture init");
    std::string event_key;
    Bytes payload;
    require(make_event(91, event_key, payload), "torn-write event");
    torn_flash.partial_append_once = true;
    torn_flash.partial_append_bytes = 11;
    require(writer.append(event_key, payload, AdmissionClass::Protected) ==
                OutboxAdmission::RestartRequired,
            "partial append must be rejected without ACK");
    DurableEventOutbox retry(torn_flash, crypto, key, limits);
    require(retry.recover() == OutboxRecovery::Empty && retry.record_count() == 0,
            "partial tail is not recovered as committed");
    require(retry.append(event_key, payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "retry progresses to a fresh segment after torn tail");
    DurableEventOutbox after_torn_retry(torn_flash, crypto, key, limits);
    require(after_torn_retry.recover() == OutboxRecovery::Ready &&
            after_torn_retry.record_count() == 1,
            "later segment recovers after earlier torn tail");
    CountState after_torn_visit;
    require(after_torn_retry.for_each(count_visit, &after_torn_visit) &&
            after_torn_visit.ordered && after_torn_visit.count == 1,
            "streaming crosses an earlier torn segment tail");

    MemorySegments uncertain_flash(8192, 4);
    DurableEventOutbox uncertain(uncertain_flash, crypto, key, limits);
    require(uncertain.recover() == OutboxRecovery::Empty, "sync-cut fixture init");
    uncertain_flash.sync_failure_once = true;
    require(uncertain.append(event_key, payload, AdmissionClass::Protected) ==
                OutboxAdmission::RestartRequired,
            "failed durability barrier must not receive ACK");
    DurableEventOutbox after_cut(uncertain_flash, crypto, key, limits);
    require(after_cut.recover() == OutboxRecovery::IntegrityFailure,
            "unpublished first record without an older authority fails closed");
}

void publication_recovery(gs::host::security::OpenSslCommissioningCrypto& crypto,
                          const Key32& key) {
    OutboxLimits limits;
    limits.segment_count = 4;
    limits.segment_bytes = 2048;
    limits.filesystem_workspace_bytes = 0;
    limits.protected_capacity_bytes = 0;
    MemorySegments flash(8192, 4);
    DurableEventOutbox writer(flash, crypto, key, limits);
    require(writer.recover() == OutboxRecovery::Empty, "publication fixture init");
    std::string first_key;
    Bytes first_payload;
    std::string next_key;
    Bytes next_payload;
    require(make_event(201, first_key, first_payload) &&
            make_event(202, next_key, next_payload), "publication fixtures");
    require(writer.append(first_key, first_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "initial root publication");

    // Simulate power loss after event sync but before publication. The operation
    // is not ACKed; exact retry after reboot publishes it exactly once.
    flash.publication_failure_once = true;
    require(writer.append(next_key, next_payload, AdmissionClass::Protected) ==
                OutboxAdmission::MetadataPublicationFailure,
            "failed publication must not be ACKed");
    DurableEventOutbox recovered(flash, crypto, key, limits);
    require(recovered.recover() == OutboxRecovery::Ready &&
            recovered.record_count() == 1,
            "old published root recovers with one staged next record");
    bool staged_found = false;
    require(recovered.contains(next_key, staged_found) == IdentityLookup::Staged &&
            staged_found,
            "identity query distinguishes staged from published record");
    require(recovered.append(next_key, next_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed && recovered.record_count() == 2,
            "exact retry completes staged publication");
    DurableEventOutbox lost_ack(flash, crypto, key, limits);
    require(lost_ack.recover() == OutboxRecovery::Ready && lost_ack.record_count() == 2 &&
            lost_ack.append(next_key, next_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Duplicate,
            "lost ACK after publication is deduplicated after restart");
    CountState visits;
    require(lost_ack.for_each(count_visit, &visits) && visits.ordered && visits.count == 2,
            "streaming only exposes published records");

    MemorySegments missing(8192, 4);
    DurableEventOutbox source(missing, crypto, key, limits);
    require(source.recover() == OutboxRecovery::Empty &&
            source.append(first_key, first_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "missing-marker fixture committed");
    missing.remove_publication();
    DurableEventOutbox missing_root(missing, crypto, key, limits);
    require(missing_root.recover() == OutboxRecovery::IntegrityFailure,
            "missing published marker beside event data fails closed");

    MemorySegments corrupt(8192, 4);
    DurableEventOutbox corrupt_source(corrupt, crypto, key, limits);
    require(corrupt_source.recover() == OutboxRecovery::Empty &&
            corrupt_source.append(first_key, first_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "corrupt-marker fixture committed");
    corrupt.corrupt_publication();
    DurableEventOutbox corrupt_root(corrupt, crypto, key, limits);
    require(corrupt_root.recover() == OutboxRecovery::IntegrityFailure,
            "corrupt latest publication marker fails closed");

    MemorySegments torn_then_staged(8192, 4);
    DurableEventOutbox first_writer(torn_then_staged, crypto, key, limits);
    std::string base_key;
    Bytes base_payload;
    require(first_writer.recover() == OutboxRecovery::Empty &&
            make_event(203, base_key, base_payload) &&
            first_writer.append(base_key, base_payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "torn-then-staged base commit");
    std::string retry_after_torn_key;
    Bytes retry_after_torn_payload;
    require(make_event(204, retry_after_torn_key, retry_after_torn_payload),
            "torn-then-staged retry event");
    torn_then_staged.partial_append_once = true;
    torn_then_staged.partial_append_bytes = 11;
    require(first_writer.append(retry_after_torn_key, retry_after_torn_payload,
                                AdmissionClass::Protected) ==
                OutboxAdmission::RestartRequired,
            "partial event after root is not ACKed");
    DurableEventOutbox retry_writer(torn_then_staged, crypto, key, limits);
    require(retry_writer.recover() == OutboxRecovery::Ready &&
            retry_writer.record_count() == 1,
            "published root survives earlier torn tail");
    torn_then_staged.publication_failure_once = true;
    require(retry_writer.append(retry_after_torn_key, retry_after_torn_payload,
                                AdmissionClass::Protected) ==
                OutboxAdmission::MetadataPublicationFailure,
            "publication interruption after prior torn attempt is not ACKed");
    DurableEventOutbox staged_recovery(torn_then_staged, crypto, key, limits);
    require(staged_recovery.recover() == OutboxRecovery::Ready &&
            staged_recovery.record_count() == 1 &&
            staged_recovery.append(retry_after_torn_key, retry_after_torn_payload,
                                   AdmissionClass::Protected) ==
                OutboxAdmission::Committed && staged_recovery.record_count() == 2,
            "exact retry publishes complete frame after prior partial attempt");
}

void corruption_fails_closed(gs::host::security::OpenSslCommissioningCrypto& crypto,
                             const Key32& key) {
    MemorySegments flash(8192, 4);
    OutboxLimits limits;
    limits.segment_count = 4;
    limits.segment_bytes = 2048;
    limits.filesystem_workspace_bytes = 0;
    limits.protected_capacity_bytes = 0;
    DurableEventOutbox outbox(flash, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "corruption fixture init");
    std::string event_key;
    Bytes payload;
    require(make_event(92, event_key, payload), "corruption event");
    require(outbox.append(event_key, payload, AdmissionClass::Protected) ==
                OutboxAdmission::Committed,
            "corruption fixture commit");
    flash.corrupt(0, 24);
    DurableEventOutbox rebooted(flash, crypto, key, limits);
    require(rebooted.recover() == OutboxRecovery::IntegrityFailure && !rebooted.healthy(),
            "corrupt committed record must fail closed");
}

void completion_publication_recovery_characterization(
        gs::host::security::OpenSslCommissioningCrypto& crypto, const Key32& key,
        bool require_corrected_generation_contract = false) {
    using namespace gs::hub::storage;
    MemorySegments flash(4U * 1024U * 1024U, 16);
    DurableEventOutbox writer(flash, crypto, key);
    require(writer.recover() == OutboxRecovery::Empty, "completion fixture starts empty");
    std::string first_key;
    for (std::uint64_t sequence = 1; sequence <= 818; ++sequence) {
        std::string event_key;
        Bytes payload;
        require(make_event(sequence, event_key, payload) &&
                writer.append(event_key, payload, AdmissionClass::Protected) == OutboxAdmission::Committed,
                "append synthetic retained body");
        if (sequence == 1) first_key = event_key;
    }
    gs::hub::durable::ReportSnapshotReference reference;
    reference.bank = 0;
    reference.generation = 1;
    reference.digest.fill(0x31);
    require(writer.publish_replay_fence(7, reference, 818) &&
            writer.mark_backend_completed(first_key), "legacy completion and checkpoint are published");
    std::string last_key;
    Bytes last_payload;
    require(make_event(819, last_key, last_payload), "last event fixture");
    MemorySegments control = flash;
    {
        DurableEventOutbox legacy(control, crypto, key);
        require(legacy.recover() == OutboxRecovery::Ready &&
                legacy.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::Committed,
                "legacy marker accepts event head one beyond checkpoint");
        DurableEventOutbox reopened(control, crypto, key);
        require(reopened.recover() == OutboxRecovery::Ready && reopened.record_count() == 819 &&
                reopened.backend_completed_count() == 1, "819/818 valid legacy control");
    }
    {
        constexpr char qualified[]="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        MemorySegments persisted = control;
        TransitionImage running{TransitionImageState::EngineeringSelected, true, {}};
        running.digest.fill(0xbb);
        TransitionImage peer;
        unsigned starts=0;
        const auto startup=[&] {
            ++starts;
            DurableEventOutbox reopened(persisted,crypto,key);
            require(reopened.recover()==OutboxRecovery::Ready && reopened.record_count()==819 &&
                    reopened.backend_completed_count()==1,"qualified pair opens the original 819/818 store");
            for (std::uint64_t sequence=1; sequence<=819; ++sequence) {
                std::string identity;
                Bytes payload;
                bool found=false, completed=false;
                require(make_event(sequence,identity,payload) &&
                        reopened.contains(identity,found,&payload)==IdentityLookup::Found && found &&
                        reopened.backend_completed(identity,completed) && completed==(sequence==1),
                        "qualified pair preserves each exact obligation");
            }
        };
        const auto held=[&] {
            require(start_after_legacy_transition(qualified,running,peer,startup)==
                    LegacyTransitionBoot::RecoveryOnly && starts==0 &&
                    persisted.same_persisted_bytes(control),"held boot preserves every byte");
        };
        held();
        peer={TransitionImageState::Confirmed,true,{}};
        held(); // intact but incompatible legacy reader
        peer.verified=false;
        peer.digest=running.digest;
        held(); // incomplete peer write with stale selector state
        held(); // repeated restart
        peer.verified=true;
        peer.state=TransitionImageState::EngineeringSelected;
        for (unsigned boot=0; boot<2; ++boot)
            require(start_after_legacy_transition(qualified,running,peer,startup)==
                    LegacyTransitionBoot::CompatiblePair,"verified same-image pair");
        peer.digest.fill(0xaa);
        peer.state=TransitionImageState::Failed;
        require(start_after_legacy_transition(qualified,running,peer,startup)==
                LegacyTransitionBoot::CompatiblePair,"qualified successor rollback");
        require(starts==3 && persisted.same_persisted_bytes(control),"clean transition preserves source bytes");
    }
    Bytes marker;
    bool found = false;
    require(control.read_completion_publication(marker, found) && found, "synthetic legacy marker exists");
    const char* reasons[] = {"SIZE_INVALID", "MAGIC_INVALID", "VERSION_INVALID",
                             "HMAC_MISMATCH", "RESERVED_INVALID"};
    for (unsigned variant = 0; variant < 5; ++variant) {
        MemorySegments malformed = control;
        auto invalid = marker;
        switch (variant) {
            case 0: invalid.pop_back(); break;
            case 1: invalid[0] ^= 1U; break;
            case 2: invalid[4] = 0xff; break;
            case 3: invalid.back() ^= 1U; break;
            case 4: invalid[5] = 1; break;
        }
        require(malformed.publish_completion_publication(invalid), "synthetic invalid completion head");
        const MemorySegments before = malformed;
        malformed.segment_read_calls = 0;
        DurableEventOutbox rejected(malformed, crypto, key);
        require(rejected.recover() == OutboxRecovery::IntegrityFailure && !rejected.healthy(),
                "invalid completion head remains fail closed");
        require(rejected.host_completion_publication_rejection() != nullptr &&
                std::string(rejected.host_completion_publication_rejection()) == reasons[variant],
                "stable completion decoder rejection category");
        require(malformed.segment_read_calls == 0,
                "invalid completion head rejects before 819-body scan");
        require(rejected.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::RestartRequired &&
                !rejected.mark_backend_completed(first_key), "failed recovery closes mutation");
        DurableEventOutbox retried(malformed, crypto, key);
        require(retried.recover() == OutboxRecovery::IntegrityFailure && !retried.healthy() &&
                malformed.same_persisted_bytes(before), "repeated rejection preserves persisted state");
    }
    {
        MemorySegments unavailable = control;
        // Keep the dependency unavailable across multiple fresh owner attempts.
        for (unsigned attempt = 0; attempt < 3; ++attempt) {
            unavailable.completion_publication_read_failure_once = true;
            DurableEventOutbox failed(unavailable, crypto, key);
            require(failed.recover() == OutboxRecovery::StorageFailure && !failed.healthy() &&
                    unavailable.same_persisted_bytes(control), "unavailable head closes admission without changes");
            require(failed.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::RestartRequired &&
                    !failed.mark_backend_completed(first_key) && unavailable.same_persisted_bytes(control),
                    "persistent unavailable head prevents mutation");
        }
        DurableEventOutbox retried(unavailable, crypto, key);
        require(retried.recover() == OutboxRecovery::Ready && retried.record_count() == 819 &&
                retried.backend_completed_count() == 1 && unavailable.same_persisted_bytes(control),
                "restored dependency recovers exact obligations");
        for (std::uint64_t sequence = 1; sequence <= 819; ++sequence) {
            std::string recovered_key;
            Bytes recovered_payload;
            bool found = false;
            bool completed = false;
            require(make_event(sequence, recovered_key, recovered_payload) &&
                    retried.contains(recovered_key, found, &recovered_payload) == IdentityLookup::Found && found &&
                    retried.backend_completed(recovered_key, completed) && completed == (sequence == 1),
                    "restored dependency preserves each original identity and completion obligation");
        }
        require(unavailable.same_persisted_bytes(control), "inventory validation is read only");
    }

    RetirementAuthorization authorization;
    authorization.checkpoint_boundary = 818;
    authorization.authenticated_report_generation = reference.generation;
    authorization.authenticated_report_digest = reference.digest;
    authorization.node_retired = [](void*, std::uint64_t, const std::string&, const Bytes&) { return true; };
    for (bool after_write : {false, true}) {
        MemorySegments interrupted = flash;
        DurableEventOutbox transition(interrupted, crypto, key);
        require(transition.recover() == OutboxRecovery::Ready, "F09 eligible legacy reset source");
        interrupted.completion_publication_failure_once = !after_write;
        interrupted.completion_publication_failure_after_write = after_write;
        require(transition.reclaim_completion_metadata(authorization) == ReclaimResult::RestartRequired &&
                !transition.healthy(), "F09 interrupted legacy reset closes mutation");
        DurableEventOutbox recovered(interrupted, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready && recovered.record_count() == 818 &&
                recovered.backend_completed_count() == 1 && recovered.completion_bytes() == 0 &&
                recovered.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::Committed,
                "F09 authenticated pending legacy reset resumes exact obligations");
        DurableEventOutbox reopened(interrupted, crypto, key);
        require(reopened.recover() == OutboxRecovery::Ready && reopened.record_count() == 819 &&
                reopened.backend_completed_count() == 1, "F09 legacy reset repeated restart");
        for (std::uint64_t sequence = 1; sequence <= 819; ++sequence) {
            std::string event_key;
            Bytes payload;
            bool retained = false, completed = false;
            require(make_event(sequence, event_key, payload) &&
                    reopened.contains(event_key, retained, &payload) == IdentityLookup::Found && retained &&
                    reopened.backend_completed(event_key, completed) && completed == (sequence == 1),
                    "F09 legacy reset preserves every retained identity and obligation");
        }
    }
    const auto before_reset = flash;
    require(writer.reclaim_completion_metadata(authorization) == ReclaimResult::Reclaimed,
            "writer publishes authenticated completion snapshot");
    std::cout << "GS117 F09 legacy reset eligibility control PASS cuts=2 root_bytes="
              << flash.root_write_bytes - before_reset.root_write_bytes
              << " completion_head_bytes=" << flash.completion_head_write_bytes - before_reset.completion_head_write_bytes
              << " body_bytes=" << flash.body_write_bytes - before_reset.body_write_bytes << '\n';
    require(writer.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::Committed,
            "append after snapshot");
    {
        DurableEventOutbox reopened(flash, crypto, key);
        require(reopened.recover() == OutboxRecovery::Ready && reopened.record_count() == 819 &&
                reopened.backend_completed_count() == 1, "819/818 valid snapshot control");
    }
    // F09: ordinary fence publication must work even when neither existing
    // reclamation transaction is eligible. Exercise the real writer APIs on
    // copies of the healthy legacy snapshot; never manufacture retirement.
    {
        MemorySegments candidate = flash;
        DurableEventOutbox legacy(candidate, crypto, key);
        require(legacy.recover() == OutboxRecovery::Ready, "F09 legacy recovery");
        BodyCompactionStats stats;
        require(legacy.compact_event_bodies(authorization, stats) == ReclaimResult::DisabledByRetentionGate &&
                candidate.same_persisted_bytes(flash), "F09 v4 cannot require body retirement activation");
        require(legacy.reclaim_completion_metadata(authorization) == ReclaimResult::NoRecords &&
                candidate.same_persisted_bytes(flash), "F09 empty receipt stream cannot be reclaimed");
        require(legacy.mark_backend_completed(last_key), "F09 new receipt obligation");
        const MemorySegments with_receipt = candidate;
        require(legacy.reclaim_completion_metadata(authorization) == ReclaimResult::CheckpointBehind &&
                candidate.same_persisted_bytes(with_receipt), "F09 legacy reset cannot cross checkpoint");

        // Synthetic eligible-policy controls distinguish the checkpoint, proof
        // and workspace constraints from the disabled product default.
        OutboxLimits eligible_limits;
        eligible_limits.body_retirement_enabled = true;
        auto eligible = authorization;
        eligible.post_sync_retention_satisfied = true;
        eligible.authority_current = [](void*) { return true; };
        DurableEventOutbox eligible_writer(candidate, crypto, key, eligible_limits);
        require(eligible_writer.recover() == OutboxRecovery::Ready, "F09 eligible policy control");
        require(eligible_writer.compact_event_bodies(eligible, stats) == ReclaimResult::CheckpointBehind &&
                candidate.same_persisted_bytes(with_receipt), "F09 v4 cannot cross checkpoint");
        eligible.checkpoint_boundary = 819;
        eligible.node_retired = [](void*, std::uint64_t, const std::string&, const Bytes&) { return false; };
        require(eligible_writer.compact_event_bodies(eligible, stats) == ReclaimResult::NoRecords &&
                candidate.same_persisted_bytes(with_receipt), "F09 v4 cannot force retirement");
        require(eligible_writer.reclaim_completion_metadata(eligible) == ReclaimResult::MissingNodeRetirementProof &&
                candidate.same_persisted_bytes(with_receipt), "F09 legacy reset cannot substitute unproved receipts");
        eligible.node_retired = authorization.node_retired;
        require(eligible_writer.compact_event_bodies(eligible, stats) == ReclaimResult::InsufficientWorkspace &&
                stats.temporary_required_bytes > stats.retained_body_bytes &&
                candidate.same_persisted_bytes(with_receipt), "F09 v4 needs verified copy workspace");
        std::cout << "GS117 F09 reclamation eligibility PASS records=819 checkpoint=818"
                  << " v4_copy_workspace_bytes=" << stats.temporary_required_bytes
                  << " v4_retained_body_bytes=" << stats.retained_body_bytes << '\n';
    }
    reference.bank = 1;
    reference.generation = 2;
    reference.digest.fill(0x32);
    for (bool after_write : {false, true}) {
        MemorySegments interrupted = flash;
        DurableEventOutbox transition(interrupted, crypto, key);
        require(transition.recover() == OutboxRecovery::Ready, "legacy snapshot before migration cut");
        interrupted.lifecycle_failure_before_write = !after_write;
        interrupted.lifecycle_failure_after_write = after_write;
        require(!transition.publish_replay_fence(7, reference, 818) && !transition.healthy(),
                "uncertain fence publication closes mutation");
        DurableEventOutbox recovered(interrupted, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready && recovered.record_count() == 819 &&
                recovered.backend_completed_count() == 1 &&
                recovered.replay_fence_matches(7, reference) == after_write,
                "either selected root preserves completion across cut");
    }
    {
        MemorySegments nonempty = flash;
        DurableEventOutbox transition(nonempty, crypto, key);
        require(transition.recover() == OutboxRecovery::Ready &&
                transition.mark_backend_completed(last_key) &&
                transition.publish_replay_fence(7, reference, 818),
                "migrate legacy nonempty receipt stream");
        DurableEventOutbox recovered(nonempty, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready && recovered.backend_completed_count() == 2,
                "nonempty stream retained across fence migration");
    }
    const auto before_fence = flash;
    require(writer.publish_replay_fence(7, reference, 818),
            "later checkpoint reference advances lifecycle root");
    {
        Bytes root;
        require(flash.read_lifecycle_root(root, found) && found && root.size() > 4 && root[4] == 5,
                "independent completion generation is selected in authenticated v5 root");
        require(flash.root_write_bytes - before_fence.root_write_bytes == root.size() &&
                flash.body_write_bytes == before_fence.body_write_bytes &&
                flash.receipt_write_bytes == before_fence.receipt_write_bytes &&
                flash.completion_head_write_bytes == before_fence.completion_head_write_bytes,
                "F09 v5 fence needs only the authenticated root write");
        std::cout << "GS117 F09 fence publication PASS root_bytes=" << root.size()
                  << " body_bytes=0 receipt_bytes=0 completion_head_bytes=0\n";
        MemorySegments corrupt_root = flash;
        root.back() ^= 1U;
        require(corrupt_root.publish_lifecycle_root(root), "test fixture corrupts v5 root authentication");
        DurableEventOutbox rejected_root(corrupt_root, crypto, key);
        require(rejected_root.recover() == OutboxRecovery::IntegrityFailure && !rejected_root.healthy(),
                "v5 root with invalid HMAC remains fail closed");
    }
    DurableEventOutbox after_fence(flash, crypto, key);
    const auto reopened_status = after_fence.recover();
    require(reopened_status == OutboxRecovery::Ready && after_fence.record_count() == 819 &&
            after_fence.backend_completed_count() == 1,
            "valid fence advancement must preserve completion snapshot recovery");
    Bytes old_head;
    require(flash.read_completion_publication(old_head, found) && found, "save prior stream head in fixture");
    require(after_fence.mark_backend_completed(last_key), "new completion in independent stream");
    reference.generation = 3;
    reference.bank = 2;
    reference.digest.fill(0x33);
    require(after_fence.publish_replay_fence(7, reference, 819), "second independent fence advance");
    DurableEventOutbox advanced(flash, crypto, key);
    require(advanced.recover() == OutboxRecovery::Ready && advanced.backend_completed_count() == 2,
            "new receipt and snapshot survive repeated fence advances");
    authorization.checkpoint_boundary = 819;
    authorization.authenticated_report_generation = reference.generation;
    authorization.authenticated_report_digest = reference.digest;
    {
        MemorySegments interrupted = flash;
        DurableEventOutbox transition(interrupted, crypto, key);
        require(transition.recover() == OutboxRecovery::Ready, "independent stream before reset cut");
        interrupted.completion_publication_failure_once = true;
        require(transition.reclaim_completion_metadata(authorization) == ReclaimResult::RestartRequired,
                "pending root selected before interrupted head replacement");
        DurableEventOutbox recovered(interrupted, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready && recovered.backend_completed_count() == 2,
                "pending independent stream reset resumes with exact completions");
    }
    require(advanced.reclaim_completion_metadata(authorization) == ReclaimResult::Reclaimed,
            "reset independent completion stream through existing transaction");
    DurableEventOutbox reset(flash, crypto, key);
    require(reset.recover() == OutboxRecovery::Ready && reset.backend_completed_count() == 2,
            "new stream generation preserves both completed obligations");
    MemorySegments stale = flash;
    require(stale.publish_completion_publication(old_head), "fixture selects authenticated older head");
    const MemorySegments stale_before = stale;
    DurableEventOutbox rejected(stale, crypto, key);
    require(rejected.recover() == OutboxRecovery::IntegrityFailure && !rejected.healthy(),
            "older completion generation remains rejected");
    require(rejected.append(last_key, last_payload, AdmissionClass::Protected) == OutboxAdmission::RestartRequired &&
            !rejected.mark_backend_completed(last_key) && stale.same_persisted_bytes(stale_before),
            "authenticated stale generation prevents all attempted admission and completion");
    DurableEventOutbox stale_retry(stale, crypto, key);
    require(stale_retry.recover() == OutboxRecovery::IntegrityFailure && !stale_retry.healthy() &&
            stale.same_persisted_bytes(stale_before), "authenticated stale head cannot trigger a repair");
    if (require_corrected_generation_contract)
        std::cout << "GS117 completion generation contract PASS\n";
    else
        std::cout << "GS117 completion publication 819/818 and generation contract PASS\n";
}

void recovery_window_faults(gs::host::security::OpenSslCommissioningCrypto& crypto,
                            const Key32& key) {
    OutboxLimits limits;
    limits.segment_bytes = 2048;
    limits.protected_capacity_bytes = 0; // Small synthetic segment-boundary fixture.
    MemorySegments flash(4U * 1024U * 1024U, limits.segment_count);
    std::vector<std::string> keys;
    std::vector<Bytes> payloads;
    {
        DurableEventOutbox writer(flash, crypto, key, limits);
        require(writer.recover() == OutboxRecovery::Empty, "window fixture empty");
        for (std::uint64_t sequence = 1; sequence <= 48; ++sequence) {
            std::string event_key;
            Bytes payload;
            require(make_event(sequence, event_key, payload), "window event fixture");
            // Exercise the full-frame direct-read fallback as well as small
            // frames crossing window and segment boundaries.
            if (sequence % 12 == 0) payload.resize(limits.maximum_payload_bytes, 0x5a);
            require(writer.append(event_key, payload, AdmissionClass::Protected) ==
                    OutboxAdmission::Committed, "window fixture append");
            if (sequence % 2 == 0)
                require(writer.mark_backend_completed(event_key), "window fixture completion");
            keys.push_back(event_key);
            payloads.push_back(payload);
        }
    }
    const MemorySegments persisted = flash;
    for (unsigned variant = 0; variant < 4; ++variant) {
        MemorySegments failed_store = persisted;
        failed_store.segment_read_calls = failed_store.completion_read_calls = 0;
        if (variant == 0) failed_store.fail_segment_read_at = 2;
        if (variant == 1) failed_store.short_segment_read_at = 2;
        if (variant == 2) failed_store.fail_completion_read_at = 1;
        if (variant == 3) failed_store.short_completion_read_at = 1;
        DurableEventOutbox failed(failed_store, crypto, key, limits);
        const auto result = failed.recover();
        require((result == OutboxRecovery::StorageFailure ||
                 result == OutboxRecovery::IntegrityFailure) && !failed.healthy() &&
                failed_store.same_persisted_bytes(persisted), "window I/O failure remains closed");
        require(failed.append(keys.front(), payloads.front(), AdmissionClass::Protected) ==
                OutboxAdmission::RestartRequired && !failed.mark_backend_completed(keys.front()) &&
                failed_store.same_persisted_bytes(persisted), "window failure closes mutation");
        failed_store.fail_segment_read_at = failed_store.short_segment_read_at = 0;
        failed_store.fail_completion_read_at = failed_store.short_completion_read_at = 0;
        for (unsigned boot = 0; boot < 2; ++boot) {
            DurableEventOutbox recovered(failed_store, crypto, key, limits);
            require(recovered.recover() == OutboxRecovery::Ready &&
                    recovered.record_count() == keys.size() &&
                    recovered.backend_completed_count() == keys.size() / 2,
                    "window repeated recovery exact inventory");
            for (std::size_t i = 0; i < keys.size(); ++i) {
                bool found = false, completed = false;
                require(recovered.contains(keys[i], found, &payloads[i]) ==
                        IdentityLookup::Found && found &&
                        recovered.backend_completed(keys[i], completed) && completed == (i % 2 == 1),
                        "window recovery exact body and completion");
            }
            require(failed_store.same_persisted_bytes(persisted),
                    "window recovery preserves persisted bytes");
        }
    }
    std::cout << "GS117 F03 WINDOW recovery faults PASS variants=4 boots=2 records=48\n";
}

void recovery_cached_pacing() {
    gs::hub::storage::NativeRecoveryReadBudget budget;
    std::uint64_t now = 0;
    const auto clock = [&] { return now; };
    const auto pause = [&] { now += 1000; };
    budget.begin(now);
    for (unsigned i = 0; i < budget.operations_per_pause; ++i)
        budget.read_boundary(pause, clock);
    require(budget.pauses() == 1 && budget.attempts() == 0 &&
            budget.retries() == 0 && budget.read_elapsed_us() == 0,
            "cached reads preserve cooperative operation boundary without false I/O attempts");
    now += budget.pause_interval_us;
    budget.read_boundary(pause, clock);
    require(budget.pauses() == 2 && budget.pause_elapsed_us() == 2000,
            "cached reads preserve cooperative elapsed boundary");
    budget.end();
    budget.read_boundary(pause, clock);
    require(budget.pauses() == 2, "cached read outside startup does not pause");
    budget.begin(now);
    for (unsigned i = 0; i < budget.operations_per_pause; ++i) {
        if (i % 2 == 0) budget.read_boundary(pause, clock);
        else require(budget.read_only([] { return 0; }, [](int rc) { return rc != 0; },
                                     pause, clock) == 0, "interleaved physical read succeeds");
    }
    require(budget.pauses() == 1 && budget.attempts() == budget.operations_per_pause / 2,
            "cached and physical reads share the same cooperative operation budget");
    std::cout << "GS117 F03 WINDOW pacing PASS\n";
}

void native_recovery_read_workload(gs::host::security::OpenSslCommissioningCrypto& crypto,
                                   const Key32& key, bool repeated = false) {
    const std::vector<std::uint64_t> counts = repeated
        ? std::vector<std::uint64_t>{1, 100, 523, 819, 1024, 2048, 4096}
        : std::vector<std::uint64_t>{1, 100, 523, 819, 1024};
    for (const auto count : counts) {
        MemorySegments flash(4U * 1024U * 1024U, 16);
        {
            DurableEventOutbox writer(flash, crypto, key);
            require(writer.recover() == OutboxRecovery::Empty, "read workload empty");
            for (std::uint64_t sequence = 1; sequence <= count; ++sequence) {
                std::string event_key;
                Bytes payload;
                require(make_event(sequence, event_key, payload) &&
                        writer.append(event_key, payload, AdmissionClass::Protected) == OutboxAdmission::Committed,
                        "read workload event committed");
                if (sequence % 2 == 0)
                    require(writer.mark_backend_completed(event_key), "read workload completion committed");
            }
        }
        const MemorySegments persisted = flash;
        std::vector<std::int64_t> samples;
        for (unsigned sample = 0; sample < (repeated ? 7U : 1U); ++sample) {
            flash.segment_stat_calls = flash.segment_read_calls = flash.completion_read_calls = 0;
            flash.cached_read_boundaries = flash.segment_read_bytes = flash.completion_read_bytes = 0;
            DurableEventOutbox recovered(flash, crypto, key);
            const auto started = std::chrono::steady_clock::now();
            require(recovered.recover() == OutboxRecovery::Ready && recovered.record_count() == count &&
                    recovered.backend_completed_count() == count / 2, "read workload exact recovery");
            const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started).count();
            require(flash.segment_stat_calls <= 17, "recovery reuses validated segment inventory");
            require(flash.segment_read_calls + flash.completion_read_calls + flash.cached_read_boundaries ==
                    2 * count + 3 * (count / 2), "window preserves each logical scan read boundary");
            require(flash.segment_read_calls <= count &&
                    flash.completion_read_calls <= count / 4 + 1,
                    "bounded sequential read reduction for recovery workload");
            require(flash.same_persisted_bytes(persisted), "healthy recovery preserves workload bytes");
            samples.push_back(elapsed);
            std::cout << "GS117 NATIVE HOST READ WORKLOAD records=" << count
                      << " segment_stat=" << flash.segment_stat_calls
                      << " segment_reads=" << flash.segment_read_calls
                      << " completion_reads=" << flash.completion_read_calls
                      << " cached_boundaries=" << flash.cached_read_boundaries
                      << " segment_bytes_read=" << flash.segment_read_bytes
                      << " completion_bytes_read=" << flash.completion_read_bytes
                      << " elapsed_us=" << elapsed << '\n';
        }
        if (repeated) {
            std::sort(samples.begin(), samples.end());
            std::cout << "GS117 NATIVE HOST DISTRIBUTION records=" << count
                      << " samples=" << samples.size() << " min_us=" << samples.front()
                      << " median_us=" << samples[samples.size() / 2]
                      << " max_us=" << samples.back() << '\n';
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        gs::host::security::OpenSslCommissioningCrypto crypto;
        const auto key = test_key();
        if (argc == 2 && std::string(argv[1]) == "--completion-generation-contract") {
            completion_publication_recovery_characterization(crypto, key, true);
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--native-recovery-workload") {
            native_recovery_read_workload(crypto, key, true);
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--recovery-window-contract") {
            recovery_window_faults(crypto, key);
            recovery_cached_pacing();
            return 0;
        }
        std::uint64_t completion_records = 0;
        std::uint64_t completion_bytes = 0;
        const auto stress_frame_bytes = scalable_append_and_reboot(
            crypto, key, completion_records, completion_bytes);
        capacity_reserve(crypto, key);
        interrupted_write_and_sync(crypto, key);
        publication_recovery(crypto, key);
        corruption_fails_closed(crypto, key);
        completion_publication_recovery_characterization(crypto, key);
        recovery_window_faults(crypto, key);
        recovery_cached_pacing();
        native_recovery_read_workload(crypto, key);
        std::cout << "durable_event_outbox_validation=PASS records=6556 frame_bytes="
                  << stress_frame_bytes << " completion_records=" << completion_records
                  << " completion_bytes=" << completion_bytes << " scenarios=6\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "durable_event_outbox_validation=FAIL reason=" << error.what() << '\n';
        return 1;
    }
}
