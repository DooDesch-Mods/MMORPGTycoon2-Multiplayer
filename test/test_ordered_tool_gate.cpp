#include "ordered_tool_gate.h"
#include <array>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
using namespace mt2mp::game::ordered_tool_gate;
using mt2mp::action_session::tick_commands::ordered_unshared_action;
unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}

// Every mmoCursorBehaviour subclass that game build 26719430 registers with vsRTTIFactory,
// as its type_info name. A game update that adds a tool changes this list; the tool then
// classifies as unknown until it has a row, and unknown tools are refused at runtime.
constexpr std::array<std::string_view,42> game_tools{
    "21mmoCursorBehaviourNPC","22mmoCursorBehaviourBoss","22mmoCursorBehaviourMove","22mmoCursorBehaviourPass",
    "22mmoCursorBehaviourPath","22mmoCursorBehaviourTown","22mmoCursorBehaviourWall","22mmoCursorBehaviourZone",
    "23mmoCursorBehaviourBuild","23mmoCursorBehaviourGizmo","24mmoCursorBehaviourBridge","25mmoCursorBehaviourCommand",
    "25mmoCursorBehaviourDefault","25mmoCursorBehaviourDestroy","25mmoCursorBehaviourMonster","25mmoCursorBehaviourScenery",
    "25mmoCursorBehaviourVehicle","26mmoCursorBehaviourDistrict","26mmoCursorBehaviourPathfind","27mmoCursorBehaviourBuyRegion",
    "28mmoCursorBehaviourDungeonKey","28mmoCursorBehaviourEditSelect","28mmoCursorBehaviourFlightPath","28mmoCursorBehaviourLiftRegion",
    "28mmoCursorBehaviourTeleporter","29mmoCursorBehaviourCheatDetect","29mmoCursorBehaviourDungeonDoor","29mmoCursorBehaviourDungeonTile",
    "29mmoCursorBehaviourNetworkNode","29mmoCursorBehaviourNetworkPipe","30mmoCursorBehaviourDungeonPaint","30mmoCursorBehaviourSetRegionSky",
    "30mmoCursorBehaviourTerrainBrush","31mmoCursorBehaviourSceneryEraser","31mmoCursorBehaviourSetRegionTint","31mmoCursorBehaviourTerrainHeight",
    "32mmoCursorBehaviourDungeonMonster","32mmoCursorBehaviourSetRegionLevel","33mmoCursorBehaviourModularBuilding",
    "34mmoCursorBehaviourQuestDestination","35mmoCursorBehaviourDistrictTitleMove","39mmoCursorBehaviourCharacterRegistryTest"};

Verdict of(std::string_view mangled){return classify(class_name(mangled));}

int main()try{
    // Completeness: every tool the game exposes is either available (shared or local) or gated.
    std::set<std::string_view> exposed;
    for(const auto mangled:game_tools){
        const auto name=class_name(mangled);
        require(!name.empty(),"game tool type name does not parse: "+std::string(mangled));
        require(exposed.insert(name).second,"game tool listed twice: "+std::string(name));
        require(classify(name)!=Verdict::Unknown,"game tool is neither shared nor gated: "+std::string(name));
    }
    // The table holds exactly the exposed tools, so no row outlives a tool the game dropped.
    std::set<std::string_view> rows;
    for(const auto& tool:tools){
        require(rows.insert(tool.type).second,"tool row duplicated: "+std::string(tool.type));
        require(exposed.contains(tool.type),"tool row has no game tool: "+std::string(tool.type));
        require(tool.kind==Kind::Edit||tool.actions[0]==none,"local tool lists actions: "+std::string(tool.type));
    }
    require(rows.size()==exposed.size(),"tool table and game tool list differ in size");

    // The gate follows the shared-action registry and nothing else.
    for(const auto& tool:tools){
        if(tool.kind==Kind::Local){require(classify(tool.type)==Verdict::Local,"local tool not local: "+std::string(tool.type));continue;}
        bool shared=false;
        for(const auto action:tool.actions)shared=shared||(action!=none&&!ordered_unshared_action(action));
        require(classify(tool.type)==(shared?Verdict::Shared:Verdict::Gated),"tool verdict is not derived from the registry: "+std::string(tool.type));
        require(allowed(classify(tool.type))==shared,"tool availability is not derived from the registry: "+std::string(tool.type));
    }

    // Current registry: tools whose actions the ordered executor does not admit are gated.
    for(const auto gated:{"33mmoCursorBehaviourModularBuilding","26mmoCursorBehaviourDistrict","22mmoCursorBehaviourBoss",
            "35mmoCursorBehaviourDistrictTitleMove","30mmoCursorBehaviourDungeonPaint","29mmoCursorBehaviourDungeonTile",
            "24mmoCursorBehaviourBridge","25mmoCursorBehaviourVehicle"})
        require(of(gated)==Verdict::Gated&&!allowed(of(gated)),"tool without a shared action is available: "+std::string(gated));
    for(const auto shared:{"23mmoCursorBehaviourBuild","22mmoCursorBehaviourZone","25mmoCursorBehaviourDestroy","22mmoCursorBehaviourMove",
            "25mmoCursorBehaviourScenery","29mmoCursorBehaviourNetworkNode","27mmoCursorBehaviourBuyRegion","25mmoCursorBehaviourCommand"})
        require(of(shared)==Verdict::Shared&&allowed(of(shared)),"shared tool is gated: "+std::string(shared));
    require(of("25mmoCursorBehaviourDefault")==Verdict::Local&&allowed(Verdict::Local),"default cursor is not local");

    // A tool the table does not know is refused, and malformed type names never match.
    require(of("27mmoCursorBehaviourTeleport2")==Verdict::Unknown&&!allowed(Verdict::Unknown),"unknown tool is available");
    for(const auto bad:{"","mmoCursorBehaviourBuild","023mmoCursorBehaviourBuild","24mmoCursorBehaviourBuild","22mmoCursorBehaviourBuild",
            "99999mmoCursorBehaviourBuild","N3foo3BarE"})
        require(class_name(bad).empty(),"malformed type name parsed: "+std::string(bad));
    require(class_name("23mmoCursorBehaviourBuild")=="mmoCursorBehaviourBuild","plain type name did not parse");
    require(std::string(name(Verdict::Gated))=="gated"&&std::string(name(Verdict::Unknown))=="unknown","verdict names differ");
    require(notice=="Not available in co-op yet","notice text differs");

    std::cout<<"ordered tool gate checks passed: "<<checks<<"\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"ordered tool gate check failed: "<<error.what()<<"\n";return 1;}
