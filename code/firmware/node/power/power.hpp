// Ghar Sajag / Parivar Sathi node power policy and energy estimator.
// Runtime prediction is model-based: board currents must be calibrated from bench measurements.
#pragma once

#include "gs/domain.hpp"
#include "gs/protocol.hpp"
#include "gs/activity_episode.hpp"
#include "power/session_recovery_policy.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace gs::node {

enum class BatteryBand { Unknown, Normal, Low, Critical };

struct BatteryReading {
    std::uint16_t millivolts{0};
    BatteryBand band{BatteryBand::Unknown};
    bool calibrated{false};
};

struct SleepPlan {
    Milliseconds wake_after_ms{60000};
    bool wake_on_pir{true};
    bool wake_on_reed{true};
};

// Cumulative counters emitted by node firmware.  deep_sleep_ms + awake_ms is
// elapsed device time; sensor/radio counters are subsets of awake time.
struct EnergyCounters {
    std::uint64_t deep_sleep_ms{0};
    std::uint64_t awake_ms{0};
    std::uint64_t sensor_active_ms{0};
    std::uint64_t radio_tx_ms{0};
    std::uint64_t radio_rx_ms{0};
    std::uint64_t radio_tx_packets{0};
    std::uint64_t radio_retries{0};
    std::uint64_t wake_count{0};
    std::uint64_t heartbeat_count{0};
    std::uint64_t boot_count{0};
    std::uint64_t brownout_count{0};
    // Owner-local diagnostics. These are not yet added to the wire schema.
    std::uint64_t sensing_loops{0};
    std::uint64_t qualified_pir{0};
    std::uint64_t application_tx_attempts{0};
    std::uint64_t mac_send_attempts{0};
    std::uint64_t authenticated_rejoins{0};
    std::uint64_t recovery_nvs_commits{0};
    std::uint64_t unexpected_resets{0};
    std::uint32_t queue_high_water{0};
    NodePowerTelemetry telemetry() const {
        return {deep_sleep_ms, awake_ms, sensor_active_ms, radio_tx_ms, radio_rx_ms,
                radio_tx_packets, radio_retries, wake_count, heartbeat_count,
                boot_count, brownout_count};
    }
    void record_sensing_loop(std::uint64_t active_ms, bool qualified) {
        ++sensing_loops;
        sensor_active_ms += active_ms;
        if (qualified) ++qualified_pir;
    }
    void record_mac_attempt(bool application, bool accepted) {
        ++mac_send_attempts;
        if (application) ++application_tx_attempts;
        if (accepted) ++radio_tx_packets;
    }
    void record_recovery_commit() { ++recovery_nvs_commits; }
    void observe_pending(std::uint32_t pending) {
        if (pending > queue_high_water) queue_high_water = pending;
    }
};

// Owner-local scheduling of the existing NodeHealth frame. Only a verified
// application ACK can defer health as authenticated Hub contact; a MAC send
// callback alone cannot. No timer, persistence or extra radio owner is added.
class NodeHealthCadence {
public:
    NodeHealthCadence(Milliseconds interval_ms, Milliseconds first_due_ms)
        : interval_ms_(interval_ms), next_due_ms_(first_due_ms) {}
    void observe_authenticated_contact(Milliseconds now_ms);
    void observe_health_attempt(Milliseconds now_ms, Milliseconds retry_interval_ms = -1);
    void schedule_now(Milliseconds now_ms) { next_due_ms_ = now_ms; }
    bool due(Milliseconds now_ms, bool application_due, bool pending_work,
             bool outage, bool maintenance) const;
    Milliseconds next_due_ms() const { return next_due_ms_; }
private:
    Milliseconds interval_ms_;
    Milliseconds next_due_ms_;
};

// Owner-local light-sleep bounds. The 30 s cap forces the existing owner to
// recheck queues and maintenance state regularly; the 500 ms margin protects
// product deadlines from sleep entry/wake overhead. The minimum window avoids
// paying the light-sleep transition cost for a negligible idle interval.
inline constexpr Milliseconds kLightSleepMaximumMs = 30000;
inline constexpr Milliseconds kLightSleepDeadlineMarginMs = 500;
inline constexpr Milliseconds kLightSleepMinimumMs = 500;

