#include "mt2mp/hooks/original_body.h"
#include "district_edit_runtime.h"
#include "management_runtime.h"
#include "management_live_port.h"
#include "dungeon_gizmo_runtime.h"
#include "world_zone_runtime.h"
#include "toon_thought_lifetime.h"
#include "character_calendar_native.h"
#include "service_live_reader.h"
#include "general_project_runtime.h"
#include "subscriber_lifecycle/save_scope.h"
#include "gm_ticket_publication.h"
#include "gm_ticket_reference.h"
#include "gm_ticket_native.h"
#include "gm_policy_native.h"
#include "gm_policy_spatial.h"
#include "game_rules_native.h"
#include "game_rules_event_observer.h"
#include "intervention_census.h"
#include "intervention_records.h"
#include "intervention_native.h"
#include "intervention_actor_live.h"
#include "intervention_actor_native.h"
#include "control_input/control_runtime.h"
#include "tutorial_replication/native.h"
#include <algorithm>
#include <cmath>
#include "release_ui_owner.h"
#include <bit>
#include <functional>
#include <cstring>
#include "typed_action_runtime.h"
#include "typed_action/tick_authority.h"
#include "mt2mp/core/config.h"
#include "session_provider.h"
#include "native_open_runtime.h"
#include "hud_time_runtime.h"
#include "initial_release/release_entry.h"
#include "initial_release/release_bytes.h"
#include "monster_target_key.h"
#include "live_host_state/native_port.h"
#include "live_host_state/economic_fence.h"
#include "live_host_state/memory_query_timing.h"
#include "placement_tool/tool_reader.h"
#include "marketing_authority/readback.h"
#include "world_targets.h"
#include "ui_remove/native_call/ui_native_call.h"
#include "region_saved_identity.h"
#include "dungeon_scene_identity_runtime.h"
#include "ui_path_runtime.h"
#include "management_service_graph_read.h"
#include "management_service_graph_transition.h"
#include "management_service_sources.h"
#include "management_service_lock.h"
#include "management_service_price_witness.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/hooks/minhook_backend.h"
#include "mt2mp/net/session_wire.h"
#include <windows.h>
#include <bcrypt.h>
#include <intrin.h>
#include <atomic>
#include <map>
namespace mt2mp::game::developer_staff {uint32_t original_show(uintptr_t,uintptr_t);}
#include <optional>
#include <set>
#include <tuple>
#include <cstdio>

