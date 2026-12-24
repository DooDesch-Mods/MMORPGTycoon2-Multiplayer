// A notice in a lobby disappears after this time; without a lobby it stays until the player acts.
constexpr auto notice_time=std::chrono::seconds(12);
void note(lobby_snapshot::Reason reason){
    notice=lobby_messages::message(reason);notice_since=std::chrono::steady_clock::now();
    if(notice)LOG_INFO("[NativeLobby] Notice: {}",notice.text);
}
// reason is what the player reads; without one a refused player action still says that it did not work.
bool fail(const std::string& detail,lobby_snapshot::Reason reason) {
    ++command_failures;
    if(cause!=detail)LOG_ERROR("[NativeLobby] {}",detail);
    cause=detail;ui_status="Session unavailable";
    if(reason!=lobby_snapshot::Reason::None)note(reason);
    else if(dispatching&&!notice)note(lobby_snapshot::Reason::ActionFailed);
    return false;
}
bool fail(const std::string& detail){return fail(detail,lobby_snapshot::Reason::None);}
// Steam knows no name for a player it has not met yet and answers with a placeholder or the ID.
std::string steam_name(uint64_t id){
    auto name=net::SteamNetworking::instance().get_persona_name(id);
    if(name=="[unknown]"||name.find_first_not_of("0123456789")==std::string::npos)name.clear();
    return name;
}

bool metadata_failure(const std::string& detail){publication_failed=true;publication_error=detail;return fail(detail);}

bool publish_world_name(const std::string& name,std::string& error){
    auto* model=lobby_model();
    if(!model){error="Multiplayer build identity unavailable; Steam session refused";return false;}
    return model->publish_world(name,error);
}

std::array<std::string,5> chat_speaker_names(const net::chat::Snapshot& snapshot){
    // Retain known names during a disconnect, but never reuse them in a new conversation.
    static uint64_t session=0,conversation=0;
    static uint8_t local=0;
    static std::array<std::string,5> names;
    if(session!=snapshot.session||conversation!=snapshot.conversation||local!=snapshot.local_peer){
        session=snapshot.session;conversation=snapshot.conversation;local=snapshot.local_peer;
        for(size_t peer=1;peer<names.size();++peer)
            names[peer]=peer==local?"You":peer==1?"Host":"Player "+std::to_string(peer);
    }
    if(!Config::instance().local_test&&snapshot.connected){
        std::array<uint64_t,5> ids{};uint64_t lobby=0,mine=0;std::string error;
        if(net::session_wire::read_binding(ids,lobby,mine,error)&&
           snapshot.session==net::session_wire::session_id()&&mine==local){
            for(size_t peer=1;peer<names.size();++peer)if(peer!=local&&ids[peer]){
                const auto name=steam_name(ids[peer]);
                if(!name.empty())names[peer]=name;
            }
        }
    }
    return names;
}

std::string chat_transcript(const net::chat::Snapshot& snapshot){
    const auto names=chat_speaker_names(snapshot);
    std::string result;
    const auto first=snapshot.entries.size()>3?snapshot.entries.size()-3:0;
    for(size_t i=first;i<snapshot.entries.size();++i){
        const auto& entry=snapshot.entries[i];
        if(!result.empty())result+='\n';
        result+=entry.origin>0&&entry.origin<names.size()?names[entry.origin]:"Player";
        result+=": "+entry.text;
        if(entry.origin==snapshot.local_peer){
            if(entry.delivery==net::chat::Delivery::Queued)result+=" - Sending";
            else if(entry.delivery==net::chat::Delivery::Failed)result+=" - Not delivered";
        }
    }
    return result;
}

bool send_chat(){
    auto& runtime=net::chat::Runtime::instance();
    const auto reject=[](const std::string& detail){
        ++command_failures;
        if(chat_error!=detail)LOG_WARN("[NativeLobby] Chat send failed: {}",detail);
        chat_error=detail;return false;
    };
    if(!admitted()||!runtime.snapshot().connected)return reject("chat requires confirmed lobby and current conversation");
    std::string draft;
    if(!input_text("chat_input",draft,net::chat::max_text_bytes))
        return reject("native chat input unreadable or exceeds240 UTF-8 bytes");
    if(!net::chat::valid_text(draft))return reject("chat text must contain1..240 UTF-8 bytes without control characters");
    std::string error;uint64_t sequence=0;
    if(!runtime.submit(draft,error,&sequence))return reject(error);
    chat_last_sequence=sequence;
    if(!label("chat_input","")){
        chat_draft_clear_failed=true;
        chat_error="chat queued sequence="+std::to_string(sequence)+" but native draft clear failed; no replay: "+cause;
        return false;
    }
    chat_draft_clear_failed=false;chat_error.clear();return true;
}

// True for 15 seconds after an action of this player was refused, so the player sees why nothing changed.
bool refused_action_notice(){
    const auto controller=typed_action_runtime::controller_status();
    if(!controller.value("started",false)){refused_actions=0;refused_notice_until=0;return false;}
    const auto refused=controller.value("failed",uint64_t{0});
    if(refused>refused_actions){
        refused_notice_until=GetTickCount64()+15000;
        LOG_WARN("[NativeLobby] Local action refused count={} cause={}",refused,controller.value("cause",std::string{}));
    }
    refused_actions=refused;return GetTickCount64()<refused_notice_until;
}

lobby_snapshot::Chat chat_view(){
    const auto snapshot=net::chat::Runtime::instance().snapshot();
    lobby_snapshot::Chat chat;
    chat.transcript=chat_transcript(snapshot);
    chat.status=snapshot.retired?"Chat ended":chat_draft_clear_failed?"Chat - message queued, draft not cleared":!chat_error.empty()?"Chat - message not sent":
        refused_action_notice()?"Your last action was not applied":snapshot.connected?"Chat":"Chat connecting";
    chat.can_send=admitted()&&snapshot.connected;
    return chat;
}

nlohmann::json panel_toggle_status(){
    return {{"requested",toggle_requested.load()},{"processed",toggle_processed},{"attempted",toggle_attempted},
        {"returned",toggle_returned},{"confirmed",toggle_confirmed},{"failed",toggle_failed},
        {"last_request",toggle_processed},{"last_error",toggle_error},{"first_error",toggle_first_error}};
}

