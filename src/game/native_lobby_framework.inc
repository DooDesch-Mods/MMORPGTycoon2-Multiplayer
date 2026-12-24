namespace mt2mp::game::native_lobby {
namespace {

uintptr_t image=0;
DWORD thread=0;
void* title=nullptr;
void* ui_owner=nullptr;int ui_mode=-1;
void* panel=nullptr;void* browser_panel=nullptr;
bool list_pending=false,list_callback_completed=false,list_callback_ok=false,publication_failed=false;std::string publication_error;size_t list_page=0;uint64_t list_generation=0,selected_lobby=0;
std::vector<std::string> saved_worlds;
std::vector<net::LobbyInfo> discovered;std::string list_status="Public lobbies";
using Command=void(*)(void*,const void*);
Command original_command=nullptr,original_ingame_command=nullptr;
bool release_fixture_active=false;void* release_fixture_mode=nullptr;uint64_t release_fixture_callbacks=0;std::string release_fixture_error;
std::string ui_status="Multiplayer",cause,selected_world,selected_file;
bool framework_ordered_selected=false;
// The last thing that did not work and the time it was said; a running action may still name its own reason.
lobby_snapshot::Message notice;std::chrono::steady_clock::time_point notice_since{};bool dispatching=false;
bool own_ready=false;lobby_presentation::Status own_status;
bool local_admitted=false;
std::string chat_error;uint64_t chat_last_sequence=0,refused_actions=0,refused_notice_until=0;bool chat_draft_clear_failed=false;
bool current_host_world=false;
std::string current_host_world_error;
bool choosing=false,pending=false,load_attempted=false,append_attempted=false;
bool host_world_pick_requested=false;
bool steam_invite_handler_bound=false,launch_argument_found=false,launch_parameters_read=false;
// The admission the lobby model is running for the Steam lobby; its result is applied once from sync_steam_lobby().
bool admission_running=false,admission_host=false,admission_public=false;uint64_t admission_generation=0;
void lobby_log(net::lobby::LogLevel level,const std::string& text){
    if(level==net::lobby::LogLevel::Error)LOG_ERROR("{}",text);
    else if(level==net::lobby::LogLevel::Warn)LOG_WARN("{}",text);
    else LOG_INFO("{}",text);
}
// The lobby model runs on both transports; the invite and the Steam admission exist only on Steam.
bool steam_lobby(){return !Config::instance().local_test;}
net::launch_invite::Invite steam_invite{lobby_log};
net::SteamLobbyBackend steam_backend;
// The launcher-owned relay peer behind the local lobby.
struct GameRelay final : net::LocalRelay {
    bool connected() const override {return net::session_wire::connected();}
    uint64_t peer() const override {return net::session_wire::local_peer();}
    uint8_t peer_mask() const override {return net::session_wire::peer_mask();}
    bool join(std::string& error) override {return net::join_local_lobby(error);}
};
GameRelay local_relay;
net::LocalLobbyBackend local_backend{local_relay};
// Built on first use: the local build identity is set when the plugin loads, after static initialization.
net::lobby::Lobby* lobby_model(){
    static std::unique_ptr<net::lobby::Lobby> steam_model,local_model;
    auto& model=steam_lobby()?steam_model:local_model;
    if(model)return model.get();
    const auto& build=net::session_wire::local_build();
    if(!net::session_binding::complete(build))return nullptr;
    model=std::make_unique<net::lobby::Lobby>(steam_lobby()?static_cast<net::lobby::Backend&>(steam_backend):local_backend,build,lobby_log);
    // The relay carries no lobby metadata between processes, so the launcher's single build is the only build.
    if(!steam_lobby())model->set_build_check(false);
    return model.get();
}
std::string departed_host_attempt, departed_host_error;
uint64_t owner=0,generation=0,last_leave_confirmed=0;
uint64_t command_count=0;std::string last_command;
uint64_t command_failures=0;
std::map<std::string,nlohmann::json> route_receipts;

std::atomic<uint64_t> toggle_requested{0};
uint64_t toggle_processed=0,toggle_attempted=0,toggle_returned=0,toggle_confirmed=0,toggle_failed=0;
std::string toggle_error,toggle_first_error;

struct alignas(8) String {unsigned char bytes[32];};

bool readable(const void* p,size_t n) {
    MEMORY_BASIC_INFORMATION m{};
    if(!p||!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto offset=reinterpret_cast<uintptr_t>(p)-reinterpret_cast<uintptr_t>(m.BaseAddress);
    return offset<=m.RegionSize&&n<=m.RegionSize-offset;
}

template<class T> bool read(const void* p,size_t off,T& out) {
    if(!p)return false;const auto* q=static_cast<const unsigned char*>(p)+off;
    if(!readable(q,sizeof(T)))return false;std::memcpy(&out,q,sizeof(T));return true;
}

bool text(const void* p,std::string& out,size_t limit=4096) {
    const char* data=nullptr;size_t size=0;
    if(!read(p,0,data)||!read(p,8,size)||size>limit||!readable(data,size+1)||data[size]!=0)return false;
    out.assign(data,size);return true;
}

DWORD find_window(const char* id,void** out) {
    String s{};bool built=false;DWORD code=0;
    __try {reinterpret_cast<void(*)(void*,const char*)>(image+0x4a3580)(&s,id);built=true;*out=reinterpret_cast<void*(*)(const void*)>(image+0x823080)(&s);}
    __except(EXCEPTION_EXECUTE_HANDLER){code=GetExceptionCode();}
    if(built){__try {reinterpret_cast<void(*)(void*)>(image+0x11c8b80)(&s);}__except(EXCEPTION_EXECUTE_HANDLER){if(!code)code=GetExceptionCode();}}
    return code;
}

DWORD latest_save(void* mode,const char* world,String* output,bool* returned) {
    String input{};bool built=false;DWORD code=0;
    __try {
        reinterpret_cast<void(*)(void*,const char*)>(image+0x4a3580)(&input,world);built=true;
        reinterpret_cast<void*(*)(void*,void*,const void*)>(image+0x4bf550)(output,mode,&input);*returned=true;
    }__except(EXCEPTION_EXECUTE_HANDLER){code=GetExceptionCode();}
    if(built){__try{reinterpret_cast<void(*)(void*)>(image+0x11c8b80)(&input);}__except(EXCEPTION_EXECUTE_HANDLER){if(!code)code=GetExceptionCode();}}
    return code;
}

DWORD dispose(String* value) {
    __try{reinterpret_cast<void(*)(void*)>(image+0x11c8b80)(value);}
    __except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}return 0;
}

DWORD rebuild_save_cache(){
    __try {reinterpret_cast<void(*)()>(image+save_cache_guard::rva)();}
    __except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}return 0;
}

#include "framework_lobby_view.inc"

#include "framework_lobby_domain.inc"
#include "framework_lobby_actions.inc"
}