// Owner-held receive opportunity, not an application ACK expiry or a Hub SLA.
// Application reception uses the existing 10 s active-contact recovery budget:
// the negotiated protocol already permits session replacement after 3 missed
// attempts and 10 s. Auxiliary completion uses the full earliest retry envelope.
// These are best-effort receive opportunities, never deadlines for ACK validity.
class AckListeningWindow {
public:
    static constexpr Milliseconds receive_budget_ms =
        NodeProtocolPolicy::retry_delays_ms.front() +
        NodeProtocolPolicy::retry_jitter_max_ms;
    static constexpr Milliseconds application_receive_budget_ms =
        SessionRecoveryPolicy::active_contact_timeout_ms;
    void transport_completed(Milliseconds now_ms) {
        require_until(now_ms < 0 ? -1 : now_ms + receive_budget_ms);
    }
    void application_transport_completed(Milliseconds now_ms, bool mac_success) {
        application_until_ms_ = now_ms < 0 ? -1 : now_ms + application_receive_budget_ms;
        // A reachable peer with slow durable storage must not miss every ACK
        // on every retry. MAC success is only a receive inhibitor; it never
        // marks Hub contact healthy, clears outage or retires an event.
        awaiting_reachable_peer_ack_ = mac_success;
    }
    void authenticated_progress(bool all_pending_retired = true) {
        awaiting_reachable_peer_ack_ = false;
        if (all_pending_retired) application_until_ms_ = -1;
    }
    // Old application frames cannot be authenticated during session recovery.
    // Rejoin establishes its own protected receive opportunity.
    void session_replaced() {
        awaiting_reachable_peer_ack_ = false;
        application_until_ms_ = -1;
    }
    void require_until(Milliseconds deadline_ms) {
        if (deadline_ms > until_ms_) until_ms_ = deadline_ms;
    }
    bool active(Milliseconds now_ms) const {
        return now_ms < 0 || now_ms < until_ms_ || now_ms < application_until_ms_;
    }
    bool outage_quiet(Milliseconds now_ms, bool confirmed_outage,
                      bool pending, std::optional<Milliseconds> retry_ms) const {
        return confirmed_outage && !active(now_ms) &&
            (!pending || !awaiting_reachable_peer_ack_) &&
            (!pending || (retry_ms && *retry_ms > now_ms));
    }
private:
    Milliseconds until_ms_{-1};
    Milliseconds application_until_ms_{-1};
    bool awaiting_reachable_peer_ack_{false};
};

enum LightSleepInhibitor : std::uint32_t {
    LightSleepInhibitNone = 0,
    LightSleepInhibitClock = 1U << 0,
    LightSleepInhibitAuthentication = 1U << 1,
    LightSleepInhibitRejoin = 1U << 2,
    LightSleepInhibitProductNotReady = 1U << 3,
    LightSleepInhibitPendingTx = 1U << 4,
    LightSleepInhibitEventInFlight = 1U << 5,
    LightSleepInhibitAckWait = 1U << 6,
    LightSleepInhibitRetryDue = 1U << 7,
    LightSleepInhibitRecoveryWork = 1U << 8,
    LightSleepInhibitPersistence = 1U << 9,
    LightSleepInhibitFota = 1U << 10,
    LightSleepInhibitBootHealth = 1U << 11,
    LightSleepInhibitMaintenance = 1U << 12,
    LightSleepInhibitHealthDue = 1U << 13,
    LightSleepInhibitSecurityDue = 1U << 14,
    LightSleepInhibitPirHigh = 1U << 15,
    LightSleepInhibitPirUnstable = 1U << 16,
    LightSleepInhibitDebounce = 1U << 17,
    LightSleepInhibitWakeUnavailable = 1U << 18,
    LightSleepInhibitRuntimeUnknown = 1U << 19,
    LightSleepInhibitOtherOwnerWork = 1U << 20,
    LightSleepInhibitShortWindow = 1U << 21,
    LightSleepInhibitOutage = 1U << 22
};

// A snapshot built only by the existing Node owner. All times are absolute
// monotonic milliseconds; absent deadlines use -1. A missing/uncertain fact
// defaults to inhibited.
struct LightSleepObservation {
    Milliseconds now_ms{-1};
    Milliseconds next_health_ms{-1};
    Milliseconds next_retry_ms{-1};
    Milliseconds next_maintenance_ms{-1};
    Milliseconds next_security_ms{-1};
    Milliseconds next_radio_ms{-1};  // Existing retirement fragment/report retry.
    bool authenticated{false};
    bool rejoin_active{false};
    bool rejoin_backoff{false};
    bool product_ready{false};
    bool pending_tx{false};
    bool event_in_flight{false};
    bool ack_wait{false};
    bool retry_due{false};
    bool recovery_work{false};
    bool persistence_clean{false};
    bool fota_active{false};
    bool boot_health_active{false};
    bool maintenance_active{false};
    bool health_due{false};
    bool security_due{false};
    bool pir_high{true};
    bool pir_low_stable{false};
    bool debounce_safe{false};
    bool wake_source_ready{false};
    bool runtime_state_known{false};
    bool other_owner_work{false};
    bool outage_active{false};
    bool outage_quiet{false};  // Owner has completed TX and its receive budget.
};