bool refresh_saved_worlds(std::string& error) {
    using Enumerate=char**(*)(const char*);
    using FreeList=void(*)(void*);
    using IsDirectory=int(*)(const char*);
    const auto dll=GetModuleHandleW(L"libphysfs.dll");
    const auto enumerate=dll?reinterpret_cast<Enumerate>(GetProcAddress(dll,"PHYSFS_enumerateFiles")):nullptr;
    const auto release=dll?reinterpret_cast<FreeList>(GetProcAddress(dll,"PHYSFS_freeList")):nullptr;
    const auto is_directory=dll?reinterpret_cast<IsDirectory>(GetProcAddress(dll,"PHYSFS_isDirectory")):nullptr;
    if(!enumerate||!release||!is_directory){error="native save enumeration exports unavailable";return false;}
    saved_worlds.clear();
    if(!is_directory("user/save")){error.clear();return true;}
    auto** worlds=enumerate("user/save");
    if(!worlds){error="native save directory enumeration failed";return false;}
    for(auto** item=worlds;*item;++item){
        const std::string name=*item;
        if(!world_selection::valid_name(name))continue;
        const auto path="user/save/"+name;
        if(!is_directory(path.c_str()))continue;
        auto** saves=enumerate(path.c_str());
        if(!saves){release(worlds);error="native save enumeration failed world="+name;return false;}
        bool found=false;
        for(auto** save=saves;*save;++save)if(world_selection::save_file(*save)){found=true;break;}
        release(saves);
        if(found)saved_worlds.push_back(name);
    }
    release(worlds);
    std::sort(saved_worlds.begin(),saved_worlds.end());
    error.clear();return true;
}

void begin_save_cache_refresh(){
    framework_save_refresh.begin(std::chrono::steady_clock::now());
    framework_save_refresh_owner=ui_owner;framework_save_refresh_admission=generation;
    list_pending=true;++list_generation;list_page=0;saved_worlds.clear();list_status="Looking for saves";
}

bool process_save_cache_refresh(std::string& error){
    if(!framework_save_refresh.waiting())return true;
    if(!choosing||ui_mode!=2||ui_owner!=framework_save_refresh_owner||generation!=framework_save_refresh_admission){
        framework_save_refresh.cancel();list_pending=false;
        LOG_INFO("[NativeLobby] Picker refresh observer cancelled; original cache task retained");return true;
    }
    void* task=nullptr;
    if(!read(reinterpret_cast<void*>(image),save_cache_guard::task_rva,task)){
        framework_save_refresh.cancel();list_pending=false;error="native save cache task pointer unreadable";return fail(error);
    }
    const auto action=framework_save_refresh.tick(task!=nullptr,std::chrono::steady_clock::now());
    if(action==SaveCacheRefresh::Action::TimedOut){
        list_pending=false;list_status="Could not load saves. Refresh the list.";
        error="native save cache refresh timed out required<120s; original task retained";return fail(error);
    }
    if(action==SaveCacheRefresh::Action::Queue){
        const auto* body=reinterpret_cast<const uint8_t*>(image+save_cache_guard::rva);
        if(!readable(body,save_cache_guard::bytes)||mt2mp::sha256(std::vector<uint8_t>(body,body+save_cache_guard::bytes))!=save_cache_guard::sha256){
            framework_save_refresh.cancel();list_pending=false;error="native save cache rebuild function hash differs";return fail(error);
        }
        const auto exception=rebuild_save_cache();
        if(exception){framework_save_refresh.cancel();list_pending=false;error="native save cache rebuild exception="+std::to_string(exception)+"; no replay";return fail(error);}
        LOG_INFO("[NativeLobby] Picker native save cache refresh queued once");
    }
    if(action==SaveCacheRefresh::Action::Ready){
        list_pending=false;
        if(!refresh_saved_worlds(error))return fail(error);
        list_status=saved_worlds.empty()?"No saved worlds yet":"Saved worlds";
        if(cause.starts_with("native save cache")||cause.starts_with("native latest world save unavailable"))cause.clear();
        LOG_INFO("[NativeLobby] Picker native save cache refresh completed worlds={}",saved_worlds.size());
    }
    error.clear();return true;
}

bool start_host_world(std::string& error);

bool select_world(void* mode,const std::string& command) {
    const std::string prefix="Connect ";
    if(!command.starts_with(prefix))return false;
    std::string world=command.substr(prefix.size());
    if(world.size()>=2&&world.front()=='"'&&world.back()=='"')world=world.substr(1,world.size()-2);
    if(!world_selection::valid_name(world)) {fail("native world selection name invalid");return true;}
    String output{};bool returned=false;DWORD code=latest_save(mode,world.c_str(),&output,&returned);
    std::string stem;const bool valid=!code&&returned&&text(&output,stem,200);
    if(returned){const auto cleanup=dispose(&output);if(!code)code=cleanup;}
    if(!valid||code||stem.empty()||stem.find_first_of("/\\\"\r\n\t")!=std::string::npos){fail("native latest world save unavailable exception="+std::to_string(code),lobby_snapshot::Reason::WorldUnreadable);return true;}
    selected_world=world;selected_file="save/"+world+"/"+stem+".vrz";choosing=false;
    std::string metadata_error;if(steam_lobby()&&!publish_world_name(world,metadata_error)){metadata_failure(metadata_error);return true;}
    const auto hidden=view_show(true,false);
    if(hidden){fail("native world selection window close failed exception="+std::to_string(hidden));return true;}
    const auto shown=view_show(false,true);
    if(shown)fail("native lobby show after world selection failed exception="+std::to_string(shown));
    else {
        if(cause.starts_with("native save cache")||cause.starts_with("native latest world save unavailable"))cause.clear();
        LOG_INFO("[NativeLobby] World chosen path={}; the Host starts it",selected_file);
    }
    return true;
}

bool lobby_host(){return admitted()&&(Config::instance().local_test?Config::instance().peer_id==1:net::SteamMatchmaking::instance().is_host());}

