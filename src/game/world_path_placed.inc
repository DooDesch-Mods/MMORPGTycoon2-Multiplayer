namespace world_path_runtime {
uintptr_t resolve(const mixed_path_native::Census&,const std::map<uint64_t,std::string>&,const std::string&,bool);
uintptr_t region_pointer(const mixed_path_native::Census&,int32_t);
// Bridges and travel routes have no private tool replay. Each peer builds them with the same original
// calls the tool makes after its last press, from the captured waypoints.
namespace placed {
using Point=action::PathPoint;
using Text=region::NativeString;
constexpr size_t path_bytes=0x480,destroy_bytes=0xc0,cash_bytes=0xc8,graph_bytes=0x110,vehicle_bytes=0x5c0;
constexpr uint32_t denied=1223;
struct Plan {
    uintptr_t image=0,start_region=0,end_region=0,start_node=0,end_node=0,start_path=0,end_path=0;
    int32_t type=-1,node_type=-1;
    float length=0;
    bool valid=false;
    Point start{},end{};
    std::vector<Point> points;
};
struct Receipt {
    bool paid=false;
    uintptr_t path=0,vehicle=0;
    const char* stage="prepare";
};
template<class T>T& at(uintptr_t object,size_t offset){return *reinterpret_cast<T*>(object+offset);}
template<class Result=void,class... Args>Result call(uintptr_t image,uintptr_t rva,Args... args){
    return reinterpret_cast<Result(*)(Args...)>(image+rva)(args...);
}
Point point(const action::WorldPathBits& bits){
    return {std::bit_cast<float>(bits[0]),std::bit_cast<float>(bits[1]),std::bit_cast<float>(bits[2])};
}
bool plan(uintptr_t image,const action::WorldPathIntent& intent,const mixed_path_native::Census& census,
          const std::map<uint64_t,std::string>& keys,Plan& out,std::string& error){
    Plan value;value.image=image;
    value.start_region=region_pointer(census,intent.start_region);value.end_region=region_pointer(census,intent.end_region);
    if(!value.start_region||!value.end_region)return fail(error,"Path start or end Region is absent on this peer");
    const std::array<std::tuple<const std::string*,bool,uintptr_t*>,4> links{{
        {&intent.start_node,false,&value.start_node},{&intent.end_node,false,&value.end_node},
        {&intent.start_split,true,&value.start_path},{&intent.end_split,true,&value.end_path}}};
    for(const auto& [key,path_key,target]:links){
        *target=resolve(census,keys,*key,path_key);
        if(!key->empty()&&!*target)return fail(error,"Path endpoint is absent on this peer: "+*key);
    }
    value.type=intent.type;value.node_type=intent.node_type;value.length=std::bit_cast<float>(intent.quoted_length);
    value.valid=intent.preview_valid;value.start=point(intent.start);value.end=point(intent.end);
    for(const auto& row:intent.preview)value.points.push_back(point(row));
    out=std::move(value);return true;
}
uintptr_t make(uintptr_t image,size_t bytes){return call<uintptr_t>(image,0xa0d230,bytes);}
void destroy_on_undo(uintptr_t image,uintptr_t graph,uintptr_t object){
    const auto operation=make(image,destroy_bytes);
    call(image,0x5441f0,operation,object);
    call(image,0x546d20,graph,operation);
}
uintptr_t new_path(const Plan& plan,const Text* name){
    const auto image=plan.image;const auto path_object=make(image,path_bytes);
    call(image,0x444620,path_object);
    at<uint8_t>(path_object,0x46e)=1;
    call(image,0x43da50,path_object,plan.type,name,plan.start_region);
    // SetShard, then the same preview flags the tool sets before it hands the path to the Region.
    const auto shard=at<uintptr_t>(plan.start_region,0x70);
    reinterpret_cast<void(*)(uintptr_t,uintptr_t)>(at<uintptr_t>(at<uintptr_t>(path_object,0),0x190))(path_object,shard);
    at<uint8_t>(path_object,0x81)=1;
    call(image,0x983d20,path_object+0x30,int32_t(0));
    return path_object;
}
void link_path(uintptr_t image,uintptr_t path_object,uintptr_t start,uintptr_t end){
    call(image,0x43dd30,path_object,start);
    call(image,0x448540,path_object,end);
    call(image,0x4485c0,path_object);
    at<uint8_t>(path_object,0x46e)=0;
    call(image,0x9845c0,path_object+0x30);
}
int32_t path_cost(uintptr_t path_object){
    return reinterpret_cast<int32_t(*)(uintptr_t)>(at<uintptr_t>(at<uintptr_t>(path_object,0),0x278))(path_object);
}
uintptr_t new_turret(uintptr_t image,uintptr_t owner,int32_t node_type,const Text* theme,const Point* position){
    const auto node=call<uintptr_t>(image,0x2b87e0,at<uintptr_t>(owner,0x9a0),node_type,theme,position);
    const auto graph=call<uintptr_t>(image,0x53dda0);
    if(node&&graph)destroy_on_undo(image,graph,node);
    return node;
}
void release_label(uintptr_t image,unsigned char* label){
    call(image,0x11be4a0,label+0x20);
    call(image,0x11c8b80,label);
}
uint32_t bridge(const Plan& plan,const Text* theme,Purchase purchase,Point* points,int32_t count,Receipt* receipt){
    alignas(16) unsigned char label[0x38]{};
    const auto image=plan.image;
    __try{
        receipt->stage="purchase";
        receipt->paid=purchase(plan.type,plan.length,&plan.end);
        if(!receipt->paid)return denied;
        receipt->stage="path";
        const auto path_object=new_path(plan,theme);
        receipt->path=path_object;
        // The tool keeps background tasks stopped while it changes the path graph.
        const auto tasks=call<uintptr_t>(image,0xb31390);
        call(image,0x52c650,tasks);
        receipt->stage="undo open";
        const Text text{"{undo_msg_place}",16,{}};
        call(image,0x53eff0,static_cast<unsigned char*>(label),&text,path_object);
        call(image,0x53fea0,static_cast<unsigned char*>(label));
        receipt->stage="start turret";
        auto start=plan.start_path?call<uintptr_t>(image,0x449330,plan.start_path,&plan.start,plan.node_type):plan.start_node;
        if(!start)start=new_turret(image,plan.start_region,plan.node_type,theme,&plan.start);
        receipt->stage="end turret";
        auto end=plan.end_node;
        auto end_path=plan.end_path;
        // The start split has already divided a path that carries both ends.
        if(end_path&&end_path==plan.start_path)
            end_path=call<uintptr_t>(image,0x2bd060,at<uintptr_t>(plan.end_region,0x9a0),plan.type,&plan.end,at<float>(image,0x14ed598));
        if(!end&&end_path){
            end=call<uintptr_t>(image,0x449330,end_path,&plan.end,plan.node_type);
            if(end==start)end=0;
        }
        if(!end)end=new_turret(image,plan.end_region,plan.node_type,theme,&plan.end);
        if(!start||!end)return ERROR_INVALID_DATA;
        receipt->stage="link";
        std::memcpy(&points[count-1],reinterpret_cast<const void*>(end+0x110),sizeof(Point));
        call(image,0x448f20,path_object,static_cast<const Point*>(points),count,plan.valid);
        link_path(image,path_object,start,end);
        call(image,0x2be460,at<uintptr_t>(plan.start_region,0x9a0),path_object);
        receipt->stage="undo close";
        const auto graph=call<uintptr_t>(image,0x53dda0);
        const auto cash=make(image,cash_bytes);
        call(image,0x543230,cash,path_cost(path_object),end+0x110);
        call(image,0x546d20,graph,cash);
        destroy_on_undo(image,graph,path_object);
        call(image,0x53ded0);
        call(image,0x52c760,call<uintptr_t>(image,0xb31390));
        const auto software=at<uintptr_t>(image,0x13eb500);
        if(software)call(image,0x52bb80,software+0x70,int32_t(1));
        receipt->stage="label";
        release_label(image,label);
        receipt->stage="done";
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uintptr_t new_vehicle(uintptr_t image,const Text* name,uintptr_t path_object){
    const auto vehicle=make(image,vehicle_bytes);
    call(image,0x4521a0,vehicle,name);
    call(image,0x455150,vehicle);
    // The original getter creates the manager on a peer that never used the vehicle tool.
    call(image,0x3180b0,call<uintptr_t>(image,0xb36830),vehicle);
    // Direction at waypoint 10 gives the rotation, waypoint 1 the position, as in the original tool.
    alignas(16) float direction[4]{},pose[4]{};
    const auto moved=[&]{
        at<uint8_t>(vehicle,0x128)=1;
        reinterpret_cast<void(*)(uintptr_t)>(at<uintptr_t>(at<uintptr_t>(vehicle,0x30),0x38))(vehicle+0x30);
    };
    call(image,0x43f5f0,static_cast<float*>(direction),path_object,int32_t(10));
    call(image,0xa05920,static_cast<float*>(pose),static_cast<const float*>(direction),at<uintptr_t>(image,0x16506b0));
    std::memcpy(reinterpret_cast<void*>(vehicle+0x100),pose,16);moved();
    call(image,0x43f420,static_cast<float*>(pose),path_object,int32_t(1));
    std::memcpy(reinterpret_cast<void*>(vehicle+0x110),pose,12);moved();
    call(image,0x454480,vehicle,path_object,int32_t(0));
    return vehicle;
}
uint32_t route(const Plan& plan,const Text* vehicle_name,const Point* points,int32_t count,Receipt* receipt){
    alignas(16) unsigned char label[0x38]{};
    const auto image=plan.image;
    __try{
        receipt->stage="path";
        const Text* unnamed=reinterpret_cast<const Text*>(at<uintptr_t>(image,0x16505e0));
        const auto path_object=new_path(plan,unnamed);
        receipt->path=path_object;
        call(image,0x448f20,path_object,points,count,plan.valid);
        receipt->stage="link";
        call(image,0x2681c0,plan.start_region);
        call(image,0x2681c0,plan.end_region);
        link_path(image,path_object,plan.start_node,plan.end_node);
        call(image,0x2be460,at<uintptr_t>(plan.start_region,0x9a0),path_object);
        if(plan.start_region!=plan.end_region){
            call(image,0x2ba540,at<uintptr_t>(plan.end_region,0x9a0),path_object);
            call(image,0x43dcd0,path_object,plan.end_region);
        }
        receipt->stage="undo";
        const auto graph=make(image,graph_bytes);
        call(image,0x5466b0,graph);
        destroy_on_undo(image,graph,path_object);
        if(vehicle_name->length){
            receipt->stage="vehicle";
            receipt->vehicle=new_vehicle(image,vehicle_name,path_object);
            destroy_on_undo(image,graph,receipt->vehicle);
        }
        receipt->stage="undo commit";
        const Text text{"{undo_msg_place}",16,{}};
        call(image,0x53eff0,static_cast<unsigned char*>(label),&text,path_object);
        call(image,0x541790,at<uintptr_t>(image,0x13eb380),static_cast<unsigned char*>(label),graph);
        release_label(image,label);
        receipt->stage="done";
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
}
// The original calls run once. A denied purchase is the only failure without an effect.
uint32_t replay_placed(uintptr_t image,const action::WorldPathIntent& intent,const mixed_path_native::Census& census,
                       const std::map<uint64_t,std::string>& keys,placed::Receipt& receipt,std::string& error){
    placed::Plan plan;
    if(!placed::plan(image,intent,census,keys,plan,error))return ERROR_NOT_FOUND;
    const placed::Text name{intent.name.c_str(),intent.name.size(),{}};
    auto points=plan.points;
    const auto count=int32_t(points.size());
    return intent.kind==action::WorldPathKind::Bridge?
        placed::bridge(plan,&name,path.purchase,points.data(),count,&receipt):
        placed::route(plan,&name,points.data(),count,&receipt);
}
}
