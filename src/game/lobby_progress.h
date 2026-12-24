#pragma once
#include "lobby_presentation.h"
namespace mt2mp::game::lobby_progress {
void tick(bool member,bool host,lobby_presentation::Phase phase);
lobby_presentation::Phase remote_phase();
// The own card status for every other member, and the last one a member sent. member is a Steam ID, or a
// relay slot in the local test. Without a lobby publishing does nothing.
void publish_status(bool member,const lobby_presentation::Status& status);
lobby_presentation::Status status(uint64_t member);
}
