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

void routes(){
    using ids::Route;
    need(ids::route({false,true,false})==Route::Untracked,"another thread did not keep the game counter");
    need(ids::route({true,false,false})==Route::Untracked,"loading or single player did not keep the game counter");
    need(ids::route({true,false,true})==Route::Untracked,"a tick without a session was tracked");
    need(ids::route({true,true,true})==Route::Shared,"a tick allocation is not shared");
    need(ids::route({true,true,false})==Route::Local,"a preview allocation is not local");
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
        routes();shared_work_moves_the_counter();previews_leave_the_counter_alone();peers_stay_equal();
        thrown_construction_restores_the_counter();local_range_wraps_loudly();leaks_are_named();the_native_key_fits();
    }catch(const std::exception& e){std::cerr<<"preview id space test failed: "<<e.what()<<'\n';return 1;}
    return 0;
}
