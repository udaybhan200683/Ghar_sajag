#pragma once

#include "runtime/hub_checkpoint_codec.hpp"

#include <algorithm>
#include <limits>
#include <string_view>

namespace gs::hub::storage {

// Candidate record payloads for the authenticated intent stream. The enclosing
// frame authenticates the encoding selector. Full values retain the exact
// legacy field layout. Compact values refer to a separately retained Home
// context and reconstruct the identical standalone payload.
class RuleIntentRecordCodec {
public:
    enum class Encoding : std::uint8_t { Full = 1, Compact = 2 };
    struct Context {
        CloudAuthorityBinding binding;
        security::Key32 digest{};
    };

    static bool encode_context(const Context& context, security::Bytes& bytes) {
        const auto& binding = context.binding;
        if (binding.home_id.empty() || binding.home_id.size() > 64 ||
            binding.hub_device_id.empty() || binding.hub_device_id.size() > 64 ||
            !binding.ownership_epoch) return false;
        bytes.clear();
        put_string(bytes, binding.home_id);
        put_string(bytes, binding.hub_device_id);
        put_integer(bytes, binding.ownership_epoch);
        return true;
    }

    static bool decode_context(const security::Bytes& bytes,
                               security::CommissioningCrypto& crypto,
                               const security::Key32& key, Context& context) {
        std::size_t at = 0;
        CloudAuthorityBinding binding;
        if (bytes.size() > 140 || !get_string(bytes, at, 64, binding.home_id) ||
            !get_string(bytes, at, 64, binding.hub_device_id) ||
            !get_integer(bytes, at, binding.ownership_epoch) || at != bytes.size()) return false;
        return make_context(binding, crypto, key, context);
    }

    static bool make_context(const CloudAuthorityBinding& binding,
                             security::CommissioningCrypto& crypto,
                             const security::Key32& key, Context& context) {
        Context candidate{binding, {}};
        security::Bytes fields;
        if (!encode_context(candidate, fields)) return false;
        security::Bytes bytes{'g','s','-','i','n','t','e','n','t','-','c','t','x',1};
        bytes.insert(bytes.end(), fields.begin(), fields.end());
        if (!crypto.hmac_sha256(key, bytes, candidate.digest)) return false;
        context = std::move(candidate);
        return true;
    }

    static bool encode(const HubRuleDecisionIntent& intent, const Context* context,
                       Encoding& encoding, security::Bytes& bytes) {
        if (!HubCheckpointCodec::encode_intent(intent, bytes)) return false;
        encoding = Encoding::Full;
        if (!context || !intent.origin_bound() || !(intent.origin_binding() == context->binding))
            return true;
        security::Bytes compact(context->digest.begin(), context->digest.end());
        const auto kind = static_cast<unsigned>(intent.decision.kind);
        const auto prefix = prefixes_[kind];
        const bool derived_key = !intent.source_event_key.empty() &&
            intent.decision.stable_key == std::string(prefix) + intent.source_event_key;
        const auto reason = std::find(reasons_.begin(), reasons_.end(), intent.decision.reason);
        compact.push_back(static_cast<std::uint8_t>(kind |
            (intent.decision.tone == RuleTone::Concern ? 0x10 : 0) |
            (intent.decision.resolves_prior ? 0x20 : 0) | (derived_key ? 0x40 : 0)));
        put_integer(compact, static_cast<std::uint64_t>(intent.decided_at));
        put_integer(compact, static_cast<std::uint64_t>(intent.decision.duration_seconds));
        put_string(compact, intent.source_event_key);
        if (!derived_key) put_string(compact, intent.decision.stable_key);
        const auto reason_code = reason == reasons_.end() ? 0U :
            static_cast<unsigned>(reason - reasons_.begin() + 1U);
        compact.push_back(static_cast<std::uint8_t>(reason_code));
        if (!reason_code) put_string(compact, intent.decision.reason);
        if (compact.size() < bytes.size()) {
            bytes = std::move(compact);
            encoding = Encoding::Compact;
        }
        return true;
    }

