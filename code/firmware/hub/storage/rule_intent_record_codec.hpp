#pragma once

#include "runtime/hub_checkpoint_codec.hpp"

#include <algorithm>
#include <charconv>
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
        // Exact canonical EventKey prefix through the sequence separator.
        // These strings belong to the authenticated stream context, so
        // identity ledger compaction cannot invalidate a result reference.
        std::vector<std::string> source_prefixes;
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
        if (!context.source_prefixes.empty()) {
            if (context.source_prefixes.size()>6) return false;
            bytes.push_back(1); // versioned source context extension
            put_integer(bytes, context.source_prefixes.size());
            for (const auto& prefix:context.source_prefixes) {
                if (prefix.empty() || prefix.size()>255 || prefix.back()!='q') return false;
                put_string(bytes,prefix);
            }
        }
        return bytes.size()<=790;
    }

    static bool decode_context(const security::Bytes& bytes,
                               security::CommissioningCrypto& crypto,
                               const security::Key32& key, Context& context) {
        std::size_t at = 0;
        CloudAuthorityBinding binding;
        if (bytes.size() > 790 || !get_string(bytes, at, 64, binding.home_id) ||
            !get_string(bytes, at, 64, binding.hub_device_id) ||
            !get_integer(bytes, at, binding.ownership_epoch)) return false;
        Context candidate{binding, {}, {}};
        if (at<bytes.size()) {
            std::uint64_t count=0;
            if (bytes[at++]!=1 || !get_integer(bytes,at,count) || count==0 || count>6) return false;
            for (std::uint64_t i=0;i<count;++i) {
                std::string prefix;
                if (!get_string(bytes,at,255,prefix) || prefix.empty() || prefix.back()!='q' ||
                    std::find(candidate.source_prefixes.begin(),candidate.source_prefixes.end(),prefix)!=
                        candidate.source_prefixes.end()) return false;
                candidate.source_prefixes.push_back(std::move(prefix));
            }
        }
        if (at!=bytes.size() || !authenticate_context(candidate,crypto,key)) return false;
        context=std::move(candidate);
        return true;
    }

    static bool make_context(const CloudAuthorityBinding& binding,
                             security::CommissioningCrypto& crypto,
                             const security::Key32& key, Context& context) {
        Context candidate{binding, {}, {}};
        if (!authenticate_context(candidate,crypto,key)) return false;
        context=std::move(candidate);
        return true;
    }

    static bool extend_source_context(Context& context, const std::string& source,
            security::CommissioningCrypto& crypto, const security::Key32& key) {
        std::string prefix; std::uint64_t sequence=0;
        if (!split_source(source,prefix,sequence) ||
            std::find(context.source_prefixes.begin(),context.source_prefixes.end(),prefix)!=
                context.source_prefixes.end()) return false;
        auto candidate=context;
        if (candidate.source_prefixes.size()>=6) candidate.source_prefixes.clear();
        candidate.source_prefixes.push_back(prefix);
        // The frame-size bound may be reached before six maximum-size
        // prefixes. Start a new bounded context in that case.
        security::Bytes encoded;
        if (!encode_context(candidate,encoded)) {
            candidate.source_prefixes={std::move(prefix)};
        }
        if (!authenticate_context(candidate,crypto,key)) return false;
        context=std::move(candidate);
        return true;
    }

    static bool authenticate_context(Context& candidate, security::CommissioningCrypto& crypto,
            const security::Key32& key) {
        security::Bytes fields;
        if (!encode_context(candidate, fields)) return false;
        security::Bytes bytes{'g','s','-','i','n','t','e','n','t','-','c','t','x',1};
        bytes.insert(bytes.end(), fields.begin(), fields.end());
        if (!crypto.hmac_sha256(key, bytes, candidate.digest)) return false;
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
        if (context->source_prefixes.empty()) {
            put_string(compact, intent.source_event_key);
            if (!derived_key) put_string(compact, intent.decision.stable_key);
        } else {
            put_source(compact,intent.source_event_key,*context);
            if (!derived_key) {
                const bool prefixed=intent.decision.stable_key.compare(0,prefix.size(),prefix)==0;
                compact.push_back(prefixed?1:0);
                if (prefixed) put_source(compact,intent.decision.stable_key.substr(prefix.size()),*context);
                else put_string(compact,intent.decision.stable_key);
            }
        }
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
        if (context->source_prefixes.empty()) {
            if (!get_string(bytes,at,256,candidate.source_event_key)) return false;
        } else if (!get_source(bytes,at,*context,candidate.source_event_key)) return false;
        if (flags & 0x40) {
            if (candidate.source_event_key.empty()) return false;
            candidate.decision.stable_key = std::string(prefixes_[kind]) + candidate.source_event_key;
        } else if (context->source_prefixes.empty()) {
            if (!get_string(bytes,at,256,candidate.decision.stable_key)) return false;
        } else {
            if (at>=bytes.size() || bytes[at]>1) return false;
            if (bytes[at++]) {
                std::string anchor;
                if (!get_source(bytes,at,*context,anchor)) return false;
                candidate.decision.stable_key=std::string(prefixes_[kind])+anchor;
            } else if (!get_string(bytes,at,256,candidate.decision.stable_key)) return false;
        }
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

    static bool split_source(const std::string& source,std::string& prefix,std::uint64_t& sequence) {
        const auto separator=source.rfind('q');
        if (source.empty() || source.front()!='p' || separator==std::string::npos ||
            separator+1>=source.size() || separator>=255) return false;
        const auto begin=source.data()+separator+1;
        const auto end=source.data()+source.size();
        const auto parsed=std::from_chars(begin,end,sequence);
        if (parsed.ec!=std::errc{} || parsed.ptr!=end || sequence==0 ||
            std::to_string(sequence)!=source.substr(separator+1)) return false;
        prefix=source.substr(0,separator+1);
        return true;
    }
    static void put_source(security::Bytes& bytes,const std::string& source,const Context& context) {
        std::string prefix; std::uint64_t sequence=0;
        if (split_source(source,prefix,sequence)) {
            const auto found=std::find(context.source_prefixes.begin(),context.source_prefixes.end(),prefix);
            if (found!=context.source_prefixes.end()) {
                bytes.push_back(static_cast<std::uint8_t>(found-context.source_prefixes.begin()+1));
                put_integer(bytes,sequence);
                return;
            }
        }
        bytes.push_back(0);
        put_string(bytes,source);
    }
    static bool get_source(const security::Bytes& bytes,std::size_t& at,const Context& context,
            std::string& source) {
        if (at>=bytes.size()) return false;
        const auto index=bytes[at++];
        if (!index) return get_string(bytes,at,256,source);
        std::uint64_t sequence=0;
        if (index>context.source_prefixes.size() || !get_integer(bytes,at,sequence) || !sequence) return false;
        source=context.source_prefixes[index-1]+std::to_string(sequence);
        return source.size()<=256;
    }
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
