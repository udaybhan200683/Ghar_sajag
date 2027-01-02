#include "firmware/common/transport/data_plane_codec.hpp"

#include <limits>
#include <string>
#include <utility>

namespace gs::transport {
namespace {

constexpr std::size_t kHeaderBytes = 8U;
constexpr std::uint8_t kOccurredAtPresent = 1U << 0U;
constexpr std::uint8_t kPowerPresent = 1U << 1U;
constexpr std::uint8_t kIsTest = 1U << 2U;
constexpr std::uint8_t kMotionAggregatePresent = 1U << 3U;
constexpr std::uint8_t kKnownFlags = kOccurredAtPresent | kPowerPresent |
    kIsTest | kMotionAggregatePresent;

class Writer {
public:
    explicit Writer(EncodedFrame& frame) : frame_(frame) {}

    bool u8(std::uint8_t value) {
        if (!space(1U)) return false;
        frame_.bytes[position_++] = value;
        return true;
    }

    bool u16(std::uint16_t value) {
        return u8(static_cast<std::uint8_t>((value >> 8U) & 0xFFU)) &&
               u8(static_cast<std::uint8_t>(value & 0xFFU));
    }

    bool i16(std::int16_t value) {
        const auto encoded = value >= 0
            ? static_cast<std::uint16_t>(value)
            : static_cast<std::uint16_t>(
                  std::numeric_limits<std::uint16_t>::max() -
                  static_cast<std::uint16_t>(-(static_cast<std::int32_t>(value) + 1)));
        return u16(encoded);
    }

    bool u32(std::uint32_t value) {
        return u8(static_cast<std::uint8_t>((value >> 24U) & 0xFFU)) &&
               u8(static_cast<std::uint8_t>((value >> 16U) & 0xFFU)) &&
               u8(static_cast<std::uint8_t>((value >> 8U) & 0xFFU)) &&
               u8(static_cast<std::uint8_t>(value & 0xFFU));
    }

    bool u64(std::uint64_t value) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            if (!u8(static_cast<std::uint8_t>((value >> shift) & 0xFFU))) return false;
        }
        return true;
    }

    bool i64(std::int64_t value) {
        const auto encoded = value >= 0
            ? static_cast<std::uint64_t>(value)
            : std::numeric_limits<std::uint64_t>::max() -
                  static_cast<std::uint64_t>(-(value + 1));
        return u64(encoded);
    }

    bool string8(const std::string& value, std::size_t maximum) {
        if (value.size() > maximum || value.size() > 0xFFU) return false;
        if (!u8(static_cast<std::uint8_t>(value.size())) || !space(value.size())) return false;
        for (const char byte : value) frame_.bytes[position_++] = static_cast<std::uint8_t>(byte);
        return true;
    }

    bool finish(FrameType type) {
        if (position_ < kHeaderBytes) return false;
        const auto payload_size = position_ - kHeaderBytes;
        if (payload_size > std::numeric_limits<std::uint16_t>::max()) return false;
        frame_.bytes[0] = static_cast<std::uint8_t>((kDataPlaneMagic >> 24U) & 0xFFU);
        frame_.bytes[1] = static_cast<std::uint8_t>((kDataPlaneMagic >> 16U) & 0xFFU);
        frame_.bytes[2] = static_cast<std::uint8_t>((kDataPlaneMagic >> 8U) & 0xFFU);
        frame_.bytes[3] = static_cast<std::uint8_t>(kDataPlaneMagic & 0xFFU);
        frame_.bytes[4] = kDataPlaneVersion;
        frame_.bytes[5] = static_cast<std::uint8_t>(type);
        frame_.bytes[6] = static_cast<std::uint8_t>((payload_size >> 8U) & 0xFFU);
        frame_.bytes[7] = static_cast<std::uint8_t>(payload_size & 0xFFU);
        frame_.size = position_;
        return true;
    }

    bool reserve_header() {
        if (!space(kHeaderBytes)) return false;
        position_ = kHeaderBytes;
        return true;
    }

private:
    bool space(std::size_t count) const {
        return count <= frame_.bytes.size() - position_;
    }

    EncodedFrame& frame_;
    std::size_t position_{0};
};

class Reader {
public:
    Reader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}

    bool u8(std::uint8_t& value) {
        if (!available(1U)) return false;
        value = data_[position_++];
        return true;
    }

    bool u16(std::uint16_t& value) {
        std::uint8_t high = 0;
        std::uint8_t low = 0;
        if (!u8(high) || !u8(low)) return false;
        value = static_cast<std::uint16_t>((static_cast<std::uint16_t>(high) << 8U) | low);
        return true;
    }

    bool i16(std::int16_t& value) {
        std::uint16_t encoded = 0;
        if (!u16(encoded)) return false;
        if (encoded <= static_cast<std::uint16_t>(std::numeric_limits<std::int16_t>::max())) {
            value = static_cast<std::int16_t>(encoded);
        } else {
            value = static_cast<std::int16_t>(
                -1 - static_cast<std::int32_t>(std::numeric_limits<std::uint16_t>::max() - encoded));
        }
        return true;
    }

    bool u32(std::uint32_t& value) {
        value = 0;
        for (int index = 0; index < 4; ++index) {
            std::uint8_t byte = 0;
            if (!u8(byte)) return false;
            value = (value << 8U) | byte;
        }
        return true;
    }

    bool u64(std::uint64_t& value) {
        value = 0;
        for (int index = 0; index < 8; ++index) {
            std::uint8_t byte = 0;
            if (!u8(byte)) return false;
            value = (value << 8U) | byte;
        }
        return true;
    }

    bool i64(std::int64_t& value) {
        std::uint64_t encoded = 0;
        if (!u64(encoded)) return false;
        if (encoded <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            value = static_cast<std::int64_t>(encoded);
        } else {
            value = -1 - static_cast<std::int64_t>(
                std::numeric_limits<std::uint64_t>::max() - encoded);
        }
        return true;
    }

    bool string8(std::string& value, std::size_t maximum) {
        std::uint8_t length = 0;
        if (!u8(length) || length > maximum || !available(length)) return false;
        value.assign(reinterpret_cast<const char*>(data_ + position_), length);
        position_ += length;
        return true;
    }

    bool at_end() const { return position_ == size_; }

