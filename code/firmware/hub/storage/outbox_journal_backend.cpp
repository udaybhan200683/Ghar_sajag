#include "storage/outbox_journal_backend.hpp"

#include <algorithm>
#include <limits>

namespace gs::hub::storage {
namespace {
void clear_plaintext(security::Bytes& bytes) {
    volatile std::uint8_t* data = bytes.data();
    for (std::size_t i = 0; i < bytes.size(); ++i) data[i] = 0;
    bytes.clear();
}

struct VisitContext {
    JournalEventBackend::OrdinalEventVisitor visitor;
    void* context;
};

bool decode_and_visit(void* opaque, std::uint64_t ordinal,
                      const std::string& canonical_key,
                      const security::Bytes& payload) {
    auto& visit = *static_cast<VisitContext*>(opaque);
    DomainEvent event;
    if (!HubJournal::decode_event_payload(payload, event) ||
        event.key.str() != canonical_key) return false;
    return visit.visitor(visit.context, ordinal, event);
}

struct SequentialVisitContext {
    JournalEventBackend::EventVisitor visitor;
    void* context;
};

bool drop_ordinal(void* opaque, std::uint64_t,
                  const DomainEvent& event) {
    auto& visit = *static_cast<SequentialVisitContext*>(opaque);
    return visit.visitor(visit.context, event);
}
}  // namespace

std::size_t OutboxJournalBackend::size() const {
    const auto count = outbox_.record_count();
    return count > std::numeric_limits<std::size_t>::max()
        ? std::numeric_limits<std::size_t>::max()
        : static_cast<std::size_t>(count);
}

bool OutboxJournalBackend::admission_ready(const DomainEvent& event, std::uint64_t workspace,
                                          bool prepared_retry,
                                          std::uint64_t protected_intent_consumed) {
    security::Bytes payload;
    if (!HubJournal::encode_event_payload(event, payload)) return false;
    const bool ready = outbox_.admission_ready(event.key.str(), payload,
        is_ordinary_motion(event.kind) ? AdmissionClass::Ordinary : AdmissionClass::Protected,
        workspace, prepared_retry, nullptr, nullptr, protected_intent_consumed);
    clear_plaintext(payload);
    return ready;
}

CommitResult OutboxJournalBackend::commit(const DomainEvent& event, bool prepared_retry) {
    if (!outbox_.healthy()) return CommitResult::StorageFault;
    security::Bytes payload;
    if (!HubJournal::encode_event_payload(event, payload))
        return CommitResult::StorageFault;
    const auto admission_class = is_ordinary_motion(event.kind)
        ? AdmissionClass::Ordinary : AdmissionClass::Protected;
    const auto result = outbox_.append(event.key.str(), payload, admission_class, prepared_retry);
    clear_plaintext(payload);
    switch (result) {
        case OutboxAdmission::Committed: return CommitResult::Stored;
        case OutboxAdmission::Duplicate: return CommitResult::Duplicate;
        case OutboxAdmission::ReserveProtected:
        case OutboxAdmission::CapacityExhausted: return CommitResult::Full;
        case OutboxAdmission::IdentityConflict:
        case OutboxAdmission::InvalidRecord:
        case OutboxAdmission::IndexMemoryUnavailable:
        case OutboxAdmission::StorageFailure:
        case OutboxAdmission::MetadataPublicationFailure:
        case OutboxAdmission::IntegrityFailure:
        case OutboxAdmission::RestartRequired:
        case OutboxAdmission::UnsupportedConfiguration:
            return CommitResult::StorageFault;
    }
    return CommitResult::StorageFault;
}

bool OutboxJournalBackend::contains(const EventKey& key) {
    if (!outbox_.healthy()) return false;
    bool found = false;
    const auto result = outbox_.contains(key.str(), found);
    return result == IdentityLookup::Found && found;
}

bool OutboxJournalBackend::matches_event(const DomainEvent& event) {
    security::Bytes payload;
    if (!HubJournal::encode_event_payload(event, payload)) return false;
    bool matches = false;
    const auto result = outbox_.contains(event.key.str(), matches, &payload);
    clear_plaintext(payload);
    return result == IdentityLookup::Found && matches;
}

bool OutboxJournalBackend::for_each(EventVisitor visitor, void* context) {
    if (visitor == nullptr) return false;
    SequentialVisitContext visit{visitor, context};
    return for_each_with_ordinal(drop_ordinal, &visit);
}

bool OutboxJournalBackend::for_each_pending(EventVisitor visitor, void* context) {
    if (!visitor) return false;
    SequentialVisitContext sequential{visitor, context};
    VisitContext visit{drop_ordinal, &sequential};
    return outbox_.for_each_pending(decode_and_visit, &visit);
}

bool OutboxJournalBackend::for_each_with_ordinal(OrdinalEventVisitor visitor,
                                                void* context) {
    if (!outbox_.healthy() || visitor == nullptr) return false;
    VisitContext visit{visitor, context};
    return outbox_.for_each(decode_and_visit, &visit);
}

bool OutboxJournalBackend::semantic_retirement_checkpoint_digest(security::Key32& digest) const {
    return outbox_.semantic_retirement_checkpoint_digest(digest);
}

bool OutboxJournalBackend::semantic_body_retired_through(std::uint64_t ordinal) const {
    return outbox_.semantic_body_retired_through(ordinal);
}

bool OutboxJournalBackend::cloud_completed(const EventKey& key) const {
    if (!outbox_.healthy()) return false;
    bool completed = false;
    return outbox_.backend_completed(key.str(), completed) && completed;
}

std::size_t OutboxJournalBackend::cloud_completed_count() const {
    return outbox_.healthy() ? outbox_.backend_completed_count() : 0;
}

std::uint64_t OutboxJournalBackend::absent_body_retirement_boundary() const {
    return outbox_.healthy() ? outbox_.body_retirement_boundary() : 0;
}

std::uint64_t OutboxJournalBackend::backend_completion_retired_through() const {
    return outbox_.healthy() ? outbox_.retired_through() : 0;
}

bool OutboxJournalBackend::acknowledge_cloud(const EventKey& key) {
    return outbox_.healthy() && outbox_.mark_backend_completed(key.str());
}

}  // namespace gs::hub::storage
