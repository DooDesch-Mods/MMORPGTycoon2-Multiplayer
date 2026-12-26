#pragma once
#include "mt2mp/net/sidecar_client.h"
#include <string>
#include <array>
#include <cstddef>
#include <cstdint>
namespace mt2mp::net {
bool start_local_session();
// Dispatch engine packets and session UI only from the game thread.
void tick_local_session();
bool local_session_connected();
size_t local_session_peers();
uint8_t local_session_peer_mask();
std::string local_session_status();
// The retained notice is scoped to the current shared snapshot, not transport lifetime.
bool publish_local_host_leave(std::string& error);
bool local_host_left(const std::string& snapshot);
bool prepare_local_membership(std::string& error);
// Read the committed physical process roster without preparing or refreshing it.
bool read_local_session_binding(std::array<uint64_t,5>& members,uint64_t& transport_session,uint64_t& local,std::string& error,bool retain_original=false);
bool read_local_process_cohort(std::array<uint64_t,5>& observed,uint64_t& generation,uint64_t& transport_session,uint64_t& local,std::string& error);
uint64_t local_membership_generation();
bool local_membership_pending();
uint8_t local_membership_retirement_mask();
void hold_local_departures(bool enabled);
uint8_t held_local_departure();
void release_local_departure();
bool retain_local_members(uint8_t remaining,std::string& error);
void undo_retain_local_members();
void retire_local_membership();
bool refresh_local_membership(std::string& error);
bool join_local_lobby(std::string& error);
bool leave_local_lobby(std::string& error);

// Application channels 4..31 of the local session. Handlers run on the game thread inside tick_local_session.
bool send_local(uint8_t channel,const uint8_t* data,uint32_t size,uint64_t target);
// Delivers only the waiting messages of one channel, inside the current game step.
bool pump_local_channel(uint8_t channel,std::string& error);
void register_local_handler(uint8_t channel,SidecarHandler handler);
bool claim_local_handler(uint8_t channel,SidecarHandler handler,std::string& error);
// Drops the action handler and every queued action packet; refused while it runs or from another thread.
bool retire_local_action_handler(std::string& error);
}
