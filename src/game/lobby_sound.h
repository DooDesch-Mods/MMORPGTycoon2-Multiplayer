#pragma once
#include "lobby_cue.h"
#include <cstdint>
#include <string>

namespace mt2mp::game::lobby_sound {

// Plays the game's own UI sound for a lobby moment through its sound manager, so the volume settings
// apply. image is the base of the supported MT2.exe. Call it on the game thread only.
bool play(uintptr_t image, lobby_ui::Cue cue, std::string& error);

}