bool start_host_world(std::string& error){
    if(!lobby_host()||(!current_host_world&&selected_file.empty())){error="start requires confirmed Host and selected world";return fail(error);}
    if(publication_failed){error=publication_error;return fail(error);}
    if(load_attempted){
        const auto preparation=lobby_prepare::status();
        error=preparation.value("error",std::string{});
        if(!error.empty())return fail(error);
        if(preparation.value("start_requested",false)){error.clear();return true;}
        error="native world start already attempted; no replay";return fail(error);
    }
    // Pin the attempted source before a native request so observation cannot replay a failure.
    load_attempted=true;
    if(!(current_host_world?lobby_prepare::prepare_current(error):lobby_prepare::prepare(selected_file,error))){
        // A refusal before the first step touched no world, so the Host may press Start again.
        if(lobby_prepare::status().value("state",0)==0&&!current_host_world)load_attempted=false;
        return fail(error);
    }
    if(!lobby_prepare::start(error))return fail(error);
    ui_status="Preparing session";error.clear();return true;
}

bool adopt_current_host_world(void* game,bool ingame_active,bool title_active,const nlohmann::json& preparation,std::string& error){
    if(!lobby_host()||load_attempted||preparation.value("state",0)!=0)return true;
    if(publication_failed){error=publication_error;return false;}
    if(!lobby_operations::executor_idle())return true;
    if(!ingame_active){
        if(title_active&&current_host_world){
            std::string detail;
            if(!Config::instance().local_test&&!publish_world_name(net::lobby::world_unselected,detail)){error=detail;return metadata_failure(error);}
            current_host_world=false;selected_world.clear();selected_file.clear();
        }
        return true;
    }
    std::string name;
    // Native CreateGame and Title Load both acknowledge this game-folder string.
    if(!text(static_cast<unsigned char*>(game)+0x470,name,200)||!world_selection::valid_name(name)){
        error="active Host world name is unreadable or invalid";
        if(current_host_world_error!=error)LOG_ERROR("[NativeLobby] {}",error);
        current_host_world_error=error;return false;
    }
    if(!current_host_world_error.empty()){LOG_INFO("[NativeLobby] Active Host world name recovered");current_host_world_error.clear();}
    if(current_host_world&&selected_world==name)return true;
    std::string detail;
    if(!Config::instance().local_test&&!publish_world_name(name,detail)){error=detail;return metadata_failure(error);}
    selected_world=name;selected_file.clear();current_host_world=true;current_host_world_error.clear();choosing=false;
    ui_status="World selected";
    LOG_INFO("[NativeLobby] Active Host world selected name={}; starting shared preparation",name);
    return start_host_world(error);
}

bool admit_local(bool host){
    auto* model=lobby_model();
    if(!model)return fail("Multiplayer build identity unavailable; local lobby refused");
    // A lobby that failed without its game-side retirement must not block a new admission.
    if(model->state()!=net::lobby::State::Idle&&!local_backend.in_lobby())model->left();
    const auto peer=net::session_wire::local_peer();
    const auto now=std::chrono::steady_clock::now();
    std::string error;
    // The relay answers at once, so the model is Open or Failed when the call returns.
    const bool started=host?model->host(false,"Local",now,error):model->join(net::relay_lobby_id,now,error);
    if(!started)return fail(error);
    if(model->state()!=net::lobby::State::Open){
        error=model->detail();
        const auto reason=lobby_messages::lobby_message(model->cause(),model->refusal(),error,host).reason;
        model->left();
        return fail(error,reason);
    }
    net::chat::Runtime::instance().set_lobby_admitted(true);chat_error.clear();chat_last_sequence=0;chat_draft_clear_failed=false;
    local_admitted=true;Config::instance().is_host=peer==1;host_world_pick_requested=host&&selected_world.empty()&&!current_host_world;++generation;cause.clear();notice={};ui_status="Local lobby open";return true;
}

bool adopt_local_shared_world(bool ingame_active,const nlohmann::json& preparation,const nlohmann::json& shared,std::string& error){
    // A fresh launcher Client can receive the current Host world before reaching
    // the Title Join button. Admit that verified world through the normal local
    // path; an explicit Leave or failed admission must never be undone here.
    if(!Config::instance().local_test||Config::instance().is_host||local_admitted||!ingame_active||pending||
       last_leave_confirmed||!cause.empty()||preparation.value("state",0)!=0||preparation.value("leaving",false)||
       !preparation.value("error",std::string{}).empty()||shared.value("phase",std::string{})!="active"||
       !shared.value("world_authority_valid",false)||!shared.value("first_failure",std::string{}).empty())return true;
    const auto peer=net::session_wire::local_peer(),session=net::session_wire::session_id();
    const auto mask=net::session_wire::peer_mask();
    const auto snapshot=shared.value("id",std::string{});
    if(!net::session_wire::connected()||peer<2||peer>4||!session||!(mask&1)||!(mask&(1u<<(peer-1)))||
       snapshot.empty()||snapshot!=net::current_snapshot_id()||net::local_host_left(snapshot))return true;
    const auto origin=building_mixed_identity::opened_file::status();
    building_mixed_identity::opened_file::CurrentWorld world;
    if(!origin.origin_confirmed||!origin.completed_origin||!origin.current_origin_available||
       origin.uuid!=snapshot||!origin.generation||!origin.origin_world_epoch){
        error="Local Client automatic admission requires its current confirmed snapshot origin";return fail(error);
    }
    if(!building_mixed_identity::opened_file::read_completed_world(origin.generation,world,error))return fail(error);
    if(world.uuid!=snapshot||world.generation!=origin.generation||world.world_epoch!=origin.origin_world_epoch||
       net::session_wire::session_id()!=session||net::session_wire::local_peer()!=peer||
       net::session_wire::peer_mask()!=mask||!net::session_wire::connected()){
        error="Local Client automatic admission origin or physical membership changed during confirmation";return fail(error);
    }
    if(!admit_local(false)){error=cause;return false;}
    LOG_INFO("[NativeLobby] Fresh local Client admitted from verified shared snapshot={} session={}",snapshot,session);
    return true;
}

