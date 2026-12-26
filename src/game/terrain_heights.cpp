#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "terrain_heights.h"
#include "terrain_heights_codec.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/net/session_wire.h"
#include <windows.h>
#include <SDL3/SDL_events.h>
#include <deque>
#include <optional>

namespace mt2mp::game::terrain_heights {
namespace {
using codec::Image;
constexpr size_t image_count=3;
// MapData members that select the current images: ground, districts, water.
constexpr std::array<uintptr_t,image_count> image_members{0x158,0x160,0x168};
constexpr uint32_t magic=0x31484754,part_bytes=60000,max_parts=4096;
constexpr uint64_t load_wait_ms=300000,play_wait_ms=4000,agree_wait_ms=60000;
// The heights share the connection with the ordered steps, so a whole world leaves in slices.
constexpr double send_burst=3.0*1024*1024,send_per_ms=768.0*1024/1000;
constexpr size_t inbox_limit=128u*1024*1024;
enum class Kind:uint8_t {Patch=1,Agreed=2};
#pragma pack(push,1)
struct Header {uint32_t magic;uint8_t kind,reserved[3];uint64_t epoch;uint32_t version,part,parts;};
#pragma pack(pop)
static_assert(sizeof(Header)==28);
// The game's CPU image: mapped pixels, count, width, height.
struct NativeImage {float* pixels;int32_t count,width,height;};
static_assert(offsetof(NativeImage,width)==0xc&&offsetof(NativeImage,height)==0x10);
using Images=std::array<Image,image_count>;
struct Patch {uint32_t version=0,parts=0,next=0;std::vector<uint8_t> bytes;};
struct Inbox {uint64_t epoch=0;std::deque<Patch> patches;std::optional<uint32_t> agreed;size_t bytes=0;std::string error;};
struct State {
    bool active=false,host=false,agreed=false,own_heights=false;
    uint64_t epoch=0;DWORD thread=0;
    uint32_t version=0,shown=0;uint64_t publications=0,sent_bytes=0,received_bytes=0,longest_wait_ms=0,agree_started=0;
    // The game reads from `images`; `replaced` stays valid while it still finishes its own previous image.
    Images images,replaced;
    std::deque<std::vector<uint8_t>> outbox;double allowance=send_burst;uint64_t refilled=0;
    nlohmann::json difference=nullptr;
};
State state;
Inbox inbox;
bool claimed=false;

uint64_t epoch_of(uint64_t session,const std::string& snapshot){
    uint64_t hash=14695981039346656037ull^session;for(const unsigned char byte:snapshot)hash=(hash^byte)*1099511628211ull;return hash?hash:1;
}
uint32_t copy_pointer(uintptr_t address,uintptr_t& value){
    __try{value=*reinterpret_cast<const uintptr_t*>(address);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t copy_native(uintptr_t address,NativeImage& value){
    __try{std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof(value));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t copy_pixels(const float* from,float* to,size_t count){
    __try{std::memcpy(to,from,count*sizeof(float));return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
uint32_t select_pixels(uintptr_t address,float* pixels){
    __try{reinterpret_cast<NativeImage*>(address)->pixels=pixels;return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
void require(bool value,const std::string& cause){if(!value)throw std::runtime_error(cause);}
uintptr_t native_address(uintptr_t map,size_t index){
    uintptr_t data=0,image=0;
    require(!copy_pointer(map+0x1a8,data)&&data&&!copy_pointer(data+image_members[index],image),"Ground height owner is unreadable");
    return image;
}
// An image the game has not published stays empty.
Images read_native(uintptr_t map){
    Images out;
    for(size_t i=0;i<image_count;++i){
        const auto address=native_address(map,i);if(!address)continue;
        NativeImage native{};require(!copy_native(address,native),"Ground height image is unreadable index="+std::to_string(i));
        if(!native.pixels)continue;
        require(native.width>0&&native.height>0&&uint32_t(native.width)<=codec::max_side&&uint32_t(native.height)<=codec::max_side&&
            size_t(native.width)*size_t(native.height)<=codec::max_texels,"Ground height image size differs index="+std::to_string(i)+
            " width="+std::to_string(native.width)+" height="+std::to_string(native.height));
        auto& image=out[i];image.width=uint32_t(native.width);image.height=uint32_t(native.height);
        image.values.resize(size_t(image.width)*image.height);
        require(!copy_pixels(native.pixels,image.values.data(),image.values.size()),"Ground height pixels are unreadable index="+std::to_string(i));
    }
    return out;
}
void show(uintptr_t map){
    for(size_t i=0;i<image_count;++i){
        const auto address=native_address(map,i);NativeImage native{};
        if(!address||copy_native(address,native)||!native.pixels)continue;
        auto& image=state.images[i];
        require(uint32_t(native.width)==image.width&&uint32_t(native.height)==image.height,"Shared ground heights have another size index="+std::to_string(i)+
            " local="+std::to_string(native.width)+"x"+std::to_string(native.height)+" shared="+std::to_string(image.width)+"x"+std::to_string(image.height));
        require(!select_pixels(address,image.values.data()),"Ground height image cannot be selected index="+std::to_string(i));
    }
    state.shown=state.version;
}
void replace(Images next){state.replaced=std::move(state.images);state.images=std::move(next);}
void flush(){
    const auto now=GetTickCount64();
    state.allowance=std::min(send_burst,state.allowance+double(now-state.refilled)*send_per_ms);state.refilled=now;
    if(state.outbox.empty())return;
    if(!net::session_wire::connected()||!net::session_wire::peers()){
        LOG_NET_INFO("[GroundHeights] Unsent heights dropped messages={}; no other player is connected",state.outbox.size());
        state.outbox.clear();return;
    }
    while(!state.outbox.empty()&&state.allowance>0){
        const auto& packet=state.outbox.front();
        if(!net::session_wire::send(channel,packet.data(),uint32_t(packet.size())))
            throw std::runtime_error("Ground height message was refused: "+net::session_wire::failure_reason());
        state.allowance-=double(packet.size());state.sent_bytes+=packet.size();state.outbox.pop_front();
    }
}
void queue(Kind kind,uint32_t version,const std::vector<uint8_t>& bytes){
    const uint32_t parts=std::max<uint32_t>(1,uint32_t((bytes.size()+part_bytes-1)/part_bytes));
    require(parts<=max_parts,"Ground height patch is too large bytes="+std::to_string(bytes.size()));
    for(uint32_t part=0;part<parts;++part){
        const size_t at=size_t(part)*part_bytes,size=std::min<size_t>(part_bytes,bytes.size()-at);
        const Header header{magic,uint8_t(kind),{},state.epoch,version,part,parts};
        std::vector<uint8_t> packet(sizeof(header)+size);std::memcpy(packet.data(),&header,sizeof(header));
        if(size)std::memcpy(packet.data()+sizeof(header),bytes.data()+at,size);
        state.outbox.push_back(std::move(packet));
    }
}
void receive(uint64_t sender,const uint8_t* bytes,uint32_t size){
    Header header{};
    if(!bytes||size<sizeof(header)||sender!=1){LOG_NET_WARN("[GroundHeights] Rejected message sender={} bytes={}",sender,size);return;}
    std::memcpy(&header,bytes,sizeof(header));const auto payload=size-uint32_t(sizeof(header));
    if(header.magic!=magic||!header.epoch||!header.parts||header.parts>max_parts||header.part>=header.parts){
        LOG_NET_WARN("[GroundHeights] Rejected malformed message bytes={} part={}/{}",size,header.part,header.parts);return;}
    if(state.active&&(state.host||header.epoch!=state.epoch)){LOG_NET_WARN("[GroundHeights] Message of another shared world dropped version={}",header.version);return;}
    // The Host can publish before this player asked its game for the same world.
    if(inbox.epoch!=header.epoch){inbox={};inbox.epoch=header.epoch;}
    if(!inbox.error.empty())return;
    if(Kind(header.kind)==Kind::Agreed){inbox.agreed=header.version;return;}
    const bool first=!header.part;
    if(first)inbox.patches.push_back({header.version,header.parts,0,{}});
    if(Kind(header.kind)!=Kind::Patch||inbox.patches.empty()||inbox.patches.back().version!=header.version||
       inbox.patches.back().parts!=header.parts||inbox.patches.back().next!=header.part||inbox.bytes+payload>inbox_limit){
        inbox.error="Ground height messages are out of order version="+std::to_string(header.version)+" part="+std::to_string(header.part)+
            " parts="+std::to_string(header.parts)+" stored_bytes="+std::to_string(inbox.bytes);
        LOG_NET_ERROR("[GroundHeights] {}",inbox.error);return;
    }
    auto& patch=inbox.patches.back();patch.bytes.insert(patch.bytes.end(),bytes+sizeof(header),bytes+size);++patch.next;
    inbox.bytes+=payload;state.received_bytes+=payload;
}
bool complete(){return !inbox.patches.empty()&&inbox.patches.front().next==inbox.patches.front().parts;}
void apply_next(){
    require(complete(),"Ground height patch is incomplete");
    const auto patch=std::move(inbox.patches.front());inbox.patches.pop_front();inbox.bytes-=patch.bytes.size();
    require(patch.version==state.version+1,"Ground height patch is missing expected="+std::to_string(state.version+1)+" received="+std::to_string(patch.version));
    codec::Reader in(patch.bytes.data(),patch.bytes.size());Images next;
    for(size_t i=0;i<image_count;++i){
        next[i]=codec::decode(in,state.images[i]);const auto expected=in.get(64);
        require(codec::digest(next[i])==expected,"Ground heights differ from the Host after unpacking index="+std::to_string(i));
    }
    in.finish();replace(std::move(next));state.version=patch.version;
}
// Receives until `done` holds. The window keeps answering the system while the Host is still loading.
template<class Done>bool wait(uint64_t limit_ms,Done&& done){
    const auto start=GetTickCount64();uint64_t pumped=start;
    for(;;){
        std::string error;const bool alive=net::session_wire::pump_channel(channel,error);
        const auto now=GetTickCount64();state.longest_wait_ms=std::max(state.longest_wait_ms,now-start);
        require(inbox.error.empty(),inbox.error);
        if(done())return true;
        if(!alive){LOG_NET_ERROR("[GroundHeights] Connection ended while waiting for the Host's heights: {}",error);return false;}
        if(now-start>=limit_ms)return false;
        if(now-pumped>=50){SDL_PumpEvents();pumped=now;}
        Sleep(1);
    }
}
void publish(Images next){
    // Every image keeps its first step, so later patches carry only the tiles that changed.
    for(size_t i=0;i<image_count;++i){
        next[i].exponent=state.version&&next[i].same_size(state.images[i])?state.images[i].exponent:codec::exponent_for(next[i].values);
        codec::round_values(next[i]);
    }
    codec::Writer out;std::array<size_t,image_count> tiles{};
    for(size_t i=0;i<image_count;++i){tiles[i]=codec::encode(out,state.images[i],next[i]);out.put(codec::digest(next[i]),64);}
    replace(std::move(next));++state.version;
    const auto bytes=out.take();
    LOG_NET_INFO("[GroundHeights] Heights published version={} bytes={} tiles={}/{}/{} size={}x{} {}x{} {}x{}",state.version,bytes.size(),tiles[0],tiles[1],tiles[2],
        state.images[0].width,state.images[0].height,state.images[1].width,state.images[1].height,state.images[2].width,state.images[2].height);
    if(net::session_wire::connected()&&net::session_wire::peers())queue(Kind::Patch,state.version,bytes);
    flush();
}
// How far this computer's own heights are from the Host's; it names the cause when worlds would not match.
void compare(const Images& own){
    nlohmann::json rows=nlohmann::json::array();
    for(size_t i=0;i<image_count;++i){
        const auto& shared=state.images[i];
        if(!own[i].same_size(shared)){rows.push_back({{"own",{own[i].width,own[i].height}},{"host",{shared.width,shared.height}}});continue;}
        size_t outside=0;double largest=0;const double half=std::ldexp(0.5,-shared.exponent);
        for(size_t at=0;at<shared.values.size();++at){
            const double distance=std::fabs(double(own[i].values[at])-double(shared.values[at]));
            if(distance>half)++outside;if(std::isfinite(distance))largest=std::max(largest,distance);
        }
        rows.push_back({{"texels",shared.values.size()},{"beyond_rounding",outside},{"largest_distance",largest},{"rounding",half}});
    }
    state.difference=std::move(rows);
    LOG_NET_INFO("[GroundHeights] Own heights compared with the Host's: {}",state.difference.dump());
}
void use_own(uintptr_t map,Images own,const std::string& cause){
    state.own_heights=true;LOG_NET_ERROR("[GroundHeights] This computer uses its own ground heights version={}: {}",state.version,cause);
    for(size_t i=0;i<image_count;++i){own[i].exponent=own[i].same_size(state.images[i])?state.images[i].exponent:codec::exponent_for(own[i].values);codec::round_values(own[i]);}
    replace(std::move(own));show(map);
}
}
void claim(){
    if(claimed)return;
    std::string error;
    if(!net::session_wire::claim_handler(channel,receive,error)){LOG_NET_ERROR("[GroundHeights] Channel is not available: {}",error);return;}
    claimed=true;
}
void begin(uint64_t session,const std::string& snapshot_uuid,bool host){
    const auto epoch=epoch_of(session,snapshot_uuid);
    if(state.active&&state.epoch==epoch)return;
    claim();state=State{};state.active=true;state.host=host;state.epoch=epoch;state.thread=GetCurrentThreadId();state.refilled=GetTickCount64();
    if(inbox.epoch!=epoch){inbox={};inbox.epoch=epoch;}
    LOG_NET_INFO("[GroundHeights] Shared heights started host={} snapshot={}",host,snapshot_uuid);
}
void end(){
    if(!state.active)return;
    LOG_NET_INFO("[GroundHeights] Shared heights ended version={} publications={} sent_bytes={} received_bytes={} longest_wait_ms={}",
        state.version,state.publications,state.sent_bytes,state.received_bytes,state.longest_wait_ms);
    // The images stay allocated until the next shared world: the game may still point at them.
    state.active=false;state.outbox.clear();inbox={};
}
void published(uintptr_t,uintptr_t map){
    if(!state.active)return;
    if(GetCurrentThreadId()!=state.thread){LOG_NET_ERROR("[GroundHeights] Publication on another thread left unchanged");return;}
    ++state.publications;
    try{
        auto own=read_native(map);
        if(state.host){publish(std::move(own));show(map);return;}
        if(state.own_heights){use_own(map,std::move(own),"an earlier wait for the Host failed");return;}
        if(state.agreed){
            // Both players publish in the same shared step, so the numbers match one to one.
            if(!wait(play_wait_ms,[]{return complete();})){use_own(map,std::move(own),"no heights from the Host within "+std::to_string(play_wait_ms)+" ms");return;}
            apply_next();show(map);return;
        }
        if(!wait(load_wait_ms,[]{while(complete())apply_next();return state.version!=0;})){
            // agree() repeats the placement with the Host's heights before the first shared step.
            LOG_NET_WARN("[GroundHeights] World loads on this computer's own heights; the Host's follow before the start");return;
        }
        if(state.difference.is_null())compare(own);
        show(map);
    }catch(const std::exception& cause){
        state.own_heights=state.agreed;
        LOG_NET_ERROR("[GroundHeights] Publication failed host={} version={}: {}",state.host,state.version,cause.what());
    }
}
bool agree(bool& ready,std::string& error){
    ready=false;
    if(!state.active){error="Ground heights were not started for this shared world";return false;}
    if(state.agreed){ready=true;error.clear();return true;}
    try{
        uintptr_t map=0;const auto image=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        require(!copy_pointer(image+0x13eb8c0,map)&&map,"Ground height Map owner is absent");
        if(!state.agree_started)state.agree_started=GetTickCount64();
        if(state.host){
            const bool late=!state.version||state.shown!=state.version;
            if(!state.version)publish(read_native(map));
            if(late){show(map);require(terrain_settlement::place_on_current_heights(map,error),error);}
            queue(Kind::Agreed,state.version,{});flush();
            state.agreed=ready=true;
            LOG_NET_INFO("[GroundHeights] Heights agreed host=true version={} placed_again={}",state.version,late);
            error.clear();return true;
        }
        require(inbox.error.empty(),inbox.error);
        if(!inbox.agreed||state.version<*inbox.agreed){
            while(complete()&&(!inbox.agreed||state.version<*inbox.agreed))apply_next();
            if(!inbox.agreed||state.version<*inbox.agreed){
                require(GetTickCount64()-state.agree_started<agree_wait_ms||!inbox.agreed,"The Host's ground heights did not arrive completely");
                error.clear();return true;
            }
        }
        require(state.version==*inbox.agreed,"Ground height version differs own="+std::to_string(state.version)+" host="+std::to_string(*inbox.agreed));
        const bool late=state.shown!=state.version;
        if(late){
            if(state.difference.is_null())compare(read_native(map));
            show(map);require(terrain_settlement::place_on_current_heights(map,error),error);
        }
        state.agreed=ready=true;
        LOG_NET_INFO("[GroundHeights] Heights agreed host=false version={} placed_again={} longest_wait_ms={}",state.version,late,state.longest_wait_ms);
        error.clear();return true;
    }catch(const std::exception& cause){error=std::string("Shared ground heights: ")+cause.what();LOG_NET_ERROR("[GroundHeights] {}",error);return false;}
}
void tick(){
    if(!state.active||!state.host)return;
    try{flush();}catch(const std::exception& cause){state.outbox.clear();LOG_NET_ERROR("[GroundHeights] {}",cause.what());}
}
nlohmann::json status(){
    return {{"active",state.active},{"host",state.host},{"agreed",state.agreed},{"own_heights",state.own_heights},{"version",state.version},{"shown",state.shown},
        {"publications",state.publications},{"sent_bytes",state.sent_bytes},{"received_bytes",state.received_bytes},{"longest_wait_ms",state.longest_wait_ms},
        {"unsent_messages",state.outbox.size()},{"own_difference",state.difference}};
}
}
