bool membership_pending(){
    return local()?local_membership_pending():bound&&!ended&&latched_pending;
}
bool start_blocked(){
    return local()?local_membership_pending():bound&&!ended&&latched_start_blocked;
}
uint8_t membership_retirement_mask(){
    return local()?local_membership_retirement_mask():latched_retirement;
}
bool retire_world(std::string& error){
    if(!actions_suspended){error="wire world retirement requires suspended actions";return false;}
    if(current_world_epoch()){error="wire world retirement requires invalidated snapshot authority";return false;}
    if(local()){
        if(!retire_local_action_handler(error))return false;
        retire_local_membership();error.clear();return true;
    }
    handlers.erase(9);refresh_allowed=true;error.clear();return true;
}
bool refresh_membership(std::string& error){
    if(local())return refresh_local_membership(error);
    try{
        if(bound&&!ended&&own==1&&actions_suspended&&!current_world_epoch()&&!refresh_allowed&&
           current_session==last_refresh_session&&!pending_session){error.clear();return true;}
        if(!bound||ended||own!=1||!refresh_allowed||!actions_suspended||current_world_epoch())
            return fail("Steam membership refresh requires retired Host world and action handler",error);
        auto& mm=SteamMatchmaking::instance();
        std::string cause;membership::Slots slots,numbers;
        if(!actual_members(SteamNetworking::instance().local_steam_id(),slots,numbers,cause))return fail(cause,error);
        if(mm.current_lobby_id()!=lobby||slots[1]!=ids[1])return fail("Steam membership refresh original Host/lobby lost",error);
        if(!pending_session){
            pending_session=nonce();
            if(pending_session==current_session)return fail("Steam membership nonce repeated; no publication attempted",error);
            const auto text=membership::encode({lobby,pending_session,slots,numbers},own_build).dump();
            if(!mm.publish_lobby_data("mt2mp_session",text,cause))return fail(cause,error);
        }
        if(!binding(error,false))return false;
        if(pending_session){error="info: awaiting refreshed Host metadata readback";return false;}
        error.clear();return true;
    }catch(const std::exception& cause){return fail(cause.what(),error);}
}
