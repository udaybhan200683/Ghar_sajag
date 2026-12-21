#include "firmware/hub/storage/rule_intent_stream.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"
#include <iostream>
#include <map>
using namespace gs::hub::storage;
using gs::security::Bytes;
struct Files : RuntimeStateFiles {
 std::map<std::string,Bytes> data;
 bool tear=false;
 bool state_size(const char* n,bool& f,std::uint32_t& s) override {f=data.count(n);s=f?data.at(n).size():0;return true;}
 bool state_read(const char* n,std::uint32_t o,std::uint8_t* out,std::size_t s) override {if(!data.count(n)||o+s>data.at(n).size())return false;std::copy_n(data.at(n).data()+o,s,out);return true;}
 bool state_append_sync(const char* n,const Bytes& b) override {auto& v=data[n];v.insert(v.end(),b.begin(),b.begin()+(tear?b.size()/2:b.size()));return !tear;}
 bool state_replace(const char* n,const Bytes& b) override {data[n]=b;return true;}
 bool state_truncate(const char* n,std::uint32_t s) override {if(!data.count(n)||data[n].size()<s)return false;data[n].resize(s);return true;}
 bool state_capacity(std::uint64_t& t,std::uint64_t& u) override {t=4*1024*1024;u=0;for(auto& e:data)u+=e.second.size();return true;}
 bool state_remove(const char* n) override {data.erase(n);return true;}
 bool state_sync(const char*) override {return true;}
};
int main(){gs::host::security::OpenSslCommissioningCrypto crypto;gs::security::Key32 key{};key.fill(1);Files f;RuleIntentStream stream(f,crypto,key);RuleIntentStream::Reference zero,one,two;using Kind=RuleIntentStream::Kind;
 if(!stream.stage(zero,Kind::Context,{1,2,3},4096,one)||one.bytes!=44||!stream.scan(one))return 1;
 if(!stream.stage(one,Kind::Full,{4,5},4096,two)||two.bytes!=87||!stream.scan(two)||!stream.scan(one))return 2;
 auto snapshot=f.data;f.data["intent.a"].back()^=1;
 if(stream.scan(two)||!stream.scan(one))return 3;
 f.data=snapshot;
 if(!stream.discard_unselected_tail(one)||f.data["intent.a"].size()!=one.bytes)return 4;
 f.tear=true;if(stream.stage(one,Kind::Full,{4,5},4096,two))return 5;f.tear=false;
 if(!stream.scan(one)||!stream.discard_unselected_tail(one)||f.data["intent.a"].size()!=one.bytes)return 6;
 auto wrong=one;wrong.digest[0]^=1;if(stream.scan(wrong)||stream.discard_unselected_tail(wrong))return 7;
 std::cout<<"PASS staged prefix, selected authentication, corrupt tail, torn append, exact selected bytes\n";
}
