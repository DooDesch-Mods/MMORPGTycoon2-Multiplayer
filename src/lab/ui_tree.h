#pragma once
#include "vendor/nlohmann/json.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

// Reads the native UI tree of the pinned game executable: the global ActionBar registry, each bar's tabs,
// content panes and children, down to the controls below a content pane. The reader only copies memory
// through M::copy(address,out,size,error) and never calls into the game, so a fake image drives it in tests.
// Offsets come from the original Pane, Tab and ActionBar layout that the tab preparation already verifies.
namespace mt2mp::lab::ui_tree {
using json=nlohmann::json;

namespace layout{
constexpr uintptr_t registry=0x1a41f10;      // vsArray of every ActionBar
constexpr uintptr_t bar_type=0x16e3260;      // ActionBar address point
constexpr uintptr_t tab_type=0x1704720;      // Tab address point
constexpr uintptr_t content_type=0x1723090;  // ActionBar content address point
constexpr uintptr_t image_span=0x3000000;    // an address point further from the image base is not a game class
constexpr size_t name=0x1b0;                 // Pane name (bar, content, generic pane)
constexpr size_t tab_name=0x2c8;
constexpr size_t position=0x110;             // two floats: top-left in the parent's layout units (a tab keeps only this copy)
constexpr size_t size=0x138;                 // two floats: width and height in layout units
constexpr size_t visible=0x69;
constexpr size_t clickable=0x174;
constexpr size_t parent=0x278;
constexpr size_t active=0x360;               // Tab
constexpr size_t command=0x308;              // Tab authored command
constexpr size_t locked=0x377;               // ActionBar
constexpr size_t children=0x2f8;
constexpr size_t contents=0x4e8;
constexpr size_t tabs=0x518;
constexpr size_t bar_bound=64,tab_bound=64,content_bound=64,child_bound=256;
constexpr int max_depth=6;
constexpr size_t max_nodes=4000;
}

struct Node{
    std::string id,kind,name,parent,type,command;
    bool visible=false,clickable=false;
    bool has_active=false,active=false,locked=false;
    uintptr_t address=0;
    // Absolute top-left and size in layout units (the root pane's units); has_rect when both fields were readable.
    bool has_rect=false;
    float x=0,y=0,w=0,h=0;
};

// The layout height the bars are placed in; root_w stays 0 until a width source is known, and the window height
// alone then sets the scale of both axes.
struct Geometry{
    float root_w=0,root_h=0;
};

namespace detail{
template<class M,class T>bool at(M& m,uintptr_t base,size_t offset,T& out,std::string& e){
    if(!base||base>UINTPTR_MAX-offset){e="UI object address out of range";return false;}
    return m.copy(base+offset,&out,sizeof(out),e);
}
// A length-prefixed string span: pointer, then length, terminated in memory.
template<class M>bool text(M& m,uintptr_t base,size_t offset,std::string& out,std::string& e){
    uintptr_t data=0;uint64_t size=0;
    if(!at(m,base,offset,data,e)||!at(m,base,offset+8,size,e))return false;
    if(size>128||!data){e="UI string span invalid";return false;}
    std::array<char,129> value{};
    if(!m.copy(data,value.data(),size_t(size)+1,e))return false;
    if(value[size]||std::memchr(value.data(),0,size_t(size))){e="UI string terminator differs";return false;}
    out.assign(value.data(),size_t(size));return true;
}
template<class M>bool array(M& m,uintptr_t base,size_t offset,size_t bound,std::vector<uintptr_t>& out,std::string& e){
    uintptr_t data=0;int32_t count=0,capacity=0;
    if(!at(m,base,offset+8,data,e)||!at(m,base,offset+16,count,e)||!at(m,base,offset+20,capacity,e))return false;
    if(count<0||size_t(count)>bound||capacity<count||capacity>4096||(count&&!data)||data>UINTPTR_MAX-size_t(count)*8){
        e="UI array bound differs";return false;
    }
    out.resize(size_t(count));
    return out.empty()||m.copy(data,out.data(),out.size()*8,e);
}
inline std::string hex(uint64_t value){
    static const char digits[]="0123456789abcdef";
    std::string out;
    do{out.insert(out.begin(),digits[value&15]);value>>=4;}while(value);
    return out;
}
inline std::string slug(const std::string& value){
    std::string out;
    for(const char c:value)out+=(c==' '||c=='/'||c==':')?'_':c;
    return out;
}

template<class M>struct Reader{
    M& m;uintptr_t image;
    std::vector<Node>& nodes;std::vector<std::string>& problems;Geometry& geometry;
    std::set<uintptr_t> seen;std::map<std::string,int> used;
    std::map<uintptr_t,std::array<float,2>> origin;  // absolute top-left of every object read so far

    void problem(const std::string& where,const std::string& cause){problems.push_back(where+": "+cause);}
    std::string unique(const std::string& base){
        const int count=++used[base];
        return count==1?base:base+"#"+std::to_string(count);
    }
    // The class of an object as its address point's offset from the image; empty when it is not a game class.
    bool type_of(uintptr_t object,uintptr_t& rva,std::string& e){
        uintptr_t point=0;
        if(!at(m,object,0,point,e))return false;
        if(point<=image||point-image>=layout::image_span){e="object has no game class";return false;}
        rva=point-image;return true;
    }
    // Fields every Pane shares. A field that cannot be read stays at its default and is reported.
    bool pane(uintptr_t object,Node& node,size_t name_offset,const std::string& where,uintptr_t parent_object=0){
        std::string e;uintptr_t rva=0;
        if(!type_of(object,rva,e)){problem(where,e);return false;}
        node.address=object;node.type=hex(rva);
        uint8_t flag=0;
        if(at(m,object,layout::visible,flag,e))node.visible=flag==1;else problem(where+".visible",e);
        if(at(m,object,layout::clickable,flag,e))node.clickable=flag==1;else problem(where+".clickable",e);
        if(!text(m,object,name_offset,node.name,e)){node.name.clear();}
        rect(object,node,where,parent_object);
        return true;
    }
    // Position relative to the parent plus the parent's absolute origin; a bar sits in the root pane.
    void rect(uintptr_t object,Node& node,const std::string& where,uintptr_t parent_object){
        std::array<float,2> position{},size{};std::string e;
        if(!at(m,object,layout::position,position,e)||!at(m,object,layout::size,size,e)){problem(where+".rect",e);return;}
        const auto finite=[](float value){return value==value&&value>-1e6f&&value<1e6f;};
        if(!finite(position[0])||!finite(position[1])||!finite(size[0])||!finite(size[1])||size[0]<=0||size[1]<=0)return;
        std::array<float,2> base{0,0};
        if(parent_object){
            const auto found=origin.find(parent_object);
            if(found==origin.end())return;
            base=found->second;
        }
        node.x=base[0]+position[0];node.y=base[1]+position[1];node.w=size[0];node.h=size[1];node.has_rect=true;
        origin[object]={node.x,node.y};
    }
    bool tab(uintptr_t object,Node& node,const std::string& where,uintptr_t parent_object){
        if(!pane(object,node,layout::tab_name,where,parent_object))return false;
        std::string e;uint8_t flag=0;
        if(at(m,object,layout::active,flag,e)){node.has_active=true;node.active=flag==1;}else problem(where+".active",e);
        if(!text(m,object,layout::command,node.command,e))node.command.clear();
        return true;
    }
    // The layout height comes from the bar that is shown: the bars sit against the bottom edge with the same
    // margin as against the left edge, so the root pane is as high as the bar's bottom plus that margin. The
    // original root pane is not reachable through a known field, so the scale is confirmed by the press result.
    void root(const Node& bar){
        if(geometry.root_h>0||!bar.has_rect||!bar.visible||bar.x<=0)return;
        geometry.root_h=bar.y+bar.h+bar.x;
    }
    void children_of(uintptr_t object,const std::string& parent_id,int depth){
        if(depth>layout::max_depth)return;
        std::vector<uintptr_t> list;std::string e;
        if(!array(m,object,layout::children,layout::child_bound,list,e)){problem(parent_id+".children",e);return;}
        size_t ordinal=0;
        for(const auto child:list){
            if(nodes.size()>=layout::max_nodes){problem(parent_id,"node limit reached");return;}
            if(!seen.insert(child).second)continue;
            Node node;node.kind="child";node.parent=parent_id;
            const std::string where=parent_id+"/child"+std::to_string(ordinal);
            if(pane(child,node,layout::name,where,object)){
                node.id=unique(parent_id+"/"+node.type+":"+(node.name.empty()?std::to_string(ordinal):slug(node.name)));
                nodes.push_back(node);
                children_of(child,nodes.back().id,depth+1);
            }
            ++ordinal;
        }
    }
    void bar(uintptr_t object,size_t index){
        Node node;node.kind="bar";
        const std::string where="bar"+std::to_string(index);
        if(!pane(object,node,layout::name,where))return;
        root(node);
        std::string e;uint8_t flag=0;
        if(at(m,object,layout::locked,flag,e))node.locked=flag==1;else problem(where+".locked",e);
        node.id=unique("bar:"+(node.name.empty()?std::to_string(index):slug(node.name)));
        const std::string bar_id=node.id;
        nodes.push_back(node);seen.insert(object);
        std::vector<uintptr_t> list;
        if(array(m,object,layout::tabs,layout::tab_bound,list,e)){
            for(const auto item:list){
                Node tab_node;tab_node.kind="tab";tab_node.parent=bar_id;
                if(!tab(item,tab_node,bar_id+"/tab",object))continue;
                tab_node.id=unique(bar_id+"/tab:"+slug(tab_node.name));
                seen.insert(item);nodes.push_back(tab_node);
            }
        }else problem(bar_id+".tabs",e);
        if(array(m,object,layout::contents,layout::content_bound,list,e)){
            for(const auto item:list){
                Node content;content.kind="content";content.parent=bar_id;
                if(!pane(item,content,layout::name,bar_id+"/content",object))continue;
                content.id=unique(bar_id+"/content:"+slug(content.name));
                seen.insert(item);nodes.push_back(content);
                children_of(item,content.id,1);
            }
        }else problem(bar_id+".contents",e);
        children_of(object,bar_id,1);
    }
};
}

// Reads every ActionBar. False only when the registry itself cannot be read; an unreadable element is a
// problem entry and the rest of the tree is still returned.
template<class M>bool read(M& m,uintptr_t image,std::vector<Node>& nodes,std::vector<std::string>& problems,Geometry& geometry,std::string& error){
    nodes.clear();problems.clear();geometry=Geometry{};
    std::vector<uintptr_t> bars;
    if(!detail::array(m,image,layout::registry,layout::bar_bound,bars,error))return false;
    detail::Reader<M> reader{m,image,nodes,problems,geometry,{},{},{}};
    for(size_t index=0;index<bars.size();++index)reader.bar(bars[index],index);
    return true;
}

inline const Node* find(const std::vector<Node>& nodes,const std::string& id){
    for(const auto& node:nodes)if(node.id==id)return &node;
    return nullptr;
}

// Window-pixel centre of an element: layout units scaled by the window over the root pane. False with the cause
// when the element has no rectangle or the two axes disagree on the scale.
inline bool center(const Node& node,const Geometry& geometry,int window_w,int window_h,double& x,double& y,std::string& error){
    if(!node.has_rect){error="UI element "+node.id+" has no readable rectangle";return false;}
    if(geometry.root_h<=0||window_w<=0||window_h<=0){error="UI root size or window size unavailable";return false;}
    const double scale_y=double(window_h)/geometry.root_h;
    double scale_x=scale_y;
    if(geometry.root_w>0){
        scale_x=double(window_w)/geometry.root_w;
        if(scale_x*0.97>scale_y||scale_y*0.97>scale_x){error="UI layout scale differs between width and height";return false;}
    }
    x=(node.x+node.w/2.0)*scale_x;y=(node.y+node.h/2.0)*scale_y;
    if(x<0||y<0||x>=window_w||y>=window_h){error="UI element "+node.id+" lies outside the window";return false;}
    return true;
}

inline json to_json(const Node& node){
    json out={{"id",node.id},{"kind",node.kind},{"name",node.name},{"parent",node.parent},{"type",node.type},
        {"visible",node.visible},{"clickable",node.clickable}};
    if(node.has_active)out["active"]=node.active;
    if(node.kind=="bar")out["locked"]=node.locked;
    if(!node.command.empty())out["command"]=node.command;
    if(node.has_rect)out["layout"]={{"x",node.x},{"y",node.y},{"w",node.w},{"h",node.h}};
    return out;
}
}
