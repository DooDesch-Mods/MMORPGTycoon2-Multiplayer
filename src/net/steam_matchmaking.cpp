#include "mt2mp/net/steam_matchmaking.h"
#include "mt2mp/net/lobby_admission.h"
#include "mt2mp/net/steam_module.h"
#include "mt2mp/net/steam_networking.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/config.h"

#include <windows.h>
#include <chrono>
#include <algorithm>
#include <mutex>
#include "mt2mp/net/steam_presence.h"

// Flat C API types
using FnCreateLobby = uint64_t(*)(void* self, int eLobbyType, int cMaxMembers);
using FnJoinLobby = uint64_t(*)(void* self, uint64_t steamIDLobby);
using FnLeaveLobby = void(*)(void* self, uint64_t steamIDLobby);
using FnGetLobbyOwner = uint64_t(*)(void* self, uint64_t steamIDLobby);
using FnSetLobbyData = bool(*)(void* self, uint64_t steamIDLobby, const char* k, const char* v);
using FnGetLobbyData = const char*(*)(void* self, uint64_t steamIDLobby, const char* k);
using FnRequestLobbyList = uint64_t(*)(void* self);
using FnAddStringFilter = void(*)(void* self, const char* k, const char* v, int cmp);
using FnAddDistanceFilter = void(*)(void* self, int distance);
using FnGetLobbyByIndex = uint64_t(*)(void* self, int iLobby);
using FnMatchmakingAccessor = void*(*)();

// SteamUtils for polling async call results
using FnSteamUtilsAccessor = void*(*)();
using FnIsAPICallCompleted = bool(*)(void* self, uint64_t hCall, bool* pbFailed);
using FnGetAPICallResult = bool(*)(void* self, uint64_t hCall, void* pCb, int cubCb, int iExpected, bool* pbFailed);

#pragma pack(push, 8)
struct LobbyCreated_t {
    uint32_t m_eResult;
    uint32_t m_pad;
    uint64_t m_ulSteamIDLobby;
};
#pragma pack(pop)
constexpr int k_LobbyCreated = 513;

// Forward declarations for lobby invite callback (defined before poll())
static void __cdecl cb_run_lobby_join(void* thisptr, void* pvParam);
static void __cdecl cb_run_lobby_join_result(void* thisptr, void* pvParam, bool bIOFailure, uint64_t hCall);
static int  __cdecl cb_get_size_lobby_join(void* thisptr);

constexpr int k_GameLobbyJoinRequested = 333;

static void* g_lobby_join_vtable_storage[5] = {
    nullptr, nullptr,
    reinterpret_cast<void*>(&cb_run_lobby_join_result),
    reinterpret_cast<void*>(&cb_run_lobby_join),
    reinterpret_cast<void*>(&cb_get_size_lobby_join),
};
static void** g_lobby_join_vtable = &g_lobby_join_vtable_storage[2];

struct alignas(8) LobbyJoinCallbackObj {
    void** vfptr;
    uint8_t m_nCallbackFlags;
    uint8_t _pad[3];
    int32_t m_iCallback;
};
static LobbyJoinCallbackObj g_lobby_join_cb;
static bool g_lobby_join_cb_registered = false;
#pragma pack(push, 8)
struct GameLobbyJoinRequested_t {
    uint64_t m_steamIDLobby;
    uint64_t m_steamIDFriend;
};
#pragma pack(pop)
// Steam delivers the event on the thread that runs its callbacks; poll() takes it on the game thread.
static std::mutex g_invite_mutex;
static GameLobbyJoinRequested_t g_pending_invite{};
static std::chrono::steady_clock::time_point g_next_invite_init{};

// ── GameLobbyJoinRequested callback implementations ──────────
static void __cdecl cb_run_lobby_join(void* thisptr, void* pvParam) {
    auto* ev = reinterpret_cast<GameLobbyJoinRequested_t*>(pvParam);
    if (ev && ev->m_steamIDLobby != 0) {
        { std::lock_guard lock(g_invite_mutex); g_pending_invite = *ev; }
        LOG_STEAM_INFO("GameLobbyJoinRequested received lobby={}", ev->m_steamIDLobby);
    } else LOG_STEAM_ERROR("GameLobbyJoinRequested rejected: missing event or zero lobby ID");
}

static void __cdecl cb_run_lobby_join_result(void* thisptr, void* pvParam, bool bIOFailure, uint64_t hCall) {
}

