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
    // Ticks every 500 ms so no local stall resets the clocks.
    const auto run=[&](Monitor& monitor,uint8_t mask,uint64_t own,int64_t from,int64_t to){
        uint64_t lost=0;for(auto ms=from;ms<=to&&!lost;ms+=500)lost=monitor.silent(mask,own,at(ms));return lost;
    };
    Monitor host;
    require(host.ping_due(at(0))&&!host.ping_due(at(1000))&&host.ping_due(at(2000)),"ping interval differs from 2 s");
    host.force_ping();require(host.ping_due(at(2100)),"forced ping not due");
    require(run(host,0b0011,1,0,10000)==0,"first observation counted as silence");
    require(run(host,0b0011,1,10500,10500)==2,"silent Client not lost after 10 s");
    require(host.silence_ms(2,at(10500))==10500,"silence duration wrong");
    host.forget(2);require(host.silence_ms(2,at(11000))==0,"forgotten slot kept its clock");
    Monitor client;
    require(run(client,0b0001,2,0,0)==0,"Client did not start the Host clock");
    for(int64_t ms=500;ms<=30000;ms+=500){client.heard(1,at(ms));require(client.silent(0b0001,2,at(ms))==0,"heard Host counted as silent");}
    Monitor loading;
    require(run(loading,0b0001,2,0,0)==0,"loading monitor start");
    loading.announced(1,true,at(0));
    require(run(loading,0b0001,2,500,60000)==0,"loading Host lost before its load limit");
    loading.announced(1,false,at(60000));
    require(run(loading,0b0001,2,60500,70500)==1,"Host that finished loading not lost after 10 s");
    Monitor stalled;
    require(stalled.silent(0b0011,1,at(0))==0,"stall monitor start");
    require(stalled.silent(0b0011,1,at(30000))==0,"local frame stall counted against the peer");
    require(stalled.silent(0b0011,1,at(30500))==0&&stalled.silent(0b0011,1,at(31000))==0,"clock not restarted after local stall");
    Monitor own;
    require(run(own,0b0001,1,0,30000)==0,"own slot judged");
    std::cout<<checks<<" peer heartbeat cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
