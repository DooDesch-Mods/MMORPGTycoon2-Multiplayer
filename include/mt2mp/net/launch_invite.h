#pragma once
#include "mt2mp/net/lobby.h"
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

// Steam starts the game with "+connect_lobby <lobby ID>" when a player accepts an invite or presses
// Join Game while the game is not running. A running game gets the same lobby through the
// GameLobbyJoinRequested callback. Both end in one Invite. At an idle Title screen it hands the lobby ID
// out once and the normal lobby admission runs, exactly as for a typed lobby ID. Next to a running world
// or another lobby it is held until the player accepts or dismisses it; an accepted invite is handed out
// as soon as the Title screen is idle again.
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
enum class Result : uint8_t { Idle, Waiting, Held, Ready, Expired };

class Invite {
public:
    explicit Invite(lobby::LogSink log) : log_(std::move(log)) {}
    // A newer invite replaces an older one that did not start yet. from is the inviting player's name or empty.
    void offer(uint64_t lobby_id, std::string from, Source source, Clock::time_point now);
    // current_lobby is the lobby the player is in or joining; an invite to it has nothing left to do.
    // Ready hands the lobby ID out exactly once. Held waits for accept() or dismiss(). Waiting: the game is
    // still loading, or an accepted invite waits for the Title. Expired: the game never reached the Title.
    Result poll(Readiness readiness, bool lobby_idle, uint64_t current_lobby, Clock::time_point now, uint64_t& lobby_id);
    bool accept();
    bool dismiss();
    bool pending() const { return lobby_ != 0; }
    // The player still has to answer it.
    bool held() const { return lobby_ && held_ && !accepted_; }
    bool accepted() const { return lobby_ && accepted_; }
    uint64_t lobby_id() const { return lobby_; }
    const std::string& from() const { return from_; }
    Source source() const { return source_; }

private:
    void log(lobby::LogLevel level, const std::string& text) const { if (log_) log_(level, text); }
    lobby::LogSink log_;
    uint64_t lobby_ = 0, handed_ = 0;
    std::string from_;
    bool held_ = false, accepted_ = false;
    Source source_ = Source::Callback, handed_source_ = Source::Callback;
    Clock::time_point offered_{}, handed_at_{};
};

}  // namespace mt2mp::net::launch_invite
