// Steam user identity: local Steam ID and friend persona names.

#include "mt2mp/net/steam_networking.h"
#include "mt2mp/net/steam_module.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/config.h"

#include <windows.h>
#include <cstring>
#include <cstdio>
#include <string>

// Flat C API types
using FnGetSteamID = uint64_t(*)(void* self);
using FnSteamUser = void*(*)();
using FnSteamFriends = void*(*)();
using FnGetPersonaName = const char*(*)(void* self, uint64_t steamID);

namespace mt2mp::net {


// Function pointers
static FnGetSteamID fn_GetSteamID = nullptr;
static FnGetPersonaName fn_GetPersonaName = nullptr;

static void* g_user_iface = nullptr;
static void* g_friends_iface = nullptr;

static HMODULE get_steam() { return steam_module(); }

template<typename T>
static T load_fn(const char* name) {
    return reinterpret_cast<T>(GetProcAddress(get_steam(), name));
}

SteamNetworking& SteamNetworking::instance() {
    static SteamNetworking inst;
    return inst;
}

bool SteamNetworking::init() {
    if (initialized_) return true;
    if (!get_steam()) { LOG_STEAM_ERROR("Cannot resolve exact selected Steam module"); return false; }

    // Get ISteamUser
    auto fn_user_acc = load_fn<FnSteamUser>("SteamAPI_SteamUser_v023");
    if (!fn_user_acc) fn_user_acc = load_fn<FnSteamUser>("SteamUser");
    if (fn_user_acc) g_user_iface = fn_user_acc();

    // Get ISteamFriends
    using FindFn = void*(*)(int32_t, const char*);
    using GetHUserFn = int32_t(*)();
    auto find_fn = load_fn<FindFn>("SteamInternal_FindOrCreateUserInterface");
    auto get_huser = load_fn<GetHUserFn>("SteamAPI_GetHSteamUser");
    if (find_fn && get_huser) {
        int32_t huser = get_huser();
        g_friends_iface = find_fn(huser, "SteamFriends018");
        if (!g_friends_iface) g_friends_iface = find_fn(huser, "SteamFriends017");
    }

    // Load functions
    fn_GetSteamID = load_fn<FnGetSteamID>("SteamAPI_ISteamUser_GetSteamID");
    fn_GetPersonaName = load_fn<FnGetPersonaName>("SteamAPI_ISteamFriends_GetFriendPersonaName");

    if (!fn_GetSteamID) { LOG_STEAM_ERROR("Missing GetSteamID"); return false; }

    initialized_ = true;
    LOG_STEAM_INFO("Lobby Data Transport initialized, local ID: {}", local_steam_id());
    return true;
}

void SteamNetworking::shutdown() {
    initialized_ = false;
}

std::string SteamNetworking::get_persona_name(uint64_t steam_id) {
    if (!fn_GetPersonaName || !g_friends_iface) return std::to_string(steam_id);
    const char* name = fn_GetPersonaName(g_friends_iface, steam_id);
    return (name && name[0]) ? name : std::to_string(steam_id);
}

uint64_t SteamNetworking::local_steam_id() const {
    if (!fn_GetSteamID || !g_user_iface) return 0;
    return fn_GetSteamID(g_user_iface);
}

} // namespace mt2mp::net
