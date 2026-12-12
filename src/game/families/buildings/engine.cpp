#include "engine.h"
#include "../../typed_action/place_trace.h"
#include "../../typed_action/tick_authority.h"
#include "../../typed_action/ordered_building_family.h"
#include "../../typed_action_runtime.h"
#include "../../session_provider.h"
#include "../../ui_remove/ui_capture.h"
#include "../../ui_remove_runtime.h"
#include "../../ui_build_runtime.h"
#include "../../ui_move_runtime.h"
#include "../../ui_region_runtime.h"
#include "../../move_contract.h"
#include "../../building_clearance_runtime.h"
#include "../../building_history_slice/native_bridge.h"
#include "../../building_history_slice/cash_effect.h"
#include "../../selection_move_runtime.h"
#include "../../duplicate_runtime.h"
#include "../../group_runtime.h"
#include "../../group_object_runtime.h"
#include "../../scenery_stroke_runtime.h"
#include "../../modular_runtime.h"
#include "../../world_targets.h"
#include "../../scenery_scene_identity.h"
#include "../../scenery_kiss/native_catalog.h"
#include "../../scenery_kiss/lifecycle_contract.h"
#include "../../developer_staff/construction_native.h"
#include "../../npc_probe.h"
#include "../../dungeon_building_runtime.h"
#include "../../dungeon_building_graph.h"
#include "../../dungeon_scene_identity_runtime.h"
#include "../../scene_clone/runtime.h"
#include "../../live_host_state/bridge.h"
#include "../../multiplayer_world/native_binding_adapter.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/core/config.h"
#include <algorithm>
#include <map>
#include <set>

