#pragma once
#include "mt2mp/net/link.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// The Steam transport: ISteamNetworkingMessages through the flat API of steam_api64.dll, one channel for
// every session frame. The class holds the Link logic (slot mapping, session acceptance, fault
// translation) over a small function table, so it runs in unit tests without Steam; the table is filled
// from the DLL's exports in steam_link.cpp.
namespace mt2mp::net::link {
// Layout of the Steamworks types the flat API passes by pointer (steamnetworkingtypes.h): a
// SteamNetworkingIdentity is a type, a byte count and 128 bytes of union.
struct SteamIdentity {
    int32_t type=0;
    int32_t size=0;
    uint8_t data[128]{};
};
static_assert(sizeof(SteamIdentity)==136);
inline constexpr int32_t steam_identity_type_steam_id=16;
inline constexpr int steam_result_ok=1;
inline constexpr int steam_send_reliable_no_nagle=9;
inline constexpr int steam_session_channel=0;
inline constexpr size_t steam_receive_batch=16;

inline SteamIdentity steam_identity(uint64_t steam_id){
    SteamIdentity identity;identity.type=steam_identity_type_steam_id;identity.size=8;
    std::memcpy(identity.data,&steam_id,8);return identity;
}
inline uint64_t steam_id_of(const SteamIdentity& identity){
    uint64_t value=0;
    if(identity.type==steam_identity_type_steam_id&&identity.size==8)std::memcpy(&value,identity.data,8);
    return value;
}
// The fields of SteamNetworkingMessage_t this link reads: payload pointer and size, and the sender identity.
struct SteamMessageView {
    const uint8_t* data=nullptr;
    int32_t size=0;
    uint64_t sender=0;
};
inline constexpr size_t steam_message_size_offset=8,steam_message_identity_offset=16;
inline SteamMessageView read_steam_message(const void* message){
    SteamMessageView view;const auto* bytes=static_cast<const uint8_t*>(message);
    const uint8_t* data=nullptr;
    std::memcpy(&data,bytes,sizeof(data));view.data=data;
    std::memcpy(&view.size,bytes+steam_message_size_offset,4);
    SteamIdentity identity;std::memcpy(&identity,bytes+steam_message_identity_offset,sizeof(identity));
    view.sender=steam_id_of(identity);
    return view;
}

struct SteamMessagesApi {
    void* self=nullptr;
    int (*send)(void* self,const SteamIdentity& remote,const void* data,uint32_t size,int flags,int channel)=nullptr;
    int (*receive)(void* self,int channel,void** messages,int capacity)=nullptr;
    bool (*accept)(void* self,const SteamIdentity& remote)=nullptr;
    bool (*close_session)(void* self,const SteamIdentity& remote)=nullptr;
    void (*release)(void* message)=nullptr;
    bool complete()const{return self&&send&&receive&&accept&&close_session&&release;}
};

class SteamLink final : public Link {
public:
    static constexpr uint32_t max_datagram_bytes=70000;
    // `physical[slot]` is the Steam account of each slot (0 = empty); `own` is the local slot.
    SteamLink(SteamMessagesApi api,const std::array<uint64_t,max_slot+1>& physical,uint8_t own):api_(api),physical_(physical),own_(own){}
    const char* name()const override{return "steam";}
    uint32_t max_datagram()const override{return max_datagram_bytes;}

    // Called from the Steam callback; any thread. A remote account that is a member of the binding is
    // accepted at the next receive(); any other account is ignored and counted.
    void session_requested(uint64_t remote){
        std::lock_guard lock(mutex_);
        if(requests_.size()<64)requests_.push_back(remote);else ++dropped_events_;
    }
    // Called from the Steam callback; any thread. `reason` is the end reason code of the connection.
    void session_failed(uint64_t remote,int reason){
        std::lock_guard lock(mutex_);
        if(failures_.size()<64)failures_.emplace_back(remote,reason);else ++dropped_events_;
    }

    bool send(uint8_t slot,const uint8_t* data,uint32_t size,std::string& error)override{
        if(slot<1||slot>max_slot||slot==own_||!physical_[slot]||!data||!size||size>max_datagram_bytes){error="steam link send slot/size invalid";return false;}
        const auto remote=steam_identity(physical_[slot]);
        const int result=api_.send(api_.self,remote,data,size,steam_send_reliable_no_nagle,steam_session_channel);
        if(result!=steam_result_ok){error="steam link send to slot="+std::to_string(slot)+" rejected EResult="+std::to_string(result);return false;}
        error.clear();return true;
    }
    bool receive(Datagram& out)override{
        service_requests();
        if(ready_.empty()){
            void* messages[steam_receive_batch]{};
            const int count=api_.receive(api_.self,steam_session_channel,messages,int(steam_receive_batch));
            for(int index=0;index<count;++index){
                const auto view=read_steam_message(messages[index]);
                Datagram datagram;datagram.slot=slot_of(view.sender);datagram.size=view.size>0?uint32_t(view.size):0;
                if(view.data&&view.size>0)datagram.bytes.assign(view.data,view.data+std::min<uint32_t>(datagram.size,max_datagram_bytes));
                api_.release(messages[index]);
                ready_.push_back(std::move(datagram));
            }
        }
        if(ready_.empty())return false;
        out=std::move(ready_.front());ready_.erase(ready_.begin());return true;
    }
    bool fault(Fault& out)override{
        std::lock_guard lock(mutex_);
        while(!failures_.empty()){
            const auto failure=failures_.front();failures_.erase(failures_.begin());
            const auto slot=slot_of(failure.first);
            if(!slot){++foreign_failures_;continue;}
            out.slot=slot;out.cause="steam session failed end_reason="+std::to_string(failure.second);return true;
        }
        return false;
    }
    void close(uint8_t slot)override{
        if(slot<1||slot>max_slot||slot==own_||!physical_[slot])return;
        if(!api_.close_session(api_.self,steam_identity(physical_[slot])))failed_closes_++;
    }
    uint64_t accepted_sessions()const{return accepted_;}
    uint64_t ignored_requests()const{return ignored_;}
    uint64_t failed_accepts()const{return failed_accepts_;}
    uint64_t failed_closes()const{return failed_closes_;}
    uint64_t foreign_failures()const{return foreign_failures_;}
    uint64_t dropped_events()const{return dropped_events_;}
private:
    uint8_t slot_of(uint64_t steam_id)const{
        if(!steam_id)return 0;
        for(uint8_t slot=1;slot<=max_slot;++slot)if(slot!=own_&&physical_[slot]==steam_id)return slot;
        return 0;
    }
    void service_requests(){
        std::vector<uint64_t> requests;
        {std::lock_guard lock(mutex_);requests.swap(requests_);}
        for(const auto remote:requests){
            if(!slot_of(remote)){++ignored_;continue;}
            if(api_.accept(api_.self,steam_identity(remote)))++accepted_;else ++failed_accepts_;
        }
    }
    SteamMessagesApi api_;
    std::array<uint64_t,max_slot+1> physical_;
    uint8_t own_;
    std::mutex mutex_;
    std::vector<uint64_t> requests_;
    std::vector<std::pair<uint64_t,int>> failures_;
    std::vector<Datagram> ready_;
    uint64_t accepted_=0,ignored_=0,failed_accepts_=0,failed_closes_=0,foreign_failures_=0,dropped_events_=0;
};
}
