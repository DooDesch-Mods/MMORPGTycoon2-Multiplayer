#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "mt2mp/lab/ops.h"
#include "ui_tree.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/hooks/hook_window.h"
#include "pointer_input.h"
#include <SDL3/SDL.h>
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/snapshot_sync.h"
#include "native_memory/process_memory.h"
#include "native_open_runtime.h"
#include "native_tool_prepare/tool_cancel.h"
#include "ordered_startup.h"
#include "typed_action_runtime.h"
#include <windows.h>

namespace mt2mp::lab::api {
namespace {
// The pinned game executable; every native read and press below is only valid for it.
constexpr const char* pinned_executable="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb";
// The default Cursor behavior's address point, as the tool preparation verifies it.
constexpr uintptr_t cursor_global=0x13eb9d0,cursor_type=0x178d170,default_behavior=0x173f540;

bool fail(std::string& error,const std::string& cause){error=cause;return false;}

bool native_image(uintptr_t& image,std::string& error){
    uint32_t thread=0;std::string sha;
    if(!game::native::read_resolver_receipt(image,thread,sha,error))return false;
    if(thread!=GetCurrentThreadId())return fail(error,"The UI is read on the game thread only");
    if(sha!=pinned_executable)return fail(error,"The running game executable is not the pinned build");
    return true;
}

struct Tree{
    uintptr_t image=0;
    std::vector<ui_tree::Node> nodes;
    std::vector<std::string> problems;
    ui_tree::Geometry geometry;
};
bool read_tree(Tree& tree,std::string& error){
    native_memory::ProcessMemory memory;
    return native_image(tree.image,error)&&ui_tree::read(memory,tree.image,tree.nodes,tree.problems,tree.geometry,error);
}

// The owned game window's client size in pixels, the unit of the pointer input.
bool window_size(int& width,int& height,std::string& error){
    auto* window=hooks::get_game_window();
    if(!window)return fail(error,"The game window is not available");
    if(!SDL_GetWindowSize(window,&width,&height)||width<=0||height<=0)return fail(error,std::string("The window size is unavailable: ")+SDL_GetError());
    return true;
}

// The element as JSON plus its window-pixel centre when its rectangle and the window size are known.
json node_json(const ui_tree::Node& node,const Tree& tree){
    auto out=ui_tree::to_json(node);
    int width=0,height=0;double x=0,y=0;std::string error;
    if(node.has_rect&&window_size(width,height,error)&&ui_tree::center(node,tree.geometry,width,height,x,y,error))
        out["center"]={{"x",x},{"y",y}};
    return out;
}

json problems_json(const Tree& tree){return tree.problems;}

// The tab operations of the existing tool preparation, one per toolbar family.
struct Family{
    const char* name;
    bool(*press)(const json&,json&,std::string&);
};
const Family families[]={
    {"Buildings",game::native_tool_prepare::prepare_buildings_tab},
    {"Network",game::native_tool_prepare::prepare_network_tab},
    {"Scenery",game::native_tool_prepare::prepare_scenery_tab},
    {"Terrain",game::native_tool_prepare::prepare_terrain_tab},
    {"Interact",game::native_tool_prepare::prepare_interact_tab},
};
const Family* family_of(const std::string& name){
    for(const auto& family:families)if(name==family.name)return &family;
    return nullptr;
}

// The identity the tool preparation requires: the loaded world's epoch and generation and its snapshot.
bool tab_context(const std::string& token,json& context,std::string& error){
    game::building_mixed_identity::opened_file::CurrentWorld world;
    if(!game::native_open_runtime::read_current_world(world,error))return false;
    const auto snapshot=net::current_snapshot_id();
    if(snapshot.empty()||!world.world||!world.state)return fail(error,"No world is loaded");
    context={{"acceptance_token",token},{"snapshot_uuid",snapshot},
        {"expected_world_epoch",world.world_epoch},{"expected_generation",world.generation}};
    return true;
}

// Presses a family tab once, unless it is already active, and reads it back.
// result: tab, was_active, pressed, confirmed, ready, pending, cause, node.
bool select_tab(const ui_tree::Node& tab,const std::string& token,json& result,std::string& error){
    const auto* family=family_of(tab.name);
    if(!family)return fail(error,"Tab "+tab.name+" has no native press path");
    result["tab"]=tab.name;result["was_active"]=tab.has_active&&tab.active;
    if(tab.has_active&&tab.active){
        // An active tab is never pressed again; the request is already satisfied.
        result["pressed"]=false;result["confirmed"]=true;result["ready"]=true;result["pending"]=false;
        return true;
    }
    json context,receipt=json::object();
    if(!tab_context(token,context,error))return false;
    result["pressed"]=true;result["confirmed"]=false;result["ready"]=false;result["pending"]=false;
    const bool ok=family->press(context,receipt,error);
    result["receipt"]=receipt;
    result["confirmed"]=ok&&receipt.value("confirmed",false);
    result["ready"]=ok&&receipt.value("tab_ready",false);
    result["pending"]=ok&&receipt.value("tab_pending",false);
    result["cause"]=receipt.value("cause",std::string());
    return ok;
}

const ui_tree::Node* tab_of_family(const std::vector<ui_tree::Node>& nodes,const std::string& family){
    for(const auto& node:nodes)if(node.kind=="tab"&&node.name==family&&node.visible)return &node;
    return nullptr;
}

json active_tabs(const std::vector<ui_tree::Node>& nodes){
    json out=json::array();
    for(const auto& node:nodes)if(node.kind=="tab"&&node.has_active&&node.active)out.push_back({{"id",node.id},{"bar",node.parent},{"name",node.name}});
    return out;
}

// Bytes at an element's native object as hex.
// follow >= 0 dumps the object that the pointer field at that offset points to instead.
bool raw_bytes(const ui_tree::Node& node,size_t count,int64_t follow,json& result,std::string& error){
    native_memory::ProcessMemory memory;
    std::vector<unsigned char> bytes(count);
    uintptr_t address=node.address;
    if(follow>=0){
        if(!memory.copy(node.address+size_t(follow),&address,sizeof(address),error))return false;
        if(!address)return fail(error,"The pointer field at offset "+std::to_string(follow)+" is null");
        result["followed"]=follow;result["address"]=ui_tree::detail::hex(address);
    }
    if(!memory.copy(address,bytes.data(),bytes.size(),error))return false;
    static const char digits[]="0123456789abcdef";
    std::string hex;
    for(const auto byte:bytes){hex+=digits[byte>>4];hex+=digits[byte&15];}
    result["id"]=node.id;result["type"]=node.type;result["bytes"]=count;result["hex"]=hex;
    return true;
}

bool ui_list(const json& args,json& result,std::string& error){
    Tree tree;
    if(!read_tree(tree,error))return false;
    const std::string bar=args.value("bar",std::string());
    const bool visible_only=args.value("visible_only",false);
    json nodes=json::array();
    for(const auto& node:tree.nodes){
        if(visible_only&&!node.visible)continue;
        if(!bar.empty()){
            const auto prefix="bar:"+bar;
            if(node.id!=prefix&&node.id.compare(0,prefix.size()+1,prefix+"/")!=0)continue;
        }
        nodes.push_back(node_json(node,tree));
    }
    result["count"]=nodes.size();result["nodes"]=std::move(nodes);result["problems"]=problems_json(tree);
    result["root"]={{"w",tree.geometry.root_w},{"h",tree.geometry.root_h}};
    int width=0,height=0;std::string window_error;
    if(window_size(width,height,window_error))result["window"]={{"w",width},{"h",height}};
    else result["window_error"]=window_error;
    return true;
}

bool ui_state(const json& args,json& result,std::string& error){
    Tree tree;
    if(!read_tree(tree,error))return false;
    const auto* node=ui_tree::find(tree.nodes,args.at("id").get<std::string>());
    if(!node)return fail(error,"UI element "+args.at("id").get<std::string>()+" is not in the tree");
    result["node"]=node_json(*node,tree);
    return true;
}

bool ui_raw(const json& args,json& result,std::string& error){
    Tree tree;
    if(!read_tree(tree,error))return false;
    const auto* node=ui_tree::find(tree.nodes,args.at("id").get<std::string>());
    if(!node)return fail(error,"UI element "+args.at("id").get<std::string>()+" is not in the tree");
    return raw_bytes(*node,size_t(args.value("bytes",int64_t{256})),args.value("follow",int64_t{-1}),result,error);
}

json cursor_of(const json& tool_state){return tool_state.contains("cursor")?tool_state.at("cursor"):json(nullptr);}
bool state_tool_state(json& result,std::string& error);

// A control below a content pane is pressed with one synthetic click at its centre through the pointer input of
// the test window. The gesture runs over the next frames, so the result is queued, never confirmed here: the
// caller reads the effect (state_tool cursor) and never presses again.
bool click_control(const ui_tree::Node& node,const Tree& tree,const std::string& token,json& result,std::string& error){
    for(auto walk=&node;walk;){
        if(!walk->visible)return fail(error,"UI element "+walk->id+" is not shown; its toolbar is closed or its tab is not selected");
        walk=walk->parent.empty()?nullptr:ui_tree::find(tree.nodes,walk->parent);
    }
    if(!node.clickable)return fail(error,"UI element "+node.id+" is not clickable");
    int width=0,height=0;double x=0,y=0;
    if(!window_size(width,height,error)||!ui_tree::center(node,tree.geometry,width,height,x,y,error))return false;
    json gesture={{"token",token},{"action","click"},{"x",x},{"y",y}},receipt,state;
    std::string state_error;
    // The cursor behavior before the press is what the caller compares against to confirm the effect.
    result["cursor_before"]=state_tool_state(state,state_error)?cursor_of(state):json(nullptr);
    try{
        if(!game::pointer_input::queue(gesture,receipt,error))return false;
    }catch(const std::exception& cause){
        return fail(error,std::string("The pointer gesture was refused: ")+cause.what());
    }
    result["pressed"]=true;result["queued"]=true;result["confirmed"]=false;
    result["gesture"]=receipt;result["center"]={{"x",x},{"y",y}};
    return true;
}

bool ui_click(const json& args,json& result,std::string& error){
    result["confirmed"]=false;
    Tree tree;
    if(!read_tree(tree,error))return false;
    const auto id=args.at("id").get<std::string>();
    const auto* node=ui_tree::find(tree.nodes,id);
    if(!node)return fail(error,"UI element "+id+" is not in the tree");
    result["before"]=node_json(*node,tree);
    const auto token=args.at("token").get<std::string>();
    if(node->kind=="child")return click_control(*node,tree,token,result,error);
    if(node->kind!="tab")return fail(error,"UI element "+id+" is a "+node->kind+"; only tabs and the controls below a content pane can be pressed");
    if(!node->visible||!node->clickable)return fail(error,"UI element "+id+" is not visible and clickable");
    const bool ok=select_tab(*node,token,result,error);
    Tree after;
    std::string read_error;
    if(read_tree(after,read_error)){
        if(const auto* now=ui_tree::find(after.nodes,id))result["after"]=node_json(*now,after);
    }else result["after_error"]=read_error;
    return ok;
}

// The slots of a family: the direct children of its content pane that carry a name or an icon child, in order.
std::vector<const ui_tree::Node*> slots_of(const Tree& tree,const std::string& family){
    const std::string content="bar:Edit/content:"+family;
    std::vector<const ui_tree::Node*> slots;
    for(const auto& node:tree.nodes)if(node.kind=="child"&&node.parent==content)slots.push_back(&node);
    return slots;
}


bool tool_select(const json& args,json& result,std::string& error){
    result["confirmed"]=false;
    Tree tree;
    if(!read_tree(tree,error))return false;
    const auto family=args.at("family").get<std::string>();
    const auto* tab=tab_of_family(tree.nodes,family);
    if(!tab)return fail(error,"Toolbar family "+family+" has no visible tab");
    if(!tab->clickable)return fail(error,"Toolbar family "+family+" is not clickable");
    result["family"]=family;
    const auto token=args.at("token").get<std::string>();
    const bool ok=select_tab(*tab,token,result,error);
    Tree after;
    std::string read_error;
    json slots=json::array();
    if(read_tree(after,read_error)){
        for(const auto* node:slots_of(after,family))slots.push_back(node_json(*node,after));
    }else result["after_error"]=read_error;
    result["slots"]=slots;
    if(!ok)return false;
    if(!args.contains("slot"))return true;
    // The tab is selected; the slot gets one click through its content pane. The family tab press and the slot
    // click share the token only through the pointer gesture, so a tab that was just pressed and is not ready
    // yet is refused before any click is queued.
    const auto slot=args.at("slot").get<int64_t>();
    result["slot"]=slot;result["slot_pressed"]=false;result["confirmed"]=false;
    if(!result.value("ready",false))return fail(error,"Tab "+family+" is not ready yet; call again once it is selected");
    const auto list=slots_of(after,family);
    if(size_t(slot)>=list.size())return fail(error,"Family "+family+" has "+std::to_string(list.size())+" slots; slot "+std::to_string(slot)+" does not exist");
    json click=json::object();
    if(!click_control(*list[size_t(slot)],after,token,click,error))return false;
    result["slot_id"]=list[size_t(slot)]->id;result["slot_pressed"]=true;result["queued"]=true;result["gesture"]=click.at("gesture");
    result["cursor_before"]=click.at("cursor_before");
    result["center"]=click.at("center");
    return true;
}

bool api_describe(const json&,json& result,std::string&){
    result=describe();
    return true;
}

bool state_world(const json&,json& result,std::string&){
    const auto ordered=game::ordered_startup::status();
    for(const char* key:{"phase","selected","bound","started","failure"})if(ordered.contains(key))result[key]=ordered.at(key);
    if(ordered.contains("native_steps"))result["native_steps"]=ordered.at("native_steps");
    result["snapshot_uuid"]=net::current_snapshot_id();
    game::building_mixed_identity::opened_file::CurrentWorld world;
    std::string error;
    if(game::native_open_runtime::read_current_world(world,error)){
        result["loaded"]=world.world&&world.state;
        result["world_epoch"]=world.world_epoch;result["generation"]=world.generation;
    }else{
        result["loaded"]=false;result["read_error"]=error;
    }
    return true;
}

bool state_session(const json&,json& result,std::string&){
    const auto ordered=game::ordered_startup::status();
    result["role"]=Config::instance().is_host?"host":"client";
    result["connected"]=net::session_wire::connected();
    result["peer_count"]=net::session_wire::peers();
    result["snapshot"]=net::snapshot_progress();
    for(const char* key:{"phase","selected","bound","started","failure","failed_phase"})if(ordered.contains(key))result[key]=ordered.at(key);
    return true;
}

bool state_digest(const json&,json& result,std::string&){
    const auto barrier=game::typed_action_runtime::ordered_snapshot_status();
    result["state_digest"]=barrier.contains("state_digest")?barrier.at("state_digest"):json(nullptr);
    result["runtime_failure"]=barrier.value("runtime_failure",std::string());
    return true;
}

bool state_tool_state(json& result,std::string& error){
    Tree tree;
    if(!read_tree(tree,error))return false;
    result["active_tabs"]=active_tabs(tree.nodes);
    result["problems"]=problems_json(tree);
    native_memory::ProcessMemory memory;
    uintptr_t cursor=0,current=0,desired=0,point=0;
    std::string cursor_error;
    json cursor_state=json::object();
    auto type_of=[&](uintptr_t behavior,const char* key){
        if(!behavior){cursor_state[key]=nullptr;return true;}
        if(!memory.copy(behavior,&point,sizeof(point),cursor_error))return false;
        cursor_state[key]=point>tree.image?json(ui_tree::detail::hex(point-tree.image)):json("foreign");
        return true;
    };
    if(memory.copy(tree.image+cursor_global,&cursor,sizeof(cursor),cursor_error)&&cursor&&
       memory.copy(cursor,&point,sizeof(point),cursor_error)&&point==tree.image+cursor_type&&
       memory.copy(cursor+0x190,&current,sizeof(current),cursor_error)&&memory.copy(cursor+0x198,&desired,sizeof(desired),cursor_error)&&
       type_of(current,"current")&&type_of(desired,"desired")){
        cursor_state["idle_default"]=current==desired&&current&&cursor_state["current"]==ui_tree::detail::hex(default_behavior);
        result["cursor"]=cursor_state;
    }else{
        result["cursor"]=nullptr;
        result["cursor_error"]=cursor_error.empty()?"Cursor object is not the original class":cursor_error;
    }
    return true;
}

bool state_tool(const json&,json& result,std::string& error){return state_tool_state(result,error);}

void log_to_plugin(Level level,const std::string& message){
    switch(level){
    case Level::Info:LOG_INFO("{}",message);break;
    case Level::Warn:LOG_WARN("{}",message);break;
    case Level::Error:LOG_ERROR("{}",message);break;
    }
}
}

Registry& game_registry(){
    static Registry registry=[]{
        Registry created([]{return mt2mp::lab::unlocked();},log_to_plugin);
        const std::pair<const char*,Handler> handlers[]={
            {"api_describe",api_describe},{"ui_list",ui_list},{"ui_state",ui_state},{"ui_click",ui_click},{"ui_raw",ui_raw},
            {"tool_select",tool_select},{"state_world",state_world},{"state_session",state_session},
            {"state_digest",state_digest},{"state_tool",state_tool}};
        for(const auto& [name,handler]:handlers)created.bind(name,handler);
        for(const auto& name:created.unbound())LOG_ERROR("[LabApi] Declared operation {} has no handler",name);
        return created;
    }();
    return registry;
}
}
