#include "coop_cursor/core.h"
#include "coop_cursor/runtime.h"
#include "coop_cursor/session_context.h"
#include "typed_action/ordered_revision.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::game::coop_cursor;
namespace action=mt2mp::action_session;
namespace revision=mt2mp::action_session::ordered_revision;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    // The agreed tick is the only revision: zero before the first tick and while locked.
    action::tick_commands::State state;
    require(revision::agreed(state)==0,"unstarted queue published a revision");
    state.next_tick=1;require(revision::agreed(state)==0,"revision published before the first tick");
    state.consuming=true;require(revision::agreed(state)==1,"consumed tick is not the revision");
    state.consuming=false;state.next_tick=2;require(revision::agreed(state)==1,"completed tick is not the revision");
    state.next_tick=9;require(revision::agreed(state)==8,"revision does not follow the tick boundary");
    state.locked=true;require(revision::agreed(state)==0,"locked queue published a revision");

    // Host and Client read the same ordered session; each publishes for its own peer.
    action::Context host_session;host_session.session=42;host_session.local_peer=1;host_session.peer_mask=3;
    host_session.role=action::Role::Host;host_session.snapshot_uuid="11111111-1111-4111-8111-111111111111";
    auto client_session=host_session;client_session.local_peer=2;client_session.role=action::Role::Client;
    Context host,client;std::string error;
    require(session_context(true,true,host_session,42,1,3,"world",host,error),"Host ordered session context rejected");
    require(session_context(true,true,client_session,42,2,3,"world",client,error),"Client ordered session context rejected");
    require(client.local_peer==2&&client.snapshot==host.snapshot&&client.scene=="world","Client context differs from its session");
    Context stale{1,1,1,"x","y"};
    require(session_context(false,true,client_session,42,2,3,"world",stale,error)&&stale==Context{},"inactive session left a cursor context");
    require(!session_context(true,true,client_session,43,2,3,"world",stale,error)&&stale==Context{},"foreign transport session admitted");
    stale=Context{1,1,1,"x","y"};
    require(session_context(true,false,client_session,42,2,3,"world",stale,error)&&stale==Context{}&&error.empty(),"Controller hold produced a cursor context or an error");

    // A Client marker publishes from the ordered session alone, with no state-copy bridge.
    Core sender;sender.configure(host);
    const Sample position{std::array<float,3>{8020,70.5f,8550}};
    Packet packet;require(sender.publish(position,packet,error),"Host sample not published");
    const auto text=encode(packet).dump();
    unsigned shows=0;
    Runtime runtime({[&](Context& c,std::string&){c=client;return true;},
        [&](Sample& sample,std::string&){sample=position;return true;},
        [&](uint8_t,const uint8_t*,uint32_t,std::string&){return true;},
        [&](uint64_t peer,const std::array<float,3>& point,std::string&){require(peer==1&&point==*position.position,"marker changed peer or position");++shows;return true;},
        [&](uint64_t,std::string&){return true;}});
    require(runtime.tick(1000),"Client cursor tick failed");
    require(runtime.receive(1,reinterpret_cast<const uint8_t*>(text.data()),uint32_t(text.size()),1001)==Reception::Applied,"Client rejected Host cursor");
    require(runtime.tick(1002)&&shows==1,"Client marker did not publish from the ordered session");
    std::cout<<checks<<" ordered co-op cursor checks passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
