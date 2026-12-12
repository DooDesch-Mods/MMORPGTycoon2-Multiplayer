#include "../src/lab/ui_tree.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>

using namespace mt2mp::lab::ui_tree;
namespace L=mt2mp::lab::ui_tree::layout;

unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause+" (check "+std::to_string(checks)+")");}

// A sparse fake process image: every mapped block is a byte vector at a fixed address.
struct Fake{
    std::map<uintptr_t,std::vector<unsigned char>> blocks;
    uintptr_t next=0x30000000;
    static constexpr uintptr_t image=0x10000000;

    Fake(){map(image+L::registry,64);}
    void map(uintptr_t address,size_t size){blocks[address].assign(size,0);}
    uintptr_t alloc(size_t size){const auto address=next;next+=(size+0xff)&~size_t(0xff);map(address,size);return address;}
    std::pair<const uintptr_t,std::vector<unsigned char>>* block_of(uintptr_t address,size_t size){
        auto it=blocks.upper_bound(address);
        if(it==blocks.begin())return nullptr;
        --it;
        return address+size<=it->first+it->second.size()?&*it:nullptr;
    }
    template<class T>void put(uintptr_t address,const T& value){
        auto* block=block_of(address,sizeof value);
        if(!block)throw std::runtime_error("fake write outside a block");
        std::memcpy(&block->second[address-block->first],&value,sizeof value);
    }
    bool copy(uintptr_t address,void* out,size_t size,std::string& error){
        auto* block=block_of(address,size);
        if(!block){error="unreadable memory";return false;}
        std::memcpy(out,&block->second[address-block->first],size);
        return true;
    }
    uintptr_t text(const std::string& value){
        const auto data=alloc(value.size()+1);
        std::memcpy(&blocks[data][0],value.c_str(),value.size()+1);
        return data;
    }
    void set_text(uintptr_t object,size_t offset,const std::string& value){
        put<uintptr_t>(object+offset,text(value));
        put<uint64_t>(object+offset+8,value.size());
    }
    void set_array(uintptr_t object,size_t offset,const std::vector<uintptr_t>& items){
        const auto data=alloc(items.size()*8+8);
        for(size_t i=0;i<items.size();++i)put<uintptr_t>(data+i*8,items[i]);
        put<uintptr_t>(object+offset+8,data);
        put<int32_t>(object+offset+16,int32_t(items.size()));
        put<int32_t>(object+offset+20,int32_t(items.size()));
    }
    uintptr_t pane(uintptr_t point_rva,const std::string& name,bool visible,bool clickable,size_t name_offset=L::name){
        const auto object=alloc(0x600);
        put<uintptr_t>(object,image+point_rva);
        put<uint8_t>(object+L::visible,visible?1:0);
        put<uint8_t>(object+L::clickable,clickable?1:0);
        if(!name.empty())set_text(object,name_offset,name);
        return object;
    }
    uintptr_t tab(const std::string& name,bool active,bool visible=true,bool clickable=true){
        const auto object=pane(L::tab_type,name,visible,clickable,L::tab_name);
        put<uint8_t>(object+L::active,active?1:0);
        set_text(object,L::command,"ActionBar Edit SelectContent \""+name+"\"");
        return object;
    }
    void registry(const std::vector<uintptr_t>& bars){set_array(image,L::registry,bars);}
};

std::vector<Node> read_all(Fake& fake,std::vector<std::string>* problems=nullptr,Geometry* out=nullptr){
    std::vector<Node> nodes;std::vector<std::string> found;std::string error;Geometry geometry;
    require(read(fake,Fake::image,nodes,found,geometry,error),"tree read: "+error);
    if(problems)*problems=found;
    if(out)*out=geometry;
    return nodes;
}

