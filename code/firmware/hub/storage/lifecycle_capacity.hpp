#pragma once

#include <algorithm>
#include <cstdint>
#include <mutex>

namespace gs::hub::storage {

// One owner transaction or maintenance operation may use the copy workspace.
// The counters are owned by the authenticated stores and read under this lock.
struct LifecycleCapacity {
    std::recursive_mutex mutex;
    const std::uint64_t* body_bytes{nullptr};
    const std::uint32_t* identity_bytes{nullptr};
    const std::uint64_t* receipt_bytes{nullptr};
    const std::uint64_t* future_receipt_bytes{nullptr};
    std::uint32_t body_segments{16};
    std::uint64_t protected_bytes{512U * 1024U};
    std::uint64_t protected_identity_bytes{256U * 402U};
    // Ten future nodes, three selected/fallback/staged 20KiB objects each,
    // plus one staging object. No future report writer is enabled by this.
    std::uint64_t report_bytes{620U * 1024U};
    std::uint64_t allocator_bytes{384U * 1024U};
    std::uint64_t checkpoint_bytes{136U * 1024U};
    std::uint64_t publication_bytes{128U * 1024U};

    static std::uint64_t rounded(std::uint64_t bytes) {
        return (bytes + 4095U) / 4096U * 4096U;
    }
    std::uint64_t copy_bytes(std::uint64_t body_growth = 0,
                             std::uint64_t identity_growth = 0) const {
        const auto body = body_bytes ? *body_bytes : 0;
        const auto identity = identity_bytes ? *identity_bytes : 0;
        return std::max<std::uint64_t>(rounded(body + body_growth) + body_segments * 4096ULL,
                        rounded(identity + identity_growth)) + 2U * 8192U;
    }
    std::uint64_t receipt_workspace() const {
        if (!receipt_bytes || !future_receipt_bytes) return 0;
        return rounded(*receipt_bytes + *future_receipt_bytes) - rounded(*receipt_bytes);
    }
    bool permits(std::uint64_t total, std::uint64_t used,
                 std::uint64_t growth, bool important,
                 std::uint64_t body_growth = 0,
                 std::uint64_t identity_growth = 0,
                 bool copying = false, bool include_receipts = true) const {
        if (used > total) return false;
        auto free = total - used;
        const std::uint64_t charges[] = {
            growth, report_bytes, allocator_bytes, checkpoint_bytes, publication_bytes,
            important ? 0 : protected_bytes,
            copying ? 0 : copy_bytes(body_growth, identity_growth),
            include_receipts ? receipt_workspace() : 0
        };
        for (const auto charge : charges) {
            if (charge > free) return false;
            free -= charge;
        }
        return true;
    }
};
} // namespace gs::hub::storage