static int __cdecl cb_get_size_lobby_join(void* thisptr) {
    return sizeof(GameLobbyJoinRequested_t);
}

namespace mt2mp::net {

static void* g_mm_iface = nullptr;
static void* g_utils_iface = nullptr;

static FnCreateLobby fn_CreateLobby = nullptr;
static FnJoinLobby fn_JoinLobby = nullptr;
static FnLeaveLobby fn_LeaveLobby = nullptr;
static FnGetLobbyOwner fn_GetLobbyOwner = nullptr;
static FnSetLobbyData fn_SetLobbyData = nullptr;
static FnGetLobbyData fn_GetLobbyData = nullptr;
static FnRequestLobbyList fn_RequestLobbyList = nullptr;
static FnAddStringFilter fn_AddStringFilter = nullptr;
static FnAddDistanceFilter fn_AddDistanceFilter = nullptr;
static FnGetLobbyByIndex fn_GetLobbyByIndex = nullptr;
static FnIsAPICallCompleted fn_IsCallCompleted = nullptr;
static FnGetAPICallResult fn_GetCallResult = nullptr;

static LobbyListCallback g_pending_list_cb;
static uint64_t g_pending_list_call = 0;
static std::chrono::steady_clock::time_point g_list_started;

#pragma pack(push, 8)
struct LobbyEnter_t {
    uint64_t m_ulSteamIDLobby;
    uint32_t m_rgfChatPermissions;
    uint32_t m_bLocked;
    uint32_t m_EChatRoomEnterResponse; // 1 = success
};
#pragma pack(pop)
constexpr int k_LobbyEnter = 504;
struct LobbyMatchList_t { uint32_t m_nLobbiesMatching; };
constexpr int k_LobbyMatchList = 510;

static void steam_log(lobby::LogLevel level, const std::string& text) {
    if (level == lobby::LogLevel::Error) LOG_STEAM_ERROR("{}", text);
    else if (level == lobby::LogLevel::Warn) LOG_STEAM_WARN("{}", text);
    else LOG_STEAM_INFO("{}", text);
}

// The asynchronous lobby calls of the loaded Steam module.
class SteamPort final : public lobby::AdmissionPort {
public:
    void* matchmaking = nullptr;
    uint64_t create(int limit, bool is_public) override { return fn_CreateLobby(matchmaking, is_public ? 2 : 1, limit); }
    uint64_t join(uint64_t target) override { return fn_JoinLobby(matchmaking, target); }
    void leave(uint64_t target) override { fn_LeaveLobby(matchmaking, target); }
    lobby::CallAnswer answer(uint64_t call, bool create) override {
        bool call_failed = false, io_failed = false;
        if (!fn_IsCallCompleted(g_utils_iface, call, &call_failed)) return {};
        lobby::CallAnswer answer;
        answer.completed = true;
        LobbyCreated_t created{};
        LobbyEnter_t entered{};
        const bool got = create
            ? fn_GetCallResult(g_utils_iface, call, &created, sizeof(created), k_LobbyCreated, &io_failed)
            : fn_GetCallResult(g_utils_iface, call, &entered, sizeof(entered), k_LobbyEnter, &io_failed);
        answer.delivered = got && !call_failed && !io_failed;
        if (!answer.delivered) {
            LOG_STEAM_ERROR("Lobby call={} ended without a result got={} call_failed={} io_failed={}", call, got, call_failed, io_failed);
            return answer;
        }
        answer.result = create ? created.m_eResult : entered.m_EChatRoomEnterResponse;
        answer.lobby = create ? created.m_ulSteamIDLobby : entered.m_ulSteamIDLobby;
        return answer;
    }
};
static SteamPort g_port;
static lobby::Admission g_admission{g_port, steam_log};
static lobby::Watch g_watch;

static HMODULE get_steam() { return steam_module(); }

template<typename T>
static T load_fn(const char* name) {
    return reinterpret_cast<T>(GetProcAddress(get_steam(), name));
}

static void restore_rich_presence();

SteamMatchmaking& SteamMatchmaking::instance() {
    static SteamMatchmaking inst;
    return inst;
}

bool SteamMatchmaking::init() {
    if (steam_matchmaking_) return true;
    if (!get_steam()) return false;

    // Get matchmaking interface
    auto accessor = load_fn<FnMatchmakingAccessor>("SteamAPI_SteamMatchmaking_v009");
    if (!accessor) accessor = load_fn<FnMatchmakingAccessor>("SteamMatchmaking");
    if (!accessor) {
        using FindFn = void*(*)(int32_t, const char*);
        using GetHUserFn = int32_t(*)();
        auto find_fn = load_fn<FindFn>("SteamInternal_FindOrCreateUserInterface");
        auto get_huser = load_fn<GetHUserFn>("SteamAPI_GetHSteamUser");
        if (find_fn && get_huser)
            steam_matchmaking_ = find_fn(get_huser(), "SteamMatchMaking009");
    } else {
        steam_matchmaking_ = accessor();
    }

    if (!steam_matchmaking_) { LOG_STEAM_WARN("ISteamMatchmaking not available"); return false; }

    // Get SteamUtils for async call result polling
    auto utils_acc = load_fn<FnSteamUtilsAccessor>("SteamAPI_SteamUtils_v010");
    if (!utils_acc) utils_acc = load_fn<FnSteamUtilsAccessor>("SteamUtils");
    if (utils_acc) g_utils_iface = utils_acc();

    // Load all functions
    fn_CreateLobby = load_fn<FnCreateLobby>("SteamAPI_ISteamMatchmaking_CreateLobby");
    fn_JoinLobby = load_fn<FnJoinLobby>("SteamAPI_ISteamMatchmaking_JoinLobby");
    fn_LeaveLobby = load_fn<FnLeaveLobby>("SteamAPI_ISteamMatchmaking_LeaveLobby");
    fn_GetLobbyOwner = load_fn<FnGetLobbyOwner>("SteamAPI_ISteamMatchmaking_GetLobbyOwner");
    fn_SetLobbyData = load_fn<FnSetLobbyData>("SteamAPI_ISteamMatchmaking_SetLobbyData");
    fn_GetLobbyData = load_fn<FnGetLobbyData>("SteamAPI_ISteamMatchmaking_GetLobbyData");
    fn_RequestLobbyList = load_fn<FnRequestLobbyList>("SteamAPI_ISteamMatchmaking_RequestLobbyList");
    fn_AddStringFilter = load_fn<FnAddStringFilter>("SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter");
    fn_AddDistanceFilter = load_fn<FnAddDistanceFilter>("SteamAPI_ISteamMatchmaking_AddRequestLobbyListDistanceFilter");
    fn_GetLobbyByIndex = load_fn<FnGetLobbyByIndex>("SteamAPI_ISteamMatchmaking_GetLobbyByIndex");
    fn_IsCallCompleted = load_fn<FnIsAPICallCompleted>("SteamAPI_ISteamUtils_IsAPICallCompleted");
    fn_GetCallResult = load_fn<FnGetAPICallResult>("SteamAPI_ISteamUtils_GetAPICallResult");

    if (!fn_CreateLobby || !fn_JoinLobby || !fn_LeaveLobby || !fn_RequestLobbyList ||
        !fn_AddStringFilter || !fn_AddDistanceFilter || !fn_GetLobbyByIndex || !fn_GetLobbyData ||
        !g_utils_iface || !fn_IsCallCompleted || !fn_GetCallResult) {
        LOG_STEAM_ERROR("Lobby operations unavailable: required async Steam API missing");
        steam_matchmaking_ = nullptr;
        return false;
    }

    // Register GameLobbyJoinRequested_t callback for Steam invite handling
    if (!g_lobby_join_cb_registered) {
        using FnRegisterCb = void(*)(void*, int);
        auto fn_register = reinterpret_cast<FnRegisterCb>(
            GetProcAddress(get_steam(), "SteamAPI_RegisterCallback"));
        if (!fn_register) {
            LOG_STEAM_ERROR("Lobby invite handling unavailable: SteamAPI_RegisterCallback export missing");
            steam_matchmaking_ = nullptr;
            return false;
        }
        if (fn_register) {
            g_lobby_join_cb.vfptr = g_lobby_join_vtable;
            g_lobby_join_cb.m_nCallbackFlags = 0;
            memset(g_lobby_join_cb._pad, 0, sizeof(g_lobby_join_cb._pad));
            g_lobby_join_cb.m_iCallback = k_GameLobbyJoinRequested;
            fn_register(&g_lobby_join_cb, k_GameLobbyJoinRequested);
            g_lobby_join_cb_registered = true;
            LOG_STEAM_INFO("Registered GameLobbyJoinRequested_t callback (ID {})", k_GameLobbyJoinRequested);
        }
    }

    g_port.matchmaking = steam_matchmaking_;
    LOG_STEAM_INFO("SteamMatchmaking loaded (utils={}, async={})",
        g_utils_iface ? "yes" : "no",
        (fn_IsCallCompleted && fn_GetCallResult) ? "yes" : "no");
    return true;
}

void SteamMatchmaking::shutdown() {
    if (in_lobby()) leave_lobby();
    restore_rich_presence();
    steam_matchmaking_ = nullptr;
}

bool SteamMatchmaking::available(const LobbyJoinedCallback& cb) {
    unavailable_.clear();
    if (steam_matchmaking_) return true;
    unavailable_ = "Steam lobby interface unavailable";
    LOG_STEAM_ERROR("Lobby admission rejected: {}", unavailable_);
    if (cb) cb(false, 0);
    return false;
}

void SteamMatchmaking::create_lobby(int max_players, LobbyCreatedCallback cb, bool public_lobby) {
    if (!available(cb)) return;
    g_admission.create(max_players, public_lobby, [this, cb = std::move(cb)](bool ok, uint64_t id) {
        if (ok) entered();
        if (cb) cb(ok, id);
    }, std::chrono::steady_clock::now());
}

void SteamMatchmaking::join_lobby(uint64_t lobby_id, LobbyJoinedCallback cb) {
    if (!available(cb)) return;
    g_admission.join(lobby_id, [this, cb = std::move(cb)](bool ok, uint64_t id) {
        if (ok) entered();
        if (cb) cb(ok, id);
    }, std::chrono::steady_clock::now());
}

const std::string& SteamMatchmaking::admission_error() const { return unavailable_.empty() ? g_admission.error() : unavailable_; }
lobby::Refusal SteamMatchmaking::refusal() const { return unavailable_.empty() ? g_admission.refusal() : lobby::Refusal::Unavailable; }

void SteamMatchmaking::entered() {
    if (!SteamNetworking::instance().init()) LOG_STEAM_WARN("Local Steam ID unavailable; the lobby view cannot check its own membership");
    g_watch.enter(SteamNetworking::instance().local_steam_id());
    refresh_view();
}

void SteamMatchmaking::refresh_view() {
    if (!steam_matchmaking_ || !in_lobby() || g_watch.lost()) return;
    const auto owner = fn_GetLobbyOwner ? fn_GetLobbyOwner(steam_matchmaking_, current_lobby_id()) : 0;
    if (g_watch.observe(owner, read_members(), std::chrono::steady_clock::now()))
        LOG_STEAM_ERROR("Lobby {} lost: Steam no longer lists this account or the lobby owner", current_lobby_id());
}

// Get lobby members for auto-accept
using FnGetNumMembers = int(*)(void*, uint64_t);
using FnGetMemberByIdx = uint64_t(*)(void*, uint64_t, int);

static FnGetNumMembers fn_GetNumMembers_cached = nullptr;
static FnGetMemberByIdx fn_GetMemberByIdx_cached = nullptr;

std::vector<uint64_t> SteamMatchmaking::get_lobby_members() const { return g_watch.members(); }

std::vector<uint64_t> SteamMatchmaking::read_members() const {
    std::vector<uint64_t> members;

    if (!fn_GetNumMembers_cached) {
        fn_GetNumMembers_cached = reinterpret_cast<FnGetNumMembers>(
            GetProcAddress(get_steam(), "SteamAPI_ISteamMatchmaking_GetNumLobbyMembers"));
    }
    if (!fn_GetMemberByIdx_cached) {
        fn_GetMemberByIdx_cached = reinterpret_cast<FnGetMemberByIdx>(
            GetProcAddress(get_steam(), "SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex"));
    }

    if (fn_GetNumMembers_cached && fn_GetMemberByIdx_cached) {
        int count = fn_GetNumMembers_cached(steam_matchmaking_, current_lobby_id());
        for (int i = 0; i < count; ++i) {
            uint64_t member = fn_GetMemberByIdx_cached(steam_matchmaking_, current_lobby_id(), i);
            if (member != 0) members.push_back(member);
        }
    }
    return members;
}

void SteamMatchmaking::poll() {
    // Register before the first accepted invite, even with the Multiplayer panel closed.
    // Local tests do not bind a handler and must not start an online session here.
    if (invite_handler_ && !steam_matchmaking_) {
        const auto now = std::chrono::steady_clock::now();
        if (now < g_next_invite_init) return;
        g_next_invite_init = now + std::chrono::seconds(2);
        if (!init()) return;
    }
    if (invite_handler_) {
        GameLobbyJoinRequested_t invite{};
        { std::lock_guard lock(g_invite_mutex); std::swap(invite, g_pending_invite); }
        if (invite.m_steamIDLobby) {
            LOG_STEAM_INFO("Steam invite received for lobby {}; routing through native admission", invite.m_steamIDLobby);
            invite_handler_(invite.m_steamIDLobby, invite.m_steamIDFriend);
        }
    }

    if (steam_matchmaking_) {
        g_admission.poll(std::chrono::steady_clock::now());
        refresh_view();
    }

    if (g_pending_list_call && g_utils_iface && fn_IsCallCompleted && fn_GetCallResult) {
        bool failed = false;
        if (fn_IsCallCompleted(g_utils_iface, g_pending_list_call, &failed)) {
            LobbyMatchList_t result{};
            bool io_failed = false;
            bool got = fn_GetCallResult(g_utils_iface, g_pending_list_call, &result, sizeof(result), k_LobbyMatchList, &io_failed);
            auto cb = std::move(g_pending_list_cb);
            g_pending_list_call = 0;
            std::vector<LobbyInfo> lobbies;
            if (got && !failed && !io_failed && fn_GetLobbyByIndex && fn_GetLobbyData) {
                using FnGetLimit = int(*)(void*, uint64_t);
                auto limit = load_fn<FnGetLimit>("SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit");
                auto members = load_fn<FnGetNumMembers>("SteamAPI_ISteamMatchmaking_GetNumLobbyMembers");
                for (uint32_t i = 0; i < result.m_nLobbiesMatching && i < 50; ++i) {
                    uint64_t id = fn_GetLobbyByIndex(steam_matchmaking_, static_cast<int>(i));
                    if (!id) continue;
                    LobbyInfo info{}; info.lobby_id = id;
                    auto name = fn_GetLobbyData(steam_matchmaking_, id, "host_name");
                    info.host_name = name ? name : "";
                    auto save = fn_GetLobbyData(steam_matchmaking_, id, "game_name");
                    info.save_name = save ? save : "";
                    info.player_count = members ? members(steam_matchmaking_, id) : 0;
                    info.max_players = limit ? limit(steam_matchmaking_, id) : 0;
                    auto state=fn_GetLobbyData(steam_matchmaking_,id,"lobby_state");info.state=state?state:"";
                    if(!members||!limit||info.player_count<1||info.max_players<info.player_count||info.max_players>4)info.state="unavailable";
                    if(info.state!="open"&&info.state!="preparing"&&info.state!="playing"&&info.state!="leaving")info.state="unavailable";
                    lobbies.push_back(std::move(info));
                }
            } else LOG_STEAM_ERROR("Lobby search failed: got={}, call={}, io={}", got, failed, io_failed);
            if (got && !failed && !io_failed) LOG_STEAM_INFO("Public lobby search completed matches={} usable={}", result.m_nLobbiesMatching, lobbies.size());
            if (cb) cb(got && !failed && !io_failed && fn_GetLobbyByIndex && fn_GetLobbyData, lobbies);
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (g_pending_list_call && now - g_list_started > std::chrono::seconds(20)) {
        g_pending_list_call = 0;
        LOG_STEAM_ERROR("Lobby search timed out after 20 seconds");
        auto cb = std::move(g_pending_list_cb);
        if (cb) cb(false, {});
    }
}

void SteamMatchmaking::leave_lobby() {
    update_rich_presence(false, false, false, true, 0);
    g_admission.cancel(std::chrono::steady_clock::now());
    if (!in_lobby()) return;
    LOG_STEAM_INFO("Leaving lobby {}", current_lobby_id());
    g_admission.leave();
    g_watch.clear();
}

void SteamMatchmaking::request_lobby_list(LobbyListCallback cb) {
    if (!steam_matchmaking_ || !fn_RequestLobbyList || !fn_AddStringFilter || !fn_AddDistanceFilter || g_pending_list_call != 0) {
        LOG_STEAM_ERROR("Lobby search rejected: unavailable Steam interface or pending request");
        if (cb) cb(false, {});
        return;
    }
    fn_AddDistanceFilter(steam_matchmaking_, 3); // Steam worldwide search for the small co-op lobby pool.
    fn_AddStringFilter(steam_matchmaking_,"mt2mp","1",0);
    fn_AddStringFilter(steam_matchmaking_,"mt2mp_version",MOD_VERSION,0);
    g_pending_list_call = fn_RequestLobbyList(steam_matchmaking_);
    if (!g_pending_list_call) {
        LOG_STEAM_ERROR("Lobby search returned null handle");
        if (cb) cb(false, {});
        return;
    }
    LOG_STEAM_INFO("Public lobby search requested worldwide version={} handle={}", MOD_VERSION, g_pending_list_call);
    g_pending_list_cb = std::move(cb);
    g_list_started = std::chrono::steady_clock::now();
}

std::string SteamMatchmaking::get_lobby_data(const char* key) const {
    if (!steam_matchmaking_ || !fn_GetLobbyData || !in_lobby()) return "";
    const char* v = fn_GetLobbyData(steam_matchmaking_, current_lobby_id(), key);
    return v ? v : "";
}

bool SteamMatchmaking::publish_lobby_data(const char* key,const std::string& value,std::string& error){
    if(!steam_matchmaking_||!fn_SetLobbyData||!fn_GetLobbyData||!in_lobby()||!is_host()||!key||!fn_SetLobbyData(steam_matchmaking_,current_lobby_id(),key,value.c_str())){error="Steam Host metadata setter rejected key="+std::string(key?key:"");LOG_STEAM_ERROR("{}",error);return false;}
    const char* actual=fn_GetLobbyData(steam_matchmaking_,current_lobby_id(),key);
    if(!actual||value!=actual){error="Steam Host metadata local readback differs key="+std::string(key);LOG_STEAM_ERROR("{}",error);return false;}
    error.clear();return true;
}
bool SteamMatchmaking::set_lobby_joinable(bool value,std::string& error){
    using Set=bool(*)(void*,uint64_t,bool);auto set=load_fn<Set>("SteamAPI_ISteamMatchmaking_SetLobbyJoinable");
    if(!steam_matchmaking_||!set||!in_lobby()||!is_host()||!set(steam_matchmaking_,current_lobby_id(),value)){error="Steam Host SetLobbyJoinable rejected";LOG_STEAM_ERROR("{}",error);return false;}
    error.clear();return true;
}
bool SteamMatchmaking::set_member_data(const char* key, const std::string& value) {
    using Set = void(*)(void*, uint64_t, const char*, const char*);
    const auto set = load_fn<Set>("SteamAPI_ISteamMatchmaking_SetLobbyMemberData");
    if (!steam_matchmaking_ || !set || !in_lobby()) {
        LOG_STEAM_ERROR("Lobby member data not set key={}: {}", key, set ? "no joined lobby" : "SetLobbyMemberData export missing");
        return false;
    }
    set(steam_matchmaking_, current_lobby_id(), key, value.c_str());
    return true;
}
std::string SteamMatchmaking::member_data(uint64_t member, const char* key) const {
    using Get = const char*(*)(void*, uint64_t, uint64_t, const char*);
    if (!steam_matchmaking_ || !in_lobby()) return {};
    static const auto get = load_fn<Get>("SteamAPI_ISteamMatchmaking_GetLobbyMemberData");
    if (!get) return {};
    const char* value = get(steam_matchmaking_, current_lobby_id(), member, key);
    return value ? value : "";
}

bool SteamMatchmaking::in_lobby() const { return g_admission.lobby() != 0; }
bool SteamMatchmaking::lobby_lost() const { return g_watch.lost(); }
bool SteamMatchmaking::is_host() const { return g_admission.created(); }
uint64_t SteamMatchmaking::current_lobby_id() const { return g_admission.lobby(); }
uint64_t SteamMatchmaking::host_steam_id() const { return g_watch.owner(); }

std::string SteamMatchmaking::launch_parameters() const {
    using Access = void*(*)();
    using Get = int(*)(void*, char*, int);
    const auto access = load_fn<Access>("SteamAPI_SteamApps_v008");
    const auto get = load_fn<Get>("SteamAPI_ISteamApps_GetLaunchCommandLine");
    void* apps = access ? access() : nullptr;
    if (!apps || !get) { LOG_STEAM_WARN("Steam launch parameters unreadable: ISteamApps launch command line missing"); return {}; }
    char text[1024]{};
    const int length = get(apps, text, int(sizeof(text)));
    text[sizeof(text) - 1] = 0;
    return length > 0 ? text : "";
}

void SteamMatchmaking::set_invite_handler(LobbyInviteHandler handler) { invite_handler_ = std::move(handler); }

#include "steam_presence.inc"

} // namespace mt2mp::net
