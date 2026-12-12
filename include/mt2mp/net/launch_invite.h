#pragma once
#include "mt2mp/net/lobby.h"
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

// Steam starts the game with "+connect_lobby <lobby ID>" when a player accepts an invite or presses
// Join Game while the game is not running. A running game gets the same lobby through the
// GameLobbyJoinRequested callback. Both end in one Invite: it waits until the Title screen can take
// a join, hands the lobby ID out once and then the normal lobby admission runs, exactly as for a
// typed lobby ID.
namespace mt2mp::net::launch_invite {

using Clock = std::chrono::steady_clock;

inline constexpr const char* argument = "+connect_lobby";
// A cold start may spend minutes loading before the Title screen exists.
inline constexpr auto wait_limit = std::chrono::minutes(5);
// The same lobby offered again right after its join was handed out is a duplicate, not a second invite.
inline constexpr auto repeat_window = std::chrono::seconds(30);

// Steam lobby IDs are SteamIDs of the public universe (1) and the chat account type (8).
inline bool is_lobby_id(uint64_t id) { return (id >> 56) == 1 && ((id >> 52) & 0xF) == 8 && (id & 0xFFFFFFFFu) != 0; }

// Finds the argument in a command line. found stays false when it is absent; a false return means it is
// present but names no usable lobby, with the cause in error.
bool parse(std::wstring_view command_line, uint64_t& lobby_id, bool& found, std::string& error);

enum class Source : uint8_t { CommandLine, Callback };
enum class Readiness : uint8_t { Loading, Title, InGame };
enum class Result : uint8_t { Idle, Waiting, Ready, Rejected, Expired };

class Invite {
public:
    explicit Invite(lobby::LogSink log) : log_(std::move(log)) {}
    // A newer invite replaces an older one that did not start yet.
    void offer(uint64_t lobby_id, Source source, Clock::time_point now);
    // Ready hands the lobby ID out exactly once. Waiting: the game is still loading.
    // Rejected: the invite arrived in a running world or next to another lobby; reason is the log text.
    Result poll(Readiness readiness, bool lobby_idle, Clock::time_point now, uint64_t& lobby_id, std::string& reason);
    bool pending() const { return lobby_ != 0; }
    uint64_t lobby_id() const { return lobby_; }
    Source source() const { return source_; }

private:
    void log(lobby::LogLevel level, const std::string& text) const { if (log_) log_(level, text); }
    lobby::LogSink log_;
    uint64_t lobby_ = 0, handed_ = 0;
    Source source_ = Source::Callback;
    Clock::time_point offered_{}, handed_at_{};
};

}  // namespace mt2mp::net::launch_invite