struct LightSleepDecision {
    std::uint32_t inhibitors{LightSleepInhibitRuntimeUnknown};
    Milliseconds earliest_deadline_ms{-1};
    Milliseconds requested_sleep_ms{0};
    bool eligible{false};
};

// Portable labels for the qualification log; the adapter maps ESP-IDF wake bits.
enum class LightSleepWakeKind : std::uint8_t {
    Unknown = 0,
    Timer = 1,
    Gpio = 2,
    Other = 3
};
inline LightSleepWakeKind classify_light_sleep_wake(bool gpio, bool timer) {
    if (gpio) return LightSleepWakeKind::Gpio;
    if (timer) return LightSleepWakeKind::Timer;
    return LightSleepWakeKind::Other;
}
inline const char* light_sleep_wake_name(LightSleepWakeKind kind) {
    switch (kind) {
        case LightSleepWakeKind::Gpio: return "GPIO";
        case LightSleepWakeKind::Timer: return "TIMER";
        case LightSleepWakeKind::Other: return "OTHER";
        default: return "UNKNOWN";
    }
}

// RAM-only diagnostics. record_sleep_attempt() is called only on the existing
// path immediately before esp_light_sleep_start(), after both wake sources are
// armed and all final entry checks pass. Counts saturate rather than wrapping.
struct LightSleepTelemetry {
    std::uint64_t total_light_sleep_ms{0};  // Measured monotonic residence, RAM only.
    std::uint32_t light_sleep_entry_count{0};
    std::uint32_t timer_wake_count{0};
    std::uint32_t gpio_wake_count{0};
    std::uint32_t other_wake_count{0};
    LightSleepWakeKind last_wake_cause{LightSleepWakeKind::Unknown};
    std::uint32_t last_sleep_requested_ms{0};
    std::uint32_t last_sleep_elapsed_ms{0};

    void record_sleep_attempt(Milliseconds requested_ms) {
        increment(light_sleep_entry_count);
        last_sleep_requested_ms = bounded_ms(requested_ms);
        last_sleep_elapsed_ms = 0;
    }

    void record_sleep_return(bool entered, bool gpio_wake, bool timer_wake,
                             Milliseconds elapsed_ms) {
        last_sleep_elapsed_ms = bounded_ms(elapsed_ms);
        if (!entered) return;
        total_light_sleep_ms += last_sleep_elapsed_ms;
        if (gpio_wake) increment(gpio_wake_count);
        if (timer_wake) increment(timer_wake_count);
        if (!gpio_wake && !timer_wake) increment(other_wake_count);
        last_wake_cause = classify_light_sleep_wake(gpio_wake, timer_wake);
    }

private:
    static void increment(std::uint32_t& counter) {
        if (counter != std::numeric_limits<std::uint32_t>::max()) ++counter;
    }

    static std::uint32_t bounded_ms(Milliseconds value) {
        if (value <= 0) return 0;
        const auto unsigned_value = static_cast<std::uint64_t>(value);
        return unsigned_value > std::numeric_limits<std::uint32_t>::max()
            ? std::numeric_limits<std::uint32_t>::max()
            : static_cast<std::uint32_t>(unsigned_value);
    }
};

// Bounded RAM-only observer for the isolated BAT-C8 physical qualification
// image. It measures the actual sampled GPIO4 level and sleep path; it does not
// alter sensing decisions, event identity, persistence, or radio policy.
struct C8PhysicalSleepTraceRecorder {
    void observe_gpio_level(bool high, Milliseconds now_ms) {
        if (now_ms < 0) return;
        if (!gpio_initialized_) {
            gpio_initialized_ = true;
            last_gpio_high_ = high;
            if (high) {
                increment(trace_.pir_high_episodes);
                gpio_high_since_ms_ = now_ms;
            }
            return;
        }
        if (high == last_gpio_high_) return;
        if (high) {
            increment(trace_.pir_high_episodes);
            gpio_high_since_ms_ = now_ms;
        } else {
            close_gpio_high_episode(now_ms);
        }
        last_gpio_high_ = high;
    }

    void note_sleep_inhibited_by_gpio_high(bool high) {
        if (high) increment(trace_.sleep_decisions_inhibited_pir_high);
    }

    void note_entry_race_aborted_by_gpio_high(bool high) {
        if (high) increment(trace_.entry_races_aborted_pir_high);
    }

