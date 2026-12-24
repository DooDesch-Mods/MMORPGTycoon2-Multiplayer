#pragma once
// Session, native engine and transport interfaces of shared actions, and the controller that runs them.
#include "action_checks.h"
#include "../time_session.h"
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <thread>

namespace mt2mp::action_session {
class Session {
public:
    virtual ~Session()=default;
    // Must reject disconnected/not-loaded sessions and read actual local services.
    virtual bool current(Context&,std::string& cause)=0;
};
class Engine {
public:
    virtual ~Engine()=default;
    // Derive and validate the actual local native world on the bound game thread.
    virtual bool bind(const std::string& snapshot_uuid,Binding&,std::string& cause)=0;
    virtual bool current(const Binding&,const std::string& snapshot_uuid,std::string& cause)=0;
    virtual bool ledger(const Binding&,Ledger&,std::string& cause)=0;
    // Return RejectedNoEffect only if no native effect was attempted.
    virtual Outcome execute_remove(const Binding&,const Request&,std::string& cause)=0;
    // Read the native operation receipt and current ledger without replaying execution.
    virtual bool observe_remove(const Binding&,const Request&,Evidence&,std::string& cause)=0;
    // Existing Remove adapters keep their entry points. Place and Move adapters
    // override these two methods and publish actual native object readback.
    virtual Outcome execute_action(const Binding& b,const Request& r,std::string& cause) {
        if(r.action==Action::RemoveSnapshotBuilding)return execute_remove(b,r,cause);
        cause="native action execution unsupported";return Outcome::RejectedNoEffect;
    }
    virtual bool observe_action(const Binding& b,const Request& r,Evidence& out,std::string& cause) {
        if(r.action==Action::RemoveSnapshotBuilding)return observe_remove(b,r,out,cause);
        cause="native action observation unsupported";return false;
    }
    // Retire retained operation bookkeeping without executing the action again.
    virtual bool retire(const Binding&,const Request&,std::string& cause)=0;
};
class Transport {
public:
    using Handler=std::function<void(uint64_t,const uint8_t*,size_t)>;
    virtual ~Transport()=default;
    virtual bool claim(Handler,std::string& cause)=0;
    virtual bool send(uint64_t target,const std::vector<uint8_t>&,std::string& cause)=0;
};
struct Status {
    bool started=false,locked=false,pending=false,last_packet_accepted=false;
    uint64_t host_revision=0,attempted=0,confirmed=0,failed=0,duplicates=0,suppressed_errors=0;
    uint8_t required_mask=0,ack_mask=0;
    Outcome outcome=Outcome::Pending;
    std::string action_uuid,cause;
};
using Logger=std::function<void(const char* level,const std::string& operation,const std::string& cause)>;
namespace tick_commands { namespace wire {struct SnapshotControl;struct MemberControl;struct PeriodicRequest;} class Queue; struct Config; struct Input; struct Assigned; struct Batch; struct Receipt; struct State; struct CompletedAction; }
class Controller {
public:
    bool submit_dungeon_building(const std::string& id,Action,const std::string& key,const std::string& scene,
        const BuildingState&,const std::string& target_action,uint64_t now,std::string& error);
    bool submit_release_edit(const std::string&,const ReleaseEditIntent&,uint64_t,std::string&);
    bool submit_intervention(const std::string&,const InterventionIntent&,uint64_t,std::string&);
    bool submit_game_rules(const std::string&,const GameRulesIntent&,uint64_t,std::string&);
    bool submit_gm_policy(const std::string&,const GmPolicyIntent&,uint64_t,std::string&);
    bool submit_release_cycle(const std::string&,const ReleaseCycleIntent&,uint64_t,std::string&);
    bool submit_tutorial(const std::string&,const TutorialIntent&,uint64_t,std::string&);
    bool submit_general_project(const std::string&,const GeneralProjectIntent&,uint64_t,std::string&);
    bool submit_logo(const std::string&,const LogoIntent&,uint64_t,std::string&);
    bool submit_network_remove(const std::string&,const std::string&,const NetworkRemoveIntent&,uint64_t,std::string&);
    bool submit_management(const std::string&,const ManagementIntent&,uint64_t,std::string&);
    bool submit_bug_fix(const std::string& action_uuid,const BugFixIntent&,uint64_t now,std::string& error);
    bool submit_developer(bool hire,const std::string& action_uuid,uint64_t now,std::string& error);
    bool submit_start_research(const std::string& action_uuid,const std::string& key,uint64_t now,std::string&);
    bool submit_research_workers(const std::string& action_uuid,const std::string& key,int32_t desired,uint64_t now,std::string&);
    bool submit_commit_research(const std::string& action_uuid,const std::string& key,uint64_t now,std::string&);
    bool submit_commit_startingpoint(const std::string& action_uuid,uint64_t now,std::string&);
    bool submit_startingpoint_workers(const std::string& action_uuid,int32_t desired,uint64_t now,std::string&);
    bool submit_start_startingpoint(const std::string& action_uuid,uint64_t now,std::string&);
    using Clock=std::function<uint64_t()>;
    Controller(Session&,Engine&,Transport&,Logger,uint64_t ack_timeout_ms=10000,Clock clock={});
    ~Controller();
    using OrderedValidate=std::function<bool(const tick_commands::Input&,std::string&)>;
    using OrderedExecute=std::function<Outcome(tick_commands::Queue&,const tick_commands::Assigned&,std::string&)>;
    using OrderedCaptureAdmission=std::function<bool(bool&,std::string&)>;
    using OrderedAdvance=std::function<Outcome(uint64_t,std::string&)>;
    bool start_ordered(const tick_commands::Config&,OrderedValidate,OrderedExecute,OrderedAdvance,uint64_t,std::string&,OrderedCaptureAdmission = {});
    bool ordered_mode() const noexcept;
    uint64_t ordered_time_sequence() const noexcept;
    tick_commands::State ordered_state() const;
    std::vector<tick_commands::CompletedAction> ordered_completed_actions() const;
    bool ordered_seal(tick_commands::Batch&,uint64_t,std::string&);
    bool ordered_seal_held(tick_commands::Batch&,uint64_t,std::string&,const std::function<bool(std::string&)>&,bool& interrupted);
    bool ordered_consume(uint64_t,tick_commands::Receipt&,uint64_t,std::string&);
    bool submit_ordered_time(game::time_session::Intent,uint64_t,std::string&);
    using OrderedSnapshotReceive=std::function<bool(uint64_t,const tick_commands::wire::SnapshotControl&,std::string&)>;
    using OrderedPeriodicReceive=std::function<bool(uint64_t,const tick_commands::wire::PeriodicRequest&,std::string&)>;
    using OrderedMembersReceive=std::function<bool(uint64_t,const tick_commands::wire::MemberControl&,std::string&)>;
    bool bind_ordered_members(OrderedMembersReceive,std::string&);
    bool send_ordered_members(uint64_t,const tick_commands::wire::MemberControl&,std::string&);
    // Every handed out tick is complete and, on the Host, confirmed by all remaining members.
    bool ordered_drained(uint8_t remaining) const;
    // Takes departed players out of the running session. The Host still reads their packets' old member list
    // until settle_ordered_members.
    bool retain_ordered_members(uint8_t remaining,uint64_t,std::string&);
    void settle_ordered_members();
    bool bind_ordered_snapshot(OrderedSnapshotReceive,std::string&);
    bool bind_ordered_periodic(OrderedPeriodicReceive,std::string&);
    bool send_ordered_periodic(const tick_commands::wire::PeriodicRequest&,std::string&);
    // purpose is a tick_commands::SnapshotPurpose value.
    bool submit_ordered_snapshot(const std::string&,uint64_t,std::string&,uint8_t purpose=0);
    bool send_ordered_snapshot(uint64_t,const tick_commands::wire::SnapshotControl&,std::string&);
    void hold_ordered_snapshot(bool);
    uint64_t ack_timeout_ms()const{return timeout_;}

