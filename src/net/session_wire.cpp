#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/session_binding.h"
#include <windows.h>
#include <bcrypt.h>
#include "mt2mp/net/steam_module.h"
#include "mt2mp/net/steam_matchmaking.h"
#include "mt2mp/net/steam_networking.h"
#include "mt2mp/net/local_session.h"
#include "mt2mp/net/peer_heartbeat.h"
#include "mt2mp/net/snapshot_sync.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/plugin_stop.h"
#include "vendor/nlohmann/json.hpp"
#include <windows.h>
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <chrono>
#include <thread>
#include <vector>

namespace mt2mp::net::session_wire {
namespace {
using json=nlohmann::json;
using Clock=std::chrono::steady_clock;
struct Header {char magic[4];uint32_t revision;uint64_t lobby,session;};
static_assert(sizeof(Header)==24);
using Send=bool(*)(void*,uint64_t,const void*,uint32_t,int,int);
using Available=bool(*)(void*,uint32_t*,int);
using Read=bool(*)(void*,void*,uint32_t,uint32_t*,uint64_t*,int);
using Session=bool(*)(void*,uint64_t);
using RegisterCallback=void(*)(void*,int);
using UnregisterCallback=void(*)(void*);
void* api=nullptr;Send raw_send=nullptr;Available raw_available=nullptr;Read raw_read=nullptr;
Session raw_accept=nullptr,raw_close=nullptr;UnregisterCallback raw_unregister=nullptr;
std::map<uint8_t,SidecarHandler> handlers;
std::array<uint64_t,5> ids{};
uint64_t lobby=0,own=0;
uint8_t mask=0,hello_ack=0;
bool bound=false,hello_sent=false,ended=false,actions_suspended=false;
std::string failure,last_logged;
uint64_t repeats=0,retiring_packets=0;
std::vector<std::string> retired_local_snapshots;
Clock::time_point hello_started{};
session_binding::Build own_build;
bool local_build_set=false;
// Members whose P2P session failed or who went silent; they count as departed until the next lobby.
std::vector<uint64_t> lost_members;
uint64_t foreign_packets_logged=0;
bool local(){return Config::instance().local_test;}

// Steam delivers P2P session callbacks from SteamAPI_RunCallbacks. They only queue the event;
// the wire tick decides on the game thread whether the remote account is a lobby member.
constexpr int p2p_session_request=1202,p2p_session_connect_fail=1203;
#pragma pack(push,8)
struct P2PSessionRequest {uint64_t remote;};
struct P2PSessionConnectFail {uint64_t remote;uint8_t error;};
#pragma pack(pop)
std::mutex p2p_mutex;
std::vector<uint64_t> p2p_requests;
std::vector<std::pair<uint64_t,uint8_t>> p2p_failures;
uint64_t p2p_dropped=0;
void __cdecl on_p2p_request(void*,void* parameter){
    const auto* event=static_cast<const P2PSessionRequest*>(parameter);
    std::lock_guard lock(p2p_mutex);
    if(!event||!event->remote||p2p_requests.size()>=64){++p2p_dropped;return;}
    p2p_requests.push_back(event->remote);
}
void __cdecl on_p2p_fail(void*,void* parameter){
    const auto* event=static_cast<const P2PSessionConnectFail*>(parameter);
    std::lock_guard lock(p2p_mutex);
    if(!event||!event->remote||p2p_failures.size()>=64){++p2p_dropped;return;}
    p2p_failures.emplace_back(event->remote,event->error);
}
void __cdecl on_p2p_request_result(void* self,void* parameter,bool,uint64_t){on_p2p_request(self,parameter);}
void __cdecl on_p2p_fail_result(void* self,void* parameter,bool,uint64_t){on_p2p_fail(self,parameter);}
int __cdecl p2p_request_size(void*){return int(sizeof(P2PSessionRequest));}
int __cdecl p2p_fail_size(void*){return int(sizeof(P2PSessionConnectFail));}
// Same CCallbackBase layout as the lobby invite callback in steam_matchmaking.cpp.
void* p2p_request_vtable[5]={nullptr,nullptr,reinterpret_cast<void*>(&on_p2p_request_result),
    reinterpret_cast<void*>(&on_p2p_request),reinterpret_cast<void*>(&p2p_request_size)};
void* p2p_fail_vtable[5]={nullptr,nullptr,reinterpret_cast<void*>(&on_p2p_fail_result),
    reinterpret_cast<void*>(&on_p2p_fail),reinterpret_cast<void*>(&p2p_fail_size)};
struct alignas(8) CallbackObject {void** vfptr;uint8_t flags;uint8_t pad[3];int32_t id;};
CallbackObject p2p_request_callback{},p2p_fail_callback{};
bool p2p_callbacks=false;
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
#include "session_membership.inc"
bool initialize_api(std::string& error) {
    if(api)return true;
    auto dll=mt2mp::net::steam_module();using Access=void*(*)();
    auto accessor=dll?reinterpret_cast<Access>(GetProcAddress(dll,"SteamAPI_SteamNetworking_v006")):nullptr;
    raw_send=dll?reinterpret_cast<Send>(GetProcAddress(dll,"SteamAPI_ISteamNetworking_SendP2PPacket")):nullptr;
    raw_available=dll?reinterpret_cast<Available>(GetProcAddress(dll,"SteamAPI_ISteamNetworking_IsP2PPacketAvailable")):nullptr;
    raw_read=dll?reinterpret_cast<Read>(GetProcAddress(dll,"SteamAPI_ISteamNetworking_ReadP2PPacket")):nullptr;
    raw_accept=dll?reinterpret_cast<Session>(GetProcAddress(dll,"SteamAPI_ISteamNetworking_AcceptP2PSessionWithUser")):nullptr;
    raw_close=dll?reinterpret_cast<Session>(GetProcAddress(dll,"SteamAPI_ISteamNetworking_CloseP2PSessionWithUser")):nullptr;
    const auto register_callback=dll?reinterpret_cast<RegisterCallback>(GetProcAddress(dll,"SteamAPI_RegisterCallback")):nullptr;
    raw_unregister=dll?reinterpret_cast<UnregisterCallback>(GetProcAddress(dll,"SteamAPI_UnregisterCallback")):nullptr;
    auto* candidate=accessor?accessor():nullptr;
    if(!candidate||!raw_send||!raw_available||!raw_read||!raw_accept||!raw_close||!register_callback||!raw_unregister)
        return fail("installed Steam flat P2P API unavailable",error);
    if(!p2p_callbacks){
        p2p_request_callback={&p2p_request_vtable[2],0,{},p2p_session_request};
        p2p_fail_callback={&p2p_fail_vtable[2],0,{},p2p_session_connect_fail};
        register_callback(&p2p_request_callback,p2p_session_request);
        register_callback(&p2p_fail_callback,p2p_session_connect_fail);
        p2p_callbacks=true;
        LOG_NET_INFO("[SessionWire] Steam P2P session request/failure callbacks registered");
    }
    api=candidate;
    return true;
}
bool emit(uint8_t channel,const uint8_t* bytes,uint32_t size,uint64_t target,std::string& error) {
    if(channel<3||channel>31||!bytes||!size||size>65536||target>4||!bound||!api)return fail("Steam wire send channel/length/target/authority invalid",error);
    if(target&&(!ids[target]||target==own))return fail("Steam wire target absent or local",error);
    std::vector<uint8_t> packet(sizeof(Header)+size);
    Header header{{'M','T','2','W'},2,lobby,current_session};
    std::memcpy(packet.data(),&header,sizeof(header));std::memcpy(packet.data()+sizeof(header),bytes,size);
    for(size_t i=1;i<ids.size();++i)if(ids[i]&&i!=own&&(!target||target==i)) {
        if(!raw_send(api,ids[i],packet.data(),uint32_t(packet.size()),2,channel))return fail("Steam wire packet queue rejected channel="+std::to_string(channel)+" slot="+std::to_string(i),error);
    }
    error.clear();return true;
}
std::string control_text(const char* type,uint64_t for_instance){
    return json{{"type",type},{"session",current_session},{"lobby",lobby},{"instance",local_instance},
        {"for_instance",for_instance},{"build",session_binding::encode_build(own_build)}}.dump();
}
bool send_control(const char* type,uint64_t for_instance,uint64_t target,std::string& error){
    const auto bytes=control_text(type,for_instance);
    return emit(3,reinterpret_cast<const uint8_t*>(bytes.data()),uint32_t(bytes.size()),target,error);
}
// A lost Host ends a Client's session. A lost Client counts as departed on the Host, which then
// runs the regular membership change; Clients do not judge each other.
bool lose(uint64_t slot,const std::string& cause,std::string& error){
    if(own!=1){
        if(slot==1)return fail("Steam connection to the host lost: "+cause,error);
        return true;
    }
    if(slot<2||slot>4||!ids[slot]||std::find(lost_members.begin(),lost_members.end(),ids[slot])!=lost_members.end())return true;
    lost_members.push_back(ids[slot]);
    if(!raw_close(api,ids[slot]))LOG_NET_WARN("[SessionWire] Steam P2P close for lost slot={} returned false",slot);
    LOG_NET_WARN("[SessionWire] Slot={} lost ({}); treated as departed until the next lobby",slot,cause);
    return true;
}
bool service_p2p(std::string& error){
    std::vector<uint64_t> requests;std::vector<std::pair<uint64_t,uint8_t>> failures;uint64_t dropped=0;
    {std::lock_guard lock(p2p_mutex);requests.swap(p2p_requests);failures.swap(p2p_failures);dropped=std::exchange(p2p_dropped,0);}
    if(dropped)LOG_NET_WARN("[SessionWire] Steam P2P callback queue dropped events count={}",dropped);
    for(const auto remote:requests){
        const bool member=std::find(observed_slots.begin()+1,observed_slots.end(),remote)!=observed_slots.end()&&
            std::find(lost_members.begin(),lost_members.end(),remote)==lost_members.end();
        if(!member){LOG_NET_WARN("[SessionWire] Steam P2P session request from an account outside the lobby ignored");continue;}
        if(raw_accept(api,remote))LOG_NET_INFO("[SessionWire] Steam P2P session accepted for a lobby member");
        else LOG_NET_WARN("[SessionWire] Steam P2P session accept for a lobby member returned false");
    }
    for(const auto& [remote,code]:failures){
        const auto found=std::find(ids.begin()+1,ids.end(),remote);
        if(found==ids.end()||remote==ids[own]){LOG_NET_INFO("[SessionWire] Steam P2P session failure outside the binding error={}",code);continue;}
        if(!lose(uint64_t(found-ids.begin()),"P2P session error="+std::to_string(code),error))return false;
    }
    error.clear();return true;
}
// Steam heartbeat. It runs on its own thread and P2P channel, so a long save, world load or hitch
// on either game thread does not stop the beat; only a dead process or a lost network stays silent
// past peer_heartbeat::timeout. Steamworks networking calls are thread-safe, and only this thread
// reads channel 2. The game thread publishes whom to watch and handles the silent slots.
constexpr int heartbeat_channel=2,heartbeat_send_unreliable=0;
constexpr uint32_t heartbeat_revision=1;
struct Beat {char magic[4];uint32_t revision;uint64_t lobby;};
static_assert(sizeof(Beat)==16);
std::mutex beat_mutex;
std::condition_variable beat_wake;
// Heap-held and never destroyed: a joinable std::thread destructor at CRT detach terminates the game.
// Only the game thread creates, joins and reads this pointer.
std::thread* beat_thread=nullptr;
bool beat_stop=false;
uint64_t beat_lobby=0;
std::array<uint64_t,5> beat_ids{};
peer_heartbeat::Monitor heartbeat;
uint8_t beat_lost=0;
std::array<uint64_t,5> beat_silence_ms{};
std::string beat_failure;
void heartbeat_loop(){
    uint64_t ignored=0,ignored_logged=0;
    std::unique_lock lock(beat_mutex);
    LOG_NET_INFO("[SessionWire] Steam heartbeat thread started interval_ms={} timeout_ms={}",
        std::chrono::milliseconds(peer_heartbeat::interval).count(),std::chrono::milliseconds(peer_heartbeat::timeout).count());
    try{
        while(!beat_stop){
            const auto lobby_id=beat_lobby;const auto peers=beat_ids;const auto watched=heartbeat.watched();
            const bool ping=watched&&heartbeat.ping_due(Clock::now());
            lock.unlock();
            std::vector<uint64_t> heard;
            for(unsigned count=0;count<64;++count){
                uint32_t size=0;if(!raw_available(api,&size,heartbeat_channel))break;
                // A larger packet is truncated into the buffer and still leaves the queue.
                std::array<uint8_t,64> buffer{};uint32_t actual=0;uint64_t sender=0;
                if(!raw_read(api,buffer.data(),uint32_t(buffer.size()),&actual,&sender,heartbeat_channel)){
                    LOG_NET_WARN("[SessionWire] Steam heartbeat read failed bytes={}",size);break;
                }
                Beat beat{};if(actual==sizeof(Beat))std::memcpy(&beat,buffer.data(),sizeof(beat));
                if(actual==sizeof(Beat)&&!std::memcmp(beat.magic,"MT2H",4)&&beat.revision==heartbeat_revision&&lobby_id&&beat.lobby==lobby_id)
                    heard.push_back(sender);
                else if(++ignored>=ignored_logged*2+1){
                    ignored_logged=ignored;
                    LOG_NET_WARN("[SessionWire] Ignored heartbeat packet outside the current lobby bytes={} total={}",size,ignored);
                }
            }
            if(ping){
                const Beat beat{{'M','T','2','H'},heartbeat_revision,lobby_id};
                for(uint64_t slot=1;slot<peers.size();++slot)
                    if((watched&(1u<<(slot-1)))&&peers[slot]&&!raw_send(api,peers[slot],&beat,uint32_t(sizeof(beat)),heartbeat_send_unreliable,heartbeat_channel))
                        LOG_NET_WARN("[SessionWire] Steam heartbeat send rejected slot={}",slot);
            }
            lock.lock();
            // A binding change while the lock was free makes this round's observations stale.
            if(beat_lobby==lobby_id&&beat_ids==peers){
                const auto now=Clock::now();
                for(const auto sender:heard){
                    const auto found=std::find(peers.begin()+1,peers.end(),sender);
                    if(found!=peers.end())heartbeat.heard(uint64_t(found-peers.begin()),now);
                }
                const auto lost=heartbeat.expire(now);
                for(uint64_t slot=1;slot<=4;++slot)if(lost&(1u<<(slot-1)))beat_silence_ms[slot]=heartbeat.silence_ms(slot,now);
                beat_lost|=lost;
            }
            beat_wake.wait_for(lock,std::chrono::milliseconds(250),[]{return beat_stop;});
        }
    }catch(const std::exception& e){
        if(!lock.owns_lock())lock.lock();
        beat_failure=std::string("Steam heartbeat thread failed: ")+e.what();
        LOG_NET_ERROR("[SessionWire] {}",beat_failure);
    }
    LOG_NET_INFO("[SessionWire] Steam heartbeat thread stopped");
}
// Publishes the binding and the slots to beat with, and returns the slots found silent since the last call.
bool exchange_heartbeat(uint8_t watched,uint8_t& lost,std::array<uint64_t,5>& silence,std::string& error){
    std::lock_guard lock(beat_mutex);
    if(!beat_failure.empty()){error=beat_failure;return false;}
    const auto now=Clock::now();
    uint8_t changed=beat_lobby!=lobby?uint8_t(0x0f):uint8_t(0);
    for(uint64_t slot=1;slot<=4;++slot)if(beat_ids[slot]!=ids[slot])changed|=uint8_t(1u<<(slot-1));
    beat_lobby=lobby;beat_ids=ids;
    lost=std::exchange(beat_lost,uint8_t(0));silence=beat_silence_ms;
    heartbeat.watch(uint8_t(watched&~lost),now);
    heartbeat.restart(changed,now);
    if(!beat_thread&&watched&&!plugin_stop::active()){beat_stop=false;beat_thread=new std::thread(heartbeat_loop);}
    error.clear();return true;
}
// Called on the game thread only; the heartbeat thread never joins itself.
void stop_heartbeat(){
    std::thread* worker=nullptr;
    {std::lock_guard lock(beat_mutex);worker=std::exchange(beat_thread,nullptr);beat_stop=true;}
    beat_wake.notify_all();
    if(worker){worker->join();delete worker;}
    std::lock_guard lock(beat_mutex);
    heartbeat.reset();beat_lobby=0;beat_ids={};beat_lost=0;beat_silence_ms={};beat_failure.clear();beat_stop=false;
}
#include "session_control.inc"

}
bool prepare(std::string& error) {
    if(local()){
        if(!connected()){error="info: awaiting local physical handshake";return false;}
        return prepare_local_membership(error);
    }
    try {
        if(!binding(error,true)||!initialize_api(error))return false;
        if(!hello_sent) {
            if(!local_instance)local_instance=nonce();
            if(!send_control("hello",0,0,error))return false;
            hello_sent=true;hello_started=Clock::now();hello_ack=uint8_t(1u<<(own-1));
            LOG_NET_INFO("[SessionWire] Symmetric hello queued; awaiting physical peer ACK mask={} required={}",hello_ack,mask);
        }
        error.clear();return true;
    }catch(const std::exception& e){return fail(e.what(),error);}
}
bool tick(std::string& error) {
    if(local()){error.clear();return true;}
    try {
        if(!binding(error,false)||!prepare(error)||!service_p2p(error))return false;
        std::vector<uint8_t> channels{3};for(const auto& [channel,handler]:handlers)channels.push_back(channel);
        for(auto channel:channels) {
        if(channel!=3&&!connected())continue;
        for(unsigned count=0;count<16;++count) {
            uint32_t size=0;if(!raw_available(api,&size,channel))break;
            // Read before judging the length: only a bound member's malformed packet may end the session.
            // Steam truncates a packet into a smaller buffer and still removes it from the queue.
            constexpr uint32_t limit=uint32_t(65536+sizeof(Header));
            const bool length_valid=size>sizeof(Header)&&size<=limit;
            std::vector<uint8_t> packet(std::clamp<uint32_t>(size,1,limit));uint32_t actual=0;uint64_t physical_sender=0;
            if(!raw_read(api,packet.data(),uint32_t(packet.size()),&actual,&physical_sender,channel))
                return fail("Steam wire packet read failed channel="+std::to_string(channel),error);
            const auto found=std::find(ids.begin()+1,ids.end(),physical_sender);
            if(found==ids.end()||physical_sender==ids[own]||
               std::find(lost_members.begin(),lost_members.end(),physical_sender)!=lost_members.end()){
                ++discarded_unknown_packets;
                if(discarded_unknown_packets>=foreign_packets_logged*2+1){
                    foreign_packets_logged=discarded_unknown_packets;
                    LOG_NET_WARN("[SessionWire] Ignored packet outside current physical binding channel={} bytes={} total={}",channel,size,discarded_unknown_packets);
                }
                continue;
            }
            if(!length_valid||actual!=size)
                return fail("Steam wire packet from slot="+std::to_string(found-ids.begin())+" has invalid length="+std::to_string(size),error);
            Header header{};std::memcpy(&header,packet.data(),sizeof(header));
            if(std::memcmp(header.magic,"MT2W",4)||header.revision!=2||header.lobby!=lobby)return fail("Steam wire packet protocol/lobby differs",error);
            if(header.session!=current_session){if(++discarded_epoch_packets==1)LOG_NET_WARN("[SessionWire] Ignored packet from retired session epoch; repeats counted");continue;}
            const auto peer=uint64_t(found-ids.begin());const auto* data=packet.data()+sizeof(header);const auto length=actual-uint32_t(sizeof(header));
            if(channel==3){if(!control(peer,data,length,error))return false;}
            else {
                if(!connected())return fail("Steam application packet arrived before physical handshake ACK",error);
                if(channel==9&&actions_suspended){if(++retiring_packets==1)LOG_NET_WARN("[SessionWire] Retiring action channel dropped old session packet; repeats counted");}
                else handlers.at(channel)(peer,data,length);
            }
        }
        }
        if(hello_sent&&hello_ack!=mask&&Clock::now()-hello_started>std::chrono::seconds(20))return fail("Steam handshake timed out ACK mask="+std::to_string(hello_ack)+" required="+std::to_string(mask),error);
        if(connected()||beat_thread){
            // The Host watches every Client; a Client watches only the Host. Both beat to whom they watch.
            uint8_t watched=0;
            if(connected()){
                watched=own==1?mask:uint8_t(mask&1u);
                watched&=uint8_t(~(1u<<(own-1)));
                for(size_t slot=1;slot<ids.size();++slot)
                    if(ids[slot]&&std::find(lost_members.begin(),lost_members.end(),ids[slot])!=lost_members.end())watched&=uint8_t(~(1u<<(slot-1)));
            }
            uint8_t lost=0;std::array<uint64_t,5> silence{};
            if(!exchange_heartbeat(watched,lost,silence,error))return fail(error,error);
            for(uint64_t slot=1;slot<=4;++slot)
                if((lost&(1u<<(slot-1)))&&!lose(slot,"no heartbeat for "+std::to_string(silence[slot])+" ms",error))return false;
        }
        latch_membership();
        if(last_logged.starts_with("info:")){LOG_NET_INFO("[SessionWire] Recovered wait={} repeats={}",last_logged,repeats);last_logged.clear();repeats=0;}
        error.clear();return true;
    }catch(const std::exception& e){return fail(e.what(),error);}
}
bool connected(){return local()?SidecarClient::instance().connected()&&SidecarClient::instance().ready()&&local_session_connected():bound&&!ended&&hello_sent&&hello_ack==mask;}
size_t peers(){return local()?local_session_peers():connected()?size_t(std::count_if(ids.begin()+1,ids.end(),[](auto id){return id!=0;}))-1:0;}
uint8_t peer_mask(){return local()?local_session_peer_mask():connected()?mask:0;}
uint64_t local_peer(){return local()?Config::instance().peer_id:own;}
uint64_t session_id(){return local()?local_membership_generation():current_session;}
bool send(uint8_t channel,const uint8_t* bytes,uint32_t size,uint64_t target) {
    if(local()){if(channel==9&&actions_suspended)return false;return SidecarClient::instance().send(channel,bytes,size,target);}
    std::string error;
    try {if(!binding(error,false)||!connected())return fail("Steam application send requires physical handshake ACK",error);return emit(channel,bytes,size,target,error);}
    catch(const std::exception& e){return fail(e.what(),error);}
}
void register_handler(uint8_t channel,SidecarHandler handler) {
    if(local()){SidecarClient::instance().register_handler(channel,std::move(handler));return;}
    std::string error;if(!claim_handler(channel,std::move(handler),error))throw std::runtime_error(error);
}
bool claim_handler(uint8_t channel,SidecarHandler handler,std::string& error) {
    if(local()){
        if(channel!=9)return SidecarClient::instance().claim_handler(channel,std::move(handler),error);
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
        if(!SidecarClient::instance().claim_handler(channel,std::move(guarded),error))return false;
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
    LOG_NET_INFO("[SessionWire] Build identity multiplayer={} framework={} plugin={} framework_file={} game={}",
        build.multiplayer,build.framework,build.plugin_sha256,build.framework_sha256,build.game_sha256);
}
const session_binding::Build& local_build(){return own_build;}
void close_transport(){
    if(local()||!api)return;
    stop_heartbeat();
    unsigned closed=0;
    for(size_t slot=1;slot<ids.size();++slot)if(ids[slot]&&slot!=own&&raw_close(api,ids[slot]))++closed;
    if(p2p_callbacks){raw_unregister(&p2p_request_callback);raw_unregister(&p2p_fail_callback);p2p_callbacks=false;}
    LOG_NET_INFO("[SessionWire] Steam P2P transport closed sessions={}",closed);
}
bool retire_lobby(std::string& error){
    if(local()){
        if(!publish_local_host_leave(error))return false;
        if(!SidecarClient::instance().retire_action_handler(error))return false;
        return leave_local_lobby(error);
    }
    if(SteamMatchmaking::instance().in_lobby()){error="wire retirement requires confirmed lobby absence";return false;}
    if(api)for(size_t slot=1;slot<ids.size();++slot)if(ids[slot]&&slot!=own&&!raw_close(api,ids[slot]))
        LOG_NET_INFO("[SessionWire] Steam P2P close at lobby retirement returned false slot={}",slot);
    stop_heartbeat();lost_members.clear();foreign_packets_logged=0;latched_pending=false;latched_retirement=0;
    handlers.erase(9);ids={};lobby=own=current_session=pending_session=last_refresh_session=0;mask=hello_ack=0;bound=hello_sent=ended=actions_suspended=false;
    refresh_allowed=restart_pending=false;remote_instances={};observed_slots={};discarded_epoch_packets=discarded_unknown_packets=0;
    failure.clear();last_logged.clear();repeats=retiring_packets=0;hello_started={};error.clear();return true;
}
}