    void note_sleep_entry(bool gpio_high) {
        trace_.last_sleep_entry_gpio4_high = gpio_high;
        if (gpio_high) increment(trace_.sleep_entries_with_gpio4_high);
    }

    void note_wake(bool gpio_high, std::uint8_t radio_restore_result) {
        trace_.last_wake_gpio4_high = gpio_high;
        trace_.last_radio_restore_result = radio_restore_result <= 2U
            ? radio_restore_result : 0U;
        trace_.last_owner_resumed = false;
    }

    void note_owner_resumed(bool resumed) {
        trace_.last_owner_resumed = resumed;
    }

    NodeHealthSnapshot::C8PhysicalSleepTrace snapshot(Milliseconds now_ms) const {
        auto result = trace_;
        std::uint64_t total = gpio_high_total_ms_;
        std::uint64_t active = 0;
        if (last_gpio_high_ && gpio_high_since_ms_ >= 0 && now_ms >= gpio_high_since_ms_)
            active = static_cast<std::uint64_t>(now_ms - gpio_high_since_ms_);
        if (active > std::numeric_limits<std::uint64_t>::max() - total)
            total = std::numeric_limits<std::uint64_t>::max();
        else
            total += active;
        result.pir_high_total_ms = bounded_ms(total);
        if (active > result.pir_high_max_episode_ms)
            result.pir_high_max_episode_ms = bounded_ms(active);
        return result;
    }

private:
    void close_gpio_high_episode(Milliseconds now_ms) {
        if (gpio_high_since_ms_ < 0 || now_ms < gpio_high_since_ms_) {
            gpio_high_since_ms_ = -1;
            return;
        }
        const auto duration = static_cast<std::uint64_t>(now_ms - gpio_high_since_ms_);
        const auto total = static_cast<std::uint64_t>(trace_.pir_high_total_ms) + duration;
        trace_.pir_high_total_ms = bounded_ms(total);
        if (duration > trace_.pir_high_max_episode_ms)
            trace_.pir_high_max_episode_ms = bounded_ms(duration);
        gpio_high_total_ms_ = total;
        gpio_high_since_ms_ = -1;
    }

    static void increment(std::uint32_t& counter) {
        if (counter != std::numeric_limits<std::uint32_t>::max()) ++counter;
    }

    static std::uint32_t bounded_ms(std::uint64_t value) {
        return value > std::numeric_limits<std::uint32_t>::max()
            ? std::numeric_limits<std::uint32_t>::max()
            : static_cast<std::uint32_t>(value);
    }

    NodeHealthSnapshot::C8PhysicalSleepTrace trace_{};
    bool gpio_initialized_{false};
    bool last_gpio_high_{false};
    Milliseconds gpio_high_since_ms_{-1};
    std::uint64_t gpio_high_total_ms_{0};
};

// Test-profile-only observer state for the GS-114 P9-A receive/sleep contract.
// Callers supply timestamps and already-computed policy decisions; this class
// never drives ACK, retry, persistence, radio, or sleep behavior.
class C8AckWaitTraceRecorder {
public:
    using Trace = NodeHealthSnapshot::C8AckWaitTrace;
    using EventKind = Trace::EventKind;

    static constexpr Milliseconds diagnostic_watchdog_ms = 30000;

    C8AckWaitTraceRecorder(std::string expected_node_id,
                           std::uint32_t boot_generation)
        : expected_node_id_(std::move(expected_node_id)) {
        trace_.boot_generation = boot_generation;
        if (boot_generation == 0U) set_flag(Trace::TimestampInvalid);
    }

    void note_mac_result(const EventKey& key, bool accepted_by_radio,
                         Milliseconds now_ms) {
        bind_key(key, now_ms);
        append(now_ms, EventKind::MacResult, accepted_by_radio ? 1U : 0U);
        if (trace_.interval_open || has_durable_ack_) {
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
            return;
        }
        awaiting_retry_sleep_ = false;
        retry_sleep_eligible_reported_ = false;
        interval_mac_success_ = accepted_by_radio;
        open_interval(now_ms, accepted_by_radio ? 1U : 0U);
    }

    void observe_ack_wait(bool active, const EventKey* key, Milliseconds now_ms) {
        if (active) {
            if (!trace_.interval_open) {
                if (key == nullptr) {
                    increment(trace_.missing_intervals);
                    set_flag(Trace::MissingInterval);
                    return;
                }
                bind_key(*key, now_ms);
                increment(trace_.missing_intervals);
                set_flag(Trace::MissingInterval);
                interval_mac_success_ = false;
                open_interval(now_ms, 0xffU);
            } else if (key != nullptr && !matches(*key)) {
                mark_key_mismatch(*key, now_ms);
            }
            check_watchdog(now_ms);
        } else if (trace_.interval_open) {
            close_interval(now_ms, Trace::EndReason::ReceiveWindowElapsed);
        }
    }