    Controller(const Controller&)=delete;
    Controller& operator=(const Controller&)=delete;
    bool submit_remove(const std::string& action_uuid,const std::string& canonical_record_key,uint64_t now_ms,std::string& cause);
    bool submit_place(const std::string& action_uuid,const BuildingState&,uint64_t now_ms,std::string& cause);
    bool submit_move(const std::string& action_uuid,const std::string& object_key,const BuildingState&,uint64_t now_ms,std::string& cause);
    bool submit_building_history(Action action,const std::string& action_uuid,const std::string& target_action_uuid,uint64_t now_ms,std::string& cause);
    bool submit_building_history(Action action,const std::string& action_uuid,const std::string& target_action_uuid,const std::string& object_key,uint64_t now_ms,std::string& cause);
    bool submit_network_pipe(const std::string& action_uuid,const NetworkPipeIntent&,uint64_t now_ms,std::string& cause);
    bool submit_network(const std::string& action_uuid,const NetworkIntent&,uint64_t now_ms,std::string& cause);
    bool submit_path_delete(const std::string& action_uuid,const PathDeleteIntent&,uint64_t now_ms,std::string& cause);
    bool submit_path(const std::string& action_uuid,const PathIntent&,uint64_t now_ms,std::string& cause);
    bool submit_terrain(const std::string& action_uuid,const TerrainIntent&,uint64_t now_ms,std::string& cause);
    bool submit_region(const std::string& action_uuid,const RegionIntent&,uint64_t now_ms,std::string& cause);
    bool submit_region_property(const std::string& action_uuid,const RegionPropertyIntent&,uint64_t now_ms,std::string& cause);
    bool submit_prices(const std::string& action_uuid,const PriceIntent&,uint64_t now_ms,std::string& cause);
    bool submit_building_status(const std::string&,const BuildingStatusIntent&,uint64_t,std::string&);
    bool submit_dungeon_light(const std::string&,const DungeonLightIntent&,uint64_t,std::string&);
    bool submit_dungeon_gizmo(const std::string&,const DungeonGizmoIntent&,uint64_t,std::string&);
    bool submit_dungeon_palette(const std::string&,const DungeonPaletteIntent&,uint64_t,std::string&);
    bool submit_dungeon_input(const std::string&,const DungeonInputIntent&,uint64_t,std::string&);
    bool submit_dungeon_sound(const std::string&,const DungeonSoundIntent&,uint64_t,std::string&);
    bool submit_dungeon_config(const std::string&,const DungeonConfigIntent&,uint64_t,std::string&);
    bool submit_costume_edit(const std::string&,const CostumeEditIntent&,uint64_t,std::string&);
    bool submit_ability_membership(const std::string&,const AbilityMembershipIntent&,uint64_t,std::string&);
    bool submit_ability_edit(const std::string&,const AbilityEditIntent&,uint64_t,std::string&);
    bool submit_character_membership(const std::string&,const CharacterMembershipIntent&,uint64_t,std::string&);
    bool submit_character_rename(const std::string&,const CharacterRenameIntent&,uint64_t,std::string&);
    bool submit_npc_quest_list(const std::string&,const std::string&,const NpcQuestListIntent&,uint64_t,std::string&);
    bool submit_npc_quest(const std::string&,const std::string&,const NpcQuestIntent&,uint64_t,std::string&);
    bool submit_remove_monster(const std::string&,const std::string&,const MonsterRemoveIntent&,uint64_t,std::string&);
    bool submit_move_monster(const std::string&,const std::string&,const MonsterMoveIntent&,uint64_t,std::string&);
    bool submit_monster(const std::string&,const MonsterIntent&,uint64_t,std::string&);
    bool submit_zone(const std::string& action_uuid,const ZoneIntent&,uint64_t now_ms,std::string& cause);
    bool submit_group(const std::string&,const GroupIntent&,uint64_t,std::string&);
    bool submit_boss_placement(const std::string&,const BossPlacementIntent&,uint64_t,std::string&);
    bool submit_world_path(const std::string&,const WorldPathIntent&,uint64_t,std::string&);
    bool submit_group_object(bool,const std::string&,const GroupObjectIntent&,uint64_t,std::string&);
    bool submit_modular(const std::string&,const ModularIntent&,uint64_t,std::string&);
    bool submit_scenery_stroke(const std::string&,const SceneryStrokeIntent&,uint64_t,std::string&);
    bool submit_duplicate(const std::string&,const DuplicateIntent&,uint64_t,std::string&);
    bool submit_district_title(const std::string&,const std::string&,const DistrictTitleIntent&,uint64_t,std::string&);
    bool submit_district_text(const std::string&,const std::string&,const DistrictTextIntent&,uint64_t,std::string&);
    bool submit_zone_edit(const std::string&,const ZoneEditIntent&,uint64_t,std::string&);
    bool submit_district_stroke(const std::string&,const DistrictStrokeIntent&,uint64_t,std::string&);
    bool submit_district_property(const std::string&,const std::string&,const game::district_property::Value&,uint64_t,std::string&);
    bool submit_selection_move(const std::string&,const SelectionMoveIntent&,uint64_t,std::string&);
    bool submit_service_membership(const std::string&,const std::string&,const ServiceMembershipIntent&,uint64_t,std::string&);
    bool submit_boss_phase(const std::string&,const BossPhaseIntent&,uint64_t,std::string&);
    bool submit_prop_text(const std::string&,const std::string&,const PropTextIntent&,uint64_t,std::string&);
    bool submit_npc_property(const std::string&,const std::string&,const NpcPropertyIntent&,uint64_t,std::string&);
    bool submit_npc(const std::string& action_uuid,const NpcIntent&,uint64_t now_ms,std::string& cause);
    // NPC targets accept a confirmed Place UUID or a canonical saved-record key.
    bool submit_remove_npc(const std::string& action_uuid,const std::string& target,uint64_t now_ms,std::string& cause);
    bool submit_move_npc(const std::string& action_uuid,const std::string& target,const BuildingState& transform,uint64_t now_ms,std::string& cause);
    bool receive(uint64_t authenticated_sender,const uint8_t*,size_t,uint64_t now_ms,std::string& cause);
    bool tick(uint64_t now_ms,std::string& cause);
    bool tick_held_service(uint64_t now_ms,std::string& cause,const std::function<bool(std::string&)>& interruption);
    Status status() const {return status_;}
    const Status& status_view() const noexcept {return status_;}
    bool can_retire_lobby() const;
    // Terminal Leave of a failed session: its queue and acknowledgements never drain again.
    bool can_abandon_lobby() const;
    bool can_retire_recovery(uint64_t completed_tick) const;
    std::string retirement_diagnostic() const;
    Context bound_context() const {return context_;}
    const Context& bound_context_view() const noexcept {return context_;}
    Binding bound_binding() const {return binding_;}
private:
    struct Ordered;
    std::unique_ptr<Ordered> ordered_;
    // Binds the session, native world and transport; only start_ordered calls it.
    bool start(uint64_t now_ms,std::string& cause);
    bool ordered_submit(tick_commands::Input,uint64_t,std::string&);
    bool ordered_receive(uint64_t,const uint8_t*,size_t,std::string&);
    bool ordered_send(uint64_t,const std::vector<uint8_t>&,std::string&);
    bool ordered_tick(std::string&);
    void ordered_status();
    bool ordered_capture(Request,uint64_t,std::string&);
    Session& session_;Engine& engine_;Transport& transport_;Logger logger_;Clock clock_;
    Context context_;Binding binding_;Status status_;
    std::thread::id thread_{};
    uint64_t timeout_,now_=0,local_sequence_=0;
    bool busy_=false,idle_lock_=false;
    std::string last_logged_error_;
    bool update_time(uint64_t,std::string&);
    bool ordered_seal_after_guard(tick_commands::Batch&,uint64_t,std::string&);
    bool guard(std::string&,const std::function<bool(std::string&)>* interruption=nullptr,bool* interrupted=nullptr);
    bool invoke(const std::function<bool()>&,std::string&);
    bool fail(const std::string&,std::string&,bool lock=false,bool local_intact=false);
    bool submit(Request,uint64_t,std::string&);
};
}
