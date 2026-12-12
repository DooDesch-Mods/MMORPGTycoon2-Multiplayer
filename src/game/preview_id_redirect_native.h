#pragma once
#include "preview_id_space.h"
#include "state_digest_native.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/hooks/framework_backend.h"
#include "mt2mp/hooks/minhook_backend.h"
#include <atomic>
#include <string>
#include <vector>

// Redirects the allocations of tool previews to the local ID range. The constructor of the
// native base object class takes every new object ID from one counter, so one hook there
// covers each preview and hover path. A second hook on the ID lookup reports an ordered tick
// that resolves a preview object.
namespace mt2mp::game::preview_id_redirect {
namespace ids=preview_ids;

// The running session says when allocations are local. Game thread only.
struct Owner {
    const void* self=nullptr;
    bool (*session)(const void*)=nullptr;
    bool (*tick)(const void*)=nullptr;
};
inline Owner owner;
inline std::atomic<uint32_t> game_thread{0};
inline uint64_t* counter=nullptr;
inline void (*original_construct)(void*)=nullptr;
inline void* (*original_find)(uint64_t)=nullptr;
inline bool attempted=false,installed=false;
inline std::string failure;

inline void bind(const void* self,bool (*session)(const void*),bool (*tick)(const void*)){owner={self,session,tick};}
inline void unbind(const void* self){if(owner.self==self)owner={};}
inline ids::Phase phase(){
    ids::Phase value;
    value.game_thread=GetCurrentThreadId()==game_thread.load(std::memory_order_relaxed);
    if(value.game_thread&&owner.self){value.session=owner.session(owner.self);value.tick=owner.tick(owner.self);}
    return value;
}
inline void construct(void* object){
    ids::space().allocate(ids::route(phase()),*counter,[&]{original_construct(object);});
}
inline void* find(uint64_t id){
    if(ids::is_local(id)){
        const auto now=phase();
        if(now.session&&now.tick)ids::space().require_shared(id,"an ordered tick that looked up a preview object");
    }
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
    // The counter now moves only for work inside ordered ticks, so the digest sends that count.
    action_session::tick_commands::state_digest::mark_preview_id_redirect_installed();
    LOG_INFO("[PreviewIds] Redirected preview allocations to the local ID range 0x40000000-0x7fffffff");
    LOG_INFO("[StateDigest] object_ids reports only; in-tick preview allocations are routed by tick phase in a later build");
    error.clear();return true;
}
}
