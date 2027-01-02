#pragma once

#include "storage/node_store.hpp"
#include "firmware/common/security/association_persistence.hpp"
#include <memory>
#include <new>

namespace gs::node {
struct NodeRuntimeRecoveryState;

// One serialized owner. Banks are bounded flash extents; root replacement
// uses the existing atomic security-blob contract. Never format on recovery.
class NodeJournalBanks {
public:
    virtual ~NodeJournalBanks() = default;
    virtual std::uint32_t bank_capacity() const = 0;
    virtual bool read(std::uint8_t bank, std::uint32_t offset,
                      std::uint8_t* out, std::size_t bytes) = 0;
    virtual bool append(std::uint8_t bank, std::uint32_t offset,
                        const security::Bytes&) = 0;
    virtual bool sync(std::uint8_t bank) = 0;
    virtual bool erase(std::uint8_t bank) = 0;
    virtual bool empty(std::uint8_t bank, bool&) = 0;
};

enum class JournalFailure { None, RetryableIo, IntegrityFailure, Rejected };

class NodeFlashJournal final : public NodeInventory {
public:
    NodeFlashJournal(security::CommissioningCrypto&, NodeJournalBanks&,
                     security::SecurityBlobStore&, const security::Key32&,
                     std::string home, std::string hub, std::string node,
                     std::size_t capacity = 1024, bool activity_checkpoint_candidate = false);
    ~NodeFlashJournal();
    NodeFlashJournal(const NodeFlashJournal&) = delete;
    NodeFlashJournal& operator=(const NodeFlashJournal&) = delete;
    // Missing root is never implicitly initialized; caller must independently
    // establish that both extents are new before explicit initialization.
    bool initialize_empty();
    bool recover() override;
    bool compact();
    bool load_metadata(NodeRuntimeRecoveryState&) const;
    bool save_metadata(const NodeRuntimeRecoveryState&);
    bool can_append(EventKind) const override;
    bool append(const DomainEvent&) override;
    bool retire(const EventKey&, AckClass) override;
    bool contains(const EventKey&) const override;
    bool read_at(std::size_t, DomainEvent&) const override;
    bool key_at(std::size_t, EventKey&, EventKind&) const override;
    bool admission_highwater(std::uint64_t session,
                             std::uint64_t& sequence) const override;
    std::size_t size() const override { return index_.size(); }
    std::size_t capacity() const override { return capacity_; }
    bool healthy() const override { return healthy_; }
    JournalFailure last_failure() const { return last_failure_; }
    std::uint32_t selected_bytes() const { return root_.bytes; }
    std::size_t index_bytes() const { return index_.capacity() * sizeof(Row); }
    std::uint64_t generation() const { return root_.generation; }

private:
    struct Row {
        std::uint64_t session, sequence;
        std::uint32_t offset;
        std::uint16_t bytes;
        EventKind kind;
    };
    // Large index allocations fail as an ordinary admission/recovery refusal,
    // rather than aborting an ESP-IDF build with exceptions disabled.
    class Index {
    public:
        bool reserve(std::size_t count) {
            std::unique_ptr<Row[]> rows(new(std::nothrow) Row[count]);
            if (!rows) return false;
            rows_=std::move(rows); capacity_=count; size_=0; return true;
        }
        Row* begin() { return rows_.get(); }
        const Row* begin() const { return rows_.get(); }
        Row* end() { return size_ ? rows_.get()+size_ : rows_.get(); }
        const Row* end() const { return size_ ? rows_.get()+size_ : rows_.get(); }
        Row& operator[](std::size_t i) { return rows_[i]; }
        const Row& operator[](std::size_t i) const { return rows_[i]; }
        std::size_t size() const { return size_; }
        std::size_t capacity() const { return capacity_; }
        void clear() { size_=0; }
        void push_back(Row row) { rows_[size_++]=row; }
        void erase(Row* row) {
            for (auto* next=row+1;next!=end();++next) *(next-1)=*next;
            --size_;
        }
        void swap(Index& other) {
            rows_.swap(other.rows_); std::swap(size_,other.size_);
            std::swap(capacity_,other.capacity_);
        }
    private:
        std::unique_ptr<Row[]> rows_;
        std::size_t size_{0},capacity_{0};
    };
    struct Root {
        std::uint8_t bank{0};
        std::uint32_t bytes{0}, frames{0};
        std::uint64_t generation{0}, session{0}, sequence{0};
        std::uint64_t boot{0}, report{0};
        std::uint32_t epoch{0};
        bool gap{false};
        security::Key32 chain{};
        bool activity_format{false};
        security::Bytes activity_cipher;
    };
    bool seal(std::uint8_t, const security::Bytes&, security::Bytes&, std::size_t limit = 192) const;
    bool open(const security::Bytes&, std::uint8_t&, security::Bytes&, std::size_t limit = 192) const;
    bool root_blob(const Root&, security::Bytes&) const;
    bool parse_root(const security::Bytes&, Root&) const;
    bool publish(const Root&);
    bool selected();
    bool extend(Root&, const security::Bytes&);
    bool frame_at(std::uint8_t, std::uint32_t, std::uint32_t,
                  security::Bytes&) const;
    bool commit(std::uint8_t, const security::Bytes&, Root&);
    security::CommissioningCrypto& crypto_;
    NodeJournalBanks& banks_;
    security::SecurityBlobStore& roots_;
    security::Key32 key_;
    security::Bytes authority_;
    std::string node_;
    std::size_t capacity_;
    bool activity_checkpoint_candidate_;
    Index index_;
    Root root_;
    std::optional<Root> uncertain_metadata_;
    mutable JournalFailure last_failure_{JournalFailure::None};
    mutable bool healthy_{false};
    bool copy_before_append_{false};
};
} // namespace gs::node
