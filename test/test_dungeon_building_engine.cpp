#include "dungeon_building_fixture.h"
#include "multiplayer_world/world_state.h"
#include "ui_remove/ui_capture.h"
#include "typed_action/ordered_building_family.h"
#include "typed_action/retained_operations.h"
#include <iostream>
#include <map>
#include <memory>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
namespace action=mt2mp::action_session;
namespace world_state=mt2mp::world_state;
namespace fixture {
namespace dto=dungeon_building_fixture;
unsigned checks=0;
void need(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}
std::string fail_at;
std::vector<std::string> calls;
unsigned originals=0,retirements=0,phase=0;
bool client=false,bad_after=false,ordered=false,scope_valid=true;
bool contained=false,target_alive=false,bad_census=false,live_instances=false,wrong_portal=false;
uintptr_t target_pointer=0x2000,current_graph=0x6000;
uint64_t requested_revision=1;
const void* expected_consumed=nullptr;
const void* expected_full_seed=nullptr;
unsigned history_seed_calls=0,child_publications=0;
const std::string contained_key=mt2mp::game::scene_clone::birth_key(dto::source_id,mt2mp::game::scene_clone::Family::Building,0);
struct GraphExpectation {
    action::DungeonBuildingState value;action::BuildingState destination;
    std::string sha;int32_t cash=0;bool destroying=false,moving=false;
};
std::map<uintptr_t,GraphExpectation> graphs;
action::Request request;
action::Ledger ledger;
action::DungeonBuildingEffect effect;
bool step(const std::string& name,std::string& error){
    calls.push_back(name);
    if(name==fail_at){error="original fixture failure: "+name;return false;}
    return true;
}
}
struct Config {bool is_host=true;static Config& instance(){static Config value;return value;}};
namespace mt2mp::action_session {
namespace tick_commands::authority {
bool active(){return fixture::ordered;}
bool matches(const Context& context,const Binding& binding,const Request& request,std::string& error){
    if(!fixture::ordered||!fixture::scope_valid||binding!=Binding{1,2}||request!=fixture::request||
       context.role!=(fixture::client?Role::Client:Role::Host)) {error="Consumed Dungeon creation scope differs";return false;}
    return true;
}
}
class FixtureSession final:public Session {
public:
    bool current(Context& out,std::string& error)override{
        if(!fixture::step("session",error))return false;
        out.role=fixture::client?Role::Client:Role::Host;out.snapshot_uuid=fixture::request.snapshot_uuid;return true;
    }
};
Session& selected_session(){static FixtureSession value;return value;}
}
namespace dungeon_scene_identity_runtime {
struct Owner {std::string key,exterior_key;int type=1;};
struct Scene {Owner owner;};struct Pool {Scene scene;};struct Census {std::vector<Pool> pools;};
}
namespace npc_probe::dungeon_building {
struct BuildingOwner {std::string key,scene;uintptr_t object=0;uint64_t uid=0;action::BuildingState state;};
struct Local {std::vector<BuildingOwner> owners;const void* history_source=nullptr;};
struct Snapshot {action::DungeonBuildingState value;std::shared_ptr<Local> local;};
Snapshot current(){
    Snapshot out;out.value=fixture::phase?fixture::effect.after:fixture::effect.before;out.local=std::make_shared<Local>();
    const auto root_key=std::string("action:")+fixture::dto::source_id;
    out.local->owners.push_back({root_key,"world",0x1000,0x100000007ULL,fixture::dto::object(true)});
    if(fixture::contained){
        if(fixture::bad_census&&fixture::phase)out.local->owners.front().state.x+=1;
        if(fixture::target_alive)out.local->owners.push_back({fixture::contained_key,root_key+"/template",
            fixture::target_pointer,0x200000007ULL,fixture::phase&&fixture::request.action==action::Action::MoveBuilding?fixture::request.building:fixture::dto::object(false)});
        if(fixture::target_alive&&fixture::wrong_portal)out.local->owners.back().state.type="Inn";
    }else if(fixture::phase)out.local->owners.push_back({fixture::request.canonical_record_key,fixture::request.dungeon_scene,0x2000,0x200000007ULL,fixture::request.building});
    return out;
}
bool capture(const action::Binding&,const std::string&,Snapshot& out,std::string& error,const Snapshot* previous=nullptr){
    if(!fixture::step(fixture::phase?"capture-after":"capture-before",error))return false;
    fixture::need(previous&&previous->local,"Engine lost complete Quest seed before full sample");
    if(fixture::contained&&fixture::expected_full_seed){
        fixture::need(previous->local.get()==fixture::expected_full_seed,"Contained Engine did not pass the helper's exact Quest seed into full capture");
        fixture::expected_full_seed=nullptr;
    }
    out=current();if(fixture::bad_after)out.value.references=std::string(64,'f');return true;
}
bool prepare_children(const action::Binding&,const std::string&,const action::Request&,Snapshot& out,std::string& error,const Snapshot* previous=nullptr){
    if(fixture::contained){
        const bool history=fixture::request.action==action::Action::UndoBuilding||fixture::request.action==action::Action::RedoBuilding;
        fixture::need((previous!=nullptr)==history,"Contained Engine skipped or invented consumed inverse seed");
        if(history)fixture::need(previous->local->history_source==fixture::expected_consumed,"Contained Engine prepared children from a different consumed inverse");
    }
    if(!fixture::step("prepare-children",error))return false;out=current();
    if(fixture::contained){out.value={};fixture::expected_full_seed=out.local.get();}return true;
}
bool prepare_history_seed(const action::Binding&,const std::string&,const Snapshot& consumed,Snapshot& out,std::string& error){
    if(fixture::contained){
        fixture::need(consumed.local&&consumed.local.get()==fixture::expected_consumed,"History seed lost exact consumed retained snapshot");
        ++fixture::history_seed_calls;if(!fixture::step("history-seed",error))return false;
        out=consumed;out.local=std::make_shared<Local>(*consumed.local);out.local->history_source=consumed.local.get();return true;
    }
    throw std::runtime_error("Placement fixture unexpectedly entered history seed");
}
bool publish_children(const action::Binding&,const std::string&,const action::Request&,const Snapshot& before,
                      const Snapshot* consumed,const std::vector<uintptr_t>& nodes,Snapshot& out,std::string& error){
    if(fixture::contained){
        const bool history=fixture::request.action==action::Action::UndoBuilding||fixture::request.action==action::Action::RedoBuilding;
        fixture::need((consumed!=nullptr)==history&&(!consumed||consumed->local.get()==fixture::expected_consumed),
            "Child publication lost consumed inverse lifetime");
        fixture::need(nodes==std::vector<uintptr_t>{fixture::current_graph+0x1000},"Contained child publication lost exact current original operation array");
        fixture::need(before.local&&before.value==fixture::effect.before,"Contained child publication lost complete original BEFORE witness");
        ++fixture::child_publications;
    }else fixture::need(!consumed&&nodes==std::vector<uintptr_t>{0x7000},"Engine lost actual child inverse operation list");
    if(!fixture::step("publish-children",error))return false;out=current();
    if(fixture::contained){out.value={};fixture::expected_full_seed=out.local.get();}return true;
}
bool seed(const action::Binding&,const std::string&,const std::array<uint64_t,4>& random,std::string& error){
    if(!fixture::step("seed",error))return false;
    (fixture::phase?fixture::effect.after:fixture::effect.before).random=random;return true;
}
bool read_owners(const Snapshot& sample,dungeon_scene_identity_runtime::Census& census,std::vector<BuildingOwner>& out,std::string& error){
    if(!sample.local){error="fixture local owners absent";return false;}out=sample.local->owners;
    const auto exterior=std::string("action:")+fixture::dto::source_id;
    census.pools={{{{exterior+"/template",exterior,1}}}};
    if(fixture::live_instances)census.pools.push_back({{{exterior+"/instance/0",exterior,2}}});
    return true;
}
}
namespace dungeon_building_graph {
struct Cash {int32_t amount=0;};
struct Proof {std::string sha;uintptr_t held_node=0;std::vector<Cash> cash;};
bool owner(const npc_probe::dungeon_building::Snapshot& sample,const std::string& key,
           npc_probe::dungeon_building::BuildingOwner& out,std::string& error){
    for(const auto& row:sample.local->owners)if(row.key==key){out=row;return true;}
    error="fixture exact target absent";return false;
}
bool held(const npc_probe::dungeon_building::Snapshot&,const std::string&,uintptr_t,uintptr_t&,std::string&){
    throw std::runtime_error("Placement fixture unexpectedly entered held Dungeon destruction");
}
bool operations(uintptr_t graph,std::vector<uintptr_t>& out,std::string& error){
    fixture::need(graph==(fixture::contained?fixture::current_graph:0x6000),"Engine lost original current inverse graph");
    if(!fixture::step("inverse-operations",error))return false;out={graph+0x1000};return true;
}
bool read(const npc_probe::dungeon_building::Snapshot& sample,const std::string& key,uintptr_t graph,bool destroying,bool moving,
          const action::BuildingState& destination,Proof& out,std::string& error){
    if(fixture::contained){
        const auto expected=fixture::graphs.find(graph);
        fixture::need(expected!=fixture::graphs.end()&&key==fixture::contained_key&&moving==expected->second.moving&&
            destroying==expected->second.destroying&&destination==expected->second.destination&&
            sample.local&&sample.local->owners.size()==2&&sample.value==expected->second.value,
            "Contained Engine lost complete retained inverse owner/value/direction/destination");
        fixture::need(sample.local->owners.back().key==fixture::contained_key&&
            sample.local->owners.back().scene==std::string("action:")+fixture::dto::source_id+"/template"&&
            sample.local->owners.back().uid==0x200000007ULL,"Contained inverse proof lost saved local full UID/scene/key");
        if(!fixture::step("inverse",error))return false;out={expected->second.sha,0,{}};if(!moving)out.cash.push_back({expected->second.cash});return true;
    }
    fixture::need(graph==0x6000&&destroying&&!moving&&sample.local&&sample.local->owners.size()==2,
                  "Engine did not prove the original complete inverse against new current owners");
    if(!fixture::step("inverse",error))return false;out={fixture::effect.inverse,0,{{50}}};return true;
}
}
namespace typed_action_runtime {
nlohmann::json status(){return {};}
nlohmann::json controller_status(){return {{"ordered",fixture::ordered}};}
}
namespace ui_move_runtime::contract {
bool pending(const nlohmann::json&,const action::Request&,uint64_t& revision,std::string& error){
    if(!fixture::step("pending",error))return false;revision=fixture::requested_revision;return true;
}
}
namespace building_history_slice {
bool graph_for(action::Action direction,const std::string& source,uintptr_t& graph,std::string& error){
    if(fixture::contained){
        const bool history=fixture::request.action==action::Action::UndoBuilding||fixture::request.action==action::Action::RedoBuilding;
        fixture::need(source==(history?fixture::request.target_action_uuid:fixture::request.action_uuid),"Contained history used object key instead of source action UUID");
        const auto expected_direction=fixture::phase?(fixture::request.action==action::Action::UndoBuilding? action::Action::RedoBuilding:action::Action::UndoBuilding):fixture::request.action;
        fixture::need(direction==expected_direction,"Contained history selected wrong consumed/current graph direction");
        if(!fixture::step("graph",error))return false;
        graph=fixture::phase?fixture::current_graph:(fixture::request.action==action::Action::UndoBuilding?0x6000:0x6100);return true;
    }
    fixture::need(direction==action::Action::UndoBuilding&&source==fixture::request.action_uuid,
                  "Engine asked for a different native history source");
    if(!fixture::step("graph",error))return false;graph=0x6000;return true;
}
}
namespace ui_build_runtime {
bool complete_dungeon_local_ui(const action::Request&,uintptr_t object,uint64_t uid,std::string& error){
    fixture::need(object==0x2000&&uid==0x200000007ULL,"Engine completed local UI for a different actual owner");
    return fixture::step("local-ui",error);
}
}
struct OrderedScenes {
    bool bind(const action::Context&,const action::Binding&,std::string& error){return fixture::step("ordered-bind",error);}
    bool prepare(const action::Context&,const action::Binding&,std::string& error){return fixture::step("begin",error);}
    bool cancel_prepare(const action::Context&,const action::Binding&,std::string& error){return fixture::step("cancel",error);}
    bool confirm_template(const action::Context&,const action::Binding&,const action::Request& request,
        const mt2mp::game::scene_clone::Mapping* authority,mt2mp::game::scene_clone::Mapping& mapping,
        dungeon_scene_identity_runtime::Census&,bool& attempted,std::string& error,uintptr_t held){
        fixture::need(!authority&&!held&&action::tick_commands::ordered_dungeon_action(request),"Ordered scene publication adopted Host mapping or foreign scope");
        attempted=true;if(!fixture::step("mapping",error))return false;mapping=fixture::effect.mapping;return true;
    }
};
struct NativeEngine {
    struct DungeonOperation {
        action::Request request;action::Binding binding;action::Ledger ledger_before,ledger_after;
        npc_probe::dungeon_building::Snapshot before,after;
        action::DungeonBuildingEffect effect;npc_probe::dungeon_building::Snapshot inverse_sample;
        action::BuildingState inverse_destination;uintptr_t inverse_graph=0;
        bool inverse_destroying=false,inverse_moving=false,confirmed=false,retired=false,removal_finalized=false,ordered=false;
    };
    struct Building {action::BuildingState object_before,state;};
    struct Removed {action::BuildingState object_before;};
    struct History {action::BuildingState object_before,object_after;};
    std::map<std::string,std::unique_ptr<DungeonOperation>> dungeon_buildings_;
    std::map<std::string,Building> buildings_;
    std::map<std::string,Removed> operations_;
    std::map<std::string,History> history_;
    world_state::Table world_;OrderedScenes ordered_dungeon_scenes_;
    const action::Request* active_dungeon_building_=nullptr;
    bool current(const action::Binding&,const std::string&,std::string& error){return fixture::step("current",error);}
    bool read_ledger(action::Ledger& value,std::string& error){
        if(!fixture::step(fixture::phase?"ledger-after":"ledger-before",error))return false;value=fixture::ledger;return true;
    }
    action::Outcome perform_place(const action::Binding&,const action::Request& request,std::string& error){
        fixture::need(active_dungeon_building_&&*active_dungeon_building_==request,"Original ran outside exact prepared scope");
        if(fixture::fail_at=="reject-original"){error="original rejected before effect";return action::Outcome::RejectedNoEffect;}
        ++fixture::originals;fixture::calls.push_back("original");fixture::phase=1;
        buildings_[request.action_uuid]={{},request.building};
        fixture::ledger.cash-=50;fixture::ledger.record_cash-=50;
        if(fixture::fail_at=="original"){error="original partial effect";return action::Outcome::Unknown;}
        return action::Outcome::Confirmed;
    }
    action::Outcome perform_move(const action::Binding&,const action::Request& request,std::string& error){
        fixture::need(fixture::contained&&fixture::ordered&&active_dungeon_building_&&*active_dungeon_building_==request,
            "Portal Move lost exact consumed scope");
        if(fixture::fail_at=="reject-original"){error="original rejected before effect";return action::Outcome::RejectedNoEffect;}
        ++fixture::originals;fixture::calls.push_back("original");fixture::phase=1;
        buildings_[request.action_uuid]={fixture::dto::object(false),request.building};
        fixture::GraphExpectation proof;proof.value=fixture::effect.after;proof.destination=fixture::dto::object(false);
        proof.sha=fixture::effect.inverse;proof.moving=true;fixture::graphs[fixture::current_graph]=proof;
        if(fixture::fail_at=="original"){error="original partial move effect";return action::Outcome::Unknown;}
        return action::Outcome::Confirmed;
    }
    action::Outcome contained_original(const action::Request& request,bool restoring,std::string& error){
        fixture::need(fixture::contained&&active_dungeon_building_&&*active_dungeon_building_==request,
            "Contained original executed outside exact prepared request scope");
        if(fixture::fail_at=="reject-original"){error="original rejected before effect";return action::Outcome::RejectedNoEffect;}
        fixture::need(fixture::target_alive!=restoring,"Contained original target lifetime did not alternate");
        ++fixture::originals;fixture::calls.push_back("original");fixture::phase=1;
        fixture::target_alive=restoring;if(restoring)fixture::target_pointer=0x3000;
        const int32_t delta=restoring?-25:25;fixture::ledger.cash+=delta;fixture::ledger.record_cash+=delta;
        fixture::ledger.record_income+=delta;++fixture::ledger.line_counts[6];fixture::ledger.line_income[6]+=delta;
        if(request.action==action::Action::RemoveSnapshotBuilding)operations_[request.action_uuid]={fixture::dto::object(false)};
        else {auto before=fixture::dto::object(false);before.alive=!restoring;auto after=before;after.alive=restoring;
            history_[request.action_uuid]={before,after};}
        fixture::GraphExpectation proof;proof.value=restoring?fixture::effect.after:fixture::effect.before;
        proof.destination=fixture::dto::object(false);proof.destination.alive=!restoring;
        proof.sha=fixture::effect.inverse;proof.cash=-delta;proof.destroying=restoring;fixture::graphs[fixture::current_graph]=proof;
        if(fixture::fail_at=="original"){error="original partial contained effect";return action::Outcome::Unknown;}
        return action::Outcome::Confirmed;
    }
    action::Outcome perform_remove(const action::Binding&,const action::Request& request,std::string& error){
        if(!fixture::contained)throw std::runtime_error("unexpected Remove");
        fixture::need(fixture::ordered,"Contained Remove ran outside its consumed ordered command");
        return contained_original(request,false,error);
    }
    action::Outcome perform_building_history(const action::Binding&,const action::Request& request,std::string& error){
        if(!fixture::contained)throw std::runtime_error("unexpected history");
        fixture::need(request.target_action_uuid==fixture::dto::action_id,
            "Contained history lost original Remove action source");
        return contained_original(request,request.action==action::Action::UndoBuilding,error);
    }
    bool retire_base(const action::Binding&,const action::Request&,std::string& error){
        ++fixture::retirements;return fixture::step("retire-original",error);
    }
    bool observe_action_base(const action::Binding&,const action::Request& request,action::Evidence& out,std::string& error){
        if(!fixture::step("observe-original",error))return false;
        const auto& saved=*dungeon_buildings_.at(request.action_uuid);out.before=saved.ledger_before;out.after=fixture::ledger;return true;
    }
#include "families/buildings/dungeon_building_engine.inc"
};
namespace fixture {
std::unique_ptr<NativeEngine> setup(bool peer){
    fail_at.clear();calls.clear();originals=retirements=phase=0;client=peer;bad_after=false;ordered=false;scope_valid=true;Config::instance().is_host=!peer;
    contained=target_alive=bad_census=live_instances=wrong_portal=false;target_pointer=0x2000;current_graph=0x6000;requested_revision=1;
    expected_consumed=expected_full_seed=nullptr;history_seed_calls=child_publications=0;graphs.clear();
    request=dto::request(action::Action::PlaceBuilding,true);ledger=dto::money();effect=dto::effect(request);
    auto engine=std::make_unique<NativeEngine>();std::string error;
    const world_state::Origin origin{dto::snapshot_id,std::string(64,'a'),1,2};
    need(engine->world_.bind_snapshot(origin,{{std::string("action:")+dto::source_id,origin.sha256+":world:building:1",dto::object(true)}},0,error),error);
    return engine;
}
void contained_request(action::Action kind){
    request=dto::request(kind,false);request.canonical_record_key=contained_key;
    request.action_uuid=kind==action::Action::RemoveSnapshotBuilding?dto::action_id:
        kind==action::Action::UndoBuilding?"55555555-5555-4555-8555-555555555555":"66666666-6666-4666-8666-666666666666";
    if(kind==action::Action::UndoBuilding||kind==action::Action::RedoBuilding)request.target_action_uuid=dto::action_id;
    phase=0;calls.clear();fail_at.clear();expected_consumed=expected_full_seed=nullptr;requested_revision=kind==action::Action::RemoveSnapshotBuilding?1:
        kind==action::Action::UndoBuilding?2:3;
    current_graph=kind==action::Action::RemoveSnapshotBuilding?0x6000:kind==action::Action::UndoBuilding?0x6100:0x6200;
    effect=dto::effect(request);const auto exterior=std::string("action:")+dto::source_id;
    const bool restoring=kind==action::Action::UndoBuilding;
    effect.before.authored.at(exterior)=std::string(64,target_alive?'a':'b');
    effect.after.authored.at(exterior)=std::string(64,restoring?'a':'b');
    effect.before.quests=std::string(64,target_alive?'c':'d');effect.after.quests=std::string(64,restoring?'c':'d');
    effect.before.references=std::string(64,target_alive?'e':'f');effect.after.references=std::string(64,restoring?'e':'f');
    effect.inverse=std::string(64,kind==action::Action::RemoveSnapshotBuilding?'e':restoring?'d':'c');
    effect.mapping={};effect.mapping.operation=request.action_uuid;
    mt2mp::game::scene_clone::SceneCount count;count.scene=exterior+"/template";count.buildings=restoring?1:0;
    effect.mapping.scenes.push_back(count);
    if(restoring)effect.mapping.members.push_back({count.scene,contained_key,mt2mp::game::scene_clone::Family::Building,0,0,dto::source_id});
    std::string error;need(mt2mp::game::scene_clone::valid(effect.mapping,error),error);
}
std::unique_ptr<NativeEngine> setup_contained(bool peer){
    auto engine=setup(peer);contained=true;target_alive=true;contained_request(action::Action::RemoveSnapshotBuilding);
    engine=std::make_unique<NativeEngine>();std::string error;
    const world_state::Origin origin{dto::snapshot_id,std::string(64,'a'),1,2};
    need(engine->world_.bind_snapshot(origin,{
        {std::string("action:")+dto::source_id,origin.sha256+":world:building:1",dto::object(true)},
        {contained_key,origin.sha256+":world:building:inline:region{1}/buildingManager/building[0]/template/buildingManager/building[0]",dto::object(false)}},0,error),error);
    return engine;
}
void consume(NativeEngine& engine,const std::string& source){expected_consumed=engine.dungeon_buildings_.at(source)->inverse_sample.local.get();}
std::unique_ptr<NativeEngine> setup_edit(bool peer,bool move){
    auto engine=setup_contained(peer);ordered=true;
    if(move){request=dto::request(action::Action::MoveBuilding,false);request.canonical_record_key=contained_key;
        request.building.x+=3;request.building.z+=2;effect=dto::effect(request);}
    return engine;
}
void ordered_edit_cases(){
    for(bool move:{false,true})for(bool peer:{false,true}){
        auto engine=setup_edit(peer,move);std::string error;const auto before=ledger;
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Confirmed,error);
        const auto& saved=*engine->dungeon_buildings_.at(request.action_uuid);
        need(originals==1&&saved.ordered&&saved.confirmed&&engine->world_.revision()==1&&
             std::count(calls.begin(),calls.end(),"seed")==0&&child_publications==1,
             "Ordered Portal edit lost original once/full publication or adopted RNG");
        need(engine->world_.rows().at(contained_key).state.alive==move&&
             (move?engine->world_.rows().at(contained_key).state==request.building:ledger.cash==before.cash+25)&&
             (move?ledger==before:saved.removal_finalized)&&saved.inverse_moving==move,
             "Ordered Portal move/refund/tombstone/inverse semantics differ");
        auto evidence=std::make_unique<action::Evidence>();
        need(engine->observe_dungeon_building({1,2},request,*evidence,error)&&evidence->dungeon_building_effect==effect,error);
        need(engine->retire_dungeon_building({1,2},request,error)&&retirements==1,error);
        need(!engine->retire_dungeon_building({1,2},request,error)&&retirements==1,"Portal edit retired twice");
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Unknown&&originals==1,"Portal edit replayed");
    }
    for(bool move:{false,true})for(int mode=0;mode<5;++mode){
        auto engine=setup_edit(true,move);std::string error;
        if(mode==0)wrong_portal=true;if(mode==1)live_instances=true;if(mode==2)scope_valid=false;
        if(mode==3)request.dungeon_scene=std::string("action:")+dto::source_id+"/instance/0";
        if(mode==4)request.canonical_record_key="action:77777777-7777-4777-8777-777777777777";
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::RejectedNoEffect&&originals==0,
             "Foreign Portal type/scene/owner/instance/scope reached original");
    }
    for(bool move:{false,true})for(const std::string failure:{"ordered-bind","original","mapping","publish-children","capture-after","inverse","ledger-after"}){
        auto engine=setup_edit(true,move);fail_at=failure;std::string error;const bool before=failure=="ordered-bind";
        need(engine->perform_dungeon_building({1,2},request,error)==(before?action::Outcome::RejectedNoEffect:action::Outcome::Unknown)&&
            originals==(before?0u:1u)&&engine->world_.revision()==0&&!error.empty(),"Failed Portal edit published or lost cause");
        if(!before){fail_at.clear();need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Unknown&&originals==1,"Unknown Portal edit replayed");}
    }
    ordered=false;
}
void family_cases(){
    using A=action::Action;using action::tick_commands::ordered_dungeon_action;
    for(const bool world:{false,true}){
        for(const auto kind:{A::PlaceBuilding,A::MoveBuilding,A::RemoveSnapshotBuilding,A::UndoBuilding,A::RedoBuilding}){
            auto value=dto::request(kind,world);value.building=dto::object(world);
            need(ordered_dungeon_action(value),"Entrance or Portal action was refused");
            value.dungeon_scene="foreign/template";need(!ordered_dungeon_action(value),"Foreign scene was admitted");
        }
        auto wrong=dto::request(A::MoveBuilding,world);wrong.building=dto::object(!world);
        need(!ordered_dungeon_action(wrong),"Move admitted the Building of the other scene family");
    }
}
// Undo of a Remove brings the Portal back and Redo removes it again, each once and from its retained source.
void ordered_history_cases(){
    for(bool peer:{false,true}){
        auto engine=setup_edit(peer,false);std::string error;const auto start=ledger;
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Confirmed,error);
        auto source=request.action_uuid;
        for(const auto kind:{action::Action::UndoBuilding,action::Action::RedoBuilding}){
            need(engine->retire_dungeon_building({1,2},request,error),error);
            contained_request(kind);consume(*engine,source);
            need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Confirmed,error);
            need(engine->world_.rows().at(contained_key).state.alive==(kind==action::Action::UndoBuilding)&&
                 ledger.cash==start.cash+(kind==action::Action::UndoBuilding?0:25),"Portal history lost its lifetime or cash");
            source=request.action_uuid;
        }
    }
    ordered=false;
}
void ordered_cases(){
    for(bool portal:{false,true})for(bool peer:{false,true}){
        auto engine=setup(peer);ordered=true;std::string error;
        if(portal){request=dto::request(action::Action::PlaceBuilding,false);effect=dto::effect(request);}
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Confirmed,error);
        need(originals==1&&engine->world_.revision()==1&&engine->world_.rows().size()==2&&
             std::count(calls.begin(),calls.end(),"seed")==0&&engine->dungeon_buildings_.at(request.action_uuid)->ordered,
             "Ordered placement lost full World publication, original-once receipt or adopted RNG");
        if(portal){
            const auto& saved=*engine->dungeon_buildings_.at(request.action_uuid);
            need(saved.after.local->owners.back().scene==request.dungeon_scene&&
                 saved.after.local->owners.back().state.type=="DungeonPortal"&&
                 saved.effect.before.authored.size()==1&&saved.effect.after.authored.size()==1&&
                 saved.effect.before.authored!=saved.effect.after.authored&&
                 saved.effect.before.random==std::array<uint64_t,4>{1,2,3,4}&&
                 saved.effect.after.random==std::array<uint64_t,4>{5,6,7,8}&&
                 saved.ledger_after.cash==saved.ledger_before.cash-50,
                 "Portal lost template ownership, complete authored change, actual RNG or original cash boundary");
        }
        auto observed=std::make_unique<action::Evidence>();
        need(engine->observe_dungeon_building({1,2},request,*observed,error)&&observed->dungeon_building_effect==effect,error);
        need(engine->retire_dungeon_building({1,2},request,error)&&retirements==1,error);
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Unknown&&originals==1,"Ordered original creation replayed");
        scope_valid=false;need(!engine->observe_dungeon_building({1,2},request,*observed,error),"Ordered creation observation escaped consumed scope");
    }
    for(int mode:{0,1,2,3,5,6,7,8}){
        auto engine=setup(mode==1);ordered=true;std::string error;
        if(mode==0)scope_valid=false;if(mode==1)Config::instance().is_host=true;
        if(mode==2)request.dungeon_scene="foreign/template";if(mode==3)request.building.type="DungeonPortal";
        if(mode>=5){request=dto::request(action::Action::PlaceBuilding,false);
            if(mode==5)request.dungeon_scene=std::string("action:")+dto::source_id+"/instance/0";
            if(mode==6)request.building.type="StartingPoint";
            if(mode==7)request.action=action::Action::MoveBuilding;
            if(mode==8)request.dungeon_scene="foreign/template";}
        need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::RejectedNoEffect&&originals==0,
             "Foreign ordered creation Context/family executed");
    }
    for(bool portal:{false,true})for(const std::string failure:{"ordered-bind","begin","original","mapping","inverse-operations","publish-children","capture-after","inverse","ledger-after"}){
        auto engine=setup(true);ordered=true;fail_at=failure;std::string error;
        if(portal){request=dto::request(action::Action::PlaceBuilding,false);effect=dto::effect(request);}
        const bool before=failure=="ordered-bind"||failure=="begin";
        need(engine->perform_dungeon_building({1,2},request,error)==(before?action::Outcome::RejectedNoEffect:action::Outcome::Unknown)&&
             originals==(before?0u:1u)&&engine->world_.revision()==0&&error==(failure=="original"?"original partial effect":"original fixture failure: "+failure),
             "Ordered creation failure lost cause or published partial World: "+failure);
        if(!before){fail_at.clear();need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::Unknown&&originals==1,"Unknown ordered creation replayed");}
    }
    auto engine=setup(true);ordered=true;fail_at="reject-original";std::string error;
    need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::RejectedNoEffect&&originals==0&&
         std::count(calls.begin(),calls.end(),"cancel")==1&&std::count(calls.begin(),calls.end(),"seed")==0,
         "Ordered no-effect rejection lost prepared Scene cancellation or seeded RNG");
    ordered=false;
}
void cases(){
    ordered_edit_cases();family_cases();ordered_history_cases();
    // Without a consumed ordered command no Dungeon Building original runs.
    auto engine=setup(false);std::string error;
    need(engine->perform_dungeon_building({1,2},request,error)==action::Outcome::RejectedNoEffect&&originals==0&&
         error=="Ordered Dungeon action requires current consumed command scope","Dungeon Building ran outside the ordered command");
}
}
int main()try{fixture::cases();fixture::ordered_cases();std::cout<<fixture::checks<<" actual Dungeon Engine boundary checks passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