bool framework_bind(const MT2FW_Host* host,const MT2FW_MT2_RoutesV1* routes,const MT2FW_MT2_OwnershipV1* ownership,std::string& error){
    if(framework_host){error="Framework lobby Host is already bound";return false;}
    if(!host||host->size<sizeof(*host)||host->abi_version!=MT2FW_ABI_VERSION||!host->context||!host->request){error="Framework lobby Host ABI is incomplete";return false;}
    if(!routes||routes->size<sizeof(*routes)||routes->version!=MT2FW_MT2_ROUTES_VERSION||!routes->context||!routes->code_verify||
       !ownership||ownership->size<sizeof(*ownership)||ownership->version!=MT2FW_MT2_OWNERSHIP_VERSION||!ownership->context||!ownership->command_subscribe||!ownership->command_unsubscribe){error="Framework lobby typed routes/command observer ABI is incomplete";return false;}
    framework_layout();
    const auto token=ownership->command_subscribe(ownership->context,&framework_command_observer,&framework_command_token);
    if(!token){error="Framework lobby original Mode observer subscription failed";return false;}
    framework_routes=*routes;framework_ownership=*ownership;framework_command_token=token;
    framework_host=host;thread=GetCurrentThreadId();error.clear();return true;
}
bool initialize(const std::filesystem::path&,uintptr_t base,std::string& error){
    if(image){error="native lobby already initialized";return false;}
    if(!framework_host||GetCurrentThreadId()!=thread){error="Framework lobby initialization requires its bound active game-thread Host";return false;}
    uintptr_t resolved=0;uint32_t game_thread=0;std::string digest;
    if(!native::read_resolver_receipt(resolved,game_thread,digest,error)||resolved!=base||game_thread!=thread||
       digest!="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb"){
        error="Framework lobby exact executable/thread resolver mismatch: "+error;return false;
    }
    image=base;error.clear();return true;
}
bool framework_render(std::string& error){
    if(!framework_host||GetCurrentThreadId()!=thread){error="Framework lobby render requires the bound active Host/thread";return false;}
    try {
        const auto app=framework_request("ui.app",{{"id","main"},{"title","Multiplayer"},{"desktop",true},{"icon","assets/multiplayer.png"}});
        framework_app_response=app;
        const auto& desktop=app.at("desktop");
        // The desktop icon is a shortcut only; the lobby and session keep running without it.
        static std::string desktop_warning;
        const auto desktop_error=!desktop.at("requested").get<bool>()?std::string("Framework did not acknowledge the registration request"):
            desktop.at("error").get<std::string>();
        if(desktop_error!=desktop_warning){
            desktop_warning=desktop_error;
            if(desktop_error.empty())LOG_INFO("[NativeLobby] Multiplayer Desktop icon registered");
            else LOG_WARN("[NativeLobby] Multiplayer Desktop icon unavailable; lobby continues: {}",desktop_error);
        }
        if(app.at("open_requested").get<bool>()){framework_open=true;framework_browser=false;}
        if(!image||!ui_owner){error.clear();return true;}
        if(!framework_ordered_selected&&(!render_native_new_world(error)||!observe_native_new_world(ui_mode==2,ui_mode==3,error)))return false;
        if(!framework_open&&!framework_observed_open){framework_picker_rendered=false;framework_picker_rendered_rows=0;error.clear();return true;}
        framework_widgets.at("status").visible=false;
        if(!framework_report)framework_widgets.at("status").text="Multiplayer";
        if(framework_report){
            const auto report=reporting::status();
            const auto phase=report.at("phase").get<std::string>();
            framework_widgets.at("report_state").text=phase=="sent"?"Thank you. Report received: "+report.at("receipt").get<std::string>():
                phase=="sending"?"Sending report...":
                phase=="failed"?"Could not send report: "+report.at("error").get<std::string>():phase=="preparing"?"Preparing report...":"Ready. "+std::to_string(report.at("event_count").get<size_t>())+" diagnostic events attached.";
            framework_widgets.at("report_send").disabled=phase=="sending"||phase=="sent"||phase=="preparing"||!report.at("ready").get<bool>()||report.at("report_id")=="";
            framework_widgets.at("report_send").text=phase=="failed"?"Retry private upload":"Send report privately";
            const bool sealed=report.at("sealed").get<bool>();
            framework_widgets.at("report_comment").disabled=sealed;
            framework_widgets.at("report_comment").visible=!sealed;
            framework_widgets.at("report_hint").text=phase=="sent"?"Description sent privately.":sealed?"Description saved. Retrying sends the same report.":"What happened? (optional)";
            framework_widgets.at("report_auto").text=report.at("automatic").get<bool>()?"Automatic technical reports: On":report.at("automatic_inflight").get<bool>()?"Automatic technical reports: Off (current report is finishing)":"Automatic technical reports: Off";
        }
        nlohmann::json widgets=nlohmann::json::array();
        // Native panels must be created before the controls drawn above them.
        for(bool panels:{true,false})for(const auto& [id,widget]:framework_widgets){
            if((widget.type=="panel")!=panels)continue;
            nlohmann::json value={{"id",id},{"type",widget.type},{"x",widget.x},{"y",widget.y},{"width",widget.width},{"height",widget.height},
                {"visible",framework_effectively_visible(widget)},{"disabled",widget.disabled},{"size",widget.size}};
            if(widget.type=="button")value["style"]=widget.style;
            if(!widget.tone.empty())value["tone"]=widget.tone;
            if(widget.type=="image"){value["path"]=widget.text;value["visible"]=framework_effectively_visible(widget)&&!widget.text.empty();}
            else if(widget.type=="input"){
                value["value"]=widget.text;value["max_bytes"]=widget.max_length;
                if(id=="chat_input")value["submit"]="chat_send";
            }
            else value["text"]=widget.text;
            widgets.push_back(std::move(value));
        }
        auto response=framework_request("ui.native",{{"id","main"},{"open",framework_open},{"width",lobby_ui::window_width},{"height",lobby_ui::window_height},{"widgets",widgets}});
        if(!framework_apply_response(response,error))return false;
        framework_picker_rendered=framework_ready&&framework_observed_open&&framework_visibility_known&&framework_visible&&!framework_suspended&&framework_browser&&choosing;
        framework_picker_rendered_rows=0;
        if(framework_picker_rendered)for(unsigned i=0;i<2;++i)if(framework_effectively_visible(framework_widgets.at("list"+std::to_string(i))))framework_picker_rendered_rows|=1u<<i;
        if(framework_clear_pending&&framework_ready&&framework_visibility_known&&framework_visible&&!framework_suspended&&framework_effectively_visible(framework_widgets.at("chat_input"))){
            framework_clear_pending=false;
            if(!framework_widgets.at("chat_input").text.empty()){
                chat_draft_clear_failed=true;chat_error="chat queued sequence="+std::to_string(chat_last_sequence)+" but native draft clear readback differs; no replay";
                error=chat_error;return fail(error);
            }
        }
        if(framework_toggle_waiting&&framework_ready&&framework_visibility_known&&!framework_suspended){
            framework_toggle_waiting=false;
            if(framework_visible!=framework_toggle_target){++toggle_failed;error="Framework native panel toggle visibility readback differs";toggle_error=error;if(toggle_first_error.empty())toggle_first_error=error;return fail(error);}
            ++toggle_confirmed;toggle_error.clear();
        }
        error.clear();return true;
    }catch(const std::exception& problem){error=std::string("Framework native lobby render failed: ")+problem.what();}
    catch(...){error="Framework native lobby render failed: unknown native exception";}
    if(framework_clear_pending){framework_clear_pending=false;chat_draft_clear_failed=true;chat_error="chat queued sequence="+std::to_string(chat_last_sequence)+" but native draft clear failed; no replay: "+error;}
    if(framework_toggle_waiting){framework_toggle_waiting=false;++toggle_failed;toggle_error=error;if(toggle_first_error.empty())toggle_first_error=error;}
    return fail(error);
}
bool framework_unbind(std::string& error){
    if(!framework_host){error.clear();return true;}
    if(GetCurrentThreadId()!=thread){error="Framework lobby retirement requires the bound game thread";return false;}
    if(release_fixture_active){error="Framework lobby retirement waits for the active Initial Release callback scope";return false;}
    if(framework_command_token){
        const auto result=framework_ownership.command_unsubscribe(framework_ownership.context,framework_command_token);
        if(result!=MT2FW_MT2_OK){error="Framework lobby Mode observer retirement failed result="+std::to_string(result);return false;}
        framework_command_token=0;
    }
    if(!framework_actions.empty()){
        framework_rejected+=framework_actions.size();framework_actions.clear();
        LOG_WARN("[NativeLobby] Framework retirement discarded unexecuted UI actions; no replay");
    }
    framework_host=nullptr;framework_open=false;framework_ready=false;framework_observed_open=false;framework_visibility_known=false;framework_visible=false;framework_suspended=false;error.clear();return true;
}
bool activate(const nlohmann::json&,nlohmann::json&,std::string& error){
    error="Framework Multiplayer activation requires the existing Framework desktop_activate native UI route";return false;
}

