#pragma once
#include "../family.h"
#include "../../typed_action/ordered_building_family.h"

// Buildings and Scenery props: place, move, remove and the Undo/Redo of their records, Dungeon exterior and portal
// requests, and the edits whose receipts and construction Jobs share that state: selection move, duplicate, group
// edit, group move/remove, Scenery strokes and modular buildings. One engine (engine.cpp) holds the receipts of all
// of them; each edit keeps its own descriptor because it owns its own catalog features and ordering rules.
namespace mt2mp::game::families::buildings {
using action_session::tick_commands::ordered_dungeon_action;

#define MT2MP_FAMILY_HISTORY(fn, prefix) inline bool fn(const Request& r) { return history_key(r, prefix); }
MT2MP_FAMILY_HISTORY(selection_history, "selection:")
MT2MP_FAMILY_HISTORY(group_history, "groups:")
MT2MP_FAMILY_HISTORY(duplicate_history, "duplicate:")
MT2MP_FAMILY_HISTORY(scenery_history, "scenery-stroke:")
MT2MP_FAMILY_HISTORY(group_object_history, "group-object:")
MT2MP_FAMILY_HISTORY(modular_history, "modular:")
#undef MT2MP_FAMILY_HISTORY

// Owns every Undo/Redo record no other family claims. Ordered admission of its history also needs the exact
// retained source mutation (Engine::admit).
inline constexpr ActionRow actions[]{{Action::PlaceBuilding}, {Action::MoveBuilding}, {Action::RemoveSnapshotBuilding},
                                     {Action::UndoBuilding}, {Action::RedoBuilding}};
inline constexpr std::string_view hooks[]{"Building and Scenery capture", "Building history Undo/Redo", "Remove ownership observers",
    "Move Purchase capture", "Ordered clearance original MakeScenery observation", "Root building load identity", "Normal load registration",
    "Building array capture", "Native Free ownership"};
inline bool evidence(const Request& r) { return ordered_dungeon_action(r); }
inline constexpr Family family{
    .name = "buildings",
    .actions = actions,
    .hooks = hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Undo | IdCounters,
    .identity = "action:<action uuid> for placed objects; loaded objects keep their snapshot record key",
    .evidence = evidence,
};

inline constexpr ActionRow selection_actions[]{{Action::MoveSelection}};
inline bool selection_evidence(const Request& r) { return r.action == Action::MoveSelection || selection_history(r); }
inline constexpr Family selection_family{
    .name = "selection_move",
    .actions = selection_actions,
    .history = selection_history,
    .executor = Executor::PrivateTool,
    .effects = Undo,
    .identity = "selection:<action uuid>; moved rows keep their own keys",
    .evidence = selection_evidence,
};

inline constexpr ActionRow group_edit_actions[]{{Action::EditGroup}};
inline constexpr std::string_view group_edit_hooks[]{"Co-op source-first original selection Group/Ungroup commands"};
inline bool group_evidence(const Request& r) { return r.action == Action::EditGroup || group_history(r); }
inline constexpr Family group_edit_family{
    .name = "group_edit",
    .actions = group_edit_actions,
    .history = group_history,
    .hooks = group_edit_hooks,
    .executor = Executor::PrivateTool,
    .effects = Undo,
    .identity = "groups:<action uuid>",
    .evidence = group_evidence,
};

inline constexpr ActionRow duplicate_actions[]{{Action::DuplicateSelection}};
inline bool duplicate_evidence(const Request& r) { return r.action == Action::DuplicateSelection || duplicate_history(r); }
inline constexpr Family duplicate_family{
    .name = "duplicate",
    .actions = duplicate_actions,
    .history = duplicate_history,
    .executor = Executor::PrivateTool,
    .effects = Cash | Undo | IdCounters,
    .identity = "duplicate:<action uuid>; each copy carries its created key",
    .evidence = duplicate_evidence,
};

inline constexpr ActionRow scenery_stroke_actions[]{{Action::SceneryBrushStroke}, {Action::SceneryEraseStroke}};
inline constexpr std::string_view scenery_stroke_hooks[]{"Co-op source-first original Scenery brush and eraser stroke"};
inline constexpr Family scenery_stroke_family{
    .name = "scenery_stroke",
    .actions = scenery_stroke_actions,
    .history = scenery_history,
    .hooks = scenery_stroke_hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Undo | IdCounters,
    .identity = "scenery-stroke:<action uuid>; created props carry their own keys",
};

inline constexpr ActionRow group_object_actions[]{{Action::MoveGroup, no_executor}, {Action::RemoveGroup, no_executor}};
inline constexpr Family group_object_family{
    .name = "group_object",
    .actions = group_object_actions,
    .history = group_object_history,
    .history_unshared = no_history,
    .executor = Executor::PrivateTool,
    .effects = Cash | Undo,
    .identity = "group-object:<action uuid>; members keep their own keys",
};

inline constexpr ActionRow modular_actions[]{{Action::EditModularBuilding, no_executor}};
inline constexpr std::string_view modular_hooks[]{"Modular building input capture"};
inline constexpr Family modular_family{
    .name = "modular",
    .actions = modular_actions,
    .history = modular_history,
    .history_unshared = no_history,
    .hooks = modular_hooks,
    .executor = Executor::PrivateTool,
    .effects = Cash | Undo | IdCounters,
    .identity = "modular:<action uuid>; a Prefab is born as action:<action uuid>",
};
}
