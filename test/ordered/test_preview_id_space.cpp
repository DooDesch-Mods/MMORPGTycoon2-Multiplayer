#include "preview_id_space.h"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace ids=mt2mp::game::preview_ids;
namespace {
void need(bool value,const std::string& cause){if(!value)throw std::runtime_error(cause);}

// Stands in for the native constructor: it hands out the counter's value and advances it.
struct Native {
    uint64_t counter=100;
    uint64_t last=0;
    void construct(){last=counter;++counter;}
};

// Stands in for the Framework export MT2FW_MT2_TickPhase.
uint32_t fake_phase=ids::tick_phase::outside;
uint32_t fake_source(){return fake_phase;}
ids::Route routed(uint32_t phase,bool session=true,bool command=false){
    fake_phase=phase;return ids::route(ids::observe(&fake_source,session,command));
}

void shared_phases_match_the_framework_rule(){
    using namespace ids::tick_phase;
    for(uint32_t phase=outside;phase<=worker;++phase)
        need(ids::shared_phase(phase)==(phase==simulation||phase==task_drain),"shared phase differs for "+std::to_string(phase));
}
void routes_follow_the_tick_phase(){
    using ids::Route;using namespace ids::tick_phase;
    need(routed(simulation)==Route::Shared,"a game update allocation is not shared");
    need(routed(task_drain)==Route::Shared,"a task drain allocation is not shared");
    for(const auto phase:{outside,systems,framework,ui,draw,present,command,worker})
        need(routed(phase)==Route::Local,"phase "+std::to_string(phase)+" did not take the local range");
}
// The Build Pool preview is built in the UI phase while an ordered tick runs; it must stay local.
void ui_previews_stay_local_inside_a_tick(){
    need(routed(ids::tick_phase::ui)==ids::Route::Local,"a UI preview inside an ordered tick took a shared ID");
}
// Ordered commands run at the held step boundary on every peer in the same order.
void admitted_commands_are_shared(){
    using ids::Route;using namespace ids::tick_phase;
    need(routed(command,true,true)==Route::Shared,"an admitted command at the boundary took a local ID");
    need(routed(command,true,false)==Route::Local,"the boundary outside a command was shared");
}
void no_session_keeps_the_game_counter(){
    using ids::Route;using namespace ids::tick_phase;
    for(const auto phase:{outside,simulation,ui,worker})
        need(routed(phase,false)==Route::Untracked,"phase "+std::to_string(phase)+" without a session was tracked");
    need(routed(simulation,false,true)==Route::Untracked,"a command without a session was tracked");
}
// Without a source the phase reads as outside, so nothing in a session counts as shared.
void missing_source_is_never_shared(){
    need(ids::observe(nullptr,true,false).tick==ids::tick_phase::outside,"a missing source did not read as outside");
    need(ids::route(ids::observe(nullptr,true,false))==ids::Route::Local,"a missing source routed as shared");
}
// A local construction that constructs a member object keeps the local counter in the slot.
void nested_local_construction_stays_local(){
    ids::Space space;Native native;
    space.allocate(ids::Route::Local,native.counter,[&]{
        native.construct();
        const auto outer=native.last;
        space.allocate(ids::Route::Local,native.counter,[&]{native.construct();});
        need(outer==ids::local_first&&native.last==ids::local_first+1,"a nested local construction left the local range");
    });
    need(native.counter==100&&space.local_next()==ids::local_first+2,"a nested local construction moved the game counter");
}
void shared_work_moves_the_counter(){
    ids::Space space;Native native;
    space.allocate(ids::Route::Shared,native.counter,[&]{native.construct();});
    space.allocate(ids::Route::Shared,native.counter,[&]{native.construct();});
    need(native.last==101&&native.counter==102,"shared allocations did not use the game counter");
    need(space.shared_taken()==2,"shared allocations were not counted");
    space.allocate(ids::Route::Untracked,native.counter,[&]{native.construct();});
    need(native.counter==103&&space.shared_taken()==2,"an untracked allocation was counted");
}
void previews_leave_the_counter_alone(){
    ids::Space space;Native native;
    space.allocate(ids::Route::Local,native.counter,[&]{native.construct();});
    need(native.last==ids::local_first&&ids::is_local(native.last),"a preview did not get the first local ID");
    need(native.counter==100,"a preview moved the game counter");
    space.allocate(ids::Route::Local,native.counter,[&]{native.construct();});
    need(native.last==ids::local_first+1&&native.counter==100,"local IDs are not consecutive or moved the game counter");
    need(space.shared_taken()==0,"previews were counted as shared work");
}
// Two peers that differ only by previews must end with the same counter and shared count.
void peers_stay_equal(){
    ids::Space left_space,right_space;Native left,right;left.counter=right.counter=500;
    for(int i=0;i<7;++i)left_space.allocate(ids::Route::Local,left.counter,[&]{left.construct();});
    for(const auto peer:{0,1}){
        auto& space=peer?right_space:left_space;auto& native=peer?right:left;
        space.allocate(ids::Route::Shared,native.counter,[&]{native.construct();});
    }
    need(left.counter==right.counter&&left.last==right.last,"previews on one peer changed its shared IDs");
    need(left_space.shared_taken()==right_space.shared_taken(),"shared counts differ");
}
void thrown_construction_restores_the_counter(){
    ids::Space space;Native native;
    try{space.allocate(ids::Route::Local,native.counter,[&]{native.construct();throw std::runtime_error("out of memory");});}
    catch(const std::runtime_error&){}
    need(native.counter==100,"the game counter stayed swapped after an exception");
    need(space.local_next()==ids::local_first+1,"the local counter lost its progress");
}
// The last ID of the range is handed out, then the range starts over and the wrap is counted.
void local_range_wraps_loudly(){
    ids::Space space(ids::local_last);Native native;
    space.allocate(ids::Route::Local,native.counter,[&]{native.construct();});
    need(native.last==ids::local_last&&space.wraps()==1&&space.local_next()==ids::local_first,"the range end did not wrap");
    space.allocate(ids::Route::Local,native.counter,[&]{native.construct();});
    need(native.last==ids::local_first&&space.wraps()==1&&native.counter==100,"the range did not restart cleanly");
}
void leaks_are_named(){
    ids::Space space;
    need(space.require_shared(5,"a save")&&!space.leaked().count,"a shared ID was reported as a leak");
    need(!space.require_shared(ids::local_first+4,"the saved Buildings"),"a local ID passed as shared");
    need(!space.require_shared(ids::local_first+9,"a Path in the world"),"a second local ID passed as shared");
    const auto leak=space.leaked();
    const auto text=ids::describe(leak);
    need(leak.count==2&&leak.id==ids::local_first+4,"the first leak was replaced");
    need(text.find("0x40000004")!=std::string::npos&&text.find("the saved Buildings")!=std::string::npos&&text.find("1 more")!=std::string::npos,
        "the leak text lacks the ID, the place or the count: "+text);
    space.begin_session();
    need(!space.leaked().count&&space.shared_taken()==0,"a new session kept the old leak or count");
}
void the_native_key_fits(){
    need(ids::local_first>(1u<<24)&&ids::local_last<=0x7fffffffull,"the local range does not fit the 32 bit positive registry key");
    need(!ids::is_local(ids::local_first-1)&&!ids::is_local(ids::local_last+1),"the range edge differs");
}
}
int main(){
    try{
        shared_phases_match_the_framework_rule();routes_follow_the_tick_phase();ui_previews_stay_local_inside_a_tick();
        admitted_commands_are_shared();no_session_keeps_the_game_counter();missing_source_is_never_shared();
        nested_local_construction_stays_local();shared_work_moves_the_counter();previews_leave_the_counter_alone();peers_stay_equal();
        thrown_construction_restores_the_counter();local_range_wraps_loudly();leaks_are_named();the_native_key_fits();
    }catch(const std::exception& e){std::cerr<<"preview id space test failed: "<<e.what()<<'\n';return 1;}
    return 0;
}
