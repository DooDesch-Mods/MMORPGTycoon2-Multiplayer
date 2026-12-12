#include "save_owner.h"
#include <cstdio>
#include <stdexcept>
#include <string>

namespace tc=mt2mp::action_session::tick_commands;
namespace {
int checks=0;
void need(bool good,const std::string& error){++checks;if(!good)throw std::runtime_error(error);}
constexpr uint32_t periodic=3,async=0;
tc::SaveIntent due(uint64_t tick){return {periodic,false,7,77,9,tick,tick+1,0x1000,0x4a5b80,"periodic"};}
// Snapshot released, outer write still running: the owner holds the save.
void submitted(tc::SaveOwner& owner,uint64_t tick,const std::string& nonce){
    bool duplicate=true;std::string error;
    need(owner.retain(due(tick),periodic,duplicate,error)&&!duplicate,"fresh periodic request was refused: "+error);
    const auto intent=owner.take_intent();
    need(intent&&intent->tick==tick,"retained intent lost its tick");
    need(owner.submitted(nonce,error),"submission was refused: "+error);
}
// A repeated periodic request between the snapshot release and the end of the outer write joins
// the save in progress: no second intent, no failure, and the owner stays pending.
void repeat_during_outer_write(){
    tc::SaveOwner owner;std::string error;
    submitted(owner,20480,"nonce-1");
    need(!owner.release(true,tc::SaveOutcome::Pending)&&owner.pending(),"owner released before the outer write finished");
    bool duplicate=false;
    need(owner.retain(due(20496),periodic,duplicate,error)&&duplicate,"repeated periodic request failed: "+error);
    need(!owner.take_intent(),"repeated periodic request queued a second submission");
    need(owner.pending()&&owner.queued()=="nonce-1","repeated periodic request replaced the save in progress");
    need(owner.release(true,tc::SaveOutcome::Completed)&&!owner.pending()&&!owner.active(),"finished save did not release: "+error);
}
// Once released, the next due save is a fresh submission.
void later_due_save_runs(){
    tc::SaveOwner owner;std::string error;
    submitted(owner,20480,"nonce-1");
    need(owner.release(true,tc::SaveOutcome::Completed),"first save did not release: "+error);
    submitted(owner,40960,"nonce-2");
    need(owner.queued()=="nonce-2","later due save did not submit");
}
// Release waits for the snapshot as well as for the outer write.
void release_needs_both(){
    tc::SaveOwner owner;std::string error;
    submitted(owner,20480,"nonce-1");
    need(!owner.release(false,tc::SaveOutcome::Completed)&&owner.pending(),"owner released before the snapshot release");
}
// A different request while a save is owned is a conflict, not a duplicate.
void other_request_conflicts(){
    tc::SaveOwner owner;std::string error;bool duplicate=true;
    submitted(owner,20480,"nonce-1");
    auto manual=due(20500);manual.kind=async;manual.filename="slot1";
    need(!owner.retain(manual,periodic,duplicate,error)&&!duplicate&&error.find("differs")!=std::string::npos,"conflicting request was accepted");
    auto other_session=due(20500);other_session.session=78;
    need(!owner.retain(other_session,periodic,duplicate,error),"periodic request of another session joined the save");
}
// A failed outer write ends the hold, so the next due save is not blocked forever.
void failed_outer_write(){
    tc::SaveOwner owner;
    submitted(owner,20480,"nonce-1");
    need(owner.release(true,tc::SaveOutcome::Failed)&&!owner.pending(),"failed outer write kept the owner");
    submitted(owner,40960,"nonce-2");
}
void submission_needs_owner(){
    tc::SaveOwner owner;std::string error;
    need(!owner.submitted("nonce-1",error),"submission without a retained owner was accepted");
    bool duplicate=false;
    need(owner.retain(due(1),periodic,duplicate,error),error);
    need(!owner.submitted("nonce-1",error),"submission before taking the intent was accepted");
}
}
int main(){
    try{
        repeat_during_outer_write();later_due_save_runs();release_needs_both();other_request_conflicts();failed_outer_write();submission_needs_owner();
    }catch(const std::exception& failure){std::fprintf(stderr,"save owner test failed: %s\n",failure.what());return 1;}
    std::printf("save owner checks passed: %d\n",checks);return 0;
}
