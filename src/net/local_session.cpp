#include "mt2mp/net/local_session.h"
#include "mt2mp/net/departure_hold.h"
#include "mt2mp/net/local_membership.h"
#include "mt2mp/net/relay_link.h"
#include "mt2mp/net/session.h"
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/snapshot_sync.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "vendor/nlohmann/json.hpp"
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <windows.h>
#include <bcrypt.h>

// The relay path of the local two-client test. Transport and liveness (hello, heartbeat, timeouts, ordering)
// belong to session::Session over a RelayLink; this file keeps what is specific to the local test: the
// process roster the Host publishes, who takes part in the lobby, and the Host departure notice. Those
// travel as small JSON messages on the session's membership channel.
namespace mt2mp::net {
using json = nlohmann::json;
using clock = std::chrono::steady_clock;
namespace {
// Every session frame travels in this relay channel; the relay only routes it.
constexpr uint8_t relay_channel = 3;
constexpr size_t dispatch_per_tick = 64;
constexpr auto connect_limit = std::chrono::seconds(30);

class SidecarPort final : public link::RelayPort {
public:
    bool ready() const override { return SidecarClient::instance().ready(); }
    bool connected() const override { return SidecarClient::instance().connected(); }
    std::string failure() const override { return SidecarClient::instance().failure_reason(); }
    bool send(const uint8_t* data, uint32_t size, uint8_t slot) override {
        return SidecarClient::instance().send(relay_channel, data, size, slot);
    }
};
SidecarPort port;
link::RelayLink relay_link{port};

std::mutex state_mutex;
std::shared_ptr<session::Session> active;
local_membership::Registry membership;
local_membership::BoundaryChange boundary_change;
DepartureHold departure_hold;
// The game thread's view of the roster changes only here.
void membership_boundary(){
    boundary_change.boundary(membership,departure_hold.hide(membership.mask(),membership.retirement_mask(),membership.joined(),GetTickCount64()));
}
bool ended = false, is_host = false, session_started = false, connected_logged = false;
bool participating=false,membership_refresh=false;
uint64_t local_peer = 0, session_id = 0, observation = 0;
uint64_t announced_host_generation=0;
clock::time_point started{};
std::string status = "Connecting to the relay";
std::string host_left_snapshot, published_leave_snapshot, publish_leave_error;
// The process each remote slot showed when it was last announced to, and the departures already applied.
std::array<uint64_t, 5> announced_instance{};
uint8_t applied_departed = 0;

std::mutex handler_mutex;
std::unordered_map<uint8_t, SidecarHandler> handlers;
std::thread::id action_owner{};
std::atomic<bool> action_dispatching{false};
std::map<uint8_t, uint64_t> unclaimed;

bool departure_snapshot(const std::string& value) {
    if(value.size()!=36)return false;
    for(size_t i=0;i<value.size();++i){
        if(i==8||i==13||i==18||i==23){if(value[i]!='-')return false;}
        else if(!((value[i]>='0'&&value[i]<='9')||(value[i]>='a'&&value[i]<='f')))return false;
    }
    return true;
}
void end_session(const std::string& reason) {
    if (ended) return;
    ended = true; status = reason;
    LOG_NET_ERROR("[LOCAL] SESSION_ENDED: {}", reason);
    SidecarClient::instance().request_disconnect(reason);
}
std::string ended_text(const session::Failure& failure) {
    switch (failure.cause) {
    case session::Cause::BuildMismatch: return failure.detail;
    case session::Cause::HostLost: return "Session ended: connection to the host lost";
    case session::Cause::HostLeft: return "Session ended: Host left the session";
    case session::Cause::HandshakeTimeout: return "Session setup failed: handshake timed out after 30 seconds";
    case session::Cause::TransportLost: return "Session ended: transport lost: " + failure.detail;
    case session::Cause::Left: return "Session ended: left the session";
    default: return "Session ended: invalid data (" + failure.detail + ")";
    }
}
bool session_connected() { return active && active->connected(); }

json state_message(const char* type) {
    json value = {{"version", 2}, {"type", type}, {"participating", participating}};
    if (is_host) { value["generation"] = membership.generation(); value["slots"] = membership.bound(); }
    return value;
}
// target 0 is every member that has been heard.
bool transmit(const json& message, uint64_t target, std::string& error) {
    if (!active) { error = "local session not started"; return false; }
    const auto bytes = message.dump();
    if (!active->send(link::membership_channel, reinterpret_cast<const uint8_t*>(bytes.data()), uint32_t(bytes.size()), uint8_t(target), error)) {
        LOG_NET_ERROR("[LOCAL] Session membership queue failed target={} cause={}", target, error); return false;
    }
    return true;
}
bool publish_membership(std::string& error){
    if(!membership.commit_host(error))return false;
    // The commit runs on the game thread, so it is itself a membership boundary.
    boundary_change.boundary(membership);
    std::string cause;
    if(!transmit(state_message("state"),0,cause)){error="local Host membership queue failed: "+cause;return false;}
    LOG_NET_INFO("[LOCAL] Host roster published generation={} mask={}; shared world ACK still required",membership.generation(),membership.mask());
    error.clear();return true;
}

void receive_membership(uint8_t sender, const std::vector<uint8_t>& bytes) {
    try {
        if (sender < 1 || sender > 4 || sender == local_peer || bytes.size() > 4096) throw std::runtime_error("local membership sender or size invalid");
        const auto message = json::parse(bytes.begin(), bytes.end());
        if(!message.is_object()||!message.at("version").is_number_integer()||message.at("version")!=2||
           !message.at("participating").is_boolean()||!message.at("type").is_string())
            throw std::runtime_error("local membership version/schema differs");
        const auto type = message.at("type").get<std::string>();
        const auto joined = message.at("participating").get<bool>();
        if ((is_host && sender == 1) || (!is_host && sender != 1)) throw std::runtime_error("local membership sender differs from Host topology");
        if (type != "state" && type != "host_left") throw std::runtime_error("unknown local membership type");
        if (type == "host_left" && sender != 1) throw std::runtime_error("local Host membership type sent by a Client");
        if (sender == 1 && (!message.contains("generation") || !message.contains("slots"))) throw std::runtime_error("local Host roster fields missing");
        if (sender != 1 && (message.contains("generation") || message.contains("slots"))) throw std::runtime_error("local Client sent Host roster fields");
        const auto instance = active->remote_instance(sender);
        bool fresh = false; std::string error;
        if (!membership.observe(sender, instance, ++observation, fresh, error, joined)) {
            if (sender == 1 && membership.host_instance() && membership.host_instance() != instance) { end_session(error); return; }
            throw std::runtime_error(error);
        }
        if (sender == 1) {
            if (!message.at("generation").is_number_unsigned() || !message.at("slots").is_array() || message.at("slots").size() != 5)
                throw std::runtime_error("local Host roster generation/slots schema differs");
            local_membership::Slots slots{};
            for (size_t i = 0; i < slots.size(); ++i) {
                if (!message.at("slots").at(i).is_number_unsigned()) throw std::runtime_error("local Host roster slot is not an unsigned process identity");
                slots[i] = message.at("slots").at(i).get<uint64_t>();
            }
            const auto announced = message.at("generation").get<uint64_t>();
            if (!membership.stage(announced, slots, error)) throw std::runtime_error(error);
            if (announced > announced_host_generation) announced_host_generation = announced;
            if (!membership.generation() || membership_refresh) {
                if (membership.adopt_client(error)) membership_refresh = false;
                else if (!error.starts_with("info:")) throw std::runtime_error(error);
            }
        }
        if (type == "host_left") {
            if (is_host || !message.at("snapshot").is_string()) throw std::runtime_error("Host departure requires exact control fields");
            const auto snapshot = message.at("snapshot").get<std::string>();
            if (!departure_snapshot(snapshot)) throw std::runtime_error("Host departure snapshot is not a canonical UUID");
            host_left_snapshot = snapshot;
            LOG_NET_INFO("[LOCAL] Host departure received for shared snapshot={}", snapshot);
        }
    } catch (const std::exception& error) { LOG_NET_ERROR("[LOCAL] Membership message rejected sender={} cause={}", sender, error.what()); }
}

// Applies what the session saw since the last pass to the roster, and tells every newly heard process
// where this side stands.
void follow_session() {
    for (auto& delivery : active->drain(256, [](uint8_t channel) { return channel == link::membership_channel; }))
        receive_membership(delivery.slot, delivery.payload);
    if (ended) return;
    if (!is_host && (active->restarted_mask() & 1u)) { end_session("original local Host process changed; no Host migration"); return; }
    const auto departed = active->departed();
    for (uint8_t slot = 1; slot <= 4; ++slot) {
        const auto bit = uint8_t(1u << (slot - 1));
        if ((departed & bit) && !(applied_departed & bit)) membership.departed(slot);
    }
    applied_departed = departed;
    if (!active->connected()) return;
    for (uint8_t slot = 1; slot <= 4; ++slot) {
        if (slot == local_peer || (!is_host && slot != 1)) continue;
        const auto instance = active->remote_instance(slot);
        if (!instance || announced_instance[slot] == instance || (departed & (1u << (slot - 1)))) continue;
        std::string error;
        if (transmit(state_message("state"), slot, error)) announced_instance[slot] = instance;
    }
}
void maintain() {
    std::lock_guard lock(state_mutex);
    if (ended) return;
    auto& transport = SidecarClient::instance();
    if (!transport.connected()) { end_session("Session ended: transport lost: " + transport.failure_reason()); return; }
    const auto now = clock::now();
    if (!active) {
        if (!transport.ready()) {
            if (now - started > connect_limit) end_session("Session setup failed: handshake timed out after 30 seconds");
            return;
        }
        if (!session_started || !session_id || local_peer < 1 || local_peer > 4 || !membership.instance()) {
            end_session("Local session readiness requires its authenticated process identity"); return;
        }
        session::Identity identity;
        identity.lobby = identity.session = session_id; identity.own = uint8_t(local_peer); identity.members = 0x0f;
        identity.optional = is_host ? uint8_t(0x0e) : uint8_t(0x0f & ~1u & ~(1u << (local_peer - 1)));
        identity.handshake_limit = connect_limit; identity.instance = membership.instance(); identity.build = session_wire::local_build();
        auto created = std::make_shared<session::Session>(relay_link, identity, [](session::LogLevel level, const std::string& text) {
            if (level == session::LogLevel::Error) LOG_NET_ERROR("[LOCAL] {}", text);
            else if (level == session::LogLevel::Warn) LOG_NET_WARN("[LOCAL] {}", text);
            else LOG_NET_INFO("[LOCAL] {}", text);
        });
        std::string error;
        if (!created->start(now, error)) { end_session("Session ended: " + error); return; }
        active = std::move(created);
    }
    active->service(now);
    if (active->state() == session::State::Ended) { end_session(ended_text(active->failure())); return; }
    follow_session();
    if (!connected_logged && active->connected()) {
        connected_logged = true; status = "Local session connected";
        LOG_NET_INFO("[LOCAL] SESSION_CONNECTED peer={} host={}", local_peer, is_host ? 1 : 0);
    }
}
void dispatch_application() {
    std::shared_ptr<session::Session> current;
    { std::lock_guard lock(state_mutex); current = active; }
    if (!current) return;
    auto deliveries = current->drain(dispatch_per_tick, [](uint8_t channel) { return channel != link::membership_channel; });
    for (auto& delivery : deliveries) {
        SidecarHandler handler;
        { std::lock_guard lock(handler_mutex); auto found = handlers.find(delivery.channel); if (found != handlers.end()) handler = found->second; }
        if (!handler) {
            const auto count = ++unclaimed[delivery.channel];
            if ((count & (count - 1)) == 0)
                LOG_NET_WARN("[LOCAL] Message for unclaimed channel={} sender={} dropped total={}", delivery.channel, delivery.slot, count);
            continue;
        }
        try {
            if (delivery.channel == 9) action_dispatching = true;
            handler(delivery.slot, delivery.payload.data(), uint32_t(delivery.payload.size()));
            if (delivery.channel == 9) action_dispatching = false;
        } catch (const std::exception& error) {
            if (delivery.channel == 9) action_dispatching = false;
            SidecarClient::instance().request_disconnect("mainthread handler failed channel=" + std::to_string(delivery.channel) + " sender=" + std::to_string(delivery.slot) + " cause=" + error.what());
            break;
        }
    }
}
}
bool start_local_session() {
    const auto& config = Config::instance();
    {
        std::lock_guard lock(state_mutex);
        if (session_started) { LOG_NET_ERROR("[LOCAL] Session start refused: existing session cannot be implicitly reset; no reconnect"); return false; }
        session_started = true;
        ended = connected_logged = false;
        local_peer = config.peer_id; session_id = config.session_id; is_host = config.is_host; observation = 0;announced_host_generation=0;
        uint64_t instance=0;
        const auto result=BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&instance),sizeof instance,BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        std::string error;
        boundary_change.reset();
        if(result<0||!membership.initialize(local_peer,instance,error)){
            status=result<0?"local process identity generation failed NTSTATUS="+std::to_string(result):error;
            ended=true;LOG_NET_ERROR("[LOCAL] {}",status);return false;
        }
        participating=false;membership_refresh=false;
        announced_instance={};applied_departed=0;active.reset();
        started = clock::now(); status = "Connecting to the relay";
        host_left_snapshot.clear();published_leave_snapshot.clear();publish_leave_error.clear();
    }
    auto& transport = SidecarClient::instance();
    transport.register_session_handler(
        [](uint64_t sender, const uint8_t* bytes, uint32_t length) { relay_link.deliver(sender, bytes, length); }, maintain);
    return transport.init(session_id, local_peer, is_host);
}
void tick_local_session() {
    SidecarClient::instance().tick();
    if (local_session_connected()) dispatch_application();
    std::lock_guard lock(state_mutex);
    const auto before=boundary_change.changed(membership);
    membership_boundary();
    if(!before&&boundary_change.changed(membership))
        LOG_NET_INFO("[LOCAL] Membership change reached the tick boundary mask={} retirement_mask={}",membership.mask(),membership.retirement_mask());
}
bool local_session_connected() { std::lock_guard lock(state_mutex); return session_connected() && !ended && SidecarClient::instance().connected(); }
size_t local_session_peers() {
    std::lock_guard lock(state_mutex);const auto mask=membership.mask();size_t count=0;
    for(unsigned i=0;i<4;++i)if(mask&(1u<<i))++count;
    return count?count-1:0;
}
uint8_t local_session_peer_mask() {
    std::lock_guard lock(state_mutex);
    if(!session_connected()||ended||!SidecarClient::instance().connected()||local_peer<1||local_peer>4) return 0;
    return membership.mask();
}
std::string local_session_status() { std::lock_guard lock(state_mutex); return status; }
bool publish_local_host_leave(std::string& error) {
    std::lock_guard lock(state_mutex);
    if(!is_host){error.clear();return true;}
    const auto snapshot=current_snapshot_id();
    if(snapshot.empty()){error.clear();return true;}
    if(snapshot==published_leave_snapshot){error=publish_leave_error;return error.empty();}
    if(!departure_snapshot(snapshot)){error="local Host departure requires a canonical current snapshot";return false;}
    if(!session_connected()||ended||!SidecarClient::instance().connected()||!SidecarClient::instance().ready()){
        // Nobody can be told any more; the Clients see the Host go silent.
        published_leave_snapshot=snapshot;
        LOG_NET_WARN("[LOCAL] Host departure not announced: transport unavailable: {}; original={}",status,SidecarClient::instance().failure_reason());
        error.clear();return true;
    }
    // Retain this attempt even when the queue rejects it; Leave must not replay it.
    published_leave_snapshot=snapshot;
    auto message=state_message("host_left");message["snapshot"]=snapshot;
    std::string cause;
    if(!transmit(message,0,cause)){
        publish_leave_error="local Host departure queue failed: "+cause;
        error=publish_leave_error;return false;
    }
    LOG_NET_INFO("[LOCAL] Host departure queued for shared snapshot={}; peer native retirement still required",snapshot);
    error.clear();return true;
}
bool local_host_left(const std::string& snapshot) {
    std::lock_guard lock(state_mutex);
    return !is_host&&!snapshot.empty()&&snapshot==host_left_snapshot;
}
bool prepare_local_membership(std::string& error){
    std::lock_guard lock(state_mutex);
    if(!session_connected()||ended){error="info: awaiting physical local handshake";return false;}
    if(!participating){error="info: awaiting actual local lobby admission";return false;}
    if(membership.generation()){error.clear();return true;}
    if(is_host)return publish_membership(error);
    if(!membership.adopt_client(error))return false;
    boundary_change.boundary(membership);return true;
}
bool read_local_session_binding(std::array<uint64_t,5>& out,uint64_t& id,uint64_t& mine,std::string& error,bool retain_original){
    out={};id=mine=0;
    std::lock_guard lock(state_mutex);
    const auto& config=Config::instance();auto& transport=SidecarClient::instance();
    if(!session_started||!session_connected()||ended||!transport.connected()||!transport.ready()){
        error="Local physical binding requires started acknowledged transport: "+status;return false;
    }
    if(!config.local_test||!session_id||local_peer<1||local_peer>4||is_host!=(local_peer==1)||
       config.session_id!=session_id||config.peer_id!=local_peer||config.is_host!=is_host){
        error="Local physical binding transport session, local slot or role changed";return false;
    }
    if(!participating||membership_refresh){error="Local physical binding is retired or awaiting explicit membership refresh";return false;}
    const auto generation=membership.generation();
    if(!generation){error="info: awaiting explicit local membership preparation and Host roster";return false;}
    if((boundary_change.changed(membership)&&!(retain_original&&membership.retirement_mask()==membership.mask()))||
       (!is_host&&announced_host_generation!=generation)){
        error="Local physical binding has uncommitted membership changes";return false;
    }
    const auto& slots=membership.bound();
    if(!session_binding::valid(slots)||!membership.instance()||slots[local_peer]!=membership.instance()||
       !membership.host_instance()||slots[1]!=membership.host_instance()||membership.mask()!=session_binding::mask(slots)){
        error="Local physical binding committed roster differs from actual process identities";return false;
    }
    out=slots;id=session_id;mine=local_peer;error.clear();return true;
}
bool read_local_process_cohort(std::array<uint64_t,5>& out,uint64_t& generation,uint64_t& id,uint64_t& mine,std::string& error){
    out={};generation=id=mine=0;std::lock_guard lock(state_mutex);
    const auto& config=Config::instance();auto& transport=SidecarClient::instance();
    if(!session_started||!session_connected()||ended||!transport.connected()||!transport.ready()||
       !config.local_test||!session_id||local_peer<1||local_peer>4||is_host!=(local_peer==1)||
       config.session_id!=session_id||config.peer_id!=local_peer||config.is_host!=is_host||
       !participating||!membership.generation()){
        error="Recovery process observation requires its original local transport owner";return false;
    }
    const auto& original=membership.bound();const auto& observed=membership.observed();
    if(!session_binding::valid(original)||!observed[local_peer]||original[local_peer]!=observed[local_peer]||
       !observed[1]||original[1]!=observed[1]){
        error="Recovery process observation lost its original Host or local process";return false;
    }
    out=membership.cohort(departure_hold.covers());
    generation=membership.generation();id=session_id;mine=local_peer;error.clear();return true;
}
bool local_membership_pending(){std::lock_guard lock(state_mutex);return boundary_change.changed(membership);}
uint64_t local_membership_generation(){std::lock_guard lock(state_mutex);return membership.generation();}
uint8_t local_membership_retirement_mask(){std::lock_guard lock(state_mutex);return boundary_change.retirement_mask();}
void hold_local_departures(bool enabled){std::lock_guard lock(state_mutex);departure_hold.enable(enabled);}
uint8_t held_local_departure(){std::lock_guard lock(state_mutex);return departure_hold.remaining();}
void release_local_departure(){std::lock_guard lock(state_mutex);departure_hold.release();}
bool retain_local_members(uint8_t remaining,std::string& error){
    std::lock_guard lock(state_mutex);
    if(!session_connected()||ended||membership_refresh){error="Local member list needs its running session";return false;}
    if(!membership.retain(remaining,error))return false;
    membership_boundary();
    LOG_NET_INFO("[LOCAL] Session goes on with members mask={} generation={}",remaining,membership.generation());
    return true;
}
void undo_retain_local_members(){
    std::lock_guard lock(state_mutex);membership.undo_retain();membership_boundary();
}
void retire_local_membership(){std::lock_guard lock(state_mutex);membership_refresh=true;}
bool refresh_local_membership(std::string& error){
    std::lock_guard lock(state_mutex);
    if(!is_host||!membership_refresh){error="local membership refresh requires retired Host world";return false;}
    if(!publish_membership(error))return false;
    membership_refresh=false;error.clear();return true;
}
bool join_local_lobby(std::string& error){
    std::lock_guard lock(state_mutex);
    if(!session_connected()||ended){error="local lobby join requires the physical Host connection";return false;}
    const bool prior=participating;participating=true;
    std::string cause;
    if(!transmit(state_message("state"),is_host?0:1,cause)){participating=prior;error="local lobby join queue failed: "+cause;return false;}
    error.clear();return true;
}
bool leave_local_lobby(std::string& error){
    std::lock_guard lock(state_mutex);
    participating=false;membership_refresh=true;
    if(!session_connected()||ended){
        LOG_NET_WARN("[LOCAL] Lobby departure not announced: the session already ended: {}",status);
        error.clear();return true;
    }
    std::string cause;
    if(!is_host&&!transmit(state_message("state"),1,cause)){error="local lobby departure queue failed: "+cause;return false;}
    error.clear();return true;
}

