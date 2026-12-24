#include "mt2mp/net/memory_link.h"
#include "mt2mp/net/session.h"
#include "vendor/nlohmann/json.hpp"
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mt2mp::net;
using namespace mt2mp::net::session;
using std::chrono::milliseconds;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}

session_binding::Build build(const char* multiplayer="0.1.0",char plugin='a'){
    return {multiplayer,"0.6.3",std::string(64,plugin),std::string(64,'b'),std::string(64,'c')};
}
struct Logs {
    std::vector<std::pair<LogLevel,std::string>> lines;
    bool has(LogLevel level,const std::string& part)const{
        for(const auto& [kind,line]:lines)if(kind==level&&line.find(part)!=std::string::npos)return true;
        return false;
    }
};
constexpr uint64_t lobby_id=3,session_id=5;
// Up to four members over one MemoryNetwork with a manual clock; a member that is not "running" is not serviced.
struct World {
    link::MemoryNetwork network;
    std::array<std::unique_ptr<Session>,5> sessions{};
    std::array<Logs,5> logs{};
    std::array<bool,5> running{};
    Clock::time_point now=Clock::time_point{}+std::chrono::hours(1);
    uint8_t members;
    std::array<uint8_t,5> optional{};
    explicit World(uint8_t mask):members(mask){}
    Session& add(uint8_t slot,session_binding::Build own=build(),uint64_t instance=0){
        Identity id;id.lobby=lobby_id;id.session=session_id;id.own=slot;id.members=members;id.optional=optional[slot];id.instance=instance?instance:100+slot;id.build=own;
        sessions[slot]=std::make_unique<Session>(network.endpoint(slot),id,[this,slot](LogLevel level,const std::string& line){logs[slot].lines.emplace_back(level,line);});
        return *sessions[slot];
    }
    void start(uint8_t slot){
        std::string error;require(sessions[slot]->start(now,error),"session starts");running[slot]=true;
    }
    void advance(int64_t ms,int64_t step=250){
        for(int64_t done=0;done<ms;done+=step){
            now+=milliseconds(step);
            for(uint8_t slot=1;slot<=4;++slot)if(running[slot]&&sessions[slot])sessions[slot]->service(now);
        }
    }
    Session& at(uint8_t slot){return *sessions[slot];}
    void connect(){for(uint8_t slot=1;slot<=4;++slot)if(sessions[slot])start(slot);advance(1000);}
};
const uint8_t two=0b0011,three=0b0111;
std::vector<uint8_t> text(const char* value){return std::vector<uint8_t>(value,value+std::strlen(value));}
std::vector<uint8_t> raw_frame(uint64_t lobby,uint64_t session,uint64_t instance,uint64_t target,uint64_t sequence,uint8_t channel,const std::vector<uint8_t>& payload){
    link::FrameHeader header;header.lobby=lobby;header.session=session;header.instance=instance;header.target=target;header.sequence=sequence;
    header.channel=channel;header.length=uint32_t(payload.size());
    return link::encode_frame(header,payload.data());
}