void edit_bar(){
    Fake fake;
    const auto buildings=fake.tab("Buildings",true),network=fake.tab("Network",false),hidden=fake.tab("Interact",false,false,false);
    const auto slot_a=fake.pane(0x1700000,"Houses",true,true),slot_b=fake.pane(0x1700000,"",true,false);
    const auto content=fake.pane(L::content_type,"Buildings",true,false);
    fake.set_array(content,L::children,{slot_a,slot_b});
    const auto other_content=fake.pane(L::content_type,"Network",false,false);
    const auto bar=fake.pane(L::bar_type,"Edit",true,false);
    fake.put<uint8_t>(bar+L::locked,0);
    fake.set_array(bar,L::tabs,{buildings,network,hidden});
    fake.set_array(bar,L::contents,{content,other_content});
    fake.set_array(bar,L::children,{buildings,network,hidden,content,other_content});
    fake.registry({bar});

    std::vector<std::string> problems;
    const auto nodes=read_all(fake,&problems);
    require(problems.empty(),"a complete bar reads without problems");
    require(find(nodes,"bar:Edit")&&find(nodes,"bar:Edit")->kind=="bar"&&find(nodes,"bar:Edit")->visible,"the bar is listed");
    const auto* tab=find(nodes,"bar:Edit/tab:Buildings");
    require(tab&&tab->kind=="tab"&&tab->has_active&&tab->active&&tab->clickable&&tab->visible,"the active tab has its flags");
    require(tab->parent=="bar:Edit"&&tab->command=="ActionBar Edit SelectContent \"Buildings\"","the tab names its parent and command");
    require(find(nodes,"bar:Edit/tab:Network")&&!find(nodes,"bar:Edit/tab:Network")->active,"the inactive tab is listed inactive");
    require(find(nodes,"bar:Edit/tab:Interact")&&!find(nodes,"bar:Edit/tab:Interact")->visible,"a hidden tab stays listed as not visible");
    require(find(nodes,"bar:Edit/content:Buildings")&&find(nodes,"bar:Edit/content:Buildings")->kind=="content","content panes are listed");
    // Tabs and contents are also bar children; each element appears once.
    size_t buildings_tabs=0;
    for(const auto& node:nodes)if(node.name=="Buildings"&&node.kind=="tab")++buildings_tabs;
    require(buildings_tabs==1,"an element that is both tab and child is listed once");
    const auto* named=find(nodes,"bar:Edit/content:Buildings/1700000:Houses");
    require(named&&named->kind=="child"&&named->clickable&&named->parent=="bar:Edit/content:Buildings","a named slot is addressed by its class and name");
    const auto* unnamed=find(nodes,"bar:Edit/content:Buildings/1700000:1");
    require(unnamed&&!unnamed->clickable&&unnamed->name.empty(),"an unnamed slot is addressed by its ordinal");
    const auto json_tab=to_json(*tab);
    require(json_tab.at("active")==true&&json_tab.at("command")=="ActionBar Edit SelectContent \"Buildings\""&&json_tab.at("kind")=="tab","tab json");
    require(!to_json(*named).contains("active")&&!to_json(*named).contains("command"),"a control has no tab fields");
    require(to_json(*find(nodes,"bar:Edit")).at("locked")==false,"a bar reports locked");
    require(find(nodes,"bar:Edit/tab:Missing")==nullptr,"an unknown id is not found");
}

void stable_ids(){
    Fake fake;
    const auto first=fake.tab("Buildings",false),second=fake.tab("Buildings",false);
    const auto bar=fake.pane(L::bar_type,"Edit Bar",true,false);
    fake.set_array(bar,L::tabs,{first,second});
    fake.set_array(bar,L::contents,{});
    fake.set_array(bar,L::children,{});
    const auto unnamed=fake.pane(L::bar_type,"",true,false);
    fake.set_array(unnamed,L::tabs,{});fake.set_array(unnamed,L::contents,{});fake.set_array(unnamed,L::children,{});
    fake.registry({bar,unnamed});
    const auto nodes=read_all(fake);
    require(find(nodes,"bar:Edit_Bar/tab:Buildings")&&find(nodes,"bar:Edit_Bar/tab:Buildings#2"),"duplicate names get a numbered suffix and no space");
    require(find(nodes,"bar:1"),"an unnamed bar is addressed by its registry index");
    const auto again=read_all(fake);
    require(nodes.size()==again.size()&&nodes.front().id==again.front().id,"ids repeat across reads");
}

