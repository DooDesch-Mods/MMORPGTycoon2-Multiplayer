#pragma once
// Native readers the plugin shares with the Framework: adapters/mt2/sdk of the pinned Framework checkout holds
// the only implementation, so both produce identical Region, pose and Subscriber rows. The aliases keep the
// plugin's mt2mp::game names.
#include "subscriber_passive_motion.h"

namespace mt2mp::game {
namespace region_saved_identity=mt2fw::game::region_saved_identity;
namespace subscriber_motion=mt2fw::game::subscriber_motion;
namespace subscriber_needs=mt2fw::game::subscriber_needs;
namespace subscriber_passive=mt2fw::game::subscriber_passive;
namespace dungeon_shard=mt2fw::game::dungeon_shard;
}
