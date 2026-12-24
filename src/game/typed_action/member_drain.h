#pragma once
#include "tick_wire.h"

namespace mt2mp::action_session::tick_commands {
// Lets a running session go on without a departed player.
//
// The Host stops handing out ticks when it sees the departure. Everybody still computes the ticks that were
// already handed out, so all remaining players stop at the same tick, and the Host compares their world
// digests of it as for every other tick. Then the member list shrinks, first on the Host and then on the
// Clients, and the Host goes on once all of them confirmed:
//
//   Host   Drain{tick, remaining}  ->  Clients finish that tick
//   Client Ready                   ->  Host shrinks its list
//   Host   Commit                  ->  Clients shrink their lists
//   Client Retired                 ->  Host hands out the next tick
//
// Until Commit nothing has changed, so every obstacle ends in release(): the departure becomes visible and the
// session loads the shared world again. The Host's own departure ends the session and never comes here.
class MemberDrain {
public:
    static constexpr uint64_t drain_limit_ms=5000;
    enum class Phase {Idle,Draining,Committed,Applying};
    enum class Applied {Yes,Busy,Refused,Failed};
    struct View {
        uint8_t members=0,own=1;
        // Members that stay, 0 while no departure is held back.
        uint8_t held=0;
        uint64_t completed_tick=0,assigned_tick=0,now=0,confirm_timeout_ms=10000;
        // The session is leaving or reloading, so the departure belongs to that path.
        bool blocked=false;
        // A save of the held tick is running; it ends without further ticks.
        bool busy=false;
    };
    struct Port {
        std::function<bool(uint64_t target,wire::MemberPhase,uint64_t tick,uint8_t remaining,std::string&)> send;
        // Every handed out tick is complete here and, on the Host, confirmed by all remaining players.
        std::function<bool(uint8_t remaining)> drained;
        // Yes: the smaller list is in force. Busy and Refused: nothing changed. Failed: the session is over.
        std::function<Applied(uint8_t remaining,uint64_t tick,std::string&)> apply;
        std::function<void()> release;
        std::function<void(const char* level,const std::string&)> log;
    };
    explicit MemberDrain(Port port):port_(std::move(port)){}
    Phase phase()const{return phase_;}
    // The Host hands out no tick while its remaining players finish and confirm.
    bool holds_ticks()const{return host_&&phase_!=Phase::Idle;}
    // False ends the session with the returned cause.
    bool service(const View& view,std::string& error){
        host_=view.own==1;error.clear();
        return host_?service_host(view,error):service_client(view,error);
    }
    bool receive(uint64_t sender,const wire::MemberControl& value,const View& view,std::string& error){
        host_=view.own==1;error.clear();
        using wire::MemberPhase;
        if(host_){
            if(sender<2||sender>4||!(view.members&bit(sender)))return fail("Member confirmation has an unknown sender",error);
            // An answer to an announcement that a second departure or a release has replaced.
            if(phase_==Phase::Idle||value.tick!=tick_||value.remaining!=remaining_)return true;
            if(value.phase==MemberPhase::Ready){if(phase_==Phase::Draining)ready_|=bit(sender);return true;}
            if(value.phase==MemberPhase::Retired){if(phase_==Phase::Committed)retired_|=bit(sender);return true;}
            // Answered in the next service: a packet handler does not send.
            if(value.phase==MemberPhase::Cancel&&phase_==Phase::Draining){refused_=sender;return true;}
            return fail("Member confirmation has an unexpected phase",error);
        }
        if(sender!=1)return fail("Member announcement does not come from the Host",error);
        if(value.phase==MemberPhase::Drain){
            if(phase_==Phase::Applying||!smaller(value.remaining,view)||value.tick<view.completed_tick)
                return fail("Member announcement differs from the running session",error);
            phase_=Phase::Draining;tick_=value.tick;remaining_=value.remaining;started_=view.now;answered_=false;return true;
        }
        if(value.phase==MemberPhase::Cancel){
            if(phase_==Phase::Draining)return give_up("the host reloads the shared world",false,error);
            return true;
        }
        if(value.phase!=MemberPhase::Commit||phase_!=Phase::Draining||!answered_||value.tick!=tick_||value.remaining!=remaining_)
            return fail("Member commit lacks this player's confirmation",error);
        phase_=Phase::Applying;started_=view.now;return true;
    }
private:
    Port port_;
    Phase phase_=Phase::Idle;
    bool host_=false,answered_=false;
    uint64_t tick_=0,started_=0,seen_=0,refused_=0;
    uint8_t remaining_=0,ready_=0,retired_=0;
    std::string waiting_;
    static uint8_t bit(uint64_t peer){return uint8_t(1u<<(peer-1));}
    static bool smaller(uint8_t remaining,const View& view){
        return remaining&&remaining!=view.members&&!(remaining&~view.members)&&(remaining&1u)&&(remaining&bit(view.own));
    }
    static bool fail(const char* cause,std::string& error){error=cause;return false;}
    void log(const char* level,const std::string& text){if(port_.log)port_.log(level,text);}
    // Nothing has changed yet, so the ordinary reload takes over.
    bool give_up(const std::string& why,bool announce,std::string& error){
        log("warn","Going on without the departed player is not possible, the shared world loads again: "+why);
        const auto tick=tick_;const auto remaining=remaining_;
        reset();port_.release();
        return !announce||remaining==1||port_.send(0,wire::MemberPhase::Cancel,tick,remaining,error);
    }
    void reset(){phase_=Phase::Idle;tick_=started_=seen_=refused_=0;remaining_=ready_=retired_=0;answered_=false;waiting_.clear();}
    void wait(const std::string& why){if(waiting_==why)return;waiting_=why;log("info","Waiting to go on without the departed player: "+why);}
    bool announce(const View& view,std::string& error){
        remaining_=view.held;ready_=bit(view.own);
        log("info","A player left; finishing tick="+std::to_string(tick_)+" with members="+std::to_string(unsigned(remaining_)));
        return remaining_==bit(view.own)||port_.send(0,wire::MemberPhase::Drain,tick_,remaining_,error);
    }
    bool service_host(const View& view,std::string& error){
        if(phase_==Phase::Idle){
            if(!view.held)return true;
            if(view.blocked){port_.release();return true;}
            if(!view.assigned_tick||!smaller(view.held,view)){port_.release();return true;}
            phase_=Phase::Draining;tick_=view.assigned_tick;started_=view.now;
            return announce(view,error);
        }
        if(phase_==Phase::Draining){
            if(!view.held)return give_up("a player joined",true,error);
            if(view.blocked)return give_up("the session is leaving or reloading",true,error);
            if(refused_)return give_up("player "+std::to_string(refused_)+" cannot go on without a reload",true,error);
            if(view.now-started_>=drain_limit_ms)
                return give_up(waiting_.empty()?"not every player finished in time, ready="+std::to_string(unsigned(ready_)):waiting_,true,error);
            if(view.held!=remaining_&&!announce(view,error))return false;
            if(view.completed_tick!=tick_||(ready_&remaining_)!=remaining_||!port_.drained(remaining_))return true;
            if(view.busy){wait("a save of this tick is still running");return true;}
            std::string cause;
            switch(port_.apply(remaining_,tick_,cause)){
                case Applied::Busy:wait(cause);return true;
                case Applied::Refused:return give_up(cause,true,error);
                case Applied::Failed:error=cause;return false;
                case Applied::Yes:break;
            }
            phase_=Phase::Committed;started_=view.now;retired_=bit(view.own);
            if(remaining_!=bit(view.own)&&!port_.send(0,wire::MemberPhase::Commit,tick_,remaining_,error))return false;
        }
        // A player who leaves now confirms nothing more; the next drain takes them out.
        const auto required=uint8_t(view.held?remaining_&view.held:remaining_);
        if((retired_&required)==required){
            log("info","The session goes on after tick="+std::to_string(tick_)+" with members="+std::to_string(unsigned(remaining_)));
            reset();return true;
        }
        if(view.now-started_<view.confirm_timeout_ms)return true;
        error="A player did not confirm the smaller member list, confirmed="+std::to_string(unsigned(retired_))+" required="+std::to_string(unsigned(required));
        return false;
    }
    bool service_client(const View& view,std::string& error){
        if(phase_==Phase::Idle){
            // The lobby can show the departure before the Host's announcement arrives.
            if(!view.held){seen_=0;return true;}
            if(!seen_)seen_=view.now?view.now:1;
            if(view.blocked||view.now-seen_>=2*drain_limit_ms){seen_=0;port_.release();}
            return true;
        }
        if(phase_==Phase::Draining){
            // After Ready the Host may already use the smaller list, so this player follows it.
            if(view.blocked&&!answered_){
                const auto tick=tick_;const auto remaining=remaining_;
                return give_up("this player is leaving or reloading",false,error)&&port_.send(1,wire::MemberPhase::Cancel,tick,remaining,error);
            }
            if(view.now-started_>=2*drain_limit_ms)return give_up("the host did not go on",false,error);
            if(answered_||view.completed_tick!=tick_||view.busy||!port_.drained(remaining_))return true;
            answered_=true;return port_.send(1,wire::MemberPhase::Ready,tick_,remaining_,error);
        }
        std::string cause;
        const auto applied=port_.apply(remaining_,tick_,cause);
        if(applied==Applied::Busy&&view.now-started_<view.confirm_timeout_ms){wait(cause);return true;}
        // The Host already uses the smaller list, so this player cannot stay on the old one.
        if(applied!=Applied::Yes){error="The smaller member list was not accepted: "+cause;return false;}
        const auto tick=tick_;const auto remaining=remaining_;reset();
        log("info","The session goes on after tick="+std::to_string(tick)+" with members="+std::to_string(unsigned(remaining)));
        return port_.send(1,wire::MemberPhase::Retired,tick,remaining,error);
    }
};
// How the running session changes its member list outside the ordered runtime. Without a port every departure
// loads the shared world again.
struct MemberPort {
    // Keeps departures away from the session's readers while they can still be settled here.
    std::function<void(bool)> hold;
    std::function<uint8_t()> held;
    std::function<void()> release;
    // Applies the smaller list to the transport, the world identity, the proofs and the Framework, or to none
    // of them.
    std::function<MemberDrain::Applied(uint8_t remaining,uint64_t tick,std::string&)> retain;
    std::function<void(const char* level,const std::string&)> log;
};
}
