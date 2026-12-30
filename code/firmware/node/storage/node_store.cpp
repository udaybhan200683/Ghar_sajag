// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module N05 Node storage
// @requirements E02, E05, NFR-03
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// Business events are retained while ordinary heartbeats need not be journalled in the same way. A full
// store raises a gap requirement. In the current composition a stored event can remain after transmit
// enqueue fails; do not retry by recording a fresh event, because that changes identity. Add a
// replay/refill path.

#include "storage/node_store.hpp"
#include "gs/logging.hpp"

#include <algorithm>

namespace gs::node {

NodeStore::NodeStore(std::size_t capacity, NodeInventory* inventory)
    : capacity_(inventory ? inventory->capacity() : capacity), inventory_(inventory) {
    GS_TRACE(gs::log::Category::Storage, "N05", "NodeStore.enter", "-");}

bool NodeStore::can_append(EventKind kind) const {
    if (inventory_) return inventory_->healthy() && inventory_->can_append(kind);
    if (!is_business_event(kind)) return true;
    const std::size_t priority_reserve = std::min<std::size_t>(4U, capacity_ / 4U);
    const std::size_t ordinary_limit = capacity_ - priority_reserve;
    if (records_.size() >= capacity_) return false;
    if (!is_ordinary_motion(kind)) return true;
    const auto ordinary_count = static_cast<std::size_t>(std::count_if(
        records_.begin(), records_.end(),
        [](const DomainEvent& event) { return is_ordinary_motion(event.kind); }));
    return ordinary_count < ordinary_limit;
}

bool NodeStore::recover_inventory() {
    return inventory_ != nullptr && inventory_->recover();
}

bool NodeStore::admission_highwater(std::uint64_t session,
                                    std::uint64_t& sequence) const {
    return inventory_ != nullptr && inventory_->admission_highwater(session, sequence);
}

// @requirements E02, E05, NFR-03
// Retain business events independently from radio retry slots and preserve
// protected inventory capacity for non-motion obligations.
bool NodeStore::append(const DomainEvent& event) {
    GS_TRACE(gs::log::Category::Storage, "N05", "append.enter", "-");
    if (!is_business_event(event.kind)) return true;
    if (inventory_) {
        const bool accepted = inventory_->append(event);
        if (!accepted) gap_marker_required_ = true;
        return accepted;
    }
    const auto duplicate = std::any_of(records_.begin(), records_.end(), [&event](const DomainEvent& existing) {
        return existing.key.str() == event.key.str();
    });
    if (duplicate) return true;
    if (!can_append(event.kind)) {
        gap_marker_required_ = true;
        GS_ERROR(gs::log::Category::Storage, "N05", "append.failed", "capacity_exhausted");
        return false;
    }
    records_.push_back(event);
    return true;
}

// @requirements E02, E05, NFR-03
// Apply the explicit acknowledgement policy; resident check-in and caregiver acknowledgement remain
// separate concepts.
bool NodeStore::acknowledge(const EventKey& key, AckClass ack) {
    GS_TRACE(gs::log::Category::Storage, "N05", "acknowledge.enter", "-");
    if (ack != AckClass::Durable && ack != AckClass::DiscardedPolicy) return false;
    if (inventory_) return inventory_->retire(key, ack);
    auto it = std::find_if(records_.begin(), records_.end(), [&key](const DomainEvent& event) {
        return event.key.str() == key.str();
    });
    if (it == records_.end()) return false;
    records_.erase(it);
    return true;
}

bool NodeStore::contains(const EventKey& key) const {
    if (inventory_) return inventory_->contains(key);
    return std::any_of(records_.begin(), records_.end(), [&key](const DomainEvent& event) {
        return event.key.source_id == key.source_id &&
               event.key.session_id == key.session_id &&
               event.key.sequence == key.sequence &&
               event.key.physical_device_id == key.physical_device_id;
    });
}

std::optional<DomainEvent> NodeStore::oldest() const {
    GS_TRACE(gs::log::Category::Storage, "N05", "oldest.enter", "-");
    if (inventory_) {
        DomainEvent event;
        if (!inventory_->read_at(0, event)) return std::nullopt;
        return event;
    }
    if (records_.empty()) return std::nullopt;
    return records_.front();
}

std::vector<DomainEvent> NodeStore::retained_snapshot() const {
    if (inventory_) {
        std::vector<DomainEvent> result;
        result.reserve(size());
        for (std::size_t i = 0; i < size(); ++i) {
            DomainEvent event;
            if (!inventory_->read_at(i, event)) return {};
            result.push_back(std::move(event));
        }
        return result;
    }
    return {records_.begin(), records_.end()};
}

bool NodeStore::read_at(std::size_t index, DomainEvent& event) const {
    if (inventory_) return inventory_->read_at(index, event);
    if (index >= records_.size()) return false;
    event = records_[index];
    return true;
}

bool NodeStore::key_at(std::size_t index, EventKey& key, EventKind& kind) const {
    if (inventory_) return inventory_->key_at(index, key, kind);
    if (index >= records_.size()) return false;
    key = records_[index].key; kind = records_[index].kind; return true;
}

}  // namespace gs::node
