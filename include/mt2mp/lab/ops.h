#pragma once
#include "mt2mp/lab/api.h"

namespace mt2mp::lab::api {
// The registry of the running plugin: gated by mt2mp::lab::unlocked(), logging to the plugin log, with every
// declared operation bound to its game-thread handler. Handlers read game memory, so callers use it on the
// game thread only.
Registry& game_registry();
}
