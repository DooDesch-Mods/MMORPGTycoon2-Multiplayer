#pragma once
#include "legacy.h"
#include "management/family.h"
#include "prices/family.h"
#include "region/family.h"
#include "terrain/family.h"
#include "paths/family.h"
#include "monster_zone/family.h"
#include "buildings/family.h"

// The register of every family. All lists that used to name actions one by one (rejection before ordering,
// ordered admission, evidence coverage) are derived here.
namespace mt2mp::game::families {
inline constexpr const Family* registry[]{
    &buildings::family, &legacy::logo, &region::family, &terrain::family, &paths::family, &legacy::network, &legacy::network_remove,
    &prices::family, &management::family, &legacy::npc, &legacy::startingpoint, &legacy::research, &legacy::developer,
    &monster_zone::family, &legacy::bug_fix, &legacy::monster, &legacy::quest_authoring, &legacy::quest_list, &legacy::prop_text,
    &legacy::boss_phase, &legacy::service_membership, &buildings::selection_family, &legacy::district_text, &legacy::district_title,
    &buildings::group_edit_family, &buildings::duplicate_family, &buildings::scenery_stroke_family, &buildings::group_object_family,
    &legacy::boss_placement, &legacy::dungeon_input, &legacy::district_edit, &legacy::zone_edit, &legacy::district_stroke,
    &buildings::modular_family,
    &legacy::general_project, &legacy::tutorial, &legacy::release, &legacy::character_rename, &legacy::ability_edit,
    &legacy::costume_edit, &legacy::character_membership, &legacy::ability_membership, &legacy::building_status,
    &legacy::dungeon_config, &legacy::dungeon_sound, &legacy::dungeon_palette, &legacy::dungeon_gizmo, &legacy::dungeon_light,
    &legacy::economy, &legacy::subscribers, &legacy::time, &legacy::actors, &legacy::scenario, &legacy::object_ids,
};

inline std::span<const Family* const> all() { return registry; }

// The row of an action and its owning family, or nullptr for a value that is no action.
inline const ActionRow* row(Action action, const Family** owner = nullptr) {
    for (const auto* family : all())
        for (const auto& entry : family->actions)
            if (entry.action == action) {
                if (owner) *owner = family;
                return &entry;
            }
    return nullptr;
}

// The family that owns a request: Dungeon building requests belong to buildings, Undo/Redo belong to the family
// whose record key they name (buildings when none does), everything else to the owner of its action.
inline const Family* find(const Request& r) {
    if (r.dungeon_building) return &buildings::family;
    if (r.action == Action::UndoBuilding || r.action == Action::RedoBuilding)
        for (const auto* family : all())
            if (family->history && family->history(r)) return family;
    const Family* owner = nullptr;
    return row(r.action, &owner) ? owner : nullptr;
}

inline bool owned_history(const Family& family, const Request& r) { return family.history && family.history(r); }

// Why the Controller refuses an action before ordering; empty for a shared action.
inline std::string_view unshared(Action action) {
    const auto* entry = row(action);
    return entry ? entry->unshared : std::string_view{"no family owns this action"};
}

// Whether the ordered tick admits the request. Buildings additionally need the native source check (Native::admit).
inline bool ordered(const Request& r) {
    const auto* family = find(r);
    if (!family) return false;
    if (owned_history(*family, r)) return family->history_unshared.empty();
    const auto* entry = row(r.action);
    return entry && entry->unshared.empty() && (!family->ordered || family->ordered(r));
}

inline bool requires_evidence(const Request& r) {
    const auto* family = find(r);
    return family && family->evidence && family->evidence(r);
}
}
