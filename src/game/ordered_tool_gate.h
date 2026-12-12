#pragma once
#include "typed_action/ordered_building_family.h"
#include <array>
#include <cstddef>
#include <string_view>

namespace mt2mp::game::ordered_tool_gate {
using action_session::Action;

// Every edit tool of the game is one mmoCursorBehaviour subclass, made active through
// Cursor::SetBehaviour. Each row names the class and the actions a click with that tool
// can submit, taken from the capture paths that read the tool. A tool is available in an
// ordered session when the executor admits at least one of its actions; it is gated when
// it admits none. The gate is derived from tick_commands::ordered_unshared_action alone:
// once an action leaves that list, every tool that submits it becomes available with no
// edit here. Default changes no world state and is never gated.
enum class Kind:uint8_t{Edit,Local};
struct Tool{std::string_view type;Kind kind;std::array<Action,6> actions{};};
inline constexpr Action none{};
inline constexpr std::array<Tool,42> tools{{
    {"mmoCursorBehaviourDefault",Kind::Local,{}},
    {"mmoCursorBehaviourBuild",Kind::Edit,{Action::PlaceBuilding}},
    {"mmoCursorBehaviourMove",Kind::Edit,{Action::MoveBuilding,Action::MoveNPC,Action::MoveMonster,Action::MoveSelection,Action::MoveGroup}},
    // Removal through Destroy (buildings, scenery, NPCs, monsters, network, paths, groups) is captured at DestroyProps.
    {"mmoCursorBehaviourDestroy",Kind::Edit,{Action::RemoveSnapshotBuilding,Action::RemoveNPC,Action::RemoveMonster,
        Action::RemoveNetworkObject,Action::RemovePath,Action::RemoveGroup}},
    // Command carries targeted items such as DestroyNetwork and character abilities.
    {"mmoCursorBehaviourCommand",Kind::Edit,{Action::RemoveNetworkObject,Action::Intervention}},
    {"mmoCursorBehaviourScenery",Kind::Edit,{Action::SceneryBrushStroke}},
    {"mmoCursorBehaviourSceneryEraser",Kind::Edit,{Action::SceneryEraseStroke}},
    {"mmoCursorBehaviourPath",Kind::Edit,{Action::PlacePath,Action::RemovePath}},
    {"mmoCursorBehaviourPass",Kind::Edit,{Action::PlacePass,Action::RemoveWorldPath}},
    {"mmoCursorBehaviourWall",Kind::Edit,{Action::PlaceWall,Action::RemoveWorldPath}},
    {"mmoCursorBehaviourBridge",Kind::Edit,{}},
    {"mmoCursorBehaviourTown",Kind::Edit,{}},
    {"mmoCursorBehaviourZone",Kind::Edit,{Action::PlaceMonsterZone,Action::EditZone}},
    {"mmoCursorBehaviourMonster",Kind::Edit,{Action::PlaceMonster,Action::MoveMonster,Action::RemoveMonster}},
    {"mmoCursorBehaviourBoss",Kind::Edit,{Action::PlaceBoss}},
    {"mmoCursorBehaviourNPC",Kind::Edit,{Action::PlaceNPC,Action::MoveNPC,Action::RemoveNPC}},
    {"mmoCursorBehaviourQuestDestination",Kind::Edit,{Action::SetNpcQuestDestination}},
    {"mmoCursorBehaviourDistrict",Kind::Edit,{Action::DistrictStroke,Action::EditDistrict}},
    {"mmoCursorBehaviourDistrictTitleMove",Kind::Edit,{Action::MoveDistrictTitle}},
    {"mmoCursorBehaviourModularBuilding",Kind::Edit,{Action::EditModularBuilding}},
    {"mmoCursorBehaviourGizmo",Kind::Edit,{Action::DungeonInput,Action::EditDungeonGizmo}},
    {"mmoCursorBehaviourDungeonKey",Kind::Edit,{Action::DungeonInput}},
    {"mmoCursorBehaviourDungeonDoor",Kind::Edit,{Action::DungeonInput}},
    {"mmoCursorBehaviourDungeonPaint",Kind::Edit,{Action::DungeonInput}},
    {"mmoCursorBehaviourDungeonMonster",Kind::Edit,{Action::DungeonInput}},
    {"mmoCursorBehaviourDungeonTile",Kind::Edit,{Action::SetDungeonPalette}},
    {"mmoCursorBehaviourNetworkNode",Kind::Edit,{Action::PlaceNetworkNode}},
    {"mmoCursorBehaviourNetworkPipe",Kind::Edit,{Action::PlaceNetworkPipe}},
    {"mmoCursorBehaviourBuyRegion",Kind::Edit,{Action::EditRegionProperty}},
    {"mmoCursorBehaviourLiftRegion",Kind::Edit,{Action::EditRegionProperty}},
    {"mmoCursorBehaviourSetRegionLevel",Kind::Edit,{Action::EditRegionProperty}},
    // Region sky and tint are captured from the region window, not from these cursor tools.
    {"mmoCursorBehaviourSetRegionSky",Kind::Edit,{}},
    {"mmoCursorBehaviourSetRegionTint",Kind::Edit,{}},
    {"mmoCursorBehaviourTerrainBrush",Kind::Edit,{Action::TerrainStroke}},
    {"mmoCursorBehaviourTerrainHeight",Kind::Edit,{Action::TerrainStroke}},
    {"mmoCursorBehaviourVehicle",Kind::Edit,{}},
    {"mmoCursorBehaviourFlightPath",Kind::Edit,{}},
    {"mmoCursorBehaviourTeleporter",Kind::Edit,{}},
    {"mmoCursorBehaviourPathfind",Kind::Edit,{}},
    {"mmoCursorBehaviourEditSelect",Kind::Edit,{}},
    {"mmoCursorBehaviourCheatDetect",Kind::Edit,{}},
    {"mmoCursorBehaviourCharacterRegistryTest",Kind::Edit,{}},
}};

enum class Verdict:uint8_t{Local,Shared,Gated,Unknown};
inline constexpr std::string_view notice="Not available in co-op yet";

inline const Tool* find(std::string_view type){
    for(const auto& tool:tools)if(tool.type==type)return &tool;
    return nullptr;
}
inline Verdict classify(std::string_view type){
    const auto* tool=find(type);
    if(!tool)return Verdict::Unknown;
    if(tool->kind==Kind::Local)return Verdict::Local;
    for(const auto action:tool->actions)
        if(action!=none&&!action_session::tick_commands::ordered_unshared_action(action))return Verdict::Shared;
    return Verdict::Gated;
}
inline bool allowed(Verdict verdict){return verdict==Verdict::Local||verdict==Verdict::Shared;}
inline const char* name(Verdict verdict){
    switch(verdict){case Verdict::Local:return "local";case Verdict::Shared:return "shared";case Verdict::Gated:return "gated";default:return "unknown";}
}
// An Itanium type_info name of a plain class is its length in decimal followed by the name
// ("33mmoCursorBehaviourModularBuilding"); anything else yields an empty view.
inline std::string_view class_name(std::string_view mangled){
    size_t digits=0,length=0;
    while(digits<mangled.size()&&digits<4&&mangled[digits]>='0'&&mangled[digits]<='9')length=length*10+size_t(mangled[digits++]-'0');
    if(!digits||mangled[0]=='0'||!length||mangled.size()-digits!=length)return {};
    return mangled.substr(digits);
}
}
