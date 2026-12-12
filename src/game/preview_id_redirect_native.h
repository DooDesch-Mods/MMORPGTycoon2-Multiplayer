#pragma once
#include "preview_id_space.h"
#include "state_digest_native.h"
#include "typed_action/tick_authority.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/hooks/framework_backend.h"
#include "mt2mp/hooks/minhook_backend.h"
#include <native_trace_draft.h>
#include <atomic>
#include <string>
#include <vector>

// Redirects the allocations of tool previews to the local ID range. The constructor of the
// native base object class takes every new object ID from one counter, so one hook there
// covers each preview and hover path. Allocations are routed by the Framework tick phase of the
// calling thread. A second hook on the ID lookup reports a shared phase that resolves a preview
// object.
namespace mt2mp::game::preview_id_redirect {
namespace ids=preview_ids;

static_assert(ids::tick_phase::simulation==MT2FW_MT2_TRACE_SIMULATION&&ids::tick_phase::task_drain==MT2FW_MT2_TRACE_TASK_DRAIN&&
              ids::tick_phase::command==MT2FW_MT2_TRACE_COMMAND&&ids::tick_phase::worker==MT2FW_MT2_TRACE_WORKER,
              "preview ID tick phases differ from the Framework trace phases");
static_assert(MT2FW_MT2_TICK_PHASE_SHARED(MT2FW_MT2_TRACE_SIMULATION)==ids::shared_phase(ids::tick_phase::simulation)&&
              MT2FW_MT2_TICK_PHASE_SHARED(MT2FW_MT2_TRACE_UI)==ids::shared_phase(ids::tick_phase::ui),
              "preview ID shared phases differ from the Framework rule");

// The running session says whether allocations are tracked at all. Game thread only.
struct Owner {
    const void* self=nullptr;
    bool (*session)(const void*)=nullptr;
};
inline Owner owner;
inline std::atomic<uint32_t> game_thread{0};
// The session state the game thread saw last, for allocations on other threads.
inline std::atomic<bool> session_running{false};
inline ids::TickPhaseSource tick_phase=nullptr;
inline uint64_t* counter=nullptr;
inline void (*original_construct)(void*)=nullptr;
inline void* (*original_find)(uint64_t)=nullptr;
inline bool attempted=false,installed=false;
inline std::string failure;

inline void bind(const void* self,bool (*session)(const void*)){owner={self,session};}
inline void unbind(const void* self){if(owner.self==self){owner={};session_running.store(false,std::memory_order_relaxed);}}
inline ids::Phase phase(){
    bool session=false;
    if(GetCurrentThreadId()==game_thread.load(std::memory_order_relaxed)){
        session=owner.self&&owner.session(owner.self);
        session_running.store(session,std::memory_order_relaxed);
    }else session=session_running.load(std::memory_order_relaxed);
    return ids::observe(tick_phase,session,action_session::tick_commands::authority::active());
}
inline void construct(void* object){
    ids::space().allocate(ids::route(phase()),*counter,[&]{original_construct(object);});
}
// Game thread, at the ordered step boundary, which the Framework marks as the Command phase. Any
// other value means the tick trace that publishes phases is not running, and every allocation of
// the game update would take a local ID.
inline bool phase_published(std::string& error){
    if(!installed||!tick_phase){error.clear();return true;}
    const auto now=tick_phase();
    if(now==ids::tick_phase::command){error.clear();return true;}
    error="Preview ID redirect needs the Framework tick trace: MT2FW_MT2_TickPhase reports phase "+std::to_string(now)+
        " at the ordered step boundary instead of command";
    return false;
}
inline void* find(uint64_t id){
    if(ids::is_local(id)&&ids::route(phase())==ids::Route::Shared)
        ids::space().require_shared(id,"a shared tick phase that looked up a preview object");
    return original_find(id);
}

struct Body {uintptr_t rva;size_t size;const char* sha256;};
inline constexpr Body construct_body{0x4821c0,486,"327549e3fad881fad80abc3530909a8faa241df5036987d2f0c6935b7e3d12e1"};
inline constexpr Body find_body{0x481f60,164,"f4623135fdbfb8588e0865c33e38c2f987c67a0b1926b0a12e672f1e0cdcd90f"};
inline constexpr uintptr_t counter_rva=0x13d9fa0;

inline bool fail(std::string& error,const std::string& cause){failure=cause;error=cause;return false;}
inline bool original_matches(uintptr_t image,const Body& body,std::string& error){
    std::vector<unsigned char> bytes(body.size);SIZE_T copied=0;
    if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(image+body.rva),bytes.data(),bytes.size(),&copied)||copied!=bytes.size())
        return fail(error,"Preview ID redirect body read failed RVA="+std::to_string(body.rva)+" Win32="+std::to_string(GetLastError()));
    if(mt2mp::sha256(bytes)!=body.sha256)return fail(error,"Preview ID redirect original body differs RVA="+std::to_string(body.rva));
    return true;
}
// Game thread. Installs once; a failure stays and is reported again on every later call.
// Only a complete installation switches the object ID digest component to the shared count.
inline bool install(std::string& error){
    if(installed){error.clear();return true;}
    if(attempted)return fail(error,failure.empty()?"Preview ID redirect earlier installation failed":failure);
    attempted=true;
    uintptr_t image=0;
    if(!state_digest_native::pinned_image(image,error))return fail(error,"Preview ID redirect needs the pinned executable on the game thread: "+error);
    if(!original_matches(image,construct_body,error)||!original_matches(image,find_body,error))return false;
    const auto framework=GetModuleHandleW(L"MT2Framework.dll");
    if(!framework)return fail(error,"Preview ID redirect needs the loaded MT2Framework.dll for the tick phase");
    tick_phase=reinterpret_cast<ids::TickPhaseSource>(GetProcAddress(framework,"MT2FW_MT2_TickPhase"));
    if(!tick_phase)return fail(error,"Preview ID redirect needs the Framework export MT2FW_MT2_TickPhase (Framework 0.6.4 or later) Win32="+std::to_string(GetLastError()));
    counter=reinterpret_cast<uint64_t*>(image+counter_rva);
    game_thread.store(GetCurrentThreadId(),std::memory_order_relaxed);
    void* const targets[2]={reinterpret_cast<void*>(image+construct_body.rva),reinterpret_cast<void*>(image+find_body.rva)};
    const auto created_construct=MH_CreateHook(targets[0],reinterpret_cast<void*>(&construct),reinterpret_cast<void**>(&original_construct));
    if(created_construct!=MH_OK||!original_construct)
        return fail(error,"Preview ID redirect constructor hook creation failed status="+std::to_string(created_construct)+" cause="+mt2mp::hooks::framework::process_backend().error());
    const auto created_find=MH_CreateHook(targets[1],reinterpret_cast<void*>(&find),reinterpret_cast<void**>(&original_find));
    if(created_find!=MH_OK||!original_find)
        return fail(error,"Preview ID redirect lookup hook creation failed status="+std::to_string(created_find)+" cause="+mt2mp::hooks::framework::process_backend().error());
    const auto enabled_construct=MH_EnableHook(targets[0]);
    if(enabled_construct!=MH_OK)return fail(error,"Preview ID redirect constructor hook enable failed status="+std::to_string(enabled_construct));
    const auto enabled_find=MH_EnableHook(targets[1]);
    if(enabled_find!=MH_OK){
        const auto disabled=MH_DisableHook(targets[0]);
        return fail(error,"Preview ID redirect lookup hook enable failed status="+std::to_string(enabled_find)+" constructor hook disable status="+std::to_string(disabled));
    }
    installed=true;
    // The counter now moves only in shared phases, so the digest sends that count and a
    // difference ends the session.
    action_session::tick_commands::state_digest::mark_preview_id_redirect_installed();
    LOG_INFO("[PreviewIds] Redirected preview allocations by Framework tick phase to the local ID range 0x40000000-0x7fffffff");
    error.clear();return true;
}
}