void update_avatars(){
    if(!admitted()){framework_avatar_paths.fill({});framework_member_avatars.clear();return;}
    static auto next=std::chrono::steady_clock::time_point{};
    if(std::chrono::steady_clock::now()<next)return;
    next=std::chrono::steady_clock::now()+std::chrono::seconds(1);
    if(!framework_avatar_attempted){
        framework_avatar_attempted=true;
        framework_avatar_ready=framework_avatars.configure(framework_runtime::paths().data,framework_avatar_error);
        if(!framework_avatar_ready)LOG_WARN("[LobbyAvatars] {}",framework_avatar_error);
    }
    if(!framework_avatar_ready)return;
    std::vector<uint64_t> members;
    std::array<uint64_t,4> slots{};
    if(admitted()){
        if(Config::instance().local_test){
            using Access=void*(*)();using GetId=uint64_t(*)(void*);
            const auto module=net::steam_module();
            const auto access=module?reinterpret_cast<Access>(GetProcAddress(module,"SteamAPI_SteamUser_v023")):nullptr;
            const auto get_id=module?reinterpret_cast<GetId>(GetProcAddress(module,"SteamAPI_ISteamUser_GetSteamID")):nullptr;
            auto* user=access?access():nullptr;
            const auto self=user&&get_id?get_id(user):0;
            const auto peer=net::session_wire::local_peer();
            if(self&&peer>=1&&peer<=4){members.push_back(self);slots[peer-1]=self;}
        }else{
            members=lobby_ui::ordered_members(net::SteamMatchmaking::instance().get_lobby_members(),owner);
            for(size_t i=0;i<slots.size()&&i<members.size();++i)slots[i]=members[i];
        }
    }
    std::string error;
    if(!framework_avatars.set_members(members,error)){
        if(error!=framework_avatar_error)LOG_WARN("[LobbyAvatars] {}",error);
        framework_avatar_error=error;return;
    }
    if(!framework_avatar_error.empty()){LOG_INFO("[LobbyAvatars] Roster recovered");framework_avatar_error.clear();}
    for(size_t slot=0;slot<slots.size();++slot){
        const auto result=slots[slot]?framework_avatars.poll(slots[slot]):net::avatars::Result{};
        const auto path=result.state==net::avatars::State::Ready?result.relative_path:std::string{};
        if(path!=framework_avatar_paths[slot]&&!path.empty())LOG_INFO("[LobbyAvatars] Native image ready slot={} width={} height={}",slot+1,result.width,result.height);
        framework_avatar_paths[slot]=path;
        if(slots[slot])framework_member_avatars[Config::instance().local_test?slot+1:slots[slot]]=path;
        auto& previous=framework_avatar_errors[slot];
        const auto problem=result.state==net::avatars::State::Error?result.cause:std::string{};
        if(problem!=previous){
            if(problem.empty()){if(!previous.empty())LOG_INFO("[LobbyAvatars] Image recovered slot={}",slot+1);}
            else LOG_WARN("[LobbyAvatars] slot={} cause={}",slot+1,problem);
            previous=problem;
        }
    }
}

std::vector<lobby_snapshot::Member> lobby_members(){
    std::vector<lobby_snapshot::Member> members;
    if(!admitted())return members;
    const bool local=Config::instance().local_test;
    const auto add=[&](uint64_t id,std::string name,bool host,bool self){
        lobby_snapshot::Member member;
        member.steam_id=id;member.name=std::move(name);member.host=host;member.self=self;
        const auto status=self?own_status:lobby_progress::status(id);
        member.ready=status.ready&&!host;member.load_phase=status.phase;member.load_percent=status.percent;
        if(const auto avatar=framework_member_avatars.find(id);avatar!=framework_member_avatars.end())member.avatar_path=avatar->second;
        members.push_back(std::move(member));
    };
    if(local){
        const auto mask=net::session_wire::peer_mask();
        for(uint64_t slot=1;slot<=4;++slot)if(mask&(1u<<(slot-1)))add(slot,"Player "+std::to_string(slot),slot==1,net::session_wire::local_peer()==slot);
    }else{
        const auto self=net::SteamNetworking::instance().local_steam_id();
        for(const auto id:lobby_ui::ordered_members(net::SteamMatchmaking::instance().get_lobby_members(),owner)){
            const auto name=steam_name(id);
            add(id,name.empty()?"Player":name,id==owner,id==self);
        }
    }
    return members;
}

bool open_world_picker(){
    if(ui_mode!=2||pending||load_attempted||!lobby_host())return fail("world selection rejected: Host with idle Title lobby required");
    choosing=true;begin_save_cache_refresh();
    const auto hidden=view_show(false,false);
    if(hidden){choosing=false;return fail("native world selection lobby hide failed exception="+std::to_string(hidden));}
    const auto shown=view_show(true,true);
    if(shown){choosing=false;return fail("native world selection browser show failed exception="+std::to_string(shown));}
    return true;
}

bool open_native_new_world(){
    if(ui_mode!=2||pending||load_attempted||framework_creating_world||framework_new_world_requested||!lobby_host())
        return fail("New World requires the current idle Title Host lobby");
    framework_new_world_owner=ui_owner;framework_new_world_generation=generation;
    framework_new_world_requested=true;return true;
}

bool render_native_new_world(std::string& error){
    if(!framework_new_world_requested)return true;
    framework_new_world_requested=false;
    if(ui_owner!=framework_new_world_owner||generation!=framework_new_world_generation||ui_mode!=2||
       pending||load_attempted||framework_creating_world||!lobby_host()){
        error="New World UI callback owner or admission changed before native launch; no replay";return fail(error);
    }
    const auto receipt=framework_request("ui.new_world",nlohmann::json::object());
    framework_new_world_receipt=receipt;
    const auto state=receipt.value("status",std::string{});
    if(state=="rejected"&&receipt.contains("confirmed")&&receipt.at("confirmed").is_boolean()&&!receipt.at("confirmed").get<bool>()&&
       receipt.contains("attempted")&&receipt.at("attempted").is_boolean()&&!receipt.at("attempted").get<bool>()&&
       receipt.contains("cause")&&receipt.at("cause").is_string()&&!receipt.at("cause").get_ref<const std::string&>().empty()){
        // An unattempted rejection ends this action without invalidating the update loop.
        const auto detail="New World native wizard handoff was not confirmed: "+receipt.dump();
        const bool action_failed=!fail(detail);
        framework_last_action["handler_failed"]=action_failed;
        framework_last_action["callback_pending"]=false;
        framework_last_action["error"]=detail;
        note(lobby_snapshot::Reason::ActionFailed);
        // The recorded action failure is handled; only the render callback succeeds.
        error.clear();return action_failed;
    }
    if(!receipt.value("confirmed",false)||(state!="opened"&&state!="already_open")||
       receipt.value("mode",0)!=2||receipt.value("window",std::string{})!="NewGame"||!receipt.value("visible",false))
        {error="New World native wizard handoff was not confirmed: "+receipt.dump();return fail(error);}
    framework_creating_world=true;choosing=false;cause.clear();ui_status="Host is creating a world";
    if(view_show(false,false)||view_show(true,false))return fail("New World native wizard opened but Multiplayer could not be hidden; no launch replay");
    return true;
}

