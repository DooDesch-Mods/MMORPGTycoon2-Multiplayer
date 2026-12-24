namespace world_path_runtime {
// Bridge, flight, teleporter and vehicle tools. A bridge is captured when its last press asks for the price.
// The travel tools place their two buildings one by one through the normal building action; the tool is linked
// to each finished building here, and its commit is captured as the route action.
struct TravelTool {
    const char* name;
    uintptr_t vtable,commit,purchase_caller,link_start,link_end,reset;
    bool vehicle;
};
constexpr std::array<TravelTool,3> travel_tools{{
    {"flight",0x1743a30,0x5baa20,0x5bb31d,0x5ba1c0,0x5bac80,0x5b7510,false},
    {"teleporter",0x1743d90,0x5e46d0,0x5e4ff6,0x5e3e80,0x5e4930,0x5e11e0,false},
    {"vehicle",0x173fc90,0x5ee250,0x5eee6d,0x5ec0b0,0x5ee780,0x5e9db0,true}}};
constexpr uintptr_t bridge_vtable=0x173d0d0;
constexpr uint64_t travel_wait_ms=15000;
struct TravelBuilding {
    size_t tool=0;uintptr_t receiver=0;uint64_t deadline=0;
    std::string snapshot,action_uuid;
    // The preview path at the press. The tool keeps moving it with the cursor until the building stands.
    std::vector<wall_pass_cursor::Point> preview;
};
using TravelCommit=void(*)(void*);
struct Travel {
    bool ready=false;
    std::array<TravelCommit,3> commits{};
    std::optional<TravelBuilding> building;
    const std::vector<wall_pass_cursor::Point>* preview=nullptr;
    uintptr_t bridge_receiver=0;
};
Travel travel;
bool active_behaviour(region::Runtime& r,uintptr_t receiver,uintptr_t vtable){
    uintptr_t cursor=0,selected=0,ap=0;std::string error;
    return region::at(r,r.image,0x13eb9d0,cursor,error)&&cursor&&region::at(r,cursor,0x190,selected,error)&&
        selected==receiver&&receiver&&region::at(r,receiver,0,ap,error)&&ap==r.image+vtable;
}
bool captured_context(const region::LocalView& view,action::WorldPathIntent intent,Pending& out,std::string& error){
    std::optional<action::Context> context;
    const action::Binding binding{view.world.origin.world_epoch,view.world.origin.generation};
    if(!capture_context(net::current_snapshot_id(),binding,context,error))return false;
    out=Pending{std::move(intent),binding,net::current_snapshot_id(),std::move(context)};return true;
}
bool idle_undo(region::Runtime& r,std::string& error){
    undo::UndoWitness witness;
    return undo::read_undo(r.memory,r.image,witness,error)&&
        (!witness.active_graph||fail(error,"Path tool requires an idle original Undo"));
}
bool region_id(region::Runtime& r,uintptr_t pointer,int32_t& id,std::string& error){
    return path_native::ap(r.memory,pointer,r.image,0x178dcd0,error)&&region::at(r,pointer,0x834,id,error);
}
bool ghost_path(region::Runtime& r,uintptr_t ghost,action::WorldPathIntent& out,std::vector<wall_pass_cursor::Point>& points,std::string& error){
    uint8_t valid=0;
    if(!path_native::ap(r.memory,ghost,r.image,wall_pass_cursor::path_ap,error)||!region::at(r,ghost,0x46c,valid,error)||
       !region::at(r,ghost,0x21c,out.type,error)||
       !path_native::array(r.memory,ghost,0x298,0x2a0,0x2a4,1024,points,error))return false;
    out.preview_valid=valid!=0;return true;
}
bool capture_bridge(region::Runtime& r,uintptr_t receiver,int32_t type,float length,const void* position,std::string& error){
    if(!original_input_admission(r,error)||!idle_undo(r,error))return false;
    uintptr_t start_region=0,end_region=0,ghost=0,start_path=0,start_node=0,end_node=0,end_path=0;
    wall_pass_cursor::Point start{},end{};
    if(!region::at(r,receiver,0x1c8,ghost,error)||!region::at(r,receiver,0x1d0,start_path,error)||
       !region::at(r,receiver,0x1d8,start_node,error)||!region::at(r,receiver,0x208,end_node,error)||
       !region::at(r,receiver,0x210,end_path,error)||!region::at(r,receiver,0x218,start_region,error)||
       !region::at(r,receiver,0x228,start,error)||!region::at(r,uintptr_t(position),0,end,error))return false;
    action::WorldPathIntent intent;intent.kind=action::WorldPathKind::Bridge;
    std::vector<wall_pass_cursor::Point> points;region::LocalView view;
    if(!region_id(r,start_region,intent.start_region,error)||!region::identity(r,intent.start_region,start_region,view,error)||
       !native_error(terrain::point_region(r.image,view.world.root,end,end_region),"bridge end Region",error)||
       !region_id(r,end_region,intent.end_region,error)||!ghost_path(r,ghost,intent,points,error)||
       !region::at(r,receiver,0x14c,intent.node_type,error)||
       !wall_pass_cursor::name(r.memory,receiver,0x178,intent.name,error))return false;
    if(type!=intent.type)return fail(error,"Bridge price and preview name different path types");
    Sample before;
    if(!world_path_sample(r,net::current_snapshot_id(),intent.start_region,intent.end_region,before,error))return false;
    const auto& census=before.mixed.native;const auto& keys=owner.keys.keys();
    intent.start_node=wall_pass_cursor::key_for(start_node,census,keys,false);
    intent.end_node=wall_pass_cursor::key_for(end_node,census,keys,false);
    intent.start_split=wall_pass_cursor::key_for(start_path,census,keys,true);
    intent.end_split=wall_pass_cursor::key_for(end_path,census,keys,true);
    if((start_node&&intent.start_node.empty())||(end_node&&intent.end_node.empty())||
       (start_path&&intent.start_split.empty())||(end_path&&intent.end_split.empty()))
        return fail(error,"Bridge endpoint has no shared identity");
    intent.start=wall_pass_cursor::bits(start);intent.end=wall_pass_cursor::bits(end);
    intent.quoted_length=std::bit_cast<uint32_t>(length);
    for(const auto& row:points)intent.preview.push_back(wall_pass_cursor::bits(row));
    intent.graph_before_sha256=before.wire.complete_sha256;
    if(!action::world_path_valid(intent))return fail(error,"Bridge preview is not a valid shared path");
    Pending pending;
    if(!captured_context(view,std::move(intent),pending,error))return false;
    capture.pending=std::move(pending);++capture.accepted;return true;
}
// True when the price request belongs to the local bridge tool; the caller then answers it with "no".
bool bridge_purchase(region::Runtime& r,uintptr_t caller,int32_t type,float length,const void* position){
    if((caller!=r.image+0x596c32&&caller!=r.image+0x596e1b)||!net::session_wire::connected())return false;
    std::string error;uintptr_t cursor=0,receiver=0;
    if(!capture.ready||!region::at(r,r.image,0x13eb9d0,cursor,error)||!region::at(r,cursor,0x190,receiver,error)||
       !active_behaviour(r,receiver,bridge_vtable)){
        rejected(error.empty()?"Bridge price request has no active Bridge tool":error);return true;}
    travel.bridge_receiver=receiver;
    if(!capture_bridge(r,receiver,type,length,position,error))rejected(error);
    return true;
}
// Drops the local preview and returns the tool to its idle state, as a theme change does.
uint32_t reset_bridge(uintptr_t receiver){
    __try{
        const auto ghost=placed::at<uintptr_t>(receiver,0x1c8);
        const auto end_path=placed::at<uintptr_t>(receiver,0x210);
        if(end_path)placed::at<uint8_t>(end_path,0x429)=0;
        if(ghost)reinterpret_cast<void(*)(uintptr_t)>(placed::at<uintptr_t>(placed::at<uintptr_t>(ghost,0),8))(ghost);
        for(size_t offset:{size_t(0x1c8),size_t(0x1d0),size_t(0x1d8),size_t(0x208),size_t(0x210),size_t(0x218)})
            placed::at<uintptr_t>(receiver,offset)=0;
        placed::at<int32_t>(receiver,0x248)=0;
        for(size_t offset:{size_t(0x250),size_t(0x251),size_t(0x253)})placed::at<uint8_t>(receiver,offset)=0;
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t call_tool(uintptr_t image,uintptr_t rva,uintptr_t receiver,uintptr_t value){
    __try{reinterpret_cast<void(*)(uintptr_t,uintptr_t)>(image+rva)(receiver,value);return 0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
// The tool holds its two buildings through weak references: object, then a control block whose first word is
// zero once the object is gone.
bool linked_building(region::Runtime& r,uintptr_t receiver,size_t offset,uintptr_t& building,std::string& error){
    uintptr_t control=0;int32_t alive=0;building=0;
    if(!region::at(r,receiver,offset+8,control,error))return false;
    if(!control)return true;
    if(!region::at(r,control,0,alive,error))return false;
    return !alive||region::at(r,receiver,offset,building,error);
}
bool vehicle_name(region::Runtime& r,uintptr_t receiver,std::string& out,std::string& error){
    uintptr_t rows=0;int32_t count=0,index=-1;
    if(!region::at(r,receiver,0x150,rows,error)||!region::at(r,receiver,0x158,count,error)||
       !region::at(r,receiver,0x570,index,error))return false;
    if(!rows||index<0||index>=count)return fail(error,"Vehicle tool has no selected vehicle");
    return wall_pass_cursor::name(r.memory,rows+size_t(index)*0x60,0,out,error)&&
        (!out.empty()||fail(error,"Vehicle tool selected an unnamed vehicle"));
}
bool capture_route(region::Runtime& r,size_t tool,uintptr_t receiver,std::string& error){
    if(!idle(r,error)||!idle_undo(r,error))return false;
    if(!active_behaviour(r,receiver,travel_tools[tool].vtable))return fail(error,"Route commit has no active travel tool");
    uintptr_t start=0,end=0,start_node=0,end_node=0,start_region=0,end_region=0,ghost=0;
    if(!linked_building(r,receiver,0x1e8,start,error)||!linked_building(r,receiver,0x200,end,error))return false;
    if(!start||!end)return fail(error,"Route start or end building is gone");
    action::WorldPathIntent intent;intent.kind=action::WorldPathKind::Route;
    std::vector<wall_pass_cursor::Point> points;region::LocalView view;
    if(!region::at(r,start,0xa30,start_node,error)||!region::at(r,end,0xa30,end_node,error)||
       !region::at(r,start,0x178,start_region,error)||!region::at(r,end,0x178,end_region,error)||
       !region_id(r,start_region,intent.start_region,error)||!region_id(r,end_region,intent.end_region,error)||
       !region::identity(r,intent.start_region,start_region,view,error)||
       !region::at(r,receiver,0x528,ghost,error)||!ghost_path(r,ghost,intent,points,error)||
       (travel_tools[tool].vehicle&&!vehicle_name(r,receiver,intent.name,error)))return false;
    if(travel.preview&&!travel.preview->empty())points=*travel.preview;
    Sample before;
    if(!world_path_sample(r,net::current_snapshot_id(),intent.start_region,intent.end_region,before,error))return false;
    intent.start_node=wall_pass_cursor::key_for(start_node,before.mixed.native,owner.keys.keys(),false);
    intent.end_node=wall_pass_cursor::key_for(end_node,before.mixed.native,owner.keys.keys(),false);
    for(const auto& row:points)intent.preview.push_back(wall_pass_cursor::bits(row));
    if(!intent.preview.empty()){intent.start=intent.preview.front();intent.end=intent.preview.back();}
    intent.graph_before_sha256=before.wire.complete_sha256;
    if(!action::world_path_valid(intent))return fail(error,"Route preview is not a valid shared path");
    Pending pending;
    if(!captured_context(view,std::move(intent),pending,error))return false;
    capture.pending=std::move(pending);++capture.accepted;return true;
}
// The original caller resets the tool after the commit, so a captured or refused route leaves no preview.
template<size_t Tool>void travel_commit_entry(void* receiver){
    if(!travel.ready||!net::session_wire::connected()){travel.commits[Tool](receiver);return;}
    std::string error;auto* r=runtime(error);
    try{if(!r||!capture_route(*r,Tool,uintptr_t(receiver),error))rejected(std::string(travel_tools[Tool].name)+" route: "+error);}
    catch(const std::exception& cause){rejected(std::string(travel_tools[Tool].name)+" route capture exception: "+cause.what());}
}
bool enable_travel(region::Runtime& r,std::string& error){
    constexpr std::array<uint8_t,10> prefix{0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x83,0xec,0x20};
    const std::array<void*,3> entries{reinterpret_cast<void*>(&travel_commit_entry<0>),
        reinterpret_cast<void*>(&travel_commit_entry<1>),reinterpret_cast<void*>(&travel_commit_entry<2>)};
    for(const auto& tool:travel_tools){std::array<uint8_t,10> actual{};
        // The vehicle commit reserves its stack with "add rsp,-0x80"; the register saves are the same.
        const size_t compared=tool.vehicle?6:actual.size();
        if(!r.memory.copy(r.image+tool.commit,actual.data(),actual.size(),error))return false;
        if(!std::equal(prefix.begin(),prefix.begin()+compared,actual.begin()))
            return fail(error,std::string("Travel route commit bytes differ tool=")+tool.name);
    }
    for(size_t i=0;i<travel_tools.size();++i){
        const auto status=MH_CreateHook(reinterpret_cast<void*>(r.image+travel_tools[i].commit),entries[i],
                                        reinterpret_cast<void**>(&travel.commits[i]));
        if(status!=MH_OK||!travel.commits[i])
            return fail(error,std::string("Travel route MH_CreateHook tool=")+travel_tools[i].name+" status="+std::to_string(status));
    }
    for(const auto& tool:travel_tools){const auto status=MH_EnableHook(reinterpret_cast<void*>(r.image+tool.commit));
        if(status!=MH_OK)return fail(error,std::string("Travel route MH_EnableHook tool=")+tool.name+" status="+std::to_string(status));}
    travel.ready=true;return true;
}
bool submit_travel_building(region::Runtime& r,size_t tool,const void* type,const void* position,std::string& error){
    if(!original_input_admission(r,error))return false;
    if(travel.building)return fail(error,"The previous travel building is not finished yet");
    uintptr_t cursor=0,receiver=0,ghost=0;std::array<float,10> pose{};
    if(!region::at(r,r.image,0x13eb9d0,cursor,error)||!region::at(r,cursor,0x190,receiver,error))return false;
    if(!active_behaviour(r,receiver,travel_tools[tool].vtable))return fail(error,"Travel building has no active tool");
    action::BuildingState state;
    // The type and variant names lie next to each other in the tool's list; the price request points at the
    // position inside the preview's rotation, position, scale block.
    if(!wall_pass_cursor::name(r.memory,uintptr_t(type),0,state.type,error)||
       !wall_pass_cursor::name(r.memory,uintptr_t(type),0x20,state.variant,error)||
       !region::at(r,uintptr_t(position)-0x10,0,pose,error))return false;
    std::copy_n(pose.begin(),4,state.rotation.begin());
    state.x=pose[4];state.y=pose[5];state.z=pose[6];std::copy_n(pose.begin()+7,3,state.scale.begin());state.alive=true;
    TravelBuilding building;building.tool=tool;building.receiver=receiver;building.snapshot=net::current_snapshot_id();
    building.deadline=GetTickCount64()+travel_wait_ms;
    action::WorldPathIntent ignored;
    if(!region::at(r,receiver,0x528,ghost,error)||(ghost&&!ghost_path(r,ghost,ignored,building.preview,error)))return false;
    if(!native_error(call_tool(r.image,0x5ff790,receiver+0x210,0),"travel placement clear",error))return false;
    building.action_uuid=region::uuid(error);
    if(building.action_uuid.empty()||!typed_action_runtime::submit_place(building.action_uuid,state,error))return false;
    LOG_INFO("[UIWorldPath] Travel building captured tool={} action={} type={} variant={}",travel_tools[tool].name,
             building.action_uuid,state.type,state.variant);
    travel.building=std::move(building);return true;
}
void finish_bridge(region::Runtime& r){
    const auto receiver=std::exchange(travel.bridge_receiver,0);
    if(!receiver||!active_behaviour(r,receiver,bridge_vtable))return;
    if(const auto seh=reset_bridge(receiver))rejected("Bridge tool reset SEH="+std::to_string(seh));
}
void finish_travel_building(region::Runtime& r){
    if(!travel.building)return;
    const auto& waiting=*travel.building;const auto& tool=travel_tools[waiting.tool];
    if(waiting.snapshot!=net::current_snapshot_id()||!active_behaviour(r,waiting.receiver,tool.vtable)){
        LOG_INFO("[UIWorldPath] Travel tool closed before its building was linked action={}",waiting.action_uuid);
        travel.building.reset();return;}
    std::string error;uintptr_t object=0;uint64_t uid=0;
    const auto controller=typed_action_runtime::status();
    const bool pending=controller.value("pending",true);
    const bool refused=!pending&&controller.value("action_uuid",std::string{})==waiting.action_uuid&&controller.value("outcome",0)!=1;
    const bool late=GetTickCount64()>waiting.deadline;
    const bool built=!refused&&!pending&&
        world_targets::resolve_current_building_identity(waiting.snapshot,"action:"+waiting.action_uuid,object,uid,error);
    if(!built&&!refused&&!late)return;
    const auto held=std::move(*travel.building);travel.building.reset();
    if(!built){
        rejected(std::string(tool.name)+" building was not placed: "+(refused?controller.value("cause",std::string{}):error));
        if(const auto seh=call_tool(r.image,tool.reset,held.receiver,0))rejected("Travel tool reset SEH="+std::to_string(seh));
        return;
    }
    uintptr_t start=0;
    if(!linked_building(r,held.receiver,0x1e8,start,error)){rejected(error);return;}
    travel.preview=&held.preview;
    const auto seh=call_tool(r.image,start?tool.link_end:tool.link_start,held.receiver,object);
    travel.preview=nullptr;
    if(seh)rejected("Travel tool link SEH="+std::to_string(seh));
    else LOG_INFO("[UIWorldPath] Travel building linked tool={} end={} action={}",tool.name,start!=0,held.action_uuid);
}
void tick_travel(){
    if(!travel.bridge_receiver&&!travel.building)return;
    std::string error;auto* r=runtime(error);
    if(!r){rejected("Travel tools lack the native runtime: "+error);travel.bridge_receiver=0;travel.building.reset();return;}
    finish_bridge(*r);finish_travel_building(*r);
}
void retire_travel(){travel.building.reset();travel.bridge_receiver=0;travel.preview=nullptr;}
// Shared keys for nodes that buildings bring along. The first ordered action seeds the registry on every
// peer from the same state; each later birth takes its key from the action that made it.
bool path_census(mixed_path_native::Census& census,std::string& error){
    auto* r=runtime(error);if(!r)return false;
    region::host::WorldState world;uintptr_t map=0;
    if(!region::world(*r,world,error)||!region::at(*r,r->image,0x13eb8c0,map,error))return false;
    live_host_state::apply_timing::PageReadScope pages;
    return mixed_path_native::read_world(r->memory,r->image,map,world.root,census,error);
}
bool seed_keys(const std::string& snapshot,std::string& error){
    if(!owner.snapshot.empty())return owner.snapshot==snapshot||fail(error,"Path identity belongs to another World");
    mixed_path_native::Census census;
    if(!path_census(census,error)||!owner.keys.seed(snapshot,census,error))return false;
    owner.snapshot=snapshot;return true;
}
bool adopt_keys(const std::string& action_uuid,std::string& error){
    mixed_path_native::Census census;
    return path_census(census,error)&&owner.keys.adopt(action_uuid,census,error);
}
}
