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
    const std::uint64_t* receipt_publication_bytes{nullptr};
    const std::uint32_t* intent_bytes{nullptr};
    const std::uint64_t* future_intent_completion_bytes{nullptr};
    const std::uint64_t* protected_intent_remaining_bytes{nullptr};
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
                             std::uint64_t identity_growth = 0,
                             std::uint64_t intent_growth = 0,
                             std::uint64_t intent_completion_growth = 0,
                             std::uint64_t intent_completion_release = 0) const {
        const auto body = body_bytes ? *body_bytes : 0;
        const auto identity = identity_bytes ? *identity_bytes : 0;
        const auto intents = intent_bytes ? *intent_bytes : 0;
        const auto completion = (future_intent_completion_bytes ?
            *future_intent_completion_bytes : 0) + intent_completion_growth;
        // Completion frames will become selected bytes before the alternate
        // bank can be copied. Their physical append and that later full copy
        // are independent obligations, including at a 4 KiB block edge.
        const auto eventual_intents = intents + intent_growth + completion -
            std::min(completion,intent_completion_release);
        return std::max({rounded(body + body_growth) +
                         static_cast<std::uint64_t>(body_segments) * 4096U,
                         rounded(identity + identity_growth), rounded(eventual_intents)}) + 2U * 8192U;
    }
    std::uint64_t receipt_workspace() const {
        if (!receipt_bytes || !future_receipt_bytes) return 0;
        const auto stream_growth =
            rounded(*receipt_bytes + *future_receipt_bytes) - rounded(*receipt_bytes);
        // The first selected completion also creates the authenticated head
        // object. Its allocator block is independent of the appended receipt
        // stream block. Once the head exists, replacement reuses that object
        // and this one-time escrow is released.
        const auto initial_head = *future_receipt_bytes != 0 && receipt_publication_bytes &&
            *receipt_publication_bytes == 0 ? 4096U : 0U;
        return stream_growth + initial_head;
    }
    std::uint64_t intent_completion_workspace(std::uint64_t growth = 0,
            std::uint64_t completion_growth = 0, std::uint64_t completion_release = 0) const {
        const auto bytes = (intent_bytes ? *intent_bytes : 0) + growth;
        const auto completion = (future_intent_completion_bytes ? *future_intent_completion_bytes : 0) + completion_growth;
        return rounded(bytes + completion - std::min(completion, completion_release)) - rounded(bytes);
    }
    bool permits(std::uint64_t total, std::uint64_t used,
                 std::uint64_t growth, bool important,
                 std::uint64_t body_growth = 0,
                 std::uint64_t identity_growth = 0,
                 bool copying = false, bool include_receipts = true,
                 std::uint64_t intent_growth = 0,
                 std::uint64_t intent_completion_growth = 0,
                 std::uint64_t intent_completion_release = 0,
                 std::uint64_t intent_protected_consumed = 0,
                 std::uint8_t* failed_charge = nullptr) const {
        if (failed_charge) *failed_charge=UINT8_MAX;
        if (used > total) return false;
        auto free = total - used;
        const std::uint64_t charges[] = {
            growth, report_bytes, allocator_bytes, checkpoint_bytes, publication_bytes,
            important ? 0 : protected_bytes,
            copying ? 0 : copy_bytes(body_growth, identity_growth, intent_growth,
                                      intent_completion_growth,intent_completion_release),
            include_receipts ? receipt_workspace() : 0,
            intent_completion_workspace(intent_growth,intent_completion_growth,intent_completion_release),
            (protected_intent_remaining_bytes ? *protected_intent_remaining_bytes : 0) -
                std::min(protected_intent_remaining_bytes ? *protected_intent_remaining_bytes : 0,
                         intent_protected_consumed)
        };
        for (std::size_t n=0;n<sizeof(charges)/sizeof(charges[0]);++n) {
            const auto charge=charges[n];
            if (charge > free) {
                if (failed_charge) *failed_charge=static_cast<std::uint8_t>(n);
                return false;
            }
            free -= charge;
        }
        return true;
    }
};
} // namespace gs::hub::storage
