#pragma once
#include <native_step_recovery_draft.h>
#include "ordered_time_input.h"
#include "native_steps_draft.h"
#include "typed_action/original_go_scope.h"
#include "typed_action/general_project_action.h"
#include "typed_action/release_edit_action.h"
#include "typed_action/release_cycle_action.h"
#include "typed_action/gm_policy_action.h"
#include "typed_action/game_rules_action.h"
#include "typed_action/intervention_action.h"
#include "vendor/nlohmann/json.hpp"
#include <string>
#include <vector>
#include <cstdint>
namespace mt2mp::action_session::tick_commands {struct Config;}
namespace mt2mp::action_session::ui_capture {struct Replay;}
namespace mt2mp::action_session {struct SceneryStrokeIntent;struct TutorialIntent;}
namespace mt2mp::action_session {struct DistrictStrokeIntent;struct ZoneEditIntent;}
namespace mt2mp::action_session {struct DungeonInputIntent;}
namespace mt2mp::action_session {struct GroupObjectIntent;struct BossPlacementIntent;struct WorldPathIntent;}
namespace mt2mp::action_session {struct ModularIntent;struct BuildingState;struct PriceIntent;struct ManagementIntent;struct NetworkRemoveIntent;struct LogoIntent;struct BugFixIntent;struct ZoneIntent;struct MonsterIntent;struct MonsterMoveIntent;struct MonsterRemoveIntent;struct NpcIntent;struct NpcPropertyIntent;struct PropTextIntent;struct BossPhaseIntent;struct ServiceMembershipIntent;struct SelectionMoveIntent;struct DistrictTextIntent;struct DistrictTitleIntent;struct GroupIntent;struct DuplicateIntent;struct NpcQuestIntent;struct NpcQuestListIntent;struct CharacterRenameIntent;struct CharacterMembershipIntent;struct Request;struct AbilityEditIntent;struct AbilityMembershipIntent;struct CostumeEditIntent;struct DungeonConfigIntent;struct DungeonSoundIntent;struct DungeonPaletteIntent;struct DungeonGizmoIntent;struct DungeonLightIntent;struct BuildingStatusIntent;struct Binding;struct Context;enum class Action:uint8_t;}

