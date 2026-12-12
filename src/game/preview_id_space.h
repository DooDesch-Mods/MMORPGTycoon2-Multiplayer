#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

// Objects that only one peer builds, such as tool previews and hover blueprints, take their IDs
// from a local range instead of the game's counter. The counter then only moves for shared
// work, so every peer hands out the same IDs for the same shared creation.
namespace mt2mp::game::preview_ids {
// The registry keys objects by the low 32 bits of their ID. This range fits that key and stays
// far above anything the game counter reaches in one process.
inline constexpr uint64_t local_first=0x40000000,local_last=0x7fffffff;
inline constexpr bool is_local(uint64_t id){return id>=local_first&&id<=local_last;}

enum class Route {
    // Loading, menus, other threads and single player: the game counter, not counted.
    Untracked,
    // An ordered tick: the game counter, counted.
    Shared,
    // Anything else on the game thread of a running session: the local range.
    Local
};
struct Phase {bool game_thread=false,session=false,tick=false;};
inline constexpr Route route(const Phase& phase){
    if(!phase.game_thread||!phase.session)return Route::Untracked;
    return phase.tick?Route::Shared:Route::Local;
}

// The first object with a local ID that reached a place where only shared objects belong.
struct Leak {uint64_t count=0,id=0;const char* where="";};
inline std::string describe(const Leak& leak){
    char id[24];std::snprintf(id,sizeof(id),"0x%llx",static_cast<unsigned long long>(leak.id));
    return std::string("Preview object ID ")+id+" reached "+leak.where+(leak.count>1?" and "+std::to_string(leak.count-1)+" more":"");
}

class Space {
public:
    explicit Space(uint64_t first=local_first):local_next_(first){}
    // Runs one native object construction. It takes exactly one ID from the counter it is given.
    template<class Construct> void allocate(Route route,uint64_t& counter,Construct&& construct){
        if(route==Route::Untracked){construct();return;}
        if(route==Route::Shared){shared_taken_.fetch_add(1,std::memory_order_relaxed);construct();return;}
        Swap swap{*this,counter};
        construct();
    }
    // IDs the game thread took inside ordered ticks since the session began.
    uint64_t shared_taken()const{return shared_taken_.load(std::memory_order_relaxed);}
    uint64_t local_next()const{return local_next_;}
    uint64_t wraps()const{return wraps_.load(std::memory_order_relaxed);}
    void begin_session(){shared_taken_.store(0,std::memory_order_relaxed);leak_={};}
    // Game thread only. Called wherever a world object is saved, compared or looked up by a tick.
    bool require_shared(uint64_t id,const char* where){
        if(!is_local(id))return true;
        if(!leak_.count++){leak_.id=id;leak_.where=where;}
        return false;
    }
    Leak leaked()const{return leak_;}
private:
    // Puts the local counter into the game's slot for one construction and restores the game
    // counter afterwards, also when the constructor throws.
    struct Swap {
        Space& space;uint64_t& counter;const uint64_t shared;
        Swap(Space& owner,uint64_t& slot):space(owner),counter(slot),shared(slot){counter=space.local_next_;}
        ~Swap(){
            space.local_next_=counter;
            if(space.local_next_>local_last){space.local_next_=local_first;space.wraps_.fetch_add(1,std::memory_order_relaxed);}
            counter=shared;
        }
    };
    uint64_t local_next_;
    std::atomic<uint64_t> shared_taken_{0},wraps_{0};
    Leak leak_;
};
inline Space& space(){static Space value;return value;}
}
