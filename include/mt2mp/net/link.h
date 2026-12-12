#pragma once
#include <cstdint>
#include <string>
#include <vector>

// One transport between the local process and the other members of a session. The Steam link, the relay
// link and the in-memory test link implement it; the framing, the ordered stream and the session state
// machine above it do not know which one they run on.
namespace mt2mp::net::link {
inline constexpr uint8_t max_slot=4;

// One datagram as the transport delivered it. `slot` is the lobby slot (1..4) of the authenticated sender
// and 0 when the sender is not a member of the current binding. `size` is the length the transport reports;
// `bytes` holds at most the transport's read buffer, so a truncated datagram has bytes.size()<size.
struct Datagram {
    uint8_t slot=0;
    uint32_t size=0;
    std::vector<uint8_t> bytes;
};

// A transport failure the link observed: one member's connection (slot 1..4) or the whole transport (slot 0).
struct Fault {
    uint8_t slot=0;
    std::string cause;
};

// Contract: send() either queues the datagram for the slot or returns false with the cause. A datagram that
// was queued is delivered, or the link reports a Fault for that slot. The link does not promise to keep
// datagrams in order or to deliver each once; ordering is the stream layer's job.
// Every method is called from one thread at a time (the session's owner).
class Link {
public:
    virtual ~Link()=default;
    virtual const char* name()const=0;
    // Largest datagram send() accepts.
    virtual uint32_t max_datagram()const=0;
    virtual bool send(uint8_t slot,const uint8_t* data,uint32_t size,std::string& error)=0;
    // Pops the oldest received datagram; false when none is waiting.
    virtual bool receive(Datagram& out)=0;
    // Pops the oldest unreported fault; false when none is waiting.
    virtual bool fault(Fault& out)=0;
    // Closes the connection to one member. The link may report a Fault for it afterwards.
    virtual void close(uint8_t slot)=0;
};
}