namespace mt2mp::game::developer_staff::construction {struct LocalJob;}
namespace mt2mp::game::district_property {struct Value;}
namespace mt2mp::game::typed_action_runtime {
bool start(std::string&);
// Bind before the selected load advances. The actual Framework service validates
// the current provider token and immutable session; this API creates neither.
// The real proof owner must retain callback/user storage until unbind succeeds,
// including any BUSY return. The callback is read-only and cannot retire itself.
bool bind_ordered_steps(const MT2FW_MT2_StepServiceDraftV1&,const action_session::Context&,
    uint64_t session_provider_token,MT2FW_MT2_StepProofFn,void* proof_user,
    std::function<bool(std::string&)>,std::string&);
// Activation carries the real local bootstrap witness, after peer agreement.
bool prepare_initial_witness(std::array<uint8_t,32>&,nlohmann::json&,std::string&);
bool start_ordered(const action_session::tick_commands::Config&,const shared_time::Config&,
    const MT2FW_MT2_StepActivation&,std::string&);
bool ordered_mode_selected();
bool read_recovery_snapshot(const MT2FW_MT2_RecoveryReceipt&,const std::function<bool(std::string&)>&,std::string&);
bool recovery_witness(const MT2FW_MT2_RecoveryReceipt&,std::array<uint8_t,32>&,std::string&);
bool recovery_idle(const MT2FW_MT2_RecoveryReceipt&,std::string&);
bool recovery_retirement_ready(const MT2FW_MT2_RecoveryReceipt&,std::string&);
bool ordered_quit_pending();
bool ordered_quit_ready();
bool prepare_ordered_quit(bool legacy,bool reload,std::string& error);
bool request_ordered_leave_hold(std::string& error);
bool hold_ordered_snapshot_for_reload(const std::string& token,std::string& error);
bool ordered_snapshot_reload_held(const std::string& token,std::string& error);
bool ordered_leave_ready(bool& ready,std::string&);
// Records that the ordered session failed for good, so its Leave no longer waits for peers.
void mark_ordered_terminal();
bool unbind_ordered_steps(std::string&);
struct OrderedRetirementState {bool present=false;action_session::Context context;std::string failure;};
bool read_ordered_retirement(OrderedRetirementState&,std::string&);
bool ordered_save_owner(uint64_t lease,uint64_t session,uint64_t world,std::string&);
bool publish_ordered_save_cache(const std::string& nonce,std::string&);
bool read_ordered_steps(MT2FW_MT2_StepReceipt&,std::string&);
std::string ordered_step_failure();
nlohmann::json ordered_execution_status();
bool request_ordered_snapshot(const std::string& id,std::function<bool(std::string&)> capture,std::string& error,bool managed=false,bool asynchronous=false,bool periodic=false);
nlohmann::json ordered_native_save_status();
bool confirm_ordered_snapshot_file(const std::string&,std::string&);
void fail_ordered_snapshot(const std::string&);
nlohmann::json ordered_snapshot_status();
bool ordered_snapshot_active();
bool ordered_admission_ready();
action_session::Outcome run_original_go(const action_session::tick_commands::OriginalGoBoundary&,
    const action_session::tick_commands::OriginalGoScope::Read&,
    const action_session::tick_commands::OriginalGoScope::Next&,std::string&);
bool original_go_admission(bool& admitted,std::string&);
shared_time::HookResult capture_ordered_time(hud_time::Reader&,uintptr_t type,uintptr_t item,uintptr_t caller,bool& handled);
bool ordered_time_update(bool& handled,std::string&);
bool read_ordered_time_input(ordered_time_input::Current&,uint64_t& sequence,uint64_t& revision,bool& captured,std::string&);
bool submit_ordered_time(const action_session::Context&,const action_session::Binding&,time_session::Intent,std::string&);
void tick_ordered_time_input();
bool tick_ordered_ui_capture(std::string&,bool held_service=false);
bool read_subscriber_weapon(int32_t serialized_id,nlohmann::json& out,std::string& error);
void tick();
void tick_after_transport();
bool enable_live_state(std::string&);
bool live_state_active();
bool read_character_membership_actors(const action_session::Binding&,const action_session::Request&,
    nlohmann::json& economy,nlohmann::json& monsters,std::string&);
bool live_state_available(std::string&);
bool request_remove(const nlohmann::json&,nlohmann::json&,std::string&);
bool submit_place(const std::string& action_uuid,const action_session::BuildingState&,std::string&);
bool submit_move(const std::string& action_uuid,const std::string& object_key,const action_session::BuildingState&,std::string&);
bool submit_building_history(action_session::Action action,const std::string& action_uuid,const std::string& target_action_uuid,std::string&);
bool submit_building_history(action_session::Action action,const std::string& action_uuid,const std::string& target_action_uuid,const std::string& object_key,std::string&);
bool submit_start_research(const std::string& action_uuid,const std::string& key,std::string&);
bool submit_research_workers(const std::string& action_uuid,const std::string& key,int32_t desired,std::string&);
bool submit_commit_research(const std::string& action_uuid,const std::string& key,std::string&);
bool submit_commit_startingpoint(const std::string& action_uuid,std::string&);
bool submit_developer(bool hire,const std::string& id,std::string& error);
bool submit_bug_fix(const std::string&,const action_session::BugFixIntent&,std::string&);
bool submit_startingpoint_workers(const std::string& id,int32_t desired,std::string& error);
bool submit_start_startingpoint(const std::string& action_uuid,std::string&);
bool read_intervention_live(const action_session::Context&,const action_session::Binding&,
                            nlohmann::json& economy,nlohmann::json& monsters,nlohmann::json& marketing,std::string&);
bool submit_intervention(const std::string&,const action_session::InterventionIntent&,std::string&);
bool submit_game_rules(const std::string&,const action_session::GameRulesIntent&,std::string&);
bool submit_gm_policy(const std::string&,const action_session::GmPolicyIntent&,std::string&);
bool submit_release_cycle(const std::string&,const action_session::ReleaseCycleIntent&,std::string&);
bool submit_release_edit(const std::string&,const action_session::ReleaseEditIntent&,std::string&);
bool read_ordered_tutorial_capture(action_session::Context&,action_session::Binding&,bool& ready,std::string&);
bool submit_tutorial(const std::string&,const action_session::TutorialIntent&,bool& attempted,std::string&);
bool submit_general_project(const std::string&,const action_session::GeneralProjectIntent&,std::string&);
bool submit_logo(const std::string&,const action_session::LogoIntent&,std::string&);
bool submit_network_remove(const std::string&,const std::string&,const action_session::NetworkRemoveIntent&,std::string&);
bool submit_management(const std::string&,const action_session::ManagementIntent&,std::string&);
bool submit_prices(const std::string& action_uuid,const action_session::PriceIntent&,std::string&);
bool submit_building_status(const std::string&,const action_session::BuildingStatusIntent&,std::string&);
bool submit_dungeon_light(const std::string&,const action_session::DungeonLightIntent&,std::string&);
bool submit_dungeon_gizmo(const std::string&,const action_session::DungeonGizmoIntent&,std::string&);
bool submit_dungeon_palette(const std::string&,const action_session::DungeonPaletteIntent&,std::string&);
bool submit_dungeon_input(const std::string&,const action_session::DungeonInputIntent&,std::string&);
bool submit_dungeon_sound(const std::string&,const action_session::DungeonSoundIntent&,std::string&);
bool submit_dungeon_config(const std::string&,const action_session::DungeonConfigIntent&,std::string&);
bool submit_costume_edit(const std::string&,const action_session::CostumeEditIntent&,std::string&);
bool submit_ability_membership(const std::string&,const action_session::AbilityMembershipIntent&,std::string&);
bool submit_ability_edit(const std::string&,const action_session::AbilityEditIntent&,std::string&);
bool submit_character_membership(const std::string&,const action_session::CharacterMembershipIntent&,std::string&);
bool submit_character_rename(const std::string&,const action_session::CharacterRenameIntent&,std::string&);
bool submit_npc_quest_list(const std::string&,const std::string&,const action_session::NpcQuestListIntent&,std::string&);
bool submit_npc_quest(const std::string&,const std::string&,const action_session::NpcQuestIntent&,std::string&);
bool submit_remove_monster(const std::string&,const std::string&,const action_session::MonsterRemoveIntent&,std::string&);
bool submit_move_monster(const std::string&,const std::string&,const action_session::MonsterMoveIntent&,std::string&);
bool submit_monster(const std::string&,const action_session::MonsterIntent&,std::string&);
bool submit_zone(const std::string&,const action_session::ZoneIntent&,std::string&);
bool submit_group(const std::string&,const action_session::GroupIntent&,std::string&);
bool submit_boss_placement(const std::string&,const action_session::BossPlacementIntent&,std::string&);
bool submit_world_path(const std::string&,const action_session::WorldPathIntent&,std::string&);
bool submit_group_object(bool,const std::string&,const action_session::GroupObjectIntent&,std::string&);
bool submit_duplicate(const std::string&,const action_session::DuplicateIntent&,std::string&);
bool submit_modular(const std::string&,const action_session::ModularIntent&,std::string&);
bool submit_scenery_stroke(const std::string&,const action_session::SceneryStrokeIntent&,std::string&);
bool submit_zone_edit(const std::string&,const action_session::ZoneEditIntent&,std::string&);
bool submit_district_stroke(const std::string&,const action_session::DistrictStrokeIntent&,std::string&);
bool submit_district_property(const std::string&,const std::string&,const game::district_property::Value&,std::string&);
bool submit_district_title(const std::string&,const std::string&,const action_session::DistrictTitleIntent&,std::string&);
bool submit_district_text(const std::string&,const std::string&,const action_session::DistrictTextIntent&,std::string&);
bool submit_selection_move(const std::string&,const action_session::SelectionMoveIntent&,std::string&);
bool submit_service_membership(const std::string&,const std::string&,const action_session::ServiceMembershipIntent&,std::string&);
bool submit_boss_phase(const std::string&,const action_session::BossPhaseIntent&,std::string&);
bool submit_prop_text(const std::string&,const std::string&,const action_session::PropTextIntent&,std::string&);
bool submit_npc_property(const std::string&,const std::string&,const action_session::NpcPropertyIntent&,std::string&);
bool submit_npc(const std::string& action_uuid,const action_session::NpcIntent&,std::string&);
bool submit_remove_npc(const std::string& action_uuid,const std::string& target_action_uuid,std::string&);
bool submit_move_npc(const std::string& action_uuid,const std::string& target_action_uuid,
    const action_session::BuildingState& transform,std::string&);
bool observe_startingpoint_submission(const action_session::Context& expected_context,
    const action_session::Binding& expected_binding,const std::string& action_uuid,std::string&);
bool bug_parent_alive(const action_session::Context&,const action_session::Binding&,const std::string& key,
    bool& known,bool& alive,std::string&);
bool bug_context(action_session::Context&,action_session::Binding&,uint64_t& publication,bool& active,std::string&);
// Query the existing Controller binding during capture/apply; this does not admit a new action.
bool read_binding(const std::string& snapshot,action_session::Binding&,std::string&);
// New native UI intents require the idle admission gate.
bool network_binding(const std::string& snapshot,action_session::Binding&,std::string&);
bool network_binding_with_mode(const std::string& snapshot,action_session::Binding&,std::string&,bool* ordered);
bool construction_jobs(const action_session::Context&,const action_session::Binding&,
    std::vector<developer_staff::construction::LocalJob>&,std::string&);
bool request_place(const nlohmann::json&,nlohmann::json&,std::string&);
bool request_move(const nlohmann::json&,nlohmann::json&,std::string&);
nlohmann::json controller_status();
// A matched retained destination must validate its original graph-owned scene.
// An unmatched pointer continues through the existing current-owner resolver.
bool resolve_held_dungeon_destination(uintptr_t pointer,std::string& key,bool& matched,std::string& error,std::string* scene=nullptr);
bool submit_dungeon_building(const std::string& id,action_session::Action,const std::string& key,
    const std::string& scene,const action_session::BuildingState&,const std::string& target_action,std::string& error);
nlohmann::json status();
nlohmann::json toon_motion_diagnostic();
bool read_subscriber_motion(int32_t id,nlohmann::json& out,std::string& error);
bool read_subscriber_animation(int32_t id,nlohmann::json& out,std::string& error);
// Periodic diagnostics may report the labeled committed frame; explicit inspection stays fresh.
nlohmann::json status(bool inspect_native_economy);
bool authorize_ui_replay(const action_session::ui_capture::Replay&,std::string&);
}

namespace mt2mp::game::typed_action_runtime { bool begin_lobby_leave(std::string&); bool finish_lobby_leave(bool& ready,std::string&); }

namespace mt2mp::game::typed_action_runtime {
bool begin_world_reload(std::string& error);
bool begin_recovery_reload(const MT2FW_MT2_RecoveryReceipt&,std::string& error);
bool finish_world_reload(bool& ready,std::string& error);
}
