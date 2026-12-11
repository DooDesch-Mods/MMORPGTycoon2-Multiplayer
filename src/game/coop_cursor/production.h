#pragma once
#include <string>
#include <string_view>
#include "vendor/nlohmann/json.hpp"
struct MT2FW_Host;
namespace mt2mp::game::coop_cursor::production {
bool bind(const MT2FW_Host*,std::string& error);
void tick();
// Shows text for 3 s at the local cursor's world point; local only, never sent to peers.
void notice(std::string_view text);
bool retire(std::string& error);
nlohmann::json status();
}
