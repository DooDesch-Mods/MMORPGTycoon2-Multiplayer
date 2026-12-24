#include "lobby_progress.h"
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/steam_matchmaking.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include <array>
#include <chrono>
#include <cstring>
namespace mt2mp::game::lobby_progress {
namespace {
using Phase=lobby_presentation::Phase;
using Status=lobby_presentation::Status;
using Clock=std::chrono::steady_clock;
constexpr uint8_t channel=12;
constexpr const char* status_key="mt2mp_status";
constexpr std::array<uint8_t,4> phase_packet{'M','P','U',1},status_packet{'M','P','S',1};
Phase received=Phase::Choosing;
bool claimed=false,was_member=false;
std::string last_error,published;
auto next=Clock::time_point{};
Phase sent=Phase::Failed;
// Relay slot 1..4 to status; only the local test receives statuses as packets.
std::array<Status,5> relayed{};
std::string published_status;uint64_t published_lobby=0;
auto next_status=Clock::time_point{};
void report(const std::string& cause){
    if(cause==last_error)return;
    if(cause.empty()){if(!last_error.empty())LOG_INFO("[LobbyProgress] Status publication recovered");}
    else LOG_WARN("[LobbyProgress] {}",cause);
    last_error=cause;
}
void receive(uint64_t sender,const uint8_t* data,uint32_t size){
    if(data&&size==5&&sender==1&&!std::memcmp(data,phase_packet.data(),4)&&data[4]<=uint8_t(Phase::Creating)){
        const auto phase=Phase(data[4]);
        if(received!=phase)LOG_INFO("[LobbyProgress] Host loading phase received={}",unsigned(phase));
        received=phase;report({});return;
    }
    if(data&&size>4&&size<=20&&sender>=1&&sender<relayed.size()&&!std::memcmp(data,status_packet.data(),4)){
        Status value;
        if(lobby_presentation::parse_status({reinterpret_cast<const char*>(data)+4,size-4},value)){relayed[sender]=value;report({});return;}
    }
    report("Rejected loading-status packet: sender, format or value differs");
}
bool claim(){
    if(claimed)return true;
    std::string error;
    if(!net::session_wire::claim_handler(channel,receive,error)){report(error);return false;}
    claimed=true;return true;
}
}
void tick(bool member,bool host,Phase phase){
    auto& match=net::SteamMatchmaking::instance();
    if(member!=was_member){received=Phase::Choosing;published.clear();next={};was_member=member;}
    if(!member||!claim())return;
    if(!host){
        if(Clock::now()<next)return;
        next=Clock::now()+std::chrono::seconds(1);
        if(!Config::instance().local_test){
            const auto value=match.get_lobby_data("mt2mp_world_phase");
            Phase parsed;
            if(lobby_presentation::parse_phase(value,parsed))received=parsed;
        }
        return;
    }
    const auto now=Clock::now();
    if(now<next&&phase==sent)return;
    next=now+std::chrono::seconds(2);
    if(sent!=phase)LOG_INFO("[LobbyProgress] Host loading phase published={}",unsigned(phase));
    sent=phase;
    const auto value=std::to_string(unsigned(phase));
    if(!Config::instance().local_test&&value!=published){
        std::string error;
        if(!match.publish_lobby_data("mt2mp_world_phase",value,error)){report(error);return;}
        published=value;
    }
    if(net::session_wire::connected()){
        const std::array<uint8_t,5> packet{'M','P','U',1,uint8_t(phase)};
        if(!net::session_wire::send(channel,packet.data(),uint32_t(packet.size()))){report("Loading-status transport queue rejected packet");return;}
    }
    report({});
}
Phase remote_phase(){return Config::instance().is_host?sent:received;}
void publish_status(bool member,const Status& status){
    const bool local=Config::instance().local_test;
    auto& match=net::SteamMatchmaking::instance();
    const auto lobby=!member?0:local?net::session_wire::session_id():match.current_lobby_id();
    if(lobby!=published_lobby){published_lobby=lobby;published_status.clear();next_status={};relayed.fill({});}
    if(!lobby)return;
    const auto now=Clock::now();
    const auto text=lobby_presentation::encode_status(status);
    // A running percentage changes every frame; two updates per second are enough to watch it.
    if(now<next_status)return;
    if(!local){
        if(text==published_status)return;
        next_status=now+std::chrono::milliseconds(500);
        if(match.set_member_data(status_key,text))published_status=text;
        return;
    }
    if(!claim()||!net::session_wire::connected())return;
    // The relay keeps no state for a peer that connects later, so the status is repeated.
    if(text==published_status&&now<next_status+std::chrono::seconds(2))return;
    next_status=now+std::chrono::milliseconds(500);
    std::string packet(reinterpret_cast<const char*>(status_packet.data()),status_packet.size());packet+=text;
    if(!net::session_wire::send(channel,reinterpret_cast<const uint8_t*>(packet.data()),uint32_t(packet.size()))){
        report("Player-status transport queue rejected packet");return;
    }
    published_status=text;
}
Status status(uint64_t member){
    Status value;
    if(Config::instance().local_test){
        if(member>=1&&member<relayed.size()&&(net::session_wire::peer_mask()&(1u<<(member-1))))value=relayed[member];
        return value;
    }
    const auto text=net::SteamMatchmaking::instance().member_data(member,status_key);
    if(!text.empty()&&!lobby_presentation::parse_status(text,value))report("Player status unreadable: "+text);
    return value;
}
}