bool pump_local_channel(uint8_t channel,std::string& error){
    SidecarClient::instance().tick();
    if(!local_session_connected()){error="Local session is not connected: "+SidecarClient::instance().failure_reason();return false;}
    std::shared_ptr<session::Session> current;
    { std::lock_guard lock(state_mutex); current = active; }
    SidecarHandler handler;
    { std::lock_guard lock(handler_mutex); const auto found = handlers.find(channel); if (found != handlers.end()) handler = found->second; }
    if(!current||!handler){error="Local channel has no session or handler channel="+std::to_string(channel);return false;}
    for (auto& delivery : current->drain(dispatch_per_tick, [channel](uint8_t value) { return value == channel; }))
        handler(delivery.slot, delivery.payload.data(), uint32_t(delivery.payload.size()));
    error.clear();return true;
}
bool send_local(uint8_t channel,const uint8_t* data,uint32_t size,uint64_t target){
    std::shared_ptr<session::Session> current;
    { std::lock_guard lock(state_mutex); current = active; }
    if(!current||target>4)return false;
    std::string error;
    return current->send(channel,data,size,uint8_t(target),error);
}
void register_local_handler(uint8_t channel,SidecarHandler handler){
    if(channel<link::first_application_channel||channel>link::last_application_channel){LOG_NET_ERROR("[LOCAL] Handler registration refused: channel={} is not an application channel",channel);return;}
    std::lock_guard lock(handler_mutex);handlers[channel]=std::move(handler);
}
bool claim_local_handler(uint8_t channel,SidecarHandler handler,std::string& error){
    if(channel<link::first_application_channel||channel>link::last_application_channel||!handler){error="exclusive channel claim requires an application channel and a handler";return false;}
    std::lock_guard lock(handler_mutex);
    if(handlers.contains(channel)){error="channel already claimed: "+std::to_string(channel);return false;}
    if(channel==9)action_owner=std::this_thread::get_id();
    handlers.emplace(channel,std::move(handler));error.clear();return true;
}
bool retire_local_action_handler(std::string& error){
    std::shared_ptr<session::Session> current;
    { std::lock_guard lock(state_mutex); current = active; }
    std::lock_guard lock(handler_mutex);
    if(action_dispatching||(action_owner!=std::thread::id{}&&action_owner!=std::this_thread::get_id())){error="local action retirement requires idle channel owner thread";return false;}
    handlers.erase(9);action_owner={};
    // Packets of the retired world that are already queued must not reach the next handler.
    if(current)current->drain(~size_t(0),[](uint8_t channel){return channel==9;});
    error.clear();return true;
}
} // namespace mt2mp::net
