#pragma once
#include <array>
#include <cstdint>
#include <string>
#include "native_memory/process_memory.h"
namespace placement_tool {
using native_memory::Memory;
enum class Family { Building,Scenery,Terrain,Path,NetworkNode,NetworkPipe,TerrainHeight,RegionLevel,NPC,MonsterZone,SceneryErase,Wall,Pass };
struct Request { std::string token,type="SmallInn",variant; std::array<float,3> position{}; Family family{Family::Building}; std::int32_t category{-1},variant_hash{},terrain_style{-1}; };
struct Context { std::uintptr_t image{},world{}; std::uint64_t epoch{},generation{}; std::uint32_t thread{}; bool operator==(const Context&) const=default; };
struct Binding { Context context; std::uintptr_t player{},inventory{},inventory_item{},type{},behaviour{},cursor{},bar{},content{},slot{},button{},item{},item_proxy{},type_proxy{}; Family family{Family::Building}; std::int32_t category{-1},variant_hash{},terrain_style{-1}; bool operator==(const Binding&) const=default; };
struct NativePose {std::array<float,3> position{};std::array<float,4> rotation{};std::array<float,3> scale{};bool operator==(const NativePose&)const=default;};
// This reader follows the actual player inventory and actionbar registry, not supplied handles.
bool read_existing_tool(Memory&,const Context&,const Request&,Binding&,std::string&);
bool read_scenery_mode_window(Memory&,const Binding&,std::uintptr_t&,std::string&);
bool read_scenery_mode_button(Memory&,const Binding&,std::uintptr_t window,std::uintptr_t button,std::string&,const char* mode="single");
bool read_palette_index(Memory&,const Binding&,const Request&,std::int32_t&,std::uintptr_t& model_list,std::string&);
bool read_live_pose_and_pending(Memory&,const Binding&,const Request&,bool require_pending,std::string&);
bool read_scenery_release_pose(Memory&,const Binding&,const Request&,NativePose&,std::string&);
}
