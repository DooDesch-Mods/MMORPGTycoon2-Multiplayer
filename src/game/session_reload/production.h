#pragma once
#include "vendor/nlohmann/json.hpp"
#include <string>
#include <functional>
#include "recovery_owner.h"
#include "native_steps_draft.h"
#include "mt2mp/net/snapshot_sync.h"
namespace mt2mp::game::session_reload {
bool initialize(std::string& error);
bool bind_recovery(recovery::Owner&,ordered_session::ProofOwner&,const MT2FW_MT2_StepRecoveryDraftV1&,const MT2FW_MT2_StepReceipt&,uint8_t,std::string&);
bool retire_recovery_owner(const recovery::Owner&,std::string&);
bool retain_recovery_capture(const std::string&,recovery::Owner::Capture,std::string&);
bool recovery_capture_pending(const std::string&);
bool recovery_capture_completed(const std::string&);
bool recovery_capture_consumed(const std::string&,std::string&);
bool recovery_active();
bool recovery_read(const std::string&,const std::function<bool(std::string&)>&,std::string&);
bool busy();
const std::string& failure_reason();
void admit_refreshed_ordered_client();
bool request_resync(std::string& error);
bool release_for_leave(std::string& error);
// The Host's resync capture hands over the Framework's bytes of the held tick; they become
// this world's snapshot file and are kept for the record sent to the Clients.
bool keep_resync_bytes(const MT2FW_MT2_ResyncRecord&,std::string&& save,std::string&& meta,std::string& error);
// Before the next bind: stages the Host's resync bytes for this session's world file and
// returns their record for the bind, or null when this session loads normally.
bool stage_resync(const MT2FW_MT2_StepServiceDraftV1&,const net::OrderedSnapshotIdentity&,
                  const MT2FW_MT2_ResyncRecord*& record,std::string& error);
// First tick of the session being started: the tick after the resync record's, else 1.
uint64_t first_tick();
// Whether the session being started may repair a divergence; refusal names the limit otherwise.
bool divergence_repairable(std::string& refusal);
// After activation of a resync load: frees the Framework's resync bytes.
void resync_activated(const MT2FW_MT2_StepServiceDraftV1&,uint64_t first_tick);
void tick();
nlohmann::json status();
}
