#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

// Objects that only one peer builds, such as tool previews and hover blueprints, take their IDs
// from a local range instead of the game's counter. The counter then only moves for shared
// work, so every peer hands out the same IDs for the same shared creation.
namespace mt2mp::game::preview_ids {
// The registry keys objects by the low 32 bits of their ID. This range fits that key and stays
// far above anything the game counter reaches in one process.
inline constexpr uint64_t local_first=0x40000000,local_last=0x7fffffff;
inline constexpr bool is_local(uint64_t id){return id>=local_first&&id<=local_last;}

// Framework tick phase of the calling thread, the MT2FW_MT2_TracePhase values that the export
// MT2FW_MT2_TickPhase returns (Framework 0.6.4).
namespace tick_phase {
inline constexpr uint32_t outside=0,systems=1,simulation=2,task_drain=3,framework=4,ui=5,draw=6,present=7,command=8,worker=9;
}
// Only the game update and the task drain after it run in the same order on every peer; the
// Framework routes Default RNG draws by the same rule (MT2FW_MT2_TICK_PHASE_SHARED).
inline constexpr bool shared_phase(uint32_t phase){return phase==tick_phase::simulation||phase==tick_phase::task_drain;}

enum class Route {
    // No running session (loading, menus, single player): the game counter, not counted.
    Untracked,
    // The game update, its task drain or an admitted ordered command: the game counter, counted.
    Shared,
    // Every other phase of a running session (UI, draw, worker threads, outside the game update):
    // the local range.
    Local
};
// session: the running ordered session owns allocations. tick: the Framework tick phase of the
// calling thread. command: an admitted ordered command executes on this thread. Commands run at
// the held step boundary (Command phase) on every peer in the same order, so they are shared
// although the Framework counts that phase as local for RNG draws.
struct Phase {bool session=false;uint32_t tick=tick_phase::outside;bool command=false;};
inline constexpr Route route(const Phase& phase){
    if(!phase.session)return Route::Untracked;
    return shared_phase(phase.tick)||phase.command?Route::Shared:Route::Local;
}
// Where the tick phase comes from: the Framework export in game, a fake in tests.
using TickPhaseSource=uint32_t(*)();
inline Phase observe(TickPhaseSource source,bool session,bool command){
    return {session,source?source():tick_phase::outside,command};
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
    // Worker threads route locally too, so every construction holds one lock while the counter
    // slot may be swapped. A construction nested in a local one already sees the local counter.
    template<class Construct> void allocate(Route route,uint64_t& counter,Construct&& construct){
        std::lock_guard lock(mutex_);
        if(route==Route::Untracked){construct();return;}
        if(route==Route::Shared){shared_taken_.fetch_add(1,std::memory_order_relaxed);construct();return;}
        if(local_depth_){construct();return;}
        Swap swap{*this,counter};
        construct();
    }
    // IDs the shared phases took since the session began.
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
        Swap(Space& owner,uint64_t& slot):space(owner),counter(slot),shared(slot){counter=space.local_next_;++space.local_depth_;}
        ~Swap(){
            --space.local_depth_;
            space.local_next_=counter;
            if(space.local_next_>local_last){space.local_next_=local_first;space.wraps_.fetch_add(1,std::memory_order_relaxed);}
            counter=shared;
        }
    };
    std::recursive_mutex mutex_;
    uint64_t local_next_;
    uint32_t local_depth_=0;
    std::atomic<uint64_t> shared_taken_{0},wraps_{0};
    Leak leak_;
};
inline Space& space(){static Space value;return value;}
}
