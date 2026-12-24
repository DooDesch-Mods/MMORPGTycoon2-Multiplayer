#pragma once
#include "mt2mp/net/lobby.h"
#include "mt2mp/net/steam_matchmaking.h"

namespace mt2mp::net {

// The Steam lobby behind lobby::Lobby. A lobby Steam dropped counts as left, while its ID stays readable.
class SteamLobbyBackend final : public lobby::Backend {
public:
    void create(int limit, bool is_public, Done done) override { SteamMatchmaking::instance().create_lobby(limit, std::move(done), is_public); }
    void join(uint64_t lobby_id, Done done) override { SteamMatchmaking::instance().join_lobby(lobby_id, std::move(done)); }
    void leave() override { SteamMatchmaking::instance().leave_lobby(); }
    bool in_lobby() const override { return SteamMatchmaking::instance().in_lobby() && !SteamMatchmaking::instance().lobby_lost(); }
    uint64_t lobby_id() const override { return SteamMatchmaking::instance().current_lobby_id(); }
    uint64_t owner() const override { return SteamMatchmaking::instance().host_steam_id(); }
    std::vector<uint64_t> members() const override { return SteamMatchmaking::instance().get_lobby_members(); }
    std::string data(const char* key) const override { return SteamMatchmaking::instance().get_lobby_data(key); }
    bool publish(const char* key, const std::string& value, std::string& error) override {
        return SteamMatchmaking::instance().publish_lobby_data(key, value, error);
    }
    bool set_joinable(bool value, std::string& error) override { return SteamMatchmaking::instance().set_lobby_joinable(value, error); }
    std::string admission_error() const override { return SteamMatchmaking::instance().admission_error(); }
    lobby::Refusal refusal() const override { return SteamMatchmaking::instance().refusal(); }
};

}  // namespace mt2mp::net
