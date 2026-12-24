bool ordered_render(const OrderedView& view,const MT2FW_MT2_StepReceipt* receipt,std::string& error);
bool ordered_tick(const OrderedView& view,const MT2FW_MT2_StepReceipt& receipt,std::string& error){
    if(!image||thread!=GetCurrentThreadId()||!ordered_service_receipt(receipt,thread)){
        error="Ordered lobby UI requires its actual bound Step service callback";return false;
    }
    return ordered_render(view,&receipt,error);
}
bool ordered_tick_unbound(const OrderedView& view,std::string& error){
    if(!image||thread!=GetCurrentThreadId()){error="Ordered lobby UI before binding requires its game thread";return false;}
    return ordered_render(view,nullptr,error);
}
bool ordered_render(const OrderedView& view,const MT2FW_MT2_StepReceipt* receipt,std::string& error){
    framework_ordered_selected=true;
    const bool failed=!view.failure.empty();
    steam_service(view.started&&!view.leaving&&!failed,!view.started,publication_failed||view.leaving||failed||!net::session_wire::connected());
    const bool session_ready=view.admission_ready&&view.started&&!view.leaving&&!failed&&view.admission_error.empty()&&
        receipt&&receipt->phase==MT2FW_MT2_STEP_HELD;
    if(steam_lobby()&&net::SteamMatchmaking::instance().in_lobby()){
        net::lobby::Progress progress;
        progress.preparing=true;progress.playing=view.admission_ready;progress.session_ready=session_ready;progress.leaving=view.leaving;
        // The running world goes on after a player could not be added, but no other player can join it any more.
        progress.failure=failed?view.failure:view.admission_error;
        update_lobby_model(progress,view.leaving);
    }
    static std::string admission_error;
    if(admission_error!=view.admission_error){
        admission_error=view.admission_error;
        if(!admission_error.empty()){LOG_ERROR("[NativeLobby] Player not added: {}",admission_error);note(lobby_snapshot::Reason::PlayerNotAdded);framework_open=true;}
    }
    native::WorldStatus world;
    if(!native::read_world_status(world,error))return false;
    const bool title_active=world.active_mode_index==2&&!world.title_transition_pending;
    const bool ingame_active=world.active_mode_index==3&&native::in_game();
    if(steam_lobby())process_steam_invite(title_active,ingame_active);
    if(!title_active&&!ingame_active){
        ui_owner=nullptr;ui_mode=-1;framework_ready=false;framework_observed_open=false;framework_visibility_known=false;
        error.clear();return true;
    }
    void* game=nullptr;void* mode=nullptr;void* active=nullptr;
    if(!read(reinterpret_cast<void*>(image),0x13eb8f0,game)||!read(game,title_active?0x350:0x358,mode)||!read(game,0x28,active)||mode!=active){
        error="Ordered lobby UI owner differs from actual active mode";return false;
    }
    if(ui_owner!=mode||ui_mode!=world.active_mode_index){
        ui_owner=mode;ui_mode=world.active_mode_index;framework_ready=false;framework_observed_open=false;framework_visibility_known=false;
    }
    if(title_active)title=mode;
    framework_browser=false;choosing=false;
    using lobby_snapshot::Screen;
    const bool host=lobby_host(),adding=view.phase=="preparing_membership";
    Frame frame;
    frame.title=title_active;frame.in_game=ingame_active;
    frame.can_leave=!view.leaving&&(!failed||view.terminal_exit_ready);
    if(failed){
        const auto* model=lobby_model();
        const auto why=model?model->cause():net::lobby::Cause::None;
        using net::lobby::Cause;
        // The lobby knows whether the Host closed it; the transport only sees a silent peer.
        frame.failure=why==Cause::HostLeft||why==Cause::HostLost||why==Cause::LobbyLost?lobby_messages::lobby_message(why,model->refusal(),model->detail(),host):
            lobby_messages::session_message(view.failure,view.failed_phase,host);
    }
    frame.screen=view.leaving?Screen::Leaving:failed?Screen::Failed:view.started&&!adding?Screen::Playing:Screen::Loading;
    lobby_presentation::Bytes bytes;
    if(frame.screen==Screen::Loading){
        const auto shared=net::snapshot_progress();
        bytes={shared.value(host?"bytes_acknowledged_min":"bytes_written",uint64_t{}),shared.value("bytes_total",uint64_t{}),shared.value("bytes_per_second",uint64_t{})};
        frame.transfer=lobby_presentation::describe_startup(host,view.phase,bytes);
    }
    own_status=lobby_presentation::startup_status(host,failed,view.phase,bytes);
    if(!view.leaving)lobby_progress::publish_status(admitted(),own_status);
    ui_status=frame.failure?frame.failure.text:frame.screen==Screen::Playing?"Playing together":frame.screen==Screen::Leaving?"Leaving session":frame.transfer.heading;
    // Before binding there is no service receipt; a recorded failure is then already final.
    const bool terminal=receipt?receipt->phase==MT2FW_MT2_STEP_FAILED:!view.failure.empty();
    if(!terminal&&!process_panel_toggle(true,error))return false;
    show_lobby(frame);
    if(view.leaving||(!terminal&&!view.failure.empty()&&!view.terminal_exit_ready)){error.clear();return true;}
    return framework_process_action(error);
}