private:
    bool available(std::size_t count) const {
        return count <= size_ - position_;
    }

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t position_{kHeaderBytes};
};

CodecError validate_header(const std::uint8_t* data, std::size_t size,
                           FrameType expected) {
    if (data == nullptr || size < kHeaderBytes) return CodecError::Truncated;
    const std::uint32_t magic =
        (static_cast<std::uint32_t>(data[0]) << 24U) |
        (static_cast<std::uint32_t>(data[1]) << 16U) |
        (static_cast<std::uint32_t>(data[2]) << 8U) |
        static_cast<std::uint32_t>(data[3]);
    if (magic != kDataPlaneMagic) return CodecError::BadMagic;
    if (data[4] != kDataPlaneVersion) return CodecError::UnsupportedVersion;

    const auto type = data[5];
    if (type != static_cast<std::uint8_t>(FrameType::NodeMessage) &&
        type != static_cast<std::uint8_t>(FrameType::NodeAck) &&
        type != static_cast<std::uint8_t>(FrameType::NodeHealth) &&
        type != static_cast<std::uint8_t>(FrameType::NodeHealthAck) &&
        type != static_cast<std::uint8_t>(FrameType::NodeRetirementFragment) &&
        type != static_cast<std::uint8_t>(FrameType::NodeRetirementAck) &&
        type != static_cast<std::uint8_t>(FrameType::HubStorageEpoch) &&
        type != static_cast<std::uint8_t>(FrameType::NodeTimeAnchor) &&
        type != static_cast<std::uint8_t>(FrameType::NodeActivityPolicy) &&
        type != static_cast<std::uint8_t>(FrameType::NodeActivityPolicyAck) &&
        type != static_cast<std::uint8_t>(FrameType::ControlFota)) {
        return CodecError::UnknownFrameType;
    }
    if (type != static_cast<std::uint8_t>(expected)) return CodecError::UnexpectedFrameType;

    const auto payload_size = static_cast<std::size_t>(
        (static_cast<std::uint16_t>(data[6]) << 8U) | data[7]);
    const auto expected_size = kHeaderBytes + payload_size;
    if (size < expected_size) return CodecError::Truncated;
    if (size > expected_size) return CodecError::TrailingData;
    return CodecError::None;
}

std::optional<std::uint8_t> encode_event_kind(EventKind kind) {
    switch (kind) {
        case EventKind::Motion: return 1U;
        case EventKind::DoorOpen: return 2U;
        case EventKind::DoorClosed: return 3U;
        case EventKind::OkPressed: return 4U;
        case EventKind::CallFamily: return 5U;
        case EventKind::Heartbeat: return 6U;
        case EventKind::PrivacyOn: return 7U;
        case EventKind::PrivacyOff: return 8U;
        case EventKind::Gap: return 9U;
        case EventKind::MotionSummary: return 10U;
    }
    return std::nullopt;
}

std::optional<EventKind> decode_event_kind(std::uint8_t value) {
    switch (value) {
        case 1U: return EventKind::Motion;
        case 2U: return EventKind::DoorOpen;
        case 3U: return EventKind::DoorClosed;
        case 4U: return EventKind::OkPressed;
        case 5U: return EventKind::CallFamily;
        case 6U: return EventKind::Heartbeat;
        case 7U: return EventKind::PrivacyOn;
        case 8U: return EventKind::PrivacyOff;
        case 9U: return EventKind::Gap;
        case 10U: return EventKind::MotionSummary;
        default: return std::nullopt;
    }
}

std::optional<std::uint8_t> encode_sensor_type(SensorType type) {
    switch (type) {
        case SensorType::Unknown: return 0U;
        case SensorType::Pir: return 1U;
        case SensorType::Reed: return 2U;
        case SensorType::Button: return 3U;
        case SensorType::Heartbeat: return 4U;
        case SensorType::System: return 5U;
    }
    return std::nullopt;
}

std::optional<SensorType> decode_sensor_type(std::uint8_t value) {
    switch (value) {
        case 0U: return SensorType::Unknown;
        case 1U: return SensorType::Pir;
        case 2U: return SensorType::Reed;
        case 3U: return SensorType::Button;
        case 4U: return SensorType::Heartbeat;
        case 5U: return SensorType::System;
        default: return std::nullopt;
    }
}

std::optional<std::uint8_t> encode_ack_class(AckClass ack) {
    switch (ack) {
        case AckClass::Durable: return 1U;
        case AckClass::ReceivedVolatile: return 2U;
        case AckClass::DiscardedPolicy: return 3U;
        case AckClass::Rejected: return 4U;
    }
    return std::nullopt;
}

std::optional<AckClass> decode_ack_class(std::uint8_t value) {
    switch (value) {
        case 1U: return AckClass::Durable;
        case 2U: return AckClass::ReceivedVolatile;
        case 3U: return AckClass::DiscardedPolicy;
        case 4U: return AckClass::Rejected;
        default: return std::nullopt;
    }
}

bool write_power(Writer& writer, const NodePowerTelemetry& power) {
    return writer.u64(power.deep_sleep_ms) && writer.u64(power.awake_ms) &&
           writer.u64(power.sensor_active_ms) && writer.u64(power.radio_tx_ms) &&
           writer.u64(power.radio_rx_ms) && writer.u64(power.radio_tx_packets) &&
           writer.u64(power.radio_retries) && writer.u64(power.wake_count) &&
           writer.u64(power.heartbeat_count) && writer.u64(power.boot_count) &&
           writer.u64(power.brownout_count);
}

