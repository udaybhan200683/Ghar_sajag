#include "firmware/node/storage/node_recovery_persistence.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace gs::node {
namespace {
using security::Bytes;
constexpr std::size_t kHeaderSize = 27;
constexpr std::size_t kMaximumBlob = 8192;
constexpr std::size_t kMaximumEvents = 32;

void put_u64(Bytes& out, std::uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void put_u32(Bytes& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void put_u16(Bytes& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
}
bool get_unsigned(const Bytes& in, std::size_t& pos, unsigned bytes,
                  std::uint64_t& value) {
    if (pos > in.size() || bytes > in.size() - pos) return false;
    value = 0;
    for (unsigned i = 0; i < bytes; ++i) value = (value << 8) | in[pos++];
    return true;
}
void put_i64(Bytes& out, std::int64_t value) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u64(out, bits);
}
bool get_i64(const Bytes& in, std::size_t& pos, std::int64_t& value) {
    std::uint64_t bits = 0;
    if (!get_unsigned(in, pos, 8, bits)) return false;
    std::memcpy(&value, &bits, sizeof(bits));
    return true;
}
bool encode_activity_policy(const std::optional<ActivityPolicyBinding>& policy,
                            Bytes& out) {
    out.push_back(policy ? 1 : 0);
    if (!policy) return true;
    if (policy->version == 0 || policy->night_visit_merge_seconds < 1 ||
        policy->night_visit_merge_seconds > 86400) return false;
    put_u32(out, policy->version);
    put_u32(out, policy->night_visit_merge_seconds);
    return true;
}
bool decode_activity_policy(const Bytes& in, std::size_t& pos,
                            std::optional<ActivityPolicyBinding>& policy) {
    if (pos >= in.size() || in[pos] > 1) return false;
    if (in[pos++] == 0) { policy.reset(); return true; }
    std::uint64_t version = 0, interval = 0;
    if (!get_unsigned(in, pos, 4, version) ||
        !get_unsigned(in, pos, 4, interval) || version == 0 ||
        interval < 1 || interval > 86400) return false;
    policy = ActivityPolicyBinding{static_cast<std::uint32_t>(version),
                                   static_cast<std::uint32_t>(interval)};
    return true;
}
bool encode_activity_binding(const std::optional<ActivityEpisodeBinding>& binding,
                             Bytes& out) {
    out.push_back(binding ? 1 : 0);
    if (!binding) return true;
    if (!valid_activity_episode_binding(*binding)) return false;
    put_u64(out, binding->source_generation);
    put_u64(out, binding->first_motion_sequence);
    return encode_activity_policy(binding->policy, out);
}
bool decode_activity_binding(const Bytes& in, std::size_t& pos,
                             std::optional<ActivityEpisodeBinding>& binding) {
    if (pos >= in.size() || in[pos] > 1) return false;
    if (in[pos++] == 0) { binding.reset(); return true; }
    ActivityEpisodeBinding decoded;
    if (!get_unsigned(in, pos, 8, decoded.source_generation) ||
        !get_unsigned(in, pos, 8, decoded.first_motion_sequence) ||
        !decode_activity_policy(in, pos, decoded.policy) ||
        !valid_activity_episode_binding(decoded)) return false;
    binding = std::move(decoded);
    return true;
}
bool put_string(Bytes& out, const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    out.push_back(static_cast<std::uint8_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
    return true;
}
bool put_location(Bytes& out, const std::string& value) {
    if (value.size() > 64) return false;
    out.push_back(static_cast<std::uint8_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
    return true;
}
bool get_string(const Bytes& in, std::size_t& pos, std::string& value) {
    if (pos >= in.size()) return false;
    const std::size_t size = in[pos++];
    if (size == 0 || size > 64 || size > in.size() - pos) return false;
    value.assign(reinterpret_cast<const char*>(in.data() + pos), size);
    pos += size;
    return true;
}
bool get_location(const Bytes& in, std::size_t& pos, std::string& value) {
    if (pos >= in.size()) return false;
    const std::size_t size = in[pos++];
    if (size > 64 || size > in.size() - pos) return false;
    value.assign(reinterpret_cast<const char*>(in.data() + pos), size);
    pos += size;
    return true;
}

bool valid_activity_checkpoint(
        const activity::ActivityEpisode::Checkpoint& checkpoint) {
    if (checkpoint.room.size() > 64 ||
        (checkpoint.started_ms < 0 && checkpoint.started_ms != -1) ||
        (checkpoint.first_repeat_ms < 0 && checkpoint.first_repeat_ms != -1) ||
        (checkpoint.last_ms < 0 && checkpoint.last_ms != -1) ||
        (checkpoint.started_ms < 0 &&
         (!checkpoint.room.empty() || checkpoint.first_repeat_ms != -1 ||
          checkpoint.last_ms != -1 || checkpoint.repeats != 0)) ||
        (checkpoint.started_ms >= 0 &&
         (checkpoint.last_ms < checkpoint.started_ms ||
          (checkpoint.repeats == 0 && checkpoint.first_repeat_ms != -1) ||
          (checkpoint.repeats != 0 &&
           (checkpoint.first_repeat_ms < checkpoint.started_ms ||
            checkpoint.last_ms < checkpoint.first_repeat_ms)))) ||
        (checkpoint.pending &&
         (checkpoint.pending->room.size() > 64 ||
          !valid_motion_aggregate(checkpoint.pending->aggregate))) ||
        (checkpoint.pending && checkpoint.started_ms >= 0 &&
         checkpoint.repeats != 0) ||
        (checkpoint.first_motion_sequence != 0 &&
         checkpoint.source_generation == 0) ||
        (checkpoint.started_ms >= 0 && checkpoint.policy &&
         checkpoint.first_motion_sequence == 0) ||
        (checkpoint.policy && (checkpoint.policy->version == 0 ||
          checkpoint.policy->night_visit_merge_seconds < 1 ||
          checkpoint.policy->night_visit_merge_seconds > 86400)) ||
        (checkpoint.pending && checkpoint.pending->policy &&
         (checkpoint.pending->source_generation == 0 ||
          checkpoint.pending->first_motion_sequence == 0)) ||
        (checkpoint.pending && checkpoint.pending->policy &&
         (checkpoint.pending->policy->version == 0 ||
          checkpoint.pending->policy->night_visit_merge_seconds < 1 ||
          checkpoint.pending->policy->night_visit_merge_seconds > 86400))) return false;
    return true;
}

bool encode_activity_checkpoint(
        const activity::ActivityEpisode::Checkpoint& checkpoint, Bytes& out) {
    if (!valid_activity_checkpoint(checkpoint) || !put_location(out, checkpoint.room))
        return false;
    put_i64(out, checkpoint.started_ms);
    put_i64(out, checkpoint.first_repeat_ms);
    put_i64(out, checkpoint.last_ms);
    put_u32(out, checkpoint.repeats);
    out.push_back(checkpoint.outage ? 1 : 0);
    out.push_back(checkpoint.pending ? 1 : 0);
    if (checkpoint.pending) {
        if (!put_location(out, checkpoint.pending->room)) return false;
        put_u32(out, checkpoint.pending->aggregate.additional_count);
        put_i64(out, checkpoint.pending->aggregate.first_ms);
        put_i64(out, checkpoint.pending->aggregate.last_ms);
    }
    return true;
}

bool decode_activity_checkpoint(const Bytes& in, std::size_t& pos,
        activity::ActivityEpisode::Checkpoint& checkpoint) {
    std::uint64_t value = 0;
    if (!get_location(in, pos, checkpoint.room) ||
        !get_i64(in, pos, checkpoint.started_ms) ||
        !get_i64(in, pos, checkpoint.first_repeat_ms) ||
        !get_i64(in, pos, checkpoint.last_ms) ||
        !get_unsigned(in, pos, 4, value)) return false;
    checkpoint.repeats = static_cast<std::uint32_t>(value);
    if (pos + 2 > in.size() || in[pos] > 1 || in[pos + 1] > 1) return false;
    checkpoint.outage = in[pos++] != 0;
    const bool has_pending = in[pos++] != 0;
    if (has_pending) {
        activity::ActivityEpisode::Summary pending;
        if (!get_location(in, pos, pending.room) ||
            !get_unsigned(in, pos, 4, value)) return false;
        pending.aggregate.additional_count = static_cast<std::uint32_t>(value);
        if (!get_i64(in, pos, pending.aggregate.first_ms) ||
            !get_i64(in, pos, pending.aggregate.last_ms)) return false;
        checkpoint.pending = std::move(pending);
    }
    return valid_activity_checkpoint(checkpoint);
}

bool encode_retained_event(Bytes& out, const DomainEvent& event,
                           std::uint8_t version) {
    if (!put_location(out, event.location)) return false;
    put_u64(out, event.key.session_id);
    put_u64(out, event.key.sequence);
    out.push_back(static_cast<std::uint8_t>(event.kind));
    put_i64(out, event.monotonic_ms);
    put_i64(out, event.occurred_at);
    put_i64(out, event.received_at);
    put_u32(out, event.uncertainty_s);
    put_u16(out, event.battery_mv);
    out.push_back(event.is_test ? 1 : 0);
    out.push_back(static_cast<std::uint8_t>(event.sensor_type));
    std::uint16_t rssi_bits = 0;
    std::memcpy(&rssi_bits, &event.rssi_dbm, sizeof(rssi_bits));
    put_u16(out, rssi_bits);
    out.push_back(event.motion_aggregate ? 1 : 0);
    if (event.motion_aggregate) {
        put_u32(out, event.motion_aggregate->additional_count);
        put_i64(out, event.motion_aggregate->first_ms);
        put_i64(out, event.motion_aggregate->last_ms);
    }
    if (version >= 7 && !encode_activity_binding(event.activity_episode, out))
        return false;
    return true;
}

bool decode_retained_event(const Bytes& in, std::size_t& pos,
                           const std::string& source_id, DomainEvent& event,
                           std::uint8_t version) {
    std::uint64_t value = 0;
    event.key.source_id = source_id;
    if (!get_location(in, pos, event.location) ||
        !get_unsigned(in, pos, 8, event.key.session_id) ||
        !get_unsigned(in, pos, 8, event.key.sequence) || pos >= in.size() ||
        in[pos] > static_cast<std::uint8_t>(EventKind::MotionSummary)) return false;
    event.kind = static_cast<EventKind>(in[pos++]);
    if (!get_i64(in, pos, event.monotonic_ms) ||
        !get_i64(in, pos, event.occurred_at) ||
        !get_i64(in, pos, event.received_at) ||
        !get_unsigned(in, pos, 4, value)) return false;
    event.uncertainty_s = static_cast<std::uint32_t>(value);
    if (!get_unsigned(in, pos, 2, value)) return false;
    event.battery_mv = static_cast<std::uint16_t>(value);
    if (pos + 2 > in.size() || in[pos] > 1 ||
        in[pos + 1] > static_cast<std::uint8_t>(SensorType::System)) return false;
    event.is_test = in[pos++] != 0;
    event.sensor_type = static_cast<SensorType>(in[pos++]);
    if (!get_unsigned(in, pos, 2, value) || pos >= in.size()) return false;
    const auto rssi_bits = static_cast<std::uint16_t>(value);
    std::memcpy(&event.rssi_dbm, &rssi_bits, sizeof(rssi_bits));
    if (in[pos] > 1) return false;
    const bool has_aggregate = in[pos++];
    if (has_aggregate) {
        DomainEvent::MotionAggregate aggregate;
        if (!get_unsigned(in, pos, 4, value)) return false;
        aggregate.additional_count = static_cast<std::uint32_t>(value);
        if (!get_i64(in, pos, aggregate.first_ms) ||
            !get_i64(in, pos, aggregate.last_ms)) return false;
        event.motion_aggregate = aggregate;
    }
    if (version >= 7 && !decode_activity_binding(in, pos, event.activity_episode))
        return false;
    return (event.kind == EventKind::MotionSummary) == event.motion_aggregate.has_value() &&
           (!event.motion_aggregate || valid_motion_aggregate(*event.motion_aggregate)) &&
           valid_event_activity_binding(event);
}

bool encode(const NodeRuntimeRecoveryState& state, Bytes& out,
            std::uint8_t version = 3) {
    if (!put_string(out, state.node_id) || state.pending.size() > kMaximumEvents) return false;
    put_u64(out, state.prior_boot_session);
    put_u32(out, state.retirement_epoch);
    put_u64(out, state.durable_admission_highwater);
    put_u64(out, state.report_generation);
    out.push_back(state.gap_marker_required ? 1 : 0);
    out.push_back(static_cast<std::uint8_t>(state.pending.size()));
    for (const auto& pending : state.pending) {
        const auto& event = pending.event;
        const auto retained = std::find_if(state.retained.begin(), state.retained.end(),
            [&event](const DomainEvent& value) {
                return value.key.session_id == event.key.session_id &&
                       value.key.sequence == event.key.sequence;
            });
        if (pending.attempt > 255 ||
            !put_location(out, event.location)) return false;
        put_u64(out, event.key.session_id);
        put_u64(out, event.key.sequence);
        out.push_back(static_cast<std::uint8_t>(event.kind));
        put_i64(out, event.monotonic_ms);
        put_i64(out, event.occurred_at);
        put_i64(out, event.received_at);
        put_u32(out, event.uncertainty_s);
        put_u16(out, event.battery_mv);
        out.push_back(event.is_test ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(event.sensor_type));
        std::uint16_t rssi_bits = 0;
        std::memcpy(&rssi_bits, &event.rssi_dbm, sizeof(rssi_bits));
        put_u16(out, rssi_bits);
        out.push_back(static_cast<std::uint8_t>(pending.attempt));
        out.push_back(pending.periodic_backoff_counted ? 1 : 0);
        out.push_back(retained != state.retained.end() ? 1 : 0);
        out.push_back(event.motion_aggregate ? 1 : 0);
        if (event.motion_aggregate) {
            put_u32(out, event.motion_aggregate->additional_count);
            put_i64(out, event.motion_aggregate->first_ms);
            put_i64(out, event.motion_aggregate->last_ms);
        }
        if (version >= 7 && !encode_activity_binding(event.activity_episode, out))
            return false;
    }
    if (version >= 4) {
        std::vector<const DomainEvent*> independent;
        for (const auto& retained : state.retained) {
            const bool in_pending = std::any_of(state.pending.begin(), state.pending.end(),
                [&retained](const PendingTx& pending) {
                    return pending.event.key.source_id == retained.key.source_id &&
                           pending.event.key.session_id == retained.key.session_id &&
                           pending.event.key.sequence == retained.key.sequence;
                });
            if (!in_pending) independent.push_back(&retained);
        }
        if (independent.size() > kMaximumEvents) return false;
        out.push_back(static_cast<std::uint8_t>(independent.size()));
        for (const auto* event : independent)
            if (!encode_retained_event(out, *event, version)) return false;
    } else {
        for (const auto& retained : state.retained) {
            const bool in_pending = std::any_of(state.pending.begin(), state.pending.end(),
                [&retained](const PendingTx& pending) {
                    return pending.event.key.source_id == retained.key.source_id &&
                           pending.event.key.session_id == retained.key.session_id &&
                           pending.event.key.sequence == retained.key.sequence;
                });
            if (!in_pending) return false;
        }
    }
    if (version >= 5) {
        out.push_back(state.activity_episode ? 1 : 0);
        if (state.activity_episode &&
            !encode_activity_checkpoint(*state.activity_episode, out)) return false;
        if (state.activity_episode && version >= 6) {
            put_u64(out, state.activity_episode->source_generation);
            put_u64(out, state.activity_episode->pending
                ? state.activity_episode->pending->source_generation : 0);
        }
        if (state.activity_episode && version >= 7) {
            put_u64(out, state.activity_episode->first_motion_sequence);
            if (!encode_activity_policy(state.activity_episode->policy, out)) return false;
            put_u64(out, state.activity_episode->pending
                ? state.activity_episode->pending->first_motion_sequence : 0);
            if (!encode_activity_policy(state.activity_episode->pending
                    ? state.activity_episode->pending->policy
                    : std::optional<ActivityPolicyBinding>{}, out)) return false;
        }
    } else if (state.activity_episode) {
        return false;
    }
    return true;
}
bool decode(const Bytes& in, std::uint8_t version, NodeRuntimeRecoveryState& state) {
    std::size_t pos = 0;
    std::uint64_t value = 0;
    if (!get_string(in, pos, state.node_id) ||
        !get_unsigned(in, pos, 8, state.prior_boot_session))
        return false;
    if (version >= 3) {
        if (!get_unsigned(in, pos, 4, value)) return false;
        state.retirement_epoch = static_cast<std::uint32_t>(value);
        if (!get_unsigned(in, pos, 8, state.durable_admission_highwater) ||
            !get_unsigned(in, pos, 8, state.report_generation)) return false;
    }
    if (pos + 2 > in.size() || in[pos] > 1 || in[pos + 1] > kMaximumEvents)
        return false;
    state.gap_marker_required = in[pos++] != 0;
    const auto count = in[pos++];
    for (unsigned i = 0; i < count; ++i) {
        PendingTx pending;
        auto& event = pending.event;
        event.key.source_id = state.node_id;
        if (!get_location(in, pos, event.location) ||
            !get_unsigned(in, pos, 8, event.key.session_id) ||
            !get_unsigned(in, pos, 8, event.key.sequence) ||
            pos >= in.size() || in[pos] > static_cast<std::uint8_t>(EventKind::MotionSummary))
            return false;
        event.kind = static_cast<EventKind>(in[pos++]);
        if (!get_i64(in, pos, event.monotonic_ms) ||
            !get_i64(in, pos, event.occurred_at) ||
            !get_i64(in, pos, event.received_at) ||
            !get_unsigned(in, pos, 4, value)) return false;
        event.uncertainty_s = static_cast<std::uint32_t>(value);
        if (!get_unsigned(in, pos, 2, value)) return false;
        event.battery_mv = static_cast<std::uint16_t>(value);
        if (pos + 2 > in.size() || in[pos] > 1 ||
            in[pos + 1] > static_cast<std::uint8_t>(SensorType::System)) return false;
        event.is_test = in[pos++] != 0;
        event.sensor_type = static_cast<SensorType>(in[pos++]);
        if (!get_unsigned(in, pos, 2, value)) return false;
        const auto rssi_bits = static_cast<std::uint16_t>(value);
        std::memcpy(&event.rssi_dbm, &rssi_bits, sizeof(rssi_bits));
        if (pos + 3 > in.size() || in[pos + 1] > 1 || in[pos + 2] > 1)
            return false;
        pending.attempt = in[pos++];
        pending.periodic_backoff_counted = in[pos++] != 0;
        const bool retained = in[pos++] != 0;
        if (version >= 2) {
            if (pos >= in.size() || in[pos] > 1) return false;
            const bool has_aggregate = in[pos++] != 0;
            if (has_aggregate) {
                DomainEvent::MotionAggregate aggregate;
                if (!get_unsigned(in, pos, 4, value)) return false;
                aggregate.additional_count = static_cast<std::uint32_t>(value);
                if (!get_i64(in, pos, aggregate.first_ms) ||
                    !get_i64(in, pos, aggregate.last_ms)) return false;
                event.motion_aggregate = aggregate;
            }
        }
        if (version >= 7 && !decode_activity_binding(in, pos, event.activity_episode))
            return false;
        if ((event.kind == EventKind::MotionSummary) != event.motion_aggregate.has_value() ||
            (event.motion_aggregate && !valid_motion_aggregate(*event.motion_aggregate)) ||
            !valid_event_activity_binding(event))
            return false;
        if (retained) state.retained.push_back(event);
        state.pending.push_back(std::move(pending));
    }
    if (version >= 4) {
        if (pos >= in.size() || in[pos] > kMaximumEvents) return false;
        const auto independent_count = in[pos++];
        if (state.retained.size() + independent_count > kMaximumEvents) return false;
        for (unsigned i = 0; i < independent_count; ++i) {
            DomainEvent event;
            if (!decode_retained_event(in, pos, state.node_id, event, version)) return false;
            state.retained.push_back(std::move(event));
        }
    }
    if (version >= 5) {
        if (pos >= in.size() || in[pos] > 1) return false;
        const bool has_activity_checkpoint = in[pos++] != 0;
        if (has_activity_checkpoint) {
            activity::ActivityEpisode::Checkpoint checkpoint;
            if (!decode_activity_checkpoint(in, pos, checkpoint)) return false;
            if (version >= 6) {
                if (!get_unsigned(in, pos, 8, checkpoint.source_generation)) return false;
                std::uint64_t pending_generation = 0;
                if (!get_unsigned(in, pos, 8, pending_generation)) return false;
                if (checkpoint.pending)
                    checkpoint.pending->source_generation = pending_generation;
                else if (pending_generation != 0) return false;
                if (version >= 7) {
                    if (!get_unsigned(in, pos, 8,
                                      checkpoint.first_motion_sequence) ||
                        !decode_activity_policy(in, pos, checkpoint.policy)) return false;
                    std::uint64_t pending_first_sequence = 0;
                    std::optional<ActivityPolicyBinding> pending_policy;
                    if (!get_unsigned(in, pos, 8, pending_first_sequence) ||
                        !decode_activity_policy(in, pos, pending_policy)) return false;
                    if (checkpoint.pending) {
                        checkpoint.pending->first_motion_sequence = pending_first_sequence;
                        checkpoint.pending->policy = std::move(pending_policy);
                    } else if (pending_first_sequence != 0 || pending_policy) return false;
                }
            } else {
                // v5 bound checkpoint values to the authenticated boot session
                // in the enclosing record. Preserve that known origin during
                // a v6 reader migration without relabeling the values as UTC.
                if (checkpoint.started_ms >= 0)
                    checkpoint.source_generation = state.prior_boot_session;
                if (checkpoint.pending)
                    checkpoint.pending->source_generation = state.prior_boot_session;
            }
            state.activity_episode = std::move(checkpoint);
        }
    }
    return pos == in.size();
}
bool valid_identity(const std::string& value) {
    return !value.empty() && value.size() <= 64;
}

bool same_event_key(const EventKey& left, const EventKey& right) {
    return left.source_id == right.source_id &&
           left.session_id == right.session_id && left.sequence == right.sequence &&
           left.physical_device_id == right.physical_device_id;
}

bool same_event_payload(const DomainEvent& left, const DomainEvent& right) {
    return same_event_key(left.key, right.key) && left.kind == right.kind &&
           left.location == right.location && left.monotonic_ms == right.monotonic_ms &&
           left.occurred_at == right.occurred_at && left.received_at == right.received_at &&
           left.uncertainty_s == right.uncertainty_s && left.battery_mv == right.battery_mv &&
           left.is_test == right.is_test && left.sensor_type == right.sensor_type &&
           left.rssi_dbm == right.rssi_dbm &&
           left.motion_aggregate.has_value() == right.motion_aggregate.has_value() &&
           (!left.motion_aggregate ||
            (left.motion_aggregate->additional_count == right.motion_aggregate->additional_count &&
             left.motion_aggregate->first_ms == right.motion_aggregate->first_ms &&
             left.motion_aggregate->last_ms == right.motion_aggregate->last_ms)) &&
           left.activity_episode.has_value() == right.activity_episode.has_value() &&
           (!left.activity_episode || same_activity_episode_binding(
                *left.activity_episode, *right.activity_episode));
}
}  // namespace

bool encode_node_recovery_metadata(const NodeRuntimeRecoveryState& state, Bytes& out) {
    if (!state.retained.empty() || !state.pending.empty() ||
        !valid_identity(state.node_id) || state.prior_boot_session == 0 ||
        (state.activity_episode && (!valid_activity_checkpoint(*state.activity_episode) ||
         state.activity_episode->source_generation > state.prior_boot_session ||
         (state.activity_episode->pending &&
          state.activity_episode->pending->source_generation > state.prior_boot_session))))
        return false;
    out.clear();
    return encode(state, out, 7) && out.size() <= 1024;
}
bool decode_node_recovery_metadata(const Bytes& bytes, NodeRuntimeRecoveryState& state) {
    if (bytes.size() > 1024) return false;
    NodeRuntimeRecoveryState decoded;
    Bytes canonical;
    if (!decode(bytes, 7, decoded) || !encode_node_recovery_metadata(decoded, canonical) ||
        canonical != bytes) return false;
    state = std::move(decoded);
    return true;
}

bool encode_node_inventory_row(const DomainEvent& event, security::Bytes& out) {
    if (static_cast<unsigned>(event.kind)>static_cast<unsigned>(EventKind::MotionSummary) ||
        static_cast<unsigned>(event.sensor_type)>static_cast<unsigned>(SensorType::System) ||
        !event.key.physical_device_id.empty() || event.key.session_id == 0 ||
        event.key.sequence == 0 || !is_business_event(event.kind) ||
        (event.kind == EventKind::MotionSummary) != event.motion_aggregate.has_value() ||
        (event.motion_aggregate && !valid_motion_aggregate(*event.motion_aggregate)) ||
        !valid_event_activity_binding(event)) return false;
    security::Bytes encoded;
    if (event.activity_episode) {
        // 0xff cannot be a legacy location length (bounded to 64), so new
        // rows can preserve the old decoder path for context-free entries.
        encoded = {0xff, 3};
        if (!encode_retained_event(encoded, event, 7)) return false;
    } else if (!encode_retained_event(encoded, event, 6)) return false;
    out = std::move(encoded);
    return true;
}

bool decode_node_inventory_row(const security::Bytes& bytes, const std::string& node,
                               DomainEvent& event) {
    std::size_t position = 0;
    DomainEvent decoded;
    std::uint8_t version = 6;
    if (bytes.size() >= 2 && bytes[0] == 0xff) {
        if (bytes[1] != 3) return false;
        position = 2;
        version = 7;
    }
    if (!decode_retained_event(bytes, position, node, decoded, version) ||
        position != bytes.size())
        return false;
    security::Bytes canonical;
    if (!encode_node_inventory_row(decoded, canonical) || canonical != bytes) return false;
    event = std::move(decoded);
    return true;
}

NodeRecoveryRepository::NodeRecoveryRepository(
    security::CommissioningCrypto& crypto, security::SecurityBlobStore& store,
    const security::Key32& protected_wrapping_key, std::string home_id,
    std::string hub_id, std::string node_id, NodeRecoveryFormat format)
    : crypto_(crypto), store_(store), wrapping_key_(protected_wrapping_key),
      home_id_(std::move(home_id)), hub_id_(std::move(hub_id)),
      node_id_(std::move(node_id)), format_(format) {}

NodeRecoveryRepository::~NodeRecoveryRepository() {
    crypto_.secure_zero(wrapping_key_.data(), wrapping_key_.size());
}

bool NodeRecoveryRepository::valid(const NodeRuntimeRecoveryState& state) const {
    // These deployed codecs bind the logical Node through authenticated AAD
    // but do not encode an explicit physical-device field. Never accept a
    // snapshot whose EventKey would change when decoded. A future journal
    // codec must preserve that field explicitly if it supports such keys.
    for (const auto& event : state.retained)
        if (!event.key.physical_device_id.empty()) return false;
    for (const auto& pending : state.pending)
        if (!pending.event.key.physical_device_id.empty()) return false;
    const auto version = static_cast<std::uint8_t>(format_);
    const auto has_binding = [](const DomainEvent& event) {
        return event.activity_episode.has_value();
    };
    const bool needs_binding_format =
        std::any_of(state.retained.begin(), state.retained.end(), has_binding) ||
        std::any_of(state.pending.begin(), state.pending.end(),
            [&has_binding](const PendingTx& pending) { return has_binding(pending.event); }) ||
        (state.activity_episode &&
         (state.activity_episode->first_motion_sequence != 0 ||
          state.activity_episode->policy.has_value() ||
          (state.activity_episode->pending &&
           (state.activity_episode->pending->first_motion_sequence != 0 ||
            state.activity_episode->pending->policy.has_value()))));
    if (!valid_identity(home_id_) || !valid_identity(hub_id_) ||
        !valid_identity(node_id_) || state.node_id != node_id_ ||
        (version < 3 || version > 7) ||
        (version < 7 && needs_binding_format) ||
        (version < 5 && state.activity_episode.has_value()) ||
        (state.activity_episode && !valid_activity_checkpoint(*state.activity_episode)) ||
        state.prior_boot_session == 0 ||
        state.prior_boot_session == std::numeric_limits<std::uint64_t>::max() ||
        state.durable_admission_highwater == std::numeric_limits<std::uint64_t>::max() ||
        state.report_generation == std::numeric_limits<std::uint64_t>::max() ||
        state.pending.size() > kMaximumEvents || state.retained.size() > kMaximumEvents ||
        !std::any_of(wrapping_key_.begin(), wrapping_key_.end(),
                     [](std::uint8_t byte) { return byte != 0; })) return false;
    const auto inventory_mode = format_ != NodeRecoveryFormat::LegacyCoupledV3
        ? NodeInventoryMode::IndependentTxWindowCandidate
        : NodeInventoryMode::LegacyCoupled;
    NodeRuntime candidate(node_id_, state.prior_boot_session + 1, kMaximumEvents,
                          kMaximumEvents, inventory_mode);
    return candidate.restore_recovery(state, 0);
}

NodeRecoveryLoad NodeRecoveryRepository::load() {
    Bytes blob;
    bool found = false;
    if (!store_.read(blob, found)) return {NodeRecoveryLoadStatus::IoError, 0, std::nullopt};
    if (!found) return {};
    if (blob.size() < kHeaderSize + security::GcmTag{}.size() ||
        blob.size() > kMaximumBlob || blob[0] != 'G' || blob[1] != 'S' ||
        blob[2] != 'N' || blob[3] != 'R' || blob[4] < 1 ||
        blob[4] > static_cast<std::uint8_t>(format_))
        return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    std::size_t pos = 5;
    std::uint64_t generation = 0;
    if (!get_unsigned(blob, pos, 8, generation) || generation == 0)
        return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    security::Nonce12 nonce{};
    std::copy_n(blob.begin() + pos, nonce.size(), nonce.begin());
    pos += nonce.size();
    std::uint64_t length = 0;
    if (!get_unsigned(blob, pos, 2, length) ||
        blob.size() != kHeaderSize + length + security::GcmTag{}.size())
        return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    Bytes aad(blob.begin(), blob.begin() + kHeaderSize);
    if (!put_string(aad, home_id_) || !put_string(aad, hub_id_) ||
        !put_string(aad, node_id_))
        return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    Bytes cipher(blob.begin() + kHeaderSize, blob.end() - security::GcmTag{}.size());
    security::GcmTag tag{};
    std::copy_n(blob.end() - tag.size(), tag.size(), tag.begin());
    Bytes plain;
    if (!crypto_.open_aes256_gcm(wrapping_key_, nonce, aad, cipher, tag, plain))
        return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    NodeRuntimeRecoveryState state;
    const bool okay = decode(plain, blob[4], state) && valid(state);
    crypto_.secure_zero(plain.data(), plain.size());
    if (!okay) return {NodeRecoveryLoadStatus::Corrupt, 0, std::nullopt};
    return {NodeRecoveryLoadStatus::Ready, generation, std::move(state), blob[4]};
}

bool NodeRecoveryRepository::save(const NodeRuntimeRecoveryState& state) {
    // Only the inactive retrying owner permits a changed request after I/O.
    // Legacy callers retain their existing single-publication behavior.
    if (format_ != NodeRecoveryFormat::IndependentInventoryActivityV5 &&
        format_ != NodeRecoveryFormat::IndependentInventoryActivityProvenanceV6 &&
        format_ != NodeRecoveryFormat::IndependentInventoryActivityBindingV7)
        return save_once(state);
    if (uncertain_publication_) {
        if (!save_once(*uncertain_publication_)) return false;
        uncertain_publication_.reset();
    }
    const bool committed = save_once(state);
    if (!committed && last_save_status_ == NodeRecoverySaveStatus::RetryableIo)
        uncertain_publication_ = state;
    return committed;
}

bool NodeRecoveryRepository::save_once(const NodeRuntimeRecoveryState& state) {
    last_save_status_ = NodeRecoverySaveStatus::Rejected;
    if (!valid(state)) return false;
    const auto current = load();
    if (current.status != NodeRecoveryLoadStatus::Missing &&
        current.status != NodeRecoveryLoadStatus::Ready) {
        last_save_status_ = current.status == NodeRecoveryLoadStatus::IoError
            ? NodeRecoverySaveStatus::RetryableIo : NodeRecoverySaveStatus::IntegrityFailure;
        return false;
    }
    // Reconcile a previous uncertain publication before allocating another
    // generation or nonce. Equal authenticated canonical state is already done.
    if (current.state) {
        Bytes requested, selected;
        const auto version = static_cast<std::uint8_t>(format_);
        const bool equal = encode(state, requested, version) &&
            encode(*current.state, selected, version) && requested == selected;
        crypto_.secure_zero(requested.data(), requested.size());
        crypto_.secure_zero(selected.data(), selected.size());
        if (equal && current.format_version == version) { last_save_status_ = NodeRecoverySaveStatus::Committed; return true; }
    }
    if (current.state) {
        if (state.prior_boot_session < current.state->prior_boot_session) return false;
        if (state.prior_boot_session == current.state->prior_boot_session &&
            (state.durable_admission_highwater <
                 current.state->durable_admission_highwater ||
             state.report_generation < current.state->report_generation ||
             (current.state->retirement_epoch != 0 &&
              state.retirement_epoch < current.state->retirement_epoch))) return false;
        if (state.prior_boot_session > current.state->prior_boot_session &&
            state.report_generation <= current.state->report_generation) return false;
        const auto find_next = [&state](const DomainEvent& prior) -> const DomainEvent* {
            const auto pending = std::find_if(state.pending.begin(), state.pending.end(),
                [&prior](const PendingTx& item) {
                    return same_event_key(item.event.key, prior.key);
                });
            if (pending != state.pending.end()) return &pending->event;
            const auto retained = std::find_if(state.retained.begin(), state.retained.end(),
                [&prior](const DomainEvent& event) {
                    return same_event_key(event.key, prior.key);
                });
            return retained == state.retained.end() ? nullptr : &*retained;
        };
        for (const auto& prior : current.state->retained) {
            const auto* next = find_next(prior);
            if (next != nullptr && !same_event_payload(prior, *next)) return false;
        }
        for (const auto& pending : current.state->pending) {
            const auto* next = find_next(pending.event);
            if (next != nullptr && !same_event_payload(pending.event, *next)) return false;
        }
    }
    if (current.generation == std::numeric_limits<std::uint64_t>::max()) return false;
    const auto version = static_cast<std::uint8_t>(format_);
    Bytes plain;
    if (!encode(state, plain, version) ||
        plain.size() + kHeaderSize + security::GcmTag{}.size() > kMaximumBlob) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    security::Nonce12 nonce{};
    if (!crypto_.random_bytes(nonce.data(), nonce.size())) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    Bytes blob{'G', 'S', 'N', 'R', version};
    put_u64(blob, current.generation + 1);
    blob.insert(blob.end(), nonce.begin(), nonce.end());
    put_u16(blob, static_cast<std::uint16_t>(plain.size()));
    Bytes aad = blob;
    if (!put_string(aad, home_id_) || !put_string(aad, hub_id_) ||
        !put_string(aad, node_id_)) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    Bytes cipher;
    security::GcmTag tag{};
    const bool sealed = crypto_.seal_aes256_gcm(wrapping_key_, nonce, aad,
                                                 plain, cipher, tag);
    crypto_.secure_zero(plain.data(), plain.size());
    if (!sealed || cipher.size() + kHeaderSize + tag.size() > kMaximumBlob) return false;
    blob.insert(blob.end(), cipher.begin(), cipher.end());
    blob.insert(blob.end(), tag.begin(), tag.end());
    const bool write_reported_success = store_.write(blob);
    if (write_reported_success && store_.verifies_committed_bytes()) {
        last_save_status_ = NodeRecoverySaveStatus::Committed;
        return true;
    }

    // Resolve atomic write APIs that may persist successfully but return a
    // late error. The authenticated payload must match the whole candidate.
    const auto verified = load();
    Bytes expected_plain;
    Bytes verified_plain;
    const bool resolved = encode(state, expected_plain, version) &&
        verified.status == NodeRecoveryLoadStatus::Ready &&
        verified.generation == current.generation + 1 && verified.state &&
        encode(*verified.state, verified_plain, version) && verified_plain == expected_plain;
    crypto_.secure_zero(expected_plain.data(), expected_plain.size());
    crypto_.secure_zero(verified_plain.data(), verified_plain.size());
    last_save_status_ = resolved ? NodeRecoverySaveStatus::Committed :
        (verified.status == NodeRecoveryLoadStatus::Corrupt
            ? NodeRecoverySaveStatus::IntegrityFailure : NodeRecoverySaveStatus::RetryableIo);
    return resolved;
}

bool NodeRecoveryRepository::rebind_from_authenticated_previous(
        const NodeRuntimeRecoveryState& state, std::uint64_t previous_generation,
        const security::Bytes& previous_ciphertext,
        const std::string& previous_home_id, const std::string& previous_hub_id) {
    if (previous_home_id != home_id_ || previous_hub_id.empty() ||
        previous_hub_id == hub_id_ || previous_generation == 0 ||
        previous_generation == std::numeric_limits<std::uint64_t>::max() ||
        previous_ciphertext.size() < kHeaderSize + security::GcmTag{}.size() ||
        previous_ciphertext.size() > kMaximumBlob ||
        previous_ciphertext[0] != 'G' || previous_ciphertext[1] != 'S' ||
        previous_ciphertext[2] != 'N' || previous_ciphertext[3] != 'R' ||
        previous_ciphertext[4] < 1 ||
        previous_ciphertext[4] > static_cast<std::uint8_t>(format_) ||
        !valid(state)) return false;

    // The prior repository has already authenticated this ciphertext. Here we
    // fence the replacement to that exact preserved record; arbitrary or
    // concurrently changed bytes cannot be overwritten as a rebind.
    std::size_t old_pos = 5;
    std::uint64_t old_generation = 0;
    if (!get_unsigned(previous_ciphertext, old_pos, 8, old_generation) ||
        old_generation != previous_generation) return false;
    security::Bytes stored;
    bool found = false;
    if (!store_.read(stored, found) || !found || stored != previous_ciphertext)
        return false;

    const auto current = load();
    const auto version = static_cast<std::uint8_t>(format_);
    if (current.status == NodeRecoveryLoadStatus::Ready && current.state) {
        security::Bytes current_plain;
        security::Bytes requested_plain;
        const bool same = encode(*current.state, current_plain, version) &&
                          encode(state, requested_plain, version) &&
                          current_plain == requested_plain;
        crypto_.secure_zero(current_plain.data(), current_plain.size());
        crypto_.secure_zero(requested_plain.data(), requested_plain.size());
        return same;
    }
    if (current.status != NodeRecoveryLoadStatus::Corrupt ||
        previous_generation == std::numeric_limits<std::uint64_t>::max()) return false;

    security::Bytes plain;
    if (!encode(state, plain, version) ||
        plain.size() + kHeaderSize + security::GcmTag{}.size() > kMaximumBlob) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    security::Nonce12 nonce{};
    if (!crypto_.random_bytes(nonce.data(), nonce.size())) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    security::Bytes blob{'G', 'S', 'N', 'R', version};
    put_u64(blob, previous_generation + 1U);
    blob.insert(blob.end(), nonce.begin(), nonce.end());
    put_u16(blob, static_cast<std::uint16_t>(plain.size()));
    security::Bytes aad = blob;
    if (!put_string(aad, home_id_) || !put_string(aad, hub_id_) ||
        !put_string(aad, node_id_)) {
        crypto_.secure_zero(plain.data(), plain.size());
        return false;
    }
    security::Bytes cipher;
    security::GcmTag tag{};
    const bool sealed = crypto_.seal_aes256_gcm(wrapping_key_, nonce, aad,
                                                 plain, cipher, tag);
    crypto_.secure_zero(plain.data(), plain.size());
    if (!sealed || cipher.size() + kHeaderSize + tag.size() > kMaximumBlob)
        return false;
    blob.insert(blob.end(), cipher.begin(), cipher.end());
    blob.insert(blob.end(), tag.begin(), tag.end());
    const bool committed = store_.write(blob);
    const auto verified = load();
    security::Bytes expected_plain;
    security::Bytes actual_plain;
    const bool resolved = encode(state, expected_plain, version) &&
        verified.status == NodeRecoveryLoadStatus::Ready && verified.state &&
        verified.generation == previous_generation + 1U &&
        encode(*verified.state, actual_plain, version) && actual_plain == expected_plain;
    crypto_.secure_zero(expected_plain.data(), expected_plain.size());
    crypto_.secure_zero(actual_plain.data(), actual_plain.size());
    return committed || resolved;
}

bool NodeRecoveryRepository::initialize_after_gs117_fixture_data_retirement(
        const NodeRuntimeRecoveryState& retired_state,
        const NodeRuntimeRecoveryState& fresh_state,
        std::uint64_t previous_generation,
        const security::Bytes& previous_ciphertext,
        const std::string& previous_home_id,
        const std::string& previous_hub_id) {
    if (home_id_.empty() || home_id_ == previous_home_id ||
        hub_id_ != "hub-e072a1d38d34" || previous_hub_id.empty() ||
        previous_hub_id == hub_id_ || previous_generation == 0 ||
        previous_generation == std::numeric_limits<std::uint64_t>::max() ||
        previous_ciphertext.size() < kHeaderSize + security::GcmTag{}.size() ||
        previous_ciphertext.size() > kMaximumBlob ||
        previous_ciphertext[0] != 'G' || previous_ciphertext[1] != 'S' ||
        previous_ciphertext[2] != 'N' || previous_ciphertext[3] != 'R' ||
        previous_ciphertext[4] < 1 || previous_ciphertext[4] > 3 ||
        retired_state.gap_marker_required ||
        retired_state.prior_boot_session == 0 ||
        retired_state.prior_boot_session == std::numeric_limits<std::uint64_t>::max() ||
        retired_state.report_generation == std::numeric_limits<std::uint64_t>::max() ||
        !valid(fresh_state) || fresh_state.node_id != node_id_ ||
        fresh_state.prior_boot_session != retired_state.prior_boot_session ||
        fresh_state.retirement_epoch != 0 ||
        fresh_state.durable_admission_highwater != 0 ||
        fresh_state.report_generation != retired_state.report_generation ||
        fresh_state.gap_marker_required || !fresh_state.pending.empty() ||
        !fresh_state.retained.empty()) return false;

    const auto test_motion = [](const gs::DomainEvent& event) {
        return event.is_test &&
            (event.kind == gs::EventKind::Motion ||
             event.kind == gs::EventKind::MotionSummary);
    };
    if (!std::all_of(retired_state.retained.begin(), retired_state.retained.end(),
                     test_motion) ||
        !std::all_of(retired_state.pending.begin(), retired_state.pending.end(),
            [&test_motion](const PendingTx& pending) {
                return test_motion(pending.event);
            })) return false;

    std::size_t cursor = 5;
    std::uint64_t stored_generation = 0;
    if (!get_unsigned(previous_ciphertext, cursor, 8, stored_generation) ||
        stored_generation != previous_generation) return false;

    const auto current = load();
    security::Bytes expected_plain;
    if (!encode(fresh_state, expected_plain)) return false;
    if (current.status == NodeRecoveryLoadStatus::Ready && current.state) {
        security::Bytes current_plain;
        const bool same = current.generation == previous_generation + 1U &&
            encode(*current.state, current_plain) && current_plain == expected_plain;
        crypto_.secure_zero(expected_plain.data(), expected_plain.size());
        crypto_.secure_zero(current_plain.data(), current_plain.size());
        return same;
    }
    security::Bytes stored;
    bool found = false;
    if (!store_.read(stored, found) || !found || stored != previous_ciphertext)
        { crypto_.secure_zero(expected_plain.data(), expected_plain.size()); return false; }
    if (current.status != NodeRecoveryLoadStatus::Corrupt ||
        expected_plain.size() + kHeaderSize + security::GcmTag{}.size() > kMaximumBlob) {
        crypto_.secure_zero(expected_plain.data(), expected_plain.size());
        return false;
    }

    security::Nonce12 nonce{};
    if (!crypto_.random_bytes(nonce.data(), nonce.size())) {
        crypto_.secure_zero(expected_plain.data(), expected_plain.size());
        return false;
    }
    security::Bytes blob{'G', 'S', 'N', 'R', 3};
    put_u64(blob, previous_generation + 1U);
    blob.insert(blob.end(), nonce.begin(), nonce.end());
    put_u16(blob, static_cast<std::uint16_t>(expected_plain.size()));
    security::Bytes aad = blob;
    if (!put_string(aad, home_id_) || !put_string(aad, hub_id_) ||
        !put_string(aad, node_id_)) {
        crypto_.secure_zero(expected_plain.data(), expected_plain.size());
        return false;
    }
    security::Bytes cipher;
    security::GcmTag tag{};
    const bool sealed = crypto_.seal_aes256_gcm(
        wrapping_key_, nonce, aad, expected_plain, cipher, tag);
    crypto_.secure_zero(expected_plain.data(), expected_plain.size());
    if (!sealed || cipher.size() + kHeaderSize + tag.size() > kMaximumBlob)
        return false;
    blob.insert(blob.end(), cipher.begin(), cipher.end());
    blob.insert(blob.end(), tag.begin(), tag.end());
    const bool committed = store_.write(blob);
    const auto verified = load();
    security::Bytes actual_plain;
    const bool resolved = verified.status == NodeRecoveryLoadStatus::Ready &&
        verified.state && verified.generation == previous_generation + 1U &&
        encode(*verified.state, actual_plain) && encode(fresh_state, expected_plain) &&
        actual_plain == expected_plain;
    crypto_.secure_zero(actual_plain.data(), actual_plain.size());
    crypto_.secure_zero(expected_plain.data(), expected_plain.size());
    return committed || resolved;
}

}  // namespace gs::node