// Leaves a lobby that ended without this player: the Host closed it or vanished, or Steam dropped it.
bool retire_ended_lobby(const nlohmann::json& preparation,bool title,std::string& error) {
    using lobby_snapshot::Reason;
    if(preparation.value("leaving",false)||!admitted()){error.clear();return true;}
    std::string identity;Reason reason=Reason::HostLeft;
    if(Config::instance().local_test){
        const auto snapshot=preparation.value("snapshot_id",std::string{});
        if(Config::instance().is_host||!local_admitted||!net::local_host_left(snapshot)){error.clear();return true;}
        identity="local:"+std::to_string(net::session_wire::session_id())+":"+snapshot;
    }else{
        auto& mm=net::SteamMatchmaking::instance();
        const auto current=mm.host_steam_id();
        // Steam can name no owner for a moment; only another owner means that the Host is gone.
        const bool host_gone=!Config::instance().is_host&&owner&&current&&current!=owner;
        const bool lost=mm.lobby_lost()&&title&&preparation.value("state",0)==0;
        if(!host_gone&&!lost){error.clear();return true;}
        reason=lost?Reason::LobbyLost:mm.get_lobby_data(net::lobby::key_state)=="leaving"?Reason::HostLeft:Reason::HostLost;
        identity="steam:"+std::to_string(owner)+":"+std::to_string(generation);
    }
    if(departed_host_attempt==identity){error=departed_host_error;return error.empty();}
    departed_host_attempt=identity;
    std::string detail;
    if(!lobby_prepare::leave(detail)){
        departed_host_error="Lobby ended; native retirement failed: "+detail;
        error=departed_host_error;return fail(error);
    }
    note(reason);framework_open=true;framework_browser=choosing=false;
    ui_status="Lobby ended";error.clear();return true;
}
void request_panel_toggle(){++toggle_requested;}

