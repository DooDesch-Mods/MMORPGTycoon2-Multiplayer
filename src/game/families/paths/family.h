#pragma once
#include "../family.h"

// Region paths, world walls, passes, bridges and travel routes, path removal, and the Undo/Redo of path records. Each edit runs through
// the game's private path cursor; the path graph retires with the action.
namespace mt2mp::game::families::paths {
inline bool history(const Request& r) { return history_key(r, "path:"); }
inline bool evidence(const Request& r) {
    return (action_session::world_path_action(r.action) && r.action != Action::RemoveWorldPath) || history(r);
}
inline constexpr ActionRow actions[]{{Action::PlacePath}, {Action::RemovePath}, {Action::PlaceWall}, {Action::PlacePass}, {Action::RemoveWorldPath},
    {Action::PlaceBridge}, {Action::PlaceRoute}};
inline constexpr std::string_view hooks[]{"Path actions", "Wall/Pass path capture", "Travel route capture: flight route between two buildings",
    "Travel route capture: teleporter route between two buildings", "Travel route capture: vehicle route between two buildings"};
inline constexpr Family family{
    .name = "paths",
    .actions = actions,
    .history = history,
    .hooks = hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Random | Region,
    .identity = "path:<action uuid>; segments bind by their native endpoints",
    .evidence = evidence,
};
}
