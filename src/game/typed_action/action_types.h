#pragma once
// Data of a shared action: intents, native evidence and the message around them.
#include "region_action.h"
#include "region_property_action.h"
#include "../families/prices/action.h"
#include "../families/management/action.h"
#include "network_remove_action.h"
#include "network_history_action.h"
#include "logo_action.h"
#include "general_project_action.h"
#include "tutorial_action.h"
#include "release_edit_action.h"
#include "release_cycle_action.h"
#include "gm_policy_action.h"
#include "game_rules_action.h"
#include "intervention_action.h"
#include "terrain_action.h"
#include "path_action.h"
#include "network_action.h"
#include "network_pipe_action.h"
#include "npc_action.h"
#include "npc_property_action.h"
#include "prop_text_action.h"
#include "district_action.h"
#include "district_stroke_action.h"
#include "zone_edit_action.h"
#include "../district_property.h"
#include "group_action.h"
#include "duplicate_action.h"
#include "scenery_stroke_action.h"
#include "modular_action.h"
#include "group_object_action.h"
#include "boss_placement_action.h"
#include "world_path_action.h"
#include "boss_phase_action.h"
#include "service_membership_action.h"
#include "zone_action.h"
#include "monster_action.h"
#include "monster_history.h"
#include "npc_history.h"
#include "monster_quest_retirement.h"
#include "npc_quest_removal.h"
#include "npc_quest_action.h"
#include "npc_quest_list_action.h"
#include "character_rename_action.h"
#include "character_membership_action.h"
#include "ability_edit_action.h"
#include "ability_membership_action.h"
#include "costume_edit_action.h"
#include "dungeon_config_action.h"
#include "dungeon_sound_action.h"
#include "dungeon_palette_action.h"
#include "dungeon_input_action.h"
#include "dungeon_building_action.h"
#include "dungeon_gizmo_action.h"
#include "dungeon_light_action.h"
#include "building_status_action.h"
#include "bug_fix_action.h"
#include "../tutorial_replication/startingpoint.h"
#include "../tutorial_replication/research.h"
#include "../developer_staff/shared_state.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mt2mp::action_session {
constexpr uint8_t channel=9;
constexpr size_t max_payload=60000, max_transport_payload=65536, history_limit=64;
enum class Role:uint8_t { Host,Client };
enum class Action:uint8_t { RemoveSnapshotBuilding=1,PlaceBuilding,MoveBuilding,SetRegionPreset,TerrainStroke,SetRegionStyles=6,PlacePath=7,PlaceNetworkNode=8,PlaceNetworkPipe=9,UndoBuilding=10,RedoBuilding=11,EditRegionProperty=12,RemovePath=13,SetPrices=14,PlaceNPC=15,RemoveNPC=16,MoveNPC=17,CommitStartingpoint=18,StartStartingpoint=19,SetStartingpointWorkers=20,HireDeveloper=21,FireDeveloper=22,PlaceMonsterZone=23,SetBugFix=24,StartResearch=25,SetResearchWorkers=26,CommitResearch=27,PlaceMonster=28,MoveMonster=29,RemoveMonster=30,SetNpcQuestDestination=31,EditNpcProperty=40,EditPropText=41,ReorderBossPhase=42,EditServiceMembership=43,MoveSelection=44,EditDistrictText=45,MoveDistrictTitle=46,EditGroup=47,DuplicateSelection=48,SceneryBrushStroke=49,SceneryEraseStroke=50,MoveGroup=51,RemoveGroup=52,PlaceBoss=53,PlaceWall=54,PlacePass=55,RemoveWorldPath=56,PlaceBridge=61,PlaceRoute=62,DungeonInput=66,EditDistrict=57,EditZone=58,DistrictStroke=60,EditModularBuilding=59,ManagementCommand=128,RemoveNetworkObject=129,SetLogo=130,GeneralProject=133,TutorialAcknowledge=139,ReleaseEdit=134,ReleaseCycle=135,GmPolicy=136,GameRules=137,Intervention=138,SetNpcQuestList=32,EditNpcQuest=33,RenameCharacter=80,SetCharacterHealth=81,SetCharacterMana=82,SetCharacterRage=83,SetCharacterSpeed=84,EditCharacterAbility=85,EditCharacterCostume=86,EditCharacterMembership=87,EditAbilityMembership=88,SetBuildingStatus=100,ConfigureDungeonInstances=101,SetDungeonAtmosphere=103,SetDungeonPalette=104,EditDungeonGizmo=105,SetDungeonLighting=102 };
inline constexpr Action world_path_action_for(WorldPathKind kind){
    switch(kind){
    case WorldPathKind::Wall:return Action::PlaceWall;
    case WorldPathKind::Pass:return Action::PlacePass;
    case WorldPathKind::Remove:return Action::RemoveWorldPath;
    case WorldPathKind::Bridge:return Action::PlaceBridge;
    case WorldPathKind::Route:return Action::PlaceRoute;
    }
    return Action::PlaceWall;
}
inline constexpr bool world_path_action(Action action){
    return action==Action::PlaceWall||action==Action::PlacePass||action==Action::RemoveWorldPath||
        action==Action::PlaceBridge||action==Action::PlaceRoute;
}
// Envelope kinds of the strict action codec. Ordered commands travel on the tick wire; this codec
// only fixes the canonical evidence digest (HostResult) and the receipt size budgets (ApplyAck,
// Completion) that admission checks before a native effect.
enum class Kind:uint8_t { Request=1,HostResult,ApplyAck,Completion };
enum class Outcome:uint8_t { Pending,Confirmed,RejectedNoEffect,Unknown };
struct BuildingState {
    std::string type,variant;
    float x=0,y=0,z=0;
    std::array<float,4> rotation{0,0,0,1};
    std::array<float,3> scale{1,1,1};
    bool alive=false;
    bool operator==(const BuildingState&) const = default;
};
#include "selection_move_action.inc"
struct PropTextState {
    BuildingState object;
    bool scenery=false;
    std::string name,description;
    bool dungeon=false;
    std::string dungeon_name,dungeon_region_name;
    std::optional<DungeonGizmoState> gizmos;
    bool operator==(const PropTextState&)const=default;
};
struct Request {
    Action action=Action::RemoveSnapshotBuilding;
    uint64_t peer=0,sequence=0,host_revision=0;
    std::string action_uuid,snapshot_uuid,canonical_record_key,target_action_uuid;
    BuildingState building;
    bool dungeon_building=false;std::string dungeon_scene;
    RegionIntent region;
    RegionPropertyIntent region_property;
    PriceIntent price;
    ManagementIntent management;
    NetworkRemoveIntent network_remove;
    LogoIntent logo;
    GeneralProjectIntent general_project;
    TutorialIntent tutorial;
    ReleaseEditIntent release_edit;
    ReleaseCycleIntent release_cycle;
    GmPolicyIntent gm_policy;
    GameRulesIntent game_rules;
    InterventionIntent intervention;
    TerrainIntent terrain;
    PathIntent path;
    PathDeleteIntent path_delete;
    NetworkIntent network;
    NetworkPipeIntent network_pipe;
    NpcIntent npc;
    NpcPropertyIntent npc_property;
    PropTextIntent prop_text;
    BossPhaseIntent boss_phase;
    ServiceMembershipIntent service_membership;
    SelectionMoveIntent selection_move;
    DistrictTextIntent district_text;
    DistrictStrokeIntent district_stroke;
    ZoneEditIntent zone_edit;
    game::district_property::Value district_property;
    DistrictTitleIntent district_title;
    GroupIntent group;
    DuplicateIntent duplicate;
    SceneryStrokeIntent scenery_stroke;
    ModularIntent modular;
    GroupObjectIntent group_object;
    BossPlacementIntent boss_placement;
    WorldPathIntent world_path;
    ZoneIntent zone;
    MonsterIntent monster;
    MonsterMoveIntent monster_move;
    MonsterRemoveIntent monster_remove;
    NpcQuestIntent npc_quest;
    NpcQuestListIntent npc_quest_list;
    CharacterRenameIntent character_rename;
    CharacterMembershipIntent character_membership;
    DungeonLightIntent dungeon_light;
    DungeonGizmoIntent dungeon_gizmo;
    DungeonPaletteIntent dungeon_palette;
    DungeonInputIntent dungeon_input;
    DungeonSoundIntent dungeon_sound;
    DungeonConfigIntent dungeon_config;
    CostumeEditIntent costume_edit;
    AbilityEditIntent ability_edit;
    AbilityMembershipIntent ability_membership;
    BuildingStatusIntent building_status;
    BugFixIntent bug_fix;
    int32_t desired_workers=0;
    bool operator==(const Request&) const = default;
};
inline bool npc_history(const Request& request){return (request.action==Action::UndoBuilding||request.action==Action::RedoBuilding)&&request.canonical_record_key=="npc-history:"+request.target_action_uuid;}
inline bool monster_history(const Request& request){return (request.action==Action::UndoBuilding||request.action==Action::RedoBuilding)&&game::monster_target_key::uuid(request.target_action_uuid)&&request.canonical_record_key=="monster-history:"+request.target_action_uuid;}
struct Ledger {
    int32_t cash=0,flat_day=0,record_present=0,record_day=0;
    int32_t record_cash=0,record_income=0,record_expense=0;
    std::array<int32_t,20> line_counts{},line_income{};
    bool operator==(const Ledger&) const = default;
};
struct Evidence {
    Ledger before,after;
    std::optional<DungeonBuildingEffect> dungeon_building_effect;
    std::optional<SceneryStrokeEffect> building_clearance;
    std::optional<ManagementState> management_before,management_after;
    std::optional<NetworkRemoval> network_removal_before,network_removal_after;
    std::optional<NetworkHistoryProof> network_history;
    std::optional<LogoState> logo_before,logo_after;
    std::optional<GeneralProjectProof> general_project_before,general_project_after;
    std::optional<TutorialProof> tutorial_before,tutorial_after;
    std::optional<ReleaseEditProof> release_edit_before,release_edit_after;
    std::optional<ReleaseCycleProof> release_cycle_before,release_cycle_after;
    std::optional<GmPolicyProof> gm_policy_before,gm_policy_after;
    std::optional<GameRulesProof> game_rules_before,game_rules_after;
    std::optional<InterventionProof> intervention_before,intervention_after;
    std::optional<game::release_cycle::Publication> release_cycle_value;
    bool target_retired=false,undo_confirmed=false,selection_confirmed=false;
    bool retirement_confirmed=false;
    BuildingState object_before,object_after;
    RegionState region_before,region_after;
    RegionPropertyState property_before,property_after;
    PriceState price_before,price_after;
    TerrainState terrain_before,terrain_after;
    PathState path_before,path_after;
    NetworkState network_before,network_after;
    NpcState npc_before,npc_after;
    std::optional<NpcQuestRemovalProof> npc_quest_removal;
    std::optional<NpcPropertyState> npc_property_before,npc_property_after;
    std::optional<PropTextState> prop_text_before,prop_text_after;
    std::optional<BossPhaseState> boss_phase_before,boss_phase_after;
    std::optional<ServiceMembershipState> service_membership_before,service_membership_after;
    std::optional<SelectionMoveState> selection_move_before,selection_move_after;
    std::vector<SelectionMoveSettlement> selection_move_settlement;
    std::optional<DistrictState> district_before,district_after;
    uint32_t district_continent_height=0;
    std::optional<DistrictStrokeEffect> district_stroke;
    std::optional<ZoneEditEffect> zone_edit;
    std::optional<GroupState> group_before,group_after;
    std::optional<DuplicateState> duplicate_before,duplicate_after;
    std::vector<DuplicateCash> duplicate_cash;
    std::optional<SceneryStrokeState> scenery_stroke_before,scenery_stroke_after;
    std::optional<ModularState> modular_before,modular_after;
    std::optional<ModularEffect> modular_result;
    std::optional<SceneryStrokeEffect> scenery_stroke_result;
    std::optional<GroupObjectState> group_object_before,group_object_after;
    std::optional<BossPlacementState> boss_placement_before,boss_placement_after;
    std::optional<WorldPathState> world_path_before,world_path_after;
    ZoneState zone_before,zone_after;
    MonsterState monster_before,monster_after;
    std::optional<MonsterHistoryProof> monster_history_proof;
    std::optional<NpcHistoryProof> npc_history_proof;
    MonsterQuestRetirement monster_quests;
    NpcQuestState quest_before,quest_after;
    NpcQuestListState quest_list_before,quest_list_after;
    CharacterRenameState character_rename_before,character_rename_after;
    CharacterMembershipState character_membership_before,character_membership_after;
    DungeonLightState dungeon_light_before,dungeon_light_after;
    DungeonGizmoState dungeon_gizmo_before,dungeon_gizmo_after;
    DungeonPaletteState dungeon_palette_before,dungeon_palette_after;
    DungeonInputState dungeon_input_before,dungeon_input_after;
    std::optional<DungeonInputIntent> dungeon_input_origin;
    DungeonSoundState dungeon_sound_before,dungeon_sound_after;
    DungeonConfigState dungeon_config_before,dungeon_config_after;
    CostumeEditState costume_edit_before,costume_edit_after;
    AbilityEditState ability_edit_before,ability_edit_after;
    AbilityMembershipState ability_membership_before,ability_membership_after;
    BuildingStatusState building_status_before,building_status_after;
    std::optional<game::tutorial_replication::startingpoint::Row> startingpoint_before,startingpoint_after;
    std::optional<game::tutorial_replication::research::Row> research_before,research_after;
    std::optional<game::developer_staff::PoolState> developers_before,developers_after;
    std::optional<game::bug_authority::Row> bug_before,bug_after;
    std::string region_retired_sha256;
    bool operator==(const Evidence&) const = default;
};
struct Message {
    Kind kind=Kind::Request;
    uint64_t session=0,revision=0,ack_peer=0,required_mask=0;
    Request request;
    Outcome outcome=Outcome::Pending;
    Evidence evidence;
    std::string cause;
    bool operator==(const Message&) const = default;
};
struct Binding {
    uint64_t native_epoch=0,native_generation=0;
    bool operator==(const Binding&) const = default;
};
struct Context {
    uint64_t session=0,local_peer=0,host_peer=1;
    uint8_t peer_mask=0;
    Role role=Role::Client;
    std::string snapshot_uuid;
    // The member list can shrink while a session runs, so it is no part of the session's identity.
    bool operator==(const Context& other) const {
        return session==other.session&&local_peer==other.local_peer&&host_peer==other.host_peer&&role==other.role&&
            snapshot_uuid==other.snapshot_uuid;
    }
};
// The same session with the same members, for the owners that count confirmations.
inline bool same_members(const Context& a,const Context& b){return a==b&&a.peer_mask==b.peer_mask;}
}
