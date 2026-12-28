#pragma once
#include "hub_runtime.hpp"
namespace gs::hub {
class HubCheckpointCodec {
public:
    static constexpr std::size_t maximum_intent_plaintext_bytes = 790;
    static constexpr std::size_t maximum_intent_authority_bytes = 64;
    // Exact v2-v6 intent field layout, without the outer authenticated
    // checkpoint object. The selected intent stream reuses these bytes.
    static bool encode_intent(const HubRuleDecisionIntent&, security::Bytes&);
    static bool decode_intent(const security::Bytes&, HubRuleDecisionIntent&);
    static bool encode(HubRuntime&, security::Bytes&);
    // Apply the real reducer to a bounded copy, never the live state. Refuse
    // before persistence if the next complete state cannot use the same codec.
    static bool encode_after_event(HubRuntime&, const DomainEvent&,
                                  std::optional<std::uint16_t>,
                                  const CloudAuthorityBinding*, security::Bytes&,
                                  std::uint64_t* intent_workspace = nullptr,
                                  bool* intent_capacity_exhausted = nullptr,
                                  std::uint64_t* protected_intent_consumed = nullptr,
                                  std::vector<HubRuleDecisionIntent>* planned_intents = nullptr,
                                  storage::IntentAdmissionFailure* intent_admission_failure = nullptr,
                                  const storage::IdentityOwnerEvidence* event_owner = nullptr);
    static bool restore(HubRuntime&, const security::Bytes&);
};
}