    void note_sleep_decision(bool ack_wait_active,
                             const EventKey* key,
                             const LightSleepDecision& decision,
                             Milliseconds now_ms) {
        observe_ack_wait(ack_wait_active, key, now_ms);
        if (trace_.interval_open) {
            increment(trace_.sleep_inhibit_decisions);
            trace_.sleep_inhibitor_mask |= decision.inhibitors;
            if (decision.eligible) {
                set_flag(Trace::SleepAllowedWhileWaiting);
                append(now_ms, EventKind::SleepAllowedDuringWait, 0U);
            } else {
                record_sleep_reason(decision.inhibitors, now_ms);
            }
            check_watchdog(now_ms);
        } else if (awaiting_retry_sleep_ && decision.eligible &&
                   !retry_sleep_eligible_reported_) {
            append(now_ms, EventKind::SleepEligibleAfterWait, 0U);
            retry_sleep_eligible_reported_ = true;
        } else if (awaiting_post_ack_sleep_ && decision.eligible &&
                   (trace_.flags & Trace::PostAckSleepEligible) == 0U) {
            append(now_ms, EventKind::SleepEligibleAfterWait, 1U);
            set_flag(Trace::PostAckSleepEligible);
            increment(trace_.post_ack_sleep_eligible_count);
        }
    }

    void note_sleep_entry(Milliseconds now_ms, bool ack_wait_active) {
        if (ack_wait_active || trace_.interval_open) {
            increment(trace_.sleep_entries_during_ack_wait);
            set_flag(Trace::SleepAllowedWhileWaiting);
            append(now_ms, EventKind::SleepEntry, 1U);
            sleep_context_ = 1U;
        } else if (awaiting_retry_sleep_ && retry_sleep_eligible_reported_) {
            append(now_ms, EventKind::SleepEntry, 2U);
            awaiting_retry_sleep_ = false;
            retry_sleep_eligible_reported_ = false;
            sleep_context_ = 2U;
        } else if (awaiting_post_ack_sleep_ &&
                   (trace_.flags & Trace::PostAckSleepEligible) != 0U &&
                   (trace_.flags & Trace::PostAckSleepObserved) == 0U) {
            increment(trace_.post_ack_sleep_entries);
            set_flag(Trace::PostAckSleepObserved);
            append(now_ms, EventKind::SleepEntry, 0U);
            sleep_context_ = 0U;
        } else {
            return;
        }
        sleep_in_progress_ = true;
    }

    void note_wake(Milliseconds now_ms, std::uint8_t wake_cause,
                   std::uint8_t radio_restore_result) {
        if (!sleep_in_progress_) return;
        const std::uint8_t value = static_cast<std::uint8_t>(
            ((wake_cause & 0x0fU) << 4U) | (radio_restore_result & 0x0fU));
        append(now_ms, EventKind::Wake, value);
        if (radio_restore_result != 1U) set_flag(Trace::RadioRestoreFailed);
        if (sleep_context_ == 0U) set_flag(Trace::PostAckWakeObserved);
        sleep_in_progress_ = false;
        sleep_context_ = 0xffU;
    }

    void note_durable_ack(const EventKey& key, AckClass ack,
                          bool authenticated, bool retired,
                          Milliseconds now_ms) {
        if (!authenticated || ack != AckClass::Durable) return;
        if (trace_.event_key_session_id == 0U) bind_key(key, now_ms);
        if (!matches(key)) {
            mark_key_mismatch(key, now_ms);
            return;
        }
        if (!retired || has_durable_ack_) {
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
            return;
        }
        append(now_ms, EventKind::DurableAckAccepted, 1U);
        has_durable_ack_ = true;
        if (trace_.interval_open)
            close_interval(now_ms, Trace::EndReason::DurableAck);
        else {
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
        }
        awaiting_post_ack_sleep_ = true;
    }

    void note_session_replaced(Milliseconds now_ms) {
        if (!trace_.interval_open) return;
        close_interval(now_ms, Trace::EndReason::SessionReplaced);
        set_flag(Trace::MissingInterval);
        increment(trace_.missing_intervals);
    }

    bool report_ready() const {
        return has_durable_ack_ && !trace_.interval_open;
    }

    bool has_trace() const {
        return trace_.event_key_session_id != 0U || trace_.event_count != 0U;
    }

