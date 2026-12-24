#include "mt2mp/net/transfer_rate.h"
#include <deque>
#include <iostream>
#include <stdexcept>
#include <string>
using mt2mp::net::TransferRate;
using Clock=TransferRate::Clock;
unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}

// A Steam connection as the transfer sees it, in steps of one 60 Hz frame: Steam releases the queued bytes at
// the configured rate, the narrowest hop forwards `capacity` bytes per second and drops what does not fit its
// queue, and dropped bytes are sent again. The receiver's confirmation travels back over the same distance.
struct Path {
    double capacity=0,round_trip=0.05,hop_queue=512*1024;
    double pickup=0; // seconds between two looks at the received packets, on both sides
};
struct Outcome {double seconds=0,sent_twice=0;uint32_t rate=0;int highest_ping=0;};
constexpr double frame=1.0/60;

Outcome transfer(const Path& path,double bytes,bool adaptive){
    TransferRate control;auto now=Clock::time_point{}+std::chrono::hours(1);
    control.begin(now,1);
    double handed=0,steam_queue=0,hop=0,confirmed=0;
    std::deque<std::pair<double,double>> confirmations;
    Outcome out;
    for(double time=0;time<3600;time+=frame){
        now+=std::chrono::microseconds(int64_t(frame*1e6));
        while(!confirmations.empty()&&confirmations.front().first<=time){confirmed+=confirmations.front().second;confirmations.pop_front();}
        if(confirmed>=bytes-1){out.seconds=time;out.rate=control.rate();return out;}
        const int ping=int((path.round_trip+hop/path.capacity)*1000);
        out.highest_ping=std::max(out.highest_ping,ping);
        double rate=256*1024,window=384*1024;
        if(adaptive){
            control.update(now,uint64_t(confirmed),uint64_t(handed-confirmed),ping);
            rate=control.rate();window=control.window_bytes();
        }
        const double more=std::min(bytes-handed,std::max(0.0,window-(handed-confirmed)));
        handed+=more;steam_queue+=more;
        const double released=std::min(steam_queue,rate*frame);
        steam_queue-=released;hop+=released;
        const double forwarded=std::min(hop,path.capacity*frame);hop-=forwarded;
        const double dropped=std::max(0.0,hop-path.hop_queue);hop-=dropped;steam_queue+=dropped;out.sent_twice+=dropped;
        if(forwarded>0)confirmations.emplace_back(time+path.round_trip+path.pickup,forwarded);
    }
    throw std::runtime_error("transfer did not finish within an hour");
}

void steps(){
    TransferRate control;auto now=Clock::time_point{}+std::chrono::hours(1);
    control.begin(now,1);
    require(control.rate()==TransferRate::start&&control.window_bytes()>=TransferRate::window_minimum,"a transfer starts at the start rate");
    uint64_t confirmed=0;
    const auto second=[&](double share,int ping){
        now+=std::chrono::seconds(1);confirmed+=uint64_t(share*control.rate());
        return control.update(now,confirmed,control.window_bytes(),ping);
    };
    require(!control.update(now+std::chrono::milliseconds(500),1000,1000,40),"nothing is judged before a full interval");
    require(!second(0.3,40),"the interval in which the stream starts is not judged");
    require(second(1.0,40)&&control.rate()==2*TransferRate::start,"a receiver that keeps up doubles the rate");
    require(!second(0.5,40)&&control.rate()==2*TransferRate::start,"the interval after a change is not judged");
    require(second(1.0,40)&&control.rate()==4*TransferRate::start,"the rate doubles until the first setback");
    second(1.0,40);
    const auto high=control.rate();
    require(second(0.5,40)&&control.rate()<high/2&&control.rate()>high/3,"a receiver that falls behind sets the rate to what arrived");
    second(1.0,40);
    const auto settled=control.rate();
    require(second(1.0,40)&&control.rate()>settled&&control.rate()<settled*1.2,"after a setback the rate rises in small steps");
    second(1.0,40);
    const auto before=control.rate();
    require(second(1.0,400)&&control.rate()<before,"a risen ping lowers the rate");
    TransferRate idle;now+=std::chrono::hours(1);idle.begin(now,1);
    now+=std::chrono::seconds(1);idle.update(now,0,0,40);
    now+=std::chrono::seconds(1);
    require(!idle.update(now,0,0,40)&&idle.rate()==TransferRate::start,"a Host that hands over nothing learns nothing about the path");
    TransferRate slow;slow.begin(now,1);
    for(int index=0;index<20;++index){now+=std::chrono::seconds(1);slow.update(now,0,TransferRate::window_maximum,-1);}
    require(slow.rate()==TransferRate::minimum,"the rate never falls below Steam's own default");
    TransferRate shared;shared.begin(now,3);uint64_t total=0;
    for(int index=0;index<60;++index){now+=std::chrono::seconds(1);total+=shared.rate();shared.update(now,total,shared.window_bytes(),-1);}
    require(uint64_t(shared.rate())*3<=TransferRate::maximum&&shared.rate()>TransferRate::maximum/4,"three receivers share the upload limit");
}
void meter(){
    mt2mp::net::TransferMeter meter;auto now=Clock::time_point{}+std::chrono::hours(1);
    meter.add(now,50'000'000);
    require(meter.per_second()==0,"one sample has no speed");
    for(int tick=1;tick<=600;++tick)meter.add(now+std::chrono::milliseconds(tick*16),50'000'000+uint64_t(tick)*16'000);
    require(meter.per_second()>990'000&&meter.per_second()<1'010'000,"speed ignores the bytes held before the start");
    now+=std::chrono::seconds(20);
    for(int tick=0;tick<600;++tick)meter.add(now+std::chrono::milliseconds(tick*16),70'000'000);
    require(meter.per_second()==0,"a standing transfer has no speed");
    meter.add(now+std::chrono::seconds(30),1000);
    require(meter.per_second()==0,"a new transfer starts anew");
}
// 122.7 MB is a large world of a long game.
constexpr double large_world=122.7e6;
void line(const char* name,double megabits,double round_trip,double before_pickup){
    Path path;path.capacity=megabits*1e6/8;path.round_trip=round_trip;
    auto old_path=path;old_path.pickup=before_pickup;
    const auto fixed=transfer(old_path,large_world,false),adaptive=transfer(path,large_world,true);
    const double ideal=large_world/path.capacity,limit=large_world/TransferRate::maximum;
    std::cout<<name<<" upload_mbit="<<megabits<<" fixed_s="<<int(fixed.seconds)<<" adaptive_s="<<int(adaptive.seconds)
        <<" ideal_s="<<int(std::max(ideal,limit))<<" sent_twice_percent="<<int(100*adaptive.sent_twice/large_world)<<" highest_ping_ms="<<adaptive.highest_ping<<"\n";
    require(adaptive.seconds<=std::max(ideal,limit)*1.45+8,std::string(name)+": the transfer uses most of the upload");
    require(adaptive.seconds<=fixed.seconds*1.02,std::string(name)+": the transfer is not slower than at the fixed rate");
    require(adaptive.sent_twice<large_world*0.1,std::string(name)+": the transfer does not flood the path");
}
int main()try{
    steps();meter();
    line("slow DSL",2,0.06,0.25);
    line("DSL",10,0.05,0.25);
    line("VDSL",40,0.04,0.25);
    line("fibre",200,0.03,0.25);
    line("far away",40,0.25,0.25);
    std::cout<<checks<<" transfer rate checks passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
