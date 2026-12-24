#pragma once
#include "typed_action/action_session.h"
#include <vector>
#include <map>
#include "ui_remove/ui_capture.h"
namespace mt2mp::game::ui_path_runtime {
bool enable(std::string&);
bool remove_local_binding(uintptr_t,uintptr_t,action_session::ui_capture::LocalBinding&,std::string&);
bool submit_remove(const action_session::ui_capture::Intent&,std::string&);
action_session::Outcome perform_history(const action_session::Binding&,const action_session::Request&,std::string&);
bool observe_history(const action_session::Binding&,const action_session::Request&,action_session::Evidence&,std::string&);
bool retire_history(const action_session::Binding&,const action_session::Request&,std::string&);
bool unresolved();
// Every peer names the World's paths and nodes before the first ordered action and after actions that place buildings.
bool seed_path_identity(const std::string& snapshot,std::string&);
bool adopt_path_identity(const std::string& action_uuid,std::string&);
// True when the price request came from a flight, teleporter or vehicle tool; the caller answers it with "no".
bool travel_building_purchase(uintptr_t caller,const void* type,const void* position);
bool world_path_pending();
void retire_world();
void tick();
nlohmann::json status();
action_session::Outcome perform(const action_session::Binding&,const action_session::Request&,std::string&);
bool observe(const action_session::Binding&,const action_session::Request&,action_session::Evidence&,std::string&);
bool retire(const action_session::Binding&,const action_session::Request&,std::string&);
bool query(int32_t,nlohmann::json&,std::string&);
bool region_members(int32_t,std::vector<uint64_t>&,std::vector<uint64_t>&,std::string&);
bool native_delete(const nlohmann::json&,nlohmann::json&,std::string&);
bool world_path_query(const nlohmann::json&,nlohmann::json&,std::string&);
bool current_root_path_keys(const std::string&,std::map<uintptr_t,std::string>&,std::string&);
bool native_world_path(const nlohmann::json&,nlohmann::json&,std::string&);
bool native_segment(const nlohmann::json&,nlohmann::json&,std::string&);
}
