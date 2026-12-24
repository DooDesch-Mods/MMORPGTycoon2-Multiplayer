#pragma once
#include "tick_wire.h"

namespace mt2mp::action_session::tick_commands {
// Host side of the periodic saves that Clients delegate. Every peer runs its own native autosave
// timer, so each period reaches the Host once from its own timer and once per Client. A Client that
// delegates its save keeps its autosave window on "saving.." until a periodic snapshot that is armed
// after the request is released. A request is therefore satisfied only by a written periodic save of
// a later tick than its own; any other request triggers a save.
class PeriodicRequests {
    std::array<std::optional<wire::PeriodicRequest>,5> pending_{},seen_{},last_triggered_{};
    // saved_tick_ is the snapshot tick of the last written periodic save.
    uint64_t deadline_=0,trigger_count_=0,covered_count_=0,saves_=0,saved_tick_=0;
public:
    bool receive(const Context& context,uint64_t sender,const wire::PeriodicRequest& value,uint64_t now,uint64_t timeout,std::string& error){
        if(context.role!=Role::Host||sender<2||sender>4||sender!=value.peer||!(context.peer_mask&(1u<<(sender-1)))||
           value.session!=context.session||value.snapshot_uuid!=context.snapshot_uuid||!value.tick||!value.invocation){
            error="Periodic request authenticated owner differs";return false;
        }
        auto& seen=seen_[sender];auto& pending=pending_[sender];
        if(seen&&*seen==value){error.clear();return true;}
        if(pending||(seen&&value.tick<=seen->tick)){
            error="Periodic request conflicts with retained Client owner";return false;
        }
        if(!timeout||now>UINT64_MAX-timeout){error="Periodic request deadline invalid";return false;}
        if(!deadline_)deadline_=now+timeout;
        seen=value;pending=value;error.clear();return true;
    }
    bool ready(uint64_t tick,uint64_t now,bool busy,bool& result,std::string& error)const{
        result=false;if(!deadline_){error.clear();return true;}
        if(now>=deadline_){error="Client periodic request timed out before original Host Save";return false;}
        if(busy){error.clear();return true;}
        for(const auto& value:pending_)if(value&&value->tick>tick){error.clear();return true;}
        result=true;error.clear();return true;
    }
    // True when the last written periodic save closed the window of every pending request. The snapshot
    // of a tick is armed before the native update of that tick can delegate, so an equal tick is too early.
    bool covered()const{
        bool any=false;
        for(const auto& value:pending_)if(value){any=true;if(value->tick>=saved_tick_)return false;}
        return any;
    }
    // Satisfies the pending requests with the periodic saves already completed.
    void cover(){
        pending_={};deadline_=0;++covered_count_;
    }
    // The pending requests triggered one Host save.
    void completed(){
        last_triggered_=pending_;pending_={};deadline_=0;++trigger_count_;
    }
    // Reports the end of a periodic Host save, from the Host's own timer or from a Client trigger, with
    // the tick of its snapshot. A failed write satisfies nobody, so the next request triggers a save again.
    void save_finished(bool written,uint64_t tick){if(written){++saves_;saved_tick_=tick;}}
    uint64_t trigger_count()const{return trigger_count_;}
    uint64_t covered_count()const{return covered_count_;}
    uint64_t saves()const{return saves_;}
    const auto& last_triggered()const{return last_triggered_;}
};
}