    Trace snapshot() const {
        Trace result = trace_;
        result.evidence_complete = report_ready() && wait_intervals_started_ > 0U &&
            wait_intervals_started_ == wait_intervals_ended_ &&
            trace_.event_count != 0U && trace_.overflow_count == 0U &&
            trace_.missing_intervals == 0U &&
            trace_.sleep_entries_during_ack_wait == 0U &&
            trace_.sleep_inhibit_decisions != 0U &&
            (trace_.sleep_inhibitor_mask &
             (LightSleepInhibitPendingTx | LightSleepInhibitAckWait)) != 0U &&
            (trace_.flags & (Trace::Overflow | Trace::MissingInterval |
                             Trace::EventKeyMismatch | Trace::WatchdogExpired |
                             Trace::SleepAllowedWhileWaiting |
                             Trace::CounterSaturated | Trace::TimestampInvalid |
                             Trace::RadioRestoreFailed)) == 0U &&
            (trace_.flags & (Trace::PostAckSleepEligible |
                             Trace::PostAckSleepObserved |
                             Trace::PostAckWakeObserved)) ==
                (Trace::PostAckSleepEligible | Trace::PostAckSleepObserved |
                 Trace::PostAckWakeObserved);
        return result;
    }

private:
    void set_flag(std::uint16_t flag) { trace_.flags |= flag; }

    template <typename T>
    void increment(T& value) {
        if (value == std::numeric_limits<T>::max()) {
            set_flag(Trace::CounterSaturated);
        } else {
            ++value;
        }
    }

    bool valid_timestamp(Milliseconds now_ms) {
        if (now_ms < 0 || static_cast<std::uint64_t>(now_ms) >
                               std::numeric_limits<std::uint32_t>::max()) {
            set_flag(Trace::TimestampInvalid);
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
            return false;
        }
        return true;
    }

    void append(Milliseconds now_ms, EventKind kind, std::uint8_t value) {
        if (!valid_timestamp(now_ms)) return;
        if (trace_.event_count >= trace_.events.size()) {
            if (trace_.overflow_count != std::numeric_limits<std::uint8_t>::max())
                ++trace_.overflow_count;
            else
                set_flag(Trace::CounterSaturated);
            set_flag(Trace::Overflow);
            return;
        }
        auto& event = trace_.events[trace_.event_count++];
        event.uptime_ms = static_cast<std::uint32_t>(now_ms);
        event.kind = kind;
        event.value = value;
    }

    void open_interval(Milliseconds now_ms, std::uint8_t mac_result) {
        if (!valid_timestamp(now_ms)) return;
        if (wait_intervals_started_ == std::numeric_limits<std::uint16_t>::max()) {
            set_flag(Trace::CounterSaturated);
            return;
        }
        trace_.interval_open = true;
        interval_started_ms_ = now_ms;
        ++wait_intervals_started_;
        append(now_ms, EventKind::AckWaitStart, mac_result);
    }

    void record_sleep_reason(std::uint32_t inhibitors, Milliseconds now_ms) {
        for (std::size_t i = 0; i < trace_.sleep_reason_count; ++i) {
            if (trace_.sleep_reason_masks[i] == inhibitors) return;
        }
        if (trace_.sleep_reason_count >= trace_.sleep_reason_masks.size()) {
            increment(trace_.overflow_count);
            set_flag(Trace::Overflow);
            return;
        }
        const auto slot = trace_.sleep_reason_count++;
        trace_.sleep_reason_masks[slot] = inhibitors;
        append(now_ms, EventKind::SleepInhibited, slot);
    }

    void bind_key(const EventKey& key, Milliseconds now_ms) {
        if (key.source_id.empty() || key.session_id == 0U || key.sequence == 0U) {
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
            return;
        }
        if (trace_.event_key_session_id == 0U) {
            trace_.event_key_session_id = key.session_id;
            trace_.event_key_sequence = key.sequence;
            if (key.source_id != expected_node_id_) mark_key_mismatch(key, now_ms);
            return;
        }
        if (!matches(key)) mark_key_mismatch(key, now_ms);
    }

    bool matches(const EventKey& key) const {
        return key.source_id == expected_node_id_ &&
            key.session_id == trace_.event_key_session_id &&
            key.sequence == trace_.event_key_sequence;
    }

    void mark_key_mismatch(const EventKey&, Milliseconds now_ms) {
        set_flag(Trace::EventKeyMismatch);
        increment(trace_.missing_intervals);
        append(now_ms, EventKind::EventKeyMismatch, 0U);
    }

