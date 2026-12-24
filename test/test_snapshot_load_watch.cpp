#include "mt2mp/net/snapshot_sync.h"
#include <iostream>

using mt2mp::net::SnapshotLoadWatch;
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
int main()try{
    using namespace std::chrono_literals;
    const auto start=SnapshotLoadWatch::Clock::time_point{}+1h;
    SnapshotLoadWatch watch;watch.begin(start);
    // A large world registers objects in every frame of a load that takes minutes.
    uint64_t reports=0,registrations=0;
    for(auto now=start;now<start+180s;now+=4ms){
        ++registrations;
        if(watch.sample_due(now)&&watch.observe(1,3,registrations,now))++reports;
    }
    check(reports==180,"progress is not limited to one report per second");
    check(watch.sample_due(start+200s)&&!watch.sample_due(start+200s),"one moment was sampled twice");
    // The last observation still reports what was registered since the previous sample.
    check(watch.registrations<registrations&&watch.observe(3,3,registrations,start+200s),"final progress was lost");
    watch.begin(start+300s);
    check(watch.sample_due(start+300s),"a new load did not sample at once");
    std::cout<<"snapshot load watch passed\n";return 0;
}catch(const std::exception& error){std::cerr<<"snapshot load watch failed: "<<error.what()<<'\n';return 1;}
