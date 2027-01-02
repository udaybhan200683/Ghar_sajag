#pragma once

#include "gs/activity_episode.hpp"
#include <algorithm>
#include <limits>

namespace gs::node {
// Bounded retry state used by the existing target owner. No task or storage
// ownership lives here. Terminal failures never enter this schedule.
class PersistenceRecoverySchedule {
public:
    bool pending() const { return pending_; }
    Milliseconds deadline() const { return next_ms_; }
    bool due(Milliseconds now) const { return pending_ && now >= next_ms_; }
    void defer(Milliseconds now) {
        pending_ = true;
        const auto maximum = std::numeric_limits<Milliseconds>::max();
        next_ms_ = now > maximum - delay_ms_ ? maximum : now + delay_ms_;
        delay_ms_ = std::min<Milliseconds>(60000, delay_ms_ * 2);
    }
    void halt() { pending_ = false; next_ms_ = -1; }
    void committed() { pending_ = false; next_ms_ = -1; delay_ms_ = 1000; }
private:
    bool pending_{false};
    Milliseconds next_ms_{-1};
    Milliseconds delay_ms_{1000};
};

// Scheduling only: authenticated persistence remains owned by NodeSecurityLink.
// A positive interval is an explicit candidate input, never a production value.
class ActivityCheckpointSchedule {
public:
    explicit ActivityCheckpointSchedule(Milliseconds interval) : interval_(interval) {}
    void observe(const activity::ActivityEpisode::Checkpoint& current,
                 Milliseconds now) {
        if (interval_ <= 0) return;
        if (same(current, saved_)) { dirty_since_ = -1; return; }
        if (dirty_since_ < 0) {
            // Conservatively include the oldest repeat in a newly dirty tail.
            const bool continuing = current.room == saved_.room &&
                current.started_ms == saved_.started_ms &&
                saved_.repeats > 0 && current.repeats > saved_.repeats;
            // The owner observes each sample. A newly appended repeat after a
            // committed tail starts a new dirty interval, not the old episode.
            const auto occurrence = continuing ? current.last_ms : current.first_repeat_ms;
            dirty_since_ = current.repeats && occurrence >= 0
                ? std::min(now, occurrence) : now;
        }
    }
    void committed(const activity::ActivityEpisode::Checkpoint& current) {
        saved_ = current;
        dirty_since_ = -1;
    }
    Milliseconds deadline() const {
        if (interval_ <= 0 || dirty_since_ < 0) return -1;
        const auto maximum = std::numeric_limits<Milliseconds>::max();
        return dirty_since_ > maximum - interval_ ? maximum : dirty_since_ + interval_;
    }
    bool due(Milliseconds now) const { return deadline() >= 0 && now >= deadline(); }
    Milliseconds oldest_uncommitted_age(Milliseconds now) const {
        return dirty_since_ < 0 || now < dirty_since_ ? 0 : now - dirty_since_;
    }
private:
    static bool same(const activity::ActivityEpisode::Checkpoint& a,
                     const activity::ActivityEpisode::Checkpoint& b) {
        if (a.room != b.room || a.started_ms != b.started_ms ||
            a.first_repeat_ms != b.first_repeat_ms || a.last_ms != b.last_ms ||
            a.repeats != b.repeats || a.outage != b.outage ||
            a.source_generation != b.source_generation ||
            a.pending.has_value() != b.pending.has_value()) return false;
        return !a.pending || (a.pending->room == b.pending->room &&
            a.pending->aggregate.additional_count == b.pending->aggregate.additional_count &&
            a.pending->aggregate.first_ms == b.pending->aggregate.first_ms &&
            a.pending->aggregate.last_ms == b.pending->aggregate.last_ms &&
            a.pending->source_generation == b.pending->source_generation);
    }
    Milliseconds interval_;
    Milliseconds dirty_since_{-1};
    activity::ActivityEpisode::Checkpoint saved_{};
};
// One attempt by the existing owner; authentication and publication remain in
// its security link. A structural failure must not inherit an older I/O result.
enum class ActivityRecoveryAttempt { Committed, RetryableIo, Rejected };
template<class Link, class Runtime, class Clock>
ActivityRecoveryAttempt recover_activity_checkpoint(
    Link& link, Runtime& runtime, activity::ActivityEpisode& episode,
    bool& loaded, ActivityCheckpointSchedule& checkpoints,
    PersistenceRecoverySchedule& retries, Clock now) {
    if (!loaded) {
        loaded = link.restore_recovery(runtime, now());
        if (loaded) {
            if (runtime.activity_episode_checkpoint() &&
                !episode.restore_after_restart(*runtime.activity_episode_checkpoint()))
                return ActivityRecoveryAttempt::Rejected;
            runtime.note_observation_gap();
        }
    }
    const auto snapshot = episode.checkpoint();
    if (loaded) runtime.set_activity_episode_checkpoint(snapshot);
    if (loaded && link.persist_recovery(runtime)) {
        checkpoints.committed(snapshot);
        retries.committed();
        return ActivityRecoveryAttempt::Committed;
    }
    if (!link.persistence_retryable()) return ActivityRecoveryAttempt::Rejected;
    retries.defer(now());
    runtime.note_observation_gap();
    return ActivityRecoveryAttempt::RetryableIo;
}
} // namespace gs::node
