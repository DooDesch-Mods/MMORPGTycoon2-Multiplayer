#pragma once
#include "mt2mp/net/link.h"
#include "mt2mp/net/link_frame.h"
#include "mt2mp/net/peer_heartbeat.h"
#include "mt2mp/net/session_binding.h"
#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

// The session state machine over one Link: handshake with build identity, one ordered stream per peer,
// heartbeat and silence detection, departure of lost members, Leave. Both transports run the same code,
// so the failure texts, the timeouts and the membership rules are the same on Steam and on the relay.
//
//   Idle --start()--> Handshaking --all members acknowledged--> Connected
//   Handshaking: 20 s to hear every member. Then everyone goes on without the silent Clients, and a Client
//                that did not hear the Host ends (HandshakeTimeout). A Client that leaves is not waited for.
//   Connected:   a member silent for 20 s is lost. A lost Client departs from the Host's session; the lost
//                Host ends a Client's session (HostLost).
//   leave() ends the session from every state.
//
// service() may run on its own thread so heartbeats keep flowing while the game thread saves or loads;
// application messages are queued and drained on the game thread, which is also the only thread that
// calls boundary(). Membership changes the service thread sees reach game-thread readers at boundary().
namespace mt2mp::net::session {
using Clock=std::chrono::steady_clock;

enum class State : uint8_t {Idle,Handshaking,Connected,Ended};
enum class Cause : uint8_t {None,Left,HostLeft,HandshakeTimeout,BuildMismatch,HostLost,ProtocolError,TransportLost};
// The finished player text of a cause. BuildMismatch carries its own text in the failure detail.
std::string_view player_text(Cause cause);
const char* state_name(State state);

enum class LogLevel : uint8_t {Info,Warn,Error};
using LogSink=std::function<void(LogLevel,const std::string&)>;

inline constexpr auto handshake_timeout=std::chrono::seconds(20);
// A hello is repeated at this interval to every member that has not answered, so a peer that starts later
// still hears it.
inline constexpr auto hello_interval=std::chrono::seconds(1);
inline constexpr size_t max_inbox_messages=4096;
inline constexpr size_t max_inbox_bytes=32u*1024u*1024u;

struct Identity {
    uint64_t lobby=0,session=0;
    uint8_t own=0;       // slot 1..4; slot 1 is the Host
    uint8_t members=0;   // bit slot-1 for every member including the local one
    // Members that may be absent: the handshake does not wait for them, they join when they first send a
    // hello, and a lost one returns only as a restarted process. Steam fixes its members from the lobby and
    // leaves this 0; the relay admits whoever connects.
    uint8_t optional=0;
    // How long the handshake may stay open; the relay, whose Clients may start before the Host, allows more.
    std::chrono::seconds handshake_limit=handshake_timeout;
    uint64_t instance=0; // random per process; a peer that restarts shows a new one
    session_binding::Build build;
};

struct Failure {
    Cause cause=Cause::None;
    std::string detail; // the raw cause for the log; for BuildMismatch the player text
};

struct Delivery {
    uint8_t channel=0,slot=0;
    std::vector<uint8_t> payload;
};

class Session {
public:
    Session(link::Link& link,Identity identity,LogSink log);
    // Queues the hello to every member. Idle only.
    bool start(Clock::time_point now,std::string& error);
    // Receives, answers, beats and expires. Any thread, one at a time; returns the state afterwards.
    State service(Clock::time_point now);
    // Application channels 4..31 and the membership channel. target 0 is every member that has been heard
    // and has not departed; a named target must be one of them.
    bool send(uint8_t channel,const uint8_t* data,uint32_t size,uint8_t target,std::string& error);
    // Moves up to `limit` queued application messages out, oldest first. A message of a channel `wanted`
    // rejects stays queued, so a channel nobody claimed yet does not hold back the others.
    std::vector<Delivery> drain(size_t limit,const std::function<bool(uint8_t)>& wanted={});
    // Game-thread tick boundary: membership readers see the changes seen so far.
    void boundary();
    // Ends the session from every state; peers are told on a best effort basis.
    void leave(Clock::time_point now);

    State state()const;
    bool connected()const{return state()==State::Connected;}
    Failure failure()const;
    uint8_t members()const;    // the binding's members
    uint8_t departed()const;   // members lost or left, as the service thread sees them
    uint8_t live_members()const;
    // The local slot and every member that has been heard and has not departed.
    uint8_t present()const;
    // Membership as the last boundary() saw it.
    bool membership_pending()const;
    uint8_t retirement_mask()const;
    uint8_t restarted_mask()const; // members whose process instance changed
    uint64_t local_instance()const{return id_.instance;}
    uint64_t remote_instance(uint8_t slot)const;
    uint64_t discarded_unknown()const;
    uint64_t discarded_epoch()const;
private:
    bool emit(uint8_t slot,uint8_t channel,const uint8_t* data,uint32_t size,bool introduction,std::string& error);
    bool emit_control(uint8_t slot,const char* type,uint64_t for_instance,std::string& error);
    void broadcast_control(const char* type,uint64_t for_instance);
    void repeat_hello(Clock::time_point now);
    void handle_datagram(const link::Datagram& datagram,Clock::time_point now);
    void handle_control(uint8_t slot,uint64_t instance,const std::vector<uint8_t>& payload,bool introduction);
    void handle_fault(const link::Fault& fault);
    void lose(uint8_t slot,const std::string& cause);
    void end(Cause cause,const std::string& detail);
    void observe_instance(uint8_t slot,uint64_t instance);
    void check_connected();
    uint8_t watched()const;
    uint8_t heard()const;
    void write(LogLevel level,const std::string& text)const;

    mutable std::mutex mutex_;
    link::Link& link_;
    Identity id_;
    LogSink log_;
    State state_=State::Idle;
    Failure failure_;
    std::array<link::SendStream,link::max_slot+1> sending_{};
    std::array<link::ReceiveStream,link::max_slot+1> receiving_{};
    uint8_t departed_=0,acked_=0,restarted_=0,latched_departed_=0,latched_restarted_=0;
    // Other Clients this Client's handshake no longer waits for. Whether they departed is the Host's decision.
    uint8_t excused_=0;
    std::array<uint64_t,link::max_slot+1> remote_instance_{};
    std::deque<Delivery> inbox_;
    size_t inbox_bytes_=0;
    peer_heartbeat::Monitor monitor_;
    Clock::time_point handshake_started_{},hello_sent_{};
    uint64_t discarded_unknown_=0,discarded_unknown_logged_=0,discarded_epoch_=0;
};
}
