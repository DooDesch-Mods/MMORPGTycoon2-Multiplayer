#pragma once
#include "mt2mp/net/sidecar_client.h"
#include "mt2mp/net/session_binding.h"
#include <array>
#include <string>

namespace mt2mp::net::session_wire {
bool prepare(std::string& error);
bool tick(std::string& error);
bool connected();
size_t peers();
uint8_t peer_mask();
uint64_t local_peer();
uint64_t session_id();
bool send(uint8_t channel,const uint8_t*,uint32_t,uint64_t target=0);
// Receives now and delivers the messages of one channel only; the others wait for the next tick in their
// order. For a caller that must finish inside a game step. False once the session is no longer connected.
bool pump_channel(uint8_t channel,std::string& error);
// What the world transfer may use of the current transport.
struct TransferPath {
    uint32_t window_bytes=0; // unconfirmed bytes the transport's buffers hold for one receiver
    int ping_ms=-1;          // the slowest receiver's ping; -1 while unknown
};
TransferPath transfer_path();
// Send rate of every Steam connection while a world is transferred; 0 returns to the normal rate. The relay
// of the local test has no rate.
void set_transfer_rate(uint32_t bytes_per_second);
void register_handler(uint8_t channel,SidecarHandler);
bool claim_handler(uint8_t channel,SidecarHandler,std::string& error);
std::string failure_reason();
struct ProcessCohort {
    std::array<uint64_t,5> physical_ids{},process_nonces{};
    uint64_t session=0,lobby=0,local=0;
    bool operator==(const ProcessCohort&)const=default;
};
// Observed process identity is independent of the committed world roster.
// Local physical IDs are authenticated relay slots; Steam IDs are accounts.
bool read_process_cohort(ProcessCohort&,std::string& error);
// Slot mapping is acknowledged owner metadata, not the application's claimed sender.
bool read_binding(std::array<uint64_t,5>& ids,uint64_t& lobby,uint64_t& local,std::string& error,bool retain_original=false);
}

namespace mt2mp::net::session_wire { void suspend_actions(); bool retire_lobby(std::string&); }

namespace mt2mp::net::session_wire {
bool membership_pending();
// Whether this session epoch can no longer carry a world that is about to start. Unlike membership_pending
// it ignores a further player in the lobby, who joins once the world runs.
bool start_blocked();
uint8_t membership_retirement_mask();
// A session that can go on without a departed player holds the departure back from every reader on the game
// thread until it took the smaller list (retain_members) or gave up (release_departure).
void hold_departures(bool enabled);
// The members that stay while a departure is held back; 0 when nobody left.
uint8_t held_departure();
void release_departure();
// Takes the other members out of this session epoch. undo_retain_members restores the list when a later owner
// refused the smaller one.
bool retain_members(uint8_t remaining,std::string&);
void undo_retain_members();
bool retire_world(std::string&);
bool refresh_membership(std::string&);
}

namespace mt2mp::net::session_wire {
// Build identity of this process. The Steam binding and every handshake message carry it,
// and a peer whose build differs is refused before any world is shared.
void set_local_build(const session_binding::Build&);
const session_binding::Build& local_build();
// Joins the heartbeat thread, closes every Steam P2P session and unregisters the P2P callbacks; used when the game quits.
void close_transport();
}
