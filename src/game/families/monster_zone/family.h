#pragma once
#include "../family.h"

// Monster zone placement. The zone is painted through the game's private zone brush; its native zone node is the
// record the action owns.
namespace mt2mp::game::families::monster_zone {
inline constexpr ActionRow actions[]{{Action::PlaceMonsterZone}};
inline constexpr std::string_view hooks[]{"Monster Zone action capture"};
inline constexpr Family family{
    .name = "monster_zone",
    .actions = actions,
    .hooks = hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Random | Region,
    .identity = "one zone node per action uuid",
};
}
