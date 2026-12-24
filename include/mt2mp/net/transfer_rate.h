#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <utility>

// Finds how fast the world transfer may send. Steam does not estimate the bandwidth of a connection: it
// sends at a configured rate, 256 KB/s unless told otherwise. The controller raises that rate while the
// receivers keep up, and takes it back to what really arrived when they fall behind or when the ping shows
// that packets queue up on the way.
namespace mt2mp::net {
class TransferRate {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr uint32_t minimum=256u*1024u;
    static constexpr uint32_t start=1024u*1024u;
    // The Host's whole upload, shared by the receivers.
    static constexpr uint32_t maximum=8u*1024u*1024u;
    static constexpr uint32_t window_minimum=384u*1024u;
    static constexpr uint32_t window_maximum=6u*1024u*1024u;
    static constexpr auto interval=std::chrono::seconds(1);
    static constexpr int ping_rise_ms=80;

    // `acknowledged` counts the bytes the receivers already hold.
    void begin(Clock::time_point now,size_t receivers,uint64_t acknowledged=0){
        *this={};acknowledged_=acknowledged;
        ceiling_=std::max(minimum,uint32_t(maximum/std::max<size_t>(1,receivers)));
        rate_=std::min(start,ceiling_);sampled_=now;
    }
    // `acknowledged` counts the bytes every receiver confirmed, `outstanding` the bytes sent beyond that and
    // `ping_ms` the slowest receiver's ping (negative while unknown). True when the rate changed.
    bool update(Clock::time_point now,uint64_t acknowledged,uint64_t outstanding,int ping_ms){
        if(now-sampled_<interval)return false;
        const auto elapsed=std::chrono::duration<double>(now-sampled_).count();
        const auto arrived=acknowledged>=acknowledged_?acknowledged-acknowledged_:0;
        goodput_=uint32_t(std::min(double(arrived)/elapsed,double(UINT32_MAX)));
        acknowledged_=acknowledged;sampled_=now;
        if(ping_ms>=0&&(lowest_ping_<0||ping_ms<lowest_ping_))lowest_ping_=ping_ms;
        // The first interval after a change still measures the previous rate.
        if(settling_){settling_=false;return false;}
        const auto before=rate_;
        const bool queued=ping_ms>=0&&ping_ms>lowest_ping_+ping_rise_ms;
        // With little under way the Host itself is the slow part, for example while its frame is blocked.
        const bool behind=double(goodput_)<0.8*rate_&&outstanding>=window_bytes()/2;
        if(queued||behind){
            probing_=false;
            rate_=std::clamp(uint32_t(0.9*std::min(rate_,goodput_)),std::min(minimum,ceiling_),ceiling_);
        }else if(double(goodput_)>=0.8*rate_){
            rate_=uint32_t(std::min(double(ceiling_),rate_*(probing_?2.0:1.1)));
        }
        settling_=rate_!=before;
        return rate_!=before;
    }
    uint32_t rate()const{return rate_;}
    // Bytes the receivers confirmed per second in the last full interval.
    uint32_t goodput()const{return goodput_;}
    // Unconfirmed bytes that may be under way: enough for the round trip, a frame on each side and a lost
    // packet's second try, so the rate and not the window decides the speed.
    uint32_t window_bytes()const{return std::clamp(uint32_t(0.75*rate_),window_minimum,window_maximum);}
private:
    Clock::time_point sampled_{};
    uint64_t acknowledged_=0;
    uint32_t rate_=start,ceiling_=maximum,goodput_=0;
    int lowest_ping_=-1;
    bool probing_=true,settling_=true;
};
// Speed of a transfer over its last few seconds, for the player. Steady enough for a remaining time.
class TransferMeter {
public:
    using Clock=std::chrono::steady_clock;
    void reset(){samples_.clear();}
    void add(Clock::time_point now,uint64_t bytes){
        if(!samples_.empty()&&bytes<samples_.back().second)reset();
        if(!samples_.empty()&&now-samples_.back().first<std::chrono::milliseconds(250))return;
        samples_.emplace_back(now,bytes);
        while(samples_.size()>2&&now-samples_.front().first>std::chrono::seconds(5))samples_.pop_front();
    }
    // 0 until a full second is measured.
    uint64_t per_second()const{
        if(samples_.size()<2)return 0;
        const auto elapsed=std::chrono::duration<double>(samples_.back().first-samples_.front().first).count();
        return elapsed<1?0:uint64_t(double(samples_.back().second-samples_.front().second)/elapsed);
    }
private:
    std::deque<std::pair<Clock::time_point,uint64_t>> samples_;
};
}