namespace mt2mp::game::families::buildings {
namespace {
using json=nlohmann::json;
namespace action=mt2mp::action_session;
class Store final:public Engine {
public:
    explicit Store(Services& services):services_(services),world_(services.table()),live_state_(services.live_state()){}
    action::Outcome perform(const action::Binding& binding,const action::Request& request,const action::Evidence* host,std::string& error)override {
        if(request.dungeon_building)return perform_dungeon_building(binding,request,host,error);
        if(request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)
            return perform_building_history(binding,request,host,error);
        if(request.action==action::Action::MoveSelection)return perform_selection_move(binding,request,host,error);
        if(request.action==action::Action::DuplicateSelection)return perform_duplicate(binding,request,host,error);
        if(request.action==action::Action::MoveGroup||request.action==action::Action::RemoveGroup)return perform_group_object(binding,request,host,error);
        if(request.action==action::Action::SceneryBrushStroke||request.action==action::Action::SceneryEraseStroke)return perform_scenery_stroke(binding,request,host,error);
        if(request.action==action::Action::EditGroup)return ui_move_runtime::group_edit::perform(binding,request,host,error);
        if(request.action==action::Action::EditModularBuilding)return perform_modular(binding,request,host,error);
        if(request.action==action::Action::MoveBuilding)return perform_move(binding,request,host,error);
        if(request.action==action::Action::RemoveSnapshotBuilding)return host?apply_remove(binding,request,*host,error):execute_remove(binding,request,error);
        if(request.action!=action::Action::PlaceBuilding){
            error=host?"native action application unsupported":"native action execution unsupported";return action::Outcome::RejectedNoEffect;}
        if(!host)return perform_place(binding,request,nullptr,error);
        const auto result=perform_place(binding,request,host,error);
        if(result!=action::Outcome::Confirmed)return result;
        action::Ledger after;
        if(!read_ledger(after,error)||after!=host->after){if(error.empty())error="native client building cost differs from Host";return action::Outcome::Unknown;}
        return result;
    }
    bool observe(const action::Binding& binding,const action::Request& request,action::Evidence& out,std::string& error)override {
        return request.dungeon_building?observe_dungeon_building(binding,request,out,error):observe_action_base(binding,request,out,error);
    }
    bool retire(const action::Binding& binding,const action::Request& request,std::string& error)override {
        return request.dungeon_building?retire_dungeon_building(binding,request,error):retire_base(binding,request,error);
    }
    // History of a placed, moved or removed Building is ordered only against its exact retained source mutation.
    bool admit(const action::Request& request,std::string& error)override {
        const auto placed=buildings_.find(request.target_action_uuid);
        const auto removed=operations_.find(request.target_action_uuid);
        return action::tick_commands::ordered_building_family(request,
            placed==buildings_.end()?nullptr:&placed->second.request,
            removed==operations_.end()?nullptr:&removed->second.request,error);
    }
    bool scope(const action::Request& request,std::string& error)override {return dungeon_scope(request,error);}
    void bind_loaded_construction(const action::Binding& binding,const std::string& snapshot,
                                  std::vector<developer_staff::construction::LocalJob> jobs)override {
        loaded_construction_binding_=binding;loaded_construction_snapshot_=snapshot;loaded_construction_=std::move(jobs);
    }
private:
    Services& services_;
    world_state::Table& world_;
    live_host_state::Bridge* const& live_state_;
    bool current(const action::Binding& binding,const std::string& snapshot,std::string& error){return services_.current(binding,snapshot,error);}
    bool ledger(const action::Binding& binding,action::Ledger& out,std::string& error){return services_.ledger(binding,out,error);}
    bool read_ledger(action::Ledger& out,std::string& error){return services_.read_ledger(out,error);}
    struct Operation {action::Request request;action::Binding binding;action::Ledger before;json removal,retirement;action::BuildingState object_before;uint64_t local_uid=0;bool normal_scenery=false,history_ready=false;int32_t refund=0;bool scene_scenery=false;};
    std::map<std::string,Operation> operations_;
    struct BuildOperation {action::Request request;action::Binding binding;action::Ledger before;action::BuildingState state;json receipt;bool retired=false;action::BuildingState object_before;bool normal_scenery=false;developer_staff::construction::LocalJob construction_job;bool construction_confirmed=false;
        ui_move_runtime::building_clearance::Snapshot clearance_before,clearance_after;};
    std::map<std::string,BuildOperation> buildings_;
    struct HistoryOperation {action::Request request;action::Binding binding;action::Ledger before,after;
        action::BuildingState object_before,object_after;uint64_t uid=0;bool confirmed=false,retired=false;bool scene_scenery=false;
        ui_move_runtime::building_clearance::Snapshot clearance_before,clearance_after;};
    std::map<std::string,HistoryOperation> history_;
    const action_session::ui_capture::Replay* active_ui_replay_=nullptr;
    const action::Evidence* active_host_evidence_=nullptr;
    const action::Request* active_dungeon_building_=nullptr;
    scene_clone::Runtime ordered_dungeon_scenes_;
    struct DungeonOperation {
        action::Request request;action::Binding binding;
        action::Ledger ledger_before,ledger_after;
        npc_probe::dungeon_building::Snapshot before,after;
        action::DungeonBuildingEffect effect;
        npc_probe::dungeon_building::Snapshot inverse_sample;
        action::BuildingState inverse_destination;
        uintptr_t inverse_graph=0;
        bool inverse_destroying=false,inverse_moving=false;
        bool confirmed=false,retired=false,removal_finalized=false,ordered=false;
    };
    std::map<std::string,std::unique_ptr<DungeonOperation>> dungeon_buildings_;
    bool dungeon_scope(const action::Request& request,std::string& error){
        if(!request.dungeon_building)return true;
        if(!active_dungeon_building_||*active_dungeon_building_!=request){
            error="Dungeon Building original requires its exact prepared native scope";return false;
        }
        return true;
    }
    action::Outcome perform_remove(const action::Binding& binding,const action::Request& request,
        action_session::ui_capture::ReplayPurpose purpose,const action::Evidence* authority,std::string& error) {
        if(!dungeon_scope(request,error))return action::Outcome::RejectedNoEffect;
        if(!current(binding,request.snapshot_uuid,error))return action::Outcome::RejectedNoEffect;
        if(operations_.contains(request.action_uuid)){error="typed native action token already attempted; no replay";return action::Outcome::Unknown;}
        action::Ledger before;if(!read_ledger(before,error))return action::Outcome::RejectedNoEffect;
        action::BuildingState object_before;uint64_t local_uid=0;bool normal_scenery=false,scene_scenery=false;
        {
            world_targets::LocalTarget target;native::BuildingState actual;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error))return action::Outcome::RejectedNoEffect;
            object_before=world_state::building_state(actual);local_uid=target.uid;normal_scenery=target.normal_scenery;
            scene_scenery=normal_scenery&&world_targets::scene_scenery::registered(request.snapshot_uuid,request.canonical_record_key,target.uid);
            world_state::LocalBinding settled;
            if(request.dungeon_building&&!world_targets::is_dungeon_building_target(target,request.dungeon_scene,error))return action::Outcome::RejectedNoEffect;
            if(!world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,settled,error)||
               (!request.dungeon_building&&!scene_scenery&&!world_.refresh_current(world_.origin(),request.canonical_record_key,settled,error)))return action::Outcome::RejectedNoEffect;
            const auto row=world_.rows().find(request.canonical_record_key);
            if(!request.dungeon_building&&!scene_scenery&&(row==world_.rows().end()||row->second.state!=object_before)) {
                error="shared removal object state differs";return action::Outcome::RejectedNoEffect;
            }
        }
        action_session::ui_capture::Replay replay;
        if(authority&&object_before!=authority->object_before) {
            error="shared removal native object differs from Host before state";return action::Outcome::RejectedNoEffect;
        }
        const bool captured=ui_remove_runtime::enabled();
        if(ui_remove_runtime::requested()&&!captured) {
            error="typed native removal requires the requested UI capture; installation is unavailable";return action::Outcome::RejectedNoEffect;
        }
        if(captured&&!ui_remove_runtime::make_replay(request.snapshot_uuid,request.canonical_record_key,request.action_uuid,purpose,replay,error))
            return action::Outcome::RejectedNoEffect;
        auto& operation=operations_.emplace(request.action_uuid,Operation{request,binding,before,{},{},object_before,local_uid}).first->second;
        operation.normal_scenery=normal_scenery;operation.scene_scenery=scene_scenery;
        const json args={{"token",request.action_uuid},{"snapshot_id",request.snapshot_uuid},{"record_key",request.canonical_record_key},
            {"expected_world_epoch",binding.native_epoch},{"expected_world_generation",binding.native_generation}};
        const auto native_call=[&](std::string& cause){return world_targets::remove(args,operation.removal,cause);};
        bool removed=false;
        if(captured) {
            if(active_ui_replay_){error="typed native authoritative UI replay is reentrant";return action::Outcome::RejectedNoEffect;}
            active_ui_replay_=&replay;active_host_evidence_=authority;
            struct Reset {Store& engine;~Reset(){engine.active_ui_replay_=nullptr;engine.active_host_evidence_=nullptr;}} reset{*this};
            removed=ui_remove_runtime::with_replay(replay,native_call,error);
        } else removed=native_call(error);
        if(!removed)return action::Outcome::Unknown;
        if(operation.removal.value("confirmed",false)!=true){error="typed native removal lacks confirmation";return action::Outcome::Unknown;}
        return action::Outcome::Confirmed;
    }
    json building_move_receipt(const std::string& id)const override{
        const auto found=buildings_.find(id);
        if(found==buildings_.end()||found->second.request.action!=action::Action::MoveBuilding||
           found->second.request.action_uuid!=id||!found->second.receipt.contains("terrain_settlement"))return nullptr;
        return found->second.receipt;
    }
    bool dungeon_history_scene(const std::string& id,const std::string& key,std::string& scene,bool& matched,std::string& error)override{
        scene.clear();matched=false;const action::Request* request=nullptr;
        const auto placed=buildings_.find(id);const auto removed=operations_.find(id);
        if(placed!=buildings_.end())request=&placed->second.request;
        if(removed!=operations_.end()){
            if(request){error="Dungeon Building history source is ambiguous";return false;}
            request=&removed->second.request;
        }
        if(!request||!request->dungeon_building)return true;
        matched=true;
        if(request->canonical_record_key!=key||!action::valid_dungeon_building_scene(request->dungeon_scene)){
            error="Dungeon Building history source key/scene differs";return false;
        }
        scene=request->dungeon_scene;error.clear();return true;
    }
    action::Binding loaded_construction_binding_{};
    std::string loaded_construction_snapshot_;
    std::vector<developer_staff::construction::LocalJob> loaded_construction_;
    struct DuplicateConstruction {
        action::Request request;action::Binding binding;
        std::vector<developer_staff::construction::LocalJob> jobs;
        bool confirmed=false,restored=false;
    };
    std::map<std::string,DuplicateConstruction> duplicate_construction_,modular_construction_;
    void retire_absent_construction(const developer_staff::construction::PlacementBefore& before){
        const auto retire=[&](developer_staff::construction::LocalJob& job){
            if(job.retired)return;
            job.retired=std::none_of(before.queue.jobs.begin(),before.queue.jobs.end(),
                [&](const auto& current_job){return current_job.pointer==job.job;});
        };
        for(auto& job:loaded_construction_)retire(job);
        for(auto& [id,op]:buildings_){(void)id;if(op.construction_confirmed&&op.construction_job.job)retire(op.construction_job);}
        for(auto& [id,op]:duplicate_construction_){(void)id;if(op.confirmed)for(auto& job:op.jobs)retire(job);}
        for(auto& [id,op]:modular_construction_){(void)id;if(op.confirmed)for(auto& job:op.jobs)retire(job);}
    }
    bool construction_jobs(const action::Binding& binding,const std::string& snapshot,
                           std::vector<developer_staff::construction::LocalJob>& out,std::string& error)override{
        out.clear();if(!current(binding,snapshot,error))return false;
        std::vector<developer_staff::construction::LocalJob> result;
        std::set<std::string> keys;
        const auto append=[&](developer_staff::construction::LocalJob job,const std::string& id,bool duplicate_restored=false){
            if(!keys.insert(job.building_key).second){error="Construction canonical Building occurrence is duplicated";return false;}
            const auto row=world_.rows().find(job.building_key);
            if(row==world_.rows().end()){error="Construction local Job has no current ordered Building row";return false;}
            job.target_alive=row->second.state.alive;
            job.target_restored=job.target_alive&&duplicate_restored;
            if(job.target_alive)for(const auto& [history_id,history]:history_){
                const auto removed=operations_.find(history.request.target_action_uuid);
                const bool original_place=!id.empty()&&history.request.action==action::Action::RedoBuilding&&history.request.target_action_uuid==id;
                const bool original_remove=history.request.action==action::Action::UndoBuilding&&removed!=operations_.end()&&
                    removed->second.history_ready&&removed->second.request.action_uuid==history.request.target_action_uuid&&
                    removed->second.binding==binding&&removed->second.local_uid==job.building_uid&&
                    removed->second.request.action==action::Action::RemoveSnapshotBuilding&&
                    removed->second.request.snapshot_uuid==snapshot&&removed->second.request.canonical_record_key==job.building_key;
                if(history.confirmed&&!history.object_before.alive&&(original_place||original_remove)&&
                   history.request.action_uuid==history_id&&
                   history.binding==binding&&history.request.snapshot_uuid==snapshot&&
                   history.request.canonical_record_key==job.building_key&&history.uid==job.building_uid&&history.object_after.alive){
                    job.target_restored=true;break;
                }
            }
            result.push_back(std::move(job));return true;
        };
        if(!loaded_construction_.empty()){
            if(loaded_construction_binding_!=binding||loaded_construction_snapshot_!=snapshot){
                error="Loaded construction occurrences belong to another snapshot/native binding";return false;}
            for(const auto& job:loaded_construction_)if(!append(job,{}))return false;
        }
        for(const auto& [id,op]:buildings_){
            if(!op.construction_job.job)continue;
            if(op.binding!=binding||op.request.snapshot_uuid!=snapshot||op.request.action!=action::Action::PlaceBuilding||
               op.request.action_uuid!=id||op.request.canonical_record_key!=op.construction_job.building_key||!op.construction_confirmed){
                error="Construction local Job does not belong to confirmed current PlaceBuilding";return false;}
            if(!append(op.construction_job,id))return false;
        }
        for(const auto& [id,op]:duplicate_construction_){
            if(op.jobs.empty())continue;
            if(!op.confirmed||op.binding!=binding||op.request.snapshot_uuid!=snapshot||
               op.request.action!=action::Action::DuplicateSelection||op.request.action_uuid!=id){
                error="Construction local Job does not belong to confirmed current DuplicateSelection";return false;}
            for(const auto& job:op.jobs)if(!append(job,{},op.restored))return false;
        }
        for(const auto& [id,op]:modular_construction_){
            if(op.jobs.empty())continue;
            if(!op.confirmed||op.binding!=binding||op.request.snapshot_uuid!=snapshot||op.request.action!=action::Action::EditModularBuilding||op.request.modular.mode!=0||op.request.action_uuid!=id||op.jobs.size()!=1||op.jobs[0].building_key!="action:"+id){
                error="Construction local Job does not belong to confirmed current Modular Prefab";return false;}
            if(!append(op.jobs[0],{},op.restored))return false;
        }
        out=std::move(result);error.clear();return true;
    }
    action::Outcome perform_place(const action::Binding& binding,const action::Request& request,
                                 const action::Evidence* authority,std::string& error) {
        const auto measured=[&](const char* stage,auto&& call){
            return action::place_trace::run(request.action_uuid,stage,error,std::forward<decltype(call)>(call));
        };
        if(!dungeon_scope(request,error))return action::Outcome::RejectedNoEffect;
        if(!measured("current",[&]{return current(binding,request.snapshot_uuid,error);}))return action::Outcome::RejectedNoEffect;
        if(buildings_.contains(request.action_uuid)){error="native building action already attempted";return action::Outcome::Unknown;}
        const auto controller=typed_action_runtime::status();
        if(!controller.value("pending",false)||controller.value("action_uuid",std::string{})!=request.action_uuid) {
            error="native building action has no exact pending Controller request";return action::Outcome::RejectedNoEffect;
        }
        action::Ledger before;if(!measured("ledger_before",[&]{return read_ledger(before,error);}))return action::Outcome::RejectedNoEffect;
        if(authority&&before!=authority->before){error="native building client ledger differs from Host";return action::Outcome::RejectedNoEffect;}
        world_state::Change change{world_state::Kind::Create,controller.at("host_revision").get<uint64_t>(),
            request.action_uuid,request.canonical_record_key,{},request.building};
        if(!request.dungeon_building&&measured("world_prepare",[&]{return world_.prepare(world_.origin(),change,error);})!=world_state::Admission::New)return action::Outcome::RejectedNoEffect;
        developer_staff::construction::PlacementBefore construction_before;
        if(!measured("construction_before",[&]{return developer_staff::construction::capture_placement(construction_before,error);}))return action::Outcome::RejectedNoEffect;
        retire_absent_construction(construction_before);
        ui_move_runtime::building_clearance::Snapshot clearance_before;
        if(!request.dungeon_building&&!measured("clearance_before",[&]{return ui_move_runtime::building_clearance::capture(binding,request,clearance_before,error,authority);}))return action::Outcome::RejectedNoEffect;
        if(clearance_before.local){std::vector<world_state::LocalBinding> current_scenery;
            if(!ui_move_runtime::building_clearance::current_bindings(clearance_before,world_.origin(),current_scenery,error))return action::Outcome::RejectedNoEffect;
            for(const auto& row:current_scenery)if(!world_.refresh_current(world_.origin(),row.object_key,row,error))return action::Outcome::RejectedNoEffect;}
        auto& operation=buildings_.emplace(request.action_uuid,BuildOperation{request,binding,before,{},{}}).first->second;
        operation.clearance_before=std::move(clearance_before);
        if(!measured("original_place",[&]{return ui_move_runtime::building_clearance::run_original(operation.clearance_before,[&]{return ui_build_runtime::place(request,operation.state,operation.receipt,error);},error);}))
            return operation.receipt.value("attempted",false)?action::Outcome::Unknown:action::Outcome::RejectedNoEffect;
        if(!building_history_slice::remember_place(request.action_uuid,
                operation.receipt.at("local_undo_graph").get<uint64_t>(),error))return action::Outcome::Unknown;
        const auto uid=operation.receipt.at("native_uid").get<uint64_t>();
        if(operation.clearance_before.local&&!ui_move_runtime::building_clearance::settle(binding,request,operation.clearance_before,nullptr,uid,
            operation.receipt.at("local_undo_graph").get<uint64_t>(),operation.clearance_after,error))return action::Outcome::Unknown;
        const bool ordered_placement=action::tick_commands::authority::active()&&!request.dungeon_building;
        if(!(request.dungeon_building?
            world_targets::admit_created_dungeon_building(request.snapshot_uuid,request.canonical_record_key,uid,request.dungeon_scene,error):
            measured("admit_created",[&]{return ordered_placement?world_targets::admit_ordered_created_building(binding,request,uid,error):world_targets::admit_created_building(request.snapshot_uuid,request.canonical_record_key,uid,error);})))return action::Outcome::Unknown;
        world_targets::LocalTarget target;native::BuildingState actual;
        if(!measured("resolve_created",[&]{return ordered_placement?world_targets::resolve_ordered_placement(binding,request,target,error):world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error);})||
           !measured("read_created",[&]{return scenery_kiss::read_action_prop(uid,actual,error);}))return action::Outcome::Unknown;
        if(!measured("construction_finish",[&]{return ordered_placement?developer_staff::construction::finish_ordered_placement(construction_before,binding,request,target,operation.construction_job,error):developer_staff::construction::finish_placement(construction_before,request.snapshot_uuid,
                request.canonical_record_key,uid,operation.construction_job,error);}))return action::Outcome::Unknown;
        operation.normal_scenery=target.normal_scenery;
        world_state::LocalBinding observed;
        if(!measured("bind_created",[&]{return world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error);}))return action::Outcome::Unknown;
        if(observed.state!=operation.state){error="native building state changed before ID binding";return action::Outcome::Unknown;}
        if(authority&&operation.state!=authority->object_after){error="native client building differs from Host result";return action::Outcome::Unknown;}
        change.after=operation.state;
        if(operation.clearance_after.local){
            std::vector<std::string> retired;std::vector<world_state::LocalBinding> created;
            if(!measured("clearance_finish",[&]{return ui_move_runtime::building_clearance::finish(binding,request,operation.clearance_before,operation.clearance_after,authority,error);})||
               !measured("clearance_publication",[&]{return ui_move_runtime::building_clearance::publication(operation.clearance_after,world_.origin(),retired,created,error);}))return action::Outcome::Unknown;
            created.push_back(observed);
            if(measured("clearance_commit",[&]{return world_.commit_scenery_stroke(world_.origin(),change.revision,request.action_uuid,retired,created,error);})!=world_state::Admission::New)return action::Outcome::Unknown;
        }else if(!request.dungeon_building&&measured("world_commit",[&]{return world_.commit(world_.origin(),change,observed,error);})!=world_state::Admission::New)return action::Outcome::Unknown;
        operation.construction_confirmed=true;
        return action::Outcome::Confirmed;
    }
    bool resolve_move_target(const action::Binding& binding,const action::Request& request,world_targets::LocalTarget& target,std::string& error){
        return action::tick_commands::authority::active()&&!request.dungeon_building?
            world_targets::resolve_ordered_move(binding,request,target,error):
            world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error);
    }
    action::Outcome perform_move(const action::Binding& binding,const action::Request& request,
                                 const action::Evidence* authority,std::string& error) {
        if(!dungeon_scope(request,error))return action::Outcome::RejectedNoEffect;
        if(!current(binding,request.snapshot_uuid,error))return action::Outcome::RejectedNoEffect;
        if(buildings_.contains(request.action_uuid)){error="native Move action already attempted; no replay";return action::Outcome::Unknown;}
        uint64_t revision=0;
        if(!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error))return action::Outcome::RejectedNoEffect;
        action::Ledger before;if(!read_ledger(before,error))return action::Outcome::RejectedNoEffect;
        world_targets::LocalTarget target;native::BuildingState actual;
        if(!resolve_move_target(binding,request,target,error)||
           !scenery_kiss::read_action_prop(target.uid,actual,error))return action::Outcome::RejectedNoEffect;
        world_state::LocalBinding observed;
        if(!world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error)||
           (!request.dungeon_building&&!world_.refresh_current(world_.origin(),request.canonical_record_key,observed,error)))return action::Outcome::RejectedNoEffect;
        const auto object_before=observed.state;
        if(authority&&(before!=authority->before||object_before!=authority->object_before)) {
            error="native Move Client before ledger/object differs from Host";return action::Outcome::RejectedNoEffect;
        }
        auto native_request=request;
        if(authority)native_request.building=authority->object_after;
        world_state::Change change{world_state::Kind::Move,revision,request.action_uuid,request.canonical_record_key,object_before,native_request.building};
        if(!request.dungeon_building&&world_.prepare(world_.origin(),change,error)!=world_state::Admission::New)return action::Outcome::RejectedNoEffect;
        auto& operation=buildings_.emplace(request.action_uuid,BuildOperation{request,binding,before,{},{},false,object_before}).first->second;
        if(!ui_move_runtime::move(native_request,operation.state,operation.receipt,error))
            return operation.receipt.value("attempted",false)?action::Outcome::Unknown:action::Outcome::RejectedNoEffect;
        if(!building_history_slice::remember_move(request.action_uuid,request.canonical_record_key,
                operation.receipt.at("undo_graph").get<uint64_t>(),error))return action::Outcome::Unknown;
        const auto uid=operation.receipt.at("native_uid").get<uint64_t>();
        if(uid!=target.uid){error="native Move changed local UID";return action::Outcome::Unknown;}
        if(action::tick_commands::authority::active()&&target.normal_building&&!request.dungeon_building){
            const auto immediate=operation.state;
            if(!ui_region_runtime::settle_building_move(binding,request,uid,immediate,operation.state,
                    operation.receipt["terrain_settlement"],error))return action::Outcome::Unknown;
        }
        action::Ledger after;
        if(!current(binding,request.snapshot_uuid,error)||!read_ledger(after,error)||after!=before||
           (authority&&(after!=authority->after||operation.state!=authority->object_after))) {
            if(error.empty())error="native Move ledger or authoritative state differs";return action::Outcome::Unknown;
        }
        if(!scenery_kiss::read_action_prop(uid,actual,error)||world_state::building_state(actual)!=operation.state) {
            if(error.empty())error="native Move readback changed before registry refresh";return action::Outcome::Unknown;
        }
        if(!world_targets::refresh_moved_building(request.snapshot_uuid,request.canonical_record_key,uid,error,request.dungeon_building?request.dungeon_scene:std::string{})||
           !resolve_move_target(binding,request,target,error)||
           !world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error))return action::Outcome::Unknown;
        change.after=operation.state;
        if(!request.dungeon_building&&world_.commit(world_.origin(),change,observed,error)!=world_state::Admission::New)return action::Outcome::Unknown;
        return action::Outcome::Confirmed;
    }
    action::Outcome perform_move_history(const action::Binding& binding,const action::Request& request,
                                         const action::Evidence* authority,std::string& error) {
        if(!dungeon_scope(request,error))return action::Outcome::RejectedNoEffect;
        if(!current(binding,request.snapshot_uuid,error))return action::Outcome::RejectedNoEffect;
        if(history_.contains(request.action_uuid)){
            error="shared Move history action already attempted; no replay";return action::Outcome::Unknown;
        }
        const auto found=buildings_.find(request.target_action_uuid);
        if(found==buildings_.end()){
            error="shared Move history original action missing";return action::Outcome::RejectedNoEffect;
        }
        const auto& source=found->second;
        if(source.request.action!=action::Action::MoveBuilding||source.request.action_uuid!=request.target_action_uuid||
           source.binding!=binding||source.request.snapshot_uuid!=request.snapshot_uuid||
           source.request.canonical_record_key!=request.canonical_record_key||!source.retired||
           !source.receipt.value("confirmed",false)||!source.object_before.alive||!source.state.alive||
           (request.action!=action::Action::UndoBuilding&&request.action!=action::Action::RedoBuilding)){
            error="shared Move history original action is not confirmed in this world";return action::Outcome::RejectedNoEffect;
        }
        const auto uid=source.receipt.at("native_uid").get<uint64_t>();
        const bool undo=request.action==action::Action::UndoBuilding;
        const auto& before_state=undo?source.state:source.object_before;
        const auto& after_state=undo?source.object_before:source.state;
        const auto controller=typed_action_runtime::status();
        if(!uid||!controller.value("pending",false)||controller.value("action_uuid",std::string{})!=request.action_uuid||
           !controller.contains("host_revision")){
            error="shared Move history lacks exact pending Controller request";return action::Outcome::RejectedNoEffect;
        }
        const auto revision=controller.at("host_revision").get<uint64_t>();
        action::Ledger before;
        world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
        if(!read_ledger(before,error)||
           !world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
           !scenery_kiss::read_action_prop(uid,actual,error))return action::Outcome::RejectedNoEffect;
        if(target.uid!=uid||target.normal_scenery!=source.normal_scenery||
           (request.dungeon_building?!world_targets::is_dungeon_building_target(target,request.dungeon_scene,error):
              (!target.normal_building&&!target.normal_scenery))||world_state::building_state(actual)!=before_state){
            error="shared Move history current native UID, family or transform differs";return action::Outcome::RejectedNoEffect;
        }
        if(!world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error)||
           (!request.dungeon_building&&!world_.refresh_current(world_.origin(),request.canonical_record_key,observed,error)))return action::Outcome::RejectedNoEffect;
        world_state::Change change{world_state::Kind::Move,revision,request.action_uuid,
            request.canonical_record_key,before_state,after_state};
        if(!request.dungeon_building&&world_.prepare(world_.origin(),change,error)!=world_state::Admission::New)return action::Outcome::RejectedNoEffect;
        if(authority&&(authority->before!=before||authority->after!=before||
                       authority->object_before!=before_state||authority->object_after!=after_state)){
            error="shared Move history Client full before/effect differs from Host";return action::Outcome::RejectedNoEffect;
        }
        auto& operation=history_.emplace(request.action_uuid,HistoryOperation{request,binding,before,{},
            before_state,after_state,uid,false}).first->second;
        const auto outcome=building_history_slice::perform(request.action,request.target_action_uuid,error);
        if(outcome!=action::Outcome::Confirmed)return outcome;
        if(action::tick_commands::authority::active()&&target.normal_building&&!request.dungeon_building){
            if(!scenery_kiss::read_action_prop(uid,actual,error))return action::Outcome::Unknown;
            action::BuildingState settled;json settlement;
            if(!ui_region_runtime::settle_building_move(binding,request,uid,world_state::building_state(actual),
                    settled,settlement,error))return action::Outcome::Unknown;
        }
        if(!read_ledger(operation.after,error)||!scenery_kiss::read_action_prop(uid,actual,error))return action::Outcome::Unknown;
        if(operation.after!=before||world_state::building_state(actual)!=after_state){
            error="shared Move history actual transform or full Ledger differs";return action::Outcome::Unknown;
        }
        if(!world_targets::refresh_moved_building(request.snapshot_uuid,request.canonical_record_key,uid,error,request.dungeon_building?request.dungeon_scene:std::string{})||
           !world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
           target.uid!=uid||target.normal_scenery!=source.normal_scenery||
           !world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error))return action::Outcome::Unknown;
        if(!request.dungeon_building&&world_.commit(world_.origin(),change,observed,error)!=world_state::Admission::New)return action::Outcome::Unknown;
        operation.confirmed=true;error.clear();return action::Outcome::Confirmed;
    }

    action::Outcome perform_selection_history(const action::Binding& binding,const action::Request& request,
                                           const action::Evidence* authority,std::string& error){
        uint64_t revision=0;
        action::SelectionMoveIntent intent;
        if(!ui_move_runtime::selection_move::history_intent(binding,request,intent,error))return action::Outcome::RejectedNoEffect;
        auto poses=request;poses.selection_move=std::move(intent);
        if(!action::valid_selection_move(poses.selection_move)){error="Selection Move complete intent invalid before shared preparation";return action::Outcome::RejectedNoEffect;}
        if(!current(binding,request.snapshot_uuid,error)||
           !ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error))return action::Outcome::RejectedNoEffect;
        std::vector<world_state::Change> changes;std::vector<uint64_t> uids;
        for(const auto& row:poses.selection_move.rows){
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,row.key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),row.key,target,actual,observed,error)||
               !world_.refresh_current(world_.origin(),row.key,observed,error))return action::Outcome::RejectedNoEffect;
            if(observed.state!=row.before){error="Selection Move shared before differs key="+row.key;return action::Outcome::RejectedNoEffect;}
            changes.push_back({world_state::Kind::Move,revision,request.action_uuid,row.key,row.before,row.after});uids.push_back(target.uid);
            if(world_.prepare(world_.origin(),changes.back(),error)!=world_state::Admission::New)return action::Outcome::RejectedNoEffect;
        }
        const auto outcome=ui_move_runtime::selection_move::perform_history(binding,request,authority,error);
        if(outcome!=action::Outcome::Confirmed)return outcome;
        action::Evidence selection_effect;
        if(!ui_move_runtime::selection_move::observe_history(binding,request,selection_effect,error)||!selection_effect.selection_move_after||
           selection_effect.selection_move_after->rows.size()!=changes.size()){if(error.empty())error="Selection history confirmed effect count differs";return action::Outcome::Unknown;}
        for(size_t i=0;i<changes.size();++i)changes[i].after=selection_effect.selection_move_after->rows[i];
        std::vector<world_state::LocalBinding> after;
        for(size_t i=0;i<changes.size();++i){
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,changes[i].object_key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),changes[i].object_key,target,actual,observed,error))return action::Outcome::Unknown;
            if(target.uid!=uids[i]){error="Selection Move shared actual full UID changed index="+std::to_string(i);return action::Outcome::Unknown;}
            after.push_back(std::move(observed));
        }
        return world_.commit_moves(world_.origin(),changes,after,error)==world_state::Admission::New?action::Outcome::Confirmed:action::Outcome::Unknown;
    }
    action::Outcome perform_selection_move(const action::Binding& binding,const action::Request& request,
                                           const action::Evidence* authority,std::string& error){
        uint64_t revision=0;
        if(!action::valid_selection_move(request.selection_move)){error="Selection Move complete intent invalid before shared preparation";return action::Outcome::RejectedNoEffect;}
        if(!current(binding,request.snapshot_uuid,error)||
           !ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error))return action::Outcome::RejectedNoEffect;
        std::vector<world_state::Change> changes;std::vector<uint64_t> uids;
        for(const auto& row:request.selection_move.rows){
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,row.key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),row.key,target,actual,observed,error)||
               !world_.refresh_current(world_.origin(),row.key,observed,error))return action::Outcome::RejectedNoEffect;
            if(observed.state!=row.before){error="Selection Move shared before differs key="+row.key;return action::Outcome::RejectedNoEffect;}
            changes.push_back({world_state::Kind::Move,revision,request.action_uuid,row.key,row.before,row.after});uids.push_back(target.uid);
            if(world_.prepare(world_.origin(),changes.back(),error)!=world_state::Admission::New)return action::Outcome::RejectedNoEffect;
        }
        const auto outcome=ui_move_runtime::selection_move::perform(binding,request,authority,error);
        if(outcome!=action::Outcome::Confirmed)return outcome;
        action::Evidence selection_effect;
        if(!ui_move_runtime::selection_move::observe(binding,request,selection_effect,error)||!selection_effect.selection_move_after||
           selection_effect.selection_move_after->rows.size()!=changes.size()){if(error.empty())error="Selection Move confirmed effect count differs";return action::Outcome::Unknown;}
        for(size_t i=0;i<changes.size();++i)changes[i].after=selection_effect.selection_move_after->rows[i];
        std::vector<world_state::LocalBinding> after;
        for(size_t i=0;i<changes.size();++i){
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,changes[i].object_key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),changes[i].object_key,target,actual,observed,error))return action::Outcome::Unknown;
            if(target.uid!=uids[i]){error="Selection Move shared actual full UID changed index="+std::to_string(i);return action::Outcome::Unknown;}
            after.push_back(std::move(observed));
        }
        return world_.commit_moves(world_.origin(),changes,after,error)==world_state::Admission::New?action::Outcome::Confirmed:action::Outcome::Unknown;
    }
    action::Outcome perform_group_object(const action::Binding& binding,const action::Request& request,const action::Evidence* authority,std::string& error){
        uint64_t revision=0;bool moving=false,restoring=false;std::vector<std::string> members;
        if(!current(binding,request.snapshot_uuid,error)||!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error)||
           !ui_move_runtime::group_object::targets(binding,request,moving,restoring,members,error))return action::Outcome::RejectedNoEffect;
        if(revision<=world_.revision()){error="Group transaction shared revision must advance once for its whole original graph";return action::Outcome::RejectedNoEffect;}
        const bool history=request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding;
        std::map<std::string,world_state::LocalBinding> before;
        for(const auto& key:members){
            if(restoring){if(world_.rows().contains(key)){error="Group restoration shared member key is already live key="+key;return action::Outcome::RejectedNoEffect;}continue;}
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||!target.normal_scenery||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error)||
               !world_.refresh_current(world_.origin(),key,observed,error))return action::Outcome::RejectedNoEffect;
            before.emplace(key,std::move(observed));
        }
        const auto result=history?ui_move_runtime::group_object::perform_history(binding,request,authority,error):ui_move_runtime::group_object::perform(binding,request,authority,error);
        if(result!=action::Outcome::Confirmed)return result;
        action::GroupObjectState native_before,native_after;
        if(!ui_move_runtime::group_object::publication(binding,request,native_before,native_after,error))return action::Outcome::Unknown;
        if(members.empty())return world_.retire_native_effects(world_.origin(),revision,request.action_uuid,{},error)?action::Outcome::Confirmed:action::Outcome::Unknown;
        std::vector<world_state::LocalBinding> after;std::vector<world_state::Change> changes;
        if(moving||restoring)for(const auto& key:members){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||!target.normal_scenery||!scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error))return action::Outcome::Unknown;
            if(moving){const auto prior=before.find(key);if(prior==before.end()||prior->second.local_uid!=observed.local_uid){error="Group moved member native full UID changed key="+key;return action::Outcome::Unknown;}
                if(prior->second.state!=observed.state){changes.push_back({world_state::Kind::Move,revision,request.action_uuid,key,prior->second.state,observed.state});after.push_back(std::move(observed));}}
            else after.push_back(std::move(observed));
        }
        if(moving){if(changes.empty())return world_.retire_native_effects(world_.origin(),revision,request.action_uuid,{},error)?action::Outcome::Confirmed:action::Outcome::Unknown;
            return world_.commit_moves(world_.origin(),changes,after,error)==world_state::Admission::New?action::Outcome::Confirmed:action::Outcome::Unknown;}
        const auto removed=restoring?std::vector<std::string>{}:members;
        const auto accepted=history?world_.commit_scenery_history(world_.origin(),revision,request.action_uuid,removed,after,error):
            world_.commit_scenery_stroke(world_.origin(),revision,request.action_uuid,removed,after,error);
        return accepted==world_state::Admission::New?action::Outcome::Confirmed:action::Outcome::Unknown;
    }
    action::Outcome perform_scenery_stroke(const action::Binding& binding,const action::Request& request,const action::Evidence* authority,std::string& error){
        uint64_t revision=0;
        if(!current(binding,request.snapshot_uuid,error)||!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error))return action::Outcome::RejectedNoEffect;
        if(revision<=world_.revision()){error="Scenery stroke shared revision must advance once for its complete graph";return action::Outcome::RejectedNoEffect;}
        const auto result=ui_move_runtime::scenery_stroke::perform(binding,request,authority,error);
        if(result!=action::Outcome::Confirmed)return result;
        action::SceneryStrokeEffect effect;if(!ui_move_runtime::scenery_stroke::publication(binding,request,effect,error))return action::Outcome::Unknown;
        std::vector<std::string> removed;for(const auto& row:effect.removed)removed.push_back(row.key);
        std::vector<world_state::LocalBinding> created;
        for(const auto& row:effect.created){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,row.key,target,error)||!target.normal_scenery||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),row.key,target,actual,observed,error))return action::Outcome::Unknown;
            created.push_back(std::move(observed));
        }
        return world_.commit_scenery_stroke(world_.origin(),revision,request.action_uuid,removed,created,error)==world_state::Admission::New?
            action::Outcome::Confirmed:action::Outcome::Unknown;
    }
    action::Outcome perform_duplicate(const action::Binding& binding,const action::Request& request,
                                      const action::Evidence* authority,std::string& error){
        uint64_t revision=0;
        if(!action::valid_duplicate(request.duplicate)||!current(binding,request.snapshot_uuid,error)||
           !ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error))return action::Outcome::RejectedNoEffect;
        if(revision<=world_.revision()){error="Duplicate shared revision must advance before native creation";return action::Outcome::RejectedNoEffect;}
        for(const auto& row:request.duplicate.rows)for(const auto& key:row.created_keys)
            if(world_.rows().contains(key)){error="Duplicate new shared key already exists key="+key;return action::Outcome::RejectedNoEffect;}
        const bool building=std::any_of(request.duplicate.rows.begin(),request.duplicate.rows.end(),
            [](const auto& row){return row.family==action::DuplicateFamily::Building;});
        developer_staff::construction::PlacementBefore construction_before;
        if(building){
            if(duplicate_construction_.contains(request.action_uuid)){error="Duplicate construction already attempted; no replay";return action::Outcome::Unknown;}
            if(!developer_staff::construction::capture_placement(construction_before,error))return action::Outcome::RejectedNoEffect;
            retire_absent_construction(construction_before);
            duplicate_construction_.emplace(request.action_uuid,DuplicateConstruction{request,binding});
        }
        const auto result=ui_move_runtime::duplicate_edit::perform(binding,request,authority,error);
        if(result!=action::Outcome::Confirmed)return result;
        std::vector<world_state::LocalBinding> created;std::map<uint64_t,std::string> construction_targets;
        for(const auto& row:request.duplicate.rows)for(const auto& key:row.created_keys){
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||
               !scenery_kiss::read_action_prop(target.uid,actual,error)||
               !world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error))return action::Outcome::Unknown;
            if(row.family==action::DuplicateFamily::Building){
                if(!target.normal_building||target.normal_scenery||!construction_targets.emplace(target.uid,key).second){
                    error="Duplicate construction created Building family/full UID differs or is duplicated";return action::Outcome::Unknown;}}
            created.push_back(std::move(observed));
        }
        if(building&&!developer_staff::construction::finish_duplicate(construction_before,request.snapshot_uuid,
            construction_targets,duplicate_construction_.at(request.action_uuid).jobs,error))return action::Outcome::Unknown;
        if(world_.commit_creates(world_.origin(),revision,request.action_uuid,created,error)!=world_state::Admission::New)return action::Outcome::Unknown;
        if(building)duplicate_construction_.at(request.action_uuid).confirmed=true;
        return action::Outcome::Confirmed;
    }
    action::Outcome perform_duplicate_history(const action::Binding& binding,const action::Request& request,const action::Evidence* authority,std::string& error){
        uint64_t revision=0;std::map<uint64_t,std::string> targets;
        if(!current(binding,request.snapshot_uuid,error)||!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error)||
           !ui_move_runtime::duplicate_edit::history_targets(binding,request,targets,error))return action::Outcome::RejectedNoEffect;
        if(revision<=world_.revision()){error="Duplicate history shared revision must advance once for complete graph";return action::Outcome::RejectedNoEffect;}
        const auto construction=duplicate_construction_.find(request.target_action_uuid);
        if(construction!=duplicate_construction_.end()){
            const auto& source=construction->second;
            if(!source.confirmed||source.binding!=binding||source.request.snapshot_uuid!=request.snapshot_uuid||
               source.request.action_uuid!=request.target_action_uuid){error="Duplicate history construction source is not current confirmed original";return action::Outcome::RejectedNoEffect;}
            for(const auto& job:source.jobs){const auto target=targets.find(job.building_uid);
                if(target==targets.end()||target->second!=job.building_key){error="Duplicate history construction original Building key/full UID differs";return action::Outcome::RejectedNoEffect;}}
        }
        const bool undo=request.action==action::Action::UndoBuilding;std::vector<std::string> removed;
        for(const auto& [uid,key]:targets){const auto row=world_.rows().find(key);
            if(row==world_.rows().end()||row->second.state.alive!=undo){error="Duplicate history shared target live/tombstone direction differs key="+key;return action::Outcome::RejectedNoEffect;}
            if(undo){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
                if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||target.uid!=uid||
                   !scenery_kiss::read_action_prop(uid,actual,error)||!world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error)||
                   !world_.refresh_current(world_.origin(),key,observed,error))return action::Outcome::RejectedNoEffect;
                removed.push_back(key);
            }else if(!world_targets::history_target_absent(request.snapshot_uuid,key,uid,error))return action::Outcome::RejectedNoEffect;
        }
        const auto result=ui_move_runtime::duplicate_edit::perform_history(binding,request,authority,error);
        if(result!=action::Outcome::Confirmed)return result;
        if(undo){
            if(!world_.retire_native_effects(world_.origin(),revision,request.action_uuid,removed,error))return action::Outcome::Unknown;
            if(construction!=duplicate_construction_.end())construction->second.restored=false;
            return action::Outcome::Confirmed;
        }
        std::vector<world_state::LocalBinding> restored;
        for(const auto& [uid,key]:targets){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||target.uid!=uid||
               !scenery_kiss::read_action_prop(uid,actual,error)||!world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error))return action::Outcome::Unknown;
            restored.push_back(std::move(observed));
        }
        if(!world_.restore_native_buildings(world_.origin(),revision,request.action_uuid,restored,error))return action::Outcome::Unknown;
        if(construction!=duplicate_construction_.end())construction->second.restored=true;
        return action::Outcome::Confirmed;
    }
    action::Outcome perform_modular(const action::Binding& binding,const action::Request& request,const action::Evidence* authority,std::string& error){
        uint64_t revision=0;std::vector<std::string> targets;
        if(!current(binding,request.snapshot_uuid,error)||!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error)||!ui_move_runtime::modular::targets(binding,request,targets,error))return action::Outcome::RejectedNoEffect;
        if(revision<=world_.revision()){error="Modular shared revision must advance once for the complete original graph";return action::Outcome::RejectedNoEffect;}
        for(const auto& key:targets){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,key,target,error)||(!target.normal_building&&!target.normal_scenery&&!world_targets::is_modular_target(target,error))||!scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),key,target,actual,observed,error)||!world_.refresh_current(world_.origin(),key,observed,error))return action::Outcome::RejectedNoEffect;}
        const bool prefab=request.action==action::Action::EditModularBuilding&&request.modular.mode==0;
        const bool history=request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding;
        auto construction=modular_construction_.find(history?request.target_action_uuid:request.action_uuid);
        if(prefab&&construction!=modular_construction_.end()){error="Modular construction already attempted; no replay";return action::Outcome::Unknown;}
        if(history&&construction!=modular_construction_.end()){
            const auto& source=construction->second;
            if(!source.confirmed||source.binding!=binding||source.request.snapshot_uuid!=request.snapshot_uuid||source.request.action_uuid!=request.target_action_uuid||source.request.action!=action::Action::EditModularBuilding||source.request.modular.mode!=0){error="Modular history construction source is not current confirmed Prefab";return action::Outcome::RejectedNoEffect;}
            for(const auto& job:source.jobs)if(request.action==action::Action::UndoBuilding){world_targets::LocalTarget target;
                if(job.building_key!="action:"+request.target_action_uuid||!world_targets::resolve_record_target(request.snapshot_uuid,job.building_key,target,error)||target.uid!=job.building_uid){if(error.empty())error="Modular history original construction key/full UID differs";return action::Outcome::RejectedNoEffect;}}
        }
        developer_staff::construction::PlacementBefore construction_before;
        if(prefab){if(!developer_staff::construction::capture_placement(construction_before,error))return action::Outcome::RejectedNoEffect;
            retire_absent_construction(construction_before);construction=modular_construction_.emplace(request.action_uuid,DuplicateConstruction{request,binding}).first;}
        const auto result=ui_move_runtime::modular::perform(binding,request,authority,error);if(result!=action::Outcome::Confirmed)return result;
        action::ModularEffect effect;if(!ui_move_runtime::modular::publication(binding,request,effect,error))return action::Outcome::Unknown;
        std::vector<std::string> removed;for(const auto& row:effect.removed)removed.push_back(row.key);std::vector<world_state::LocalBinding> created;
        for(const auto& row:effect.created){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,row.key,target,error)||(!target.normal_building&&!target.normal_scenery&&!world_targets::is_modular_target(target,error))||!scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),row.key,target,actual,observed,error))return action::Outcome::Unknown;created.push_back(std::move(observed));}
        if(prefab){
            const auto key="action:"+request.action_uuid;
            if(effect.created.size()!=1||effect.created[0].family!=action::DuplicateFamily::Building||effect.created[0].key!=key||created.size()!=1||created[0].object_key!=key){error="Modular construction lacks its exact original Prefab birth";return action::Outcome::Unknown;}
            developer_staff::construction::LocalJob job;if(!developer_staff::construction::finish_placement(construction_before,request.snapshot_uuid,key,created[0].local_uid,job,error))return action::Outcome::Unknown;
            if(job.job)construction->second.jobs.push_back(std::move(job));
        }
        if(history&&construction!=modular_construction_.end())for(const auto& job:construction->second.jobs){
            const bool undo=request.action==action::Action::UndoBuilding;
            const bool matched=undo?std::count(removed.begin(),removed.end(),job.building_key)==1:
                std::count_if(created.begin(),created.end(),[&](const auto& row){return row.object_key==job.building_key&&row.local_uid==job.building_uid;})==1;
            if(!matched){error="Modular history construction original Building key/full UID is absent from effect";return action::Outcome::Unknown;}
        }
        if(!removed.empty()||!created.empty()){const auto admitted=history?world_.commit_scenery_history(world_.origin(),revision,request.action_uuid,removed,created,error):world_.commit_scenery_stroke(world_.origin(),revision,request.action_uuid,removed,created,error);
            if(admitted!=world_state::Admission::New)return action::Outcome::Unknown;
            if(construction!=modular_construction_.end()){if(prefab)construction->second.confirmed=true;else if(history)construction->second.restored=request.action==action::Action::RedoBuilding;}
            return action::Outcome::Confirmed;}
        for(const auto& pair:effect.changed)if(pair[1].family==action::DuplicateFamily::Building){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;const auto prior=world_.rows().find(pair[1].key);
            if(prior==world_.rows().end()||!world_targets::resolve_record_target(request.snapshot_uuid,pair[1].key,target,error)||(!target.normal_building&&!world_targets::is_modular_target(target,error))||!scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),pair[1].key,target,actual,observed,error))return action::Outcome::Unknown;
            if(prior->second.state!=observed.state){const world_state::Change change{world_state::Kind::Move,revision,request.action_uuid,pair[1].key,prior->second.state,observed.state};return world_.commit(world_.origin(),change,observed,error)==world_state::Admission::New?action::Outcome::Confirmed:action::Outcome::Unknown;}}
        return world_.retire_native_effects(world_.origin(),revision,request.action_uuid,{},error)?action::Outcome::Confirmed:action::Outcome::Unknown;
    }
    action::Outcome perform_building_history(const action::Binding& binding,const action::Request& request,
                                             const action::Evidence* authority,std::string& error) {
        if(!dungeon_scope(request,error))return action::Outcome::RejectedNoEffect;
        if(!current(binding,request.snapshot_uuid,error))return action::Outcome::RejectedNoEffect;
        if(request.canonical_record_key=="modular:"+request.target_action_uuid)return perform_modular(binding,request,authority,error);
        if(request.canonical_record_key=="group-object:"+request.target_action_uuid)return perform_group_object(binding,request,authority,error);
        if(request.canonical_record_key=="scenery-stroke:"+request.target_action_uuid){
            uint64_t revision=0;std::map<uint64_t,std::string> targets;
            if(!ui_move_runtime::contract::pending(typed_action_runtime::status(),request,revision,error)||
               !ui_move_runtime::scenery_stroke::history_targets(binding,request,targets,error))return action::Outcome::RejectedNoEffect;
            if(revision<=world_.revision()){error="Scenery history shared revision must advance once for its complete graph";return action::Outcome::RejectedNoEffect;}
            const auto result=ui_move_runtime::scenery_stroke::perform_history(binding,request,authority,error);
            if(result!=action::Outcome::Confirmed)return result;
            action::SceneryStrokeEffect effect;if(!ui_move_runtime::scenery_stroke::history_publication(binding,request,effect,error))return action::Outcome::Unknown;
            std::vector<std::string> removed;for(const auto& row:effect.removed)removed.push_back(row.key);
            std::vector<world_state::LocalBinding> restored;
            for(const auto& row:effect.created){world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
                if(!world_targets::resolve_record_target(request.snapshot_uuid,row.key,target,error)||!target.normal_scenery||
                   !scenery_kiss::read_action_prop(target.uid,actual,error)||!world_state::bind_root_readback(world_.origin(),row.key,target,actual,observed,error))return action::Outcome::Unknown;
                restored.push_back(std::move(observed));
            }
            return world_.commit_scenery_history(world_.origin(),revision,request.action_uuid,removed,restored,error)==world_state::Admission::New?
                action::Outcome::Confirmed:action::Outcome::Unknown;
        }
        if(request.canonical_record_key=="duplicate:"+request.target_action_uuid)return perform_duplicate_history(binding,request,authority,error);
        if(request.canonical_record_key=="groups:"+request.target_action_uuid)return ui_move_runtime::group_edit::perform_history(binding,request,authority,error);
        if(request.action!=action::Action::UndoBuilding&&request.action!=action::Action::RedoBuilding) {
            error="building history direction invalid";return action::Outcome::RejectedNoEffect;
        }
        if(request.canonical_record_key=="selection:"+request.target_action_uuid)
            return perform_selection_history(binding,request,authority,error);
        const auto moved=buildings_.find(request.target_action_uuid);
        if(moved!=buildings_.end()&&moved->second.request.action==action::Action::MoveBuilding)
            return perform_move_history(binding,request,authority,error);
        if(history_.contains(request.action_uuid)) {
            error="building history action already attempted; no replay";return action::Outcome::Unknown;
        }
        action::BuildingState* source_state=nullptr;uint64_t uid=0;int32_t amount=0;bool source_remove=false,source_scenery=false,source_scene_scenery=false;
        const auto placed=buildings_.find(request.target_action_uuid);
        const auto removed=operations_.find(request.target_action_uuid);
        if(placed!=buildings_.end()&&removed!=operations_.end()) {
            error="building history target mutation is ambiguous";return action::Outcome::RejectedNoEffect;
        }
        if(placed!=buildings_.end()) {
            auto& source=placed->second;
            if(source.request.action!=action::Action::PlaceBuilding||source.request.action_uuid!=request.target_action_uuid||source.binding!=binding||
               source.request.snapshot_uuid!=request.snapshot_uuid||source.request.canonical_record_key!=request.canonical_record_key||
               !source.receipt.value("confirmed",false)||!source.retired) {
                error="prop history target has no confirmed current normal placement";return action::Outcome::RejectedNoEffect;
            }
            source_state=&source.state;uid=source.receipt.at("native_uid").get<uint64_t>();amount=source.receipt.at("cost").get<int32_t>();source_scenery=source.normal_scenery;
        } else if(removed!=operations_.end()) {
            auto& source=removed->second;
            if(source.request.action!=action::Action::RemoveSnapshotBuilding||source.request.action_uuid!=request.target_action_uuid||source.binding!=binding||
               source.request.snapshot_uuid!=request.snapshot_uuid||source.request.canonical_record_key!=request.canonical_record_key||
               !source.history_ready||!source.removal.value("confirmed",false)||
               !source.retirement.value("confirmed",false)) {
                error="prop history target has no confirmed retired normal removal";return action::Outcome::RejectedNoEffect;
            }
            source_remove=true;source_scene_scenery=source.scene_scenery;source_state=&source.object_before;uid=source.local_uid;amount=source.refund;source_scenery=source.normal_scenery;
        } else {
            error="building history target confirmed mutation missing";return action::Outcome::RejectedNoEffect;
        }
        if(!uid||amount<0||!source_state->alive){error="building history original UID/amount/state invalid";return action::Outcome::RejectedNoEffect;}
        const bool clearance=placed!=buildings_.end()&&bool(placed->second.clearance_after.local);
        const bool destroying=(request.action==action::Action::UndoBuilding)!=source_remove;
        auto alive=*source_state;auto dead=alive;dead.alive=false;
        const auto row=world_.rows().find(request.canonical_record_key);
        if(!source_scene_scenery&&(row==world_.rows().end()||row->second.state!=(destroying?alive:dead))) {
            error="building history target full shared state differs";return action::Outcome::RejectedNoEffect;
        }
        const auto controller=typed_action_runtime::status();
        if(!controller.value("pending",false)||controller.value("action_uuid",std::string{})!=request.action_uuid||
           !controller.contains("host_revision")) {
            error="building history lacks exact pending Controller request";return action::Outcome::RejectedNoEffect;
        }
        const auto revision=controller.at("host_revision").get<uint64_t>();
        if(revision<=world_.revision()){error="building history shared revision stale";return action::Outcome::RejectedNoEffect;}
        action::Ledger before;if(!read_ledger(before,error))return action::Outcome::RejectedNoEffect;
        if(destroying) {
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding settled;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
               !scenery_kiss::read_action_prop(uid,actual,error))return action::Outcome::RejectedNoEffect;
            if(target.uid!=uid||target.normal_scenery!=source_scenery||
               (request.dungeon_building?!world_targets::is_dungeon_building_target(target,request.dungeon_scene,error):target.normal_building==source_scenery)){error="prop history destructive target UID/family differs";return action::Outcome::RejectedNoEffect;}
            if(!world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,settled,error)||
               (!source_scene_scenery&&!world_.refresh_current(world_.origin(),request.canonical_record_key,settled,error)))return action::Outcome::RejectedNoEffect;
            alive=settled.state;dead=alive;dead.alive=false;*source_state=alive;
        } else if(!world_targets::history_target_absent(request.snapshot_uuid,request.canonical_record_key,uid,error))
            return action::Outcome::RejectedNoEffect;
        action::Ledger expected;
        if(!building_history_slice::cash_effect(before,destroying?amount:-amount,expected,error))return action::Outcome::RejectedNoEffect;
        if(authority&&(authority->before!=before||authority->object_before!=(destroying?alive:dead)||
                       authority->object_after!=(destroying?dead:alive)||authority->after!=expected)) {
            error="building history Client before/effect/full Ledger differs from Host";return action::Outcome::RejectedNoEffect;
        }
        ui_move_runtime::building_clearance::Snapshot clearance_before;
        if(clearance&&!ui_move_runtime::building_clearance::prepare_history(binding,request,placed->second.clearance_after,clearance_before,error,authority))return action::Outcome::RejectedNoEffect;
        if(clearance){std::vector<world_state::LocalBinding> current_scenery;
            if(!ui_move_runtime::building_clearance::current_bindings(clearance_before,world_.origin(),current_scenery,error))return action::Outcome::RejectedNoEffect;
            for(const auto& scenery_binding:current_scenery)if(!world_.refresh_current(world_.origin(),scenery_binding.object_key,scenery_binding,error))return action::Outcome::RejectedNoEffect;}
        auto& operation=history_.emplace(request.action_uuid,HistoryOperation{request,binding,before,{},
            destroying?alive:dead,destroying?dead:alive,uid,false}).first->second;operation.scene_scenery=source_scene_scenery;operation.clearance_before=std::move(clearance_before);
        const auto outcome=building_history_slice::perform(request.action,request.target_action_uuid,error);
        if(outcome!=action::Outcome::Confirmed)return outcome;
        if(!read_ledger(operation.after,error))return action::Outcome::Unknown;
        if(operation.after!=expected){error="building history actual full Ledger differs from original cash inverse";return action::Outcome::Unknown;}
        if(clearance){
            uintptr_t inverse=0;
            const auto opposite=request.action==action::Action::UndoBuilding?action::Action::RedoBuilding:action::Action::UndoBuilding;
            if(!building_history_slice::graph_for(opposite,request.target_action_uuid,inverse,error)||
               !ui_move_runtime::building_clearance::settle(binding,request,operation.clearance_before,&placed->second.clearance_after,uid,inverse,operation.clearance_after,error))return action::Outcome::Unknown;
        }
        if(destroying) {
            if(!world_targets::retire_undone_building(request.snapshot_uuid,request.canonical_record_key,uid,error)||
               (!clearance&&!request.dungeon_building&&!source_scene_scenery&&!world_.retire_native_effects(world_.origin(),revision,request.action_uuid,{request.canonical_record_key},error)))return action::Outcome::Unknown;
        } else {
            if(!(request.dungeon_building?
                world_targets::restore_redone_dungeon_building(request.snapshot_uuid,request.canonical_record_key,uid,request.dungeon_scene,error):
                world_targets::restore_redone_building(request.snapshot_uuid,request.canonical_record_key,uid,error)))return action::Outcome::Unknown;
            world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
            if(!world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
                target.uid!=uid||target.normal_scenery!=source_scenery||
               (request.dungeon_building?!world_targets::is_dungeon_building_target(target,request.dungeon_scene,error):target.normal_building==source_scenery)||
               !scenery_kiss::read_action_prop(uid,actual,error)||
               world_state::building_state(actual)!=alive||
               !world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error)||
               (!clearance&&!request.dungeon_building&&!source_scene_scenery&&!world_.restore_native_building_key(world_.origin(),revision,request.action_uuid,request.canonical_record_key,observed,error))) {
                if(error.empty())error="building history restored native UID/family/full state differs";return action::Outcome::Unknown;
            }
        }
        if(clearance){
            std::vector<std::string> retired;std::vector<world_state::LocalBinding> restored;
            if(!ui_move_runtime::building_clearance::finish(binding,request,operation.clearance_before,operation.clearance_after,authority,error)||
               !ui_move_runtime::building_clearance::publication(operation.clearance_after,world_.origin(),retired,restored,error))return action::Outcome::Unknown;
            if(destroying)retired.push_back(request.canonical_record_key);
            else{world_targets::LocalTarget target;native::BuildingState actual;world_state::LocalBinding observed;
                if(!world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
                   !scenery_kiss::read_action_prop(uid,actual,error)||!world_state::bind_root_readback(world_.origin(),request.canonical_record_key,target,actual,observed,error))return action::Outcome::Unknown;
                restored.push_back(std::move(observed));}
            if(world_.commit_scenery_history(world_.origin(),revision,request.action_uuid,retired,restored,error)!=world_state::Admission::New)return action::Outcome::Unknown;
        }
        operation.confirmed=true;error.clear();return action::Outcome::Confirmed;
    }
    #include "dungeon_building_engine.inc"
    bool authorize_ui_replay(const action_session::ui_capture::Replay& replay,const action::Context& context,
        const action::Status& controller,std::string& error)override {
        if(!active_ui_replay_||replay.purpose!=active_ui_replay_->purpose||replay.intent.action_uuid!=active_ui_replay_->intent.action_uuid||
           replay.intent.snapshot_uuid!=active_ui_replay_->intent.snapshot_uuid||replay.intent.canonical_record_key!=active_ui_replay_->intent.canonical_record_key||
           replay.binding!=active_ui_replay_->binding) {error="typed UI replay has no exact active private bridge scope";return false;}
        const auto operation=operations_.find(replay.intent.action_uuid);
        if(operation==operations_.end()||!controller.started||controller.locked||!controller.pending||controller.action_uuid!=replay.intent.action_uuid||
           context.snapshot_uuid!=replay.intent.snapshot_uuid||!current(operation->second.binding,replay.intent.snapshot_uuid,error)||
           operation->second.request.snapshot_uuid!=replay.intent.snapshot_uuid||operation->second.request.canonical_record_key!=replay.intent.canonical_record_key||
           operation->second.binding.native_epoch!=replay.binding.native_epoch||operation->second.binding.native_generation!=replay.binding.native_generation) {
            if(error.empty())error="typed UI replay actual Controller/request/world authority differs";return false;
        }
        if(replay.purpose==action_session::ui_capture::ReplayPurpose::OrderedExecution) {
            if(active_host_evidence_||!action::tick_commands::authority::matches(context,operation->second.binding,operation->second.request,error)) {
                if(error.empty())error="typed UI ordered replay lacks current consumed command authority";return false;
            }
        } else if(replay.purpose==action_session::ui_capture::ReplayPurpose::HostExecution) {
            if(context.role!=action::Role::Host||context.local_peer!=context.host_peer||active_host_evidence_) {
                error="typed UI replay HostExecution is outside actual Host execute callback";return false;
            }
        } else if(replay.purpose==action_session::ui_capture::ReplayPurpose::ConfirmedHostApplication) {
            if(context.role!=action::Role::Client||context.local_peer==context.host_peer||!active_host_evidence_||
               active_host_evidence_->before!=operation->second.before) {
                error="typed UI replay application lacks actual Client HostResult evidence";return false;
            }
        } else {error="typed UI replay purpose invalid";return false;}
        return true;
    }
    action::Outcome execute_remove(const action::Binding& binding,const action::Request& request,std::string& error){
        return perform_remove(binding,request,action::tick_commands::authority::active()?
            action_session::ui_capture::ReplayPurpose::OrderedExecution:action_session::ui_capture::ReplayPurpose::HostExecution,nullptr,error);
    }
    action::Outcome apply_remove(const action::Binding& binding,const action::Request& request,const action::Evidence& host,std::string& error){
        action::Ledger before;
        if(!ledger(binding,before,error)||before!=host.before){if(error.empty())error="typed client before ledger differs from authority";return action::Outcome::RejectedNoEffect;}
        const auto outcome=perform_remove(binding,request,action_session::ui_capture::ReplayPurpose::ConfirmedHostApplication,&host,error);
        if(outcome!=action::Outcome::Confirmed)return outcome;
        action::Ledger after;
        if(!ledger(binding,after,error)||after!=host.after){if(error.empty())error="typed client after ledger differs from authority";return action::Outcome::Unknown;}
        return outcome;
    }
    bool observe_remove(const action::Binding& binding,const action::Request& request,action::Evidence& out,std::string& error){
        if(!current(binding,request.snapshot_uuid,error))return false;
        const auto found=operations_.find(request.action_uuid);
        if(found==operations_.end()||found->second.request!=request||found->second.binding!=binding) {
            error="typed native observation has no exact retained operation";return false;
        }
        const auto& operation=found->second;
        if(operation.removal.value("confirmed",false)!=true||!operation.removal.contains("result")) {
            error="typed native observation removal was not confirmed";return false;
        }
        const auto& result=operation.removal.at("result");
        if(result.value("unknown_locked",true)||!result.value("confirmed",false)||!result.value("attempted",false)||!result.value("returned",false)) {
            error="typed native observation removal is partial or Unknown";return false;
        }
        out={};out.before=operation.before;if(!read_ledger(out.after,error))return false;
        if(operation.object_before.alive) {
            out.object_before=operation.object_before;out.object_after=operation.object_before;out.object_after.alive=false;
        }
        out.target_retired=result.at("target_retired").get<bool>();out.undo_confirmed=result.at("undo_confirmed").get<bool>();
        out.selection_confirmed=result.at("selection_confirmed").get<bool>();
        if(!operation.retirement.empty()) {
            out.retirement_confirmed=operation.retirement.value("confirmed",false)&&
                operation.retirement.at("result").value("retirement_confirmed",false)&&
                operation.retirement.at("effects").value("confirmed",false)&&
                !operation.retirement.at("effects").value("unknown",true);
        }
        return true;
    }
    bool observe_action_base(const action::Binding& binding,const action::Request& request,action::Evidence& out,std::string& error) {
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="group-object:"+request.target_action_uuid)
            return ui_move_runtime::group_object::observe_history(binding,request,out,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="scenery-stroke:"+request.target_action_uuid)
            return ui_move_runtime::scenery_stroke::observe_history(binding,request,out,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="duplicate:"+request.target_action_uuid)
            return ui_move_runtime::duplicate_edit::observe_history(binding,request,out,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="groups:"+request.target_action_uuid)
            return ui_move_runtime::group_edit::observe_history(binding,request,out,error);
        if(request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding) {
            if(request.canonical_record_key=="selection:"+request.target_action_uuid)
                return current(binding,request.snapshot_uuid,error)&&ui_move_runtime::selection_move::observe_history(binding,request,out,error);
            if(!current(binding,request.snapshot_uuid,error))return false;
            if(request.canonical_record_key=="modular:"+request.target_action_uuid)return ui_move_runtime::modular::observe(binding,request,out,error);
            const auto found=history_.find(request.action_uuid);
            if(found==history_.end()||found->second.request!=request||found->second.binding!=binding||
               !found->second.confirmed) {error="building history matching native receipt absent";return false;}
            const auto& operation=found->second;
            action::Ledger actual;
            if(!read_ledger(actual,error)||actual!=operation.after) {
                if(error.empty())error="building history actual ledger changed";return false;
            }
            const auto row=world_.rows().find(request.canonical_record_key);
            if(!operation.scene_scenery&&(row==world_.rows().end()||row->second.state!=operation.object_after)) {
                error="building history shared object state changed";return false;
            }
            if(operation.object_after.alive) {
                world_targets::LocalTarget target;native::BuildingState native_state;
                if(!world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error)||
                   target.uid!=operation.uid||!scenery_kiss::read_action_prop(target.uid,native_state,error)||
                   world_state::building_state(native_state)!=operation.object_after)return false;
            }
            out={};out.before=operation.before;out.after=operation.after;
            out.object_before=operation.object_before;out.object_after=operation.object_after;
            if(!operation.object_after.alive&&!world_targets::history_target_absent(request.snapshot_uuid,request.canonical_record_key,operation.uid,error))return false;
            if(operation.clearance_after.local){action::SceneryStrokeEffect effect;
                if(!ui_move_runtime::building_clearance::observe(binding,request,operation.clearance_after,effect,error))return false;
                out.building_clearance=std::move(effect);}
            out.undo_confirmed=true;out.target_retired=!operation.object_after.alive;
            out.retirement_confirmed=operation.retired;return true;
        }
        if(request.action==action::Action::MoveSelection)return ui_move_runtime::selection_move::observe(binding,request,out,error);
        if(request.action==action::Action::DuplicateSelection)return ui_move_runtime::duplicate_edit::observe(binding,request,out,error);
        if(request.action==action::Action::MoveGroup||request.action==action::Action::RemoveGroup)return ui_move_runtime::group_object::observe(binding,request,out,error);
        if(request.action==action::Action::SceneryBrushStroke||request.action==action::Action::SceneryEraseStroke)return ui_move_runtime::scenery_stroke::observe(binding,request,out,error);
        if(request.action==action::Action::EditGroup)return ui_move_runtime::group_edit::observe(binding,request,out,error);
        if(request.action==action::Action::EditModularBuilding)return ui_move_runtime::modular::observe(binding,request,out,error);
        if(request.action==action::Action::RemoveSnapshotBuilding)return observe_remove(binding,request,out,error);
        if(request.action!=action::Action::PlaceBuilding&&request.action!=action::Action::MoveBuilding){error="native action observation unsupported";return false;}
        if(!current(binding,request.snapshot_uuid,error))return false;
        const auto found=buildings_.find(request.action_uuid);
        if(found==buildings_.end()||found->second.request!=request||found->second.binding!=binding||!found->second.receipt.value("confirmed",false)) {
            error="native building observation has no matching confirmed action";return false;
        }
        const auto& operation=found->second;
        world_targets::LocalTarget target;native::BuildingState actual;
        if(!(request.action==action::Action::MoveBuilding?resolve_move_target(binding,request,target,error):world_targets::resolve_record_target(request.snapshot_uuid,request.canonical_record_key,target,error))||
           !scenery_kiss::read_action_prop(target.uid,actual,error)||world_state::building_state(actual)!=operation.state) {
            if(error.empty())error="native building observation differs from confirmed state";return false;
        }
        out={};out.before=operation.before;if(!read_ledger(out.after,error))return false;
        out.object_before=operation.object_before;out.object_after=operation.state;out.undo_confirmed=operation.receipt.value("undo_confirmed",false);
        if(operation.clearance_after.local){bool ordered_empty=false;
            if(!ui_move_runtime::building_clearance::observe_ordered(binding,request,operation.clearance_after,ordered_empty,error))return false;
            if(!ordered_empty){action::SceneryStrokeEffect effect;
                if(!ui_move_runtime::building_clearance::observe(binding,request,operation.clearance_after,effect,error))return false;
                out.building_clearance=std::move(effect);}}
        if(request.action==action::Action::MoveBuilding) {
            if(target.uid!=operation.receipt.at("native_uid").get<uint64_t>()){error="native Move observation local UID changed";return false;}
            out.selection_confirmed=operation.receipt.value("selection_confirmed",false);
        }
        out.retirement_confirmed=operation.retired;return true;
    }
    bool retire_base(const action::Binding& binding,const action::Request& request,std::string& error) {
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&
           request.canonical_record_key=="selection:"+request.target_action_uuid)
            return current(binding,request.snapshot_uuid,error)&&ui_move_runtime::selection_move::retire_history(binding,request,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="group-object:"+request.target_action_uuid)
            return ui_move_runtime::group_object::retire_history(binding,request,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="scenery-stroke:"+request.target_action_uuid)
            return ui_move_runtime::scenery_stroke::retire_history(binding,request,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="duplicate:"+request.target_action_uuid)
            return ui_move_runtime::duplicate_edit::retire_history(binding,request,error);
        if((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="groups:"+request.target_action_uuid)
            return ui_move_runtime::group_edit::retire_history(binding,request,error);
        if(request.action==action::Action::MoveSelection)return ui_move_runtime::selection_move::retire(binding,request,error);
        if(request.action==action::Action::DuplicateSelection)return ui_move_runtime::duplicate_edit::retire(binding,request,error);
        if(request.action==action::Action::MoveGroup||request.action==action::Action::RemoveGroup)return ui_move_runtime::group_object::retire(binding,request,error);
        if(request.action==action::Action::SceneryBrushStroke||request.action==action::Action::SceneryEraseStroke)return ui_move_runtime::scenery_stroke::retire(binding,request,error);
        if(request.action==action::Action::EditGroup)return ui_move_runtime::group_edit::retire(binding,request,error);
        if(request.action==action::Action::EditModularBuilding||((request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding)&&request.canonical_record_key=="modular:"+request.target_action_uuid))return ui_move_runtime::modular::retire(binding,request,error);
        if(request.action==action::Action::UndoBuilding||request.action==action::Action::RedoBuilding) {
            if(!current(binding,request.snapshot_uuid,error))return false;
            const auto found=history_.find(request.action_uuid);
            if(found==history_.end()||found->second.request!=request||found->second.binding!=binding||
               !found->second.confirmed||found->second.retired) {
                error="building history retirement lacks exact confirmed receipt";return false;
            }
            found->second.retired=true;return true;
        }
        if(!current(binding,request.snapshot_uuid,error))return false;
        if(request.action==action::Action::MoveBuilding) {
            const auto found=buildings_.find(request.action_uuid);
            if(found==buildings_.end()||found->second.request!=request||found->second.binding!=binding||
               !found->second.receipt.value("confirmed",false)||!found->second.receipt.value("cleanup_confirmed",false)||
               found->second.receipt.value("exception",uint32_t(1))||found->second.receipt.value("cleanup_exception",uint32_t(1))) {
                error="native Move retirement requires measured inverse Undo and original cleanup";return false;
            }
            found->second.retired=true;return true;
        }
        if(request.action==action::Action::PlaceBuilding) {
            const auto found=buildings_.find(request.action_uuid);
            if(found==buildings_.end()||found->second.request!=request||found->second.binding!=binding||
               !found->second.receipt.value("confirmed",false)||!scenery_kiss::place_cleanup(found->second.receipt,found->second.normal_scenery,error)) {
                if(error.empty())error="native building bookkeeping requires confirmed original cleanup";return false;
            }
            found->second.retired=true;return true;
        }
        const auto found=operations_.find(request.action_uuid);
        if(found==operations_.end()||found->second.request!=request||found->second.binding!=binding) {
            error="typed native retirement has no exact retained operation";return false;
        }
        if(!found->second.retirement.empty()){error="typed native retirement already attempted; no replay";return false;}
        if(!world_targets::retire(json{{"token",request.action_uuid}},found->second.retirement,error))return false;
        if(found->second.object_before.alive) {
            auto after=found->second.object_before;after.alive=false;
            const auto controller=typed_action_runtime::status();
            if(!controller.value("pending",false)||controller.value("action_uuid",std::string{})!=request.action_uuid) {
                error="shared removal commit has no current Controller request";return false;
            }
            world_state::Change change{world_state::Kind::Remove,controller.at("host_revision").get<uint64_t>(),
                request.action_uuid,request.canonical_record_key,found->second.object_before,after};
            world_state::LocalBinding observed{world_.origin(),request.canonical_record_key,found->second.local_uid,after};
            if(!request.dungeon_building&&!found->second.scene_scenery&&world_.commit(world_.origin(),change,observed,error)!=world_state::Admission::New)return false;
            {
                action::Ledger after_ledger,expected;if(!read_ledger(after_ledger,error))return false;
                const int64_t refund=int64_t(after_ledger.cash)-found->second.before.cash;
                if(refund<0||refund>INT32_MAX){error="building history Remove refund outside native int32 domain";return false;}
                if(!building_history_slice::cash_effect(found->second.before,int32_t(refund),expected,error)||expected!=after_ledger) {
                    if(error.empty())error="building history Remove refund full Ledger/category differs";return false;
                }
                uintptr_t graph=0;
                if(!world_targets::confirmed_remove_graph(request.action_uuid,request.snapshot_uuid,request.canonical_record_key,
                    found->second.local_uid,graph,error)||!building_history_slice::remember_remove(request.action_uuid,request.canonical_record_key,graph,error))return false;
                found->second.refund=int32_t(refund);found->second.history_ready=true;
            }
        }
        return true;
    }
};
}
std::unique_ptr<Engine> make(Services& services) {return std::make_unique<Store>(services);}
}