#include "framework_ordered_lobby.inc"
bool tick(std::string& error) {
    // Selected sessions update from the actual outer Step service only.
    if(typed_action_runtime::ordered_mode_selected()){error.clear();return true;}
    framework_ordered_selected=false;
    if(!image){error="native lobby not initialized";return false;}
    if(!thread)thread=GetCurrentThreadId();
    if(thread!=GetCurrentThreadId()){error="native lobby tick outside bound game thread";return false;}
    const auto preparation=lobby_prepare::status();
    const bool playing=preparation.value("playing",false)||preparation.value("alone",false);
    steam_service(playing,preparation.value("state",0)!=0,publication_failed||preparation.value("leaving",false)||
        !preparation.value("error",std::string{}).empty()||(preparation.value("playing",false)&&!net::session_wire::connected()));
    const auto left=preparation.value("leave_confirmed",uint64_t{});
    if(left!=last_leave_confirmed){
        framework_visibility=lobby_snapshot::Visibility::Unknown;framework_creating_world=false;framework_new_world_requested=false;
        net::chat::Runtime::instance().set_lobby_admitted(false);last_leave_confirmed=left;departed_host_attempt.clear();departed_host_error.clear();
        local_admitted=false;host_world_pick_requested=false;owner=0;selected_world.clear();selected_file.clear();current_host_world=false;current_host_world_error.clear();
        load_attempted=false;selected_lobby=0;publication_failed=false;publication_error.clear();
        if(steam_lobby())if(auto* model=lobby_model())model->left();
        admission_running=false;pending=false;own_ready=false;cause.clear();ui_status="Session ended";
    }
    if(preparation.value("state",0)!=0)ui_status=preparation.value("label",std::string("Session unavailable"));
    native::WorldStatus world;
    if(!native::read_world_status(world,error))return false;
    const bool title_active=world.active_mode_index==2&&!world.title_transition_pending;
    const bool ingame_active=world.active_mode_index==3&&native::in_game();
    if(!retire_ended_lobby(preparation,title_active,error))return false;
    const auto shared=net::snapshot_progress();
    const auto transfer_phase=shared.value("phase",std::string{});
    lobby_presentation::Flow flow;
    flow.host=lobby_host();flow.member=admitted();flow.leaving=lobby_prepare::leaving();flow.in_game=ingame_active;
    flow.load_attempted=load_attempted;flow.refreshing=preparation.value("reloading",false);flow.alone=preparation.value("alone",false);
    flow.playing=preparation.value("playing",false);flow.preparation=preparation.value("state",0);
    const auto phase=lobby_presentation::host_phase(flow,world.title_transition_pending||(world.active_mode_index!=2&&world.active_mode_index!=3),
        !selected_world.empty(),transfer_phase,framework_creating_world);
    lobby_progress::tick(flow.member,flow.host,phase);
    if(!adopt_local_shared_world(ingame_active,preparation,shared,error))return false;
    if(!title_active&&!ingame_active){
        ui_owner=nullptr;ui_mode=-1;framework_ready=false;framework_observed_open=false;framework_visibility_known=false;error.clear();
        // A cold start keeps its invite while the game loads; this only expires one that waited too long.
        if(steam_lobby())process_steam_invite(false,false);
        return process_panel_toggle(false,error);
    }
    void* game=nullptr;void* mode=nullptr;void* active=nullptr;
    const size_t mode_offset=title_active?0x350:0x358;
    if(!read(reinterpret_cast<void*>(image),0x13eb8f0,game)||!read(game,mode_offset,mode)||!read(game,0x28,active)||mode!=active){error="native UI owner differs from actual active mode";return false;}
    if(ui_owner!=mode||ui_mode!=world.active_mode_index){ui_owner=mode;ui_mode=world.active_mode_index;framework_ready=false;framework_observed_open=false;framework_visibility_known=false;}
    if(steam_lobby())process_steam_invite(title_active,ingame_active);
    if(title_active)title=mode;
    if(!framework_assets_attempted){
        framework_assets_attempted=true;
        if(!framework_assets.prepare(framework_runtime::paths().data))LOG_WARN("[LobbyAssets] {}",framework_assets.diagnostic());
        else LOG_INFO("[LobbyAssets] Native game icons cached once");
        for(auto& [id,widget]:framework_widgets)if(!widget.asset.empty())widget.text=framework_assets.lookup(widget.asset).relative_path;
    }
    if(ingame_active)framework_creating_world=false;
    if(!adopt_current_host_world(game,ingame_active,title_active,preparation,error))return false;
    if(!process_host_world_picker_request(title_active,error))return false;
    if(!process_save_cache_refresh(error))return false;
    if(!process_panel_toggle(true,error))return false;
    // The steps above can start or refuse a world, so the lobby reads their result in the same frame.
    const auto prepared=lobby_prepare::status();
    const auto session_error=prepared.value("error",std::string{});
    flow.host=lobby_host();flow.member=admitted();flow.leaving=lobby_prepare::leaving();flow.load_attempted=load_attempted;
    flow.refreshing=prepared.value("reloading",false);flow.alone=prepared.value("alone",false);
    flow.playing=prepared.value("playing",false);flow.preparation=prepared.value("state",0);
    auto progress=lobby_presentation::lobby_progress(flow,current_host_world||!selected_file.empty());
    if(!flow.leaving)progress.failure=!session_error.empty()?session_error:steam_lobby()&&flow.member&&!net::session_wire::connected()?net::session_wire::failure_reason():std::string{};
    update_lobby_model(progress,flow.leaving);
    Frame frame;
    const auto* model=lobby_model();
    if(!flow.leaving&&model&&admitted()&&model->state()==net::lobby::State::Failed)
        frame.failure=lobby_messages::lobby_message(model->cause(),model->refusal(),model->detail(),flow.host);
    else if(!flow.leaving&&!session_error.empty())frame.failure=lobby_messages::session_message(session_error,{},flow.host);
    if(!session_error.empty())cause=session_error;
    flow.member=admitted();flow.pending=pending;flow.failed=bool(frame.failure);
    const auto remote=flow.host?phase:lobby_progress::remote_phase();
    const lobby_presentation::Bytes bytes{shared.value(flow.host?"bytes_acknowledged_min":"bytes_written",uint64_t{}),shared.value("bytes_total",uint64_t{})};
    frame.screen=lobby_presentation::screen(flow,remote);
    if(frame.screen==lobby_snapshot::Screen::Loading)frame.transfer=lobby_presentation::describe(flow.host,remote,transfer_phase,bytes);
    frame.title=title_active;frame.in_game=ingame_active;frame.settled=flow.preparation==0&&!flow.refreshing;
    frame.can_leave=!flow.leaving&&(flow.member||flow.failed);
    own_status={own_ready&&frame.screen==lobby_snapshot::Screen::Lobby,flow.failed?lobby_snapshot::LoadPhase::Failed:lobby_snapshot::LoadPhase::None,-1};
    if(frame.screen==lobby_snapshot::Screen::Loading){
        if(ingame_active)own_status.phase=lobby_snapshot::LoadPhase::Loaded;
        else if(!flow.host&&transfer_phase=="transferring"&&bytes.total){own_status.phase=lobby_snapshot::LoadPhase::Receiving;own_status.percent=lobby_presentation::percent(bytes);}
        else if(flow.host&&(flow.preparation==1||flow.preparation==4||flow.preparation==13))own_status.phase=lobby_snapshot::LoadPhase::Loading;
    }
    lobby_progress::publish_status(flow.member&&!flow.leaving,own_status);
    show_lobby(frame);
    return framework_process_action(error);
}
bool admitted(){if(framework_ordered_selected)return net::session_wire::connected();return Config::instance().local_test?local_admitted&&net::session_wire::connected():net::SteamMatchmaking::instance().in_lobby();}
std::string status(){return cause.empty()?ui_status:cause;}
bool retire_lobby_membership(std::string& error){
    // The native Leave ends the lobby membership on both transports. The model returns to Idle and the relay backend
    // drops its joined flag, so the next Host or Join on this process starts from an idle lobby.
    auto* model=lobby_model();
    if(model&&model->state()!=net::lobby::State::Idle)model->left();
    else if(steam_lobby())net::SteamMatchmaking::instance().leave_lobby();
    else local_backend.leave();
    local_admitted=false;
    if(steam_lobby()?net::SteamMatchmaking::instance().in_lobby():local_backend.in_lobby()){
        error="native lobby Leave local membership readback still present";return false;
    }
    LOG_INFO("[NativeLobby] Lobby membership retired after native Leave transport={}",steam_lobby()?"steam":"local");
    error.clear();return true;
}

