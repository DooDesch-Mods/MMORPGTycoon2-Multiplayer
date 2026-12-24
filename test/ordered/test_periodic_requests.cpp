#include "periodic_requests.h"
#include <cstdio>
#include <stdexcept>
#include <string>

namespace as=mt2mp::action_session;
namespace tc=mt2mp::action_session::tick_commands;
namespace {
int checks=0;
void need(bool good,const std::string& error){++checks;if(!good)throw std::runtime_error(error);}
constexpr uint64_t timeout=600000;
as::Context host(){as::Context c;c.session=77;c.local_peer=1;c.host_peer=1;c.peer_mask=0b111;c.role=as::Role::Host;c.snapshot_uuid="snap";return c;}
tc::wire::PeriodicRequest request(uint64_t peer,uint64_t tick){return {77,tick,tick+1,peer,"snap"};}
void receive(tc::PeriodicRequests& requests,uint64_t peer,uint64_t tick){
    std::string error;
    need(requests.receive(host(),peer,request(peer,tick),1000,timeout,error),"periodic request refused: "+error);
}
// What the Host runtime does on a step: wait while busy, then satisfy or trigger.
enum class Step {Idle,Waiting,Covered,Triggered};
Step service(tc::PeriodicRequests& requests,uint64_t tick,bool busy=false){
    bool ready=false;std::string error;
    need(requests.ready(tick,2000,busy,ready,error),"periodic readiness failed: "+error);
    if(!ready)return busy?Step::Waiting:Step::Idle;
    if(requests.covered()){requests.cover();return Step::Covered;}
    requests.completed();return Step::Triggered;
}
// The Client delegates while the Host save is on its way: its window closes with that save's snapshot,
// so the completed save satisfies the request without a second save.
void request_during_host_save(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100,true)==Step::Waiting,"request did not wait for the Host save in progress");
    requests.save_finished(true,104);
    need(service(requests,104)==Step::Covered,"completed Host save did not satisfy the waiting Client request");
    need(service(requests,105)==Step::Idle,"satisfied request stayed pending");
    need(requests.trigger_count()==0&&requests.covered_count()==1,"satisfied request triggered a save");
}
// The Client delegates at or after the tick of the Host's snapshot: no snapshot is left that could close
// its window, so the request triggers a save.
void request_after_host_save(){
    for(const uint64_t tick:{104,105,140}){
        tc::PeriodicRequests requests;
        requests.save_finished(true,104);
        receive(requests,2,tick);
        need(service(requests,tick)==Step::Triggered,"Client window stays open for a request at tick "+std::to_string(tick));
    }
}
void request_without_host_save_triggers(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100)==Step::Triggered,"unsatisfied request did not trigger a save");
    requests.save_finished(true,104);
    receive(requests,2,5000);
    need(service(requests,5000)==Step::Triggered,"triggered save of the last period satisfied the next period");
    requests.save_finished(true,5004);
    need(requests.trigger_count()==2&&requests.saves()==2,"Host save count differs");
}
// A failed save satisfies nobody, so the request triggers again.
void failed_save_satisfies_nobody(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100,true)==Step::Waiting,"request did not wait for the Host save in progress");
    requests.save_finished(false,104);
    need(service(requests,104)==Step::Triggered,"failed Host save satisfied the request");
    need(requests.saves()==0,"failed save was counted");
}
// One Host save satisfies every Client that delegated before its snapshot; one later Client needs a save.
void every_pending_client_must_be_satisfied(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);receive(requests,3,103);
    requests.save_finished(true,104);
    need(service(requests,104)==Step::Covered,"both earlier Clients were not satisfied by one save");
    receive(requests,2,5000);receive(requests,3,5006);
    requests.save_finished(true,5004);
    need(service(requests,5006)==Step::Triggered,"save satisfied a Client that delegated after it");
}
// Request ticks ahead of the Host still wait for the Host to reach them.
void future_request_waits_for_tick(){
    tc::PeriodicRequests requests;
    receive(requests,2,300);
    need(service(requests,299)==Step::Idle,"future request was decided before its tick");
    need(service(requests,300)==Step::Triggered,"request at its tick was not served");
}
}
int main(){
    try{
        request_during_host_save();request_after_host_save();request_without_host_save_triggers();failed_save_satisfies_nobody();
        every_pending_client_must_be_satisfied();future_request_waits_for_tick();
    }catch(const std::exception& failure){std::fprintf(stderr,"periodic requests test failed: %s\n",failure.what());return 1;}
    std::printf("periodic requests checks passed: %d\n",checks);return 0;
}
