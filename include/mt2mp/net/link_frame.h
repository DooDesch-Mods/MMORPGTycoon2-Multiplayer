#pragma once
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// The framing every link carries: a fixed header with the lobby, the session epoch and a per-peer sequence
// number, then the payload. Each peer sends one stream of frames; the receiver delivers them in sequence
// order whatever order the transport produced, so the order is the same on every path.
namespace mt2mp::net::link {
inline constexpr uint32_t frame_revision=3;
inline constexpr uint32_t max_frame_payload=65536;
inline constexpr uint8_t control_channel=0;
// Roster messages of the layer above the session (who takes part, which roster the Host published); the
// applications' channels 4..31 stay separate from it.
inline constexpr uint8_t membership_channel=1;
inline constexpr uint8_t first_application_channel=4,last_application_channel=31;

// `instance` names the sending process and `target` the receiving process the sender believes it talks to
// (0 while it does not know it yet). A receiver drops a frame addressed to another process instance, and
// a changed sender instance shows that the peer's process restarted.
struct FrameHeader {
    uint64_t lobby=0,session=0,instance=0,target=0,sequence=0;
    uint8_t channel=0;
    uint32_t length=0;
};
inline constexpr size_t frame_header_size=4+4+8+8+8+8+8+1+3+4;

inline void put(std::vector<uint8_t>& out,const void* value,size_t size){
    const auto* bytes=static_cast<const uint8_t*>(value);out.insert(out.end(),bytes,bytes+size);
}
// Appends the header and the payload. The caller checks payload size against max_frame_payload.
inline std::vector<uint8_t> encode_frame(const FrameHeader& header,const uint8_t* payload){
    std::vector<uint8_t> out;out.reserve(frame_header_size+header.length);
    put(out,"MT2L",4);put(out,&frame_revision,4);put(out,&header.lobby,8);put(out,&header.session,8);
    put(out,&header.instance,8);put(out,&header.target,8);put(out,&header.sequence,8);put(out,&header.channel,1);const uint8_t pad[3]{};put(out,pad,3);put(out,&header.length,4);
    if(header.length)put(out,payload,header.length);
    return out;
}
enum class Decode {Ok,TooShort,BadMagic,BadRevision,BadLength};
// `size` is the length the transport reported; `available` is how many bytes were actually read. A frame
// whose reported size is not exactly header plus declared payload is malformed, truncated or not.
inline Decode decode_frame(const uint8_t* data,size_t available,size_t size,FrameHeader& header,const uint8_t*& payload){
    if(size<frame_header_size||available<frame_header_size)return Decode::TooShort;
    if(std::memcmp(data,"MT2L",4))return Decode::BadMagic;
    uint32_t revision=0;std::memcpy(&revision,data+4,4);
    if(revision!=frame_revision)return Decode::BadRevision;
    FrameHeader value;
    std::memcpy(&value.lobby,data+8,8);std::memcpy(&value.session,data+16,8);std::memcpy(&value.instance,data+24,8);
    std::memcpy(&value.target,data+32,8);std::memcpy(&value.sequence,data+40,8);
    value.channel=data[48];std::memcpy(&value.length,data+52,4);
    if(value.length>max_frame_payload||size!=frame_header_size+value.length||available!=size)return Decode::BadLength;
    header=value;payload=data+frame_header_size;return Decode::Ok;
}

struct Message {
    uint8_t channel=0;
    std::vector<uint8_t> payload;
};

class SendStream {
public:
    // Sequence numbers start at 1. Sequence 0 marks an introduction (the hello), which belongs to no stream
    // and may be repeated or lost.
    uint64_t next(){return ++last_;}
    uint64_t last()const{return last_;}
private:
    uint64_t last_=0;
};

// Delivers the frames of one peer in sequence order. A frame ahead of the expected number waits in a
// bounded buffer; a frame already delivered or already waiting is dropped and counted.
class ReceiveStream {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr size_t max_waiting=256;
    static constexpr size_t max_waiting_bytes=4u*1024u*1024u;
    static constexpr auto gap_timeout=std::chrono::seconds(10);
    enum class Result {Delivered,Waiting,Duplicate,Overflow};

    // Appends every message that became deliverable to `ready`, in order.
    Result accept(uint64_t sequence,uint8_t channel,std::vector<uint8_t> payload,Clock::time_point now,std::vector<Message>& ready){
        if(!sequence||sequence<expected_||waiting_.contains(sequence)){++duplicates_;return Result::Duplicate;}
        if(sequence>expected_){
            if(waiting_.size()>=max_waiting||waiting_bytes_+payload.size()>max_waiting_bytes)return Result::Overflow;
            if(waiting_.empty())gap_since_=now;
            waiting_bytes_+=payload.size();
            waiting_.emplace(sequence,Message{channel,std::move(payload)});
            return Result::Waiting;
        }
        ready.push_back(Message{channel,std::move(payload)});++expected_;
        const auto before=waiting_.size();
        for(auto found=waiting_.find(expected_);found!=waiting_.end();found=waiting_.find(expected_)){
            waiting_bytes_-=found->second.payload.size();
            ready.push_back(std::move(found->second));waiting_.erase(found);++expected_;
        }
        // The clock keeps running while the hole in front of the waiting frames stays open; it restarts only
        // when a hole closed and a later one remains.
        if(waiting_.empty())gap_since_={};
        else if(waiting_.size()<before)gap_since_=now;
        return Result::Delivered;
    }
    // True when a frame has been missing for longer than gap_timeout while later ones wait.
    bool gap_expired(Clock::time_point now)const{return !waiting_.empty()&&now-gap_since_>gap_timeout;}
    uint64_t expected()const{return expected_;}
    size_t waiting()const{return waiting_.size();}
    uint64_t duplicates()const{return duplicates_;}
private:
    uint64_t expected_=1,duplicates_=0;
    size_t waiting_bytes_=0;
    Clock::time_point gap_since_{};
    std::map<uint64_t,Message> waiting_;
};
}
