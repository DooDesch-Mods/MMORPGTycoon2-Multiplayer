#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace mt2mp::game::lobby_ui {
inline constexpr size_t page_size=2;
inline constexpr int window_width=920,window_height=560;
struct Widget {
    std::string id,type,text,group;
    int x=0,y=0,width=0,height=0,max_length=0;
    bool visible=true,disabled=false;
    std::string style="button",tone,asset;
    int size=16;
};

// A sprite of the package. The window cannot animate a control, so animation swaps these paths.
inline std::string sprite(const std::string& name){return "assets/lobby/"+name+".png";}

inline std::vector<uint64_t> ordered_members(std::vector<uint64_t> members,uint64_t host){
    std::sort(members.begin(),members.end(),[host](uint64_t a,uint64_t b){
        if((a==host)!=(b==host))return a==host;
        return a<b;
    });
    return members;
}

// The native window draws panels first and then every other control in ID order, so a background
// image needs an ID that sorts before what lies on it ("a_card0" before "avatar0").
// The locked layout is fixed for the process: a too-old Framework cannot change while the game runs.
inline std::map<std::string,Widget> make_layout(bool locked=false){
    std::map<std::string,Widget> result;
    auto add=[&](const std::string& id,const char* type,int x,int y,int width,int height,const char* text,const char* group,int size=16)->Widget& {
        Widget value{id,type,text,group,x,y,width,height};value.size=size;
        return result.emplace(id,std::move(value)).first->second;
    };
    auto icon=[&](const std::string& id,int x,int y,int width,int height,const char* key,const char* group){
        add(id,"image",x,y,width,height,"",group).asset=key;
    };
    auto picture=[&](const std::string& id,int x,int y,int width,int height,const char* name,const char* group)->Widget& {
        auto& value=add(id,"image",x,y,width,height,"",group);value.text=sprite(name);return value;
    };
    auto panel=[&](const std::string& id,int x,int y,int width,int height,const char* group){
        add(id,"panel",x,y,width,height,"",group).tone="subtle";
    };

    add("status","text",16,8,888,20,"","report",14);
    add("report_heading","text",16,32,888,32,"Report a multiplayer problem","report",24);
    add("report_intro","text",16,76,888,66,
        "Versions, recent errors and multiplayer actions are attached. Save files, chat, screenshots and Steam account IDs are not sent.\nPrivate diagnostic data is kept for 30 days. A public issue may hold an anonymous summary. Your description stays private.","report",14).tone="muted";
    add("report_hint","text",16,154,888,24,"What happened? (optional)","report");
    add("report_comment","input",16,182,888,48,"","report").max_length=1000;
    add("report_auto","button",16,250,888,40,"Automatic technical reports: Off","report").style="quiet";
    add("report_state","text",16,304,888,28,"Preparing report...","report",14);
    add("report_send","button",16,348,440,40,"Send report privately","report");
    add("report_back","button",472,348,432,40,"Back to Multiplayer","report").style="quiet";

    // Header: one place says what happens right now.
    // Shows the multiplayer icon while idle and a spinner while something runs.
    picture("spinner",24,20,48,48,"spin_00","shell");
    add("load_status","text",84,18,532,34,"Play together","shell",26);
    add("load_detail","text",84,54,532,44,"","shell").tone="muted";
    auto& alert=add("alert","text",84,54,532,44,"","shell");alert.tone="error";alert.visible=false;
    add("invite_accept","button",632,20,128,40,"Join","shell").visible=false;
    auto& dismiss=add("invite_dismiss","button",768,20,128,40,"Not now","shell");dismiss.style="quiet";dismiss.visible=false;
    add("session_id","text",632,68,264,20,"","shell",14).tone="muted";

    // Footer.
    add("leave","button",24,504,188,40,"Leave lobby","shell").style="quiet";
    auto& cancel=add("cancel","button",24,504,188,40,"Cancel","shell");cancel.style="quiet";cancel.visible=false;
    // Lies behind the primary button and pulses when everyone is ready.
    picture("glow",624,484,280,68,"glow_0","shell").visible=false;
    add("build_version","text",228,516,180,20,"","shell",14).tone="muted";
    add("report","button",416,504,176,40,"Report a problem","shell").style="quiet";
    add("start","button",632,492,264,52,"Start together","shell",20).visible=false;
    add("ready","button",632,492,264,52,"I'm ready","shell",20).visible=false;

    panel("entry_host_panel",24,108,428,308,"entry");
    panel("entry_find_panel",468,108,428,308,"entry");
    icon("entry_host_icon",48,132,64,64,"host","entry");
    icon("entry_find_icon",492,132,64,64,"world","entry");
    add("entry_host_title","text",128,138,308,30,"Host a world","entry",22);
    add("entry_find_title","text",572,138,308,30,"Join friends","entry",22);
    add("entry_host_detail","text",128,172,308,48,"Load a save or start fresh.\nUp to 4 players.","entry").tone="muted";
    add("entry_find_detail","text",572,172,308,48,"Find public games or\nuse a lobby ID.","entry").tone="muted";
    add("host","button",48,280,380,52,"Host for friends","entry",20);
    add("host_public","button",48,350,380,40,"Host publicly","entry").style="quiet";
    add("search","button",492,280,380,52,"Find public games","entry",20);
    add("lobby_id_hint","text",492,358,72,24,"Lobby ID","entry",14).tone="muted";
    add("lobby_id","input",568,350,208,40,"","entry").max_length=20;
    add("join","button",784,350,88,40,"Join","entry").style="quiet";
    add("entry_hint","text",24,442,872,28,"Got a Steam invite? Accept it in Steam and you join right away.","entry").tone="muted";

    add("players_heading","text",24,92,432,28,"Party","party",20);
    for(size_t i=0;i<4;++i){
        const int y=124+int(i)*80;const auto n=std::to_string(i);
        picture("a_card"+n,24,y,432,72,"card_empty","party");
        icon("avatar"+n,36,y+8,56,56,"person","party");
        add("player"+n,"text",108,y+15,268,48,"Open slot","party",18);
        add("slot_invite"+n,"button",296,y+18,144,36,"Invite","party").style="quiet";
    }
    add("invite","button",24,448,432,40,"Invite Steam friends","party");

    panel("load_panel",480,92,416,148,"session");
    icon("world_icon",496,108,48,48,"world","session");
    add("world","text",556,110,324,56,"Your world","session",20);
    picture("bar",492,194,392,14,"bar_00","session").visible=false;
    add("pick","button",496,188,200,36,"Choose a world","session");
    add("chat_status","text",480,254,416,22,"Chat","session");
    panel("chat_panel",480,280,416,124,"session");
    add("chat_transcript","text",492,286,392,112,"","session",14);
    add("chat_input","input",480,412,324,36,"","session").max_length=240;
    add("chat_send","button",812,412,84,36,"Send","session");

    add("list_status","text",24,92,872,28,"Public lobbies","browser").tone="muted";
    for(size_t i=0;i<page_size;++i){
        const int y=128+int(i)*96;const auto n=std::to_string(i);
        panel("list_panel"+n,24,y,872,84,"browser");
        icon("list_icon"+n,44,y+18,48,48,"world","browser");
        add("list_text"+n,"text",108,y+16,560,56,"","browser",18);
        add("list"+n,"button",696,y+22,180,40,"Join","browser");
    }
    add("new_world","button",24,328,872,44,"Create a new world","picker").style="quiet";
    add("list_refresh","button",24,388,180,40,"Refresh","browser").style="quiet";
    add("list_previous","button",216,388,140,40,"Previous","browser").style="quiet";
    add("list_next","button",368,388,140,40,"Next","browser").style="quiet";
    add("list_back","button",24,504,188,40,"Back","find").style="quiet";

    if(locked){
        // The Framework draws a disabled button with its normal white label and cannot disable an input, so the
        // locked controls become dimmed text. They keep their IDs so every state update still applies.
        for(const char* id:{"host","host_public","search","join"}){
            auto& control=result.at(id);
            control.type="text";control.tone="muted";control.disabled=true;
            control.x+=10;control.y+=(control.height-22)/2;control.width-=20;control.height=22;
        }
        // The Lobby ID field turns into the backing that also carries the Join text.
        auto& lobby_id=result.at("lobby_id");
        lobby_id.type="panel";lobby_id.tone="subtle";lobby_id.max_length=0;lobby_id.width=872-lobby_id.x;
        result.at("lobby_id_hint").tone="muted";
    }
    return result;
}
}
