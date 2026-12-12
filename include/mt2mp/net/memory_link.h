#pragma once
#include "mt2mp/net/link.h"
#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <utility>

// In-process transport for unit tests: every member is one endpoint of a MemoryNetwork. Besides plain
// delivery it can hold, reorder, duplicate and truncate datagrams, inject raw datagrams, and fail a
// connection, so the framing and the session state machine run against every transport behaviour in CI.
namespace mt2mp::net::link {
class MemoryNetwork;

class MemoryLink final : public Link {
public:
    const char* name()const override{return "memory";}
    uint32_t max_datagram()const override{return max_datagram_;}
    bool send(uint8_t slot,const uint8_t* data,uint32_t size,std::string& error)override;
    bool receive(Datagram& out)override{
        if(inbox_.empty())return false;
        out=std::move(inbox_.front());inbox_.pop_front();return true;
    }
    bool fault(Fault& out)override{
        if(faults_.empty())return false;
        out=std::move(faults_.front());faults_.pop_front();return true;
    }
    void close(uint8_t slot)override;
    uint8_t own_slot()const{return own_;}
    size_t sent()const{return sent_;}
    size_t queued()const{return inbox_.size();}
private:
    friend class MemoryNetwork;
    MemoryLink(MemoryNetwork& network,uint8_t own):network_(network),own_(own){}
    MemoryNetwork& network_;
    uint8_t own_;
    uint32_t max_datagram_=70000;
    size_t sent_=0;
    std::deque<Datagram> inbox_;
    std::deque<Fault> faults_;
};

class MemoryNetwork {
public:
    // Creates the endpoint of a slot (1..4) or returns the existing one.
    MemoryLink& endpoint(uint8_t slot){
        auto& entry=links_.at(slot);
        if(!entry)entry.reset(new MemoryLink(*this,slot));
        return *entry;
    }
    // Datagrams from `from` to `to` wait until release(); release(reversed) delivers them last to first.
    void hold(uint8_t from,uint8_t to){hold_[from][to]=true;}
    void release(uint8_t from,uint8_t to,bool reversed=false){
        hold_[from][to]=false;
        auto& queue=held_[from][to];
        if(reversed)std::reverse(queue.begin(),queue.end());
        for(auto& datagram:queue)deliver(to,std::move(datagram));
        queue.clear();
    }
    // The next datagram from `from` to `to` arrives twice.
    void duplicate_next(uint8_t from,uint8_t to){duplicate_[from][to]=true;}
    // The next datagram from `from` to `to` arrives cut to `bytes` bytes while its reported size stays.
    void truncate_next(uint8_t from,uint8_t to,size_t bytes){truncate_[from][to]=bytes;}
    // Delivers a raw datagram to `to` as if `slot` (0 = unknown sender) had sent it.
    void inject(uint8_t to,uint8_t slot,std::vector<uint8_t> bytes){
        Datagram datagram;datagram.slot=slot;datagram.size=uint32_t(bytes.size());datagram.bytes=std::move(bytes);
        deliver(to,std::move(datagram));
    }
    // The connection between two members breaks: both sides see a fault for the other, nothing more arrives.
    void fail(uint8_t a,uint8_t b,const std::string& cause){
        broken_[a][b]=broken_[b][a]=true;
        if(links_[a])links_[a]->faults_.push_back(Fault{b,cause});
        if(links_[b])links_[b]->faults_.push_back(Fault{a,cause});
    }
    // The whole transport of one member fails.
    void fail_transport(uint8_t slot,const std::string& cause){
        for(uint8_t other=1;other<=max_slot;++other)if(other!=slot)broken_[slot][other]=broken_[other][slot]=true;
        if(links_[slot])links_[slot]->faults_.push_back(Fault{0,cause});
    }
    // A restarted process connects again: its connections work, and nothing from the old process is left.
    void reconnect(uint8_t slot){
        for(uint8_t other=1;other<=max_slot;++other){
            broken_[slot][other]=broken_[other][slot]=false;
            held_[slot][other].clear();held_[other][slot].clear();
            hold_[slot][other]=hold_[other][slot]=false;
        }
        if(links_[slot]){links_[slot]->inbox_.clear();links_[slot]->faults_.clear();}
    }
    bool broken(uint8_t from,uint8_t to)const{return broken_[from][to];}
private:
    friend class MemoryLink;
    void deliver(uint8_t to,Datagram datagram){
        if(auto& link=links_[to])link->inbox_.push_back(std::move(datagram));
    }
    void route(uint8_t from,uint8_t to,const uint8_t* data,uint32_t size){
        Datagram datagram;datagram.slot=from;datagram.size=size;datagram.bytes.assign(data,data+size);
        if(const auto cut=std::exchange(truncate_[from][to],size_t(0));cut&&cut<datagram.bytes.size())datagram.bytes.resize(cut);
        const bool twice=std::exchange(duplicate_[from][to],false);
        if(hold_[from][to]){
            if(twice)held_[from][to].push_back(datagram);
            held_[from][to].push_back(std::move(datagram));
            return;
        }
        if(twice)deliver(to,datagram);
        deliver(to,std::move(datagram));
    }
    std::array<std::unique_ptr<MemoryLink>,max_slot+1> links_{};
    bool hold_[max_slot+1][max_slot+1]{},duplicate_[max_slot+1][max_slot+1]{},broken_[max_slot+1][max_slot+1]{};
    size_t truncate_[max_slot+1][max_slot+1]{};
    std::deque<Datagram> held_[max_slot+1][max_slot+1];
};

inline bool MemoryLink::send(uint8_t slot,const uint8_t* data,uint32_t size,std::string& error){
    if(slot<1||slot>max_slot||slot==own_||!data||!size||size>max_datagram_){error="memory link send slot/size invalid";return false;}
    if(network_.broken(own_,slot)){error="memory link connection to slot="+std::to_string(slot)+" is broken";return false;}
    network_.route(own_,slot,data,size);++sent_;error.clear();return true;
}
inline void MemoryLink::close(uint8_t slot){
    if(slot<1||slot>max_slot||slot==own_)return;
    network_.broken_[own_][slot]=network_.broken_[slot][own_]=true;
}
}
