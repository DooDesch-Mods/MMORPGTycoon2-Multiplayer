#pragma once
#include "mt2mp/net/link.h"
#include <deque>
#include <mutex>

// The relay transport of the local two-client test: datagrams travel as relay frames on the one session
// channel, and the relay authenticates the sender slot. The link talks to the relay through RelayPort, so
// it runs in unit tests without a socket; SidecarRelayPort adapts the real SidecarClient.
namespace mt2mp::net::link {
class RelayPort {
public:
    virtual ~RelayPort()=default;
    virtual bool ready()const=0;
    virtual bool connected()const=0;
    virtual std::string failure()const=0;
    virtual bool send(const uint8_t* data,uint32_t size,uint8_t slot)=0;
};

class RelayLink final : public Link {
public:
    static constexpr uint32_t max_datagram_bytes=70000;
    static constexpr size_t max_inbox=4096;
    explicit RelayLink(RelayPort& port):port_(port){}
    const char* name()const override{return "relay";}
    uint32_t max_datagram()const override{return max_datagram_bytes;}
    // True once the relay accepted the local identity; the session starts its handshake then.
    bool ready()const{return port_.ready();}

    // Called on the relay worker thread for every datagram addressed to this process.
    void deliver(uint64_t sender,const uint8_t* data,uint32_t size){
        std::lock_guard lock(mutex_);
        if(inbox_.size()>=max_inbox){++dropped_;return;}
        Datagram datagram;datagram.slot=sender>=1&&sender<=max_slot?uint8_t(sender):uint8_t(0);datagram.size=size;
        if(data&&size)datagram.bytes.assign(data,data+size);
        inbox_.push_back(std::move(datagram));
    }
    bool send(uint8_t slot,const uint8_t* data,uint32_t size,std::string& error)override{
        if(slot<1||slot>max_slot||!data||!size||size>max_datagram_bytes){error="relay link send slot/size invalid";return false;}
        if(!port_.ready()){error="relay not ready";return false;}
        if(!port_.send(data,size,slot)){error="relay queue rejected the datagram: "+port_.failure();return false;}
        error.clear();return true;
    }
    bool receive(Datagram& out)override{
        std::lock_guard lock(mutex_);
        if(inbox_.empty())return false;
        out=std::move(inbox_.front());inbox_.pop_front();return true;
    }
    bool fault(Fault& out)override{
        std::lock_guard lock(mutex_);
        if(reported_)return false;
        if(dropped_){reported_=true;out.slot=0;out.cause="relay inbox overflow dropped="+std::to_string(dropped_);return true;}
        if(!port_.connected()){reported_=true;out.slot=0;out.cause="relay connection lost: "+port_.failure();return true;}
        return false;
    }
    // The relay owns the connections; there is nothing to close per member.
    void close(uint8_t)override{}
    uint64_t dropped()const{std::lock_guard lock(mutex_);return dropped_;}
private:
    RelayPort& port_;
    mutable std::mutex mutex_;
    std::deque<Datagram> inbox_;
    uint64_t dropped_=0;
    bool reported_=false;
};
}
