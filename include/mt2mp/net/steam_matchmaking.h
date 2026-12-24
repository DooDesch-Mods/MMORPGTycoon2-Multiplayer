#pragma once

#include "mt2mp/net/lobby.h"
#include <cstdint>
#include <string>
#include <vector>
#include <functional>

namespace mt2mp::net {

struct LobbyInfo {
    uint64_t lobby_id;
    std::string host_name;
    std::string save_name;
    int player_count;
    int max_players;
    std::string state;
};

using LobbyCreatedCallback = std::function<void(bool success, uint64_t lobby_id)>;
using LobbyJoinedCallback = std::function<void(bool success, uint64_t lobby_id)>;
using LobbyListCallback = std::function<void(bool success, const std::vector<LobbyInfo>& lobbies)>;
// friend_id is the friend whose lobby is joined; 0 or an unknown ID when Steam names nobody.
using LobbyInviteHandler = std::function<void(uint64_t lobby_id, uint64_t friend_id)>;

class SteamMatchmaking {
public:
    static SteamMatchmaking& instance();

    bool init();
    void shutdown();

    // Create a friends-only lobby
    void create_lobby(int max_players, LobbyCreatedCallback cb, bool public_lobby=false);

    // Join an existing lobby
    void join_lobby(uint64_t lobby_id, LobbyJoinedCallback cb);

    // Leaves the current lobby and gives up on an admission in flight; the next one may start at once.
    void leave_lobby();

    // Request lobby list (filtered by our mod tag)
    void request_lobby_list(LobbyListCallback cb);

    std::string get_lobby_data(const char* key) const;

    bool publish_lobby_data(const char* key,const std::string& value,std::string& error);
    bool set_lobby_joinable(bool value,std::string& error);

    // Text every member of the lobby can read about one player. Reading yields an empty text until it arrived.
    bool set_member_data(const char* key, const std::string& value);
    std::string member_data(uint64_t member, const char* key) const;

    // Current state. in_lobby() stays true for a lobby Steam dropped until leave_lobby(); owner and members
    // are the last complete view Steam gave, see lobby::Watch.
    bool in_lobby() const;
    bool lobby_lost() const;
    bool is_host() const;
    uint64_t current_lobby_id() const;
    uint64_t host_steam_id() const;
    std::vector<uint64_t> get_lobby_members() const;

    // Optional Steam presence uses the existing game-thread Steam session.
    void update_rich_presence(bool enabled, bool playing, bool preparing, bool unavailable, uint64_t expected_host);

    // Bind the native admission flow before online polling starts.
    void set_invite_handler(LobbyInviteHandler handler);

    // The parameters Steam holds for this start; empty when it was started without any.
    std::string launch_parameters() const;

    // Poll Steam callbacks (call each frame)
    void poll();

    // Why the last create_lobby() or join_lobby() reported failure; cleared when a new one starts.
    const std::string& admission_error() const;
    lobby::Refusal refusal() const;

private:
    SteamMatchmaking() = default;
    bool available(const LobbyJoinedCallback& cb);
    void entered();
    void refresh_view();
    std::vector<uint64_t> read_members() const;
    std::string unavailable_;
    void* steam_matchmaking_ = nullptr;
    LobbyInviteHandler invite_handler_;
};

} // namespace mt2mp::net
