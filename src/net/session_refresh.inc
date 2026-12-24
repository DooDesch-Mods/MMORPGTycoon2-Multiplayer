bool membership_pending(){
    return local()?local_membership_pending():bound&&!ended&&latched_pending;
}
bool start_blocked(){
    return local()?local_membership_pending():bound&&!ended&&latched_start_blocked;
}
uint8_t membership_retirement_mask(){
    return local()?local_membership_retirement_mask():latched_retirement;
}
void hold_departures(bool enabled){
    if(local())hold_local_departures(enabled);else departure_hold.enable(enabled);
}
uint8_t held_departure(){return local()?held_local_departure():departure_hold.remaining();}
void release_departure(){if(local())release_local_departure();else departure_hold.release();}
bool retain_members(uint8_t remaining,std::string& error){
    if(local())return retain_local_members(remaining,error);
    if(!bound||ended||!wire||restart_pending){error="Steam member list needs its running session";return false;}
    if(remaining==mask||(remaining&~mask)||!(remaining&1u)||!(remaining&(1u<<(own-1)))){
        error="Remaining Steam members are no smaller part of this session";return false;
    }
    if(own==1&&remaining!=live_retirement_mask()){error="Remaining Steam members differ from the observed departure";return false;}
    before_retain=RetainUndo{ids,joins,mask};
    // A Client can learn of the departure from the Host before its own lobby view shows it.
    for(size_t slot=1;slot<ids.size();++slot)if(ids[slot]&&!(remaining&(1u<<(slot-1)))){
        const auto id=ids[slot];
        if(std::none_of(lost_members.begin(),lost_members.end(),[&](const LostMember& lost){return lost.id==id;}))lost_members.push_back({id,joins[slot]});
        for(size_t i=1;i<observed_slots.size();++i)if(observed_slots[i]==id)observed_slots[i]=observed_joins[i]=0;
    }
    ids=membership::remaining(ids,remaining);joins=membership::remaining(joins,remaining);mask=remaining;latch_membership();
    LOG_NET_INFO("[SessionWire] Session goes on with members mask={} session={}",mask,current_session);
    error.clear();return true;
}
void undo_retain_members(){
    if(local()){undo_retain_local_members();return;}
    if(!before_retain)return;
    ids=before_retain->ids;joins=before_retain->joins;mask=before_retain->mask;before_retain.reset();latch_membership();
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
