#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/departure_hold.h"
#include "mt2mp/net/session_binding.h"
#include <windows.h>
#include <bcrypt.h>
#include "mt2mp/net/steam_module.h"
#include "mt2mp/net/steam_matchmaking.h"
#include "mt2mp/net/steam_networking.h"
#include "mt2mp/net/steam_link.h"
#include "mt2mp/net/steam_link_native.h"
#include "mt2mp/net/session.h"
#include "mt2mp/net/local_session.h"
#include "mt2mp/net/snapshot_sync.h"
#include "mt2mp/net/transfer_rate.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/plugin_stop.h"
#include "vendor/nlohmann/json.hpp"
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <chrono>
#include <thread>
#include <vector>

namespace mt2mp::net::session_wire {
namespace {
using json=nlohmann::json;
using Clock=std::chrono::steady_clock;
std::map<uint8_t,SidecarHandler> handlers;
std::array<uint64_t,5> ids{};
uint64_t lobby=0,own=0;
uint8_t mask=0;
bool bound=false,ended=false,actions_suspended=false;
std::string failure,last_logged;
uint64_t repeats=0,retiring_packets=0;
std::vector<std::string> retired_local_snapshots;
session_binding::Build own_build;
bool local_build_set=false;
// Members whose Steam session failed or who went silent. Steam may list them for a while longer; they count
// as departed until Steam drops them or they join again.
struct LostMember {uint64_t id=0,join=0;};
std::vector<LostMember> lost_members;
bool local(){return Config::instance().local_test;}

bool fail(const std::string& cause,std::string& error) {
    error=cause;
    if(!cause.starts_with("info:")){ended=true;if(failure.empty())failure=cause;}
    if(last_logged!=cause){
        if(cause.starts_with("info:"))LOG_NET_INFO("[SessionWire] {} previous_repeats={}",cause,repeats);
        else LOG_NET_ERROR("[SessionWire] {} previous_repeats={}",cause,repeats);
        last_logged=cause;repeats=0;
    }else ++repeats;
    return false;
}

// One Steam session over the lobby's physical members. The Session runs the handshake, the heartbeat and
// the ordering; it is serviced on its own thread, so a long save, world load or hitch on either game
// thread does not stop the heartbeat. Only a dead process or a lost network stays silent past the
// timeout. The game thread creates, joins and reads the thread pointer.
struct Wire {
    std::unique_ptr<link::SteamLink> link;
    std::unique_ptr<session::Session> session;
};
std::unique_ptr<Wire> wire;
link::SteamMessagesApi messages_api;
link::SteamConfigApi config_api;
// Outside a world transfer. Steam's own 256 KB/s would make the save copy of a large world take minutes; that
// copy limits itself through its small window.
constexpr uint32_t normal_send_rate=1024u*1024u;
constexpr uint32_t steam_buffer_bytes=TransferRate::window_maximum+2u*1024u*1024u;
// The relay ends a connection whose queue passes 8 MB, and the Host queues one window per receiver.
constexpr uint32_t relay_window_bytes=1024u*1024u;
bool steam_buffers_set=false;
constexpr auto pump_interval=std::chrono::milliseconds(250);
std::mutex pump_mutex;
std::condition_variable pump_wake;
// Heap-held and never destroyed unless joined: a joinable std::thread destructor at CRT detach terminates the game.
std::thread* pump=nullptr;
bool pump_stop=false;
std::string pump_failure;
void wire_log(session::LogLevel level,const std::string& text){
    if(level==session::LogLevel::Error)LOG_NET_ERROR("[SessionWire] {}",text);
    else if(level==session::LogLevel::Warn)LOG_NET_WARN("[SessionWire] {}",text);
    else LOG_NET_INFO("[SessionWire] {}",text);
}
void pump_loop(session::Session* running){
    LOG_NET_INFO("[SessionWire] Steam session thread started interval_ms={}",pump_interval.count());
    std::unique_lock lock(pump_mutex);
    try{
        while(!pump_stop){
            lock.unlock();
            running->service(Clock::now());
            lock.lock();
            pump_wake.wait_for(lock,pump_interval,[]{return pump_stop;});
        }
    }catch(const std::exception& e){
        if(!lock.owns_lock())lock.lock();
        pump_failure=std::string("Steam session thread failed: ")+e.what();
        LOG_NET_ERROR("[SessionWire] {}",pump_failure);
    }
    LOG_NET_INFO("[SessionWire] Steam session thread stopped");
}
// Called on the game thread only; the session thread never joins itself. `leave` tells the peers, `close`
// ends the Steam sessions with them (a new epoch of the same lobby keeps them). Returns how many it closed.
unsigned stop_wire(bool leave,bool close){
    if(!wire)return 0;
    if(leave)wire->session->leave(Clock::now());
    std::thread* worker=nullptr;
    {std::lock_guard lock(pump_mutex);worker=std::exchange(pump,nullptr);pump_stop=true;}
    pump_wake.notify_all();
    if(worker){worker->join();delete worker;}
    unsigned closed=0;
    if(close)for(uint8_t slot=1;slot<=link::max_slot;++slot)if(ids[slot]&&slot!=own){wire->link->close(slot);++closed;}
    link::set_active_steam_link(nullptr);
    wire.reset();
    std::lock_guard lock(pump_mutex);
    pump_stop=false;pump_failure.clear();
    return closed;
}
#include "session_membership.inc"
std::string failure_text(const session::Failure& value){
    switch(value.cause){
        case session::Cause::BuildMismatch:return value.detail;
        case session::Cause::HostLost:return "Steam connection to the host lost: "+value.detail;
        case session::Cause::HandshakeTimeout:return "Steam handshake timed out "+value.detail;
        case session::Cause::TransportLost:return "Steam transport lost: "+value.detail;
        case session::Cause::HostLeft:return "Steam Host left the session";
        case session::Cause::Left:return "Steam session left";
        default:return "Steam wire "+value.detail;
    }
}
bool initialize_api(std::string& error) {
    if(messages_api.complete())return true;
    link::SteamMessagesApi value;std::string cause;
    if(!link::load_steam_messages_api(value,cause)||!link::register_steam_messages_callbacks(cause))
        return fail("installed Steam messages API unavailable: "+cause,error);
    messages_api=value;
    if(!link::load_steam_config_api(config_api,cause))LOG_NET_WARN("[SessionWire] Steam send rate stays at its default: {}",cause);
    else{
        steam_buffers_set=link::set_steam_buffers(config_api,steam_buffer_bytes);
        const bool rate=link::set_steam_send_rate(config_api,normal_send_rate);
        if(steam_buffers_set&&rate)LOG_NET_INFO("[SessionWire] Steam send rate set bytes_per_second={} buffer_bytes={}",normal_send_rate,steam_buffer_bytes);
        else LOG_NET_WARN("[SessionWire] Steam refused its network settings buffers={} rate={}",steam_buffers_set,rate);
    }
    return true;
}
bool start_wire(std::string& error){
    if(!local_instance)local_instance=nonce();
    auto created=std::make_unique<Wire>();
    created->link=std::make_unique<link::SteamLink>(messages_api,ids,uint8_t(own));
    session::Identity identity;
    identity.lobby=lobby;identity.session=current_session;identity.own=uint8_t(own);identity.members=mask;
    identity.instance=local_instance;identity.build=own_build;
    created->session=std::make_unique<session::Session>(*created->link,identity,wire_log);
    link::set_active_steam_link(created->link.get());
    std::string cause;
    if(!created->session->start(Clock::now(),cause)){link::set_active_steam_link(nullptr);return fail(cause,error);}
    wire=std::move(created);
    if(!plugin_stop::active()){
        std::lock_guard lock(pump_mutex);
        pump_stop=false;pump=new std::thread(pump_loop,wire->session.get());
    }
    LOG_NET_INFO("[SessionWire] Symmetric hello queued; awaiting physical peer ACK required={}",mask);
    error.clear();return true;
}
// Slots the session found silent, gone or restarted since the last tick become the lobby's departed
// members; the regular membership change runs from there.
void follow_session(session::Session& session){
    const auto departed=session.departed();
    for(uint8_t slot=1;slot<=4;++slot){
        if(!(departed&~followed_departed&(1u<<(slot-1)))||!ids[slot])continue;
        followed_departed|=uint8_t(1u<<(slot-1));
        lost_members.push_back({ids[slot],joins[slot]});
        LOG_NET_INFO("[SessionWire] Slot={} left this session epoch; it returns with its next join",slot);
    }
    if(session.restarted_mask())restart_pending=true;
}
}
bool prepare(std::string& error) {
    if(local()){
        if(!connected()){error="info: awaiting local physical handshake";return false;}
        return prepare_local_membership(error);
    }
    try {
        if(!binding(error,true)||!initialize_api(error))return false;
        if(!wire&&!start_wire(error))return false;
        error.clear();return true;
    }catch(const std::exception& e){return fail(e.what(),error);}
}
bool tick(std::string& error) {
    if(local()){error.clear();return true;}
    try {
        if(!binding(error,false)||!prepare(error))return false;
        {std::lock_guard lock(pump_mutex);if(!pump_failure.empty())return fail(pump_failure,error);}
        auto& session=*wire->session;
        // The session thread keeps the heartbeat alive while a frame is blocked; packets are picked up here, so
        // they wait for a frame and not for that thread's interval.
        session.service(Clock::now());
        if(session.state()==session::State::Ended)return fail(failure_text(session.failure()),error);
        if(session.connected())epoch_connected=true;
        follow_session(session);
        // Messages of a channel nobody claimed yet stay queued.
        for(auto& delivery:session.drain(256,[](uint8_t channel){return handlers.contains(channel);})){
            if(delivery.channel==9&&actions_suspended){if(++retiring_packets==1)LOG_NET_WARN("[SessionWire] Retiring action channel dropped old session packet; repeats counted");continue;}
            const auto found=handlers.find(delivery.channel);
            if(found==handlers.end()){LOG_NET_WARN("[SessionWire] Handler of channel={} retired while its packet was delivered; packet dropped",delivery.channel);continue;}
            const auto handler=found->second;
            handler(delivery.slot,delivery.payload.data(),uint32_t(delivery.payload.size()));
        }
        latch_membership();
        if(last_logged.starts_with("info:")){LOG_NET_INFO("[SessionWire] Recovered wait={} repeats={}",last_logged,repeats);last_logged.clear();repeats=0;}
        error.clear();return true;
    }catch(const std::exception& e){return fail(e.what(),error);}
}
bool connected(){return local()?SidecarClient::instance().connected()&&SidecarClient::instance().ready()&&local_session_connected():bound&&!ended&&wire&&wire->session->connected();}
size_t peers(){return local()?local_session_peers():connected()?size_t(std::count_if(ids.begin()+1,ids.end(),[](auto id){return id!=0;}))-1:0;}
uint8_t peer_mask(){return local()?local_session_peer_mask():connected()?mask:0;}
uint64_t local_peer(){return local()?Config::instance().peer_id:own;}
uint64_t session_id(){return local()?local_membership_generation():current_session;}
bool send(uint8_t channel,const uint8_t* bytes,uint32_t size,uint64_t target) {
    if(local()){if(channel==9&&actions_suspended)return false;return send_local(channel,bytes,size,target);}
    std::string error;
    try {
        if(!binding(error,false)||!connected())return fail("Steam application send requires physical handshake ACK",error);
        if(channel<4||channel>31||!bytes||!size||size>65536||target>4)return fail("Steam wire send channel/length/target/authority invalid",error);
        if(target&&(!ids[target]||target==own))return fail("Steam wire target absent or local",error);
        // A member the session already lost is gone for this lobby; sending to it is not an error of the wire.
        if(target&&(wire->session->departed()&(1u<<(target-1)))){LOG_NET_WARN("[SessionWire] Send to departed slot={} refused",target);return false;}
        std::string cause;
        if(!wire->session->send(channel,bytes,size,uint8_t(target),cause))return fail("Steam wire packet queue rejected channel="+std::to_string(channel)+": "+cause,error);
        return true;
    }
    catch(const std::exception& e){return fail(e.what(),error);}
}
bool pump_channel(uint8_t channel,std::string& error){
    if(local())return pump_local_channel(channel,error);
    if(!connected()){error=failure.empty()?"Steam session is not connected":failure;return false;}
    const auto found=handlers.find(channel);
    if(found==handlers.end()){error="Steam channel has no handler channel="+std::to_string(channel);return false;}
    const auto handler=found->second;auto& session=*wire->session;
    session.service(Clock::now());
    for(auto& delivery:session.drain(256,[channel](uint8_t value){return value==channel;}))
        handler(delivery.slot,delivery.payload.data(),uint32_t(delivery.payload.size()));
    if(!session.connected()){error=failure_text(session.failure());return false;}
    error.clear();return true;
}
TransferPath transfer_path(){
    TransferPath path;
    if(local()){path.window_bytes=relay_window_bytes;return path;}
    path.window_bytes=steam_buffers_set?TransferRate::window_maximum:TransferRate::window_minimum;
    if(!wire)return path;
    const auto departed=wire->session->departed();
    for(uint8_t slot=1;slot<=link::max_slot;++slot)
        if(ids[slot]&&slot!=own&&!(departed&(1u<<(slot-1))))path.ping_ms=std::max(path.ping_ms,wire->link->ping_ms(slot));
    return path;
}
void set_transfer_rate(uint32_t bytes_per_second){
    if(local()||!config_api.complete())return;
    const auto rate=bytes_per_second?bytes_per_second:normal_send_rate;
    if(!link::set_steam_send_rate(config_api,rate))LOG_NET_WARN("[SessionWire] Steam refused the send rate bytes_per_second={}",rate);
}
void register_handler(uint8_t channel,SidecarHandler handler) {
    if(local()){register_local_handler(channel,std::move(handler));return;}
    std::string error;if(!claim_handler(channel,std::move(handler),error))throw std::runtime_error(error);
}
bool claim_handler(uint8_t channel,SidecarHandler handler,std::string& error) {
    if(local()){
        if(channel!=9)return claim_local_handler(channel,std::move(handler),error);
        if(!handler){error="local action claim requires a handler";return false;}
        auto guarded=[handler=std::move(handler)](uint64_t peer,const uint8_t* bytes,uint32_t size){
            bool retired=false;
            if(!actions_suspended&&bytes&&size&&size<=65536&&!retired_local_snapshots.empty()){
                const auto value=json::parse(bytes,bytes+size,nullptr,false);
                const json* identity=&value;
                if(value.is_object()&&value.contains("request"))identity=&value.at("request");
                else if(value.is_object()&&value.contains("frame"))identity=&value.at("frame");
                if(identity->is_object()&&identity->contains("snapshot_uuid")&&identity->at("snapshot_uuid").is_string()){
                    const auto old=identity->at("snapshot_uuid").get<std::string>();
                    retired=std::find(retired_local_snapshots.begin(),retired_local_snapshots.end(),old)!=retired_local_snapshots.end();
                }
            }
            // Keep malformed and unknown packets on the existing codec failure path.
            if(actions_suspended||retired){if(++retiring_packets==1)LOG_NET_WARN("[SessionWire] Local retired action packet dropped; repeats counted");return;}
            handler(peer,bytes,size);
        };
        if(!claim_local_handler(channel,std::move(guarded),error))return false;
        actions_suspended=false;error.clear();return true;
    }
    if(channel<4||channel>31||!handler||handlers.contains(channel)){error="Steam application handler channel already owned or invalid";return false;}
    handlers.emplace(channel,std::move(handler));if(channel==9)actions_suspended=false;error.clear();return true;
}
std::string failure_reason(){return local()?SidecarClient::instance().failure_reason():failure;}
#include "session_process_cohort.inc"
bool read_binding(std::array<uint64_t,5>& out,uint64_t& id,uint64_t& mine,std::string& error,bool retain_original) {
    if(local())return read_local_session_binding(out,id,mine,error,retain_original);
    try {if(!binding(error,false)||!connected()){if(error.empty())error="Steam physical handshake incomplete";return false;}
        if(retain_original&&(restart_pending||membership_retirement_mask()!=mask)){
            error="Ordered original Steam cohort has a missing or restarted member";return false;
        }
        out=ids;id=lobby;mine=own;error.clear();return true;}
    catch(const std::exception& e){return fail(e.what(),error);}
}
}

