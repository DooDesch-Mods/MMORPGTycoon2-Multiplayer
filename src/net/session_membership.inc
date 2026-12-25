namespace membership=session_binding;
uint64_t current_session=0,local_instance=0,pending_session=0,last_refresh_session=0;
bool refresh_allowed=false,restart_pending=false;
membership::Slots observed_slots{},observed_joins{},joins{};
// This process's number for its current stay in the lobby; the member data key carries it to the others.
uint64_t own_join=0;
constexpr const char* join_key="mt2mp_join";
// Slots of this epoch already recorded as departed, and whether this epoch ever completed its handshake.
uint8_t followed_departed=0;
bool epoch_connected=false;
// Membership as the last wire tick saw it. Game-thread readers use this view, so a lobby change
// observed by a send or binding read in the middle of a native step reaches them only at a tick boundary.
bool latched_pending=false,latched_start_blocked=false;
uint8_t latched_retirement=0;
DepartureHold departure_hold;
// The slots this epoch began with. Departed members stay in the published metadata until the next epoch.
membership::Slots epoch_slots{};
struct RetainUndo {membership::Slots ids{},joins{};uint8_t mask=0;};
std::optional<RetainUndo> before_retain;
bool live_membership_pending(){return bound&&!ended&&(restart_pending||!membership::same_members(observed_slots,ids));}
bool member_joined(){
    return restart_pending||std::any_of(observed_slots.begin()+1,observed_slots.end(),[](uint64_t id){
        return id&&std::find(ids.begin()+1,ids.end(),id)==ids.end();});
}
// The members of this epoch that still take part in it. A player who already joined again does not: its
// new stay belongs to the next epoch.
uint8_t live_retirement_mask(){
    uint8_t result=0;
    for(size_t i=1;i<ids.size();++i){
        if(!ids[i]||(followed_departed&(1u<<(i-1))))continue;
        const auto found=std::find(observed_slots.begin()+1,observed_slots.end(),ids[i]);
        if(found==observed_slots.end())continue;
        const auto join=observed_joins[size_t(found-observed_slots.begin())];
        if(!join||join==joins[i])result|=uint8_t(1u<<(i-1));
    }
    return result;
}
void latch_membership(){
    const bool before=latched_pending;
    const auto remaining=live_retirement_mask();
    const bool hidden=bound&&!ended&&departure_hold.hide(mask,remaining,member_joined(),GetTickCount64());
    latched_pending=!hidden&&live_membership_pending();latched_retirement=hidden?mask:remaining;
    latched_start_blocked=!hidden&&bound&&!ended&&membership::start_blocked(own==1,restart_pending,ids,observed_slots);
    if(!before&&latched_pending)LOG_NET_INFO("[SessionWire] Membership change reached the tick boundary retirement_mask={}",latched_retirement);
}

