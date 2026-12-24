#include "tick_execution.h"
#include "tick_wire.h"
#include <iostream>
using namespace mt2mp::action_session;
namespace tc=mt2mp::action_session::tick_commands;
int checks=0;
void need(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}
bool has(const std::string& text,const std::string& part){return text.find(part)!=std::string::npos;}
const std::string world="11111111-1111-4111-8111-111111111111";
tc::Input command(uint64_t peer,uint64_t sequence){
    Request r;r.peer=peer;r.sequence=sequence;r.action=Action::SetLogo;r.action_uuid="action-"+std::to_string(peer)+"-"+std::to_string(sequence);r.snapshot_uuid=world;
    return {77,world,r};
}
// One Host and one Client; each peer's outcome for every command is set by the test.
struct Peers {
    tc::Queue host,client;
    std::string error;
    Outcome host_outcome=Outcome::Confirmed,client_outcome=Outcome::Confirmed;
    int host_steps=0,client_steps=0;
    explicit Peers(bool resync=true):host{config(1,resync),valid},client{config(2,resync),valid}{}
    static bool valid(const tc::Input&,std::string&){return true;}
    static tc::Config config(uint64_t peer,bool resync){
        tc::Config c;c.context={77,peer,1,3,peer==1?Role::Host:Role::Client,world};c.resync_divergence=resync;
        if(!resync)c.resync_refusal="resync limit reached";
        return c;
    }
    static bool consume(tc::Queue& queue,Outcome wanted,int& steps,uint64_t tick,tc::Receipt& receipt,std::string& cause){
        return queue.consume(tick,[](std::string&){return true;},[&](const tc::Assigned& item,std::string& detail){
            if(wanted==Outcome::Confirmed)return wanted;
            return queue.bind_fault(item,wanted,"prior state differs",detail)?Outcome::Confirmed:wanted;
        },[&](uint64_t,std::string&){++steps;return Outcome::Confirmed;},receipt,cause);
    }
    void batch(uint64_t sequence){
        tc::Assigned assigned;tc::Batch sealed;
        need(host.offer(2,command(2,sequence),assigned,error)==tc::Admission::Accepted,error);
        need(host.seal(sealed,error)&&client.admit(1,sealed,error)==tc::Admission::Accepted,error);
    }
};
void refused_by_all(){
    Peers p;p.host_outcome=p.client_outcome=Outcome::RejectedNoEffect;p.batch(1);
    tc::Receipt mine,theirs;
    need(Peers::consume(p.host,p.host_outcome,p.host_steps,1,mine,p.error),p.error);
    need(Peers::consume(p.client,p.client_outcome,p.client_steps,1,theirs,p.error),p.error);
    need(mine==theirs&&mine.faults.size()==1&&mine.completed_commands==1&&p.host_steps==1&&p.client_steps==1,"a refused command stopped the tick");
    need(p.host.acknowledge(2,theirs,p.error)&&!p.host.state().locked&&!p.host.state().divergence,"equal refusals ended or repaired the session: "+p.error);
    need(p.host.completed_actions().size()==1&&p.host.completed_actions().front().outcome==Outcome::RejectedNoEffect,"a refused command is reported as confirmed");
    need(p.host.state().refused_commands==1&&p.host.state().fault&&p.host.state().fault->cause=="prior state differs","refusal lost its cause");
    p.host_outcome=p.client_outcome=Outcome::Confirmed;p.batch(2);
    need(Peers::consume(p.host,p.host_outcome,p.host_steps,2,mine,p.error)&&Peers::consume(p.client,p.client_outcome,p.client_steps,2,theirs,p.error)&&
        p.host.acknowledge(2,theirs,p.error)&&mine.faults.empty(),"the session does not continue after a refusal: "+p.error);
}
void refused_by_one(bool client_first){
    Peers p;p.client_outcome=Outcome::RejectedNoEffect;p.batch(1);tc::Receipt mine,theirs;
    need(Peers::consume(p.client,p.client_outcome,p.client_steps,1,theirs,p.error),p.error);
    if(client_first)need(p.host.acknowledge(2,theirs,p.error),p.error);
    need(Peers::consume(p.host,p.host_outcome,p.host_steps,1,mine,p.error),p.error);
    if(!client_first)need(p.host.acknowledge(2,theirs,p.error),p.error);
    const auto state=p.host.state();
    need(!state.locked&&state.divergence&&state.divergence->tick==1&&state.divergence->peer==2&&
        has(state.divergence->mismatch,"local=confirmed remote=refused"),"a one-sided refusal does not ask for a resync");
}
void unknown_effect(){
    Peers p;p.host_outcome=p.client_outcome=Outcome::Unknown;p.batch(1);tc::Receipt mine,theirs;
    need(Peers::consume(p.client,p.client_outcome,p.client_steps,1,theirs,p.error)&&p.client.state().divergence&&p.client.state().unknown_commands==1,"an unknown effect was not retained");
    need(Peers::consume(p.host,p.host_outcome,p.host_steps,1,mine,p.error)&&p.host.state().divergence,"an unknown Host effect needs a resync: "+p.error);
    need(p.host.acknowledge(2,theirs,p.error)&&!p.host.state().locked,p.error);
}
void without_resync(){
    {Peers p(false);p.client_outcome=Outcome::RejectedNoEffect;p.batch(1);tc::Receipt mine,theirs;
     need(Peers::consume(p.client,p.client_outcome,p.client_steps,1,theirs,p.error)&&Peers::consume(p.host,p.host_outcome,p.host_steps,1,mine,p.error),p.error);
     need(!p.host.acknowledge(2,theirs,p.error)&&p.host.state().locked&&has(p.error,"remote=refused")&&has(p.error,"resync limit reached"),"an unrepairable refusal continued: "+p.error);}
    {Peers p(false);p.batch(1);tc::Receipt mine;
     need(!Peers::consume(p.host,Outcome::Unknown,p.host_steps,1,mine,p.error)&&p.host.state().locked&&p.host_steps==0&&has(p.error,"prior state differs"),"an unrepairable unknown effect continued");}
}
void untrusted_fault(){
    Peers p;p.batch(1);tc::Receipt mine,theirs;
    need(Peers::consume(p.client,p.client_outcome,p.client_steps,1,theirs,p.error)&&Peers::consume(p.host,p.host_outcome,p.host_steps,1,mine,p.error),p.error);
    theirs.faults.push_back({9,Outcome::RejectedNoEffect});
    need(!p.host.acknowledge(2,theirs,p.error)&&p.host.state().locked,"a fault for an unknown order was accepted");
}
void wire(){
    tc::Receipt receipt;receipt.session=77;receipt.tick=1;receipt.last_order=3;receipt.snapshot_uuid=world;receipt.completed_commands=3;
    receipt.outcome=Outcome::Confirmed;receipt.tick_attempted=receipt.tick_completed=true;
    receipt.faults={{1,Outcome::RejectedNoEffect},{3,Outcome::Unknown}};receipt.command_evidence={{2,std::string(64,'a')}};
    std::string error;std::vector<uint8_t> bytes;tc::wire::Packet out;
    for(const bool hashed:{false,true}){
        if(hashed)receipt.digest.set(tc::state_digest::Cash,5);
        need(tc::wire::encode({3,receipt},bytes,error),error);
        need(tc::wire::decode(bytes.data(),bytes.size(),out,error)&&std::get<tc::Receipt>(out.value)==receipt,"faults did not survive the wire: "+error);
        need(!tc::wire::decode(bytes.data(),bytes.size()-1,out,error),"truncated faults accepted");
    }
    auto wrong=receipt;wrong.faults[1].order=1;need(!tc::wire::encode({3,wrong},bytes,error),"repeated fault order encoded");
    wrong=receipt;wrong.faults[0].outcome=Outcome::Confirmed;need(!tc::wire::encode({3,wrong},bytes,error),"confirmed fault encoded");
}
struct World:Session {
    Context context{77,1,1,3,Role::Host,world};
    bool current(Context& out,std::string&)override{out=context;return true;}
};
struct Native:Engine {
    Outcome next=Outcome::RejectedNoEffect;bool same_world=true,leave_world=false;int calls=0;
    bool bind(const std::string&,Binding& out,std::string&)override{out={2,4};return true;}
    bool current(const Binding&,const std::string&,std::string& cause)override{if(!same_world)cause="bound world changed";return same_world;}
    bool ledger(const Binding&,Ledger&,std::string&)override{return true;}
    Outcome execute_remove(const Binding&,const Request&,std::string&)override{return Outcome::Unknown;}
    Outcome execute_action(const Binding&,const Request&,std::string& cause)override{++calls;same_world=!leave_world;cause="target is gone";return next;}
    bool observe_remove(const Binding&,const Request&,Evidence&,std::string&)override{return false;}
    bool retire(const Binding&,const Request&,std::string&)override{return false;}
};
void executor(){
    World session;Native engine;std::string error;tc::ExecutionReceipt receipt;
    const auto make=[&]{return std::make_unique<tc::Executor>(session,engine,session.context,Binding{2,4},tc::ClockPort{},
        [](const Context&,const Binding&,const tc::Assigned&,std::string&){return true;});};
    auto run=make();
    need(run->execute({1,command(1,1)},receipt,error)==Outcome::RejectedNoEffect&&receipt.contained&&receipt.cause=="target is gone","a refused command was not contained");
    engine.next=Outcome::Unknown;
    need(run->execute({2,command(1,2)},receipt,error)==Outcome::Unknown&&receipt.contained&&engine.calls==2,"the next command did not run after a refusal");
    engine.leave_world=true;
    need(run->execute({3,command(1,3)},receipt,error)==Outcome::Unknown&&!receipt.contained&&has(error,"bound world changed"),"a command that lost its world was contained");
    engine.same_world=true;engine.leave_world=false;
    need(run->execute({4,command(1,4)},receipt,error)==Outcome::RejectedNoEffect&&!receipt.contained&&engine.calls==3,"the executor continued after losing its world");
    run=make();
    need(run->execute({2,command(1,2)},receipt,error)==Outcome::RejectedNoEffect&&!receipt.contained&&engine.calls==3,"an out-of-order command was contained");
}
int main(){try{
    executor();
    refused_by_all();refused_by_one(false);refused_by_one(true);unknown_effect();without_resync();untrusted_fault();wire();
    std::cout<<checks<<" command fault checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<'\n';return 1;}}
