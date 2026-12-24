#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "mt2mp/net/steam_link_native.h"
#include "mt2mp/net/steam_module.h"
#include "mt2mp/core/logger.h"
#include <windows.h>
#include <mutex>

namespace mt2mp::net::link {
namespace {
using Accessor=void*(*)();
using Send=int(*)(void*,const SteamIdentity&,const void*,uint32_t,int,int);
using Receive=int(*)(void*,int,void**,int);
using Session=bool(*)(void*,const SteamIdentity&);
using Release=void(*)(void*);
using SetGlobalInt32=bool(*)(void*,int,int32_t);
using RegisterCallback=void(*)(void*,int);
using UnregisterCallback=void(*)(void*);

// SteamNetworkingMessagesSessionRequest_t and SteamNetworkingMessagesSessionFailed_t are delivered through
// SteamAPI_RunCallbacks. The failure payload is a SteamNetConnectionInfo_t of 696 bytes whose first member
// is the remote identity and whose end reason sits at offset 180.
constexpr int session_request_callback=1251,session_failed_callback=1252;
constexpr size_t session_failed_size=696,end_reason_offset=180;

std::mutex active_mutex;
SteamLink* active=nullptr;
void __cdecl on_request(void*,void* parameter){
    if(!parameter)return;
    SteamIdentity identity;std::memcpy(&identity,parameter,sizeof(identity));
    std::lock_guard lock(active_mutex);
    if(active)active->session_requested(steam_id_of(identity));
}
void __cdecl on_failed(void*,void* parameter){
    if(!parameter)return;
    SteamIdentity identity;std::memcpy(&identity,parameter,sizeof(identity));
    int reason=0;std::memcpy(&reason,static_cast<const uint8_t*>(parameter)+end_reason_offset,sizeof(reason));
    std::lock_guard lock(active_mutex);
    if(active)active->session_failed(steam_id_of(identity),reason);
}
void __cdecl on_request_result(void* self,void* parameter,bool,uint64_t){on_request(self,parameter);}
void __cdecl on_failed_result(void* self,void* parameter,bool,uint64_t){on_failed(self,parameter);}
int __cdecl request_size(void*){return int(sizeof(SteamIdentity));}
int __cdecl failed_size(void*){return int(session_failed_size);}
// Same CCallbackBase layout as the lobby invite callback in steam_matchmaking.cpp.
void* request_vtable[5]={nullptr,nullptr,reinterpret_cast<void*>(&on_request_result),reinterpret_cast<void*>(&on_request),reinterpret_cast<void*>(&request_size)};
void* failed_vtable[5]={nullptr,nullptr,reinterpret_cast<void*>(&on_failed_result),reinterpret_cast<void*>(&on_failed),reinterpret_cast<void*>(&failed_size)};
struct alignas(8) CallbackObject {void** vfptr;uint8_t flags;uint8_t pad[3];int32_t id;};
CallbackObject request_callback{},failed_callback{};
bool callbacks_registered=false;

template<typename T>
bool resolve(HMODULE dll,const char* name,T& out,std::string& error){
    out=reinterpret_cast<T>(GetProcAddress(dll,name));
    if(out)return true;
    error=std::string("installed Steam API lacks ")+name;return false;
}
}

bool load_steam_messages_api(SteamMessagesApi& api,std::string& error){
    const auto dll=mt2mp::net::steam_module();
    if(!dll){error="Steam module unavailable";return false;}
    Accessor accessor=nullptr;
    if(!resolve(dll,"SteamAPI_SteamNetworkingMessages_SteamAPI_v002",accessor,error))return false;
    SteamMessagesApi value;value.self=accessor();
    if(!value.self){error="ISteamNetworkingMessages interface unavailable";return false;}
    Send send=nullptr;Receive receive=nullptr;Session accept=nullptr,close_session=nullptr;Release release=nullptr;
    if(!resolve(dll,"SteamAPI_ISteamNetworkingMessages_SendMessageToUser",send,error)||
       !resolve(dll,"SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel",receive,error)||
       !resolve(dll,"SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser",accept,error)||
       !resolve(dll,"SteamAPI_ISteamNetworkingMessages_CloseSessionWithUser",close_session,error)||
       !resolve(dll,"SteamAPI_SteamNetworkingMessage_t_Release",release,error))return false;
    value.send=send;value.receive=receive;value.accept=accept;value.close_session=close_session;value.release=release;
    std::string missing;
    if(!resolve(dll,"SteamAPI_ISteamNetworkingMessages_GetSessionConnectionInfo",value.connection_status,missing))
        LOG_NET_WARN("[SteamLink] Ping of Steam sessions unavailable: {}",missing);
    api=value;error.clear();return true;
}

bool load_steam_config_api(SteamConfigApi& api,std::string& error){
    const auto dll=mt2mp::net::steam_module();
    if(!dll){error="Steam module unavailable";return false;}
    Accessor accessor=nullptr;SetGlobalInt32 set=nullptr;
    if(!resolve(dll,"SteamAPI_SteamNetworkingUtils_SteamAPI_v004",accessor,error)||
       !resolve(dll,"SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32",set,error))return false;
    SteamConfigApi value;value.self=accessor();value.set_global_int32=set;
    if(!value.self){error="ISteamNetworkingUtils interface unavailable";return false;}
    api=value;error.clear();return true;
}

bool register_steam_messages_callbacks(std::string& error){
    if(callbacks_registered){error.clear();return true;}
    const auto dll=mt2mp::net::steam_module();
    RegisterCallback register_callback=nullptr;
    if(!dll||!resolve(dll,"SteamAPI_RegisterCallback",register_callback,error)){if(error.empty())error="Steam module unavailable";return false;}
    request_callback={&request_vtable[2],0,{},session_request_callback};
    failed_callback={&failed_vtable[2],0,{},session_failed_callback};
    register_callback(&request_callback,session_request_callback);
    register_callback(&failed_callback,session_failed_callback);
    callbacks_registered=true;
    LOG_NET_INFO("[SteamLink] Steam messages session callbacks registered");
    error.clear();return true;
}

void unregister_steam_messages_callbacks(){
    if(!callbacks_registered)return;
    const auto dll=mt2mp::net::steam_module();
    UnregisterCallback unregister_callback=nullptr;
    std::string error;
    if(!dll||!resolve(dll,"SteamAPI_UnregisterCallback",unregister_callback,error)){
        LOG_NET_WARN("[SteamLink] Steam messages callbacks stay registered: {}",error.empty()?"Steam module unavailable":error);return;
    }
    unregister_callback(&request_callback);unregister_callback(&failed_callback);
    callbacks_registered=false;
    LOG_NET_INFO("[SteamLink] Steam messages session callbacks unregistered");
}

void set_active_steam_link(SteamLink* link){
    std::lock_guard lock(active_mutex);
    active=link;
}
}
