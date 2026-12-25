#include "mt2mp/core/framework_runtime.h"
#include "framework_version.h"
#include "world_copies.h"
#include "mt2mp/core/game_update_pair.h"
#include "mt2mp/core/framework_input.h"
#include "mt2mp/core/dll_main.h"
#include "mt2mp/core/private_profile_paths.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/reporting.h"
#include "mt2mp/core/reporting_session.h"
#include "mt2mp/core/plugin_stop.h"
#include "mt2mp/hooks/framework_backend.h"
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/sidecar_client.h"
#include "mt2mp/net/steam_matchmaking.h"
#include "mt2mp/net/steam_networking.h"
#include "../game/native_lobby.h"
#include "../game/ordered_session_proof.h"
#include "../game/object_identity/native_free_runtime/native_free_runtime.h"
#include "../game/object_identity/remove_runtime/remove_runtime.h"
#include "../game/ui_build_runtime.h"
#include "../game/ui_move_runtime.h"
#include "../game/ui_remove_runtime.h"
#include "../game/coop_cursor/production.h"
#include "../game/release_runtime.h"
#include "../game/character_rename_runtime.h"
#include <array>
#include <chrono>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginLoad(const MT2FW_Host*);
namespace mt2mp::framework_runtime {
using json=nlohmann::json;
namespace fs=std::filesystem;
void retire();
namespace {
struct State {
    const MT2FW_Host* host=nullptr;
    HMODULE module=nullptr;
    MT2FW_MT2_ServiceV1 service{};
    MT2FW_MT2_ServiceV2 character_preview{};
    MT2FW_MT2_RoutesV1 routes{};
    MT2FW_MT2_OwnershipV1 ownership{};
    MT2FW_MT2_ReleaseV1 release{};
    framework_profile::Paths paths;
    std::optional<framework_profile::LocalTest> test;
    json modules;
    std::array<uint32_t,size_t(game_update_pair::Section::Count)> sections{};
    uint64_t update_token=0,render_token=0,stop_token=0,pair_token=0,entered_frames=0;
    DWORD thread=0;
    std::chrono::steady_clock::time_point reporting_previous_begin{};
    bool attempted=false,prepared=false,pair_active=false,ready=false,retired=false,stop_requested=false,reporting_started=false;
    bool runtime_announced=false;
    std::string failure,locked;
};
State state;
void stop_reporting() noexcept {
    try{reporting::shutdown();state.reporting_started=false;}
    catch(const std::exception& error){OutputDebugStringA((std::string("error: Multiplayer reporting shutdown failed: ")+error.what()+"\n").c_str());}
    catch(...){OutputDebugStringA("error: Multiplayer reporting shutdown failed: unknown native exception\n");}
}
void MT2FW_CALL stop(void*,const char*,size_t) noexcept;
void fail(const char* operation,const std::string& cause) noexcept {
    try {
        const auto message=std::string(operation)+": "+cause;
        if(state.failure==message)return;
        state.failure=message;
        OutputDebugStringA(("error: Multiplayer Framework "+message+"\n").c_str());
        LOG_ERROR("[Framework] {}",message);
        if(state.host){
            thread_local std::array<char,4*1024*1024> output;
            const auto input=json{{"level","error"},{"message",message}}.dump();
            const auto count=state.host->request(state.host->context,"log",input.c_str(),output.data(),output.size());
            if(!count||count>output.size()||output[count-1])OutputDebugStringA("error: Multiplayer Framework error log acknowledgement invalid; no replay\n");
        }
    } catch(const std::exception& error){OutputDebugStringA(error.what());}
    catch(...){OutputDebugStringA("error: Multiplayer Framework failure reporting threw unknown exception\n");}
}
bool callback(void* owner) {
    if(owner!=&state||!state.host||state.retired)throw std::runtime_error("Framework callback owner unavailable or retired");
    if(!state.thread)state.thread=GetCurrentThreadId();
    if(state.thread!=GetCurrentThreadId())throw std::runtime_error("Framework callback thread differs from game thread");
    return true;
}
bool reclaim(void*,uintptr_t,std::string& cause) {
    return game::ui_move_runtime::can_reclaim_global_minhook(cause)&&game::ui_build_runtime::can_reclaim_global_minhook(cause)&&
        game::ui_remove_runtime::can_reclaim_global_minhook(cause)&&remove_runtime::Runtime::instance().can_reclaim_global_minhook(cause)&&
        native_free_runtime::Runtime::instance().can_reclaim_global_minhook(cause);
}
void hook_log(void*,const char* operation,const std::string& cause){LOG_ERROR("[FrameworkHook] {} cause={}",operation,cause);}
game_update_pair::TraceToken trace_begin(void*,game_update_pair::Section part) {
    const auto token=state.service.scope_begin(state.service.context,state.sections.at(size_t(part)));
    return {token.epoch,token.token};
}
void trace_end(void*,game_update_pair::Section part,game_update_pair::TraceToken token) {
    state.service.scope_end(state.service.context,state.sections.at(size_t(part)),{token.epoch,token.token});
}
int MT2FW_CALL begin(void* owner,const MT2FW_MT2_Frame* frame) noexcept {
    try {
        if(!callback(owner)||!state.ready||state.stop_requested||!state.failure.empty())return 0;
        if(!frame||frame->size<sizeof(*frame)||frame->reserved)throw std::runtime_error("Framework begin receipt is invalid");
        const auto observed=std::chrono::steady_clock::now();
        std::string error;
        if(!game_update_pair::begin(&state,{frame->id,frame->game,frame->dt,frame->original_returned},error))throw std::runtime_error(error);
        if(state.reporting_previous_begin!=std::chrono::steady_clock::time_point{})
            reporting::frame(std::chrono::duration<double,std::milli>(observed-state.reporting_previous_begin).count());
        state.reporting_previous_begin=observed;
        ++state.entered_frames;
        return 1;
    }catch(const std::exception& error){fail("GameUpdate begin",error.what());}
    catch(...){fail("GameUpdate begin","unknown native exception");}
    return 0;
}
void MT2FW_CALL end(void* owner,const MT2FW_MT2_Frame* frame) noexcept {
    try {
        if(!callback(owner))return;
        if(!frame||frame->size<sizeof(*frame)||frame->reserved)throw std::runtime_error("Framework end receipt is invalid");
        std::string error;
        bool closed=false;
        const bool passed=game_update_pair::end(&state,{frame->id,frame->game,frame->dt,frame->original_returned},error,&closed);
        if(closed){
            if(!state.entered_frames)throw std::runtime_error("Framework end has no entered Multiplayer frame");
            --state.entered_frames;
        }
        if(!passed)fail("GameUpdate end",error);
        else if(!state.runtime_announced&&state.failure.empty()&&!state.stop_requested) {
            state.runtime_announced=true;
            LOG_INFO("[Framework] Actual Multiplayer engine/session runtime ready; SDL/renderer/filesystem owned by Framework");
        }
    }catch(const std::exception& error){fail("GameUpdate end",error.what());}
    catch(...){fail("GameUpdate end","unknown native exception");}
    // A stop that arrived inside this frame retires once the last entered frame has closed.
    if(!state.stop_requested||state.entered_frames||state.retired)return;
    try{retire();}
    catch(const std::exception& error){fail("deferred stop retirement",error.what());}
    catch(...){fail("deferred stop retirement","unknown native exception");}
}
json framework_request(const char* operation,const json& arguments) {
    // The Framework executes a request only when the buffer holds its full 4 MiB response capacity.
    std::vector<char> output(4*1024*1024);
    const auto input=arguments.dump();
    const auto count=state.host->request(state.host->context,operation,input.c_str(),output.data(),output.size());
    if(!count||count>output.size()||output[count-1])throw std::runtime_error(std::string("Framework response invalid: ")+operation);
    const auto response=json::parse(output.data(),output.data()+count-1);
    if(!response.at("ok").get<bool>())throw std::runtime_error(std::string(operation)+": "+response.at("error").get<std::string>());
    return response.at("result");
}
// Digest of the game values that mods changed, empty for the unmodified game. The Framework hands the data to the
// game before the first update, so the value is final here. Players with different values simulate different worlds.
std::string changed_game_data() {
    json report;
    try{report=framework_request("data.changes",json::object());}
    catch(const std::exception& error){
        // A Framework without this operation cannot change game data either; any other failure must not pass as unchanged.
        if(std::string(error.what()).find("Unknown API operation")==std::string::npos)throw;
        LOG_INFO("[Framework] Changed game data: not supported by this Framework");
        return {};
    }
    const auto digest=report.at("shared_sha256").get<std::string>();
    for(const auto& file:report.at("files"))LOG_INFO("[Framework] Changed game data file={} mods={}",file.at("path").get<std::string>(),file.at("mods").dump());
    LOG_INFO("[Framework] Changed game data digest={}",digest.empty()?"none":digest);
    return digest;
}
void prepare() {
    state.attempted=true;
    const auto provider=GetModuleHandleW(L"MT2Framework.dll");
    if(!provider)throw std::runtime_error("Loaded MT2Framework provider is absent");
    const auto query=reinterpret_cast<MT2FW_MT2_QueryServiceFn>(GetProcAddress(provider,"MT2FW_MT2_QueryService"));
    const auto query_routes=reinterpret_cast<MT2FW_MT2_QueryRoutesFn>(GetProcAddress(provider,"MT2FW_MT2_QueryRoutes"));
    const auto query_ownership=reinterpret_cast<MT2FW_MT2_QueryOwnershipFn>(GetProcAddress(provider,"MT2FW_MT2_QueryOwnership"));
    const auto query_release=reinterpret_cast<MT2FW_MT2_QueryReleaseFn>(GetProcAddress(provider,"MT2FW_MT2_QueryRelease"));
    if(!query||!query_routes||!query_ownership||!query_release)throw std::runtime_error("Framework private native services are unavailable");
    if(query(state.host,MT2FW_MT2_SERVICE_VERSION,&state.service,sizeof(state.service))!=MT2FW_MT2_OK||
       query_routes(state.host,MT2FW_MT2_ROUTES_VERSION,&state.routes,sizeof(state.routes))!=MT2FW_MT2_OK||
       query_ownership(state.host,MT2FW_MT2_OWNERSHIP_VERSION,&state.ownership,sizeof(state.ownership))!=MT2FW_MT2_OK||
       query_release(state.host,MT2FW_MT2_RELEASE_VERSION,&state.release,sizeof(state.release))!=MT2FW_MT2_OK)
        throw std::runtime_error("Framework native service query rejected active plugin owner");
    if(query(state.host,MT2FW_MT2_PREVIEW_SERVICE_VERSION,&state.character_preview.v1,sizeof(state.character_preview))!=MT2FW_MT2_OK||
       state.character_preview.v1.context!=state.service.context)
        throw std::runtime_error("Framework Character preview V2 query rejected the active native owner");
    const auto& api=state.service;
    if(!api.frame_subscribe||!api.frame_unsubscribe||!api.section_register||!api.scope_begin||!api.scope_end)
        throw std::runtime_error("Framework native service lacks required paired update/profiling functions");
    state.paths=framework_profile::paths(api);
    state.modules=framework_profile::module_receipt(state.paths,state.module);
    {
        std::string framework,version_error;
        if(!framework_version::loaded_module_version(GetModuleHandleW(L"MT2Framework.dll"),framework,version_error))throw std::runtime_error(version_error);
        net::session_wire::set_local_build({MOD_VERSION,framework,state.modules.at("MT2MultiplayerPlugin.dll").get<std::string>(),
            state.modules.at("MT2Framework.dll").get<std::string>(),state.modules.at("MT2.exe").get<std::string>(),changed_game_data()});
    }
    state.reporting_started=true;
    reporting::initialize(state.paths.data,state.modules);
    private_profile::DirectoryPins diagnostic_pins;
    diagnostic_pins.verify(state.paths.diagnostics,true);
    const auto config=state.paths.data/L"local-test.json";
    if(fs::exists(config)) {
        if(!private_profile::equal(private_profile::canonical_file(config),config)||fs::file_size(config)>16384)
            throw std::runtime_error("Framework local test config path or bounded size differs");
        std::ifstream stream(config,std::ios::binary);
        if(!stream)throw std::runtime_error("Framework local test config open failed");
        const auto value=json::parse(stream);
        state.test=framework_profile::local_test(state.paths,value);
    }
    auto& backend=hooks::framework::process_backend();
    // The V1 binding remains the identity authority for optional V2 discovery.
    if(!backend.bind(state.routes,reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)),framework_profile::plugin_id,state.thread,reclaim,hook_log,&state)||
       !backend.bind_ownership(state.ownership)||!backend.discover_batch(query_routes,state.host))throw std::runtime_error("Framework hook owner binding failed: "+backend.error());
    LOG_INFO("[Framework] Hook activation mode={}",backend.batch_available()?"prepared batch":"legacy immediate");
    state.prepared=true;
    std::string error;
    if(!game::native_lobby::framework_bind(state.host,&state.routes,&state.ownership,error))throw std::runtime_error("Framework lobby bind failed: "+error);
    if(!initialize(state.module))throw std::runtime_error("Multiplayer engine initialization failed; see original runtime cause");
    if(!state.locked.empty())LOG_WARN("[Framework] Locked mode active: {}",state.locked);
    if(!game::npc_probe::monster_action_runtime::character_rename::framework_bind(state.character_preview,error))
        throw std::runtime_error("Framework Character preview selector bind failed: "+error);
    if(!game::coop_cursor::production::bind(state.host,error))throw std::runtime_error("Multiplayer cursor binding failed: "+error);
    if(!framework_input::bind(state.ownership,state.thread,error))throw std::runtime_error("Framework accepted-input observer bind failed: "+error);
    for(size_t i=0;i<state.sections.size();++i){
        state.sections[i]=api.section_register(api.context,game_update_pair::section_names[i]);
        if(!state.sections[i])throw std::runtime_error("Framework Multiplayer trace section registration failed");
    }
    if(!game_update_pair::activate(&state,{&state,trace_begin,trace_end},error))throw std::runtime_error(error);
    state.pair_active=true;
    state.pair_token=api.frame_subscribe(api.context,begin,end,&state);
    if(!state.pair_token)throw std::runtime_error("Framework actual Multiplayer GameUpdate pair registration failed");
    state.ready=true;
    publish_instance();
    world_copies::start(state.paths.diagnostics,state.paths.game_data);
    LOG_INFO("[Framework] Multiplayer GameUpdate callbacks installed; required game-thread initialization pending");
}
void MT2FW_CALL update(void* owner,const char*,size_t) noexcept {
    try{if(callback(owner)){if(!state.attempted)prepare();if(state.ready)reporting::tick_session();}}
    catch(const std::exception& error){fail("initialization",state.locked.empty()?std::string(error.what()):state.locked+" ("+error.what()+")");if(state.prepared&&state.thread==GetCurrentThreadId())stop(owner,nullptr,0);else if(state.reporting_started)stop_reporting();}
    catch(...){fail("initialization","unknown native exception");if(state.prepared&&state.thread==GetCurrentThreadId())stop(owner,nullptr,0);else if(state.reporting_started)stop_reporting();}
}
void MT2FW_CALL render(void* owner,const char*,size_t) noexcept {
    try {
        if(!callback(owner)||!state.ready||state.stop_requested)return;
        std::string error;
        if(!game::native_lobby::framework_render(error))throw std::runtime_error(error);
        render_capture();
    }catch(const std::exception& error){fail("native menu render",error.what());}
    catch(...){fail("native menu render","unknown native exception");}
}
void MT2FW_CALL stop(void* owner,const char*,size_t) noexcept {
    try {
        if(!callback(owner)||state.stop_requested)return;
        state.stop_requested=true;
        plugin_stop::request();
        LOG_INFO("[Framework] Stop requested entered_frames={}",state.entered_frames);
        const auto once=[](const char* operation,auto&& work) {
            try{work();}
            catch(const std::exception& error){fail(operation,error.what());}
            catch(...){fail(operation,"unknown native exception");}
        };
        once("stop session admission",[]{net::session_wire::suspend_actions();});
        once("stop world cursors",[]{std::string error;if(!game::coop_cursor::production::retire(error))throw std::runtime_error(error);});
        once("stop Steam lobby",[]{net::SteamMatchmaking::instance().shutdown();});
        once("stop Steam P2P sessions",[]{net::session_wire::close_transport();});
        once("stop Steam transport",[]{net::SteamNetworking::instance().shutdown();});
        once("stop local transport",[]{net::SidecarClient::instance().shutdown();});
        // Worker threads end here, also when the stop arrives mid-frame and retirement waits.
        once("stop world copy cleaning",[]{world_copies::shutdown();});
        if(state.reporting_started)stop_reporting();
        if(state.entered_frames){LOG_INFO("[Framework] Stop waits for entered Multiplayer frames count={}",state.entered_frames);return;}
        retire();
    }catch(const std::exception& error){fail("stop",error.what());}
    catch(...){fail("stop","unknown native exception");}
}
}
bool prepared()noexcept{return state.prepared&&!state.retired;}
const std::string& locked_notice()noexcept{return state.locked;}
void configure(){if(!prepared())throw std::runtime_error("Framework runtime paths were never admitted");framework_profile::configure(Config::instance(),state.paths,state.test?&*state.test:nullptr);}
const framework_profile::Paths& paths(){if(!prepared())throw std::runtime_error("Framework paths unavailable");return state.paths;}
const json& modules(){if(!prepared())throw std::runtime_error("Framework module evidence unavailable");return state.modules;}
const MT2FW_MT2_RoutesV1& routes(){if(!prepared())throw std::runtime_error("Framework routes unavailable");return state.routes;}
const MT2FW_MT2_ReleaseV1& release(){if(!state.prepared)throw std::runtime_error("Framework Release service is not prepared");return state.release;}
const MT2FW_MT2_OwnershipV1& ownership(){if(!prepared())throw std::runtime_error("Framework ownership unavailable");return state.ownership;}
bool ordered_services(MT2FW_MT2_StepServiceDraftV1& steps,MT2FW_MT2_PatchesV1& patches,std::string& error){
    steps={};patches={};
    if(!state.host||!state.prepared||state.retired||state.stop_requested||state.thread!=GetCurrentThreadId()){
        error="Ordered services require the current prepared Framework game-thread owner";return false;
    }
    const auto provider=GetModuleHandleW(L"MT2Framework.dll");
    if(!provider){error="Ordered services loaded Framework provider is absent";return false;}
    const auto query_steps=reinterpret_cast<MT2FW_MT2_QueryStepServiceDraftFn>(GetProcAddress(provider,"MT2FW_MT2_QueryStepServiceDraft"));
    const auto query_patches=reinterpret_cast<MT2FW_MT2_QueryPatchesFn>(GetProcAddress(provider,"MT2FW_MT2_QueryPatches"));
    if(!query_steps||!query_patches){error=framework_version::service_mismatch(provider,"no ordered Step or session-provider service");LOG_ERROR("[Framework] {}",error);return false;}
    MT2FW_MT2_StepServiceDraftV1 actual_steps{};MT2FW_MT2_PatchesV1 actual_patches{};
    const auto step_result=query_steps(state.host,MT2FW_MT2_STEP_DRAFT_VERSION,&actual_steps,sizeof(actual_steps));
    // A Framework that serves another Step draft rejects this query; the player needs the matching release.
    if(step_result==MT2FW_MT2_INVALID){
        error=framework_version::service_mismatch(provider,"ordered Step draft "+std::to_string(MT2FW_MT2_STEP_DRAFT_VERSION)+" unavailable");
        LOG_ERROR("[Framework] {}",error);return false;
    }
    if(step_result!=MT2FW_MT2_OK){error="Framework ordered Step query rejected current owner result="+std::to_string(step_result);return false;}
    const auto patch_result=query_patches(state.host,MT2FW_MT2_PATCHES_VERSION,&actual_patches,sizeof(actual_patches));
    if(patch_result!=MT2FW_MT2_OK){error="Framework session-provider query rejected current owner result="+std::to_string(patch_result);return false;}
    if(actual_steps.size<sizeof(actual_steps)||actual_steps.version!=MT2FW_MT2_STEP_DRAFT_VERSION||!actual_steps.context||
       !actual_steps.bind||!actual_steps.activate||!actual_steps.read||!actual_steps.preflight_exit||!actual_steps.exit_save||!actual_steps.unbind||
       !actual_steps.resync_capture||!actual_steps.resync_collect||!actual_steps.resync_read||!actual_steps.resync_stage||!actual_steps.resync_release||
       actual_patches.size<sizeof(actual_patches)||actual_patches.version!=MT2FW_MT2_PATCHES_VERSION||!actual_patches.context||
       !actual_patches.bind_session_provider||!actual_patches.unbind_session_provider){
        error=framework_version::service_mismatch(provider,"incomplete ordered Step or session-provider contract");LOG_ERROR("[Framework] {}",error);return false;
    }
    steps=actual_steps;patches=actual_patches;error.clear();return true;
}
bool ordered_recovery(MT2FW_MT2_StepRecoveryDraftV1& out,std::string& error){
    out={};
    if(!state.host||!state.prepared||state.retired||state.stop_requested||state.thread!=GetCurrentThreadId()){
        error="Recovery service requires the current prepared Framework game-thread owner";return false;
    }
    const auto provider=GetModuleHandleW(L"MT2Framework.dll");
    const auto query=provider?reinterpret_cast<MT2FW_MT2_QueryStepRecoveryDraftFn>(GetProcAddress(provider,"MT2FW_MT2_QueryStepRecoveryDraft")):nullptr;
    if(!query){error="Loaded Framework lacks the optional original-peer recovery service";return false;}
    const auto result=query(state.host,MT2FW_MT2_STEP_RECOVERY_DRAFT_VERSION,&out,sizeof(out));
    if(result!=MT2FW_MT2_OK){error="Framework recovery query rejected current owner result="+std::to_string(result);return false;}
    if(out.size!=sizeof(out)||out.version!=MT2FW_MT2_STEP_RECOVERY_DRAFT_VERSION||!out.context||!out.bind||!out.read||!out.operation){
        error="Framework recovery query returned an incomplete contract";return false;
    }
    error.clear();return true;
}
bool ordered_membership(MT2FW_MT2_StepMembershipDraftV1& out,std::string& error){
    out={};
    if(!state.host||!state.prepared||state.retired||state.stop_requested||state.thread!=GetCurrentThreadId()){
        error="Membership service requires the current prepared Framework game-thread owner";return false;
    }
    const auto provider=GetModuleHandleW(L"MT2Framework.dll");
    const auto query=provider?reinterpret_cast<MT2FW_MT2_QueryStepMembershipDraftFn>(GetProcAddress(provider,"MT2FW_MT2_QueryStepMembershipDraft")):nullptr;
    if(!query){error="Loaded Framework lacks the membership service";return false;}
    MT2FW_MT2_StepMembershipDraftV1 actual{};
    const auto result=query(state.host,MT2FW_MT2_STEP_MEMBERSHIP_DRAFT_VERSION,&actual,sizeof(actual));
    if(result!=MT2FW_MT2_OK){error="Framework membership query rejected current owner result="+std::to_string(result);return false;}
    if(actual.size!=sizeof(actual)||actual.version!=MT2FW_MT2_STEP_MEMBERSHIP_DRAFT_VERSION||!actual.context||!actual.retain_members){
        error="Framework membership query returned an incomplete contract";return false;
    }
    out=actual;error.clear();return true;
}
void publish_instance(){
    if(!state.test)return;
    const auto value=framework_profile::instance_receipt(state.paths,*state.test,state.modules);
    const auto path=state.paths.runtime/L"instance.json";auto temporary=path;temporary+=L".tmp";
    {std::ofstream stream(temporary,std::ios::binary|std::ios::trunc);if(!stream)throw std::runtime_error("Framework instance temporary open failed");stream<<value.dump(2);stream.flush();if(!stream)throw std::runtime_error("Framework instance write failed");}
    const bool exists=fs::exists(path);
    if(exists?!ReplaceFileW(path.c_str(),temporary.c_str(),nullptr,0,nullptr,nullptr):!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Framework instance publication failed Win32="+std::to_string(GetLastError()));
}
int load(const MT2FW_Host* host) {
    if(state.host||!host||host->size<sizeof(*host)||host->abi_version!=MT2FW_ABI_VERSION||!host->context||!host->request||!host->subscribe||!host->unsubscribe)return 0;
    state.host=host;
    std::string version_error;
    // A too-old Framework keeps the menu so the player reads which version to install; sessions stay closed.
    if(!framework_version::loaded_module_at_least(GetModuleHandleW(L"MT2Framework.dll"),version_error)){
        state.locked=framework_version::too_old_notice(GetModuleHandleW(L"MT2Framework.dll"));
        LOG_WARN("[Framework] Locked mode: {} cause={}",state.locked,version_error);
        thread_local std::array<char,64*1024> output;
        const auto input=json{{"level","warn"},{"message","Locked mode: "+state.locked}}.dump();
        const auto count=host->request(host->context,"log",input.c_str(),output.data(),output.size());
        if(!count||count>output.size()||output[count-1])LOG_WARN("[Framework] Locked mode log acknowledgement invalid; no replay");
    }
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&MT2FW_PluginLoad),&state.module))
        throw std::runtime_error("Framework Multiplayer module pin failed Win32="+std::to_string(GetLastError()));
    state.update_token=host->subscribe(host->context,"update",update,&state);
    state.render_token=host->subscribe(host->context,"render",render,&state);
    state.stop_token=host->subscribe(host->context,"stop",stop,&state);
    if(!state.update_token||!state.render_token||!state.stop_token)throw std::runtime_error("Framework Multiplayer event registration failed");
    return 1;
}
void retire(){
    if(!state.host||state.retired)return;
    plugin_stop::request();
    if(state.reporting_started)stop_reporting();
    {std::string error;try{net::SidecarClient::instance().shutdown();}catch(const std::exception& failure){error=failure.what();}
     if(!error.empty())LOG_ERROR("[Framework] Local transport shutdown during retirement failed: {}",error);}
    if(state.entered_frames)throw std::runtime_error("Framework Multiplayer retirement has entered frames count="+std::to_string(state.entered_frames));
    if(state.pair_active){
        std::string error;
        if(!game_update_pair::retire(&state,error))throw std::runtime_error("Framework pair retirement failed: "+error);
        state.pair_active=false;
    }
    state.ready=false;
    if(state.pair_token){
        const auto result=state.service.frame_unsubscribe(state.service.context,state.pair_token);
        if(result!=MT2FW_MT2_OK&&result!=MT2FW_MT2_UNAVAILABLE)throw std::runtime_error("Framework pair unsubscribe failed result="+std::to_string(result));
        state.pair_token=0;
    }
    if(state.prepared){
        std::string error;
        if(!game::ui_build_runtime::framework_retire(error))throw std::runtime_error("Framework Create observer retirement unconfirmed: "+error);
        if(!game::ui_remove_runtime::framework_retire(error))throw std::runtime_error("Framework Remove authority retirement unconfirmed: "+error);
    }
    {std::string error;if(!game::release_runtime::framework_retire(error))throw std::runtime_error("Framework Release delegate retirement unconfirmed: "+error);}
    {std::string error;if(!game::npc_probe::monster_action_runtime::character_rename::framework_retire(error))throw std::runtime_error("Framework Character preview selector retirement unconfirmed: "+error);}
    if(framework_input::read().subscribed){std::string error;if(!framework_input::unbind(error))throw std::runtime_error("Framework input observer retirement unconfirmed: "+error);}
    if(state.prepared){std::string error;if(!game::native_lobby::framework_unbind(error))throw std::runtime_error("Framework native menu retirement unconfirmed: "+error);}
    shutdown();
    if(state.render_token)state.host->unsubscribe(state.host->context,state.render_token);
    if(state.update_token)state.host->unsubscribe(state.host->context,state.update_token);
    if(state.stop_token)state.host->unsubscribe(state.host->context,state.stop_token);
    state.retired=true;
    LOG_INFO("[Framework] Multiplayer retired");
}
}
extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginQuery(MT2FW_PluginInfo* info){
    if(!info||info->size<sizeof(*info)||info->abi_version!=MT2FW_ABI_VERSION)return 0;
    info->id=mt2mp::framework_profile::plugin_id;info->version=mt2mp::MOD_VERSION;return 1;
}
extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginLoad(const MT2FW_Host* host){
    try{return mt2mp::framework_runtime::load(host);}
    catch(const std::exception& error){mt2mp::framework_runtime::fail("load",error.what());}
    catch(...){mt2mp::framework_runtime::fail("load","unknown native exception");}
    try{mt2mp::framework_runtime::retire();}
    catch(const std::exception& error){mt2mp::framework_runtime::fail("partial load cleanup",error.what());}
    catch(...){mt2mp::framework_runtime::fail("partial load cleanup","unknown native exception");}
    return 0;
}
extern "C" MT2FW_EXPORT void MT2FW_CALL MT2FW_PluginShutdown(){
    try{mt2mp::framework_runtime::retire();}
    catch(const std::exception& error){mt2mp::framework_runtime::fail("shutdown",error.what());}
    catch(...){mt2mp::framework_runtime::fail("shutdown","unknown native exception");}
}
