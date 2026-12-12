#pragma once
#include "../family.h"

// Terrain brush strokes and height edits, and the Undo/Redo of terrain records. The stroke runs through the game's
// private brush tool; Buildings and Scenery the stroke clears retire with it and come back on Undo.
namespace mt2mp::game::families::terrain {
inline bool history(const Request& r) { return history_key(r, "terrain:"); }
inline bool evidence(const Request& r) { return r.action == Action::TerrainStroke || history(r); }
inline constexpr ActionRow actions[]{{Action::TerrainStroke}};
inline constexpr std::string_view hooks[]{"Terrain paint", "Terrain height", "Terrain settlement Map publication"};
inline constexpr Family family{
    .name = "terrain",
    .actions = actions,
    .history = history,
    .hooks = hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Random | Region,
    .identity = "terrain:<action uuid>; cleared world rows keep their own keys",
    .evidence = evidence,
};
}