uint64_t nonce(){
    uint64_t value=0;
    const auto status=BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&value),sizeof value,BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if(status<0||!value)throw std::runtime_error("Steam session nonce generation failed NTSTATUS="+std::to_string(status));
    return value;
}
bool announce_join(uint64_t physical_local,std::string& error){
    if(own_join)return true;
    auto& mm=SteamMatchmaking::instance();
    const auto value=nonce();
    if(!mm.set_member_data(join_key,std::to_string(value))){error="info: Steam did not take this player's join number yet";return false;}
    own_join=value;
    LOG_NET_INFO("[SessionWire] Join number set for local account in lobby={} previous={}",mm.current_lobby_id(),mm.member_data(physical_local,join_key).empty()?"none":"replaced");
    return true;
}
uint64_t join_of(uint64_t member,uint64_t physical_local){
    return member==physical_local?own_join:membership::parse_join(SteamMatchmaking::instance().member_data(member,join_key));
}
// The lobby's members as this session counts them. The Host leaves out a member whose join number has not
// arrived: that player's game has not started the session yet.
bool actual_members(uint64_t physical_local,membership::Slots& slots,membership::Slots& numbers,std::string& error){
    auto& mm=SteamMatchmaking::instance();
    auto members=mm.get_lobby_members();const auto host=mm.host_steam_id();
    std::erase_if(lost_members,[&](const LostMember& lost){
        const bool gone=std::find(members.begin(),members.end(),lost.id)==members.end();
        const auto join=gone?0:join_of(lost.id,physical_local);
        if(!gone&&(!join||join==lost.join))return false;
        LOG_NET_INFO("[SessionWire] Departed member {}",gone?"left the Steam lobby":"joined again");
        return true;
    });
    std::erase_if(members,[&](uint64_t id){
        if(std::any_of(lost_members.begin(),lost_members.end(),[&](const LostMember& lost){return lost.id==id;}))return true;
        return host==physical_local&&!join_of(id,physical_local);
    });
    std::string cause;
    if(!membership::topology(members,host,slots,cause)){error="info: awaiting a complete Steam lobby view: "+cause;return false;}
    numbers={};
    for(size_t i=1;i<slots.size();++i)if(slots[i])numbers[i]=join_of(slots[i],physical_local);
    error.clear();return true;
}
void adopt(const membership::Binding& value,uint64_t physical_local){
    const auto mine=std::find(value.slots.begin()+1,value.slots.end(),physical_local);
    if(mine==value.slots.end())throw std::runtime_error("physical local Steam account absent from confirmed lobby");
    // The previous epoch's session ends without a leave notice and keeps the Steam sessions for the next one.
    stop_wire(false,false);
    ids=epoch_slots=value.slots;before_retain.reset();joins=value.joins;followed_departed=0;epoch_connected=false;lobby=value.lobby;current_session=value.session;own=uint64_t(mine-value.slots.begin());mask=membership::mask(ids);
    if(pending_session==value.session)last_refresh_session=value.session;
    refresh_allowed=restart_pending=false;pending_session=0;observed_slots=ids;observed_joins=joins;
    auto& cfg=Config::instance();cfg.session_id=current_session;cfg.peer_id=own;cfg.is_host=own==1;
    bound=true;latch_membership();
    LOG_NET_INFO("[SessionWire] Binding acknowledged lobby={} session={} slot={} peer_mask={}; world ACK still required",lobby,current_session,own,mask);
}
bool binding(std::string& error,bool publish){
    if(ended)return fail("Steam session wire ended: "+failure,error);
    if(!local_build_set)return fail("Multiplayer build identity unavailable; Steam session refused",error);
    auto& mm=SteamMatchmaking::instance();
    if(mm.in_lobby()&&mm.lobby_lost())return fail("Steam lobby disconnected",error);
    if(!mm.in_lobby())return fail(bound?"Steam lobby disconnected":"info: awaiting confirmed Steam lobby",error);
    const auto id=mm.current_lobby_id(),physical_local=SteamNetworking::instance().local_steam_id();
    std::string cause;membership::Slots slots,numbers;
    if(!announce_join(physical_local,cause)||!actual_members(physical_local,slots,numbers,cause))return fail(cause,error);
    if(std::find(slots.begin()+1,slots.end(),physical_local)==slots.end())return fail("physical local Steam account absent from actual lobby",error);
    observed_slots=slots;observed_joins=numbers;
    if(bound&&own==1)for(size_t i=2;i<ids.size();++i){
        const auto found=ids[i]?std::find(slots.begin()+1,slots.end(),ids[i]):slots.end();
        if(restart_pending||found==slots.end()||numbers[size_t(found-slots.begin())]==joins[i])continue;
        restart_pending=true;LOG_NET_INFO("[SessionWire] Slot={} joined the lobby again; a new session epoch follows",i);
    }
    if(bound){
        const auto change=membership::compare({lobby,current_session,ids},id,slots);
        if(change==membership::Change::HostLost||change==membership::Change::LobbyLost)
            return fail("Steam original Host or lobby lost; session ended",error);
    }
    auto text=mm.get_lobby_data("mt2mp_session");
    if(text.empty()&&publish&&physical_local==slots[1]){
        if(!pending_session)pending_session=nonce();
        const auto encoded=membership::encode({id,pending_session,slots,numbers},own_build).dump();
        if(!mm.publish_lobby_data("mt2mp_session",encoded,cause))return fail(cause,error);
        text=mm.get_lobby_data("mt2mp_session");
    }
    if(text.empty())return fail("info: awaiting Host session metadata",error);
    membership::Binding published;
    if(!membership::decode(text,own_build,published,cause))return fail(cause,error);
    if(published.lobby!=id||published.slots[1]!=slots[1])return fail("Steam metadata lobby or original Host differs",error);
    // The Host's list is not compared with the local view of the lobby: a player who joins or leaves right
    // after it was published comes with the next epoch.
    const bool names_this_join=membership::names_join(published,physical_local,own_join);
    if(!bound){
        if(!names_this_join)return fail("info: Host is preparing updated lobby membership",error);
        adopt(published,physical_local);
    }else if(published.session==current_session){
        if(published.slots!=epoch_slots)return fail("Steam physical slots changed without a new session epoch",error);
    }else{
        restart_pending=true;
        // Without a completed handshake no world runs in the old epoch, so the newer one replaces it at once.
        const bool never_connected=own!=1&&!epoch_connected&&!(wire&&wire->session->connected());
        if(never_connected&&names_this_join){
            LOG_NET_INFO("[SessionWire] Host published a newer epoch before this one connected; following it");
            adopt(published,physical_local);
        }else if(refresh_allowed){
            if(!names_this_join)return fail("info: awaiting Host metadata that names this player",error);
            adopt(published,physical_local);
        }
    }
    error.clear();return true;
}