bool read_power(Reader& reader, NodePowerTelemetry& power) {
    return reader.u64(power.deep_sleep_ms) && reader.u64(power.awake_ms) &&
           reader.u64(power.sensor_active_ms) && reader.u64(power.radio_tx_ms) &&
           reader.u64(power.radio_rx_ms) && reader.u64(power.radio_tx_packets) &&
           reader.u64(power.radio_retries) && reader.u64(power.wake_count) &&
           reader.u64(power.heartbeat_count) && reader.u64(power.boot_count) &&
           reader.u64(power.brownout_count);
}

}  // namespace

FrameClass classify_frame(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size < 4U) return FrameClass::Unknown;
    const bool fota_big_endian = data[0] == 0x47U && data[1] == 0x53U &&
                                 data[2] == 0x46U && data[3] == 0x4FU;
    const bool fota_esp_little_endian = data[0] == 0x4FU && data[1] == 0x46U &&
                                        data[2] == 0x53U && data[3] == 0x47U;
    if (fota_big_endian || fota_esp_little_endian) return FrameClass::ControlFota;
    if (size < kHeaderBytes || data[0] != 0x47U || data[1] != 0x53U ||
        data[2] != 0x44U || data[3] != 0x50U || data[4] != kDataPlaneVersion) {
        return FrameClass::Unknown;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeMessage)) {
        return FrameClass::NodeMessage;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeAck)) {
        return FrameClass::NodeAck;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeHealth)) {
        return FrameClass::NodeHealth;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeHealthAck)) {
        return FrameClass::NodeHealthAck;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeRetirementFragment)) {
        return FrameClass::NodeRetirementFragment;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeRetirementAck)) {
        return FrameClass::NodeRetirementAck;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::HubStorageEpoch)) {
        return FrameClass::HubStorageEpoch;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeTimeAnchor)) {
        return FrameClass::NodeTimeAnchor;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeActivityPolicy)) {
        return FrameClass::NodeActivityPolicy;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::NodeActivityPolicyAck)) {
        return FrameClass::NodeActivityPolicyAck;
    }
    if (data[5] == static_cast<std::uint8_t>(FrameType::ControlFota)) {
        return FrameClass::ControlFota;
    }
    return FrameClass::Unknown;
}

