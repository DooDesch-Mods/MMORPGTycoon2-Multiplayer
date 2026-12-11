#pragma once
#include "vendor/nlohmann/json.hpp"
#include <string>

// Mailbox entry points of the remove diagnostics; the world target logic lives in world_targets.
namespace mt2mp::game::remove_diagnostics {
nlohmann::json status();
bool bindings(nlohmann::json&,std::string&);
bool remove(const nlohmann::json&,nlohmann::json&,std::string&);
bool retire(const nlohmann::json&,nlohmann::json&,std::string&);
}
