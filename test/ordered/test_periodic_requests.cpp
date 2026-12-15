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
// The lab case: the Host timer saves, and the Client request of the same period waited as busy
// during that save. The completed Host save satisfies it; no second save.
void request_during_host_save(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100,true)==Step::Waiting,"request did not wait for the Host save in progress");
    requests.save_finished(true);
    need(service(requests,101)==Step::Covered,"completed Host save did not satisfy the waiting Client request");
    need(service(requests,102)==Step::Idle,"satisfied request stayed pending");
    need(requests.trigger_count()==0&&requests.covered_count()==1,"satisfied request triggered a save");
}
// A Client request that arrives after the Host timer save of the same period is satisfied too.
void request_after_host_save(){
    tc::PeriodicRequests requests;
    requests.save_finished(true);
    receive(requests,2,200);
    need(service(requests,200)==Step::Covered,"earlier Host save did not satisfy the Client request");
}
// Without a Host save since the previous request, the request triggers one, and that save
// satisfies only this request, not the next period's.
void request_without_host_save_triggers(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100)==Step::Triggered,"unsatisfied request did not trigger a save");
    requests.save_finished(true);
    receive(requests,2,5000);
    need(service(requests,5000)==Step::Triggered,"triggered save of the last period satisfied the next period");
    requests.save_finished(true);
    need(requests.trigger_count()==2&&requests.saves()==2,"Host save count differs");
}
// A failed triggered save satisfies nobody, so the next request triggers again.
void failed_save_satisfies_nobody(){
    tc::PeriodicRequests requests;
    receive(requests,2,100);
    need(service(requests,100)==Step::Triggered,"first request did not trigger");
    requests.save_finished(false);
    receive(requests,2,5000);
    need(service(requests,5000)==Step::Triggered,"request after a failed save did not trigger");
}
// Each Client is credited on its own; one Host save satisfies every Client's period.
void clients_are_credited_separately(){
    tc::PeriodicRequests requests;
    requests.save_finished(true);
    receive(requests,2,100);
    need(service(requests,100)==Step::Covered,"Client 2 not satisfied");
    receive(requests,3,110);
    need(service(requests,110)==Step::Covered,"Client 3 not satisfied by the same Host save");
    receive(requests,2,5000);
    need(service(requests,5000)==Step::Triggered,"Client 2 reused a save of its previous period");
    requests.save_finished(true);
    receive(requests,3,5010);
    need(service(requests,5010)==Step::Covered,"Client 3 not satisfied by the save Client 2 triggered");
}
// Request ticks ahead of the Host still wait for the Host to reach them.
void future_request_waits_for_tick(){
    tc::PeriodicRequests requests;
    requests.save_finished(true);
    receive(requests,2,300);
    need(service(requests,299)==Step::Idle,"future request was decided before its tick");
    need(service(requests,300)==Step::Covered,"request at its tick was not satisfied");
}
// N periods, Host timer and Client timer each firing once per period in either order: N saves.
void one_save_per_period(){
    tc::PeriodicRequests requests;uint64_t saves=0;
    for(uint64_t period=1;period<=6;++period){
        const uint64_t tick=period*5000;
        if(period%2){
            saves+=1;requests.save_finished(true);
            receive(requests,2,tick+40);
            const auto step=service(requests,tick+40);
            need(step==Step::Covered,"Client request after the Host timer saved again in period "+std::to_string(period));
        }else{
            receive(requests,2,tick);
            need(service(requests,tick)==Step::Triggered,"Client request first did not save in period "+std::to_string(period));
            saves+=1;requests.save_finished(true);
            // The triggered save runs the Host's original periodic save and resets its native timer,
            // so the Host timer does not fire again in this period.
        }
    }
    need(saves==6&&requests.saves()==6,"periods and saves differ: saves="+std::to_string(requests.saves()));
}
}
int main(){
    try{
        request_during_host_save();request_after_host_save();request_without_host_save_triggers();failed_save_satisfies_nobody();
        clients_are_credited_separately();future_request_waits_for_tick();one_save_per_period();
    }catch(const std::exception& failure){std::fprintf(stderr,"periodic requests test failed: %s\n",failure.what());return 1;}
    std::printf("periodic requests checks passed: %d\n",checks);return 0;
}
