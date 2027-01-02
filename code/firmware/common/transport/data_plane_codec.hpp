#pragma once

#include "gs/protocol.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace gs::transport {

// Normal sensor/business traffic uses this explicit data-plane envelope.
// The physically qualified FOTA protocol keeps its separate control-plane
// magic and is only classified here so it can never enter business decoding.
constexpr std::uint32_t kDataPlaneMagic = 0x47534450U;  // "GSDP"
constexpr std::uint32_t kFotaMagic = 0x4753464FU;       // existing "GSFO"
constexpr std::uint8_t kDataPlaneVersion = 1U;

constexpr std::size_t kMaxSourceIdBytes = 24U;
constexpr std::size_t kMaxLocationBytes = 24U;
constexpr std::size_t kMaxPayloadJsonBytes = 16U;
constexpr std::size_t kMaxAckReasonBytes = 48U;
constexpr std::size_t kMaxFrameBytes = 224U;

enum class FrameType : std::uint8_t {
    NodeMessage = 1U,
    NodeAck = 2U,
    NodeHealth = 3U,
    NodeHealthAck = 4U,
    NodeRetirementFragment = 5U,
    NodeRetirementAck = 6U,
    HubStorageEpoch = 7U,
    NodeTimeAnchor = 8U,
    NodeActivityPolicy = 9U,
    NodeActivityPolicyAck = 10U,
    ControlFota = 0x80U
};

enum class FrameClass {
    Unknown,
    NodeMessage,
    NodeAck,
    NodeHealth,
    NodeHealthAck,
    NodeRetirementFragment,
    NodeRetirementAck,
    HubStorageEpoch,
    NodeTimeAnchor,
    NodeActivityPolicy,
    NodeActivityPolicyAck,
    ControlFota
};

enum class CodecError {
    None,
    BufferTooSmall,
    FieldTooLong,
    InvalidValue,
    Truncated,
    BadMagic,
    UnsupportedVersion,
    UnknownFrameType,
    UnexpectedFrameType,
    LengthMismatch,
    TrailingData,
    MalformedFlags,
    UnsupportedSchema
};

struct EncodedFrame {
    std::array<std::uint8_t, kMaxFrameBytes> bytes{};
    std::size_t size{0};
};

struct EncodeResult {
    CodecError error{CodecError::None};
    EncodedFrame frame{};

    explicit operator bool() const { return error == CodecError::None; }
};

template <typename T>
struct DecodeResult {
    CodecError error{CodecError::None};
    std::optional<T> value;

    explicit operator bool() const {
        return error == CodecError::None && value.has_value();
    }
};

// Optional timing evidence sent only in response to an authenticated NodeHealth
// exchange. The Node still requires the matching outstanding health sequence,
// current authenticated transport session and an explicitly configured source
// clock policy before using it for future event occurrence mapping.
struct NodeTimeAnchor {
    std::uint64_t node_session_id{0};
    std::uint64_t health_sequence{0};
    std::uint64_t hub_boot_generation{0};
    EpochSeconds hub_utc_sample{0};
    std::uint64_t hub_uncertainty_ms{0};
    std::uint64_t remaining_validity_ms{0};
};

// Prospective, authenticated C3 aggregation policy delivered in response to a
// one-use NodeHealth sequence. Legacy Nodes ignore this frame and continue to
// receive the unchanged health ACK.
struct NodeActivityPolicyConfig {
    std::uint64_t node_session_id{0};
    std::uint64_t health_sequence{0};
    ActivityPolicyBinding policy;
};

// Sent only after the C3 has accepted the policy for its current authenticated
// session and persisted any required episode boundary/configuration update.
// The Hub retries delivery until this exact request is acknowledged.
struct NodeActivityPolicyAck {
    std::uint64_t node_session_id{0};
    std::uint64_t health_sequence{0};
    ActivityPolicyBinding policy;
};

FrameClass classify_frame(const std::uint8_t* data, std::size_t size);

EncodeResult encode_node_message(const NodeMessage& message);
DecodeResult<NodeMessage> decode_node_message(const std::uint8_t* data,
                                              std::size_t size);

EncodeResult encode_node_ack(const NodeAckMessage& message);
DecodeResult<NodeAckMessage> decode_node_ack(const std::uint8_t* data,
                                            std::size_t size);

EncodeResult encode_node_health(const NodeHealthSnapshot& health);
DecodeResult<NodeHealthSnapshot> decode_node_health(const std::uint8_t* data,
                                                    std::size_t size);

EncodeResult encode_node_health_ack(std::uint64_t health_sequence);
DecodeResult<std::uint64_t> decode_node_health_ack(const std::uint8_t* data,
                                                  std::size_t size);

EncodeResult encode_node_time_anchor(const NodeTimeAnchor& anchor);
DecodeResult<NodeTimeAnchor> decode_node_time_anchor(const std::uint8_t* data,
                                                     std::size_t size);

EncodeResult encode_node_activity_policy(const NodeActivityPolicyConfig& policy);
DecodeResult<NodeActivityPolicyConfig> decode_node_activity_policy(
    const std::uint8_t* data, std::size_t size);
EncodeResult encode_node_activity_policy_ack(const NodeActivityPolicyAck& ack);
DecodeResult<NodeActivityPolicyAck> decode_node_activity_policy_ack(
    const std::uint8_t* data, std::size_t size);

EncodeResult encode_hub_storage_epoch(std::uint32_t epoch);
DecodeResult<std::uint32_t> decode_hub_storage_epoch(const std::uint8_t* data,
                                                     std::size_t size);

}  // namespace gs::transport
