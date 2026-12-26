#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

// What the Multiplayer screen shows in one frame. The lobby logic fills a Snapshot, the screen only
// reads it. The header knows no game memory, no Steam and no Framework, so both sides test without them.
namespace mt2mp::game::lobby_snapshot {

// Entry: no lobby. Connecting: Steam is creating or joining one. Lobby: joined, no world started.
// Loading: the shared world is prepared, sent or loaded. Playing: it runs. Failed: only Leave is left.
enum class Screen : uint8_t { Entry, Connecting, Lobby, Loading, Playing, Leaving, Failed };
enum class Role : uint8_t { None, Host, Client };
enum class Visibility : uint8_t { Unknown, Friends, Public };
enum class LoadPhase : uint8_t { None, Receiving, Loading, Loaded, Failed };

enum class Reason : uint8_t {
    None,
    // Entry and connecting
    SteamUnavailable, SteamOffline, CreateFailed, LobbyGone, LobbyFull, LobbyClosed, JoinRefused, JoinBlocked, RateLimited,
    AccountLimited, TimedOut, NotMultiplayer, BuildMismatch, InvalidLobbyId, SearchFailed, InviteExpired, WorldUnreadable,
    // Lobby and session
    HostLeft, HostLost, LobbyLost, LobbyDataRejected, PlayerNotConnected, PlayerNotAdded, TransferFailed, LoadFailed, WorldsDiffer, ModConflict, SessionError,
    // Actions
    OverlayDisabled, InviteUnavailable, InviteWaits, LeaveWaits, ActionFailed
};

// text is a finished English player text; empty exactly when reason is None.
struct Message {
    Reason reason = Reason::None;
    std::string text;
    explicit operator bool() const { return reason != Reason::None; }
    bool operator==(const Message&) const = default;
};

struct Member {
    uint64_t steam_id = 0;      // relay slot 1..4 in the local two-instance test
    std::string name;
    std::string avatar_path;    // empty until the image is ready
    bool host = false, self = false;
    bool ready = false;         // counts until the first world start
    LoadPhase load_phase = LoadPhase::None;
    int load_percent = -1;      // -1 while unknown
    bool operator==(const Member&) const = default;
};

struct Invite {
    uint64_t lobby_id = 0;      // 0: no invite waits for an answer
    std::string from;           // empty when Steam names no sender
    bool operator==(const Invite&) const = default;
};

struct Row {
    std::string title, detail;
    bool enabled = false;       // the row's button may be pressed
    bool operator==(const Row&) const = default;
};
struct List {
    enum class Kind : uint8_t { None, Worlds, Lobbies };
    Kind kind = Kind::None;     // None: no list is open
    std::vector<Row> rows;      // the current page; row n belongs to command MT2MPList<n>
    size_t page = 0;
    bool previous = false, next = false, pending = false;
    std::string status;
};

struct Chat {
    std::string transcript, status;
    bool can_send = false;
};

// The world transfer as a whole; percent is -1 while there is nothing to measure.
struct Transfer {
    std::string heading, detail;
    int percent = -1;
    bool busy = false;
};

// Which commands do something now. The lobby logic refuses the others again when they arrive.
struct Actions {
    bool host = false, host_public = false, search = false, join = false;
    bool choose_world = false, new_world = false, ready = false, start = false;
    bool invite = false, leave = false, cancel = false;
};

enum class EventKind : uint8_t {
    MemberJoined, MemberLeft, ReadyChanged, WorldChosen, StartTriggered, SessionStarted, InviteReceived,
    LobbyOpened, LobbyJoined, HostLeft, ConnectionLost, LeftLobby
};
struct Event {
    uint64_t sequence = 0;      // starts at 1 and never repeats; remember the last one you handled
    EventKind kind{};
    uint64_t steam_id = 0;
    std::string name;
    bool ready = false;         // ReadyChanged only
};

struct Snapshot {
    Screen screen = Screen::Entry;
    Role role = Role::None;
    Visibility visibility = Visibility::Unknown;
    bool in_game = false;       // a world is open, otherwise the Title screen
    bool local_test = false;    // two instances on one PC, no Steam lobby
    std::string build_version;
    std::string locked_notice;  // not empty: the installed Framework is too old and every lobby action is closed
    uint64_t lobby_id = 0;
    std::string host_name;
    std::string world_name;     // empty: none chosen yet
    Message failure;            // the session is over; Leave is the way out
    Message notice;             // something did not work or ended; the player can go on
    std::vector<Member> members;// Host first, at most member_limit
    size_t member_limit = 4;
    Invite invite;
    Transfer transfer;
    List list;
    Chat chat;
    Actions actions;
    std::deque<Event> events;   // the most recent ones, oldest first
};

inline bool in_lobby(Screen screen) {
    return screen == Screen::Lobby || screen == Screen::Loading || screen == Screen::Playing || screen == Screen::Failed;
}
inline const Member* find_member(const std::vector<Member>& members, uint64_t steam_id) {
    const auto found = std::find_if(members.begin(), members.end(), [&](const Member& member) { return member.steam_id == steam_id; });
    return found == members.end() ? nullptr : &*found;
}

// Turns two consecutive snapshots into events, so no caller has to announce a change by hand.
class EventFeed {
public:
    static constexpr size_t kept = 32;
    // Adds what changed since the last call and copies the recent events into the snapshot.
    void observe(Snapshot& now) {
        const bool was_in = in_lobby(last_.screen), is_in = in_lobby(now.screen);
        const bool same_lobby = was_in && is_in && last_.lobby_id == now.lobby_id;
        if (was_in && !same_lobby) {
            if (now.notice.reason == Reason::HostLeft && last_.failure.reason != Reason::HostLeft) add(EventKind::HostLeft, 0, last_.host_name);
            add(EventKind::LeftLobby);
        }
        if (is_in && !same_lobby) add(now.role == Role::Host ? EventKind::LobbyOpened : EventKind::LobbyJoined, 0, now.host_name);
        if (same_lobby) {
            for (const auto& member : last_.members) if (!member.self && !find_member(now.members, member.steam_id)) add(EventKind::MemberLeft, member.steam_id, member.name);
            for (const auto& member : now.members) {
                const auto* before = find_member(last_.members, member.steam_id);
                if (!before && !member.self) add(EventKind::MemberJoined, member.steam_id, member.name);
                if ((before && before->ready) != member.ready) add(EventKind::ReadyChanged, member.steam_id, member.name, member.ready);
            }
            if (!now.world_name.empty() && now.world_name != last_.world_name) add(EventKind::WorldChosen, 0, now.world_name);
        }
        if (now.screen == Screen::Loading && last_.screen == Screen::Lobby) add(EventKind::StartTriggered, 0, now.world_name);
        if (now.screen == Screen::Playing && last_.screen != Screen::Playing) add(EventKind::SessionStarted, 0, now.world_name);
        if (now.failure && now.failure.reason != last_.failure.reason)
            add(now.failure.reason == Reason::HostLeft ? EventKind::HostLeft : EventKind::ConnectionLost, 0, now.host_name);
        if (now.invite.lobby_id && now.invite.lobby_id != last_.invite.lobby_id) add(EventKind::InviteReceived, 0, now.invite.from);
        now.events = events_;
        last_ = now;
        last_.events.clear();
    }

private:
    void add(EventKind kind, uint64_t steam_id = 0, std::string name = {}, bool ready = false) {
        events_.push_back({++sequence_, kind, steam_id, std::move(name), ready});
        if (events_.size() > kept) events_.pop_front();
    }
    Snapshot last_;
    std::deque<Event> events_;
    uint64_t sequence_ = 0;
};

}  // namespace mt2mp::game::lobby_snapshot
