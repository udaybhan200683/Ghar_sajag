#include "firmware/hub/storage/rule_intent_record_codec.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"
#include <iostream>
int main() {
    using namespace gs::hub;
    using Codec = storage::RuleIntentRecordCodec;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    gs::security::Key32 key{}; key.fill(1);
    const CloudAuthorityBinding binding{std::string(64,'h'), std::string(64,'u'), 1};
    Codec::Context context, wrong;
    if (!Codec::make_context(binding,crypto,key,context) || !Codec::make_context({"wrong",binding.hub_device_id,1},crypto,key,wrong)) return 1;
    const std::string source = gs::EventKey{std::string(24,'n'),UINT64_MAX,UINT64_MAX,std::string(64,'p')}.str();
    const std::string prefixes[] = {"unexpected-door:","door-left-open:","door-left-open:","daytime-inactivity:","morning-complete:","night-bathroom:","night-common:","post-door-inactivity:","missing-morning:"};
    const std::string reasons[] = {"quiet_hours","door_open_timeout","door_closed","no_activity_threshold","configured_ordered_sequence_complete","night_visit_threshold_exceeded","night_visit_threshold_exceeded","no_indoor_activity_after_door_close","no_qualifying_evidence"};
    for (unsigned i=0;i<9;++i) {
        HubRuleDecisionIntent intent;
        intent.decision={static_cast<gs::RuleSignalKind>(i),gs::RuleTone::Concern,prefixes[i]+source,reasons[i],123,true,i==2};
        intent.source_event_key=(i==3 || i==7 || i==8)?"":source;
        if(i==2) intent.decision.stable_key=prefixes[i]+gs::EventKey{std::string(24,'n'),UINT64_MAX,UINT64_MAX-1,std::string(64,'p')}.str();
        if(i==7) intent.decision.stable_key=prefixes[i]+"9223372036854775807";
        if(i==8) intent.decision.stable_key=prefixes[i]+std::string(240,'a');
        intent.decided_at=1700000000;intent.origin_home_id=binding.home_id;intent.origin_hub_device_id=binding.hub_device_id;intent.origin_ownership_epoch=binding.ownership_epoch;
        gs::security::Bytes full,compact,reencoded;
        Codec::Encoding encoding;
        HubRuleDecisionIntent decoded;
        if(!HubCheckpointCodec::encode_intent(intent,full) || !Codec::encode(intent,&context,encoding,compact) || !Codec::decode(encoding,compact,&context,decoded) || !HubCheckpointCodec::encode_intent(decoded,reencoded) || full!=reencoded || Codec::decode(encoding,compact,&wrong,decoded)) {std::cerr<<"FAIL "<<i<<'\n'; return 1;}
        std::cout<<"kind="<<i<<" full="<<full.size()<<" compact="<<compact.size()<<" encoding="<<unsigned(encoding)<<'\n';
    }
}
