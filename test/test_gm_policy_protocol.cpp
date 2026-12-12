#include "typed_action/action_session.h"
#include "live_host_state/state.h"
#include "mt2mp/core/hash.h"
#include <deque>
#include <iostream>
#include <stdexcept>
using namespace mt2mp::action_session;
namespace gp=mt2mp::game::gm_policy;namespace live=mt2mp::game::live_host_state;namespace gm=mt2mp::game::gm_ticket;
namespace {
unsigned checks=0;const char* snapshot="10000000-0000-0000-0000-000000000001";const char* fixture_action_id="20000000-0000-0000-0000-000000000002";
void need(bool value,const std::string& error){++checks;if(!value)throw std::runtime_error(error);}
GmPolicyIntent intent(){return {0,gp::Field::Enabled,0,1};}
GmPolicyProof proof(){return {{},std::string(64,'a')};}
struct S:Session {Context c;S(uint64_t peer):c{77,peer,1,3,peer==1?Role::Host:Role::Client,snapshot}{}bool current(Context& out,std::string&)override{out=c;return true;}};
struct E:Engine {
    GmPolicyProof state=proof();Ledger cash;Evidence receipt;int executed=0,applied=0,mode=0;
    bool bind(const std::string&,Binding& out,std::string&)override{out={3,9};return true;}bool current(const Binding&,const std::string&,std::string&)override{return true;}bool ledger(const Binding&,Ledger& out,std::string&)override{out=cash;return true;}
    Outcome execute_remove(const Binding&,const Request&,std::string&)override{throw std::runtime_error("unexpected Remove");}bool observe_remove(const Binding&,const Request&,Evidence&,std::string&)override{throw std::runtime_error("unexpected Remove");}
    Outcome execute_action(const Binding&,const Request& request,std::string& error)override{need(request.action==Action::GmPolicy,"wrong Host action");if(mode==4){error="original current policy prerequisite differs";return Outcome::RejectedNoEffect;}++executed;receipt={};receipt.before=receipt.after=cash;receipt.gm_policy_before=state;state.state.policies[0][0]=1;state.gm_sha256=std::string(64,'b');receipt.gm_policy_after=state;return Outcome::Confirmed;}
    bool observe_action(const Binding&,const Request&,Evidence& out,std::string&)override{out=receipt;return true;}bool retire(const Binding&,const Request&,std::string&)override{receipt.retirement_confirmed=true;if(mode==3)receipt.gm_policy_after->gm_sha256=std::string(64,'c');return true;}
};
struct Packet{uint64_t from,to;std::vector<uint8_t> bytes;};
struct W:Transport {uint64_t peer;std::deque<Packet>& packets;W(uint64_t p,std::deque<Packet>& q):peer(p),packets(q){}bool claim(Handler,std::string&)override{return true;}bool send(uint64_t to,const std::vector<uint8_t>& bytes,std::string&)override{packets.push_back({peer,to,bytes});return true;}};
void codec(){Message value;value.session=77;value.request.action=Action::GmPolicy;value.request.peer=2;value.request.sequence=1;value.request.action_uuid=fixture_action_id;value.request.snapshot_uuid=snapshot;value.request.canonical_record_key="management:gm-policy";value.request.gm_policy=intent();
    std::vector<uint8_t> bytes;std::string error;Message decoded;need(encode(value,bytes,error)&&decode(bytes.data(),bytes.size(),decoded,error)&&value==decoded,error);auto wire=nlohmann::json::parse(bytes);need(wire.at("schema")==35,"policy action requires coherent35");
    auto reject=[&](nlohmann::json bad){const auto text=bad.dump();need(!decode(reinterpret_cast<const uint8_t*>(text.data()),text.size(),decoded,error),"malformed policy wire accepted");};
    auto bad=wire;bad["request"]["gm_policy"]["policy"]=2;reject(bad);bad=wire;bad["request"]["gm_policy"]["field"]=7;reject(bad);bad=wire;bad["request"]["gm_policy"]["value"]=true;reject(bad);bad=wire;bad["request"]["gm_policy"]["extra"]=0;reject(bad);bad=wire;bad["request"]["canonical_record_key"]="management:business";reject(bad);bad=wire;bad["schema"]=34;reject(bad);
    value.kind=Kind::HostResult;value.outcome=Outcome::Confirmed;value.revision=value.request.host_revision=1;value.required_mask=3;value.evidence.gm_policy_before=proof();value.evidence.gm_policy_after=proof();value.evidence.gm_policy_after->state.policies[0][0]=1;value.evidence.retirement_confirmed=true;
    need(encode(value,bytes,error)&&decode(bytes.data(),bytes.size(),decoded,error)&&decoded==value,error);bad=nlohmann::json::parse(bytes);bad["evidence"]["gm_policy_after"]["policies"][1][0]=1;reject(bad);
}
gm::Publication publication(){gm::Publication out;out.queue.kind=mt2mp::game::release_graph::Kind::GameMasterTickets;out.queue.records.push_back({SIZE_MAX,0,{1,0,"vsObjectArray<mmoTicket>"},{}});return out;}
void frame(){live::Frame value;value.session=77;value.epoch=3;value.source_generation=9;value.revision=1;value.snapshot=snapshot;value.values.calendar={1,1,1,0,0,7};value.management.emplace();value.management->gm=publication();value.management->policies.emplace();
    std::vector<uint8_t> bytes;std::string error;live::Frame decoded;need(live::encode(value,bytes,error)&&live::decode(bytes.data(),bytes.size(),decoded,error)&&decoded==value,error);const auto wire=nlohmann::json::parse(bytes);need(wire.at("schema")==22,"complete policy must selectFrame22");
    auto reject=[&](nlohmann::json bad){const auto text=bad.dump();need(!live::decode(reinterpret_cast<const uint8_t*>(text.data()),text.size(),decoded,error),"malformed policy full Frame accepted");};
    auto bad=wire;bad["schema"]=21;reject(bad);bad=wire;bad["management"].erase("policies");reject(bad);bad=wire;bad["management"].erase("gm");reject(bad);bad=wire;bad["management"]["policies"][0][1]=3601;reject(bad);
    Message result;result.kind=Kind::HostResult;result.outcome=Outcome::Confirmed;result.session=77;result.revision=1;result.request.snapshot_uuid=snapshot;result.request.action_uuid=fixture_action_id;result.evidence.before=live::ledger(value.values);result.evidence.gm_policy_before=proof();
    const auto text=gm::encode(*value.management->gm).dump();result.evidence.gm_policy_before->gm_sha256=mt2mp::sha256(std::vector<unsigned char>(text.begin(),text.end()));value.for_action=fixture_action_id;Context client{77,2,1,3,Role::Client,snapshot};
    need(live::admit_before_result(1,client,3,9,nullptr,value,result,0,0,error)==live::Admission::New,error);value.management->policies->policies[1][0]=1;
    need(live::admit_before_result(1,client,3,9,nullptr,value,result,0,0,error)==live::Admission::Rejected,"action-before wrong other policy accepted");value.management->policies->policies[1][0]=0;value.management->gm->queue.records.push_back({0,0,{1,0,"ticket"},{}});
    need(live::admit_before_result(1,client,3,9,nullptr,value,result,0,0,error)==live::Admission::Rejected,"action-before incomplete Ticket graph accepted");
}
}
int main()try{codec();frame();std::cout<<checks<<" GM policy Controller/cascade proof/Frame22 assertions passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
