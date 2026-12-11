#pragma once
#include <array>
#include <chrono>
#include <cstdint>

namespace mt2mp::net::peer_heartbeat {
using Clock=std::chrono::steady_clock;
inline constexpr auto interval=std::chrono::seconds(2);
// A peer that runs its game loop answers within this time.
inline constexpr auto timeout=std::chrono::seconds(10);
// A peer that announced a world load blocks its game thread; its native load has its own 900 s limit.
inline constexpr auto loading_timeout=std::chrono::seconds(900);
// Longer local frame gaps mean this process could not read packets, so silence is not judged on them.
inline constexpr auto local_stall=std::chrono::seconds(1);

// Tracks when each bound slot (1..4) was last heard from. Pure state, driven by the wire tick.
class Monitor {
public:
    void reset(){*this=Monitor{};}
    // Any current-epoch packet from a bound member proves the peer is alive.
    void heard(uint64_t slot,Clock::time_point now){if(valid(slot))peers_[slot].last=now;}
    void announced(uint64_t slot,bool loading,Clock::time_point now){if(valid(slot)){peers_[slot].loading=loading;peers_[slot].last=now;}}
    bool ping_due(Clock::time_point now){
        if(last_ping_!=Clock::time_point{}&&now-last_ping_<interval)return false;
        last_ping_=now;return true;
    }
    void force_ping(){last_ping_={};}
    // Returns the first slot in mask (bit slot-1) whose silence exceeds its limit, or 0.
    uint64_t silent(uint8_t mask,uint64_t own,Clock::time_point now){
        const bool stalled=last_tick_!=Clock::time_point{}&&now-last_tick_>local_stall;
        last_tick_=now;
        for(uint64_t slot=1;slot<peers_.size();++slot){
            if(slot==own||!(mask&(1u<<(slot-1))))continue;
            auto& peer=peers_[slot];
            if(peer.last==Clock::time_point{}||stalled){peer.last=now;continue;}
            if(now-peer.last>(peer.loading?loading_timeout:timeout))return slot;
        }
        return 0;
    }
    uint64_t silence_ms(uint64_t slot,Clock::time_point now)const{
        if(!valid(slot)||peers_[slot].last==Clock::time_point{})return 0;
        return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now-peers_[slot].last).count());
    }
    // Restarts the clock for one slot after its silence was handled.
    void forget(uint64_t slot){if(valid(slot))peers_[slot]={};}
private:
    struct Peer {Clock::time_point last{};bool loading=false;};
    static bool valid(uint64_t slot){return slot>=1&&slot<=4;}
    std::array<Peer,5> peers_{};
    Clock::time_point last_ping_{},last_tick_{};
};
}
