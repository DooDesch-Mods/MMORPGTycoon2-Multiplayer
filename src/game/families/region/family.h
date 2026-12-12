#pragma once
#include "../family.h"
#include "../../region_history_key.h"

// Region preset, styles and properties, and the Undo/Redo of region records. Each edit calls the original region
// setter directly; the Scenery the setter replaces retires with the action.
namespace mt2mp::game::families::region {
inline constexpr std::string_view no_executor = "no deterministic ordered executor yet; the Controller refuses it before ordering";
inline bool history(const Request& r) {
    return (r.action == Action::UndoBuilding || r.action == Action::RedoBuilding) && region_history_key::parse(r.canonical_record_key).has_value();
}
inline constexpr ActionRow actions[]{{Action::SetRegionPreset, no_executor}, {Action::SetRegionStyles}, {Action::EditRegionProperty}};
inline constexpr std::string_view hooks[]{"Region SetPreset", "Region properties", "Region level", "Region Styles"};
inline constexpr Family family{
    .name = "region",
    .actions = actions,
    .history = history,
    .history_unshared = "its Undo/Redo has no deterministic ordered executor yet",
    .hooks = hooks,
    .executor = Executor::DirectNativeCommit,
    .effects = Cash | Random | Region,
    .identity = "region:<region id>, one record per region",
};
}
