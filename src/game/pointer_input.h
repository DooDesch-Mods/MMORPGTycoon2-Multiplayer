#pragma once
#include "vendor/nlohmann/json.hpp"
#include <string>

// Synthetic pointer and key input for the owned local test window (diagnostic builds).
// Events enter SDL through its own device ingress on the game thread, one event every
// few frames, so the game reads them like real device input. The OS cursor, the window
// focus and the physical mouse stay untouched.
namespace mt2mp::game::pointer_input {
// Queues one gesture (click, double_click, down, up, move, drag, wheel or key).
bool queue(const nlohmann::json& args,nlohmann::json& result,std::string& error);
// Reports the state of a queued gesture by its token.
bool receipt(const nlohmann::json& args,nlohmann::json& result,std::string& error);
// Sends the next due event; called once per GameUpdate on the game thread.
void tick();
}