bool observe(nlohmann::json& result,std::string& error,bool refresh) {
    if(!image||!thread||GetCurrentThreadId()!=thread){error="native lobby observation requires initialized bound game thread";return false;}
    native::WorldStatus world;if(!native::read_world_status(world,error))return false;
    if(refresh&&!tick(error)){result["panel_toggle"]=panel_toggle_status();return false;}
    result={{"title_active",world.active_mode_index==2&&!world.title_transition_pending},{"state",status()},
        {"transport",Config::instance().local_test?"local":"steam"},{"admission_source",Config::instance().local_test?"launcher_loopback":"steam_callback"},{"admitted",admitted()},{"host_permission",lobby_host()},
        {"local_admitted",Config::instance().local_test&&local_admitted},{"local_role",Config::instance().local_test?(net::session_wire::local_peer()==1?"host":"client"):"none"},{"local_session_id",Config::instance().local_test?net::session_wire::session_id():0},
        {"local_peer",Config::instance().local_test?net::session_wire::local_peer():0},{"local_peer_mask",Config::instance().local_test?net::session_wire::peer_mask():0},{"wire_connected",net::session_wire::connected()},{"player_rows",player_names()},
        {"generation",generation},{"commands",command_count},{"last_command",last_command},{"command_failures",command_failures},
        {"metadata_failed",publication_failed},{"metadata_error",publication_error},{"discovery_callback_completed",list_callback_completed},{"discovery_callback_ok",list_callback_ok},{"discovery_pending",list_pending},{"discovery_generation",list_generation},{"discovery_state",list_status},{"discovery_page",list_page},{"selected_lobby",selected_lobby},{"lobbies",nlohmann::json::array()},{"callback_pending",pending},{"selected_world",selected_world},{"selected_file",selected_file},{"current_host_world",current_host_world},{"world_selection_open",choosing},{"saved_worlds",saved_worlds},{"prepare",lobby_prepare::status()},
        {"steam_lobby_id",net::SteamMatchmaking::instance().current_lobby_id()},{"steam_host_id",net::SteamMatchmaking::instance().host_steam_id()},
        {"lobby_world_metadata",Config::instance().local_test?selected_world:net::SteamMatchmaking::instance().get_lobby_data("game_name")},
        {"steam_in_lobby",net::SteamMatchmaking::instance().in_lobby()},{"steam_members",net::SteamMatchmaking::instance().get_lobby_members()},
        {"native_panes",nlohmann::json::array()},{"route_receipts",nlohmann::json::array()}};
    for(const auto& row:discovered)result["lobbies"].push_back({{"lobby_id",row.lobby_id},{"host",row.host_name},{"world",row.save_name},{"players",row.player_count},{"slots",row.max_players},{"state",row.state}});
    for(const auto& [token,receipt]:route_receipts)result["route_receipts"].push_back(receipt);
    if(auto* model=lobby_model())result["lobby_model"]={{"state",net::lobby::state_name(model->state())},{"cause",net::lobby::cause_name(model->cause())},{"detail",model->detail()}};
    result["launch_invite_pending"]=steam_invite.pending();
    result["ui_mode"]=ui_mode;result["ui_owner_current"]=ui_owner!=nullptr;
    {
        const auto& view=lobby_view;const auto& can=view.actions;
        static constexpr std::array<const char*,7> screens{"entry","connecting","lobby","loading","playing","leaving","failed"};
        auto members=nlohmann::json::array();
        for(const auto& entry:view.members)members.push_back({{"id",entry.steam_id},{"host",entry.host},{"self",entry.self},{"ready",entry.ready},
            {"load_phase",int(entry.load_phase)},{"load_percent",entry.load_percent}});
        result["lobby_screen"]={{"screen",screens.at(size_t(view.screen))},{"world",view.world_name},{"failure",view.failure.text},{"notice",view.notice.text},
            {"members",members},{"transfer",{{"heading",view.transfer.heading},{"percent",view.transfer.percent}}},{"invite_waits",view.invite.lobby_id!=0},{"ready",own_ready},
            {"actions",{{"host",can.host},{"join",can.join},{"search",can.search},{"choose_world",can.choose_world},{"new_world",can.new_world},{"ready",can.ready},
                {"start",can.start},{"invite",can.invite},{"leave",can.leave},{"cancel",can.cancel}}}};
    }
    result["snapshot"]=net::snapshot_progress();result["controller"]=typed_action_runtime::status();
    result["panel_toggle"]=panel_toggle_status();
    result["entry_owner"]="framework_native_app";
    result["framework_app"]=framework_app_response;
    result["new_world"]={{"active",framework_creating_world},{"requested",framework_new_world_requested},{"handoff",framework_new_world_receipt},{"observation",framework_new_world_observation}};
    result["panel_visible"]=framework_visibility_known?nlohmann::json(framework_visible):nlohmann::json();
    result["physical_handshake"]=net::session_wire::connected();
    framework_layout();
    result["loading_ui"]={{"heading",framework_widgets.at("load_status").text},{"detail",framework_widgets.at("load_detail").text},
        {"host_phase",unsigned(lobby_progress::remote_phase())}};
    result["avatar_paths"]=framework_avatar_paths;
    result["asset_cache"]={{"attempted",framework_assets_attempted},{"error",framework_assets.diagnostic()}};
    result["ui_page_size"]=lobby_ui::page_size;
    const auto chat=net::chat::Runtime::instance().snapshot();
    result["chat"]={{"connected",chat.connected},{"retired",chat.retired},{"conversation",chat.conversation},
        {"last_submit_sequence",chat_last_sequence},{"draft_clear_failed",chat_draft_clear_failed},{"error",chat_error}};
    result["panel_registered"]=framework_ready;
    result["framework_ui"]={{"app_id","main"},{"ready",framework_ready},{"open",framework_observed_open},{"requested_open",framework_open},{"visibility_known",framework_visibility_known},{"visible",framework_visibility_known?nlohmann::json(framework_visible):nlohmann::json()},{"suspended",framework_ready?nlohmann::json(framework_suspended):nlohmann::json()},{"browser",framework_browser},{"picker_rendered",framework_picker_rendered},{"picker_rendered_rows",framework_picker_rendered_rows},{"queued",framework_queued},{"processed",framework_processed},{"rejected",framework_rejected},{"last_action",framework_last_action},{"native_response",framework_response}};
    error.clear();return true;
}

