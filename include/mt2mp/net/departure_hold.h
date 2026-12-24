#pragma once
#include <cstdint>

namespace mt2mp::net {
// A departure interrupts the running session at the next tick boundary, and the Host then loads the world
// again. A session that can go on without the departed player holds the departure back instead: every reader
// on the game thread keeps the current members until the session took the smaller list (the bound members
// then equal the remaining ones) or gave up (release). A player who joins or returns always needs the shared
// world, so a join ends the hold.
class DepartureHold {
public:
    // Ends a hold that its session no longer serves.
    static constexpr uint64_t limit_ms=15000;
    void enable(bool value){
        if(enabled_==value)return;
        enabled_=value;released_=false;remaining_=0;since_=0;
    }
    // Called at each tick boundary. True while the departure stays hidden.
    bool hide(uint8_t bound,uint8_t remaining,bool joined,uint64_t now){
        if(!enabled_)return false;
        if(joined){release();return false;}
        if(remaining==bound){released_=false;remaining_=0;since_=0;return false;}
        if(released_)return false;
        if(!remaining_)since_=now;
        if(now-since_>=limit_ms){release();return false;}
        remaining_=remaining;return true;
    }
    void release(){if(enabled_)released_=true;remaining_=0;since_=0;}
    // The members that stay while a departure is held back; 0 when nobody left.
    uint8_t remaining()const{return remaining_;}
    // True while readers between two boundaries must not see a departure either.
    bool covers()const{return enabled_&&!released_;}
private:
    bool enabled_=false,released_=false;
    uint8_t remaining_=0;
    uint64_t since_=0;
};
}
