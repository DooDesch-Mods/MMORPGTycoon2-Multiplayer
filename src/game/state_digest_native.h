#pragma once
#include "typed_action/state_digest.h"
#include "preview_id_space.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/game/native_engine.h"
#include <windows.h>
#include <cstring>
#include <set>

// Reads the per-tick digest from the pinned executable. It runs after every simulation step,
// so it only copies scalars and walks the saved Regions and their members. Every component
// that can end a session is also part of the covered save witness, so a difference there
// would fail the next save as well. Preview Paths are skipped, and the next object ID is
// only reported.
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
// Per-Region member counts; each returns false when its manager is not the expected one.
inline bool building_count(uintptr_t image,uintptr_t region,int32_t& out){
    uintptr_t manager=0,type=0,manager_region=0;
    return at(region,0x950,manager)&&at(manager,0,type)&&type==image+0x171e760&&at(manager,0x458,manager_region)&&
        manager_region==region&&at(manager,0x418,out)&&out>=0&&out<=1000000;
}
inline bool scenery_counts(uintptr_t image,uintptr_t region,std::array<int32_t,47>& out){
    uintptr_t manager=0,type=0,manager_region=0;
    if(!at(region,0x960,manager)||!at(manager,0,type)||type!=image+0x171b670||!at(manager,0x900,manager_region)||manager_region!=region)return false;
    for(size_t category=0;category<out.size();++category)
        if(!at(manager,0x28+category*0x30,out[category])||out[category]<0||out[category]>1000000)return false;
    return true;
}
// Paths per type without previews, then intersections per type.
inline bool path_counts(uintptr_t region,std::array<int32_t,17>& out){
    uintptr_t manager=0,manager_region=0;
    if(!at(region,0x9a0,manager)||!at(manager,0x6a0,manager_region)||manager_region!=region)return false;
    for(size_t type=0;type<11;++type){
        uintptr_t data=0;int32_t count=0;
        if(!at(manager,0x28+type*0x30,data)||!at(manager,0x30+type*0x30,count)||count<0||count>1000000)return false;
        for(int32_t index=0;index<count;++index){
            uintptr_t path=0;uint8_t preview=0;uint64_t id=0;
            if(!at(data,size_t(index)*8,path)||!at(path,0x46e,preview)||!at(path,0x18,id))return false;
            if(preview)continue;
            // A Path that is part of the world must not carry a preview ID.
            preview_ids::space().require_shared(id,"a Path in the world");
            ++out[type];
        }
    }
    for(size_t type=0;type<6;++type)
        if(!at(manager,0x240+type*0x30,out[11+type])||out[11+type]<0||out[11+type]>1000000)return false;
    return true;
}
struct Regions {
    int32_t count=0;uint64_t random=0,tags=0,npcs=0,buildings=0,paths=0,scenery=0;
    bool buildings_read=true,paths_read=true,scenery_read=true;
};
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
        int32_t buildings=0;std::array<int32_t,47> scenery{};std::array<int32_t,17> paths{};
        // A failed count drops its component for the whole tick, so its partial sum is never sent.
        out.buildings_read=out.buildings_read&&building_count(image,region,buildings);
        out.scenery_read=out.scenery_read&&scenery_counts(image,region,scenery);
        out.paths_read=out.paths_read&&path_counts(region,paths);
        out.buildings+=digest::Hash{}.add(id).add(buildings).value;
        out.scenery+=digest::Hash{}.add(id).add(scenery).value;
        out.paths+=digest::Hash{}.add(id).add(paths).value;
    }
    out.count=count;return true;
}
// The addresses below belong to one executable and are read on its game thread only.
inline bool pinned_image(uintptr_t& image,std::string& error){
    uint32_t thread=0;std::string sha;
    return native::read_resolver_receipt(image,thread,sha,error)&&thread==GetCurrentThreadId()&&
        sha=="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb";
}
// The mmoObject constructor takes every new object ID from this counter.
inline bool next_object_id(uintptr_t image,uint64_t& out){return at(image,0x13d9fa0,out);}
// Class name of the cursor behaviour the local player has selected.
inline std::string active_tool(uintptr_t image){
    uintptr_t cursor=0,behaviour=0,table=0,info=0,name=0;std::array<char,96> text{};
    if(!owner(image,0x13eb9d0,0x178d170,cursor)||!at(cursor,0x190,behaviour))return "unreadable";
    if(!behaviour)return "none";
    // GCC type information precedes the vtable; names start with their length.
    if(!at(behaviour,0,table)||!at(table-8,0,info)||!at(info,8,name)||!peek(name,text.data(),text.size()-1))return "unreadable";
    const char* start=text.data();while(*start>='0'&&*start<='9')++start;
    return start;
}
// Without the preview ID redirect, names the tool that takes object IDs between ordered ticks
// on this peer, which the other peers do not take. One line per tool class, so a long session
// does not flood the log. An unreadable counter is logged by read() as a missing component.
class ObjectIdWatch {
public:
    void before_tick(uint64_t tick){
        uintptr_t image=0;uint64_t next=0;std::string error;
        if(digest::preview_id_redirect.load()||!after_||!pinned_image(image,error)||!next_object_id(image,next)||next<=after_)return;
        const auto tool=active_tool(image);
        if(logged_.insert(tool).second)
            LOG_WARN("[StateDigest] {} object IDs taken outside the ordered tick, tick={} tool={}",next-after_,tick,tool);
    }
    void after_tick(){
        uintptr_t image=0;std::string error;
        if(digest::preview_id_redirect.load())return;
        if(!pinned_image(image,error)||!next_object_id(image,after_))after_=0;
    }
    // The first difference between peers that does not end the session.
    void report(const std::string& difference){
        if(reported_||difference.empty())return;
        reported_=true;uintptr_t image=0;std::string error;
        LOG_WARN("[StateDigest] Reported only, the session continues, tool={}: {}",
            pinned_image(image,error)?active_tool(image):"unreadable",difference);
    }
private:
    uint64_t after_=0;bool reported_=false;std::set<std::string> logged_;
};
// A component that cannot be read is left out, so a read failure never ends a session.
inline digest::Digest read(){
    digest::Digest out;std::string missing,error;
    uintptr_t image=0;
    if(!pinned_image(image,error)){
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
        if(walked&&world.buildings_read)out.set(digest::Buildings,world.buildings);
        else missing+=" buildings";
        if(walked&&world.paths_read)out.set(digest::Paths,world.paths);
        else missing+=" paths";
        if(walked&&world.scenery_read)out.set(digest::Scenery,world.scenery);
        else missing+=" scenery";

        // With the redirect the game counter only moves inside ordered ticks, so the part is the
        // number of IDs those ticks took. The counter's absolute value differs between processes.
        // Without it the raw counter is sent, and a report shows how far the peers are apart.
        uint64_t next_object=0;
        if(digest::preview_id_redirect.load())out.set(digest::ObjectIds,preview_ids::space().shared_taken());
        else if(next_object_id(image,next_object))out.set(digest::ObjectIds,next_object);
        else missing+=" object_ids";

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
