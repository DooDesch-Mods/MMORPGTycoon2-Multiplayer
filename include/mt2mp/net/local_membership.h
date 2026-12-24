#pragma once
#include "session_binding.h"
#include <limits>

namespace mt2mp::net::local_membership {
using Slots=session_binding::Slots;
class Registry {
public:
    bool initialize(uint64_t local,uint64_t instance,std::string& error){
        if(local<1||local>4||!instance)return fail(error,"local membership requires slot1..4 and a process instance");
        *this=Registry{};local_=local;physical_[local]=instance;error.clear();return true;
    }
    bool observe(uint64_t peer,uint64_t instance,uint64_t sequence,bool& fresh,std::string& error,bool participating=true){
        fresh=false;
        if(!local_||peer<1||peer>4||peer==local_||!instance||!sequence)
            return fail(error,"local control sender/process/sequence invalid");
        if(instance==physical_[local_])return fail(error,"local control process instance equals receiver");
        if(peer==1&&seen_[1]&&seen_[1]!=instance)
            return fail(error,"original local Host process changed; no Host migration");
        if(seen_[peer]!=instance){seen_[peer]=instance;sequences_[peer]=0;}
        if(sequence<=sequences_[peer]){error.clear();return true;}
        const auto member=(peer==1||participating)?instance:0;
        if(generation_&&physical_[peer]!=member)changed_=true;
        sequences_[peer]=sequence;physical_[peer]=member;fresh=true;error.clear();return true;
    }
    void departed(uint64_t peer){if(peer>=1&&peer<=4&&peer!=local_){if(generation_&&physical_[peer])changed_=true;physical_[peer]=0;}}
    bool stage(uint64_t generation,const Slots& slots,std::string& error){
        if(local_==1)return fail(error,"Client cannot publish local Host membership");
        if(!generation){
            if(slots!=Slots{})return fail(error,"unbound local roster has nonzero slots");
            error.clear();return true;
        }
        if(!session_binding::valid(slots)||slots[1]!=physical_[1])
            return fail(error,"local roster differs from the original physical Host");
        if(generation<generation_){error.clear();return true;}
        if(generation==generation_){
            // A member that left the running session is missing on the side that already took it out.
            for(size_t i=1;i<slots.size();++i)if(slots[i]&&bound_[i]&&slots[i]!=bound_[i])
                return fail(error,"local roster changed without a binding generation");
            error.clear();return true;
        }
        if(pending_generation_==generation&&pending_!=slots)
            return fail(error,"conflicting local roster at one pending generation");
        if(generation<pending_generation_){error.clear();return true;}
        pending_=slots;pending_generation_=generation;error.clear();return true;
    }
    bool commit_host(std::string& error){
        if(local_!=1||!session_binding::valid(physical_))return fail(error,"local roster commit requires the original Host");
        if(generation_==(std::numeric_limits<uint64_t>::max)())return fail(error,"local roster generation exhausted");
        bound_=physical_;++generation_;changed_=false;error.clear();return true;
    }
    bool adopt_client(std::string& error){
        if(local_==1)return fail(error,"Host cannot adopt a remote local roster");
        if(pending_generation_<=generation_||pending_[local_]!=physical_[local_]){
            error="info: awaiting Host roster for the current local process";return false;
        }
        bound_=pending_;generation_=pending_generation_;pending_={};pending_generation_=0;
        error.clear();return true;
    }
    // Takes departed members out of the running generation. The Host must have seen every one of them leave.
    bool retain(uint8_t kept,std::string& error){
        const auto current=mask();
        if(!generation_||kept==current||(kept&~current)||!(kept&1u)||!(kept&(1u<<(local_-1))))
            return fail(error,"remaining local members are no smaller part of the roster");
        if(local_==1&&kept!=retirement_mask())return fail(error,"remaining local members differ from the observed departure");
        before_retain_=bound_;bound_=session_binding::remaining(bound_,kept);
        if(local_==1)changed_=false;
        error.clear();return true;
    }
    void undo_retain(){
        if(before_retain_==Slots{})return;
        bound_=before_retain_;before_retain_={};if(local_==1)changed_=true;
    }
    // A process that is no committed member: a new player, or one that came back.
    bool joined()const{
        for(size_t i=1;i<bound_.size();++i)if(physical_[i]&&physical_[i]!=bound_[i])return true;
        return false;
    }
    bool changed()const{return local_==1&&generation_&&(changed_||physical_!=bound_);}
    uint8_t mask()const{return session_binding::mask(generation_?bound_:physical_);}
    uint8_t retirement_mask()const{
        if(local_!=1)return mask();
        uint8_t result=0;
        for(size_t i=1;i<bound_.size();++i)if(bound_[i]&&bound_[i]==physical_[i])result|=uint8_t(1u<<(i-1));
        return result;
    }
    uint64_t generation()const{return generation_;}
    uint64_t instance()const{return local_?physical_[local_]:0;}
    uint64_t host_instance()const{return physical_[1];}
    const Slots& bound()const{return bound_;}
    const Slots& observed()const{return physical_;}
    // The process of every committed member. A Client hears the Host only, so the roster names the other
    // Clients. covered: a held back departure still counts as present.
    Slots cohort(bool covered)const{
        Slots out{};
        for(size_t i=1;i<bound_.size();++i)if(bound_[i]){
            const bool roster=covered||(local_!=1&&i!=1&&i!=local_);
            out[i]=!physical_[i]&&roster?bound_[i]:physical_[i];
        }
        return out;
    }
private:
    static bool fail(std::string& error,const char* cause){error=cause;return false;}
    uint64_t local_=0,generation_=0,pending_generation_=0;
    bool changed_=false;
    Slots physical_{},bound_{},pending_{},seen_{},sequences_{},before_retain_{};
};
// The transport worker observes a departure at any time, also while the game thread runs a native step
// whose proof must keep the roster that step began with. Binding readers on the game thread therefore
// count a roster change only once a tick boundary has seen it; the boundary then interrupts the session
// through the regular membership path.
class BoundaryChange {
public:
    // hidden: the running session holds this departure back (departure_hold.h).
    void boundary(const Registry& live,bool hidden=false){
        seen_=live.changed()&&!hidden;retirement_=hidden?live.mask():live.retirement_mask();
    }
    void reset(){seen_=false;retirement_=0;}
    bool changed(const Registry& live)const{return seen_&&live.changed();}
    // The retirement mask as the last tick boundary (or game-thread commit) saw it.
    uint8_t retirement_mask()const{return retirement_;}
private:
    bool seen_=false;
    uint8_t retirement_=0;
};
}
