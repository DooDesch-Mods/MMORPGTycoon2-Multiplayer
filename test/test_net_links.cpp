#include "mt2mp/net/link_frame.h"
#include "mt2mp/net/relay_link.h"
#include "mt2mp/net/session.h"
#include "mt2mp/net/steam_link.h"
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <tuple>
using namespace mt2mp::net::link;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}

// SteamNetworkingMessage_t as far as the link reads it: data pointer at 0, size at 8, identity at 16.
struct FakeMessage {
    std::vector<uint8_t> raw=std::vector<uint8_t>(216,0);
    std::vector<uint8_t> payload;
    FakeMessage(uint64_t sender,std::vector<uint8_t> bytes):payload(std::move(bytes)){
        const uint8_t* data=payload.data();const int32_t size=int32_t(payload.size());
        std::memcpy(raw.data(),&data,sizeof(data));std::memcpy(raw.data()+steam_message_size_offset,&size,4);
        const auto identity=steam_identity(sender);std::memcpy(raw.data()+steam_message_identity_offset,&identity,sizeof(identity));
    }
};
struct FakeSteam {
    std::vector<std::tuple<uint64_t,std::vector<uint8_t>,int,int>> sent;
    std::vector<std::unique_ptr<FakeMessage>> incoming,kept;
    std::vector<uint64_t> accepted,closed;
    unsigned released=0;
    int send_result=steam_result_ok;
    bool accept_result=true;
    SteamMessagesApi api(){
        SteamMessagesApi value;value.self=this;
        value.send=[](void* self,const SteamIdentity& remote,const void* data,uint32_t size,int flags,int channel){
            auto& fake=*static_cast<FakeSteam*>(self);
            const auto* bytes=static_cast<const uint8_t*>(data);
            fake.sent.emplace_back(steam_id_of(remote),std::vector<uint8_t>(bytes,bytes+size),flags,channel);return fake.send_result;
        };
        value.receive=[](void* self,int channel,void** messages,int capacity){
            auto& fake=*static_cast<FakeSteam*>(self);
            if(channel!=steam_session_channel)return 0;
            int count=0;
            while(count<capacity&&!fake.incoming.empty()){
                messages[count++]=fake.incoming.front()->raw.data();
                fake.kept.push_back(std::move(fake.incoming.front()));fake.incoming.erase(fake.incoming.begin());
            }
            return count;
        };
        value.accept=[](void* self,const SteamIdentity& remote){auto& fake=*static_cast<FakeSteam*>(self);fake.accepted.push_back(steam_id_of(remote));return fake.accept_result;};
        value.close_session=[](void* self,const SteamIdentity& remote){static_cast<FakeSteam*>(self)->closed.push_back(steam_id_of(remote));return true;};
        value.release=[](void*){};
        return value;
    }
};
void steam_identity_layout(){
    const auto identity=steam_identity(76561198000000001ull);
    require(identity.type==16&&identity.size==8&&steam_id_of(identity)==76561198000000001ull,"identity carries the Steam ID");
    SteamIdentity other=identity;other.type=1;
    require(steam_id_of(other)==0,"identity of another type has no Steam ID");
    FakeMessage message(76561198000000002ull,{1,2,3});
    const auto view=read_steam_message(message.raw.data());
    require(view.data==message.payload.data()&&view.size==3&&view.sender==76561198000000002ull,"message view reads data, size and sender");
}
void steam_link(){
    FakeSteam steam;
    std::array<uint64_t,max_slot+1> physical{0,1001,1002,1003,0};
    SteamLink link(steam.api(),physical,2);
    std::string error;const uint8_t data[]{1,2,3};
    require(link.send(1,data,3,error)&&std::get<0>(steam.sent[0])==1001&&std::get<2>(steam.sent[0])==steam_send_reliable_no_nagle&&std::get<3>(steam.sent[0])==steam_session_channel,
        "send goes to the slot's account on the session channel, reliable");
    require(!link.send(2,data,3,error)&&!link.send(4,data,3,error)&&!link.send(0,data,3,error)&&!link.send(1,data,0,error)&&!link.send(1,data,SteamLink::max_datagram_bytes+1,error),
        "own slot, empty slot, slot 0, empty and oversize datagrams refused");
    steam.send_result=3;
    require(!link.send(3,data,3,error)&&error.find("EResult=3")!=std::string::npos,"a rejected send names the result code");
    steam.incoming.push_back(std::make_unique<FakeMessage>(1001,std::vector<uint8_t>{9,8}));
    steam.incoming.push_back(std::make_unique<FakeMessage>(7777,std::vector<uint8_t>(4096,1)));
    steam.incoming.push_back(std::make_unique<FakeMessage>(1002,std::vector<uint8_t>{5}));
    Datagram datagram;
    require(link.receive(datagram)&&datagram.slot==1&&datagram.size==2&&datagram.bytes==std::vector<uint8_t>({9,8}),"member message arrives with its slot");
    require(link.receive(datagram)&&datagram.slot==0&&datagram.size==4096,"unknown account arrives as slot 0 with its size");
    require(link.receive(datagram)&&datagram.slot==0&&datagram.size==1,"the local account's own message is not a member message");
    require(!link.receive(datagram),"no more messages");
    link.session_requested(1003);link.session_requested(9999);link.session_requested(1002);
    require(!link.receive(datagram)&&steam.accepted==std::vector<uint64_t>({1003})&&link.ignored_requests()==2&&link.accepted_sessions()==1,"only members' session requests are accepted");
    steam.accept_result=false;link.session_requested(1001);link.receive(datagram);
    require(link.failed_accepts()==1,"a refused accept is counted");
    Fault fault;
    link.session_failed(8888,5);link.session_failed(1003,4008);
    require(link.fault(fault)&&fault.slot==3&&fault.cause.find("4008")!=std::string::npos&&!link.fault(fault)&&link.foreign_failures()==1,"failure of a member becomes a fault, foreign failures are counted");
    link.close(1);link.close(2);link.close(4);
    require(steam.closed==std::vector<uint64_t>({1001}),"close ends the member's session only");
    steam.incoming.push_back(std::make_unique<FakeMessage>(1001,std::vector<uint8_t>(SteamLink::max_datagram_bytes+50,3)));
    require(link.receive(datagram)&&datagram.size==SteamLink::max_datagram_bytes+50&&datagram.bytes.size()==SteamLink::max_datagram_bytes,"an oversize message keeps its size and loses its tail");
    FrameHeader header;const uint8_t* payload=nullptr;
    require(decode_frame(datagram.bytes.data(),datagram.bytes.size(),datagram.size,header,payload)!=Decode::Ok,"the stream layer rejects the cut message");
}
void steam_tuning(){
    std::map<int,int32_t> values;
    SteamConfigApi config;require(!config.complete(),"an empty table cannot configure Steam");
    config.self=&values;config.set_global_int32=[](void* self,int value,int32_t data){(*static_cast<std::map<int,int32_t>*>(self))[value]=data;return value!=steam_config_receive_buffer_size||data<100;};
    require(set_steam_send_rate(config,512*1024)&&values[steam_config_send_rate_min]==512*1024&&values[steam_config_send_rate_max]==512*1024,"smallest and largest send rate are set together");
    require(!set_steam_buffers(config,8*1024*1024)&&values[steam_config_send_buffer_size]==8*1024*1024,"a refused buffer size is reported");
    FakeSteam steam;auto api=steam.api();
    const std::array<uint64_t,max_slot+1> physical{0,1001,1002,1003,0};
    require(SteamLink(api,physical,2).ping_ms(1)==-1,"ping is unknown without the status export");
    api.connection_status=[](void*,const SteamIdentity& remote,void*,void* status){
        const int32_t ping=int32_t(steam_id_of(remote)-1000);std::memcpy(static_cast<uint8_t*>(status)+steam_status_ping_offset,&ping,4);
        return steam_id_of(remote)==1003?steam_connection_connected:1;
    };
    SteamLink link(api,physical,2);
    require(link.ping_ms(3)==3&&link.ping_ms(1)==-1&&link.ping_ms(2)==-1&&link.ping_ms(4)==-1,"ping belongs to a connected member");
}
struct FakePort final : RelayPort {
    bool is_ready=true,is_connected=true,accepts=true;
    std::vector<std::pair<uint8_t,std::vector<uint8_t>>> sent;
    bool ready()const override{return is_ready;}
    bool connected()const override{return is_connected;}
    std::string failure()const override{return "port failure";}
    bool send(const uint8_t* data,uint32_t size,uint8_t slot)override{if(!accepts)return false;sent.emplace_back(slot,std::vector<uint8_t>(data,data+size));return true;}
};
void relay_link(){
    FakePort port;RelayLink link(port);
    std::string error;const uint8_t data[]{4,5};
    require(link.send(1,data,2,error)&&port.sent.size()==1&&port.sent[0].first==1,"send goes to the relay with the target slot");
    require(!link.send(0,data,2,error)&&!link.send(5,data,2,error)&&!link.send(1,data,0,error)&&!link.send(1,data,RelayLink::max_datagram_bytes+1,error),"invalid slot and size refused");
    port.is_ready=false;
    require(!link.send(1,data,2,error)&&error=="relay not ready"&&!link.ready(),"send before the relay accepted the identity refused");
    port.is_ready=true;port.accepts=false;
    require(!link.send(1,data,2,error)&&error.find("port failure")!=std::string::npos,"a rejected queue names the relay failure");
    link.deliver(2,data,2);link.deliver(9,data,2);link.deliver(0,data,2);
    Datagram datagram;
    require(link.receive(datagram)&&datagram.slot==2&&datagram.bytes==std::vector<uint8_t>({4,5}),"delivered datagram arrives with the relay's sender");
    require(link.receive(datagram)&&datagram.slot==0&&link.receive(datagram)&&datagram.slot==0&&!link.receive(datagram),"a sender outside 1..4 arrives as slot 0");
    Fault fault;
    require(!link.fault(fault),"no fault while connected");
    port.is_connected=false;
    require(link.fault(fault)&&fault.slot==0&&fault.cause.find("port failure")!=std::string::npos&&!link.fault(fault),"relay loss is reported once for the whole transport");
    FakePort other;RelayLink flooded(other);
    for(size_t index=0;index<RelayLink::max_inbox+5;++index)flooded.deliver(1,data,2);
    require(flooded.dropped()==5&&flooded.fault(fault)&&fault.cause.find("overflow")!=std::string::npos,"an overflowing inbox is a transport fault");
}
// Steam as the session sees it: a message from an account the receiver has not accepted yet waits, and the
// receiver's SessionRequest callback asks for the accept that releases it.
struct SteamNetwork {
    struct Endpoint {
        SteamNetwork* network=nullptr;uint64_t id=0;SteamLink* link=nullptr;
        std::set<uint64_t> accepted,requested;
        std::deque<std::pair<uint64_t,std::vector<uint8_t>>> inbox;
        std::vector<std::pair<uint64_t,std::vector<uint8_t>>> waiting;
        std::vector<std::unique_ptr<FakeMessage>> kept;
    };
    std::map<uint64_t,Endpoint> nodes;
    Endpoint& add(uint64_t id){auto& node=nodes[id];node.network=this;node.id=id;return node;}
    SteamMessagesApi api(uint64_t id){
        SteamMessagesApi value;value.self=&nodes.at(id);
        value.send=[](void* self,const SteamIdentity& remote,const void* data,uint32_t size,int,int){
            auto& from=*static_cast<Endpoint*>(self);
            const auto found=from.network->nodes.find(steam_id_of(remote));
            if(found==from.network->nodes.end())return 3;
            auto& to=found->second;const auto* bytes=static_cast<const uint8_t*>(data);
            std::vector<uint8_t> copy(bytes,bytes+size);
            if(to.accepted.contains(from.id))to.inbox.emplace_back(from.id,std::move(copy));
            else{
                to.waiting.emplace_back(from.id,std::move(copy));
                if(to.requested.insert(from.id).second&&to.link)to.link->session_requested(from.id);
            }
            return steam_result_ok;
        };
        value.receive=[](void* self,int,void** messages,int capacity){
            auto& node=*static_cast<Endpoint*>(self);int count=0;
            while(count<capacity&&!node.inbox.empty()){
                auto& [sender,bytes]=node.inbox.front();
                node.kept.push_back(std::make_unique<FakeMessage>(sender,std::move(bytes)));
                messages[count++]=node.kept.back()->raw.data();node.inbox.pop_front();
            }
            return count;
        };
        value.accept=[](void* self,const SteamIdentity& remote){
            auto& node=*static_cast<Endpoint*>(self);const auto from=steam_id_of(remote);
            node.accepted.insert(from);
            for(auto it=node.waiting.begin();it!=node.waiting.end();){
                if(it->first==from){node.inbox.push_back(std::move(*it));it=node.waiting.erase(it);}else ++it;
            }
            return true;
        };
        value.close_session=[](void*,const SteamIdentity&){return true;};
        value.release=[](void*){};
        return value;
    }
};
mt2mp::net::session_binding::Build steam_build(){
    return {"0.1.0","0.6.3",std::string(64,'a'),std::string(64,'b'),std::string(64,'c')};
}
void steam_session(){
    using namespace mt2mp::net::session;
    SteamNetwork network;
    auto& host_node=network.add(1001);auto& client_node=network.add(1002);network.add(7777);
    const std::array<uint64_t,max_slot+1> accounts{0,1001,1002,0,0};
    SteamLink host_link(network.api(1001),accounts,1),client_link(network.api(1002),accounts,2);
    host_node.link=&host_link;client_node.link=&client_link;
    Identity host_id;host_id.lobby=7;host_id.session=9;host_id.own=1;host_id.members=0b11;host_id.instance=11;host_id.build=steam_build();
    Identity client_id=host_id;client_id.own=2;client_id.instance=22;
    std::vector<std::string> logs;
    const auto sink=[&logs](LogLevel,const std::string& line){logs.push_back(line);};
    Session host(host_link,host_id,sink),client(client_link,client_id,sink);
    auto now=Clock::time_point{}+std::chrono::hours(1);
    std::string error;
    require(host.start(now,error)&&client.start(now,error),"sessions start over steam links");
    const auto run=[&](int64_t ms){for(int64_t done=0;done<ms;done+=250){now+=std::chrono::milliseconds(250);host.service(now);client.service(now);}};
    run(1500);
    require(host.connected()&&client.connected(),"handshake completes over Steam links");
    require(host_link.accepted_sessions()==1&&client_link.accepted_sessions()==1,"each side accepted the other's session once");
    const std::vector<uint8_t> first{1},second{2},third{3};
    require(host.send(4,first.data(),1,0,error)&&host.send(9,second.data(),1,2,error)&&host.send(4,third.data(),1,0,error),"messages sent");
    run(500);
    const auto got=client.drain(10);
    require(got.size()==3&&got[0].payload==first&&got[1].channel==9&&got[2].payload==third,"messages keep their order over Steam links");
    host_link.session_requested(7777);
    run(250);
    require(host_link.ignored_requests()==1&&host.connected()&&!host_node.accepted.contains(7777),"a session request from outside the binding is ignored");
    host_link.session_failed(1002,4008);
    run(250);
    require(host.connected()&&host.departed()==0b10,"a failed member session departs the member from the Host");
    client_link.session_failed(1001,4008);
    run(250);
    require(client.state()==State::Ended&&client.failure().cause==Cause::HostLost,"a failed Host session ends the Client");
}
int main()try{
    steam_identity_layout();steam_link();steam_tuning();relay_link();steam_session();
    std::cout<<checks<<" net link adapter cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