bool observe_native_new_world(bool title_active,bool ingame_active,std::string& error){
    if(!framework_creating_world)return true;
    if(ingame_active){framework_creating_world=false;return true;}
    if(!title_active)return true;
    native::WorldStatus activity;
    if(!native::read_world_status(activity,error)){
        error="New World transition observation failed: "+error;return fail(error);
    }
    // The original Create command can request InGame before the cached UI mode changes.
    if(activity.active_mode_index!=2||activity.requested_mode_index!=2||activity.title_transition_pending)return true;
    const auto receipt=framework_request("ui.new_world",{{"observe",true}});
    framework_new_world_observation=receipt;
    if(!receipt.value("confirmed",false)||receipt.value("status",std::string{})!="observed"||
       receipt.value("attempted",true)||receipt.value("mode",0)!=2||receipt.value("window",std::string{})!="NewGame"){
        error="New World visibility observation failed: "+receipt.dump();return fail(error);
    }
    if(receipt.at("visible").get<bool>())return true;
    framework_creating_world=false;
    if(lobby_host()&&!pending&&!load_attempted&&!open_world_picker()){error=cause;return false;}
    return true;
}

bool process_host_world_picker_request(bool title_active,std::string& error){
    if(!host_world_pick_requested)return true;
    host_world_pick_requested=false;
    if(title_active&&lobby_host()&&!pending&&!load_attempted&&!current_host_world&&selected_world.empty()&&selected_file.empty()){
        if(!open_world_picker()){error=cause;return false;}
    }
    return true;
}

nlohmann::json player_names(){
    auto names=nlohmann::json::array();
    for(const auto& member:lobby_members())names.push_back(member.name+(member.self?" (You)":"")+(member.host?" - Host":""));
    return names;
}
// The name the lobby shows for its world; empty while the Host has not chosen one.
std::string lobby_world_name(){
    if(!selected_world.empty())return selected_world;
    if(!admitted()||lobby_host())return {};
    if(Config::instance().local_test){
        // The relay carries no lobby metadata between the two processes.
        const auto phase=lobby_progress::remote_phase();
        return framework_ordered_selected||(phase!=lobby_presentation::Phase::Choosing&&phase!=lobby_presentation::Phase::Creating)?"Shared world":"";
    }
    const auto name=net::SteamMatchmaking::instance().get_lobby_data(net::lobby::key_world);
    return world_selection::valid_name(name)&&name!=net::lobby::world_unselected?name:std::string{};
}

lobby_snapshot::List list_view(){
    using Kind=lobby_snapshot::List::Kind;
    lobby_snapshot::List list;
    if(!framework_browser)return list;
    list.kind=choosing?Kind::Worlds:Kind::Lobbies;
    list.page=list_page;list.pending=list_pending;list.status=list_status;
    const auto count=choosing?saved_worlds.size():discovered.size();
    list.previous=list_page>0;list.next=(list_page+1)*lobby_ui::page_size<count;
    for(size_t index=list_page*lobby_ui::page_size;index<count&&list.rows.size()<lobby_ui::page_size;++index){
        if(choosing){list.rows.push_back({saved_worlds[index],{},!list_pending});continue;}
        const auto& row=discovered[index];
        const char* state=row.state=="open"?"Open":row.state=="preparing"?"Starting":row.state=="playing"?"Playing":row.state=="leaving"?"Closing":"Unavailable";
        const auto world=row.save_name==net::lobby::world_unselected||row.save_name.empty()?std::string("Choosing a world"):row.save_name;
        list.rows.push_back({row.host_name.empty()?"Unknown host":row.host_name,
            world+" - "+(row.state=="unavailable"?std::string{}:std::to_string(row.player_count)+"/"+std::to_string(row.max_players)+" players - ")+state,
            !pending&&!admitted()&&!list_pending&&net::lobby::row_joinable(row.state,row.player_count,row.max_players)});
    }
    return list;
}

// What the two update paths know about this frame; everything else comes from the lobby itself.
struct Frame {
    lobby_snapshot::Screen screen=lobby_snapshot::Screen::Entry;
    lobby_snapshot::Message failure;
    lobby_snapshot::Transfer transfer;
    bool title=false,in_game=false;
    bool settled=false;  // no world is prepared and no member is being admitted
    bool can_leave=false;
};

const char* screen_name(lobby_snapshot::Screen screen){
    static constexpr std::array<const char*,7> names{"entry","connecting","lobby","loading","playing","leaving","failed"};
    return names.at(size_t(screen));
}
// Opens the window for something the player has to see and closes it once when the shared world runs.
void follow_frame(const Frame& frame){
    using lobby_snapshot::Screen;
    static Screen screen=Screen::Entry;
    static lobby_snapshot::Reason failure=lobby_snapshot::Reason::None;
    static uint64_t invite=0;
    if(frame.screen!=screen){
        LOG_INFO("[NativeLobby] Screen {} to {}",screen_name(screen),screen_name(frame.screen));
        if(frame.screen==Screen::Loading||frame.screen==Screen::Failed){framework_open=true;framework_browser=choosing=false;}
        if(frame.screen==Screen::Playing){framework_open=framework_browser=choosing=false;}
        screen=frame.screen;
    }
    if(frame.failure.reason!=failure){
        failure=frame.failure.reason;
        if(frame.failure){framework_open=true;LOG_ERROR("[NativeLobby] Session ended: {}",frame.failure.text);}
    }
    const auto held=steam_invite.held()?steam_invite.lobby_id():0;
    if(held!=invite){invite=held;if(held){framework_open=true;framework_browser=choosing=false;}}
}

