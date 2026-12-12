#pragma once
#include "family.h"
#include "../region_history_key.h"
#include "../typed_action/ordered_building_family.h"

// Families whose runtime still lives in its old module. Their rows feed the derived lists in register.h; their
// native calls run on the old per-action chains in typed_action_runtime.cpp until each family moves into its folder.
namespace mt2mp::game::families::legacy {
inline constexpr std::string_view no_executor = "no deterministic ordered executor yet; the Controller refuses it before ordering";
inline constexpr std::string_view no_history = "its Undo/Redo has no deterministic ordered executor yet";
using action_session::monster_history;
using action_session::network_history;
using action_session::npc_history;
using action_session::tick_commands::ordered_dungeon_action;

#define MT2MP_FAMILY_HISTORY(fn, prefix) inline bool fn(const Request& r) { return history_key(r, prefix); }
MT2MP_FAMILY_HISTORY(terrain_history, "terrain:")
MT2MP_FAMILY_HISTORY(path_history, "path:")
MT2MP_FAMILY_HISTORY(selection_history, "selection:")
MT2MP_FAMILY_HISTORY(group_history, "groups:")
MT2MP_FAMILY_HISTORY(duplicate_history, "duplicate:")
MT2MP_FAMILY_HISTORY(scenery_history, "scenery-stroke:")
MT2MP_FAMILY_HISTORY(group_object_history, "group-object:")
MT2MP_FAMILY_HISTORY(district_edit_history, "district-edit:")
MT2MP_FAMILY_HISTORY(district_stroke_history, "district-stroke:")
MT2MP_FAMILY_HISTORY(zone_edit_history, "zone-edit:")
MT2MP_FAMILY_HISTORY(modular_history, "modular:")
MT2MP_FAMILY_HISTORY(quest_history, "quests:")
#undef MT2MP_FAMILY_HISTORY
inline bool dungeon_history(const Request& r) { return history_key(r, "dungeon-input:") || history_key(r, "dungeon-tiles:"); }
inline bool region_history(const Request& r) {
    return (r.action == Action::UndoBuilding || r.action == Action::RedoBuilding) && region_history_key::parse(r.canonical_record_key).has_value();
}
inline bool is(const Request& r, std::initializer_list<Action> actions) {
    for (const auto action : actions) if (r.action == action) return true;
    return false;
}

// Building place, move, remove and the Undo/Redo of building records; Dungeon exterior and portal requests.
// Ordered admission also needs the native source check of ordered_building_family in typed_action_runtime.cpp.
inline constexpr ActionRow buildings_actions[]{{Action::PlaceBuilding}, {Action::MoveBuilding}, {Action::RemoveSnapshotBuilding},
                                               {Action::UndoBuilding}, {Action::RedoBuilding}};
inline constexpr std::string_view buildings_hooks[]{"Building and Scenery capture", "Building history Undo/Redo", "Remove ownership observers",
    "Move Purchase capture", "Ordered clearance original MakeScenery observation", "Root building load identity", "Normal load registration",
    "Building array capture", "Native Free ownership"};
inline bool buildings_evidence(const Request& r) { return ordered_dungeon_action(r); }
inline constexpr Family buildings{.name = "buildings", .actions = buildings_actions, .hooks = buildings_hooks, .evidence = buildings_evidence};

inline constexpr ActionRow logo_actions[]{{Action::SetLogo}};
inline constexpr std::string_view logo_hooks[]{"Co-op source-first native Logo editor and owned adoption"};
inline constexpr Family logo{.name = "logo", .actions = logo_actions, .hooks = logo_hooks};

inline constexpr ActionRow region_actions[]{{Action::SetRegionPreset, no_executor}, {Action::SetRegionStyles}, {Action::EditRegionProperty}};
inline constexpr std::string_view region_hooks[]{"Region SetPreset", "Region properties", "Region level", "Region Styles"};
inline constexpr Family region{.name = "region", .actions = region_actions, .history = region_history, .history_unshared = no_history, .hooks = region_hooks};

inline constexpr ActionRow terrain_actions[]{{Action::TerrainStroke}};
inline constexpr std::string_view terrain_hooks[]{"Terrain paint", "Terrain height", "Terrain settlement Map publication"};
inline bool terrain_evidence(const Request& r) { return r.action == Action::TerrainStroke || terrain_history(r); }
inline constexpr Family terrain{.name = "terrain", .actions = terrain_actions, .history = terrain_history, .hooks = terrain_hooks, .evidence = terrain_evidence};

inline constexpr ActionRow paths_actions[]{{Action::PlacePath}, {Action::RemovePath}, {Action::PlaceWall}, {Action::PlacePass}, {Action::RemoveWorldPath}};
inline constexpr std::string_view paths_hooks[]{"Path actions", "Wall/Pass path capture"};
inline bool paths_evidence(const Request& r) { return is(r, {Action::PlaceWall, Action::PlacePass}) || path_history(r); }
inline constexpr Family paths{.name = "paths", .actions = paths_actions, .history = path_history, .hooks = paths_hooks, .evidence = paths_evidence};

inline constexpr ActionRow network_actions[]{{Action::PlaceNetworkNode}, {Action::PlaceNetworkPipe}};
inline constexpr std::string_view network_hooks[]{"Network node UI", "Network pipe UI", "Network leaf observer", "Network node capture"};
inline constexpr Family network{.name = "network", .actions = network_actions, .history = network_history, .hooks = network_hooks};

inline constexpr ActionRow network_remove_actions[]{{Action::RemoveNetworkObject}};
inline constexpr Family network_remove{.name = "network_remove", .actions = network_remove_actions};

inline constexpr ActionRow npc_actions[]{{Action::PlaceNPC}, {Action::RemoveNPC}, {Action::MoveNPC}, {Action::EditNpcProperty}};
inline constexpr std::string_view npc_hooks[]{"NPC Release capture", "Private NPC array saved identity observer", "NPC property save/load",
    "Co-op source-first NPC level command and Dungeon instance Accept"};
inline bool npc_evidence(const Request& r) { return r.action == Action::EditNpcProperty; }
inline constexpr Family npc{.name = "npc", .actions = npc_actions, .history = npc_history, .history_unshared = no_history, .hooks = npc_hooks, .evidence = npc_evidence};

inline constexpr std::string_view tutorial_authority_hooks[]{"Tutorial, Research, Staff, starting-point authority"};
inline constexpr ActionRow startingpoint_actions[]{{Action::CommitStartingpoint}, {Action::StartStartingpoint}, {Action::SetStartingpointWorkers}};
inline bool startingpoint_evidence(const Request& r) { return r.action == Action::CommitStartingpoint; }
inline constexpr Family startingpoint{.name = "startingpoint", .actions = startingpoint_actions, .hooks = tutorial_authority_hooks, .evidence = startingpoint_evidence};

inline constexpr ActionRow research_actions[]{{Action::StartResearch, no_executor}, {Action::SetResearchWorkers, no_executor}, {Action::CommitResearch, no_executor}};
inline constexpr Family research{.name = "research", .actions = research_actions, .hooks = tutorial_authority_hooks};

inline constexpr ActionRow developer_actions[]{{Action::HireDeveloper}, {Action::FireDeveloper}};
inline constexpr std::string_view developer_hooks[]{"Developer UICommand"};
inline bool developer_evidence(const Request& r) { return r.action == Action::FireDeveloper; }
inline constexpr Family developer{.name = "developer", .actions = developer_actions, .hooks = developer_hooks, .evidence = developer_evidence};

inline constexpr ActionRow monster_zone_actions[]{{Action::PlaceMonsterZone}};
inline constexpr std::string_view monster_zone_hooks[]{"Monster Zone action capture"};
inline constexpr Family monster_zone{.name = "monster_zone", .actions = monster_zone_actions, .hooks = monster_zone_hooks};

inline constexpr ActionRow bug_fix_actions[]{{Action::SetBugFix, no_executor}};
inline constexpr std::string_view bug_fix_hooks[]{"Bug manual UICommand", "Bug lifecycle and saved identity"};
inline constexpr Family bug_fix{.name = "bug_fix", .actions = bug_fix_actions, .hooks = bug_fix_hooks};

inline constexpr ActionRow monster_actions[]{{Action::PlaceMonster}, {Action::MoveMonster}, {Action::RemoveMonster}};
inline constexpr std::string_view monster_hooks[]{"Monster Release capture", "Monster property LoadStream snapshot observer"};
inline bool monster_evidence(const Request& r) { return is(r, {Action::PlaceMonster, Action::MoveMonster, Action::RemoveMonster}) || monster_history(r); }
inline constexpr Family monster{.name = "monster", .actions = monster_actions, .history = monster_history, .hooks = monster_hooks, .evidence = monster_evidence};

inline constexpr ActionRow quest_authoring_actions[]{{Action::SetNpcQuestDestination}};
inline constexpr std::string_view quest_authoring_hooks[]{"Quest display destination authoring"};
inline bool quest_destination(const Request& r) { return action_session::ordered_quest_destination(r.npc_quest); }
inline constexpr Family quest_authoring{.name = "quest_authoring", .actions = quest_authoring_actions, .hooks = quest_authoring_hooks,
                                        .ordered = quest_destination, .evidence = quest_destination};

inline constexpr ActionRow quest_list_actions[]{{Action::SetNpcQuestList}, {Action::EditNpcQuest}};
inline constexpr std::string_view quest_list_hooks[]{"NPC Quest list outer UI transaction", "Quest target property save/load"};
inline bool quest_list_ordered(const Request& r) { return is(r, {Action::SetNpcQuestList, Action::EditNpcQuest}) && action_session::ordered_quest_list(r.npc_quest_list); }
inline constexpr Family quest_list{.name = "quest_list", .actions = quest_list_actions, .history = quest_history, .history_unshared = no_history,
                                   .hooks = quest_list_hooks, .ordered = quest_list_ordered, .evidence = quest_list_ordered};

inline constexpr std::string_view building_text_hooks[]{"Co-op source-first building text, Boss phase order and statistic purchase"};
inline constexpr ActionRow prop_text_actions[]{{Action::EditPropText, no_executor}};
inline constexpr Family prop_text{.name = "prop_text", .actions = prop_text_actions, .hooks = building_text_hooks};

inline constexpr ActionRow boss_phase_actions[]{{Action::ReorderBossPhase, no_executor}};
inline constexpr std::string_view boss_phase_hooks[]{"Co-op source-first building text, Boss phase order and statistic purchase",
    "Co-op source-first original Boss phase creation", "Co-op source-first native Boss phase ability menu", "Co-op source-first Boss phase UICommand transaction"};
inline constexpr Family boss_phase{.name = "boss_phase", .actions = boss_phase_actions, .hooks = boss_phase_hooks};

inline constexpr ActionRow service_membership_actions[]{{Action::EditServiceMembership, no_executor}};
inline constexpr std::string_view service_membership_hooks[]{"Co-op source-first original Building Service membership"};
inline constexpr Family service_membership{.name = "service_membership", .actions = service_membership_actions, .hooks = service_membership_hooks};

inline constexpr ActionRow selection_move_actions[]{{Action::MoveSelection}};
inline bool selection_evidence(const Request& r) { return r.action == Action::MoveSelection || selection_history(r); }
inline constexpr Family selection_move{.name = "selection_move", .actions = selection_move_actions, .history = selection_history, .evidence = selection_evidence};

inline constexpr ActionRow district_text_actions[]{{Action::EditDistrictText, no_executor}};
inline constexpr std::string_view district_text_hooks[]{"Co-op source-first District name and description setters"};
inline constexpr Family district_text{.name = "district_text", .actions = district_text_actions, .hooks = district_text_hooks};

inline constexpr ActionRow district_title_actions[]{{Action::MoveDistrictTitle, no_executor}};
inline constexpr std::string_view district_title_hooks[]{"Co-op source-first original District title position setter"};
inline constexpr Family district_title{.name = "district_title", .actions = district_title_actions, .hooks = district_title_hooks};

inline constexpr ActionRow group_edit_actions[]{{Action::EditGroup}};
inline constexpr std::string_view group_edit_hooks[]{"Co-op source-first original selection Group/Ungroup commands"};
inline bool group_evidence(const Request& r) { return r.action == Action::EditGroup || group_history(r); }
inline constexpr Family group_edit{.name = "group_edit", .actions = group_edit_actions, .history = group_history, .hooks = group_edit_hooks, .evidence = group_evidence};

inline constexpr ActionRow duplicate_actions[]{{Action::DuplicateSelection}};
inline bool duplicate_evidence(const Request& r) { return r.action == Action::DuplicateSelection || duplicate_history(r); }
inline constexpr Family duplicate{.name = "duplicate", .actions = duplicate_actions, .history = duplicate_history, .evidence = duplicate_evidence};

inline constexpr ActionRow scenery_stroke_actions[]{{Action::SceneryBrushStroke}, {Action::SceneryEraseStroke}};
inline constexpr std::string_view scenery_stroke_hooks[]{"Co-op source-first original Scenery brush and eraser stroke"};
inline constexpr Family scenery_stroke{.name = "scenery_stroke", .actions = scenery_stroke_actions, .history = scenery_history, .hooks = scenery_stroke_hooks};

inline constexpr ActionRow group_object_actions[]{{Action::MoveGroup, no_executor}, {Action::RemoveGroup, no_executor}};
inline constexpr Family group_object{.name = "group_object", .actions = group_object_actions, .history = group_object_history, .history_unshared = no_history};

inline constexpr ActionRow boss_placement_actions[]{{Action::PlaceBoss, no_executor}};
inline constexpr std::string_view boss_placement_hooks[]{"Private authored Boss cursor release admission"};
inline constexpr Family boss_placement{.name = "boss_placement", .actions = boss_placement_actions, .hooks = boss_placement_hooks};

inline constexpr ActionRow dungeon_input_actions[]{{Action::DungeonInput, no_executor}};
inline constexpr std::string_view dungeon_input_hooks[]{"Dungeon original placement and paint input capture", "Co-op source-first original Dungeon Tile stroke"};
inline constexpr Family dungeon_input{.name = "dungeon_input", .actions = dungeon_input_actions, .history = dungeon_history, .history_unshared = no_history,
                                      .hooks = dungeon_input_hooks};

inline constexpr ActionRow district_edit_actions[]{{Action::EditDistrict, no_executor}};
inline constexpr std::string_view district_edit_hooks[]{"District property input capture", "District serialized identity snapshot observers"};
inline constexpr Family district_edit{.name = "district_edit", .actions = district_edit_actions, .history = district_edit_history, .history_unshared = no_history,
                                      .hooks = district_edit_hooks};

inline constexpr ActionRow zone_edit_actions[]{{Action::EditZone, no_executor}};
inline constexpr std::string_view zone_edit_hooks[]{"Zone original right-click erase capture", "Zone original window command capture"};
inline constexpr Family zone_edit{.name = "zone_edit", .actions = zone_edit_actions, .history = zone_edit_history, .history_unshared = no_history, .hooks = zone_edit_hooks};

inline constexpr ActionRow district_stroke_actions[]{{Action::DistrictStroke, no_executor}};
inline constexpr std::string_view district_stroke_hooks[]{"District paint, erase and finish capture"};
inline constexpr Family district_stroke{.name = "district_stroke", .actions = district_stroke_actions, .history = district_stroke_history, .history_unshared = no_history,
                                        .hooks = district_stroke_hooks};

inline constexpr ActionRow modular_actions[]{{Action::EditModularBuilding, no_executor}};
inline constexpr std::string_view modular_hooks[]{"Modular building input capture"};
inline constexpr Family modular{.name = "modular", .actions = modular_actions, .history = modular_history, .history_unshared = no_history, .hooks = modular_hooks};

inline constexpr ActionRow general_project_actions[]{{Action::GeneralProject}};
inline bool always(const Request&) { return true; }
inline constexpr Family general_project{.name = "general_project", .actions = general_project_actions, .evidence = always};

inline constexpr ActionRow tutorial_actions[]{{Action::TutorialAcknowledge}};
inline constexpr std::string_view tutorial_hooks[]{"Intro scenario Update and Event startup routes", "Ordered tutorial message completion"};
inline constexpr Family tutorial{.name = "tutorial", .actions = tutorial_actions, .hooks = tutorial_hooks};

inline constexpr ActionRow release_actions[]{{Action::ReleaseEdit}, {Action::ReleaseCycle, no_executor}};
inline constexpr std::string_view release_hooks[]{"Co-op source-first Management release window capture", "Private Host-authoritative Client Release Frame adoption"};
inline bool release_ordered(const Request& r) { return r.action == Action::ReleaseEdit && game::release_edit::ordered_type(r.release_edit); }
inline constexpr Family release{.name = "release", .actions = release_actions, .hooks = release_hooks, .ordered = release_ordered, .evidence = release_ordered};

inline constexpr ActionRow character_rename_actions[]{{Action::RenameCharacter}, {Action::SetCharacterHealth, no_executor}, {Action::SetCharacterMana, no_executor},
                                                      {Action::SetCharacterRage, no_executor}, {Action::SetCharacterSpeed, no_executor}};
inline constexpr std::string_view character_rename_hooks[]{"Co-op source-first service pricing and character Rename UI"};
inline bool rename_evidence(const Request& r) { return r.action == Action::RenameCharacter; }
inline constexpr Family character_rename{.name = "character_rename", .actions = character_rename_actions, .hooks = character_rename_hooks, .evidence = rename_evidence};

inline constexpr ActionRow ability_edit_actions[]{{Action::EditCharacterAbility}};
inline constexpr std::string_view ability_edit_hooks[]{"Co-op source-first Character-owned Ability Apply UI transaction"};
inline bool ability_ordered(const Request& r) { return action_session::ordered_ability_edit(r.ability_edit); }
inline constexpr Family ability_edit{.name = "ability_edit", .actions = ability_edit_actions, .hooks = ability_edit_hooks, .ordered = ability_ordered, .evidence = ability_ordered};

inline constexpr ActionRow costume_edit_actions[]{{Action::EditCharacterCostume}};
inline constexpr std::string_view costume_edit_hooks[]{"Co-op source-first Character-owned Costume Apply UI transaction"};
inline bool costume_ordered(const Request& r) { return action_session::ordered_costume_edit(r.costume_edit); }
inline constexpr Family costume_edit{.name = "costume_edit", .actions = costume_edit_actions, .hooks = costume_edit_hooks, .ordered = costume_ordered, .evidence = costume_ordered};

inline constexpr ActionRow character_membership_actions[]{{Action::EditCharacterMembership, no_executor}};
inline constexpr std::string_view character_membership_hooks[]{"Private Character membership confirmation admission", "Original Character image import boundary"};
inline constexpr Family character_membership{.name = "character_membership", .actions = character_membership_actions, .hooks = character_membership_hooks};

inline constexpr ActionRow ability_membership_actions[]{{Action::EditAbilityMembership, no_executor}};
inline constexpr std::string_view ability_membership_hooks[]{"Private Character Ability membership admission"};
inline constexpr Family ability_membership{.name = "ability_membership", .actions = ability_membership_actions, .hooks = ability_membership_hooks};

inline constexpr ActionRow building_status_actions[]{{Action::SetBuildingStatus, no_executor}};
inline constexpr std::string_view building_status_hooks[]{"Co-op source-first native Building UserSetState"};
inline constexpr Family building_status{.name = "building_status", .actions = building_status_actions, .hooks = building_status_hooks};

inline constexpr ActionRow dungeon_config_actions[]{{Action::ConfigureDungeonInstances}};
inline constexpr std::string_view dungeon_config_hooks[]{"Private original Dungeon Instance lifecycle admission"};
inline constexpr Family dungeon_config{.name = "dungeon_config", .actions = dungeon_config_actions, .hooks = dungeon_config_hooks, .evidence = always};

inline constexpr ActionRow dungeon_sound_actions[]{{Action::SetDungeonAtmosphere, no_executor}};
inline constexpr std::string_view dungeon_sound_hooks[]{"Co-op source-first native Dungeon sound SetAtmos UI"};
inline constexpr Family dungeon_sound{.name = "dungeon_sound", .actions = dungeon_sound_actions, .hooks = dungeon_sound_hooks};

inline constexpr ActionRow dungeon_palette_actions[]{{Action::SetDungeonPalette, no_executor}};
inline constexpr std::string_view dungeon_palette_hooks[]{"Co-op source-first Dungeon palette command capture"};
inline constexpr Family dungeon_palette{.name = "dungeon_palette", .actions = dungeon_palette_actions, .hooks = dungeon_palette_hooks};

inline constexpr ActionRow dungeon_gizmo_actions[]{{Action::EditDungeonGizmo, no_executor}};
inline constexpr std::string_view dungeon_gizmo_hooks[]{"Private Dungeon Gizmo history admission", "Co-op source-first original Dungeon Gizmo UI command capture"};
inline constexpr Family dungeon_gizmo{.name = "dungeon_gizmo", .actions = dungeon_gizmo_actions, .hooks = dungeon_gizmo_hooks};

inline constexpr ActionRow dungeon_light_actions[]{{Action::SetDungeonLighting, no_executor}};
inline constexpr std::string_view dungeon_light_hooks[]{"Co-op source-first original Dungeon light configuration"};
inline constexpr Family dungeon_light{.name = "dungeon_light", .actions = dungeon_light_actions, .hooks = dungeon_light_hooks};

// Authority families own no player action. Their hooks keep the simulation identical on every peer.
inline constexpr std::string_view economy_hooks[]{"Economic authority fence", "BusinessNextDayFinances", "SoftwareCalculateRating", "SoftwareCalculateFun",
    "SoftwareTick", "SoftwareTickerTick", "Campaign expiry IsActive observer", "Building uptime authority"};
inline constexpr Family economy{.name = "economy", .hooks = economy_hooks, .executor = Executor::Authority};

inline constexpr std::string_view subscribers_hooks[]{"SubscriberNewDay", "Subscriber retirement", "SubscriberUpdateNeeds", "SubscriberBrainTick",
    "NeedSetSet", "NeedSetIncrement", "NeedSetAddAssign", "NeedSetSubtractAssign"};
inline constexpr Family subscribers{.name = "subscribers", .hooks = subscribers_hooks, .executor = Executor::Authority};

inline constexpr std::string_view time_hooks[]{"Time Activate/Update", "ClockUpdate", "ModeUpdate"};
inline constexpr Family time{.name = "time", .hooks = time_hooks, .executor = Executor::Authority};

inline constexpr std::string_view actors_hooks[]{"Private original Character lifecycle admission", "Private actual base Character death admission",
    "Character AdjustAttribute authority", "Ordered Toon camera-independent attribute cadence", "Ordered Toon camera-independent travel rotation",
    "Monster EntityUpdate authority", "Ordered NPC camera-independent scheduling", "Toon time normalization", "Ordered Toon camera scheduling gate",
    "Thought D1 lifetime and Zone ownership cleanup", "Private NPC and Boss actor admission", "Private caller-scoped Control input admission",
    "Quest rating completion authority", "Private Party snapshot observer admission", "Private interventions and Boss stream admission"};
inline constexpr Family actors{.name = "actors", .hooks = actors_hooks, .executor = Executor::Authority};

inline constexpr std::string_view scenario_hooks[]{"VIP alert lifecycle cleanup", "VIP original update"};
inline constexpr Family scenario{.name = "scenario", .hooks = scenario_hooks, .executor = Executor::Authority};

// Every new world object takes its ID from the native constructor. The preview-ID redirect keeps allocations outside
// the ordered tick in a local range, so the shared counter moves only inside ticks.
inline constexpr std::string_view object_ids_hooks[]{"Preview ID redirect: mmoObject constructor takes a local ID outside ordered ticks"};
inline constexpr Family object_ids{.name = "object_ids", .hooks = object_ids_hooks, .executor = Executor::Authority};
}