namespace {
bool release_route(void* mode,std::string& error){
    if(!image||GetCurrentThreadId()!=thread||ui_mode!=3||!mode||mode!=ui_owner){error="release fixture actual active native Lobby Mode/thread differs";return false;}
    class Memory final:public initial_release::Memory {
        native_memory::ProcessMemory native_;
        bool copy(uintptr_t p,void* out,size_t n,std::string& e)override{return native_.copy(p,out,n,e);}
    } memory;
    if(!framework_host||!framework_command_token||!framework_routes.code_verify){error="release fixture Framework Mode observer is not registered";return false;}
    MT2FW_MT2_RouteReceipt receipt{};receipt.size=sizeof(receipt);
    const auto verified=framework_routes.code_verify(framework_routes.context,"ingame.command",0,initial_release::mode_bytes::body,uint32_t(sizeof(initial_release::mode_bytes::body)),&receipt);
    if(verified!=MT2FW_MT2_OK||receipt.state!=MT2FW_MT2_ROUTE_ENABLED||receipt.rva!=0x4a8480||receipt.entry!=image+0x4a8480||!receipt.detour||!receipt.trampoline||
       std::string_view(receipt.owner,9)!="framework"||receipt.owner[9]!=0||
       std::string_view(receipt.game_sha256,64)!="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb"||receipt.game_sha256[64]!=0){
        error="release fixture Framework shared Mode physical route proof failed result="+std::to_string(verified)+" cause="+std::string(receipt.cause,std::find(receipt.cause,receipt.cause+sizeof(receipt.cause),'\0'));return false;
    }
    return initial_release::owned_mode_route(memory,image,receipt.detour,receipt.trampoline,error);
}
}

bool initial_release_window(void* mode,void** window,std::string& error){
    if(!window){error="release fixture window output absent";return false;}*window=nullptr;
    if(!release_route(mode,error))return false;
    const auto fault=find_window("release_hud",window);
    if(fault||!*window){error="release fixture original registered ReleaseHUD lookup failed SEH="+std::to_string(fault);return false;}
    error.clear();return true;
}
bool begin_initial_release_fixture(void* mode,std::string& error){
    if(release_fixture_active){error="release fixture original callback scope already active";return false;}
    if(!release_route(mode,error))return false;
    release_fixture_mode=mode;release_fixture_callbacks=0;release_fixture_error.clear();framework_command_exception=false;release_fixture_active=true;return true;
}
bool end_initial_release_fixture(uint64_t& callbacks,std::string& error){
    callbacks=release_fixture_callbacks;
    if(!release_fixture_active){error="release fixture original callback scope absent";return false;}
    void* mode=release_fixture_mode;release_fixture_active=false;release_fixture_mode=nullptr;
    if(framework_command_exception){error="release fixture Mode observer callback threw; original forwarding was not changed";return false;}
    if(!release_fixture_error.empty()){error=release_fixture_error;return false;}
    return release_route(mode,error);
}
}