void show_lobby(const Frame& frame){
    using lobby_snapshot::Screen;
    auto& mm=net::SteamMatchmaking::instance();
    const bool local=Config::instance().local_test,member=admitted(),host=lobby_host();
    if(frame.screen!=Screen::Lobby)own_ready=false;
    follow_frame(frame);
    if(notice&&lobby_snapshot::in_lobby(frame.screen)&&std::chrono::steady_clock::now()-notice_since>notice_time)notice={};
    update_avatars();
    lobby_snapshot::Snapshot view;
    view.screen=frame.screen;
    view.role=pending?(admission_host?lobby_snapshot::Role::Host:lobby_snapshot::Role::Client):!member?lobby_snapshot::Role::None:
        host?lobby_snapshot::Role::Host:lobby_snapshot::Role::Client;
    view.visibility=host?framework_visibility:lobby_snapshot::Visibility::Unknown;
    view.in_game=frame.in_game;view.local_test=local;
    view.build_version=MOD_VERSION;view.locked_notice=framework_runtime::locked_notice();
    view.lobby_id=!member?0:local?net::relay_lobby_id:mm.current_lobby_id();
    view.members=lobby_members();
    for(const auto& entry:view.members)if(entry.host)view.host_name=entry.name;
    view.world_name=member?lobby_world_name():std::string{};
    view.failure=frame.failure;view.notice=notice;view.transfer=frame.transfer;
    if(steam_invite.held())view.invite={steam_invite.lobby_id(),steam_invite.from()};
    if(frame.screen==Screen::Entry||frame.screen==Screen::Lobby)view.list=list_view();
    view.chat=chat_view();
    auto& can=view.actions;
    const bool idle=frame.screen==Screen::Entry&&frame.title&&view.locked_notice.empty();
    can.host=can.host_public=can.join=idle;
    can.search=idle&&!local&&!list_pending;
    const bool lobby=frame.screen==Screen::Lobby&&member&&frame.settled;
    can.choose_world=can.new_world=lobby&&host&&frame.title&&!load_attempted&&!framework_creating_world&&!framework_new_world_requested;
    can.start=lobby&&host&&!load_attempted&&!publication_failed&&(current_host_world||!selected_file.empty());
    can.ready=frame.screen==Screen::Lobby&&member&&!host&&!view.world_name.empty();
    const auto* model=lobby_model();
    can.invite=steam_lobby()&&model&&model->can(net::lobby::Action::Invite);
    can.leave=frame.can_leave;
    can.cancel=pending;
    lobby_view=std::move(view);
    render_snapshot();
}

void dispatch_action(void* mode,std::string cmd);
// Applies what the lobby model reached since the last frame: an admission that finished or failed.
void sync_steam_lobby(){
    auto* model=lobby_model();
    if(!model){pending=false;return;}
    using net::lobby::State;using net::lobby::Cause;
    const auto state=model->state();
    pending=state==State::Admitting;
    if(!admission_running||state==State::Admitting)return;
    admission_running=false;
    const auto cause_kind=model->cause();
    // A refused metadata write leaves the lobby joined; every other failure leaves no lobby behind.
    const bool joined=state==State::Open||state==State::Preparing||state==State::Playing||(cause_kind==Cause::MetadataFailed&&model->in_lobby());
    const auto id=joined?model->lobby_id():uint64_t{};
    for(auto& [token,receipt]:route_receipts)if(receipt.value("admission_generation",uint64_t{})==admission_generation){
        receipt["callback_pending"]=false;receipt["callback_completed"]=true;receipt["backend_confirmed"]=joined&&id!=0;receipt["steam_lobby_id"]=id;
    }
    if(!joined){
        fail(model->detail());
        notice=lobby_messages::lobby_message(cause_kind,model->refusal(),model->detail(),admission_host);
        framework_open=true;ui_status=notice.text;
        // No session exists yet, so the lobby returns to Idle and the player can try again.
        model->left();
        return;
    }
    cause.clear();notice={};
    Config::instance().is_host=admission_host;owner=net::SteamMatchmaking::instance().host_steam_id();ui_status="Lobby open";
    net::chat::Runtime::instance().set_lobby_admitted(true);chat_error.clear();chat_last_sequence=0;chat_draft_clear_failed=false;
    if(admission_host)framework_visibility=admission_public?lobby_snapshot::Visibility::Public:lobby_snapshot::Visibility::Friends;
    if(cause_kind==Cause::MetadataFailed){metadata_failure(model->detail());return;}
    if(admission_host)host_world_pick_requested=ui_mode==2&&selected_world.empty()&&!current_host_world;
}

// One call per frame on either transport with what the game knows; the model publishes the lobby state and watches the lobby.
void update_lobby_model(const net::lobby::Progress& progress,bool leaving){
    auto* model=lobby_model();
    if(!model)return;
    const auto now=std::chrono::steady_clock::now();
    if(leaving)model->leave(now);
    model->update(progress,now);
    // The local lobby is admitted synchronously in admit_local().
    if(steam_lobby())sync_steam_lobby();
    if(model->cause()==net::lobby::Cause::MetadataFailed&&!publication_failed)metadata_failure(model->detail());
}

// Starts a create or join on Steam. The result arrives through sync_steam_lobby().
void begin_admission(bool host,bool public_lobby,uint64_t lobby_id){
    auto& mm=net::SteamMatchmaking::instance();
    auto& steam=net::SteamNetworking::instance();
    if(!steam.init()||!mm.init()){fail("Steam lobby interface unavailable",lobby_snapshot::Reason::SteamUnavailable);return;}
    auto* model=lobby_model();
    if(!model){fail("Multiplayer build identity unavailable; Steam session refused");return;}
    // A lobby that failed or finished leaving without its game-side confirmation must not block a new one.
    if(model->state()!=net::lobby::State::Idle&&!mm.in_lobby())model->left();
    cause.clear();notice={};ui_status="Connecting";admission_generation=++generation;
    framework_browser=choosing=false;
    const auto now=std::chrono::steady_clock::now();
    std::string refusal;
    if(!(host?model->host(public_lobby,steam.get_persona_name(steam.local_steam_id()),now,refusal):model->join(lobby_id,now,refusal))){fail(refusal);return;}
    admission_running=true;admission_host=host;admission_public=public_lobby;
    sync_steam_lobby();
}

// One invite per frame. The Title screen hands it to the normal admission; next to a running world or
// another lobby the player answers it first.
void process_steam_invite(bool title,bool in_game){
    using net::launch_invite::Readiness;using net::launch_invite::Result;
    const auto readiness=title?Readiness::Title:in_game?Readiness::InGame:Readiness::Loading;
    const auto* model=lobby_model();
    uint64_t target=0;
    const bool idle=!pending&&!admitted()&&!framework_ordered_selected&&!lobby_prepare::leaving();
    const auto result=steam_invite.poll(readiness,idle,model?model->target():0,std::chrono::steady_clock::now(),target);
    if(result==Result::Expired){note(lobby_snapshot::Reason::InviteExpired);framework_open=true;}
    if(result!=Result::Ready)return;
    framework_open=true;last_command="MT2MPJoin";++command_count;
    if(!framework_runtime::locked_notice().empty()){LOG_WARN("[NativeLobby] Steam invite refused in locked mode: {}",framework_runtime::locked_notice());return;}
    LOG_INFO("[NativeLobby] Joining lobby {} from a Steam invite",target);
    begin_admission(false,false,target);
}

