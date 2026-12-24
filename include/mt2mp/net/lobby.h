#pragma once
#include "mt2mp/net/session_binding.h"
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// One lobby model for the Steam lobby and the local relay lobby. It owns the lobby states, the
// metadata the Host publishes, the build check a joining player runs before anything is loaded,
// and which lobby actions are allowed. It knows no game memory, no UI and no transport: the
// matchmaking calls go through Backend, and the game feeds Progress once per tick.
namespace mt2mp::net::lobby {

using Clock = std::chrono::steady_clock;

inline constexpr int max_members = 4;
inline constexpr auto admission_limit = std::chrono::seconds(20);
inline constexpr auto leaving_limit = std::chrono::seconds(10);
// Lobby metadata keys. "lobby_state" and "game_name" keep their wire values so search lists read them unchanged.
inline constexpr const char* key_marker = "mt2mp";
inline constexpr const char* key_version = "mt2mp_version";
inline constexpr const char* key_build = "mt2mp_build";
inline constexpr const char* key_host_name = "host_name";
inline constexpr const char* key_world = "game_name";
inline constexpr const char* key_state = "lobby_state";
inline constexpr const char* world_unselected = "Welt wird ausgewählt";

enum class State : uint8_t { Idle, Admitting, Open, Preparing, Playing, Leaving, Failed };
enum class Role : uint8_t { None, Host, Client };
enum class Cause : uint8_t {
    None, AdmissionFailed, AdmissionTimeout, NotJoinable, BuildMismatch, MetadataFailed, HostLeft, HostLost, LobbyLost, SessionFailed
};
// Why matchmaking refused a create() or join().
enum class Refusal : uint8_t { None, Failed, Unavailable, Offline, Gone, Full, NotAllowed, Blocked, Limited, RateLimited };
enum class Action : uint8_t { Host, HostPublic, Search, Join, PickWorld, NewWorld, Start, Leave, Invite };

const char* state_name(State state);
const char* cause_name(Cause cause);
const char* refusal_name(Refusal refusal);

enum class LogLevel : uint8_t { Info, Warn, Error };
using LogSink = std::function<void(LogLevel, const std::string&)>;

inline bool joinable_state(std::string_view state) { return state == "open" || state == "playing"; }
// A row of the lobby search list; the Host's published state and the member counts decide.
inline bool row_joinable(std::string_view state, int players, int limit) {
    return joinable_state(state) && players >= 1 && limit > players && limit <= max_members;
}

// What the lobby needs from matchmaking. Steam, the local relay and the in-memory test lobby implement it.
// leave() is valid at any time and also gives up on an admission that is still in flight; a completion that
// arrives later must leave the lobby again. The next create() or join() may follow at once.
class Backend {
public:
    using Done = std::function<void(bool ok, uint64_t lobby_id)>;
    virtual ~Backend() = default;
    virtual void create(int limit, bool is_public, Done done) = 0;
    virtual void join(uint64_t lobby_id, Done done) = 0;
    virtual void leave() = 0;
    virtual bool in_lobby() const = 0;
    virtual uint64_t lobby_id() const = 0;
    virtual uint64_t owner() const = 0;
    virtual std::vector<uint64_t> members() const = 0;
    virtual std::string data(const char* key) const = 0;
    // Host only. Both return false with the cause in error when the lobby or the call refuses.
    virtual bool publish(const char* key, const std::string& value, std::string& error) = 0;
    virtual bool set_joinable(bool value, std::string& error) = 0;
    // Why the last create() or join() was refused; empty when the backend names no reason.
    virtual std::string admission_error() const = 0;
    virtual Refusal refusal() const = 0;
};

// What the game knows about the session each tick.
struct Progress {
    bool preparing = false;      // a world was chosen and is being prepared, sent or loaded
    bool playing = false;        // the shared world runs
    bool session_ready = false;  // playing and the session accepts a new player
    bool leaving = false;        // the game still saves or retires the shared world after a Leave
    bool world_chosen = false;   // the Host picked a world to start
    std::string failure;         // the session's own cause; empty while it is healthy
};

class Lobby {
public:
    Lobby(Backend& backend, session_binding::Build local, LogSink log);
    Lobby(const Lobby&) = delete;
    Lobby& operator=(const Lobby&) = delete;

    State state() const { return state_; }
    Role role() const { return role_; }
    Cause cause() const { return cause_; }
    // Log text of the current failure, or the finished player text for BuildMismatch.
    const std::string& detail() const { return detail_; }
    // Set with AdmissionFailed.
    Refusal refusal() const { return refusal_; }
    // The lobby this player is in or is joining; 0 without one.
    uint64_t target() const { return in_lobby() ? lobby_id() : state_ == State::Admitting ? target_ : 0; }
    uint64_t lobby_id() const { return backend_.lobby_id(); }
    bool in_lobby() const { return state_ != State::Idle && state_ != State::Admitting && backend_.in_lobby(); }
    // Published lobby_state value of the current state.
    std::string published_state() const;
    // The Host's last acknowledged publication for this lobby: whether new players may join.
    bool published_joinable(uint64_t lobby_id) const { return published_.lobby == lobby_id && published_.joinable; }
    bool can(Action action) const;
    // A lobby whose metadata cannot be compared (the local relay) joins without the build check; the lobby
    // log says so on every join.
    void set_build_check(bool enabled) { check_build_ = enabled; }

    // Only from Idle. The result arrives through update(); a false return leaves the lobby Idle.
    bool host(bool is_public, const std::string& host_name, Clock::time_point now, std::string& error);
    bool join(uint64_t lobby_id, Clock::time_point now, std::string& error);
    // Valid in every state. Admitting is cancelled at once; a lobby in use goes to Leaving until the game
    // finished its own retirement (left()). leaving_limit only runs while the game reports no retirement.
    void leave(Clock::time_point now);
    void left();
    // The Host's chosen world, published to the lobby; false when the lobby refused it.
    bool publish_world(const std::string& name, std::string& error);

    void update(const Progress& progress, Clock::time_point now);

private:
    void log(LogLevel level, const std::string& text) const { if (log_) log_(level, text); }
    void fail(Cause cause, std::string detail);
    void admitted(bool as_host, bool ok, uint64_t id, uint64_t generation);
    bool publish_identity(const std::string& host_name);
    bool check_joined_lobby();
    void sync_publication();
    void finish_leave();
    bool free_slot() const;

    Backend& backend_;
    session_binding::Build local_;
    LogSink log_;
    bool check_build_ = true;
    State state_ = State::Idle;
    Role role_ = Role::None;
    Cause cause_ = Cause::None;
    Refusal refusal_ = Refusal::None;
    uint64_t target_ = 0;
    std::string detail_, host_name_;
    uint64_t generation_ = 0, host_id_ = 0;
    Progress progress_;
    Clock::time_point started_{};
    bool publication_failed_ = false;
    struct Published { uint64_t lobby = 0; std::string state; bool joinable = false; } published_;
};

}  // namespace mt2mp::net::lobby