    void close_interval(Milliseconds now_ms, Trace::EndReason reason) {
        if (!trace_.interval_open) {
            increment(trace_.missing_intervals);
            set_flag(Trace::MissingInterval);
            return;
        }
        append(now_ms, EventKind::AckWaitEnd, static_cast<std::uint8_t>(reason));
        trace_.interval_open = false;
        if (wait_intervals_ended_ == std::numeric_limits<std::uint16_t>::max())
            set_flag(Trace::CounterSaturated);
        else
            ++wait_intervals_ended_;
        if (reason == Trace::EndReason::ReceiveWindowElapsed) {
            if (interval_mac_success_) {
                increment(trace_.missing_intervals);
                set_flag(Trace::MissingInterval);
            }
            awaiting_retry_sleep_ = !has_durable_ack_ && !interval_mac_success_;
            retry_sleep_eligible_reported_ = false;
        }
        interval_started_ms_ = -1;
    }

    void check_watchdog(Milliseconds now_ms) {
        if (trace_.interval_open && interval_started_ms_ >= 0 &&
            now_ms >= interval_started_ms_ &&
            now_ms - interval_started_ms_ > diagnostic_watchdog_ms)
            set_flag(Trace::WatchdogExpired);
    }

    std::string expected_node_id_;
    Trace trace_{};
    Milliseconds interval_started_ms_{-1};
    std::uint16_t wait_intervals_started_{0};
    std::uint16_t wait_intervals_ended_{0};
    bool interval_mac_success_{false};
    bool has_durable_ack_{false};
    bool awaiting_post_ack_sleep_{false};
    bool awaiting_retry_sleep_{false};
    bool retry_sleep_eligible_reported_{false};
    bool sleep_in_progress_{false};
    std::uint8_t sleep_context_{0xffU};
};

inline const char* light_sleep_deadline_name(const LightSleepObservation& o,
                                             Milliseconds deadline) {
    if (deadline == o.next_health_ms) return "health";
    if (deadline == o.next_retry_ms) return "retry";
    if (deadline == o.next_maintenance_ms) return "maintenance";
    if (deadline == o.next_security_ms) return "security";
    if (deadline == o.next_radio_ms) return "retirement";
    return "none";
}

LightSleepDecision evaluate_light_sleep(const LightSleepObservation& observation);

// Pending summaries stay in RAM during light sleep. Only an executable
// admission attempt inhibits sleep; a failed admission's backoff is a wake
// deadline, just like the existing delivery retry deadline.
inline void observe_summary_admission(LightSleepObservation& observation,
                                      bool pending, Milliseconds retry_at) {
    if (!pending) return;
    if (retry_at < 0 || retry_at <= observation.now_ms) {
        observation.recovery_work = true;
        return;
    }
    if (observation.next_maintenance_ms < 0 ||
        retry_at < observation.next_maintenance_ms)
        observation.next_maintenance_ms = retry_at;
}

// While persistence is uncertain, only the storage retry and genuinely active
// radio/security work can run. Keep queued callbacks and FOTA inhibitors intact.
inline void observe_persistence_retry(LightSleepObservation& observation,
                                      Milliseconds retry_at) {
    observation.next_health_ms = -1;
    observation.health_due = false;
    observation.next_retry_ms = -1;
    observation.retry_due = false;
    observation.next_radio_ms = -1;
    if (observation.authenticated) {
        observation.next_security_ms = -1;
        observation.security_due = false;
    }
    observation.next_maintenance_ms = retry_at;
    observation.recovery_work = retry_at <= observation.now_ms;
}

// Builds the retained-delivery part of the authoritative owner snapshot.
// recovery_work already describes executable work (gap/summary/persistence),
// distinct from committed records waiting for their unchanged future retry.
void observe_retained_delivery(LightSleepObservation& observation,
                               const AckListeningWindow& listening,
                               bool pending, bool retained);

// Compatibility name for the existing Node owner. The portable core remains
// driven by that owner; sensing, sleep, persistence, and ACK behavior stay here.
using ActivityEpisode = ::gs::activity::ActivityEpisode;

enum class PowerRuntimeState : std::uint8_t {
    BootAuth, ReadyIdle, ActivityEpisode, Outage, Maintenance
};

enum PowerInhibitor : std::uint32_t {
    PowerInhibitNone = 0,
    PowerInhibitAuthentication = 1U << 0,
    PowerInhibitMaintenance = 1U << 1,
    PowerInhibitPersistence = 1U << 2,
    PowerInhibitRadio = 1U << 3,
    PowerInhibitAck = 1U << 4,
    PowerInhibitDueWork = 1U << 5,
    PowerInhibitSensor = 1U << 6,
    PowerInhibitWakeUnproven = 1U << 7,
    PowerInhibitUnknown = 1U << 8
};