// Steam work that both update paths need every frame, also while the shared world runs.
void steam_service(bool playing,bool preparing,bool unavailable){
    auto& mm=net::SteamMatchmaking::instance();
    using net::launch_invite::Source;
    if(steam_lobby()&&!steam_invite_handler_bound){
        mm.set_invite_handler([](uint64_t lobby_id,uint64_t friend_id){
            steam_invite.offer(lobby_id,friend_id&&net::SteamNetworking::instance().init()?steam_name(friend_id):std::string{},Source::Callback,std::chrono::steady_clock::now());
        });
        steam_invite_handler_bound=true;
        // Steam starts a closed game with "+connect_lobby <lobby ID>" for an accepted invite.
        uint64_t launch_lobby=0;std::string launch_error;
        if(!net::launch_invite::parse(GetCommandLineW(),launch_lobby,launch_argument_found,launch_error))LOG_ERROR("[LaunchInvite] Launch argument ignored: {}",launch_error);
        else if(launch_argument_found)steam_invite.offer(launch_lobby,{},Source::CommandLine,std::chrono::steady_clock::now());
    }
    mm.poll();
    if(!steam_lobby())return;
    // A launcher between Steam and the game can drop the argument; Steam still knows it.
    if(!launch_argument_found&&!launch_parameters_read&&net::SteamNetworking::instance().local_steam_id()){
        launch_parameters_read=true;
        const auto parameters=mm.launch_parameters();
        uint64_t launch_lobby=0;bool found=false;std::string launch_error;
        if(!net::launch_invite::parse(std::wstring(parameters.begin(),parameters.end()),launch_lobby,found,launch_error))LOG_ERROR("[LaunchInvite] Steam launch parameters ignored: {}",launch_error);
        else if(found)steam_invite.offer(launch_lobby,{},Source::CommandLine,std::chrono::steady_clock::now());
    }
    if(mm.in_lobby()&&!owner){owner=mm.host_steam_id();Config::instance().is_host=owner!=0&&owner==net::SteamNetworking::instance().local_steam_id();}
    mm.update_rich_presence(true,playing,preparing,unavailable,owner);
}

void open_invite_dialog(){
    using lobby_snapshot::Reason;
    auto& mm=net::SteamMatchmaking::instance();
    const auto* model=lobby_model();
    if(!mm.in_lobby()||!mm.current_lobby_id()||!model||!model->can(net::lobby::Action::Invite)){fail("Steam invite dialog rejected: the lobby takes no new player now",Reason::InviteUnavailable);return;}
    using Access=void*(*)();using Enabled=bool(*)(void*);using Invite=void(*)(void*,uint64_t);
    const auto steam=net::steam_module();
    const auto symbol=[&](const char* name){
        const auto found=steam?GetProcAddress(steam,name):nullptr;
        if(!found)LOG_ERROR("[NativeLobby] Steam invite dialog: missing export {}",name);
        return found;
    };
    const auto friends=reinterpret_cast<Access>(symbol("SteamAPI_SteamFriends_v018"));
    const auto utils=reinterpret_cast<Access>(symbol("SteamAPI_SteamUtils_v010"));
    const auto enabled=reinterpret_cast<Enabled>(symbol("SteamAPI_ISteamUtils_IsOverlayEnabled"));
    const auto invite=reinterpret_cast<Invite>(symbol("SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog"));
    auto* f=friends?friends():nullptr;auto* u=utils?utils():nullptr;
    if(!f||!u||!enabled||!invite){fail("Steam invite dialog unavailable: Steam interface incomplete",Reason::InviteUnavailable);return;}
    if(!enabled(u)){fail("Steam invite dialog unavailable: overlay disabled",Reason::OverlayDisabled);return;}
    invite(f,mm.current_lobby_id());cause.clear();ui_status="Steam invite dialog requested";
    LOG_INFO("[NativeLobby] Steam invite dialog requested; recipient selection and delivery not confirmed");
}

void leave_session(){
    std::string error;
    if(!lobby_prepare::leave(error)){fail("native Leave failed: "+error,lobby_snapshot::Reason::LeaveWaits);return;}
    ++generation;pending=false;choosing=framework_browser=false;ui_status="Leaving session";
}