void handshake(){
    World world(two);world.add(1);world.add(2);
    require(world.at(1).state()==State::Idle&&!world.at(1).connected(),"new session is idle");
    world.start(1);
    require(world.at(1).state()==State::Handshaking,"host waits for the client");
    world.start(2);world.advance(1000);
    require(world.at(1).connected()&&world.at(2).connected(),"both sides connected after hello and ack");
    std::string error;
    const auto a=text("alpha"),b=text("beta");
    require(world.at(1).send(4,a.data(),uint32_t(a.size()),0,error)&&world.at(1).send(9,b.data(),uint32_t(b.size()),2,error),"application sends accepted");
    world.advance(250);
    const auto got=world.at(2).drain(10);
    require(got.size()==2&&got[0].channel==4&&got[0].slot==1&&got[0].payload==a&&got[1].channel==9&&got[1].payload==b,"messages arrive in sending order with channel and sender");
    require(world.at(2).drain(10).empty(),"drain empties the inbox");
    require(world.at(1).local_instance()==101&&world.at(1).remote_instance(2)==102&&world.at(2).remote_instance(1)==101,"process instances learned");
    require(!world.at(1).send(4,nullptr,0,0,error)&&!world.at(1).send(3,a.data(),1,0,error)&&!world.at(1).send(32,a.data(),1,0,error)&&
        !world.at(1).send(4,a.data(),1,1,error)&&!world.at(1).send(4,a.data(),1,3,error),"empty, reserved, high channel, local target and absent target refused");
    require(world.at(1).connected()&&world.logs[1].has(LogLevel::Warn,"Send refused"),"refused sends are logged and do not end the session");
    World solo(0b0001);solo.add(1);solo.start(1);
    require(solo.at(1).connected(),"a Host without other members is connected at once");
}
void ordering(){
    World world(two);world.add(1);world.add(2);world.connect();
    std::string error;
    world.network.hold(1,2);
    for(uint8_t index=0;index<6;++index){const uint8_t value[]{index};require(world.at(1).send(uint8_t(4+index%3),value,1,0,error),"send queued");}
    world.network.release(1,2,true);
    world.advance(250);
    const auto got=world.at(2).drain(100);
    require(got.size()==6,"every message arrives through a reversed link");
    for(uint8_t index=0;index<6;++index)require(got[index].payload[0]==index&&got[index].channel==4+index%3,"order equals sending order across channels");
    world.network.duplicate_next(1,2);
    const uint8_t one[]{7};
    require(world.at(1).send(5,one,1,0,error),"send with duplicating link");
    world.advance(250);
    require(world.at(2).drain(10).size()==1&&world.at(2).connected(),"duplicate frame delivered once");
}
void late_acknowledgement(){
    World world(three);world.add(1);world.add(2);world.add(3);
    world.network.hold(3,2);
    world.connect();
    require(world.at(1).connected()&&!world.at(2).connected()&&!world.at(3).connected(),"only the Host heard everyone while 3 to 2 is held");
    std::string error;const auto a=text("early");
    require(world.at(1).send(4,a.data(),uint32_t(a.size()),0,error),"connected peer sends");
    world.advance(500);
    require(world.at(2).state()==State::Handshaking&&world.at(2).drain(10).empty(),"message waits while the handshake is open");
    world.network.release(3,2);world.advance(500);
    const auto got=world.at(2).drain(10);
    require(world.at(2).connected()&&world.at(3).connected()&&got.size()==1&&got[0].payload==a,"message delivered once connected");
}
void build_identity(){
    World world(two);world.add(1);world.add(2,build("0.1.1"));world.connect();
    const auto failure=world.at(2).failure();
    require(world.at(2).state()==State::Ended&&failure.cause==Cause::BuildMismatch,"client with another build ends");
    require(failure.detail.starts_with(session_binding::build_mismatch_prefix)&&failure.detail.find("the host has Multiplayer 0.1.0")!=std::string::npos,
        "failure text names both builds");
    require(!player_text(Cause::BuildMismatch).empty(),"build mismatch has a player text");
    require(world.at(1).connected()&&(world.at(1).departed()&0b10)&&world.logs[1].has(LogLevel::Error,"refused"),"host refuses the client and goes on");
    World files(two);files.add(1);files.add(2,build("0.1.0",'d'));files.connect();
    require(files.at(2).failure().detail.find("Your Multiplayer files differ from the host's")!=std::string::npos,"file difference named for the host");
    World garbage(two);garbage.add(1);garbage.add(2);garbage.start(1);
    garbage.network.inject(1,2,raw_frame(lobby_id,session_id,102,0,0,link::control_channel,text("{\"type\":\"hello\",\"for_instance\":0,\"build\":{}}")));
    garbage.advance(250);
    require(garbage.at(1).state()==State::Ended&&garbage.at(1).failure().cause==Cause::ProtocolError,"hello without a build identity is a protocol error");
}
void silence(){
    World both(two);both.add(1);both.add(2);both.connect();
    both.advance(300000);
    require(both.at(1).connected()&&both.at(2).connected()&&!both.at(1).departed(),"heartbeats keep both sides alive for five minutes");

    World clientGone(two);clientGone.add(1);clientGone.add(2);clientGone.connect();
    clientGone.running[2]=false;
    clientGone.advance(17000);
    require(clientGone.at(1).connected()&&!clientGone.at(1).departed(),"a client silent for less than 20 s is not lost");
    clientGone.advance(5000);
    require(clientGone.at(1).connected()&&clientGone.at(1).departed()==0b10&&clientGone.at(1).live_members()==0b01,"the Host drops a client silent for 20 s and goes on");
    require(!clientGone.at(1).membership_pending()&&clientGone.at(1).retirement_mask()==0b11,"membership readers see nothing before the tick boundary");
    clientGone.at(1).boundary();
    require(clientGone.at(1).membership_pending()&&clientGone.at(1).retirement_mask()==0b01,"the tick boundary latches the departure");
    std::string error;const auto a=text("x");
    require(!clientGone.at(1).send(4,a.data(),1,2,error)&&clientGone.at(1).connected(),"a departed member cannot be addressed");
    require(clientGone.logs[1].has(LogLevel::Warn,"lost (no heartbeat"),"the departure is logged");

    World hostGone(two);hostGone.add(1);hostGone.add(2);hostGone.connect();
    hostGone.running[1]=false;
    hostGone.advance(17000);
    require(hostGone.at(2).connected(),"a Host silent for less than 20 s is not lost");
    hostGone.advance(5000);
    require(hostGone.at(2).state()==State::Ended&&hostGone.at(2).failure().cause==Cause::HostLost&&hostGone.logs[2].has(LogLevel::Error,"Ended"),"a Client ends when the Host is silent for 20 s");

    World clients(three);clients.add(1);clients.add(2);clients.add(3);clients.connect();
    clients.running[3]=false;clients.advance(22000);
    require(clients.at(2).connected()&&clients.at(2).departed()==0,"a Client does not judge another Client");
}
void unanswered_hello(){
    World world(two);world.add(1);world.add(2);
    world.start(1);
    world.advance(19000);
    require(world.at(1).state()==State::Handshaking,"handshake still open after 19 s");
    world.advance(2000);
    require(world.at(1).connected()&&world.at(1).departed()==0b10,"the Host goes on without a Client that never answered");
    World silent_host(two);silent_host.add(1);silent_host.add(2);
    silent_host.start(2);
    silent_host.advance(19000);
    require(silent_host.at(2).state()==State::Handshaking,"Client handshake still open after 19 s");
    silent_host.advance(2000);
    require(silent_host.at(2).state()==State::Ended&&silent_host.at(2).failure().cause==Cause::HandshakeTimeout,"the Client handshake ends after 20 s");
    require(silent_host.at(2).failure().detail.find("required=3")!=std::string::npos&&silent_host.logs[2].has(LogLevel::Error,"Ended"),"timeout names the missing acknowledgements");
    require(silent_host.at(2).service(silent_host.now)==State::Ended,"an ended session stays ended");
    std::string error;const auto a=text("x");
    require(!silent_host.at(2).send(4,a.data(),1,0,error),"an ended session sends nothing");
}
void silent_third(){
    World world(three);world.add(1);world.add(2);world.add(3);
    world.start(1);world.start(2);
    world.advance(19000);
    require(world.at(1).state()==State::Handshaking&&world.at(2).state()==State::Handshaking,"both wait for the third player for 19 s");
    world.advance(2000);
    require(world.at(1).connected()&&world.at(1).departed()==0b100,"the Host goes on without the silent third player");
    require(world.at(2).connected()&&world.at(2).departed()==0&&world.logs[2].has(LogLevel::Warn,"going on without them"),"a silent third player does not throw the Client out");
    std::string error;const auto a=text("next epoch"),b=text("answer");
    require(world.at(1).send(4,a.data(),uint32_t(a.size()),2,error)&&world.at(2).send(4,b.data(),uint32_t(b.size()),1,error),"Host and Client send without the third player");
    world.advance(250);
    const auto toClient=world.at(2).drain(10),toHost=world.at(1).drain(10);
    require(toClient.size()==1&&toClient[0].payload==a&&toHost.size()==1&&toHost[0].payload==b,"their messages arrive");
    world.advance(60000);
    require(world.at(1).connected()&&world.at(2).connected(),"the pair stays connected");
    World leaving(three);leaving.add(1);leaving.add(2);leaving.add(3);
    leaving.start(1);leaving.start(2);leaving.advance(1000);
    leaving.network.inject(2,3,raw_frame(lobby_id,session_id,103,102,1,link::control_channel,text("{\"type\":\"leave\",\"for_instance\":0}")));
    leaving.advance(250);
    require(leaving.at(2).connected()&&leaving.logs[2].has(LogLevel::Info,"left during the handshake"),"a Client does not wait for a player who left during the handshake");
}
void leave(){
    World idle(two);idle.add(1);idle.add(2);
    idle.at(1).leave(idle.now);
    require(idle.at(1).state()==State::Ended&&idle.at(1).failure().cause==Cause::Left&&idle.network.endpoint(2).queued()==0,"leave from Idle ends without sending");
    World handshaking(two);handshaking.add(1);handshaking.add(2);handshaking.start(1);
    handshaking.at(1).leave(handshaking.now);
    require(handshaking.at(1).state()==State::Ended,"leave from Handshaking ends");
    World world(three);world.add(1);world.add(2);world.add(3);world.connect();
    world.at(3).leave(world.now);world.advance(500);
    require(world.at(3).state()==State::Ended&&world.at(3).failure().cause==Cause::Left&&world.at(1).connected()&&world.at(1).departed()==0b100,"a leaving Client departs from the Host's session");
    require(world.at(2).connected()&&world.at(2).departed()==0,"the other Client is not affected");
    world.at(3).leave(world.now);
    require(world.at(3).failure().cause==Cause::Left,"second leave changes nothing");
    world.at(1).leave(world.now);world.advance(500);
    require(world.at(2).state()==State::Ended&&world.at(2).failure().cause==Cause::HostLeft&&world.logs[2].has(LogLevel::Info,"Ended"),"a leaving Host ends the Clients' sessions");
    World broken(two);broken.add(1);broken.add(2);broken.connect();
    broken.network.fail(1,2,"cable");
    broken.at(2).leave(broken.now);
    require(broken.at(2).state()==State::Ended&&broken.at(2).failure().cause==Cause::Left,"leave works on a broken link");
}
void link_faults(){
    World world(three);world.add(1);world.add(2);world.add(3);world.connect();
    world.network.fail(1,3,"reset");world.advance(250);
    require(world.at(1).connected()&&world.at(1).departed()==0b100,"a faulted client connection departs from the Host");
    require(world.at(3).state()==State::Ended&&world.at(3).failure().cause==Cause::HostLost,"the client of a faulted connection loses the Host");
    World transport(two);transport.add(1);transport.add(2);transport.connect();
    transport.network.fail_transport(2,"adapter gone");transport.advance(250);
    require(transport.at(2).state()==State::Ended&&transport.at(2).failure().cause==Cause::TransportLost&&transport.at(2).failure().detail=="adapter gone","a transport fault ends the session with its cause");
}
void packet_checks(){
    World world(two);world.add(1);world.add(2);world.connect();
    world.network.inject(1,0,std::vector<uint8_t>(4096,0x55));
    world.network.inject(1,3,std::vector<uint8_t>(3,1));
    world.advance(250);
    require(world.at(1).connected()&&world.at(1).discarded_unknown()==2&&world.logs[1].has(LogLevel::Warn,"outside the current binding"),"unknown senders are ignored before any size check");
    world.network.inject(1,2,raw_frame(lobby_id,session_id+1,102,0,1,4,text("old")));
    world.network.inject(1,2,raw_frame(lobby_id,session_id,102,999,1,4,text("other process")));
    world.advance(250);
    require(world.at(1).connected()&&world.at(1).discarded_epoch()==2&&world.at(1).drain(10).empty(),"retired epoch and other process instance are ignored");
    World lobby(two);lobby.add(1);lobby.add(2);lobby.connect();
    lobby.network.inject(1,2,raw_frame(lobby_id+1,session_id,102,0,50,4,text("x")));lobby.advance(250);
    require(lobby.at(1).state()==State::Ended&&lobby.at(1).failure().cause==Cause::ProtocolError&&lobby.at(1).failure().detail.find("another lobby")!=std::string::npos,"another lobby from a member ends the session");
    World malformed(two);malformed.add(1);malformed.add(2);malformed.connect();
    malformed.network.inject(1,2,std::vector<uint8_t>(10,7));malformed.advance(250);
    require(malformed.at(1).state()==State::Ended&&malformed.at(1).failure().cause==Cause::ProtocolError&&malformed.logs[1].has(LogLevel::Error,"too short"),"a short packet from a member ends the session");
    World cut(two);cut.add(1);cut.add(2);cut.connect();
    cut.network.truncate_next(2,1,60);
    std::string error;const auto a=text("payload");
    require(cut.at(2).send(4,a.data(),uint32_t(a.size()),0,error),"send before truncation");
    cut.advance(250);
    require(cut.at(1).state()==State::Ended&&cut.at(1).failure().detail.find("bad length")!=std::string::npos,"a truncated packet from a member ends the session");
    World channel(two);channel.add(1);channel.add(2);channel.start(1);
    channel.network.inject(1,2,raw_frame(lobby_id,session_id,102,0,1,3,text("x")));channel.advance(250);
    require(channel.at(1).state()==State::Ended&&channel.at(1).failure().detail.find("channel 3")!=std::string::npos,"a reserved channel from a member ends the session");
    World control(two);control.add(1);control.add(2);control.start(1);
    control.network.inject(1,2,raw_frame(lobby_id,session_id,102,0,1,link::control_channel,text("{\"type\":\"dance\",\"for_instance\":0}")));control.advance(250);
    require(control.at(1).state()==State::Ended&&control.at(1).failure().detail.find("unknown type dance")!=std::string::npos,"an unknown control type ends the session");
}
void stream_gap(){
    World world(two);world.add(1);world.add(2);world.connect();
    world.network.inject(1,2,raw_frame(lobby_id,session_id,102,0,100000,4,text("far ahead")));
    world.advance(9000);
    require(world.at(1).connected()&&!world.at(1).departed(),"a hole younger than 10 s is waited for");
    world.advance(3000);
    require(world.at(1).connected()&&world.at(1).departed()==0b10&&world.logs[1].has(LogLevel::Warn,"sequence gap"),"a hole older than 10 s departs the peer although other frames keep arriving");
}
void restart(){
    World world(two);world.add(1);world.add(2);world.connect();
    // A frame the Host sent to the old process before the restart is still waiting in the link.
    world.network.inject(2,1,raw_frame(lobby_id,session_id,101,102,77,4,text("for the old process")));
    world.add(2,build(),999);world.start(2);world.advance(1500);
    require(world.at(1).restarted_mask()==0b10&&world.at(1).remote_instance(2)==999&&world.logs[1].has(LogLevel::Info,"process restarted"),"the Host sees the restarted process");
    require(!world.at(1).membership_pending(),"the restart reaches readers only at the boundary");
    world.at(1).boundary();
    require(world.at(1).membership_pending()&&world.at(1).connected()&&world.at(2).connected(),"the restart is latched and the pair is connected again");
    std::string error;const auto a=text("after restart"),b=text("reply");
    require(world.at(1).send(4,a.data(),uint32_t(a.size()),0,error)&&world.at(2).send(4,b.data(),uint32_t(b.size()),0,error),"both sides send after the restart");
    world.advance(500);
    const auto toClient=world.at(2).drain(10),toHost=world.at(1).drain(10);
    require(toClient.size()==1&&toClient[0].payload==a&&toHost.size()==1&&toHost[0].payload==b,"new streams deliver from sequence 1");
    require(world.at(2).discarded_epoch()>0,"frames for the old process were dropped");
}
std::vector<uint8_t> hello_frame(uint64_t instance,const session_binding::Build& own){
    const auto body=nlohmann::json{{"type","hello"},{"for_instance",0},{"build",session_binding::encode_build(own)}}.dump();
    return raw_frame(lobby_id,session_id,instance,0,0,link::control_channel,text(body.c_str()));
}
void optional_members(){
    // The relay layout: the Host is required, every other slot may come and go.
    World world(0b1111);world.optional[1]=0b1110;world.optional[2]=0b1100;world.optional[3]=0b1010;
    world.add(1);world.start(1);world.advance(5000);
    require(world.at(1).connected()&&world.at(1).present()==0b0001,"a Host with optional members is connected alone");
    world.advance(40000);
    require(world.at(1).connected()&&world.at(1).departed()==0,"absent optional members are not judged silent");
    std::string error;const auto a=text("nobody");
    require(world.at(1).send(4,a.data(),uint32_t(a.size()),0,error)&&!world.at(1).send(4,a.data(),uint32_t(a.size()),2,error),"a broadcast reaches nobody, a named absent target is refused");
    world.add(2);world.start(2);world.advance(1500);
    require(world.at(2).connected()&&world.at(1).present()==0b0011&&world.at(2).present()==0b0011,"a client that joins later is heard and acknowledged");
    const auto b=text("welcome");
    require(world.at(1).send(4,b.data(),uint32_t(b.size()),0,error),"Host sends to the joined client");world.advance(250);
    const auto got=world.at(2).drain(10);
    require(got.size()==1&&got[0].payload==b,"the first message of the new stream arrives");
    world.add(3);world.start(3);world.advance(2500);
    require(world.at(1).present()==0b0111&&world.at(2).present()==0b0111&&world.at(3).present()==0b0111,"clients find each other through repeated hellos");
    const auto c=text("between clients");
    require(world.at(2).send(5,c.data(),uint32_t(c.size()),3,error),"a client sends to another client");world.advance(250);
    const auto between=world.at(3).drain(10);
    require(between.size()==1&&between[0].slot==2&&between[0].payload==c,"the client message arrives with its sender");
    const auto roster=text("{\"roster\":1}");
    require(world.at(1).send(link::membership_channel,roster.data(),uint32_t(roster.size()),2,error),"the membership channel is open to the layer above");world.advance(250);
    const auto lane=world.at(2).drain(10);
    require(lane.size()==1&&lane[0].channel==link::membership_channel,"a membership message arrives on its own channel");
    const auto application=text("app");
    world.at(1).send(4,application.data(),3,2,error);world.at(1).send(link::membership_channel,roster.data(),uint32_t(roster.size()),2,error);world.advance(250);
    const auto wanted=world.at(2).drain(10,[](uint8_t channel){return channel==link::membership_channel;});
    require(wanted.size()==1&&wanted[0].channel==link::membership_channel&&world.at(2).drain(10).size()==1,"drain can leave other channels queued");
    world.running[3]=false;world.advance(22000);
    require(world.at(1).connected()&&world.at(1).departed()==0b0100&&world.at(2).connected()&&world.at(2).departed()==0,"a lost client departs from the Host, the other client does not judge it");
    world.network.inject(1,3,hello_frame(103,build()));world.advance(250);
    require(world.at(1).departed()==0b0100&&world.at(1).present()==0b0011,"the old process of a departed client stays out");
    world.network.reconnect(3);world.add(3,build(),777);world.start(3);world.advance(2500);
    require(world.at(1).departed()==0&&world.at(1).remote_instance(3)==777&&world.at(1).restarted_mask()&0b0100&&world.at(1).present()==0b0111,"a restarted process takes the slot again");
    require(world.at(3).connected()&&world.logs[1].has(LogLevel::Info,"returned with a new process"),"the returned client is connected");
    world.network.inject(1,3,raw_frame(lobby_id,session_id,777,0,0,4,text("x")));world.advance(250);
    require(world.at(1).state()==State::Ended&&world.at(1).failure().detail.find("unsequenced outside the control channel")!=std::string::npos,"an unsequenced application frame is a protocol error");
}
int main()try{
    handshake();ordering();late_acknowledgement();build_identity();silence();unanswered_hello();silent_third();leave();link_faults();packet_checks();stream_gap();restart();optional_members();
    std::cout<<checks<<" net session cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<" (check "<<checks<<")\n";return 1;}