void damaged_objects(){
    Fake fake;
    const auto good=fake.tab("Buildings",true);
    // A tab whose class is not a game class, a tab pointer into unmapped memory and an unreadable name.
    const auto foreign=fake.pane(0,"Foreign",true,true,L::tab_name);
    fake.put<uintptr_t>(foreign,0x1234);
    const auto nameless=fake.tab("",false);
    const auto bar=fake.pane(L::bar_type,"Edit",true,false);
    fake.set_array(bar,L::tabs,{good,foreign,0x7000000000,nameless});
    fake.set_array(bar,L::contents,{});
    fake.set_array(bar,L::children,{});
    fake.registry({bar});
    std::vector<std::string> problems;
    const auto nodes=read_all(fake,&problems);
    require(find(nodes,"bar:Edit/tab:Buildings"),"the readable tab survives its damaged siblings");
    require(find(nodes,"bar:Edit/tab:")&&find(nodes,"bar:Edit/tab:")->name.empty(),"an unreadable name does not drop the element");
    size_t classes=0,unreadable=0;
    for(const auto& problem:problems){
        if(problem.find("no game class")!=std::string::npos)++classes;
        if(problem.find("unreadable memory")!=std::string::npos)++unreadable;
    }
    require(classes==1&&unreadable>=1,"each damaged element is reported once with its cause");

    Fake empty;
    std::vector<Node> nodes_out;std::vector<std::string> problems_out;std::string error;Geometry unused;
    empty.put<int32_t>(Fake::image+L::registry+16,-1);
    require(!read(empty,Fake::image,nodes_out,problems_out,unused,error)&&error.find("bound")!=std::string::npos,"a damaged registry fails with its cause");
    Fake unmapped;
    unmapped.blocks.clear();
    require(!read(unmapped,Fake::image,nodes_out,problems_out,unused,error)&&error.find("unreadable")!=std::string::npos,"an unreadable registry fails with its cause");
}

void bounded_walk(){
    Fake fake;
    // A control that lists itself and its parent as children must not loop.
    const auto content=fake.pane(L::content_type,"Buildings",true,false);
    const auto loop=fake.pane(0x1700000,"Loop",true,true);
    fake.set_array(loop,L::children,{loop,content});
    fake.set_array(content,L::children,{loop});
    const auto bar=fake.pane(L::bar_type,"Edit",true,false);
    fake.set_array(bar,L::tabs,{});
    fake.set_array(bar,L::contents,{content});
    fake.set_array(bar,L::children,{content});
    fake.registry({bar});
    const auto nodes=read_all(fake);
    require(nodes.size()==3,"a cyclic control tree is read once per object");

    // Depth: a chain of controls stops at the depth limit.
    Fake chain;
    uintptr_t parent=chain.pane(L::bar_type,"Edit",true,false);
    chain.set_array(parent,L::tabs,{});chain.set_array(parent,L::contents,{});
    const auto bar_object=parent;
    for(int level=0;level<12;++level){
        const auto child=chain.pane(0x1700000,"c"+std::to_string(level),true,true);
        chain.set_array(parent,L::children,{child});
        parent=child;
    }
    chain.set_array(parent,L::children,{});
    chain.registry({bar_object});
    const auto chained=read_all(chain);
    require(chained.size()==size_t(L::max_depth)+1,"the walk stops at the depth limit");
}

void set_rect(Fake& fake,uintptr_t object,float x,float y,float w,float h){
    fake.put<std::array<float,2>>(object+L::position,{x,y});
    fake.put<std::array<float,2>>(object+L::size,{w,h});
}