namespace mt2mp::net::session_wire {
#include "session_refresh.inc"
void suspend_actions(){
    if(local()){const auto old=current_snapshot_id();if(!old.empty()&&std::find(retired_local_snapshots.begin(),retired_local_snapshots.end(),old)==retired_local_snapshots.end())retired_local_snapshots.push_back(old);}
    actions_suspended=true;
}
void set_local_build(const session_binding::Build& build){
    if(!session_binding::complete(build))throw std::runtime_error("Multiplayer build identity is incomplete");
    own_build=build;local_build_set=true;
    LOG_NET_INFO("[SessionWire] Build identity multiplayer={} framework={} plugin={} framework_file={} game={} game_data={}",
        build.multiplayer,build.framework,build.plugin_sha256,build.framework_sha256,build.game_sha256,
        build.game_data_sha256.empty()?"unchanged":build.game_data_sha256);
}
const session_binding::Build& local_build(){return own_build;}
void close_transport(){
    if(local()||!messages_api.complete())return;
    const auto closed=stop_wire(true,true);
    link::unregister_steam_messages_callbacks();
    LOG_NET_INFO("[SessionWire] Steam transport closed sessions={}",closed);
}
bool retire_lobby(std::string& error){
    if(local()){
        if(!publish_local_host_leave(error))return false;
        if(!retire_local_action_handler(error))return false;
        return leave_local_lobby(error);
    }
    if(SteamMatchmaking::instance().in_lobby()){error="wire retirement requires confirmed lobby absence";return false;}
    const auto closed=stop_wire(true,true);
    if(closed)LOG_NET_INFO("[SessionWire] Steam sessions closed at lobby retirement count={}",closed);
    lost_members.clear();joins={};own_join=0;followed_departed=0;epoch_connected=false;latched_pending=latched_start_blocked=false;latched_retirement=0;epoch_slots={};before_retain.reset();departure_hold.enable(false);
    handlers.erase(9);ids={};lobby=own=current_session=pending_session=last_refresh_session=0;mask=0;bound=ended=actions_suspended=false;
    refresh_allowed=restart_pending=false;observed_slots={};
    failure.clear();last_logged.clear();repeats=retiring_packets=0;error.clear();return true;
}
}
