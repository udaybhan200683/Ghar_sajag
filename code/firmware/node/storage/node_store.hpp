// Ghar Sajag traceability edition 2.0 | source release 1.4.2
// @module N05 Node storage
// @requirements E02, E05, NFR-03
// Requirement links identify design responsibility, not completed acceptance coverage.
// See docs/progress/Requirement_Traceability.csv and the v2.0 LLD for boundaries.
// Business events are retained independently from the bounded radio retry
// window. A full store raises a gap requirement; NodeRuntime owns refill and
// owner-persisted publication before any queued copy can reach the adapter.

#pragma once

#include "gs/domain.hpp"

#include <cstddef>
#include <deque>
#include <optional>
#include <vector>

namespace gs::node {

// Single-owner inventory contract. Implementations must finish durable
// publication before append/retire returns success. Indexed reads stream one
// payload; runtime refill must never materialize the complete flash backlog.
class NodeInventory {
public:
    virtual ~NodeInventory() = default;
    // Re-read the authenticated selected root after a transient storage error.
    // Recovery must publish a complete inventory or leave the owner unhealthy.
    virtual bool recover() = 0;
    virtual bool can_append(EventKind) const = 0;
    virtual bool append(const DomainEvent&) = 0;
    virtual bool retire(const EventKey&, AckClass) = 0;
    virtual bool contains(const EventKey&) const = 0;
    virtual bool read_at(std::size_t, DomainEvent&) const = 0;
    virtual bool key_at(std::size_t, EventKey&, EventKind&) const = 0;
    virtual bool admission_highwater(std::uint64_t session,
                                     std::uint64_t& sequence) const = 0;
    virtual std::size_t size() const = 0;
    virtual std::size_t capacity() const = 0;
    virtual bool healthy() const = 0;
};

class NodeStore {
public:
    explicit NodeStore(std::size_t capacity = 32, NodeInventory* inventory = nullptr);
    // @requirements E02, E05, NFR-03
    // Retain a business event before sending it and surface capacity exhaustion instead of silently
    // dropping evidence.
    bool append(const DomainEvent& event);
    bool can_append(EventKind kind) const;
    bool recover_inventory();
    bool admission_highwater(std::uint64_t session, std::uint64_t& sequence) const;
    // @requirements E02, E05, NFR-03
    // Apply the explicit acknowledgement policy; resident check-in and caregiver acknowledgement remain
    // separate concepts.
    bool acknowledge(const EventKey& key, AckClass ack);
    bool contains(const EventKey& key) const;
    std::optional<DomainEvent> oldest() const;
    std::vector<DomainEvent> retained_snapshot() const;
    bool gap_marker_required() const { return gap_marker_required_; }
    void clear_gap_marker() { gap_marker_required_ = false; }
    void restore_gap_marker(bool required) { gap_marker_required_ = required; }
    std::size_t size() const { return inventory_ ? inventory_->size() : records_.size(); }
    std::size_t capacity() const { return capacity_; }
    bool read_at(std::size_t, DomainEvent&) const;
    bool key_at(std::size_t, EventKey&, EventKind&) const;
    bool healthy() const { return !inventory_ || inventory_->healthy(); }

private:
    std::size_t capacity_;
    NodeInventory* inventory_;
    std::deque<DomainEvent> records_;
    bool gap_marker_required_{false};
};

}  // namespace gs::node