    static bool decode(Encoding encoding, const security::Bytes& bytes,
                       const Context* context, HubRuleDecisionIntent& intent) {
        if (encoding == Encoding::Full) return HubCheckpointCodec::decode_intent(bytes, intent);
        if (encoding != Encoding::Compact || !context || bytes.size() <= 32 ||
            bytes.size() > HubCheckpointCodec::maximum_intent_plaintext_bytes ||
            !std::equal(context->digest.begin(), context->digest.end(), bytes.begin())) return false;
        std::size_t at = context->digest.size();
        const auto flags = bytes[at++];
        const auto kind = static_cast<unsigned>(flags & 0x0f);
        if ((flags & 0x80) || kind >= prefixes_.size()) return false;
        std::uint64_t decided = 0, duration = 0;
        if (!get_integer(bytes, at, decided) || !get_integer(bytes, at, duration) ||
            decided > static_cast<std::uint64_t>(std::numeric_limits<EpochSeconds>::max()) ||
            duration > static_cast<std::uint64_t>(std::numeric_limits<EpochSeconds>::max())) return false;
        HubRuleDecisionIntent candidate;
        candidate.decision.kind = static_cast<RuleSignalKind>(kind);
        candidate.decision.tone = (flags & 0x10) ? RuleTone::Concern : RuleTone::Expected;
        candidate.decision.resolves_prior = (flags & 0x20) != 0;
        candidate.decision.create = true;
        candidate.decided_at = static_cast<EpochSeconds>(decided);
        candidate.decision.duration_seconds = static_cast<EpochSeconds>(duration);
        if (!get_string(bytes, at, 256, candidate.source_event_key)) return false;
        if (flags & 0x40) {
            if (candidate.source_event_key.empty()) return false;
            candidate.decision.stable_key = std::string(prefixes_[kind]) + candidate.source_event_key;
        } else if (!get_string(bytes, at, 256, candidate.decision.stable_key)) return false;
        if (at >= bytes.size()) return false;
        const auto reason = bytes[at++];
        if (reason > reasons_.size()) return false;
        if (reason) candidate.decision.reason = reasons_[reason - 1];
        else if (!get_string(bytes, at, 96, candidate.decision.reason)) return false;
        candidate.origin_home_id = context->binding.home_id;
        candidate.origin_hub_device_id = context->binding.hub_device_id;
        candidate.origin_ownership_epoch = context->binding.ownership_epoch;
        security::Bytes canonical;
        if (at != bytes.size() || !HubCheckpointCodec::encode_intent(candidate, canonical)) return false;
        intent = std::move(candidate);
        return true;
    }

private:
    inline static constexpr std::array<std::string_view, 9> prefixes_{
        "unexpected-door:", "door-left-open:", "door-left-open:",
        "daytime-inactivity:", "morning-complete:", "night-bathroom:",
        "night-common:", "post-door-inactivity:", "missing-morning:"};
    inline static constexpr std::array<std::string_view, 10> reasons_{
        "quiet_hours", "door_open_timeout", "door_closed", "no_activity_threshold",
        "configured_sequence_complete", "configured_ordered_sequence_complete",
        "configured_required_steps_complete", "night_visit_threshold_exceeded",
        "no_indoor_activity_after_door_close", "no_qualifying_evidence"};

    static void put_integer(security::Bytes& bytes, std::uint64_t value) {
        while (value >= 128) {
            bytes.push_back(static_cast<std::uint8_t>((value & 127U) | 128U));
            value >>= 7;
        }
        bytes.push_back(static_cast<std::uint8_t>(value));
    }
    static bool get_integer(const security::Bytes& bytes, std::size_t& at,
                            std::uint64_t& value) {
        value = 0;
        for (unsigned i = 0; i < 10 && at < bytes.size(); ++i) {
            const auto byte = bytes[at++];
            if (i == 9 && byte > 1) return false;
            value |= static_cast<std::uint64_t>(byte & 127U) << (i * 7U);
            if (!(byte & 128U)) return i == 0 || byte != 0;
        }
        return false;
    }
    static void put_string(security::Bytes& bytes, const std::string& value) {
        put_integer(bytes, value.size());
        bytes.insert(bytes.end(), value.begin(), value.end());
    }
    static bool get_string(const security::Bytes& bytes, std::size_t& at,
                           std::size_t maximum, std::string& value) {
        std::uint64_t size = 0;
        if (!get_integer(bytes, at, size) || size > maximum || size > bytes.size() - at) return false;
        value.assign(bytes.begin() + at, bytes.begin() + at + static_cast<std::size_t>(size));
        at += static_cast<std::size_t>(size);
        return true;
    }
};

} // namespace gs::hub::storage
