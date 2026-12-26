#pragma once
#include <cstdint>
#include <string>
#include <vendor/nlohmann/json.hpp>

// The game lets the graphics card draw its ground heights, reads them back and places trees, characters and
// path maps on them. Two graphics cards return slightly different heights for the same world, so a shared world
// uses the Host's: the Host rounds and sends every published height image, and a Client waits for it before
// the game reads its own.
namespace mt2mp::game::terrain_heights {
inline constexpr uint8_t channel=16;
void claim();
// Before the native load request of a shared world. Repeating it for the same world changes nothing.
void begin(uint64_t session,const std::string& snapshot_uuid,bool host);
void end();
// Entry of the game's height publication, after it selected the new images and before anything reads them.
void published(uintptr_t image,uintptr_t map);
// Held world before the first shared step. `ready` once this player uses exactly the Host's current heights.
bool agree(bool& ready,std::string& error);
// Sends what the send rate allows.
void tick();
nlohmann::json status();
}
// Runs the original placement of every region's objects on the current heights.
namespace mt2mp::game::terrain_settlement {
// Installs the publication hook at the title, before the shared world loads.
bool prepare(std::string& error);
bool place_on_current_heights(uintptr_t map,std::string& error);
}
