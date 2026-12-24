#include "pointer_input.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/hooks/hook_window.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <regex>
#include <set>
#include <vector>

namespace mt2mp::game::pointer_input {
namespace {
using nlohmann::json;

// SDL device ingress of the SDL3.dll shipped with game build 26719430. These are the
// functions SDL's own Windows backend calls for real mouse input; calling them updates
// SDL's mouse state and queues the usual events.
constexpr uintptr_t send_wheel=0x5b6b0,send_button=0x5c1d0,send_motion=0x5c200;
struct Pin {uintptr_t rva;size_t size;const char* sha;};
constexpr Pin pins[]={{send_wheel,432,"6ec762d7f147d9471a01893a356d5a268e27d68a09662c8c05906a9dc557ff29"},
    {send_button,48,"e0badd4f1fdab1c8fb86b117501f6e83ab1eca23f9f533dfe598276b8fd0e838"},
    {send_motion,160,"f94929f1b72de1515aca6cfcf97be679db9052fa7c9fdf164a38859d8139ff2a"}};
constexpr uint64_t frame_spacing=2;
// Full receipts are kept for the newest max_jobs jobs; older finished jobs are evicted and only
// their token stays in a ring of max_retired, so a resent token is still refused without a replay.
constexpr size_t max_jobs=256,max_retired=8192,max_drag_steps=32,max_sequence_steps=200;
constexpr int64_t max_wait_frames=600,max_spacing=10;

enum class Kind {Motion,Down,Up,Wheel,KeyDown,KeyUp,Wait};
const char* kind_name(Kind kind){
    switch(kind){case Kind::Motion:return "motion";case Kind::Down:return "down";case Kind::Up:return "up";
        case Kind::Wheel:return "wheel";case Kind::KeyDown:return "key_down";case Kind::KeyUp:return "key_up";default:return "wait";}
}
struct Event {Kind kind;float x=0,y=0;uint8_t button=SDL_BUTTON_LEFT;float wheel=0;int scancode=0;uint64_t frames=0;};
// spacing is the number of GameUpdates between two events; 0 sends every event up to the next wait step in one
// GameUpdate, so the game reads them in one input drain, as it does with a fast physical click in a slow tick.
struct Job {std::string token,action;std::deque<Event> pending;size_t total=0,sent=0;uint64_t spacing=frame_spacing;bool done=false;std::string error;json sent_events=json::array();};

uint32_t game_thread=0;
uint64_t frame=0,next_frame=0;
uintptr_t sdl=0;
std::map<std::string,Job> jobs;
std::deque<std::string> job_order,retired_order;
std::set<std::string> retired;
uint64_t evicted=0;
std::string active;

// Stores a new job and evicts the oldest finished receipts beyond max_jobs. Only one job runs at a
// time and it is the newest, so eviction never reaches a running job.
Job& remember(Job job){
    const auto token=job.token;
    auto& stored=jobs.emplace(token,std::move(job)).first->second;
    job_order.push_back(token);
    while(jobs.size()>max_jobs&&!job_order.empty()&&job_order.front()!=active){
        const auto old=job_order.front();job_order.pop_front();
        jobs.erase(old);retired.insert(old);retired_order.push_back(old);++evicted;
        if(retired_order.size()>max_retired){retired.erase(retired_order.front());retired_order.pop_front();}
    }
    if(evicted&&(evicted==1||evicted%256==0))
        LOG_INFO("[PointerInput] receipt memo evicted {} finished jobs; {} receipts and {} retired tokens kept",evicted,jobs.size(),retired.size());
    return stored;
}

DWORD copy_seh(uintptr_t address,void* out,size_t size){
    __try{std::memcpy(out,reinterpret_cast<const void*>(address),size);return 0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
bool pinned(std::string& error){
    if(!sdl)sdl=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"SDL3.dll"));
    if(!sdl){error="pointer input requires the loaded SDL3.dll";return false;}
    for(const auto& pin:pins){
        std::vector<unsigned char> bytes(pin.size);
        if(const auto seh=copy_seh(sdl+pin.rva,bytes.data(),bytes.size())){error="pointer input SDL ingress read SEH="+std::to_string(seh);return false;}
        if(mt2mp::sha256(bytes)!=pin.sha){error="pointer input SDL ingress differs RVA="+std::to_string(pin.rva);return false;}
    }
    return true;
}
DWORD send_seh(Kind kind,SDL_Window* window,uint64_t timestamp,float x,float y,uint8_t button,float wheel){
    __try{
        if(kind==Kind::Motion)reinterpret_cast<void(*)(Uint64,SDL_Window*,SDL_MouseID,bool,float,float)>(sdl+send_motion)(timestamp,window,0,false,x,y);
        else if(kind==Kind::Down||kind==Kind::Up)reinterpret_cast<void(*)(Uint64,SDL_Window*,SDL_MouseID,Uint8,bool)>(sdl+send_button)(timestamp,window,0,button,kind==Kind::Down);
        else reinterpret_cast<void(*)(Uint64,SDL_Window*,SDL_MouseID,float,float,SDL_MouseWheelDirection)>(sdl+send_wheel)(timestamp,window,0,0.0f,wheel,SDL_MOUSEWHEEL_NORMAL);
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}
}
bool send_key(SDL_Window* window,const Event& event,std::string& error){
    SDL_Event key{};key.type=event.kind==Kind::KeyDown?SDL_EVENT_KEY_DOWN:SDL_EVENT_KEY_UP;
    key.key.timestamp=SDL_GetTicksNS();key.key.windowID=SDL_GetWindowID(window);key.key.scancode=SDL_Scancode(event.scancode);
    key.key.key=SDL_GetKeyFromScancode(SDL_Scancode(event.scancode),SDL_KMOD_NONE,false);key.key.mod=SDL_KMOD_NONE;
    key.key.down=event.kind==Kind::KeyDown;key.key.repeat=false;
    if(!SDL_PushEvent(&key)){error=std::string("SDL key event queue failed: ")+SDL_GetError();return false;}
    return true;
}
bool owned_window(SDL_Window*& window,int& width,int& height,std::string& error){
    window=hooks::get_game_window();
    if(!window||SDL_GetWindowFromID(SDL_GetWindowID(window))!=window){error="pointer input requires the owned game window";return false;}
    if(SDL_GetWindowRelativeMouseMode(window)){error="pointer input refuses relative mouse mode";return false;}
    if(!SDL_GetWindowSize(window,&width,&height)||width<=0||height<=0){error=std::string("pointer input window size unavailable: ")+SDL_GetError();return false;}
    return true;
}
float coordinate(const json& args,const char* key,int limit){
    if(!args.contains(key)||!args.at(key).is_number())throw std::runtime_error(std::string("native_pointer requires numeric ")+key);
    const auto value=args.at(key).get<double>();
    if(!std::isfinite(value)||value<0||value>=limit)throw std::runtime_error(std::string("native_pointer ")+key+" lies outside the window");
    return float(value);
}
json describe(const Job& job){
    return {{"token",job.token},{"action",job.action},{"total",job.total},{"sent",job.sent},{"done",job.done},
            {"error",job.error},{"events",job.sent_events}};
}
void finish(Job& job,const std::string& error){
    job.done=true;job.error=error;job.pending.clear();active.clear();
    if(error.empty())LOG_INFO("[PointerInput] {} token={} completed events={}",job.action,job.token,job.sent);
    else LOG_ERROR("[PointerInput] {} token={} failed after {} of {} events: {}",job.action,job.token,job.sent,job.total,error);
}
void append(const json& args,const std::string& action,Job& job,int width,int height){
    uint8_t button=SDL_BUTTON_LEFT;
    if(args.contains("button")){
        const auto name=args.at("button").is_string()?args.at("button").get<std::string>():std::string{};
        if(name=="left")button=SDL_BUTTON_LEFT;else if(name=="right")button=SDL_BUTTON_RIGHT;else if(name=="middle")button=SDL_BUTTON_MIDDLE;
        else throw std::runtime_error("native_pointer button requires left, right or middle");
    }
    auto at=[&](Kind kind,float x,float y){Event event{kind,x,y,button};job.pending.push_back(event);};
    if(action=="wait"){
        if(!args.contains("frames")||!args.at("frames").is_number_integer())throw std::runtime_error("native_pointer wait requires integer frames");
        const auto frames=args.at("frames").get<int64_t>();
        if(frames<1||frames>max_wait_frames)throw std::runtime_error("native_pointer wait requires 1 through 600 frames");
        Event event{Kind::Wait};event.frames=uint64_t(frames);job.pending.push_back(event);
    }else if(action=="key"){
        if(!args.contains("scancode")||!args.at("scancode").is_number_integer())throw std::runtime_error("native_pointer key requires integer scancode");
        const auto scancode=args.at("scancode").get<int>();
        if(scancode<=SDL_SCANCODE_UNKNOWN||scancode>=SDL_SCANCODE_COUNT)throw std::runtime_error("native_pointer scancode lies outside SDL scancodes");
        job.pending.push_back({Kind::KeyDown,0,0,0,0,scancode});job.pending.push_back({Kind::KeyUp,0,0,0,0,scancode});
    }else{
        const auto x=coordinate(args,"x",width),y=coordinate(args,"y",height);
        if(action=="move")at(Kind::Motion,x,y);
        else if(action=="down"){at(Kind::Motion,x,y);at(Kind::Down,x,y);}
        else if(action=="up"){at(Kind::Motion,x,y);at(Kind::Up,x,y);}
        else if(action=="click"){at(Kind::Motion,x,y);at(Kind::Down,x,y);at(Kind::Up,x,y);}
        else if(action=="double_click"){at(Kind::Motion,x,y);at(Kind::Down,x,y);at(Kind::Up,x,y);at(Kind::Down,x,y);at(Kind::Up,x,y);}
        else if(action=="drag"){
            const auto x2=coordinate(args,"x2",width),y2=coordinate(args,"y2",height);
            at(Kind::Motion,x,y);at(Kind::Down,x,y);
            for(size_t step=1;step<=max_drag_steps;++step){const float t=float(step)/max_drag_steps;at(Kind::Motion,x+(x2-x)*t,y+(y2-y)*t);}
            at(Kind::Up,x2,y2);
        }else if(action=="wheel"){
            if(!args.contains("wheel")||!args.at("wheel").is_number())throw std::runtime_error("native_pointer wheel requires numeric wheel");
            const auto amount=args.at("wheel").get<double>();
            if(!std::isfinite(amount)||amount==0||std::abs(amount)>32)throw std::runtime_error("native_pointer wheel requires a nonzero step up to 32");
            at(Kind::Motion,x,y);Event event{Kind::Wheel,x,y,button,float(amount)};job.pending.push_back(event);
        }else throw std::runtime_error("native_pointer step action requires click, double_click, down, up, move, drag, wheel, key or wait");
    }
}
}

bool queue(const json& args,json& result,std::string& error){
    if(!game_thread||GetCurrentThreadId()!=game_thread){error="pointer input runs only on the game thread after its first GameUpdate";return false;}
    if(!mt2mp::lab::unlocked()){error="pointer input is limited to the launcher test profile";return false;}
    if(!args.is_object()||!args.contains("token")||!args.at("token").is_string()||!args.contains("action")||!args.at("action").is_string())
        throw std::runtime_error("native_pointer requires token and action");
    const auto token=args.at("token").get<std::string>(),action=args.at("action").get<std::string>();
    static const std::regex uuid("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}");
    if(!std::regex_match(token,uuid))throw std::runtime_error("native_pointer token requires a canonical lowercase UUID");
    if(jobs.contains(token)||retired.contains(token)){error="pointer input token already used; no replay";return false;}
    if(!active.empty()){error="pointer input "+active+" is still running";return false;}
    if(!pinned(error))return false;
    SDL_Window* window=nullptr;int width=0,height=0;if(!owned_window(window,width,height,error))return false;
    if(action=="window"){
        // Lab captures need a fixed client size; SDL owns the window size, so it is set through SDL.
        if(!args.contains("width")||!args.at("width").is_number_integer()||!args.contains("height")||!args.at("height").is_number_integer()||
           !args.contains("bordered")||!args.at("bordered").is_boolean())throw std::runtime_error("native_pointer window requires integer width, height and boolean bordered");
        const auto w=args.at("width").get<int>(),h=args.at("height").get<int>();const auto bordered=args.at("bordered").get<bool>();
        if(w<640||w>3840||h<360||h>2160)throw std::runtime_error("native_pointer window size lies outside 640x360 to 3840x2160");
        Job job{token,action};job.done=true;
        if(!SDL_SetWindowBordered(window,bordered)||!SDL_SetWindowSize(window,w,h)||
           (!bordered&&!SDL_SetWindowPosition(window,0,0))||!SDL_SyncWindow(window))job.error=std::string("SDL window change failed: ")+SDL_GetError();
        int actual_w=0,actual_h=0;
        if(job.error.empty()&&(!SDL_GetWindowSize(window,&actual_w,&actual_h)||actual_w!=w||actual_h!=h))
            job.error="SDL window size readback "+std::to_string(actual_w)+"x"+std::to_string(actual_h)+" differs from "+std::to_string(w)+"x"+std::to_string(h);
        if(job.error.empty())LOG_INFO("[PointerInput] window token={} size={}x{} bordered={}",token,w,h,bordered);
        else LOG_ERROR("[PointerInput] window token={} failed: {}",token,job.error);
        result=describe(remember(std::move(job)));
        error.clear();return true;
    }
    Job job{token,action};
    if(args.contains("spacing")){
        if(!args.at("spacing").is_number_integer())throw std::runtime_error("native_pointer spacing requires an integer");
        const auto spacing=args.at("spacing").get<int64_t>();
        if(spacing<0||spacing>max_spacing)throw std::runtime_error("native_pointer spacing requires 0 through 10 frames");
        job.spacing=uint64_t(spacing);
    }
    if(action=="sequence"){
        if(!args.contains("steps")||!args.at("steps").is_array())throw std::runtime_error("native_pointer sequence requires steps");
        const auto& steps=args.at("steps");
        if(steps.empty()||steps.size()>max_sequence_steps)throw std::runtime_error("native_pointer sequence requires 1 through 200 steps");
        for(const auto& step:steps){
            if(!step.is_object()||!step.contains("action")||!step.at("action").is_string())throw std::runtime_error("native_pointer sequence step requires action");
            append(step,step.at("action").get<std::string>(),job,width,height);
        }
    }else append(args,action,job,width,height);
    job.total=job.pending.size();
    active=token;next_frame=frame+1;
    LOG_INFO("[PointerInput] {} token={} queued events={} window={}x{}",action,token,job.total,width,height);
    result=describe(remember(std::move(job)));
    error.clear();return true;
}

bool receipt(const json& args,json& result,std::string& error){
    if(!args.is_object()||args.size()!=1||!args.contains("token")||!args.at("token").is_string())throw std::runtime_error("read_pointer requires exactly token");
    const auto token=args.at("token").get<std::string>();
    const auto found=jobs.find(token);
    if(found==jobs.end()){
        error=retired.contains(token)?"pointer input receipt evicted; the job finished before the newest "+std::to_string(max_jobs)+" jobs":
            "pointer input token unknown";
        return false;
    }
    result=describe(found->second);error.clear();return true;
}

void tick(){
    if(!game_thread)game_thread=GetCurrentThreadId();
    ++frame;
    if(active.empty()||frame<next_frame)return;
    auto& job=jobs.at(active);
    SDL_Window* window=nullptr;int width=0,height=0;std::string error;
    if(!owned_window(window,width,height,error))return finish(job,error);
    for(;;){
        const auto event=job.pending.front();job.pending.pop_front();
        if(event.kind==Kind::Wait){
            ++job.sent;job.sent_events.push_back({{"kind","wait"},{"frame",frame},{"frames",event.frames}});
            next_frame=frame+event.frames;
            if(job.pending.empty())finish(job,{});
            return;
        }
        if(event.kind==Kind::KeyDown||event.kind==Kind::KeyUp){
            if(!send_key(window,event,error))return finish(job,error);
        }else if(const auto seh=send_seh(event.kind,window,SDL_GetTicksNS(),event.x,event.y,event.button,event.wheel)){
            return finish(job,"SDL ingress SEH="+std::to_string(seh)+" at "+kind_name(event.kind)+"; effect unknown, no replay");
        }
        ++job.sent;
        job.sent_events.push_back({{"kind",kind_name(event.kind)},{"frame",frame},{"x",event.x},{"y",event.y}});
        if(job.pending.empty())return finish(job,{});
        if(job.spacing||job.pending.front().kind==Kind::Wait){next_frame=frame+std::max<uint64_t>(job.spacing,1);return;}
    }
}
}