void dispatch_action(void* mode,std::string cmd) {
    using lobby_snapshot::Reason;
    if(GetCurrentThreadId()!=thread||mode!=ui_owner){fail("Framework lobby action outside bound mode/thread");return;}
    ++command_count;last_command=cmd;
    LOG_INFO("[NativeLobby] Lobby action={} mode={} pending={} admitted={}",cmd,ui_mode,pending,admitted());
    if(cmd!="MT2MPChatSend")notice={};
    struct Scope{Scope(){dispatching=true;}~Scope(){dispatching=false;}}scope;
    auto& mm=net::SteamMatchmaking::instance();
    // Locked mode keeps navigation and closes every path into a lobby, Steam invites included.
    if(!framework_runtime::locked_notice().empty()&&cmd!="MT2MPLeave"&&cmd!="MT2MPListBack"&&cmd!="MT2MPListPrevious"&&cmd!="MT2MPListNext"&&cmd!="MT2MPDismissInvite"){
        LOG_WARN("[NativeLobby] Lobby action={} refused in locked mode: {}",cmd,framework_runtime::locked_notice());return;
    }
    if(publication_failed&&cmd!="MT2MPLeave"&&cmd!="MT2MPChatSend"&&cmd!="MT2MPAcceptInvite"&&cmd!="MT2MPDismissInvite"){
        fail("Host metadata unavailable: "+publication_error,Reason::LobbyDataRejected);return;
    }
    if(cmd=="MT2MPChatSend"){const auto failed=command_failures;if(!send_chat()&&command_failures==failed)++command_failures;return;}
    if(cmd=="MT2MPRefresh"&&choosing){begin_save_cache_refresh();return;}
    if(cmd=="MT2MPSearch"||cmd=="MT2MPRefresh"){
        if(ui_mode!=2||pending||admitted()||list_pending){fail("native discovery requires idle Title and no pending request");return;}
        if(!net::SteamNetworking::instance().init()||!mm.init()){fail("Steam discovery interface unavailable",Reason::SteamUnavailable);return;}
        framework_open=framework_browser=true;choosing=false;
        list_pending=true;list_callback_completed=list_callback_ok=false;cause.clear();list_page=0;selected_lobby=0;discovered.clear();list_status="Looking for lobbies";const auto current=++list_generation;
        mm.request_lobby_list([current](bool okay,const std::vector<net::LobbyInfo>& rows){
            if(current!=list_generation){LOG_WARN("[NativeLobby] Stale discovery callback discarded generation={}",current);return;}
            list_pending=false;list_callback_completed=true;list_callback_ok=okay;discovered=rows;list_page=0;
            list_status=okay?(rows.empty()?"No public lobbies right now":"Public lobbies: "+std::to_string(rows.size())):"";
            if(!okay){LOG_ERROR("[NativeLobby] Steam discovery callback failed; see SDK callback/timeout cause");note(Reason::SearchFailed);}
            for(auto& [token,receipt]:route_receipts)if(receipt.value("discovery_generation",uint64_t{})==current){receipt["callback_pending"]=false;receipt["callback_completed"]=true;receipt["backend_confirmed"]=okay;receipt["lobby_count"]=rows.size();}
        });return;
    }
    if(cmd=="MT2MPListBack"){choosing=framework_browser=false;return;}
    if(cmd=="MT2MPListPrevious"||cmd=="MT2MPListNext"){
        if(list_pending){fail("native discovery page awaits callback");return;}
        if(cmd=="MT2MPListPrevious"){if(list_page) --list_page;}
        else if((list_page+1)*lobby_ui::page_size<(choosing?saved_worlds.size():discovered.size()))++list_page;return;
    }
    if(cmd.size()==10&&cmd.starts_with("MT2MPList")&&cmd.back()>='0'&&size_t(cmd.back()-'0')<lobby_ui::page_size){
        const auto index=list_page*lobby_ui::page_size+size_t(cmd.back()-'0');
        if(choosing){
            if(index>=saved_worlds.size()){fail("native selected world absent from current list");return;}
            select_world(mode,"Connect "+saved_worlds[index]);return;
        }
        if(ui_mode!=2||pending||admitted()){fail("lobby row Join requires idle Title and no pending admission or active lobby");return;}
        if(list_pending||index>=discovered.size()){fail("native selected lobby is not in completed current discovery");return;}
        const auto& row=discovered[index];
        if(!net::lobby::row_joinable(row.state,row.player_count,row.max_players)){
            fail("native selected lobby is not ready to join or has no free slot",net::lobby::joinable_state(row.state)?Reason::LobbyFull:Reason::LobbyClosed);return;
        }
        selected_lobby=row.lobby_id;
        begin_admission(false,false,selected_lobby);return;
    }
    if(cmd=="MT2MPPickWorld") {open_world_picker();return;}
    if(cmd=="MT2MPNewWorld") {open_native_new_world();return;}
    if(cmd=="MT2MPHost"||cmd=="MT2MPHostPublic"||cmd=="MT2MPJoin") {
        if(ui_mode!=2||pending||admitted()){fail("lobby admission rejected: idle Title and no active lobby required");return;}
        if(Config::instance().local_test){admit_local(cmd!="MT2MPJoin");return;}
        if(cmd!="MT2MPJoin"){begin_admission(true,cmd=="MT2MPHostPublic",0);return;}
        std::string id;uint64_t number=0;
        if(!input_text("lobby_id",id,20)){fail("native lobby ID field unreadable");return;}
        // A copied ID often brings a space along.
        id.erase(std::remove_if(id.begin(),id.end(),[](unsigned char ch){return ch==' '||ch=='\t'||ch=='\r'||ch=='\n';}),id.end());
        const auto parse=std::from_chars(id.data(),id.data()+id.size(),number);
        if(parse.ec!=std::errc{}||parse.ptr!=id.data()+id.size()||!net::launch_invite::is_lobby_id(number)){
            note(Reason::InvalidLobbyId);ui_status="Invalid lobby ID";LOG_WARN("[NativeLobby] Typed lobby ID is not a Steam lobby ID length={}",id.size());return;
        }
        begin_admission(false,false,number);return;
    }
    if(cmd=="MT2MPStart"||cmd=="MT2MPPrepare") {std::string error;start_host_world(error);return;}
    if(cmd=="MT2MPReady") {
        if(!admitted()||lobby_host()||lobby_view.screen!=lobby_snapshot::Screen::Lobby){fail("Ready requires a joined Client in an open lobby");return;}
        own_ready=!own_ready;LOG_INFO("[NativeLobby] Ready={}",own_ready);return;
    }
    if(cmd=="MT2MPCancel"||(cmd=="MT2MPLeave"&&pending)) {
        if(!pending){LOG_INFO("[NativeLobby] Cancel came after the admission had finished");return;}
        // Steam answers a cancelled admission later; the matchmaking then leaves that lobby again.
        if(auto* model=lobby_model())model->leave(std::chrono::steady_clock::now());
        ++generation;admission_running=false;pending=false;ui_status="Multiplayer";
        for(auto& [token,receipt]:route_receipts)if(receipt.value("admission_generation",uint64_t{})==admission_generation){
            receipt["callback_pending"]=false;receipt["callback_completed"]=true;receipt["backend_confirmed"]=false;
        }
        return;
    }
    if(cmd=="MT2MPLeave") {leave_session();return;}
    if(cmd=="MT2MPAcceptInvite") {
        if(!steam_invite.accept()){fail("no Steam invite waits for an answer");return;}
        // The Title screen joins the accepted lobby by itself as soon as this one is left.
        if(admitted()||framework_ordered_selected)leave_session();
        // A solo world stays open: closing it here could lose what the player has not saved.
        else if(ui_mode==3)note(Reason::InviteWaits);
        return;
    }
    if(cmd=="MT2MPDismissInvite") {if(!steam_invite.dismiss())fail("no Steam invite waits for an answer");return;}
    if(cmd=="MT2MPInvite") {open_invite_dialog();return;}
    fail("unknown native lobby command "+cmd);
}
