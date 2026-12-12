#include "typed_action/action_session.h"
#include <deque>
#include <iostream>
#include <stdexcept>
using namespace mt2mp::action_session;
namespace i=mt2mp::game::interventions;
namespace {
unsigned checks=0;const std::string snapshot="10000000-0000-0000-0000-000000000001",token="20000000-0000-0000-0000-000000000002",sha(64,'a');
void need(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}
i::Target target(i::Family family){return {family,family==i::Family::Boss?sha+":world:boss:4":family==i::Family::Toon?"subscriber:17":"action:"+token};}
i::Proof proof(i::Family family){i::Proof out;out.target=target(family);out.actor={sha,5,6,2};if(family==i::Family::Toon)out.subscriber=out.actor;out.actors_sha=out.zones_sha=out.economy_sha=out.gm_sha=out.marketing_sha=out.tutorial_sha=sha;return out;}
struct S:Session{Context c;S(uint64_t peer):c{77,peer,1,3,peer==1?Role::Host:Role::Client,snapshot}{}bool current(Context& out,std::string&)override{out=c;return true;}};
struct E:Engine{
    i::Proof state;Ledger cash;Evidence receipt;int executed=0,applied=0,mode=0;
    explicit E(i::Family family):state(proof(family)){}
    bool bind(const std::string&,Binding& out,std::string&)override{out={3,9};return true;}bool current(const Binding&,const std::string&,std::string&)override{return true;}bool ledger(const Binding&,Ledger& out,std::string&)override{out=cash;return true;}
    Outcome execute_remove(const Binding&,const Request&,std::string&)override{throw std::runtime_error("unexpected Remove");}bool observe_remove(const Binding&,const Request&,Evidence&,std::string&)override{throw std::runtime_error("unexpected Remove");}
    Outcome execute_action(const Binding&,const Request& request,std::string& error)override{
        need(request.action==Action::Intervention&&request.intervention.target==state.target&&request.intervention.before_sha==state.actor.sha,"Host intervention captured wrong complete original target/before");
        if(mode==4){error="original native Command prerequisite differs";return Outcome::RejectedNoEffect;}
        ++executed;receipt={};receipt.before=receipt.after=cash;receipt.intervention_before=state;
        if(i::control_command(request.intervention.command)){
            const auto& input=*request.intervention.control;auto& value=*state.control;
            if(request.intervention.command==i::Command::ControlAcquire){value.controlled=true;value.peer=request.peer;value.lease=input.lease;}
            else if(request.intervention.command==i::Command::ControlRelease)value={};
            else if(request.intervention.command==i::Command::ControlInput){value.sequence=input.sequence;value.jump=input.jump;value.selected=input.selected;}
        }else if(mode!=5){state.actor.sha=std::string(64,'b');state.actors_sha=state.actor.sha;if(state.subscriber)state.subscriber->sha=state.actor.sha;}
        receipt.intervention_after=state;return Outcome::Confirmed;
    }
    bool observe_action(const Binding&,const Request&,Evidence& out,std::string&)override{out=receipt;return true;}
    bool retire(const Binding&,const Request&,std::string&)override{receipt.retirement_confirmed=true;if(mode==3)receipt.intervention_after->marketing_sha=std::string(64,'d');return true;}
};
struct Packet{uint64_t from,to;std::vector<uint8_t> bytes;};
struct W:Transport{uint64_t peer;std::deque<Packet>& queue;W(uint64_t p,std::deque<Packet>& q):peer(p),queue(q){}bool claim(Handler,std::string&)override{return true;}bool send(uint64_t to,const std::vector<uint8_t>& bytes,std::string&)override{queue.push_back({peer,to,bytes});return true;}};
void codec(){for(auto family:{i::Family::Boss,i::Family::Monster,i::Family::Npc,i::Family::Toon}){
    Message message;message.session=77;message.request.action=Action::Intervention;message.request.peer=2;message.request.sequence=1;message.request.action_uuid=token;message.request.snapshot_uuid=snapshot;message.request.canonical_record_key=target(family).key;message.request.intervention={target(family),i::Command::Kill,sha};
    std::vector<uint8_t> bytes;std::string error;Message decoded;need(encode(message,bytes,error)&&decode(bytes.data(),bytes.size(),decoded,error)&&decoded==message,error);auto wire=nlohmann::json::parse(bytes);need(wire.at("schema")==35,"intervention requires current coherent Action35");
    const auto rejected=[&](nlohmann::json value){const auto text=value.dump();need(!decode(reinterpret_cast<const uint8_t*>(text.data()),text.size(),decoded,error),"malformed intervention owner packet admitted");};
    auto bad=wire;bad["schema"]=34;rejected(bad);bad=wire;bad["request"]["intervention"]["command"]=0;rejected(bad);bad=wire;bad["request"]["canonical_record_key"]="subscriber:18";rejected(bad);bad=wire;bad["request"]["intervention"]["target"]["local_uid"]=1;rejected(bad);
    message.kind=Kind::HostResult;message.outcome=Outcome::Confirmed;message.revision=message.request.host_revision=1;message.required_mask=3;message.evidence.intervention_before=proof(family);message.evidence.intervention_after=proof(family);message.evidence.retirement_confirmed=true;
    need(encode(message,bytes,error)&&decode(bytes.data(),bytes.size(),decoded,error)&&decoded==message,error);wire=nlohmann::json::parse(bytes);
    for(const char* field:{"actor","subscriber","actors_sha","zones_sha","economy_sha","gm_sha","marketing_sha","tutorial_sha"}){bad=wire;bad["evidence"]["intervention_after"].erase(field);rejected(bad);}
    bad=wire;bad["evidence"]["intervention_after"]["target"]["key"]="subscriber:18";rejected(bad);
}}
}
int main()try{codec();std::cout<<checks<<" intervention codec assertions passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