EncodeResult encode_node_message(const NodeMessage& message) {
    EncodeResult result;
    if (!valid_node_message(message)) {
        result.error = message.schema == NodeProtocolPolicy::wire_schema ||
                       message.schema == NodeProtocolPolicy::previous_wire_schema ||
                       message.schema == NodeProtocolPolicy::activity_binding_wire_schema
            ? CodecError::InvalidValue : CodecError::UnsupportedSchema;
        return result;
    }
    if (message.node_id.size() > kMaxSourceIdBytes ||
        message.location.size() > kMaxLocationBytes ||
        message.payload_json.size() > kMaxPayloadJsonBytes) {
        result.error = CodecError::FieldTooLong;
        return result;
    }
    const auto sensor = encode_sensor_type(message.sensor_type);
    const auto event = encode_event_kind(message.event_type);
    if (!sensor || !event) {
        result.error = CodecError::InvalidValue;
        return result;
    }

    Writer writer(result.frame);
    std::uint8_t flags = message.is_test ? kIsTest : 0U;
    if (message.occurred_at) flags |= kOccurredAtPresent;
    if (message.power) flags |= kPowerPresent;
    if (message.motion_aggregate) flags |= kMotionAggregatePresent;
    const bool ok = writer.reserve_header() && writer.u32(message.schema) &&
        writer.string8(message.node_id, kMaxSourceIdBytes) &&
        writer.u64(message.session_id) && writer.u64(message.sequence_number) &&
        writer.u8(*sensor) && writer.u8(*event) &&
        writer.string8(message.location, kMaxLocationBytes) &&
        writer.i64(message.monotonic_ms) && writer.u8(flags) &&
        (!message.occurred_at || writer.i64(*message.occurred_at)) &&
        writer.u32(message.time_uncertainty_ms) && writer.u16(message.battery_mv) &&
        writer.i16(message.rssi_dbm) &&
        (!message.power || write_power(writer, *message.power)) &&
        (!message.motion_aggregate ||
            (writer.u32(message.motion_aggregate->additional_count) &&
             writer.i64(message.motion_aggregate->first_ms) &&
             writer.i64(message.motion_aggregate->last_ms))) &&
        writer.string8(message.payload_json, kMaxPayloadJsonBytes) &&
        (message.schema != NodeProtocolPolicy::activity_binding_wire_schema ||
            (writer.u64(message.activity_episode->source_generation) &&
             writer.u64(message.activity_episode->first_motion_sequence) &&
             writer.u8(message.activity_episode->policy ? 1U : 0U) &&
             (!message.activity_episode->policy ||
                (writer.u32(message.activity_episode->policy->version) &&
                 writer.u32(message.activity_episode->policy->night_visit_merge_seconds))))) &&
        writer.finish(FrameType::NodeMessage);
    if (!ok) result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<NodeMessage> decode_node_message(const std::uint8_t* data,
                                              std::size_t size) {
    DecodeResult<NodeMessage> result;
    result.error = validate_header(data, size, FrameType::NodeMessage);
    if (result.error != CodecError::None) return result;

    Reader reader(data, size);
    NodeMessage message;
    std::uint8_t sensor_value = 0;
    std::uint8_t event_value = 0;
    std::uint8_t flags = 0;
    if (!reader.u32(message.schema) ||
        !reader.string8(message.node_id, kMaxSourceIdBytes) ||
        !reader.u64(message.session_id) || !reader.u64(message.sequence_number) ||
        !reader.u8(sensor_value) || !reader.u8(event_value) ||
        !reader.string8(message.location, kMaxLocationBytes) ||
        !reader.i64(message.monotonic_ms) || !reader.u8(flags)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (message.schema != NodeProtocolPolicy::wire_schema &&
        message.schema != NodeProtocolPolicy::previous_wire_schema &&
        message.schema != NodeProtocolPolicy::activity_binding_wire_schema) {
        result.error = CodecError::UnsupportedSchema;
        return result;
    }
    if ((flags & static_cast<std::uint8_t>(~kKnownFlags)) != 0U) {
        result.error = CodecError::MalformedFlags;
        return result;
    }
    const auto sensor = decode_sensor_type(sensor_value);
    const auto event = decode_event_kind(event_value);
    if (!sensor || !event) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    message.sensor_type = *sensor;
    message.event_type = *event;
    message.is_test = (flags & kIsTest) != 0U;
    if (message.schema == NodeProtocolPolicy::previous_wire_schema &&
        (flags & kMotionAggregatePresent) != 0U) {
        result.error = CodecError::MalformedFlags;
        return result;
    }
    if ((flags & kOccurredAtPresent) != 0U) {
        EpochSeconds occurred_at = 0;
        if (!reader.i64(occurred_at)) {
            result.error = CodecError::Truncated;
            return result;
        }
        message.occurred_at = occurred_at;
    }
    if (!reader.u32(message.time_uncertainty_ms) ||
        !reader.u16(message.battery_mv) || !reader.i16(message.rssi_dbm)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if ((flags & kPowerPresent) != 0U) {
        NodePowerTelemetry power;
        if (!read_power(reader, power)) {
            result.error = CodecError::Truncated;
            return result;
        }
        message.power = power;
    }
    if ((flags & kMotionAggregatePresent) != 0U) {
        DomainEvent::MotionAggregate aggregate;
        if (!reader.u32(aggregate.additional_count) ||
            !reader.i64(aggregate.first_ms) || !reader.i64(aggregate.last_ms)) {
            result.error = CodecError::Truncated;
            return result;
        }
        message.motion_aggregate = aggregate;
    }
    if (!reader.string8(message.payload_json, kMaxPayloadJsonBytes)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (message.schema == NodeProtocolPolicy::activity_binding_wire_schema) {
        ActivityEpisodeBinding binding;
        std::uint8_t has_policy = 0;
        if (!reader.u64(binding.source_generation) ||
            !reader.u64(binding.first_motion_sequence) || !reader.u8(has_policy) ||
            has_policy > 1U) {
            result.error = CodecError::Truncated;
            return result;
        }
        if (has_policy != 0U) {
            ActivityPolicyBinding policy;
            if (!reader.u32(policy.version) ||
                !reader.u32(policy.night_visit_merge_seconds)) {
                result.error = CodecError::Truncated;
                return result;
            }
            binding.policy = policy;
        }
        message.activity_episode = std::move(binding);
    }
    if (!reader.at_end()) {
        result.error = CodecError::LengthMismatch;
        return result;
    }
    if (!valid_node_message(message)) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    result.value = std::move(message);
    return result;
}

EncodeResult encode_node_ack(const NodeAckMessage& message) {
    EncodeResult result;
    if (message.schema != NodeProtocolPolicy::ack_schema) {
        result.error = CodecError::UnsupportedSchema;
        return result;
    }
    if (message.node_id.empty() || message.session_id == 0U ||
        message.sequence_number == 0U || message.hub_received_at < 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    if (message.node_id.size() > kMaxSourceIdBytes ||
        message.reason.size() > kMaxAckReasonBytes) {
        result.error = CodecError::FieldTooLong;
        return result;
    }
    const auto ack = encode_ack_class(message.ack_type);
    if (!ack) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    const bool ok = writer.reserve_header() && writer.u32(message.schema) &&
        writer.string8(message.node_id, kMaxSourceIdBytes) &&
        writer.u64(message.session_id) && writer.u64(message.sequence_number) &&
        writer.u8(*ack) && writer.i64(message.hub_received_at) &&
        writer.string8(message.reason, kMaxAckReasonBytes) &&
        writer.finish(FrameType::NodeAck);
    if (!ok) result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<NodeAckMessage> decode_node_ack(const std::uint8_t* data,
                                            std::size_t size) {
    DecodeResult<NodeAckMessage> result;
    result.error = validate_header(data, size, FrameType::NodeAck);
    if (result.error != CodecError::None) return result;

    Reader reader(data, size);
    NodeAckMessage message;
    std::uint8_t ack_value = 0;
    if (!reader.u32(message.schema) ||
        !reader.string8(message.node_id, kMaxSourceIdBytes) ||
        !reader.u64(message.session_id) || !reader.u64(message.sequence_number) ||
        !reader.u8(ack_value) || !reader.i64(message.hub_received_at) ||
        !reader.string8(message.reason, kMaxAckReasonBytes)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (message.schema != NodeProtocolPolicy::ack_schema) {
        result.error = CodecError::UnsupportedSchema;
        return result;
    }
    const auto ack = decode_ack_class(ack_value);
    if (!ack || message.node_id.empty() || message.session_id == 0U ||
        message.sequence_number == 0U || message.hub_received_at < 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    if (!reader.at_end()) {
        result.error = CodecError::LengthMismatch;
        return result;
    }
    message.ack_type = *ack;
    result.value = std::move(message);
    return result;
}

EncodeResult encode_node_health(const NodeHealthSnapshot& health) {
    EncodeResult result;
    if (!valid_node_health(health)) {
        const bool supported_schema =
            health.schema == NodeHealthSnapshot::sensing_evidence_schema_version ||
            health.schema == NodeHealthSnapshot::legacy_schema_version ||
            health.schema == NodeHealthSnapshot::schema_version ||
            health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version ||
            health.schema == NodeHealthSnapshot::c8_ack_wait_trace_schema_version;
        result.error = supported_schema ? CodecError::InvalidValue
                                        : CodecError::UnsupportedSchema;
        return result;
    }
    if (health.node_id.size() > kMaxSourceIdBytes) {
        result.error = CodecError::FieldTooLong;
        return result;
    }

    if (health.schema == NodeHealthSnapshot::sensing_evidence_schema_version) {
        const auto& evidence = *health.sensing_evidence;
        Writer writer(result.frame);
        if (!writer.reserve_header() || !writer.u32(health.schema) ||
            !writer.string8(health.node_id, kMaxSourceIdBytes) ||
            !writer.u64(health.session_id) || !writer.u64(health.health_sequence) ||
            !writer.u64(health.uptime_ms) ||
            !writer.u8(static_cast<std::uint8_t>(evidence.state)) ||
            !writer.u8(static_cast<std::uint8_t>(evidence.reason)) ||
            !writer.u64(evidence.continuous_since_ms) || !writer.u64(evidence.confirmed_ms) ||
            !writer.u64(evidence.valid_until_ms) || !writer.i64(evidence.confirmed_at) ||
            !writer.i64(evidence.valid_until) || !writer.finish(FrameType::NodeHealth))
            result.error = CodecError::BufferTooSmall;
        return result;
    }
    if (health.schema == NodeHealthSnapshot::c8_ack_wait_trace_schema_version) {
        const auto& trace = *health.c8_ack_wait_trace;
        Writer writer(result.frame);
        bool ok = writer.reserve_header() &&
            writer.u32(health.schema) &&
            writer.string8(health.node_id, kMaxSourceIdBytes) &&
            writer.u64(health.session_id) && writer.u64(health.health_sequence) &&
            writer.u64(health.uptime_ms) && writer.u32(health.reset_reason) &&
            writer.u16(health.retained_count) && writer.u64(health.oldest_sequence) &&
            writer.u32(trace.boot_generation) &&
            writer.u64(trace.event_key_session_id) &&
            writer.u64(trace.event_key_sequence) &&
            writer.u8(trace.event_count) && writer.u8(trace.overflow_count) &&
            writer.u8(trace.missing_intervals) &&
            writer.u8(trace.sleep_entries_during_ack_wait) &&
            writer.u8(trace.post_ack_sleep_entries) &&
            writer.u8(trace.post_ack_sleep_eligible_count) &&
            writer.u16(trace.sleep_inhibit_decisions) &&
            writer.u32(trace.sleep_inhibitor_mask) &&
            writer.u8(trace.sleep_reason_count);
        for (std::size_t i = 0; ok && i < trace.sleep_reason_masks.size(); ++i)
            ok = writer.u32(trace.sleep_reason_masks[i]);
        ok = ok && writer.u16(trace.flags) &&
            writer.u8(trace.interval_open ? 1U : 0U) &&
            writer.u8(trace.evidence_complete ? 1U : 0U);
        for (std::size_t i = 0; ok && i < trace.event_count; ++i) {
            const auto& event = trace.events[i];
            ok = writer.u32(event.uptime_ms) &&
                writer.u8(static_cast<std::uint8_t>(event.kind)) &&
                writer.u8(event.value);
        }
        if (!ok || !writer.finish(FrameType::NodeHealth))
            result.error = CodecError::BufferTooSmall;
        return result;
    }

    Writer writer(result.frame);
    const bool ok = writer.reserve_header() && writer.u32(health.schema) &&
        writer.string8(health.node_id, kMaxSourceIdBytes) &&
        writer.u64(health.session_id) && writer.u64(health.health_sequence) &&
        writer.u64(health.uptime_ms) && writer.u32(health.reset_reason) &&
        writer.u8(health.raw_pir_level ? 1U : 0U) &&
        writer.u32(health.raw_pir_edges) && writer.u32(health.accepted_pir) &&
        writer.u32(health.rejected_pir) && writer.u32(health.store_full) &&
        writer.u32(health.dropped_motion) && writer.u32(health.priority_rejected) &&
        writer.u32(health.sensing_liveness) && writer.u32(health.runtime_liveness) &&
        writer.u8(static_cast<std::uint8_t>(health.last_breadcrumb)) &&
        writer.u16(health.retained_count) && writer.u64(health.oldest_sequence) &&
        writer.u8(health.radio_in_flight ? 1U : 0U) &&
        writer.u32(health.tx_attempts) && writer.u32(health.mac_success) &&
        writer.u32(health.mac_failure) && writer.u32(health.durable_acks) &&
        writer.u32(health.volatile_acks) && writer.u32(health.retries) &&
        writer.u32(health.periodic_backoff_entries) &&
        writer.u16(static_cast<std::uint16_t>(health.last_error)) &&
        writer.u32(health.free_heap) && writer.u32(health.minimum_free_heap) &&
        writer.u8(health.maintenance_active ? 1U : 0U);
    const bool telemetry_ok = !ok ||
        health.schema == NodeHealthSnapshot::legacy_schema_version ||
        (writer.u32(health.light_sleep_entry_count) &&
         writer.u32(health.timer_wake_count) &&
         writer.u32(health.gpio_wake_count) &&
         writer.u32(health.other_wake_count) &&
         writer.u8(static_cast<std::uint8_t>(health.last_wake_cause)) &&
         writer.u32(health.last_sleep_requested_ms) &&
         writer.u32(health.last_sleep_elapsed_ms));
    bool c8_trace_ok = true;
    if (ok && telemetry_ok &&
        health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version) {
        const auto& trace = *health.c8_physical_sleep_trace;
        c8_trace_ok = writer.u32(trace.pir_high_episodes) &&
            writer.u32(trace.pir_high_total_ms) &&
            writer.u32(trace.pir_high_max_episode_ms) &&
            writer.u32(trace.sleep_decisions_inhibited_pir_high) &&
            writer.u32(trace.entry_races_aborted_pir_high) &&
            writer.u32(trace.sleep_entries_with_gpio4_high) &&
            writer.u8(trace.last_sleep_entry_gpio4_high ? 1U : 0U) &&
            writer.u8(trace.last_wake_gpio4_high ? 1U : 0U) &&
            writer.u8(trace.last_radio_restore_result) &&
            writer.u8(trace.last_owner_resumed ? 1U : 0U);
    }
    if (!ok || !telemetry_ok || !c8_trace_ok ||
        !writer.finish(FrameType::NodeHealth)) {
        result.error = CodecError::BufferTooSmall;
    }
    return result;
}

DecodeResult<NodeHealthSnapshot> decode_node_health(const std::uint8_t* data,
                                                    std::size_t size) {
    DecodeResult<NodeHealthSnapshot> result;
    result.error = validate_header(data, size, FrameType::NodeHealth);
    if (result.error != CodecError::None) return result;

    Reader reader(data, size);
    NodeHealthSnapshot health;
    std::uint8_t raw_pir = 0;
    std::uint8_t breadcrumb = 0;
    std::uint8_t in_flight = 0;
    std::uint16_t last_error = 0;
    std::uint8_t maintenance = 0;
    std::uint8_t wake_cause = 0;
    std::uint8_t last_entry_gpio4_high = 0;
    std::uint8_t last_wake_gpio4_high = 0;
    std::uint8_t last_radio_restore_result = 0;
    std::uint8_t last_owner_resumed = 0;
    if (!reader.u32(health.schema)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (health.schema == NodeHealthSnapshot::sensing_evidence_schema_version) {
        SensingEvidenceReport evidence;
        std::uint8_t state = 0, reason = 0;
        if (!reader.string8(health.node_id, kMaxSourceIdBytes) ||
            !reader.u64(health.session_id) || !reader.u64(health.health_sequence) ||
            !reader.u64(health.uptime_ms) || !reader.u8(state) || !reader.u8(reason) ||
            !reader.u64(evidence.continuous_since_ms) || !reader.u64(evidence.confirmed_ms) ||
            !reader.u64(evidence.valid_until_ms) || !reader.i64(evidence.confirmed_at) ||
            !reader.i64(evidence.valid_until)) {
            result.error = CodecError::Truncated;
            return result;
        }
        evidence.state = static_cast<SensingState>(state);
        evidence.reason = static_cast<SensingReason>(reason);
        health.sensing_evidence = evidence;
        if (!reader.at_end()) result.error = CodecError::LengthMismatch;
        else if (!valid_node_health(health)) result.error = CodecError::InvalidValue;
        else result.value = health;
        return result;
    }
    if (health.schema == NodeHealthSnapshot::c8_ack_wait_trace_schema_version) {
        NodeHealthSnapshot::C8AckWaitTrace trace;
        std::uint8_t interval_open = 0;
        std::uint8_t evidence_complete = 0;
        if (!reader.string8(health.node_id, kMaxSourceIdBytes) ||
            !reader.u64(health.session_id) || !reader.u64(health.health_sequence) ||
            !reader.u64(health.uptime_ms) || !reader.u32(health.reset_reason) ||
            !reader.u16(health.retained_count) || !reader.u64(health.oldest_sequence) ||
            !reader.u32(trace.boot_generation) ||
            !reader.u64(trace.event_key_session_id) ||
            !reader.u64(trace.event_key_sequence) || !reader.u8(trace.event_count) ||
            !reader.u8(trace.overflow_count) || !reader.u8(trace.missing_intervals) ||
            !reader.u8(trace.sleep_entries_during_ack_wait) ||
            !reader.u8(trace.post_ack_sleep_entries) ||
            !reader.u8(trace.post_ack_sleep_eligible_count) ||
            !reader.u16(trace.sleep_inhibit_decisions) ||
            !reader.u32(trace.sleep_inhibitor_mask) ||
            !reader.u8(trace.sleep_reason_count)) {
            result.error = CodecError::Truncated;
            return result;
        }
        for (auto& reason_mask : trace.sleep_reason_masks) {
            if (!reader.u32(reason_mask)) {
                result.error = CodecError::Truncated;
                return result;
            }
        }
        if (!reader.u16(trace.flags) || !reader.u8(interval_open) ||
            !reader.u8(evidence_complete)) {
            result.error = CodecError::Truncated;
            return result;
        }
        if (interval_open > 1U || evidence_complete > 1U ||
            trace.event_count > trace.events.size()) {
            result.error = CodecError::InvalidValue;
            return result;
        }
        trace.interval_open = interval_open != 0U;
        trace.evidence_complete = evidence_complete != 0U;
        for (std::size_t i = 0; i < trace.event_count; ++i) {
            std::uint8_t kind = 0;
            auto& event = trace.events[i];
            if (!reader.u32(event.uptime_ms) || !reader.u8(kind) ||
                !reader.u8(event.value)) {
                result.error = CodecError::Truncated;
                return result;
            }
            event.kind = static_cast<NodeHealthSnapshot::C8AckWaitTrace::EventKind>(kind);
        }
        if (!reader.at_end()) {
            result.error = CodecError::LengthMismatch;
            return result;
        }
        health.c8_ack_wait_trace = trace;
        if (!valid_node_health(health)) {
            result.error = CodecError::InvalidValue;
            return result;
        }
        result.value = std::move(health);
        return result;
    }
    if (!reader.string8(health.node_id, kMaxSourceIdBytes) ||
        !reader.u64(health.session_id) || !reader.u64(health.health_sequence) ||
        !reader.u64(health.uptime_ms) || !reader.u32(health.reset_reason) ||
        !reader.u8(raw_pir) || !reader.u32(health.raw_pir_edges) ||
        !reader.u32(health.accepted_pir) || !reader.u32(health.rejected_pir) ||
        !reader.u32(health.store_full) || !reader.u32(health.dropped_motion) ||
        !reader.u32(health.priority_rejected) || !reader.u32(health.sensing_liveness) ||
        !reader.u32(health.runtime_liveness) || !reader.u8(breadcrumb) ||
        !reader.u16(health.retained_count) || !reader.u64(health.oldest_sequence) ||
        !reader.u8(in_flight) || !reader.u32(health.tx_attempts) ||
        !reader.u32(health.mac_success) || !reader.u32(health.mac_failure) ||
        !reader.u32(health.durable_acks) || !reader.u32(health.volatile_acks) ||
        !reader.u32(health.retries) || !reader.u32(health.periodic_backoff_entries) ||
        !reader.u16(last_error) || !reader.u32(health.free_heap) ||
        !reader.u32(health.minimum_free_heap) || !reader.u8(maintenance)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (health.schema == NodeHealthSnapshot::schema_version ||
        health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version) {
        if (!reader.u32(health.light_sleep_entry_count) ||
            !reader.u32(health.timer_wake_count) ||
            !reader.u32(health.gpio_wake_count) ||
            !reader.u32(health.other_wake_count) || !reader.u8(wake_cause) ||
            !reader.u32(health.last_sleep_requested_ms) ||
            !reader.u32(health.last_sleep_elapsed_ms)) {
            result.error = CodecError::Truncated;
            return result;
        }
    }
    if (health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version) {
        NodeHealthSnapshot::C8PhysicalSleepTrace trace;
        if (!reader.u32(trace.pir_high_episodes) ||
            !reader.u32(trace.pir_high_total_ms) ||
            !reader.u32(trace.pir_high_max_episode_ms) ||
            !reader.u32(trace.sleep_decisions_inhibited_pir_high) ||
            !reader.u32(trace.entry_races_aborted_pir_high) ||
            !reader.u32(trace.sleep_entries_with_gpio4_high) ||
            !reader.u8(last_entry_gpio4_high) ||
            !reader.u8(last_wake_gpio4_high) ||
            !reader.u8(last_radio_restore_result) ||
            !reader.u8(last_owner_resumed)) {
            result.error = CodecError::Truncated;
            return result;
        }
        if (last_entry_gpio4_high > 1U || last_wake_gpio4_high > 1U ||
            last_radio_restore_result > 2U || last_owner_resumed > 1U) {
            result.error = CodecError::InvalidValue;
            return result;
        }
        trace.last_sleep_entry_gpio4_high = last_entry_gpio4_high != 0U;
        trace.last_wake_gpio4_high = last_wake_gpio4_high != 0U;
        trace.last_radio_restore_result = last_radio_restore_result;
        trace.last_owner_resumed = last_owner_resumed != 0U;
        health.c8_physical_sleep_trace = trace;
    }
    if (!reader.at_end()) {
        result.error = CodecError::LengthMismatch;
        return result;
    }
    if (health.schema != NodeHealthSnapshot::legacy_schema_version &&
        health.schema != NodeHealthSnapshot::schema_version &&
        health.schema != NodeHealthSnapshot::c8_physical_trace_schema_version &&
        health.schema != NodeHealthSnapshot::c8_ack_wait_trace_schema_version) {
        result.error = CodecError::UnsupportedSchema;
        return result;
    }
    if (raw_pir > 1U || in_flight > 1U || maintenance > 1U ||
        breadcrumb < static_cast<std::uint8_t>(NodeBreadcrumb::Boot) ||
        breadcrumb > static_cast<std::uint8_t>(NodeBreadcrumb::FotaResume) ||
        last_error > static_cast<std::uint16_t>(NodeHealthError::FotaTimeout) ||
        ((health.schema == NodeHealthSnapshot::schema_version ||
          health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version) &&
         wake_cause > static_cast<std::uint8_t>(
             NodeHealthSnapshot::SleepWakeCause::Other))) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    health.raw_pir_level = raw_pir != 0U;
    health.radio_in_flight = in_flight != 0U;
    health.maintenance_active = maintenance != 0U;
    health.last_breadcrumb = static_cast<NodeBreadcrumb>(breadcrumb);
    health.last_error = static_cast<NodeHealthError>(last_error);
    if (health.schema == NodeHealthSnapshot::schema_version ||
        health.schema == NodeHealthSnapshot::c8_physical_trace_schema_version) {
        health.last_wake_cause =
            static_cast<NodeHealthSnapshot::SleepWakeCause>(wake_cause);
    }
    if (!valid_node_health(health)) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    result.value = std::move(health);
    return result;
}

EncodeResult encode_node_health_ack(std::uint64_t health_sequence) {
    EncodeResult result;
    if (health_sequence == 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    if (!writer.reserve_header() || !writer.u64(health_sequence) ||
        !writer.finish(FrameType::NodeHealthAck))
        result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<std::uint64_t> decode_node_health_ack(const std::uint8_t* data,
                                                  std::size_t size) {
    DecodeResult<std::uint64_t> result;
    result.error = validate_header(data, size, FrameType::NodeHealthAck);
    if (result.error != CodecError::None) return result;
    Reader reader(data, size);
    std::uint64_t sequence = 0;
    if (!reader.u64(sequence)) result.error = CodecError::Truncated;
    else if (!reader.at_end()) result.error = CodecError::LengthMismatch;
    else if (sequence == 0) result.error = CodecError::InvalidValue;
    else result.value = sequence;
    return result;
}

EncodeResult encode_node_time_anchor(const NodeTimeAnchor& anchor) {
    EncodeResult result;
    if (anchor.node_session_id == 0 || anchor.health_sequence == 0 ||
        anchor.hub_boot_generation == 0 || anchor.hub_utc_sample <= 0 ||
        anchor.remaining_validity_ms == 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    if (!writer.reserve_header() || !writer.u64(anchor.node_session_id) ||
        !writer.u64(anchor.health_sequence) ||
        !writer.u64(anchor.hub_boot_generation) ||
        !writer.i64(anchor.hub_utc_sample) ||
        !writer.u64(anchor.hub_uncertainty_ms) ||
        !writer.u64(anchor.remaining_validity_ms) ||
        !writer.finish(FrameType::NodeTimeAnchor))
        result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<NodeTimeAnchor> decode_node_time_anchor(const std::uint8_t* data,
                                                     std::size_t size) {
    DecodeResult<NodeTimeAnchor> result;
    result.error = validate_header(data, size, FrameType::NodeTimeAnchor);
    if (result.error != CodecError::None) return result;
    Reader reader(data, size);
    NodeTimeAnchor anchor;
    if (!reader.u64(anchor.node_session_id) ||
        !reader.u64(anchor.health_sequence) ||
        !reader.u64(anchor.hub_boot_generation) ||
        !reader.i64(anchor.hub_utc_sample) ||
        !reader.u64(anchor.hub_uncertainty_ms) ||
        !reader.u64(anchor.remaining_validity_ms)) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (!reader.at_end()) {
        result.error = CodecError::LengthMismatch;
        return result;
    }
    if (anchor.node_session_id == 0 || anchor.health_sequence == 0 ||
        anchor.hub_boot_generation == 0 || anchor.hub_utc_sample <= 0 ||
        anchor.remaining_validity_ms == 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    result.value = anchor;
    return result;
}

EncodeResult encode_node_activity_policy(const NodeActivityPolicyConfig& value) {
    EncodeResult result;
    if (value.node_session_id == 0 || value.health_sequence == 0 ||
        value.policy.version == 0 || value.policy.night_visit_merge_seconds < 1 ||
        value.policy.night_visit_merge_seconds > 86400) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    if (!writer.reserve_header() || !writer.u64(value.node_session_id) ||
        !writer.u64(value.health_sequence) || !writer.u32(value.policy.version) ||
        !writer.u32(value.policy.night_visit_merge_seconds) ||
        !writer.finish(FrameType::NodeActivityPolicy))
        result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<NodeActivityPolicyConfig> decode_node_activity_policy(
        const std::uint8_t* data, std::size_t size) {
    DecodeResult<NodeActivityPolicyConfig> result;
    result.error = validate_header(data, size, FrameType::NodeActivityPolicy);
    if (result.error != CodecError::None) return result;
    Reader reader(data, size);
    NodeActivityPolicyConfig value;
    if (!reader.u64(value.node_session_id) || !reader.u64(value.health_sequence) ||
        !reader.u32(value.policy.version) ||
        !reader.u32(value.policy.night_visit_merge_seconds) || !reader.at_end()) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (value.node_session_id == 0 || value.health_sequence == 0 ||
        value.policy.version == 0 || value.policy.night_visit_merge_seconds < 1 ||
        value.policy.night_visit_merge_seconds > 86400) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    result.value = value;
    return result;
}

EncodeResult encode_node_activity_policy_ack(const NodeActivityPolicyAck& ack) {
    EncodeResult result;
    if (ack.node_session_id == 0 || ack.health_sequence == 0 ||
        ack.policy.version == 0 || ack.policy.night_visit_merge_seconds < 1 ||
        ack.policy.night_visit_merge_seconds > 86400) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    if (!writer.reserve_header() || !writer.u64(ack.node_session_id) ||
        !writer.u64(ack.health_sequence) || !writer.u32(ack.policy.version) ||
        !writer.u32(ack.policy.night_visit_merge_seconds) ||
        !writer.finish(FrameType::NodeActivityPolicyAck))
        result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<NodeActivityPolicyAck> decode_node_activity_policy_ack(
        const std::uint8_t* data, std::size_t size) {
    DecodeResult<NodeActivityPolicyAck> result;
    result.error = validate_header(data, size, FrameType::NodeActivityPolicyAck);
    if (result.error != CodecError::None) return result;
    Reader reader(data, size);
    NodeActivityPolicyAck ack;
    if (!reader.u64(ack.node_session_id) || !reader.u64(ack.health_sequence) ||
        !reader.u32(ack.policy.version) ||
        !reader.u32(ack.policy.night_visit_merge_seconds) || !reader.at_end()) {
        result.error = CodecError::Truncated;
        return result;
    }
    if (ack.node_session_id == 0 || ack.health_sequence == 0 ||
        ack.policy.version == 0 || ack.policy.night_visit_merge_seconds < 1 ||
        ack.policy.night_visit_merge_seconds > 86400) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    result.value = ack;
    return result;
}

EncodeResult encode_hub_storage_epoch(std::uint32_t epoch) {
    EncodeResult result;
    if (epoch == 0) {
        result.error = CodecError::InvalidValue;
        return result;
    }
    Writer writer(result.frame);
    if (!writer.reserve_header() || !writer.u32(epoch) ||
        !writer.finish(FrameType::HubStorageEpoch))
        result.error = CodecError::BufferTooSmall;
    return result;
}

DecodeResult<std::uint32_t> decode_hub_storage_epoch(const std::uint8_t* data,
                                                     std::size_t size) {
    DecodeResult<std::uint32_t> result;
    result.error = validate_header(data, size, FrameType::HubStorageEpoch);
    if (result.error != CodecError::None) return result;
    Reader reader(data, size);
    std::uint32_t epoch = 0;
    if (!reader.u32(epoch)) result.error = CodecError::Truncated;
    else if (!reader.at_end()) result.error = CodecError::LengthMismatch;
    else if (epoch == 0) result.error = CodecError::InvalidValue;
    else result.value = epoch;
    return result;
}

}  // namespace gs::transport
