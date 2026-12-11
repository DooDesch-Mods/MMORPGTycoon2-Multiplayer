#pragma once
#include "typed_action/state_digest.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/game/native_engine.h"
#include <windows.h>
#include <cstring>

// Reads the per-tick digest from the pinned executable. It runs after every simulation step,
// so it only copies scalars and walks the saved Region list. Every value is also part of the
// covered save witness, so a difference here would fail the next save as well. Buildings and
// Paths are not counted because a tool preview may sit in their managers on one peer only.
namespace mt2mp::game::state_digest_native {
namespace digest=action_session::tick_commands::state_digest;
inline bool peek(uintptr_t address,void* out,size_t bytes){
    if(address<0x10000)return false;
    __try{std::memcpy(out,reinterpret_cast<const void*>(address),bytes);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
template<class T>bool at(uintptr_t base,size_t offset,T& value){return base&&peek(base+offset,&value,sizeof(value));}
// A global slot that holds an object of the expected class.
inline bool owner(uintptr_t image,size_t slot,size_t address_point,uintptr_t& object){
    uintptr_t actual=0;return at(image,slot,object)&&at(object,0,actual)&&actual==image+address_point;
}
struct Regions {int32_t count=0;uint64_t random=0,tags=0,npcs=0;};
// Sums of per-Region hashes do not depend on the order of the native array.
inline bool regions(uintptr_t image,Regions& out){
    uintptr_t map=0,data=0;int32_t count=0;
    if(!owner(image,0x13eb8c0,0x1748c00,map)||!at(map,0x238,data)||!at(map,0x240,count)||count<1||count>4096)return false;
    for(int32_t index=0;index<count;++index){
        uintptr_t region=0,type=0,manager=0,manager_region=0;
        int32_t id=-1,extra=0;uint32_t next_tag=0;std::array<uint64_t,4> words{};std::array<int32_t,3> npcs{};
        if(!at(data,size_t(index)*8,region)||!at(region,0,type)||type!=image+0x178dcd0||!at(region,0x834,id)||
           !at(region,0x268,words)||!at(region,0x288,extra)||!at(region,0x998,manager)||
           !at(manager,0xc8,manager_region)||manager_region!=region||!at(manager,0xdc,next_tag))return false;
        for(size_t kind=0;kind<npcs.size();++kind)if(!at(manager,0x48+kind*0x30,npcs[kind]))return false;
        out.random+=digest::Hash{}.add(id).add(words).add(extra).value;
        out.tags+=digest::Hash{}.add(id).add(next_tag).value;
        out.npcs+=digest::Hash{}.add(id).add(npcs).value;
    }
    out.count=count;return true;
}
// A component that cannot be read is left out, so a read failure never ends a session.
inline digest::Digest read(){
    digest::Digest out;std::string missing,error,sha;
    uintptr_t image=0;uint32_t thread=0;
    if(!native::read_resolver_receipt(image,thread,sha,error)||thread!=GetCurrentThreadId()||
       sha!="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb"){
        missing="pinned executable or game thread unavailable: "+error;
    }else{
        uintptr_t random=0;std::array<uint64_t,4> words{};int32_t extra=0;
        if(at(image,0x1650830,random)&&at(random,0,words)&&at(random,0x20,extra))
            out.set(digest::GlobalRng,digest::Hash{}.add(words).add(extra).value);
        else missing+=" global_rng";

        native::SimulationState simulation;
        const bool simulated=native::read_simulation_state(simulation,error);
        if(simulated){
            out.set(digest::Cash,digest::Hash{}.add(simulation.cash).add(uint8_t(simulation.record_present))
                .add(simulation.record_day).add(simulation.record_cash).add(simulation.record_income)
                .add(simulation.record_expense).add(simulation.line_counts).add(simulation.line_income).value);
            out.set(digest::Clock,digest::Hash{}.add(simulation.clock.flat_day).add(simulation.clock.seconds).value);
        }else missing+=" cash,clock: "+error;

        Regions world;
        const bool walked=regions(image,world);
        if(walked)out.set(digest::RegionRng,digest::Hash{}.add(world.count).add(world.random).value);
        else missing+=" region_rng";

        uintptr_t subscribers=0,lounge=0,business=0;
        int32_t subscriber_count=0,next_subscriber=0,lounge_staff=0,business_staff=0;
        const bool counted=walked&&simulated&&owner(image,0x13eb690,0x172c2e0,subscribers)&&
            at(subscribers,0x48,subscriber_count)&&at(subscribers,0x68,next_subscriber)&&
            owner(image,0x13eb290,0x16e4a60,lounge)&&at(lounge,0x310,lounge_staff)&&
            owner(image,0x13eb220,0x16dfb80,business)&&at(business,0x4c,business_staff);
        if(counted){
            out.set(digest::IdCounters,digest::Hash{}.add(next_subscriber).add(world.tags).value);
            out.set(digest::ObjectCounts,digest::Hash{}.add(world.count).add(world.npcs).add(subscriber_count)
                .add(simulation.logged_in_subscribers).add(lounge_staff).add(business_staff).value);
        }else missing+=" id_counters,object_counts";
    }
    // Called every tick: log a change of what is missing, not every occurrence.
    static std::string logged;
    if(missing!=logged){
        logged=missing;
        if(missing.empty())LOG_INFO("[StateDigest] Every component is readable again");
        else LOG_WARN("[StateDigest] Not compared this tick: {}",missing);
    }
    return out;
}
}
