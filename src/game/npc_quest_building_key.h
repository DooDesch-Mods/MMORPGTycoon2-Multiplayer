#pragma once
#include "npc_quest_targets.h"
#include "world_targets.h"

namespace mt2mp::game::npc_quest_targets {
inline bool building_key(const World& world, uintptr_t pointer, std::string& key, std::string& error) {
    key.clear();
    world_targets::LocalTarget target;
    if (!world_targets::resolve_identity_destination(pointer, target, error, true)) return false;
    if (!valid_origin(world.origin) || target.object != pointer || target.manager != world.selection ||
        target.snapshot_id != world.origin.uuid || target.world_epoch != world.origin.world_epoch ||
        target.world_generation != world.origin.world_generation || target.record_key.empty())
        return fail(error, "quest Building existing binding is not in the current snapshot/world"
            " uid=" + std::to_string(target.uid) + " key=" + target.record_key +
            " type=" + target.type + " variant=" + target.variant +
            " normal_building=" + std::to_string(target.normal_building) +
            " normal_scenery=" + std::to_string(target.normal_scenery) + " classification=" + target.kind_cause +
            " valid_origin=" + std::to_string(valid_origin(world.origin)) +
            " object_matches=" + std::to_string(target.object == pointer) +
            " manager_matches=" + std::to_string(target.manager == world.selection) +
            " required_snapshot=" + world.origin.uuid + " actual_snapshot=" + target.snapshot_id +
            " required_epoch=" + std::to_string(world.origin.world_epoch) + " actual_epoch=" + std::to_string(target.world_epoch) +
            " required_generation=" + std::to_string(world.origin.world_generation) +
            " actual_generation=" + std::to_string(target.world_generation));
    if (!target.normal_building) {
        // Dungeon Buildings (exteriors and template members) keep the same exact scene proof
        // as Move and Remove of a Dungeon Building.
        std::string scene; bool dungeon = false;
        if (!world_targets::dungeon_building_scene(target, scene, dungeon, error)) return false;
        if (dungeon) { key = target.record_key; error.clear(); return true; }
        if (target.normal_scenery || target.type != "Scenery")
            return fail(error, "quest Building target is neither normal, a Dungeon Building nor a Building with a Scenery definition"
                " uid=" + std::to_string(target.uid) + " type=" + target.type + " variant=" + target.variant +
                " normal_scenery=" + std::to_string(target.normal_scenery) + " classification=" + target.kind_cause);
        // Original Building target pools also contain Building objects with a Scenery definition:
        // Modular Buildings (Scenery/base) and decor such as Scenery/festivetent1. Modular keeps its
        // full UID, native class, non-Art and owned Layout/Plan proof; for the other variants the
        // current snapshot/world record binding checked above is the identity proof.
        if (target.variant == "base" && !world_targets::is_modular_target(target, error)) return false;
    }
    key = target.record_key; error.clear(); return true;
}
}