namespace mt2mp::game::management_runtime {
namespace {
namespace a=action_session;namespace live=live_host_state;
using Void=void(*)(void*);using Funds=bool(*)(void*,int32_t);
using Ui=bool(*)(void*,void*);
using GmUpdate=void(*)(void*,float);
struct GmRoute {uintptr_t rva;size_t bytes,stolen;const char* sha;GmUpdate original=nullptr;release_ui_owner::Owner owner;};
using ServicePrice=void(*)(void*,const void*);using ServiceSync=void(*)(void*,bool);
struct ServiceOwner {std::string key;uintptr_t object=0;uint64_t uid=0;service_membership_reader::Local local;a::ServiceMembershipState sampled;building_uptime::Native uptime;bool operator==(const ServiceOwner&)const=default;};
struct Local {std::vector<ServiceOwner> services;std::map<uintptr_t,std::string> service_destinations;live::Pin pin;uintptr_t software=0,release=0,current_release=0,lounge=0,marketing=0,service_building=0,service_object=0;uint64_t service_uid=0;std::vector<uintptr_t> service_rows,gm_rows,loan_rows,offer_rows;std::vector<uint64_t> gm_uids;int32_t lounge_count=0;std::optional<management_service_graph::Graph> price_graph;uintptr_t price_manager=0;};
struct Pending {a::Context context;a::Binding binding;a::ManagementIntent intent;std::string id;bool ordered=false;};
struct Receipt {a::Binding binding;a::Request request;a::Evidence evidence;bool attempted=false,returned=false,confirmed=false,retired=false,ordered=false;std::string cause;size_t price_changed_destinations=0;};
struct Runtime {
    DWORD thread=GetCurrentThreadId();uintptr_t image=0;bool attempted=false,ready=false,replay=false;
    Void hire=nullptr,fire=nullptr,statistics=nullptr,toggle_release=nullptr;Funds funds=nullptr,purchase_statistic=nullptr;
    Ui overview=nullptr,gm_window=nullptr;
    ServicePrice service_price=nullptr;ServiceSync service_sync=nullptr;
    bool service_price_lock_unknown=false;
    native_memory::ProcessMemory memory;std::optional<Pending> pending;std::map<std::string,Receipt> operations;
    uint64_t captures=0,submitted=0,rejected=0;std::string cause,install_cause;
    std::map<std::string,nlohmann::json> gm_ui_proofs,loan_ui_proofs,campaign_ui_proofs,service_ui_proofs;bool gm_ui_locked=false,loan_ui_locked=false,campaign_ui_locked=false,service_ui_locked=false;std::string gm_ui_cause,loan_ui_cause,campaign_ui_cause,service_ui_cause;
    std::array<GmRoute,2> gm_routes{{{0x3b25e0,240,5,"f86ab2a62a2a1d847865c368615aaac3f4dc91e6b9a2d56e5af7e10119474f5e"},{0x3b2020,1344,11,"0397ef2e335dcad72f950a5a5b9701795b1af63e0a37f107a32319bf8a0e6ca8"}}};
    bool gm_client=false,gm_suspended=true,gm_failed=false;std::string gm_cause;
    uintptr_t gm_root=0;std::optional<a::Context> gm_context;std::optional<a::Binding> gm_binding;
};
std::atomic<Runtime*> published{nullptr};
bool intervention_subscribers(Runtime&,subscriber_intervention::State&,subscriber_intervention::Owners&,std::string&);
bool intervention_adopt_subscribers(Runtime&,const a::Context&,const a::Binding&,const subscriber_intervention::State&,live::ManagementReceipt&,std::string&);
bool intervention_enable(Runtime&,std::string&);bool intervention_pending();void intervention_reset();void intervention_tick(Runtime&);
nlohmann::json intervention_status();
a::Outcome intervention_perform(const a::Binding&,const a::Request&,const a::Evidence*,std::string&);
bool intervention_observe(const a::Binding&,const a::Request&,a::Evidence&,std::string&);bool intervention_retire(const a::Binding&,const a::Request&,std::string&);
bool rules_enable(Runtime&,std::string&);bool rules_pending();void rules_reset();void rules_tick(Runtime&);
nlohmann::json rules_status();
bool rules_values(Runtime&,game_rules::State&,game_rules::Pin&,std::string&);bool rules_routes(Runtime&,std::string&);
bool rules_adopt(Runtime&,const game_rules::State&,live::ManagementReceipt&,std::string&);
bool rules_checkbox(Runtime&,uintptr_t,bool,bool&,std::string&);
a::Outcome rules_perform(const a::Binding&,const a::Request&,const a::Evidence*,std::string&);
bool rules_observe(const a::Binding&,const a::Request&,a::Evidence&,std::string&);bool rules_retire(const a::Binding&,const a::Request&,std::string&);
bool policy_enable(Runtime&,std::string&);bool policy_pending();void policy_reset();void policy_tick(Runtime&);
nlohmann::json policy_status();
bool policy_values(Runtime&,gm_policy::State&,uintptr_t&,std::string&);bool policy_route_code(Runtime&,std::string&);
bool policy_adopt(Runtime&,const gm_policy::State&,live::ManagementReceipt&,std::string&);
a::Outcome policy_perform(const a::Binding&,const a::Request&,const a::Evidence*,std::string&);
bool policy_observe(const a::Binding&,const a::Request&,a::Evidence&,std::string&);bool policy_retire(const a::Binding&,const a::Request&,std::string&);
bool fail(std::string& e,const std::string& s){e=s;return false;}
template<class T>bool at(Runtime& r,uintptr_t p,size_t offset,T& value,std::string& e){
    if(!p||p>UINTPTR_MAX-offset)return fail(e,"Management native field extent invalid");return r.memory.copy(p+offset,&value,sizeof value,e);
}
bool ap(Runtime& r,uintptr_t p,uintptr_t expected,std::string& e){uintptr_t actual=0;return at(r,p,0,actual,e)&&(actual==r.image+expected||fail(e,"Management actual native class differs required="+std::to_string(expected)));}
bool text(Runtime& r,uintptr_t string,std::string& out,size_t limit,std::string& e){
    uintptr_t bytes=0;size_t length=0;if(!at(r,string,0,bytes,e)||!at(r,string,8,length,e))return false;
    if(!bytes||length>limit||bytes>UINTPTR_MAX-length)return fail(e,"Management GNU string extent invalid");out.resize(length);
    if(length&&!r.memory.copy(bytes,out.data(),length,e))return false;char end=1;
    return at(r,bytes,length,end,e)&&(!end&&out.find('\0')==std::string::npos||fail(e,"Management GNU string terminator differs"));
}
bool loan_rows(Runtime& r,Local& local,a::ManagementState& state,std::string& e){
    uintptr_t analytics=0;if(!at(r,r.image,0x13eb280,analytics,e)||!ap(r,analytics,0x16e3750,e))return false;
    int32_t eligibility=0;if(!at(r,analytics,0x44,eligibility,e))return false;
    for(bool offer:{false,true}){
        uintptr_t data=0;int32_t count=0,capacity=0;size_t base=offer?0xc0:0x90;
        if(!at(r,local.pin.business,base+8,data,e)||!at(r,local.pin.business,base+0x10,count,e)||!at(r,local.pin.business,base+0x14,capacity,e))return false;
        if(count<0||count>1024||capacity<count||capacity>1000000||(!data&&count))return fail(e,"Management actual Loan/Offer array invalid");
        std::set<uintptr_t> owners;std::set<std::string> keys;
        for(int32_t i=0;i<count;++i){uintptr_t owner=0;if(!at(r,data,size_t(i)*8,owner,e)||!ap(r,owner,offer?0x16e5710:0x1749c80,e))return false;
            if(!owners.insert(owner).second)return fail(e,"Management Loan/Offer native owner duplicated");(offer?local.offer_rows:local.loan_rows).push_back(owner);
            a::ManagementLoan loan;a::ManagementOffer quote;auto& names=offer?quote.text:loan.text;
            for(size_t n=0;n<3;++n)if(!text(r,owner+0x18+n*0x20,names[n],n?2048:256,e))return false;
            if(!keys.insert(names[0]).second)return fail(e,"Management Loan/Offer key duplicated");
            if(offer){for(size_t n=0;n<3;++n)if(!at(r,owner,0x78+n*4,quote.amounts[n],e))return false;
                if(!at(r,owner,0x84,quote.eligibility,e))return false;quote.available=eligibility>=quote.eligibility;state.offers.push_back(std::move(quote));}
            else {for(size_t n=0;n<4;++n)if(!at(r,owner,0x78+n*4,loan.amounts[n],e))return false;state.loans.push_back(std::move(loan));}
        }
    }
    return true;
}
struct MarketingMemory:subscriber_lifecycle::Memory {
    Runtime& runtime;explicit MarketingMemory(Runtime& r):runtime(r){}
    bool read(uintptr_t p,void* out,size_t size,std::string& e)override{return runtime.memory.copy(p,out,size,e);}
};
bool read_slots(Runtime& r,uintptr_t software,std::array<int32_t,3>& out,std::string& e){
    const auto collection=software+0xb8;uintptr_t data=0;int32_t count=0,capacity=0;
    if(!ap(r,software+0x98,0x178d290,e)||!ap(r,collection,0x1740a90,e)||!at(r,collection,0x140,data,e)||!at(r,collection,0x148,count,e)||!at(r,collection,0x14c,capacity,e)||count<3||count>4096||capacity<count||capacity>1000000||!data||!r.memory.copy(data,out.data(),sizeof out,e))return fail(e,e.empty()?"Management native Character max-slot array invalid":e);return true;
}
uint32_t uid_lookup(uintptr_t image,uint64_t uid,uintptr_t& result)noexcept{
    __try{result=uintptr_t(reinterpret_cast<void*(*)(uint64_t)>(image+0x481f60)(uid));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}

#include "toon_thought_lifetime.inc"
#include "building_uptime_native.inc"
bool read_services(Runtime&,const a::Context&,const a::Binding&,const a::ManagementIntent&,Local&,a::ManagementState&,std::string&);
bool read_employment(Runtime& r,Local& local,int32_t& count,std::vector<std::array<uint8_t,2>>& flags,std::string& e){
    uintptr_t data=0;int32_t size=0,capacity=0;flags.clear();
    if(!at(r,r.image,0x13eb5e0,local.lounge,e)||!ap(r,local.lounge,0x17249a0,e)||!at(r,local.lounge,0xd0,count,e)||!at(r,local.lounge,0x40,data,e)||!at(r,local.lounge,0x48,size,e)||!at(r,local.lounge,0x4c,capacity,e))return false;
    if(count<0||count>50||(size!=0&&size!=50)||capacity<size||capacity>4096||(!data&&size))return fail(e,"Management native Lounge generated pool/count bounds differ");
    local.gm_rows.resize(size);if(size&&!r.memory.copy(data,local.gm_rows.data(),size*sizeof(uintptr_t),e))return false;
    std::set<uintptr_t> unique;std::set<uint64_t> uids;local.gm_uids.clear();for(int32_t n=0;n<size;++n){const auto object=local.gm_rows[n];int32_t slot=-1;uint64_t uid=0;std::array<uint8_t,2> pair{};
        if(!unique.insert(object).second||!ap(r,object,0x16eb410,e)||!at(r,object,0x18,uid,e)||!uid||!uids.insert(uid).second||!at(r,object,0x4ac,slot,e)||slot!=n||!at(r,object,0x4c4,pair,e)||pair[0]!=uint8_t(n<count)||pair[1]>1)return fail(e,e.empty()?"Management GameMaster exact full-UID/fixed-slot owner/flags differ":e);
        uintptr_t registered=0;const auto seh=uid_lookup(r.image,uid,registered);if(seh||registered!=object)return fail(e,"Management GameMaster FindUID/current pointer differs SEH="+std::to_string(seh));flags.push_back(pair);local.gm_uids.push_back(uid);}
    return true;
}
bool validate_state(const a::ManagementState& state,std::string& e){return a::management_valid(state)||fail(e,"Management native state outside typed domain");}
bool once(Runtime& r,const a::Context& c,const a::Binding& b,Local& local,a::ManagementState& state,a::Ledger& ledger,std::string& e,const a::ManagementIntent* intent){
    state={};local={};a::Context actual;if(GetCurrentThreadId()!=r.thread||!a::selected_session().current(actual,e)||actual!=c)return fail(e,e.empty()?"Management immutable Session/Mainthread differs":e);
    live::NativePort port(c,b,nullptr);if(!port.read(local.pin,e)||local.pin.image!=r.image)return fail(e,e.empty()?"Management actual bound World/image differs":e);
    if(!at(r,r.image,0x13eb500,local.software,e)||!ap(r,local.software,0x171b7f0,e)||
       !at(r,r.image,0x13eb4f0,local.release,e)||!ap(r,local.release,0x171b270,e)||
       !at(r,r.image,0x13eb5e0,local.lounge,e)||!ap(r,local.lounge,0x17249a0,e)||
       !at(r,local.lounge,0xd0,local.lounge_count,e)||local.lounge_count<0||local.lounge_count>50||
       !at(r,local.pin.business,0x50,state.game_masters,e)||!at(r,local.release,0xb8,state.release_funds,e)||
       !at(r,local.software,0x31c,state.statistics,e)||!at(r,local.software,0x350,state.spent,e)||
       !at(r,local.software,0x344,state.purchased,e)||!at(r,local.software,0x37c,state.statistics_points,e)||
       !at(r,local.software,0x378,state.purchased_points,e)||!loan_rows(r,local,state,e))return false;
    if(!at(r,local.software,0x88,state.software_version,e)||!at(r,local.release,0x38,local.current_release,e)||!read_slots(r,local.software,state.character_slots,e)||!read_employment(r,local,state.lounge_employed,state.gm_employment,e))return false;
    state.release_present=local.current_release!=0;
    if(state.release_present&&(!ap(r,local.current_release,0x16c7650,e)||!at(r,local.current_release,0x50,state.planned_version,e)||!at(r,local.current_release,0x60,state.release_type,e)))return false;
    building_mixed_identity::opened_file::CurrentWorld world;if(!native_open_runtime::read_current_world(world,e)||world.world_epoch!=b.native_epoch||world.generation!=b.native_generation)return fail(e,e.empty()?"Management Marketing current NativeOrigin differs":e);
    MarketingMemory memory(r);marketing_authority::Snapshot marketing;
    if(!marketing_authority::read_snapshot(memory,r.image,uintptr_t(world.state),uintptr_t(world.mode),marketing,e))return false;
    local.marketing=marketing.marketing;state.marketing=marketing.values;
    for(size_t n=0;n<9;++n)if(!at(r,r.image,0x1a40bc0+n*0xd0,state.campaign_costs[n],e))return false;
    if(intent&&!read_services(r,c,b,*intent,local,state,e))return false;
    ledger=live::ledger(local.pin.values);return validate_state(state,e);
}
bool read(Runtime& r,const a::Context& c,const a::Binding& b,Local& local,a::ManagementState& state,a::Ledger& ledger,std::string& e,const a::ManagementIntent* intent=nullptr){
    Local previous;a::ManagementState before;a::Ledger money;if(!once(r,c,b,previous,before,money,e,intent)||!once(r,c,b,local,state,ledger,e,intent))return false;
    if(previous.pin!=local.pin||previous.software!=local.software||previous.release!=local.release||previous.current_release!=local.current_release||previous.lounge!=local.lounge||previous.lounge_count!=local.lounge_count||previous.marketing!=local.marketing||previous.service_uid!=local.service_uid||previous.service_building!=local.service_building||previous.service_object!=local.service_object||previous.service_rows!=local.service_rows||previous.price_manager!=local.price_manager||previous.gm_rows!=local.gm_rows||previous.gm_uids!=local.gm_uids||previous.loan_rows!=local.loan_rows||previous.offer_rows!=local.offer_rows||before!=state||money!=ledger)return fail(e,"Management native roots/state/Ledger changed during double read");e.clear();return true;
}
bool expected_money(const a::ManagementIntent& intent,const a::ManagementState& state,const a::Ledger& before,a::Ledger& after,std::string& e,bool ordered=false){
    return (ordered?a::ordered_management_ledger(intent,state,before,after):a::management_ledger(intent,state,before,after))||fail(e,"Management native payment amount/Ledger invalid");
}
std::string uuid(std::string& e){unsigned char b[16]{};auto code=BCryptGenRandom(nullptr,b,sizeof b,BCRYPT_USE_SYSTEM_PREFERRED_RNG);if(code){e="Management UUID NTSTATUS="+std::to_string(code);return {};}
    b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;char out[37];std::snprintf(out,sizeof out,"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);return out;}
void reject(Runtime& r,const std::string& e){++r.rejected;if(r.cause!=e){r.cause=e;LOG_ERROR("[Management] Rejected cause={}",e);}}
uint32_t hire_afford(uintptr_t image,uintptr_t business,bool& affordable)noexcept{__try{affordable=reinterpret_cast<bool(*)(void*,int32_t)>(image+0x55200)(reinterpret_cast<void*>(business),500);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}}
uint32_t campaign_afford(uintptr_t image,uintptr_t business,int32_t amount,bool& affordable)noexcept{__try{affordable=reinterpret_cast<bool(*)(void*,int32_t)>(image+0x55200)(reinterpret_cast<void*>(business),amount);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}}
std::string hook_cause(){
    return hooks::framework::process_backend().error();
}
bool capture(Runtime& r,void* receiver,const a::ManagementIntent& intent,uintptr_t expected_owner){
    std::string e;const auto controller=typed_action_runtime::controller_status();a::Context c;a::Binding b;bool ordered=false;
    if(!r.ready||r.replay||GetCurrentThreadId()!=r.thread||r.pending||policy_pending()||rules_pending()||intervention_pending()||!controller.value("started",false)||controller.value("locked",true)||controller.value("pending",true)||
       !a::selected_session().current(c,e)||!typed_action_runtime::network_binding_with_mode(c.snapshot_uuid,b,e,&ordered)||(ordered&&!a::ordered_management(intent))){reject(r,e.empty()?"Management normal UI requires idle bound Controller and supported mode":e);return false;}
    Local local;a::ManagementState state;a::Ledger money;
    if(!a::management_valid(intent)||!read(r,c,b,local,state,money,e,&intent)||uintptr_t(receiver)!=expected_owner||(local.service_object&&local.service_object!=uintptr_t(receiver))){reject(r,e.empty()?"Management original receiver or intent differs":e);return false;}
    if(ordered&&(intent.op==a::ManagementOp::TakeLoan||intent.op==a::ManagementOp::RepayLoan)){a::Ledger expected;if(!a::management_loan_ready(intent,state)||!a::ordered_management_ledger(intent,state,money,expected)){reject(r,"Management Loan actual offer/debt or Ledger prerequisite failed");return false;}}
    if(ordered&&intent.op==a::ManagementOp::StartCampaign){a::Ledger expected;bool affordable=false;if(!a::management_campaign_ready(intent,state)||!a::ordered_management_ledger(intent,state,money,expected)){reject(r,"Management Campaign actual selection/cost or Ledger prerequisite failed");return false;}const auto fault=campaign_afford(r.image,local.pin.business,state.campaign_costs[size_t(intent.value)]*7,affordable);if(fault||!affordable){reject(r,"Management Campaign original affordability failed SEH="+std::to_string(fault));return false;}}
    if(ordered&&intent.op==a::ManagementOp::SetServiceSync&&!a::management_service_sync_ready(intent,state)){reject(r,"Management service sync actual owner/transition prerequisite failed");return false;}
    if(ordered&&intent.op==a::ManagementOp::SetServicePrice&&!a::management_service_price_ready(intent,state)){reject(r,"Management service price actual owner/config prerequisite failed");return false;}
    if(ordered&&intent.op==a::ManagementOp::HireGameMaster){bool affordable=false;const auto fault=hire_afford(r.image,local.pin.business,affordable);if(fault||!affordable||local.lounge_count>=50){reject(r,"Management Hire original affordability/capacity failed SEH="+std::to_string(fault));return false;}}
    auto id=uuid(e);if(id.empty()){reject(r,e);return false;}r.pending=Pending{c,b,intent,id,ordered};++r.captures;return true;
}
#include "management_service_price_runtime.inc"
#include "management_services.inc"
void gm(bool hire,void* receiver,uintptr_t caller){auto* r=published.load(std::memory_order_acquire);const auto original=hire?r->hire:r->fire;
    if(r->replay||!net::session_wire::connected()||caller!=r->image+(hire?0x6f1af7:0x6f1a90)){original(receiver);return;}
    if(hire&&typed_action_runtime::controller_status().value("ordered",false)){reject(*r,"Ordered Management Hire requires before-payment UI capture");return;}
    uintptr_t business=0;std::string e;if(!at(*r,r->image,0x13eb220,business,e)){reject(*r,e);return;}
    a::ManagementIntent intent;intent.op=hire?a::ManagementOp::HireGameMaster:a::ManagementOp::FireGameMaster;capture(*r,receiver,intent,business);
}
void hire_entry(void* receiver){gm(true,receiver,uintptr_t(_ReturnAddress()));}
void fire_entry(void* receiver){gm(false,receiver,uintptr_t(_ReturnAddress()));}
bool funds_entry(void* receiver,int32_t amount){auto* r=published.load(std::memory_order_acquire);
    if(r->replay||!net::session_wire::connected()||uintptr_t(_ReturnAddress())!=r->image+0x7a5d50)return r->funds(receiver,amount);
    uintptr_t owner=0;std::string e;if(!at(*r,r->image,0x13eb4f0,owner,e)){reject(*r,e);return false;}
    a::ManagementIntent intent;intent.op=a::ManagementOp::AllocateReleaseFunds;intent.value=amount;return capture(*r,receiver,intent,owner);
}
void statistics_entry(void* receiver){auto* r=published.load(std::memory_order_acquire);
    if(r->replay||!net::session_wire::connected()){r->statistics(receiver);return;}
    std::string e;if(!ap(*r,uintptr_t(receiver),0x171bb40,e)){reject(*r,e);return;}
    a::ManagementIntent intent;intent.op=a::ManagementOp::SpendStatistics;
    if(!at(*r,uintptr_t(receiver),0x34c,intent.statistics,e)||!capture(*r,receiver,intent,uintptr_t(receiver))){if(!e.empty())reject(*r,e);return;}
    // Apply normally consumes these UI allocations. The ordered action owns only
    // the Software effect, while the source view consumes its captured input once.
    std::array<int32_t,10> current{};if(!at(*r,uintptr_t(receiver),0x34c,current,e)||current!=intent.statistics){reject(*r,e.empty()?"Management Statistics view changed before input consumption":e);r->pending.reset();return;}
    SIZE_T written=0;std::array<int32_t,10> clear{};
    if(!WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(uintptr_t(receiver)+0x34c),clear.data(),sizeof clear,&written)||written!=sizeof clear){reject(*r,"Management Statistics UI input consumption failed; no automatic replay");r->pending.reset();}
}
uint32_t campaign_command(uintptr_t image,void* record,bool& matches)noexcept{
    __try{matches=reinterpret_cast<bool(*)(const void*,const char*)>(image+0x111f720)(record,"StartAdCampaign");return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t hire_command(uintptr_t image,void* record,bool& matches)noexcept{
    __try{matches=reinterpret_cast<bool(*)(const void*,const char*)>(image+0x111f720)(record,"Hire");return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
bool gm_window_entry(void* receiver,void* record){auto* r=published.load(std::memory_order_acquire);
    if(r->replay||!net::session_wire::connected()||!typed_action_runtime::controller_status().value("ordered",false))return r->gm_window(receiver,record);
    bool matches=false;const auto fault=hire_command(r->image,record,matches);if(fault){reject(*r,"Management GM command SEH="+std::to_string(fault));return true;}if(!matches)return r->gm_window(receiver,record);
    std::string e;uintptr_t business=0;if(!ap(*r,uintptr_t(receiver),0x1732a70,e)||!at(*r,r->image,0x13eb220,business,e)){reject(*r,e.empty()?"Management GM original window or Business differs":e);return true;}
    a::ManagementIntent intent;intent.op=a::ManagementOp::HireGameMaster;capture(*r,reinterpret_cast<void*>(business),intent,business);return true;
}
uint32_t campaign_type(uintptr_t image,uintptr_t choice,int32_t& type)noexcept{
    __try{const auto value=reinterpret_cast<void*(*)(void*)>(image+0x6b24b0)(reinterpret_cast<void*>(choice));type=reinterpret_cast<int32_t(*)(void*)>(image+0x51c810)(value);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t campaign_value_type(uintptr_t image,uintptr_t value,int32_t& type)noexcept{
    __try{type=reinterpret_cast<int32_t(*)(const void*)>(image+0x51c810)(reinterpret_cast<const void*>(value));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t campaign_select_original(uintptr_t image,uintptr_t choice,uintptr_t value)noexcept{
    __try{reinterpret_cast<void(*)(void*,const void*)>(image+0xb29470)(reinterpret_cast<void*>(choice),reinterpret_cast<const void*>(value));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t campaign_selection_id(uintptr_t image,uintptr_t choice,int32_t& id)noexcept{
    __try{id=reinterpret_cast<int32_t(*)(void*)>(image+0x6b0e40)(reinterpret_cast<void*>(choice));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
bool overview_entry(void* receiver,void* record){auto* r=published.load(std::memory_order_acquire);
    if(r->replay||!net::session_wire::connected())return r->overview(receiver,record);
    bool matches=false;const auto command_error=campaign_command(r->image,record,matches);
    if(command_error){reject(*r,"Management Overview command SEH="+std::to_string(command_error));return true;}
    if(!matches)return r->overview(receiver,record);
    std::string e;uintptr_t choice=0;if(!ap(*r,uintptr_t(receiver),0x171a670,e)||!at(*r,uintptr_t(receiver),0x5c8,choice,e)||!choice){reject(*r,e.empty()?"Management original advertisement selector absent":e);return true;}
    a::ManagementIntent intent;intent.op=a::ManagementOp::StartCampaign;const auto fault=campaign_type(r->image,choice,intent.value);
    if(fault){reject(*r,"Management original advertisement type read SEH="+std::to_string(fault));return true;}
    capture(*r,receiver,intent,uintptr_t(receiver));return true;
}
void toggle_release_entry(void* receiver){auto* r=published.load(std::memory_order_acquire);const auto caller=uintptr_t(_ReturnAddress());
    if(r->replay||!net::session_wire::connected()||(caller!=r->image+0x7a3da3&&caller!=r->image+0x807f01)){r->toggle_release(receiver);return;}
    std::string e;uintptr_t manager=0,release=0;if(!at(*r,r->image,0x13eb4f0,manager,e)||!at(*r,manager,0x38,release,e)||!release){reject(*r,e.empty()?"Management original current release absent":e);return;}
    a::ManagementIntent intent;intent.op=a::ManagementOp::ToggleReleaseKind;capture(*r,receiver,intent,release);
}
bool purchase_statistic_entry(void* receiver,int32_t ordinal){auto* r=published.load(std::memory_order_acquire);
    bool project_handled=false;const bool project_allowed=general_project_runtime::original_route(0x2e1a80,receiver,ordinal,project_handled);
    if(project_handled)return project_allowed?r->purchase_statistic(receiver,ordinal):false;
    if(r->replay||!net::session_wire::connected())return r->purchase_statistic(receiver,ordinal);
    const auto controller=typed_action_runtime::controller_status();
    if(!controller.value("started",false)||uintptr_t(_ReturnAddress())!=r->image+0x6cf222)return r->purchase_statistic(receiver,ordinal);
    reject(*r,"Statistics project reached Pay without its before-effect Development UI capture");return false;
}
struct Call {Runtime* runtime=nullptr;a::ManagementIntent intent;Local local;bool accepted=false,returned=false,price_constructed=false,price_cleaned=false;alignas(8) unsigned char price[0x20]{};};
bool pay_hire(Runtime& r,void* business){return reinterpret_cast<bool(*)(void*,int32_t,int32_t)>(r.image+0x55280)(business,500,10);}
bool loan_original(Runtime& r,bool repay,void* business,const void* key){return reinterpret_cast<bool(*)(void*,const void*)>(r.image+(repay?0x57b20:0x55aa0))(business,key);}
bool campaign_original(Runtime& r,const Local& local,int32_t type){const auto daily=reinterpret_cast<int32_t(*)(int32_t)>(r.image+0x51c750)(type);return daily>=0&&daily<=INT32_MAX/7&&reinterpret_cast<bool(*)(void*,int32_t)>(r.image+0x522960)(reinterpret_cast<void*>(local.marketing),type)&&reinterpret_cast<bool(*)(void*,int32_t,int32_t)>(r.image+0x55280)(reinterpret_cast<void*>(local.pin.business),daily*7,17)&&reinterpret_cast<bool(*)(void*,int32_t,int32_t)>(r.image+0x5229c0)(reinterpret_cast<void*>(local.marketing),type,7);}
void price_construct(Runtime& r,void* value,int32_t currency,int32_t amount){reinterpret_cast<void(*)(void*,int32_t,int32_t)>(r.image+0x875f80)(value,currency,amount);}
void price_destroy(Runtime& r,void* value){reinterpret_cast<void(*)(void*)>(r.image+0x8a6b50)(value);}
uint32_t original(Call& c){uint32_t seh=0;auto& r=*c.runtime;__try{
    switch(c.intent.op){
    case a::ManagementOp::HireGameMaster:if(!a::tick_commands::authority::active()||pay_hire(r,reinterpret_cast<void*>(c.local.pin.business))){r.hire(reinterpret_cast<void*>(c.local.pin.business));c.accepted=true;}break;
    case a::ManagementOp::FireGameMaster:r.fire(reinterpret_cast<void*>(c.local.pin.business));c.accepted=true;break;
    case a::ManagementOp::AllocateReleaseFunds:c.accepted=r.funds(reinterpret_cast<void*>(c.local.release),c.intent.value);break;
    case a::ManagementOp::SpendStatistics:for(int32_t n=0;n<10;++n)reinterpret_cast<void(*)(void*,int32_t,int32_t)>(r.image+0x2e00b0)(reinterpret_cast<void*>(c.local.software),n,c.intent.statistics[n]);c.accepted=true;break;
    case a::ManagementOp::TakeLoan:case a::ManagementOp::RepayLoan:{
        const struct {const char* data;size_t length;unsigned char rest[16];} key{c.intent.key.data(),c.intent.key.size(),{}};
        c.accepted=loan_original(r,c.intent.op==a::ManagementOp::RepayLoan,reinterpret_cast<void*>(c.local.pin.business),&key);break;
    }
    case a::ManagementOp::StartCampaign:c.accepted=campaign_original(r,c.local,c.intent.value);break;
    case a::ManagementOp::ToggleReleaseKind:r.toggle_release(reinterpret_cast<void*>(c.local.current_release));c.accepted=true;break;
    case a::ManagementOp::SetServicePrice:
        price_construct(r,c.price,c.intent.currency,c.intent.value);c.price_constructed=true;
        r.service_price(reinterpret_cast<void*>(c.local.service_object),c.price);c.accepted=true;break;
    case a::ManagementOp::SetServiceSync:r.service_sync(reinterpret_cast<void*>(c.local.service_object),c.intent.value!=0);c.accepted=true;break;
    case a::ManagementOp::PurchaseStatistic:c.accepted=r.purchase_statistic(reinterpret_cast<void*>(c.local.software),c.intent.value);break;
    }c.returned=true;
    }__except(EXCEPTION_EXECUTE_HANDLER){seh=GetExceptionCode();}
    if(c.price_constructed){__try{price_destroy(r,c.price);c.price_cleaned=true;}__except(EXCEPTION_EXECUTE_HANDLER){if(!seh)seh=GetExceptionCode();}}
    return seh;
}
#include "gm_ticket_hooks.inc"
}
bool capture_loan(bool repay,void* receiver,const void* key,uintptr_t caller,bool& accepted){
    auto* r=published.load(std::memory_order_acquire);if(!r||r->replay||!net::session_wire::connected()||caller!=r->image+(repay?0x73af5d:0x73af13))return false;
    std::string e;uintptr_t owner=0;a::ManagementIntent intent;intent.op=repay?a::ManagementOp::RepayLoan:a::ManagementOp::TakeLoan;
    accepted=false;if(!at(*r,r->image,0x13eb220,owner,e)||!text(*r,uintptr_t(key),intent.key,256,e)){reject(*r,e);return true;}
    accepted=capture(*r,receiver,intent,owner);return true;
}
bool enable(std::string& e){
    auto* r=published.load(std::memory_order_acquire);if(!r){r=new Runtime;published.store(r,std::memory_order_release);}
    if(GetCurrentThreadId()!=r->thread)return fail(e,"Management hook requires bound Mainthread");if(r->ready){e.clear();return true;}
    if(r->attempted)return fail(e,"Management hook installation failed earlier; no retry: "+r->install_cause);r->attempted=true;
    struct Keep {Runtime& r;std::string& e;~Keep(){if(!e.empty())r.install_cause=e;}} keep{*r,e};
    uint32_t thread=0;std::string sha;if(!native::read_resolver_receipt(r->image,thread,sha,e)||thread!=r->thread||sha!="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb")return fail(e,"Management exact EXE/Mainthread differs: "+e);
    std::vector<unsigned char> lookup_body(176);if(!r->memory.copy(r->image+0x481f60,lookup_body.data(),lookup_body.size(),e))return fail(e,e);
    if(!mt2mp::hooks::framework::verify_original_hash(r->image+0x481f60,lookup_body.data(),lookup_body.size(),"d2c2be1bb3209723b1b5fe48ad4aaf8bb1c8676b35caaa63b000f5b298e090af",e))return fail(e,"Management original FindUID body differs: "+e);
    std::vector<unsigned char> afford_body(32);if(!r->memory.copy(r->image+0x55200,afford_body.data(),afford_body.size(),e)||mt2mp::sha256(afford_body)!="f743600a807eb2caf8a0e9f7bed2dae3fa941212661a1bd6505b313b2300c040")return fail(e,e.empty()?"Management original affordability body differs":e);
    struct Hook {uintptr_t rva;size_t size;const char* sha;void* entry;void** original;};
    const Hook hooks[]{
        {0x56e40,304,"c5b44c3816ea9a57c45fbcd369e872a97344d90edb3694a7a7975fd7e85e3a51",reinterpret_cast<void*>(&hire_entry),reinterpret_cast<void**>(&r->hire)},
        {0x56f70,304,"341f7769a454e4f667585a23a9c30a267e68646f80f88e43e33aa856258382cb",reinterpret_cast<void*>(&fire_entry),reinterpret_cast<void**>(&r->fire)},
        {0x6f1a10,624,"200b4dc37700b313069f52dc1541dceb36f34daf6808804ea8cc5764b3bbcec6",reinterpret_cast<void*>(&gm_window_entry),reinterpret_cast<void**>(&r->gm_window)},
        {0x4f2740,128,"e51e77374b75b3a17ba6f2858006f9b42d27a09ab3208afd19d551a5bda006c3",reinterpret_cast<void*>(&funds_entry),reinterpret_cast<void**>(&r->funds)},
        {0x7dad60,1024,"4ff76cd3c613a1d2baf1963ed81f464d19e917a7b6771bd662336becb2dc5f61",reinterpret_cast<void*>(&statistics_entry),reinterpret_cast<void**>(&r->statistics)},
        {0x773860,1296,"066f3c6e942a539d9737fe7cc2ce5397e96b944d151ae1646a6d2624e70946d3",reinterpret_cast<void*>(&overview_entry),reinterpret_cast<void**>(&r->overview)},
        {0x4e4cf0,208,"56173936120b308354ec56fc03eca6fceff126431cee86b9cd8928563433770a",reinterpret_cast<void*>(&toggle_release_entry),reinterpret_cast<void**>(&r->toggle_release)},
        {0x247e80,176,"513c63d4012882696f0158796185cbbfe0dc2d8ca2a3188ba84321d591e1b75e",reinterpret_cast<void*>(&service_price_entry),reinterpret_cast<void**>(&r->service_price)},
        {0x247f30,128,"67332d01603728f50056a6163c40da65b7cf9af94af6249f69a544cb8dc86dea",reinterpret_cast<void*>(&service_sync_entry),reinterpret_cast<void**>(&r->service_sync)},
        {0x2e1a80,144,"48660869b4e82c0650efae7a0aea9f0b31d3697377bc57c4e7c6cafd3c8c14f6",reinterpret_cast<void*>(&purchase_statistic_entry),reinterpret_cast<void**>(&r->purchase_statistic)}};
    for(const auto& h:hooks){std::vector<unsigned char> body(h.size);if(!r->memory.copy(r->image+h.rva,body.data(),body.size(),e)||mt2mp::sha256(body)!=h.sha)return fail(e,e.empty()?"Management original body differs RVA="+std::to_string(h.rva):e);}
    for(const auto& h:hooks){const auto created=MH_CreateHook(reinterpret_cast<void*>(r->image+h.rva),h.entry,h.original);if(created!=MH_OK||!*h.original)return fail(e,"Management hook create failed RVA="+std::to_string(h.rva)+" status="+std::to_string(created)+" original="+hook_cause());
        const auto enabled=MH_EnableHook(reinterpret_cast<void*>(r->image+h.rva));if(enabled!=MH_OK)return fail(e,"Management hook enable failed RVA="+std::to_string(h.rva)+" status="+std::to_string(enabled)+" original="+hook_cause());}
    if(!gm_enable(*r,e)||!policy_enable(*r,e)||!rules_enable(*r,e)||!intervention_enable(*r,e)||!interventions::actors::live::enable(e)||!control_input::runtime::enable(e)||!thought_native::enable(*r,e)||!uptime_native::enable(*r,e))return false;r->ready=true;e.clear();return true;
}
namespace {
struct GmFixtureCall {bool constructed=false,label=false,attempted=false,returned=false,accepted=false,cleaned=false;uint32_t exception=0,cleanup_exception=0;};
void gm_fixture_call(uintptr_t image,uintptr_t window,const char* command,GmFixtureCall& out)noexcept{
    initial_release::Record record{};__try{reinterpret_cast<initial_release::RecordCtor>(image+0x970590)(&record,command);out.constructed=true;out.label=reinterpret_cast<initial_release::RecordEquals>(image+0x111f720)(&record,command);if(out.label){out.attempted=true;out.accepted=reinterpret_cast<Ui>(image+0x6f1a10)(reinterpret_cast<void*>(window),&record);out.returned=true;}}__except(EXCEPTION_EXECUTE_HANDLER){out.exception=GetExceptionCode();}
    if(out.constructed){__try{reinterpret_cast<initial_release::RecordDtor>(image+0x9708c0)(&record);out.cleaned=true;}__except(EXCEPTION_EXECUTE_HANDLER){out.cleanup_exception=GetExceptionCode();}}
}
bool gm_fixture_sample(Runtime& r,const a::Context& c,const a::Binding& b,Local& local,a::ManagementState& state,a::Ledger& ledger,uintptr_t& rng,std::array<uint64_t,4>& random,std::string& e){
    if(!read(r,c,b,local,state,ledger,e)||!at(r,r.image,0x1650830,rng,e)||!at(r,rng,0,random,e))return false;return true;
}
bool gm_fixture_window(Runtime& r,uintptr_t& target,bool visible,std::string& e){
    uintptr_t data=0;int32_t count=0,capacity=0;if(!at(r,r.image,0x1a43478,data,e)||!at(r,r.image,0x1a43480,count,e)||!at(r,r.image,0x1a43484,capacity,e))return false;
    if(count<0||count>1024||capacity<count||capacity>65536||(!data&&capacity))return fail(e,"GM UI registry extent invalid");std::vector<uintptr_t> windows(count);if(count&&!r.memory.copy(data,windows.data(),windows.size()*sizeof(uintptr_t),e))return false;
    target=0;for(auto window:windows){uintptr_t klass=0;if(!at(r,window,0,klass,e))return false;if(klass!=r.image+0x1732a70)continue;std::string name;uintptr_t logic=1;uint8_t shown=0;if(!text(r,window+0x1b0,name,256,e)||!at(r,window,0x318,logic,e)||!at(r,window,0x45f,shown,e))return false;if(name!="gm_management"||logic||shown>1||(visible&&!shown))continue;if(target)return fail(e,"GM UI registry has multiple matching windows");target=window;}
    return target!=0||fail(e,"GM UI registry requires one actual matching window");
}
}
bool gm_ui_fixture(const nlohmann::json& args,nlohmann::json& out,std::string& e){
    out={{"read_only",false},{"execution_ack",false},{"ui_attempted",false},{"captured",false},{"unknown",false}};auto* r=published.load(std::memory_order_acquire);std::string token;bool attempted=false;
    try{
        if(!r||!r->ready||GetCurrentThreadId()!=r->thread||!mt2mp::lab::unlocked())return fail(e,"GM UI fixture requires owned ready local-test Mainthread");
        bool inside=false;if(!typed_action_runtime::original_go_admission(inside,e)||!inside)return fail(e,e.empty()?"GM UI fixture requires actual original Go scope":e);
        a::Context c;a::Binding b;bool ordered=false;if(!a::selected_session().current(c,e)||!typed_action_runtime::network_binding_with_mode(c.snapshot_uuid,b,e,&ordered)||!ordered||Config::instance().is_host!=(c.role==a::Role::Host))return fail(e,e.empty()?"GM UI fixture requires actual ordered role and idle binding":e);
        building_mixed_identity::opened_file::CurrentWorld world;if(!native_open_runtime::read_current_world(world,e)||world.uuid!=c.snapshot_uuid||world.world_epoch!=b.native_epoch||world.generation!=b.native_generation)return fail(e,e.empty()?"GM UI actual Origin/Binding differs":e);
        Local local,after_local;a::ManagementState before,after;a::Ledger money,after_money;uintptr_t rng=0,after_rng=0;std::array<uint64_t,4> random{},after_random{};if(!gm_fixture_sample(*r,c,b,local,before,money,rng,random,e))return false;
        if(args.is_object()&&args.size()==1&&args.value("command",std::string{})=="Read"){out={{"read_only",true},{"snapshot_uuid",c.snapshot_uuid},{"session",c.session},{"local_peer",c.local_peer},{"epoch",b.native_epoch},{"generation",b.native_generation},{"state",a::management_state_observation(before)},{"ledger",a::management_ledger_observation(money)},{"gm_uids",local.gm_uids},{"random",random}};e.clear();return true;}
        if(!args.is_object()||args.size()!=6||!args.contains("command")||!args.at("command").is_string()||!args.contains("token")||!args.at("token").is_string()||!args.contains("snapshot_uuid")||!args.at("snapshot_uuid").is_string()||!args.contains("epoch")||!args.at("epoch").is_number_unsigned()||!args.contains("generation")||!args.at("generation").is_number_unsigned()||!args.contains("expected_count")||!args.at("expected_count").is_number_integer())return fail(e,"GM UI fixture requires exact six typed fields");
        const auto command=args.at("command").get<std::string>();token=args.at("token").get<std::string>();if((command!="Show"&&command!="Hire"&&command!="Fire")||!monster_target_key::uuid(token)||!monster_target_key::uuid(args.at("snapshot_uuid").get<std::string>()))return fail(e,"GM UI command or UUID invalid");
        if(r->gm_ui_proofs.contains(token)){out=r->gm_ui_proofs.at(token);return fail(e,"GM UI token consumed; no replay");}if(r->gm_ui_locked)return fail(e,r->gm_ui_cause);if(r->gm_ui_proofs.size()>=64||r->pending||policy_pending()||rules_pending()||intervention_pending()||control_input::runtime::pending()||r->replay)return fail(e,"GM UI fixture requires empty pending owners");
        if(args.at("snapshot_uuid").get<std::string>()!=c.snapshot_uuid||args.at("epoch").get<uint64_t>()!=b.native_epoch||args.at("generation").get<uint64_t>()!=b.native_generation||args.at("expected_count").get<int32_t>()!=before.game_masters)return fail(e,"GM UI actual identity or count differs");
        uintptr_t target=0;if(!gm_fixture_window(*r,target,command!="Show",e))return false;if(command=="Show"&&!hud_time_runtime::verify_window_show_hook(r->image+0x827210,e))return false;
        if(command!="Show")for(const auto& guard:initial_release::bytes::guards)if(guard.rva==0x970590||guard.rva==0x9708c0||guard.rva==0x111f720){std::vector<unsigned char> bytes(guard.size);if(!r->memory.copy(r->image+guard.rva,bytes.data(),bytes.size(),e)||std::memcmp(bytes.data(),guard.data,guard.size))return fail(e,e.empty()?"GM UI original record body differs":e);}
        const auto captures=r->captures;out["token"]=token;out["command"]=command;out["unknown"]=true;r->gm_ui_proofs.emplace(token,out);r->gm_ui_locked=true;r->gm_ui_cause="GM UI original call unconfirmed; no replay";out["ui_attempted"]=true;r->gm_ui_proofs[token]=out;attempted=true;
        bool ok=false;if(command=="Show"){const auto fault=developer_staff::original_show(r->image,target);out["exception"]=fault;out["ui_returned"]=fault==0;uintptr_t shown=0;ok=!fault&&gm_fixture_window(*r,shown,true,e)&&shown==target&&!r->pending;out["shown"]=ok;}
        else{GmFixtureCall call;gm_fixture_call(r->image,target,command.c_str(),call);out["record_constructed"]=call.constructed;out["record_confirmed"]=call.label;out["callback_attempted"]=call.attempted;out["ui_returned"]=call.returned;out["ui_accepted"]=call.accepted;out["record_cleanup_confirmed"]=call.cleaned;out["exception"]=call.exception;out["cleanup_exception"]=call.cleanup_exception;const auto op=command=="Hire"?a::ManagementOp::HireGameMaster:a::ManagementOp::FireGameMaster;ok=call.constructed&&call.label&&call.attempted&&call.returned&&call.accepted&&call.cleaned&&!call.exception&&!call.cleanup_exception&&r->captures==captures+1&&r->pending&&r->pending->ordered&&r->pending->context==c&&r->pending->binding==b&&r->pending->intent.op==op;if(ok){out["captured"]=true;out["action_uuid"]=r->pending->id;}}
        std::string read_error;uintptr_t retained=0;a::Context after_context;a::Binding after_binding;bool after_ordered=false;if(!gm_fixture_sample(*r,c,b,after_local,after,after_money,after_rng,after_random,read_error)||!a::selected_session().current(after_context,read_error)||after_context!=c||!typed_action_runtime::network_binding_with_mode(c.snapshot_uuid,after_binding,read_error,&after_ordered)||after_binding!=b||!after_ordered||!gm_fixture_window(*r,retained,true,read_error)||retained!=target||after_local.pin!=local.pin||after_local.software!=local.software||after_local.release!=local.release||after_local.current_release!=local.current_release||after_local.lounge!=local.lounge||after_local.marketing!=local.marketing||after_local.gm_rows!=local.gm_rows||after_local.gm_uids!=local.gm_uids||after_local.loan_rows!=local.loan_rows||after_local.offer_rows!=local.offer_rows||after_local.lounge_count!=local.lounge_count||after!=before||after_money!=money||after_rng!=rng||after_random!=random){ok=false;if(read_error.empty())read_error="GM UI changed gameplay/RNG/owners/Ledger before ordering";}
        if(!ok){if(!read_error.empty())e=read_error;else if(e.empty())e="GM UI original Show/callback capture unconfirmed";r->gm_ui_cause=e;out["cause"]=e;r->gm_ui_proofs[token]=out;return false;}out["unknown"]=false;r->gm_ui_proofs[token]=out;r->gm_ui_locked=false;r->gm_ui_cause.clear();e.clear();return true;
    }catch(const std::exception& ex){e=std::string("GM UI fixture exception: ")+ex.what();}catch(...){e="GM UI fixture nonstandard exception";}
    out["ui_attempted"]=attempted;if(r&&r->gm_ui_proofs.contains(token)){r->gm_ui_locked=true;r->gm_ui_cause=e;out["cause"]=e;r->gm_ui_proofs[token]=out;}return false;
}
#include "management_loan_ui.inc"
#include "management_campaign_ui.inc"
#include "management_service_ui.inc"
#include "management_service_price_ui.inc"
bool pending_ui(){auto* r=published.load(std::memory_order_acquire);return r&&(r->pending.has_value()||policy_pending()||rules_pending()||intervention_pending()||control_input::runtime::pending()||r->replay);}
bool ordered_pending(const a::Context& c,const a::Binding& b,int32_t amount,std::string& id){auto* r=published.load(std::memory_order_acquire);if(!r||GetCurrentThreadId()!=r->thread||r->replay||!r->pending)return false;const auto& p=*r->pending;if(!p.ordered||p.context!=c||p.binding!=b||!a::ordered_management(p.intent)||p.intent.value!=amount)return false;id=p.id;return !id.empty();}
bool retire_lobby(std::string& e){
    auto* r=published.load(std::memory_order_acquire);if(!r){e.clear();return true;}
    native::WorldStatus world;if(GetCurrentThreadId()!=r->thread||!native::read_world_status(world,e))return fail(e,e.empty()?"Management lobby retirement requires Mainthread":e);
    if(world.active_mode_index!=2||world.title_transition_pending||world.saves_in_progress>0||r->replay)return fail(e,"Management lobby retirement requires actual idle Title and no replay");
    if(!control_input::runtime::retire_lobby(e))return false;
    intervention_reset();rules_reset();policy_reset();r->pending.reset();r->operations.clear();r->cause.clear();r->gm_ui_proofs.clear();r->gm_ui_locked=false;r->gm_ui_cause.clear();r->loan_ui_proofs.clear();r->loan_ui_locked=false;r->loan_ui_cause.clear();r->campaign_ui_proofs.clear();r->campaign_ui_locked=false;r->campaign_ui_cause.clear();r->service_ui_proofs.clear();r->service_ui_locked=false;r->service_ui_cause.clear();r->gm_client=false;r->gm_suspended=true;r->gm_failed=false;r->gm_cause.clear();r->gm_context.reset();r->gm_binding.reset();r->gm_root=0;e.clear();return true;
}
void tick_rules_pending(){auto* r=published.load(std::memory_order_acquire);if(r)rules_tick(*r);}
void tick_policy_pending(){auto* r=published.load(std::memory_order_acquire);if(r)policy_tick(*r);}
void tick_pending(){auto* r=published.load(std::memory_order_acquire);if(!r||!r->pending)return;const auto pending=*r->pending;r->pending.reset();std::string e;
    a::Context c;a::Binding b;bool ordered=false;if(!a::selected_session().current(c,e)||c!=pending.context||!typed_action_runtime::network_binding_with_mode(c.snapshot_uuid,b,e,&ordered)||b!=pending.binding||ordered!=pending.ordered||(ordered&&!a::ordered_management(pending.intent))||!typed_action_runtime::submit_management(pending.id,pending.intent,e)){reject(*r,e.empty()?"Management captured native binding changed":e);return;}++r->submitted;
}
void tick(){auto* r=published.load(std::memory_order_acquire);if(!r)return;control_input::runtime::tick();intervention_tick(*r);rules_tick(*r);policy_tick(*r);tick_pending();}
a::Outcome perform(const a::Binding& binding,const a::Request& request,const a::Evidence* host,std::string& e){
    if(request.action==a::Action::Intervention)return interventions::control_command(request.intervention.command)?control_input::runtime::perform(binding,request,host,e):intervention_perform(binding,request,host,e);
    if(request.action==a::Action::GameRules)return rules_perform(binding,request,host,e);
    if(request.action==a::Action::GmPolicy)return policy_perform(binding,request,host,e);
    auto* r=published.load(std::memory_order_acquire);if(!r||!r->ready||request.action!=a::Action::ManagementCommand||!a::management_valid(request.management)){e="Management runtime/action unavailable";return a::Outcome::RejectedNoEffect;}
    if(r->operations.contains(request.action_uuid)){e="Management token already attempted; no replay";return a::Outcome::Unknown;}
    if(r->operations.size()>=a::history_limit){auto oldest=r->operations.end();for(auto it=r->operations.begin();it!=r->operations.end();++it)
        if(it->second.retired&&(oldest==r->operations.end()||it->second.request.host_revision<oldest->second.request.host_revision))oldest=it;
        if(oldest==r->operations.end()){e="Management retained unretired original capacity reached";return a::Outcome::RejectedNoEffect;}r->operations.erase(oldest);}
    const auto controller=typed_action_runtime::controller_status();a::Context c;const bool ordered=a::tick_commands::authority::active();
    if(!controller.value("pending",false)||controller.value("action_uuid",std::string{})!=request.action_uuid||!a::selected_session().current(c,e)||c.snapshot_uuid!=request.snapshot_uuid||
       (ordered?(!a::ordered_management(request.management)||host||Config::instance().is_host!=(c.role==a::Role::Host)||!a::tick_commands::authority::matches(c,binding,request,e)):(controller.value("ordered",false)||(c.role==a::Role::Client)!=(host!=nullptr)))){if(e.empty())e="Management requires exact pending Controller/role/snapshot/authority";return a::Outcome::RejectedNoEffect;}
    Local local;a::ManagementState state;a::Ledger money,expected;
    if(!read(*r,c,binding,local,state,money,e,&request.management)||!expected_money(request.management,state,money,expected,e,ordered))return a::Outcome::RejectedNoEffect;
    if(ordered&&request.management.op==a::ManagementOp::SetServicePrice){
        if(!state.services||!state.services->price||!local.price_graph){e="Management ServicePrice complete graph/RNG evidence absent";return a::Outcome::RejectedNoEffect;}
        if(!a::management_service_price_ready(request.management,state)){e="Management ServicePrice actual owner/config prerequisite failed";return a::Outcome::RejectedNoEffect;}
        std::vector<std::string> possible_configs;for(const auto& source:local.price_graph->source_buildings)for(const auto& row:source.services.rows)if(row.flags[0]&&!row.destination.empty()&&!row.config_key.empty())possible_configs.push_back(row.config_key);
        if(!a::service_price_wire_fits(request,state,money,possible_configs,e))return a::Outcome::RejectedNoEffect;
    }
    if(ordered&&request.management.op==a::ManagementOp::StartCampaign){bool affordable=false;if(!a::management_campaign_ready(request.management,state)){e="Management Campaign actual selection/cost/capacity prerequisite failed";return a::Outcome::RejectedNoEffect;}const auto fault=campaign_afford(r->image,local.pin.business,state.campaign_costs[size_t(request.management.value)]*7,affordable);if(fault||!affordable){e="Management Campaign original affordability failed SEH="+std::to_string(fault);return a::Outcome::RejectedNoEffect;}}
    if(ordered&&request.management.op==a::ManagementOp::SetServiceSync&&!a::management_service_sync_ready(request.management,state)){e="Management service sync actual owner/transition prerequisite failed";return a::Outcome::RejectedNoEffect;}
    if(ordered&&(request.management.op==a::ManagementOp::TakeLoan||request.management.op==a::ManagementOp::RepayLoan)&&!a::management_loan_ready(request.management,state)){e="Management Loan actual offer/debt prerequisite failed";return a::Outcome::RejectedNoEffect;}
    if(ordered&&((request.management.op==a::ManagementOp::HireGameMaster&&state.game_masters>=50)||(request.management.op==a::ManagementOp::FireGameMaster&&state.game_masters<=0))){e="Management GM desired count outside native domain";return a::Outcome::RejectedNoEffect;}
    if(ordered&&request.management.op==a::ManagementOp::HireGameMaster){bool affordable=false;const auto fault=hire_afford(r->image,local.pin.business,affordable);if(fault||!affordable){e="Management Hire original affordability failed SEH="+std::to_string(fault);return a::Outcome::RejectedNoEffect;}}
    if(a::management_transition(request.management,state,state)){e="Management requested native values are unchanged";return a::Outcome::RejectedNoEffect;}
    if(request.management.op==a::ManagementOp::StartCampaign){
        const auto& campaigns=state.marketing.at("campaigns");bool duplicate=false;for(const auto& row:campaigns)duplicate|=row.at("type")==request.management.value;
        if(campaigns.size()>=4||duplicate){e="Management original advertisement capacity/type prerequisite failed";return a::Outcome::RejectedNoEffect;}
    }
    if(request.management.op==a::ManagementOp::SetServiceSync&&request.management.value&&!state.services->rows[size_t(request.management.service_ordinal)].allow_sync){e="Management original service prototype disables price sync";return a::Outcome::RejectedNoEffect;}
    if(host&&(!host->management_before||!host->management_after||state!=*host->management_before||money!=host->before||expected!=host->after)){e="Management Client actual before/Ledger differs from Host";return a::Outcome::RejectedNoEffect;}
    if((request.management.op==a::ManagementOp::HireGameMaster&&local.lounge_count>=50)||(request.management.op==a::ManagementOp::FireGameMaster&&local.lounge_count<=0)){e="Management original Lounge employment prerequisite failed";return a::Outcome::RejectedNoEffect;}
    auto& op=r->operations.emplace(request.action_uuid,Receipt{binding,request}).first->second;op.ordered=ordered;op.evidence.before=money;op.evidence.management_before=state;
    Call call{r,request.management,local};r->replay=true;op.attempted=true;const auto seh=original(call);r->replay=false;op.returned=call.returned;
    auto unknown=[&](const std::string& why){e=op.cause=why;return a::Outcome::Unknown;};
    if(seh||!call.returned||!call.accepted)return unknown("Management original failed/returned false SEH="+std::to_string(seh)+"; no replay");
    a::ManagementState after;Local final;if(!read(*r,c,binding,final,after,op.evidence.after,e,&request.management))return unknown(e);
    op.evidence.management_after=after;
    if(ordered&&(local.pin.world!=final.pin.world||local.pin.business!=final.pin.business||local.pin.record!=final.pin.record||local.software!=final.software||local.release!=final.release))return unknown("Management original native owners changed");
    if(local.service_uid!=final.service_uid||local.service_building!=final.service_building||local.service_object!=final.service_object||local.service_rows!=final.service_rows)return unknown("Management original service identity/membership changed");
    if(ordered&&request.management.op==a::ManagementOp::SetServicePrice){
        if(!state.services||!after.services||!state.services->price||!after.services->price||!local.price_graph||!final.price_graph||local.price_manager!=final.price_manager)return unknown("Management ServicePrice graph/RNG owner or receipt absent");
        const auto ordinal=size_t(request.management.service_ordinal);const std::array<int32_t,2> desired{request.management.currency,request.management.value};
        const bool rebuild=state.services->rows[ordinal].price!=desired;
        if(!price_graph::topology_transition(*local.price_graph,*final.price_graph,rebuild,e)||!price_graph::services_transition(*local.price_graph,*final.price_graph,*state.services,*after.services,request.management.key,ordinal,desired,rebuild,e))return unknown(e);
        op.price_changed_destinations=price_graph::changed_selected_destination_prices(*local.price_graph,*final.price_graph);
    }
    if(!a::management_transition(request.management,state,after)||(ordered&&!a::ordered_campaign_effect(request.management,state,after,money))||op.evidence.after!=expected||(host&&after!=*host->management_after))return unknown("Management original state or full Ledger differs from intent/Host");
    op.confirmed=true;e.clear();return a::Outcome::Confirmed;
}
bool observe(const a::Binding& b,const a::Request& q,a::Evidence& out,std::string& e){
    if(q.action==a::Action::Intervention)return interventions::control_command(q.intervention.command)?control_input::runtime::observe(b,q,out,e):intervention_observe(b,q,out,e);
    if(q.action==a::Action::GameRules)return rules_observe(b,q,out,e);
    if(q.action==a::Action::GmPolicy)return policy_observe(b,q,out,e);
    auto* r=published.load(std::memory_order_acquire);if(!r)return fail(e,"Management owner absent");auto found=r->operations.find(q.action_uuid);
    if(found==r->operations.end()||found->second.binding!=b||found->second.request!=q||!found->second.confirmed)return fail(e,"Management exact confirmed original receipt absent");
    if(typed_action_runtime::controller_status().value("ordered",false)!=found->second.ordered)return fail(e,"Management retained execution mode changed");
    a::Context c;Local local;a::ManagementState state;a::Ledger ledger;if(!a::selected_session().current(c,e)||c.snapshot_uuid!=q.snapshot_uuid)return fail(e,e.empty()?"Management current Session/snapshot changed":e);
    if(found->second.ordered&&Config::instance().is_host!=(c.role==a::Role::Host))return fail(e,"Management ordered actual role changed");
    if(found->second.ordered&&!a::tick_commands::authority::matches(c,b,q,e))return false;
    if(!read(*r,c,b,local,state,ledger,e,&q.management))return false;
    auto& op=found->second;if(state!=*op.evidence.management_after||ledger!=op.evidence.after)return fail(e,"Management actual state/Ledger differs from original receipt");out=op.evidence;out.retirement_confirmed=op.retired;e.clear();return true;
}
bool retire(const a::Binding& b,const a::Request& q,std::string& e){if(q.action==a::Action::Intervention)return interventions::control_command(q.intervention.command)?control_input::runtime::retire(b,q,e):intervention_retire(b,q,e);if(q.action==a::Action::GameRules)return rules_retire(b,q,e);if(q.action==a::Action::GmPolicy)return policy_retire(b,q,e);a::Evidence actual;if(!observe(b,q,actual,e))return false;published.load()->operations.at(q.action_uuid).retired=true;e.clear();return true;}
nlohmann::json status(){auto* r=published.load(std::memory_order_acquire);if(!r)return {{"ready",false}};nlohmann::json operations=nlohmann::json::object();for(const auto& [id,v]:r->operations)operations[id]={{"attempted",v.attempted},{"returned",v.returned},{"confirmed",v.confirmed},{"retired",v.retired},{"cause",v.cause},
    {"intent",a::management_intent_observation(v.request.management)},
    {"before",v.evidence.management_before?a::management_state_observation(*v.evidence.management_before):nlohmann::json(nullptr)},
    {"after",v.evidence.management_after?a::management_state_observation(*v.evidence.management_after):nlohmann::json(nullptr)},
    {"ledger_before",a::management_ledger_observation(v.evidence.before)},{"ledger_after",a::management_ledger_observation(v.evidence.after)},{"price_changed_destinations",v.price_changed_destinations}};
    return {{"ready",r->ready},{"pending",r->pending.has_value()},{"captures",r->captures},{"submitted",r->submitted},{"rejected",r->rejected},{"cause",r->cause},{"operations",operations},{"game_rules",rules_status()},{"gm_policy",policy_status()},{"interventions",intervention_status()},{"building_uptime",{{"suppressed",uptime_native::suppressed},{"forwarded",uptime_native::forwarded},{"failed",uptime_native::failed},{"cause",uptime_native::fault}}}};}
#include "management_live_port.inc"
#include "gm_policy_runtime.inc"
#include "game_rules_runtime.inc"
#include "game_rules_ui.inc"
#include "game_rules_numeric_ui.inc"
#include "game_rules_event_observer.inc"
#include "gm_policy_ui.inc"
#include "intervention_runtime.inc"
#include "intervention_subscriber_live.inc"
bool intervention_replaying(){const auto* r=published.load(std::memory_order_acquire);return control_input::runtime::replaying()||(r&&GetCurrentThreadId()==r->thread&&r->replay&&interventions_runtime.original_active);}
}
