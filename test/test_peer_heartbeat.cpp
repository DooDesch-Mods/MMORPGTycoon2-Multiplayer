#include "mt2mp/net/peer_heartbeat.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net::peer_heartbeat;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    using std::chrono::milliseconds;
    const auto start=Clock::time_point{}+std::chrono::hours(1);
    const auto at=[&](int64_t ms){return start+milliseconds(ms);};
    Monitor host;
    require(host.ping_due(at(0))&&!host.ping_due(at(1000))&&host.ping_due(at(2000)),"ping interval differs from 2 s");
    host.watch(0b0110,at(0));
    require(host.watched()==0b0110&&host.expire(at(20000))==0,"silence of exactly 20 s counted as lost");
    host.heard(3,at(15000));
    require(host.expire(at(20001))==0b0010,"silent slot 2 not lost after 20 s");
    require(host.watched()==0b0100,"lost slot still watched");
    require(host.silence_ms(2,at(20001))==20001,"silence duration wrong");
    require(host.expire(at(30000))==0,"lost slot reported twice");
    require(host.expire(at(35001))==0b0100,"slot 3 not lost 20 s after its last beat");
    Monitor rewatch;
    rewatch.watch(0b0001,at(0));rewatch.watch(0b0000,at(5000));rewatch.watch(0b0001,at(30000));
    require(rewatch.expire(at(40000))==0,"rewatched slot kept its old clock");
    Monitor taken;
    taken.watch(0b0010,at(0));taken.restart(0b0010,at(15000));
    require(taken.expire(at(25000))==0&&taken.expire(at(35001))==0b0010,"restarted slot used the previous account's clock");
    Monitor client;
    client.watch(0b0001,at(0));
    for(int64_t ms=2000;ms<=120000;ms+=2000){client.heard(1,at(ms));require(client.expire(at(ms))==0,"heard Host counted as silent");}
    client.heard(4,at(1000));
    require(client.watched()==0b0001,"beat from an unwatched slot started watching it");
    Monitor bounds;
    bounds.watch(0xff,at(0));
    require(bounds.watched()==0x0f,"slots above 4 watched");
    std::cout<<checks<<" peer heartbeat cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
