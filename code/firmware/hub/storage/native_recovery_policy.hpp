#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cerrno>
#include <cstdint>

namespace gs::hub::storage {

// All transition methods are called by the single owner/supervisor task.
// Other tasks observe phase and first failure only. Never supplies ACK authority.
enum class NativePhase : std::uint8_t { Startup, Revalidating, Running, Quiescing, Degraded };
enum class NativeFailure : std::uint8_t { None, Security, Owner, Mount, Native, Attachment, Fence, Replay, Runtime, Dependencies };
inline const char* native_failure_name(NativeFailure f) {
    switch (f) {
    case NativeFailure::None: return "NONE";
    case NativeFailure::Security: return "SECURITY";
    case NativeFailure::Owner: return "OWNER";
    case NativeFailure::Mount: return "MOUNT";
    case NativeFailure::Native: return "NATIVE";
    case NativeFailure::Attachment: return "ATTACHMENT";
    case NativeFailure::Fence: return "FENCE";
    case NativeFailure::Replay: return "REPLAY";
    case NativeFailure::Runtime: return "RUNTIME";
    case NativeFailure::Dependencies: return "DEPENDENCIES";
    }
    return "UNKNOWN";
}
using RecoveryMarker = std::array<std::uint8_t,32>;

// One lease covers the existing serialized owner and its joined CloudSync
// worker. Supervisor/independent health code is never given a lease. Actual
// storage mutation entry points check this gate, including failed attempts.
class NativeWriterGate {
public:
    class Lease {
    public:
        explicit Lease(NativeWriterGate& gate): gate_(&gate) {
            bool idle=false;
            if (!gate_->active_.compare_exchange_strong(idle,true,std::memory_order_acq_rel)) gate_=nullptr;
            else gate_->mutated_.store(false,std::memory_order_release);
        }
        ~Lease() { if(gate_) gate_->active_.store(false,std::memory_order_release); }
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
        explicit operator bool() const { return gate_!=nullptr; }
    private: NativeWriterGate* gate_;
    };
    bool allows_write() const { return active_.load(std::memory_order_acquire); }
    bool authorize_write() {
        if(!allows_write())return false;
        mutated_.store(true,std::memory_order_release);return true;
    }
    bool mutation_attempted() const { return mutated_.load(std::memory_order_acquire); }
private: std::atomic<bool> active_{false},mutated_{false};
};

class NativeRecoveryLifecycle {
public:
    // Fixed rejected-marker inventory for an unresolved recovery episode.
    // Exhaustion stays closed rather than evicting failed evidence. Only full
    // owner validation ends the episode and releases its retry history.
    static constexpr std::size_t marker_capacity=16;
    static constexpr std::uint64_t observation_interval_ms=30000;
    NativePhase phase() const { return phase_.load(std::memory_order_acquire); }
    NativeFailure first_failure() const { return first_.load(std::memory_order_acquire); }
    NativeFailure current_failure() const { return current_.load(std::memory_order_acquire); }
    bool running() const { return phase()==NativePhase::Running; }
    bool degraded() const { return phase()==NativePhase::Degraded; }
    bool saturated() const { return saturated_; }
    void quiesce(NativeFailure failure) {
        if(failure==NativeFailure::None) return;
        auto none=NativeFailure::None;
        (void)first_.compare_exchange_strong(none,failure,std::memory_order_acq_rel);
        current_.store(failure,std::memory_order_release);
        phase_.store(NativePhase::Quiescing,std::memory_order_release);
    }
    // Only after child tasks have stopped and the attempt's writer lease has
    // unwound. Post-attempt marker absorbs owner-generated changes on failure.
    void finish_failed(NativeFailure failure, bool observed, const RecoveryMarker& marker,
                       std::uint64_t now,bool transient=false) {
        quiesce(failure);
        baseline_known_=observed;transient_eligible_=transient;
        if(observed) { failed_marker_=marker;remember(marker); }
        last_observation_=now;
        phase_.store(NativePhase::Degraded,std::memory_order_release);
    }
    bool observation_due(std::uint64_t now) {
        if(!degraded() || saturated_ || now<last_observation_ ||
           now-last_observation_<observation_interval_ms) return false;
        last_observation_=now; return true;
    }
    bool schedule(bool observed, const RecoveryMarker& marker,bool resolved_transient=false) {
        if(!degraded() || saturated_ || !observed) return false;
        if(!baseline_known_) {
            baseline_known_=true;failed_marker_=marker;
            if(!remember(marker))return false;
        }
        if(seen(marker)) {
            if(!transient_eligible_ || !resolved_transient || marker!=failed_marker_)return false;
            // One explicitly resolved transient per known marker, never an
            // unlimited retry on unchanged or alternating rejected evidence.
            std::size_t index=0;
            while(index<count_ && markers_[index]!=marker)++index;
            if(index==count_ || transient_used_[index])return false;
            transient_used_[index]=true;
        } else if(!remember(marker)) return false;
        phase_.store(NativePhase::Revalidating,std::memory_order_release);
        return true;
    }
    // Must be called only with actual owner validation, replay and admission
    // result. A marker or timeout never supplies this result.
    bool validated(bool admission) {
        const auto p=phase();
        if(!admission || (p!=NativePhase::Startup && p!=NativePhase::Revalidating)) return false;
        // A successfully validated state ends the failed episode. Without
        // this reset, unrelated, resolved failures exhaust the provisional
        // marker capacity across the device's otherwise healthy lifetime.
        count_=0;
        transient_used_.fill(false);
        baseline_known_=false;
        saturated_=false;
        transient_eligible_=false;
        current_.store(NativeFailure::None,std::memory_order_release);
        phase_.store(NativePhase::Running,std::memory_order_release); return true;
    }
private:
    bool seen(const RecoveryMarker& marker) const {
        for(std::size_t i=0;i<count_;++i) if(markers_[i]==marker) return true;
        return false;
    }
    bool remember(const RecoveryMarker& marker) {
        if(seen(marker)) return true;
        if(count_==markers_.size()) { saturated_=true; return false; }
        markers_[count_++]=marker;return true;
    }
    std::atomic<NativePhase> phase_{NativePhase::Startup};
    std::atomic<NativeFailure> first_{NativeFailure::None},current_{NativeFailure::None};
    std::array<RecoveryMarker,marker_capacity> markers_{};
    std::array<bool,marker_capacity> transient_used_{};
    RecoveryMarker failed_marker_{};
    std::size_t count_{0};
    std::uint64_t last_observation_{0};
    bool baseline_known_{false},saturated_{false},transient_eligible_{false};
};

// Independent path receives only already authenticated, decoded messages. It
// has no runtime, journal, storage, retirement, or epoch handle.
class IndependentHealthSequence {
public:
    bool accept(std::uint64_t session,std::uint64_t sequence,std::uint64_t now) {
        if(session==0 || sequence==0 || now==0 || session<session_ || now<seen_ms_ ||
           (session==session_ && sequence<=sequence_)) return false;
        session_=session;sequence_=sequence;seen_ms_=now;return true;
    }
private: std::uint64_t session_{0},sequence_{0},seen_ms_{0};
};

// One budget per serialized startup, shared across read-only stat/open calls.
// These are provisional engineering values, not approved target timing limits.
// Never call with a mutating operation. Partial reads, authentication failures,
// unknown errors and uncertain writes are NOT retried by this policy.
class NativeRecoveryReadBudget {
public:
    static constexpr unsigned max_retries = 3;
    static constexpr unsigned operations_per_pause = 16;
    static constexpr std::uint64_t pause_interval_us = 10000;
    void begin(std::uint64_t now) {
        active_ = true; attempts_ = 0; max_operation_us_=0;
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        read_elapsed_us_=0; pause_elapsed_us_=0;
#endif
        retries_ = pauses_ = since_pause_ = 0;
        last_pause_ = now;
    }
    void end() { active_ = false; }
    bool active() const { return active_; }
    std::uint64_t attempts() const { return attempts_; }
    unsigned retries() const { return retries_; }
    unsigned pauses() const { return pauses_; }
    std::uint64_t max_operation_us() const { return max_operation_us_; }
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
    std::uint64_t read_elapsed_us() const { return read_elapsed_us_; }
    std::uint64_t pause_elapsed_us() const { return pause_elapsed_us_; }
#endif
    bool terminal_transient(int error) const {
        return active_ && retries_==max_retries && (error==EINTR || error==EAGAIN);
    }
    // Cache hits still count as logical read boundaries, without inflating
    // actual stat/open attempts, retries or I/O elapsed time.
    template <typename Pause, typename Clock>
    void read_boundary(Pause&& pause, Clock&& clock) {
        if (!active_) return;
        const auto now = clock();
        if (++since_pause_ >= operations_per_pause ||
            (now >= last_pause_ && now - last_pause_ >= pause_interval_us)) {
            cooperative_pause(pause, clock);
        }
    }
    template <typename Read, typename Failed, typename Pause, typename Clock>
    auto read_only(Read read, Failed failed, Pause pause, Clock clock) {
        if (!active_) return read();
        for (;;) {
            if (active_) {
                ++attempts_;
                read_boundary(pause, clock);
            }
            const auto start=clock();
            errno = 0;
            auto result = read();
            const int error = errno;
            const auto end=clock();
            if (end >= start) {
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
                read_elapsed_us_ += end - start;
#endif
                if (end - start > max_operation_us_) max_operation_us_ = end - start;
            }
            if (!failed(result) || !active_ || retries_ >= max_retries ||
                (error != EINTR && error != EAGAIN)) {
                errno = error;
                return result;
            }
            ++retries_; cooperative_pause(pause, clock);
        }
    }
private:
    template <typename Pause, typename Clock>
    void cooperative_pause(Pause& pause, Clock& clock) {
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        const auto start = clock();
#endif
        ++pauses_; pause(); last_pause_ = clock(); since_pause_ = 0;
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
        if (last_pause_ >= start) pause_elapsed_us_ += last_pause_ - start;
#endif
    }
    bool active_{false};
    std::uint64_t attempts_{0}, last_pause_{0},max_operation_us_{0};
#if !defined(ESP_PLATFORM) || (defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD)
    std::uint64_t read_elapsed_us_{0}, pause_elapsed_us_{0};
#endif
    unsigned retries_{0}, pauses_{0}, since_pause_{0};
};

} // namespace gs::hub::storage
