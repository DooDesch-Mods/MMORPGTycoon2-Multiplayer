#pragma once
#include <functional>
#include "building_scene_identity.h"
#include "scenery_scene_key.h"
#include "scenery_scene_snapshot_alias.h"
namespace mt2mp::game::world_targets::scene_scenery {
using Row=scene_buildings::Row;
// Classification only. Callers still use the existing fresh LocalTarget and
// native readback before an original operation.
bool registered(const std::string& snapshot,const std::string& key,uint64_t uid);
bool owner(uintptr_t object,uint64_t uid,Row&,dungeon_scene_identity_runtime::World&,std::string&);
// Runs `read` with one shared Scene Scenery pool read for every owner() lookup
// inside it, and fails when the pools changed by its end.
bool with_shared_owner_reads(const std::function<bool(std::string&)>& read,std::string& error);
bool resolve(const dungeon_scene_identity_runtime::World&,uintptr_t object,uint64_t uid,std::string& key,std::string&);
bool prepare_saved(const dungeon_scene_identity_runtime::Census&,const scenery_scene_snapshot_alias::Manifest&,std::string&,bool publish=true);
bool capture_saved(const dungeon_scene_identity_runtime::Census&,scenery_scene_snapshot_alias::Manifest&,std::string&);
bool saved_admission_pending();
bool append_saved(nlohmann::json&,std::string&);
}