// Positions are relative to the parent; the bar sits in the root pane, whose size is the layout area.
void geometry(){
    Fake fake;
    const auto slot=fake.pane(0x16e1560,"Build Ramp",true,true);
    set_rect(fake,slot,62,9,44,44);
    const auto empty_slot=fake.pane(0x16e1560,"",true,true);   // no size: no rectangle
    const auto content=fake.pane(L::content_type,"Terrain",true,false);
    set_rect(fake,content,4,44,653,62);
    fake.set_array(content,L::children,{slot,empty_slot});
    const auto tab=fake.tab("Terrain",false);
    set_rect(fake,tab,529,4,70,38);
    const auto bar=fake.pane(L::bar_type,"Edit",true,false);
    set_rect(fake,bar,5,659.5f,653,110);
    fake.set_array(bar,L::tabs,{tab});
    fake.set_array(bar,L::contents,{content});
    fake.set_array(bar,L::children,{});
    fake.registry({bar});

    std::vector<std::string> problems;Geometry geometry;
    const auto nodes=read_all(fake,&problems,&geometry);
    require(problems.empty(),"a bar with rectangles reads without problems");
    require(geometry.root_w==0&&geometry.root_h==774.5f,"the layout height is the bar bottom plus its margin");
    const auto* bar_node=find(nodes,"bar:Edit");
    require(bar_node&&bar_node->has_rect&&bar_node->x==5&&bar_node->y==659.5f&&bar_node->w==653&&bar_node->h==110,"a bar is placed in the root");
    const auto* tab_node=find(nodes,"bar:Edit/tab:Terrain");
    require(tab_node&&tab_node->has_rect&&tab_node->x==534&&tab_node->y==663.5f,"a tab is placed relative to its bar");
    const auto* slot_node=find(nodes,"bar:Edit/content:Terrain/16e1560:Build_Ramp");
    require(slot_node&&slot_node->has_rect&&slot_node->x==71&&slot_node->y==712.5f&&slot_node->w==44&&slot_node->h==44,"a slot adds the bar and content origins");
    const auto* unsized=find(nodes,"bar:Edit/content:Terrain/16e1560:1");
    require(unsized&&!unsized->has_rect&&!to_json(*unsized).contains("layout"),"an element without a size has no rectangle");
    require(to_json(*slot_node).at("layout").at("x")==71,"the rectangle is in the node json");

    double x=0,y=0;std::string error;
    require(center(*slot_node,geometry,1376,774,x,y,error)&&std::abs(x-93*774.0/774.5)<1e-6&&std::abs(y-734.5*774.0/774.5)<1e-6,"the centre scales with the window height");
    require(center(*slot_node,geometry,1280,720,x,y,error)&&std::abs(x-93*720.0/774.5)<1e-6&&std::abs(y-734.5*720.0/774.5)<1e-6,"the centre follows the window scale");
    Geometry wide=geometry;wide.root_w=1376;
    require(center(*slot_node,wide,1280,720,x,y,error)&&std::abs(x-93*1280.0/1376)<1e-6,"a known root width sets the horizontal scale");
    require(!center(*slot_node,wide,1280,900,x,y,error)&&error.find("scale differs")!=std::string::npos,"axes that disagree on the scale are refused");
    require(!center(*unsized,geometry,1280,720,x,y,error)&&error.find("no readable rectangle")!=std::string::npos,"no centre without a rectangle");
    require(!center(*slot_node,Geometry{},1280,720,x,y,error)&&error.find("root size")!=std::string::npos,"no centre without a layout height");
    Fake hidden_bar;
    const auto hidden=hidden_bar.pane(L::bar_type,"Edit",false,false);set_rect(hidden_bar,hidden,5,659.5f,653,110);
    hidden_bar.set_array(hidden,L::tabs,{});hidden_bar.set_array(hidden,L::contents,{});hidden_bar.set_array(hidden,L::children,{});
    hidden_bar.registry({hidden});
    Geometry none;read_all(hidden_bar,nullptr,&none);
    require(none.root_h==0,"a bar that is not shown gives no layout height");
    Node outside=*slot_node;outside.y=2000;
    require(!center(outside,geometry,1376,774,x,y,error)&&error.find("outside the window")!=std::string::npos,"a centre outside the window is refused");
}

int main()try{
    geometry();
    edit_bar();
    stable_ids();
    damaged_objects();
    bounded_walk();
    std::cout<<checks<<" lab ui tree cases passed\n";
    return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
