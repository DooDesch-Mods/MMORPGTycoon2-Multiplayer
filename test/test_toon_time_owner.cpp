#include "typed_action/action_session.h"
#include "toon_weapon_visual/authority.h"
#include "toon_time_fence/native.h"
#include "native_open_runtime.h"
#include "mt2mp/game/native_engine.h"
#include <Windows.h>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>
namespace action=mt2mp::action_session;
static_assert(std::is_same_v<decltype(std::declval<const action::Controller&>().status()),action::Status>);
static_assert(std::is_same_v<decltype(std::declval<const action::Controller&>().bound_context()),action::Context>);
static_assert(std::is_same_v<decltype(std::declval<const action::Controller&>().status_view()),const action::Status&>);
static_assert(std::is_same_v<decltype(std::declval<const action::Controller&>().bound_context_view()),const action::Context&>);
namespace fixture {
struct Status {bool started=true,locked=false;};
struct Controller {action::Context context;action::Binding binding;Status value;
    mutable unsigned status_copies=0,context_copies=0,status_views=0,context_views=0;
    Status status()const{++status_copies;return value;}action::Context bound_context()const{++context_copies;return context;}
    const Status& status_view()const noexcept{++status_views;return value;}
    const action::Context& bound_context_view()const noexcept{++context_views;return context;}
    action::Binding bound_binding()const{return binding;}};
struct Fence {bool is_locked=false;std::string failure;bool locked()const{return is_locked;}const std::string& cause()const{return failure;}
    void journal_failed(const std::string& e){is_locked=true;failure=e;}};
Fence fence;
mt2mp::game::building_mixed_identity::opened_file::CurrentWorld world;
float scale=0;
}
namespace native_memory {
bool ProcessMemory::copy(uintptr_t address,void* out,size_t size,std::string&){std::memcpy(out,reinterpret_cast<const void*>(address),size);return true;}
}
namespace mt2mp::game::native_open_runtime {bool read_current_world(building_mixed_identity::opened_file::CurrentWorld& out,std::string&){out=fixture::world;return true;}}
namespace mt2mp::game::live_host_state {fixture::Fence& economic_fence(){return fixture::fence;}}

namespace mt2mp::lab {inline bool unlocked(){return false;}}
namespace mt2mp::game::typed_action_runtime {
struct Config {static Config& instance(){static Config value;return value;}};
struct MT2FW_MT2_StepReceipt {uint64_t tick=0,completed_tick=0,lease=0,generation=0,session=0,world_epoch=0;uint32_t phase=0;};
struct OrderedSteps {bool diagnostic_read(MT2FW_MT2_StepReceipt&,std::string& error){error="fixture diagnostic unavailable";return false;}};
struct Runtime {
    fixture::Controller controller;
    uint32_t thread=GetCurrentThreadId();bool lobby_retiring=false;
    std::string live_error;
    toon_time_fence::Receipt toon_time_receipt,toon_time_discarded;
    uintptr_t toon_time_receiver=0,toon_time_discarded_receiver=0;
    uint64_t toon_time_confirmed=0;
    std::unique_ptr<OrderedSteps> ordered_steps;
};
std::atomic<Runtime*> published_runtime=nullptr;
native_memory::ProcessMemory weapon_memory;
uintptr_t weapon_image=0x140000000;
#include "toon_time_fence/runtime.inc"
}
namespace rt=mt2mp::game::typed_action_runtime;
namespace tf=mt2mp::game::toon_time_fence;
namespace {
unsigned checks=0;
void need(bool okay,const char* cause){++checks;if(!okay)throw std::runtime_error(cause);}
template<class T>void put(void* object,size_t offset,T value){std::memcpy(static_cast<char*>(object)+offset,&value,sizeof value);}
struct World {
    std::array<unsigned char,0xb0> subscriber{};std::array<unsigned char,0xb00> toon{};rt::Runtime runtime;
    World(){
        fixture::fence={};
        put(subscriber.data(),0,rt::weapon_image+0x16ed990);put(subscriber.data(),0x20,int32_t(60));put(subscriber.data(),0x80,uintptr_t(toon.data()));
        put(toon.data(),0,rt::weapon_image+0x174b230);put(toon.data(),0x940,uintptr_t(subscriber.data()));put(toon.data(),0x170,uintptr_t(0xabc000+0x1c0));
        runtime.controller.context={1,2,1,3,action::Role::Client,"common"};runtime.controller.binding={2,3};
        rt::published_runtime=&runtime;
    }
    bool owner(bool& owned,std::string& error){tf::Owner out;return rt::toon_time_owner(uintptr_t(toon.data()),out,owned,error);}
};
}

int main(){try{
    {World w;bool owned=true;std::string error;need(!rt::toon_time_client_active()&&w.owner(owned,error)&&!owned,"Client without a state-copy frame was owned");}
    {World w;w.runtime.controller.context.role=action::Role::Host;bool owned=true;std::string error;need(!rt::toon_time_client_active()&&w.owner(owned,error)&&!owned,"Host not passed through");}
    {World w;w.runtime.controller.value.started=false;bool owned=true;std::string error;need(!rt::toon_time_client_active()&&w.owner(owned,error)&&!owned,"unjoined not passed through");}
    {namespace timing=mt2mp::game::live_host_state::apply_timing;World w;timing::totals={};bool owned=true;std::string error;
        need(w.owner(owned,error)&&!owned&&!timing::totals[size_t(timing::Part::ToonOwnerSession)].count&&
            !timing::totals[size_t(timing::Part::ToonOwnerNativeOpen)].count&&!timing::totals[size_t(timing::Part::ToonOwnerClock)].count,"unowned Toon entered owner providers");}
    {World w;tf::Receipt r;r.owned=r.confirmed=r.original_returned=true;r.subscriber_id=60;r.backlog_bits=std::bit_cast<uint32_t>(2.0f);rt::toon_time_publish(uintptr_t(w.toon.data()),r);
        r.subscriber_id=61;r.backlog_bits=0;rt::toon_time_publish(1234,r);auto status=rt::toon_time_status(w.runtime);
        need(status.at("confirmed_updates")==2&&status.at("last").at("subscriber_id")==61&&status.at("last_discarded").at("subscriber_id")==60,"last discarded backlog erased by later zero call");}
    {World w;tf::Receipt r;r.owned=true;r.unknown=true;r.cause="exact partial failure";rt::toon_time_publish(1,r);r.cause="later locked owner";rt::toon_time_publish(1,r);
        need(w.runtime.live_error=="exact partial failure"&&fixture::fence.cause()=="exact partial failure","sticky original cause lost");}
    {World w;tf::Receipt r;r.cause="foreign";rt::toon_time_publish(1,r);need(w.runtime.live_error.empty()&&!fixture::fence.locked(),"unowned receipt latched failure");}
    std::cout<<checks<<" actual Runtime time owner checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
