#pragma once
// Checks and wire limits of shared actions; no session, no native world.
#include "action_types.h"
#include "vendor/nlohmann/json.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mt2mp::action_session {
nlohmann::json region_property_observation(const RegionPropertyState&);
bool encode(const Message&,std::vector<uint8_t>&,std::string& cause);
bool dungeon_config_effect(const Request&,const Ledger&,const Ledger&,const DungeonConfigState&);
bool dungeon_light_wire_fits(const Request&,const DungeonLightState&,const Ledger&,std::string&);
bool dungeon_gizmo_wire_fits(const Request&,const DungeonGizmoState&,const Ledger&,std::string&);
bool dungeon_palette_wire_fits(const Request&,const DungeonPaletteState&,const Ledger&,std::string&);
bool dungeon_input_wire_fits(const Request&,const DungeonInputState&,const Ledger&,std::string&,const DungeonInputIntent* origin=nullptr,const DungeonInputBirth* restored=nullptr,const std::vector<std::string>* control_names=nullptr);
bool character_membership_wire_fits(const Request&,const CharacterMembershipState&,const Ledger&,std::string&);
bool ability_membership_wire_fits(const Request&,const AbilityMembershipState&,const Ledger&,std::string&);
bool dungeon_sound_wire_fits(const Request&,const DungeonSoundState&,const Ledger&,std::string&);
bool dungeon_config_wire_fits(const Request&,const DungeonConfigState&,const Ledger&,std::string&);
bool costume_edit_wire_fits(const Request&,const CostumeEditState&,const Ledger&,std::string&);
bool ability_edit_wire_fits(const Request&,const AbilityEditState&,const Ledger&,std::string&);
bool decode(const uint8_t*,size_t,Message&,std::string& cause);
bool valid_bug_fix(const BugFixIntent&);
bool valid_bug_fix_effect(const Request&,const Evidence&);
bool valid_boss_placement(const BossPlacementIntent&);
bool valid_boss_placement_effect(const Request&,const Evidence&);
bool valid_world_path_effect(const Request&,const Evidence&);
bool boss_placement_wire_fits(const Request&,const Evidence&,std::string&);
bool valid_group_object(bool,const GroupObjectIntent&);
bool valid_group_object_effect(const Request&,const Evidence&);
bool group_object_wire_fits(const Request&,const Evidence&,std::string&);
bool valid_scenery_stroke(const SceneryStrokeIntent&);
bool valid_scenery_stroke_effect(const Request&,const Evidence&);
bool check_scenery_stroke_effect(const Request&,const Evidence&,std::string&);
bool scenery_stroke_wire_fits(const Request&,const Evidence&,std::string&);
bool valid_duplicate(const DuplicateIntent&);
bool valid_duplicate_effect(const Request&,const Evidence&);
bool duplicate_wire_fits(const Request&,const DuplicateState&,const Ledger&,std::string&);
bool valid_group(const GroupIntent&);
bool valid_group_effect(const Request&,const Evidence&);
bool valid_group_history_effect(const Request&,const Evidence&);
bool group_history_wire_fits(const Request&,const GroupState&,const GroupState&,const Ledger&,std::string&);
bool valid_duplicate_history_effect(const Request&,const Evidence&);
bool duplicate_history_wire_fits(const Request&,const DuplicateState&,const DuplicateState&,const std::vector<DuplicateCash>&,const Ledger&,std::string&);
bool group_wire_fits(const Request&,const GroupState&,const Ledger&,std::string&);
bool valid_district_title(const DistrictTitleIntent&);
bool valid_district_title_effect(const Request&,const Evidence&);
bool district_title_wire_fits(const Request&,const DistrictState&,const Ledger&,std::string&);
bool valid_district_text(const DistrictTextIntent&);
bool valid_zone_edit_evidence(const Request&,const Evidence&);
bool zone_edit_wire_fits(const Request&,const Ledger&,const ZoneEditState&,std::string&);
bool valid_district_stroke_effect(const Request&,const Evidence&);
bool district_stroke_wire_fits(const Request&,const Ledger&,const DistrictStrokeState&,std::string&);
bool valid_district_property_effect(const Request&,const Evidence&);
bool district_history_wire_fits(const Request&,const Evidence&,std::string&);
bool district_property_wire_fits(const Request&,const DistrictState&,const Ledger&,uint32_t continent,std::string&);
bool valid_district_effect(const Request&,const Evidence&);
bool district_wire_fits(const Request&,const DistrictState&,const Ledger&,std::string&);
bool valid_selection_move(const SelectionMoveIntent&);
bool valid_selection_move_effect(const Request&,const Evidence&);
bool valid_settled_selection_move_effect(const Request&,const Evidence&);
bool selection_move_wire_fits(const Request&,const Ledger&,std::string&);
bool valid_service_membership_effect(const Request&,const Evidence&);
bool service_membership_wire_fits(const Request&,const ServiceMembershipState&,const Ledger&,std::string&);
bool service_price_wire_fits(const Request&,const ManagementState&,const Ledger&,const std::vector<std::string>&,std::string&);
bool valid_boss_phase(const BossPhaseIntent&);
bool valid_boss_phase_effect(const Request&,const Evidence&);
bool valid_prop_text(const PropTextIntent&);
bool valid_prop_text_effect(const Request&,const Evidence&);
bool valid_npc_property(const NpcPropertyIntent&);
bool valid_npc_property_effect(const Request&,const Evidence&);
bool valid_npc(const NpcIntent&);
bool valid_npc_effect(const Request&,const Evidence&);
bool valid_npc_history_effect(const Request&,const Evidence&);
bool valid_npc_quest_removal(const NpcQuestRemovalProof&,const std::string&);
bool npc_quest_removal_wire_fits(const Request&,const NpcState&,const Ledger&,const NpcQuestRemovalProof&,std::string&);
bool valid_modular(const ModularIntent&);
bool valid_modular_effect(const Request&,const Evidence&);
}
