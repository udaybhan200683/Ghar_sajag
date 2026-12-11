#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace gs::node {

// Pure scheduling decisions used by the existing radio owner. No radio or NVS
// operation occurs here, so the same boundaries can be exercised on the host.
struct SessionRecoveryPolicy {
    static constexpr std::int64_t contact_timeout_ms = 430000;
    static constexpr std::int64_t v2_fallback_ms = 30000;
    static constexpr std::int64_t initial_ambiguity_window_ms = 180000;
    static constexpr std::int64_t maximum_ambiguity_window_ms = 3600000;
    static constexpr std::int64_t active_contact_timeout_ms = 10000;

    static constexpr std::int64_t active_progress_timeout_ms = 120000;

    // Pending application traffic expects authenticated ACKs on every version.
    // Only idle health-heartbeat detection depends on the negotiated capability.
    static std::optional<std::int64_t> active_deadline(
                               std::int64_t first_attempt,
                               unsigned completed_attempts,
                               std::int64_t last_contact) {
        if (first_attempt < 0 || completed_attempts < 3) return std::nullopt;
        // Other authenticated traffic proves reachability, but cannot
        // postpone recovery indefinitely without durable event progress.
        return first_attempt + (last_contact > first_attempt
            ? active_progress_timeout_ms : active_contact_timeout_ms);
    }

    static bool idle_expired(bool negotiated, std::int64_t now,
                             std::int64_t last_contact) {
        return negotiated && last_contact >= 0 && now >= last_contact &&
               now - last_contact >= contact_timeout_ms;
    }

    static bool health_ack_matches(bool negotiated,
                                   std::optional<std::uint64_t> outstanding,
                                   std::uint64_t received) {
        return negotiated && outstanding.has_value() && received != 0 &&
               *outstanding == received;
    }

    static bool active_expired(std::int64_t now,
                               std::int64_t first_attempt,
                               unsigned completed_attempts,
                               std::int64_t last_contact) {
        const auto deadline = active_deadline(first_attempt, completed_attempts, last_contact);
        return deadline && now >= *deadline;
    }

    static bool may_fallback(bool pinned, bool authenticated_challenge,
                             std::uint8_t version, std::int64_t elapsed_ms) {
        return !pinned && !authenticated_challenge && version == 2 &&
               elapsed_ms >= v2_fallback_ms;
    }

    static bool ambiguity_expired(std::int64_t now, std::int64_t first_final,
                                   unsigned final_transmissions,
                                   std::int64_t window_ms) {
        return first_final >= 0 && now >= first_final &&
               final_transmissions >= 4 && now - first_final >= window_ms;
    }

    // A Hub rejects a replayed/stale Hello without a challenge. In that
    // state there is no Final transmission to drive ambiguity_expired(), so
    // the Node must advance its durable session after a bounded no-challenge
    // window while continuing its normal channel scan.
    static bool no_challenge_expired(std::int64_t now, std::int64_t hello_started,
                                     bool challenge_seen,
                                     std::int64_t window_ms) {
        return !challenge_seen && hello_started >= 0 && now >= hello_started &&
               window_ms > 0 && now - hello_started >= window_ms;
    }

    static std::int64_t next_ambiguity_window(std::int64_t current_ms) {
        return std::min(current_ms * 2, maximum_ambiguity_window_ms);
    }

    static std::int64_t retry_delay(unsigned attempt, std::uint64_t session) {
        constexpr std::int64_t delays[] = {1500, 3000, 10000, 20000, 40000, 60000};
        return delays[std::min<unsigned>(attempt, 5)] +
               static_cast<std::int64_t>((session * 37U + attempt * 17U) % 101U);
    }
};

}  // namespace gs::node
