#pragma once
#include <array>
#include <chrono>
#include <cstdint>

namespace mt2mp::net::peer_heartbeat {
using Clock=std::chrono::steady_clock;
inline constexpr auto interval=std::chrono::seconds(2);
// The beat runs on its own thread on both sides, so a save or world load on the game thread does
// not stop it; only a dead process or a lost network stays silent this long.
inline constexpr auto timeout=std::chrono::seconds(20);

// Tracks when each watched slot (1..4, bit slot-1) was last heard from. Pure state; the caller
// owns the thread and the lock.
class Monitor {
public:
    void reset(){*this=Monitor{};}
    // Sets the slots to judge. A newly watched slot gets a full timeout from now.
    void watch(uint8_t mask,Clock::time_point now){
        mask&=0x0f;
        for(uint64_t slot=1;slot<=4;++slot)if((mask&bit(slot))&&!(watched_&bit(slot)))last_[slot]=now;
        watched_=mask;
    }
    // Gives the slots in mask a full timeout from now, for example after another account took the slot.
    void restart(uint8_t mask,Clock::time_point now){for(uint64_t slot=1;slot<=4;++slot)if(mask&bit(slot))last_[slot]=now;}
    uint8_t watched()const{return watched_;}
    void heard(uint64_t slot,Clock::time_point now){if(slot>=1&&slot<=4&&(watched_&bit(slot)))last_[slot]=now;}
    bool ping_due(Clock::time_point now){
        if(last_ping_!=Clock::time_point{}&&now-last_ping_<interval)return false;
        last_ping_=now;return true;
    }
    // Returns the watched slots silent longer than the timeout and stops watching them.
    uint8_t expire(Clock::time_point now){
        uint8_t lost=0;
        for(uint64_t slot=1;slot<=4;++slot)if((watched_&bit(slot))&&now-last_[slot]>timeout)lost|=bit(slot);
        watched_&=uint8_t(~lost);return lost;
    }
    uint64_t silence_ms(uint64_t slot,Clock::time_point now)const{
        if(slot<1||slot>4||last_[slot]==Clock::time_point{})return 0;
        return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now-last_[slot]).count());
    }
private:
    static uint8_t bit(uint64_t slot){return uint8_t(1u<<(slot-1));}
    std::array<Clock::time_point,5> last_{};
    uint8_t watched_=0;
    Clock::time_point last_ping_{};
};
}