// One snapshot per Node owner iteration. Other tasks/callbacks must report
// through the existing queues/atomics; they never mutate PowerPolicy.
struct PowerObservation {
    Milliseconds now_ms{-1};
    Milliseconds next_retry_ms{-1};
    Milliseconds next_health_ms{-1};
    bool authenticated{false};
    bool sensor_ready{false};
    bool sensor_safe{false};
    bool wake_proven{false};
    bool persistence_clean{false};
    bool maintenance{false};
    bool radio_in_flight{false};
    bool ack_wait{false};
    bool due_work{false};
    bool pending_work{false};
    bool qualified_motion{false};
};

struct PowerDecision {
    PowerRuntimeState state{PowerRuntimeState::BootAuth};
    Milliseconds next_deadline_ms{-1};
    std::uint32_t inhibitors{PowerInhibitUnknown};
    bool future_sleep_eligible{false};
    bool outage_retry_profile{false};
};

// Diagnostics only: noisy input never disables sensing or rejects events.
struct PirNoiseSnapshot {
    std::uint32_t raw_edges{0};
    std::uint32_t rapid_edges{0};
    std::uint32_t noisy_windows{0};
    std::uint32_t stuck_high_reports{0};
    bool stuck_high{false};
};

class PirNoiseMonitor {
public:
    // Returns true only when a new bounded fault indication is warranted.
    bool observe(bool raw_high, bool qualified, Milliseconds now_ms);
    const PirNoiseSnapshot& snapshot() const { return snapshot_; }
private:
    PirNoiseSnapshot snapshot_;
    Milliseconds last_change_ms_{-1};
    Milliseconds high_since_ms_{-1};
    Milliseconds window_start_ms_{-1};
    std::uint16_t rapid_in_window_{0};
    std::uint16_t qualified_in_window_{0};
    bool warned_this_window_{false};
    bool initialized_{false};
    bool last_level_{false};
};

enum class LedSignal : std::uint8_t { Delivery, Ready, FotaSuccess, Fault };

// A bounded pattern evaluator. The owner sets the GPIO level on each poll;
// no task, timer, sleep call, or blocking delay is added.
class NodeLedPolicy {
public:
    void trigger(LedSignal signal, Milliseconds now_ms);
    bool on(Milliseconds now_ms) const;
    bool active(Milliseconds now_ms) const;
private:
    LedSignal signal_{LedSignal::Delivery};
    Milliseconds started_ms_{-1};
};

// Device/hardware calibration.  Values come from measured hardware profiles,
// not family routine settings and not assumptions hidden inside the estimator.
struct PowerCalibration {
    double usable_capacity_mah{0.0};
    double reserve_percent{5.0};
    double sleep_current_ma{0.0};
    double awake_base_current_ma{0.0};
    double sensor_extra_current_ma{0.0};
    double radio_tx_extra_current_ma{0.0};
    double radio_rx_extra_current_ma{0.0};
};

struct EnergyEstimate {
    double modeled_consumed_mah{0.0};
    double average_daily_mah{0.0};
    double remaining_mah{0.0};
    double estimated_days{0.0};
    std::uint8_t percent{0};
    bool valid{false};
};

class PowerPolicy {
public:
    // Mutating methods are called only by the existing Node owner task.
    void observe_authenticated_contact();
    void observe_unacknowledged_attempt();
    PowerDecision evaluate(const PowerObservation& observation);
    PowerRuntimeState state() const { return state_; }
    std::uint8_t consecutive_unacknowledged() const { return unacknowledged_; }
    BatteryReading classify(std::uint16_t millivolts, bool calibrated) const;
    SleepPlan plan(const NodeConfig& config, bool retry_pending, BatteryBand band) const;

    // Conservative piecewise approximation for a 1S Li-ion cell.  Product
    // calibration may replace the curve after real-board characterization.
    std::uint8_t estimate_percent(std::uint16_t millivolts, bool calibrated) const;

    // Integrate calibrated current against cumulative state/activity time.
    double modeled_consumption_mah(const EnergyCounters& counters, const PowerCalibration& calibration) const;

    // Combine voltage-derived state of charge with calibrated usage rate.  The
    // result is invalid when telemetry/calibration is insufficient.
    EnergyEstimate estimate_runtime(const EnergyCounters& counters,
                                    const PowerCalibration& calibration,
                                    std::uint16_t millivolts,
                                    bool calibrated) const;
private:
    PowerRuntimeState state_{PowerRuntimeState::BootAuth};
    std::uint8_t unacknowledged_{0};
};

}  // namespace gs::node
