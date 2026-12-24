#include "mt2mp/net/launch_invite.h"
#include "mt2mp/net/memory_lobby.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net;
using namespace mt2mp::net::launch_invite;

unsigned checks = 0;
void require(bool value, const char* cause) { ++checks; if (!value) throw std::runtime_error(std::string(cause) + " (check " + std::to_string(checks) + ")"); }

// A lobby SteamID: public universe, chat account type, lobby instance flag.
uint64_t lobby_of(uint32_t account) { return (1ull << 56) | (8ull << 52) | (0x40000ull << 32) | account; }

struct Outcome { bool found; bool ok; uint64_t id; std::string error; };
Outcome parsed(std::wstring_view line) {
    Outcome outcome{};
    outcome.ok = parse(line, outcome.id, outcome.found, outcome.error);
    return outcome;
}

void argument_parsing() {
    const auto id = lobby_of(12345);
    const auto text = std::to_wstring(id);
    auto steam = parsed(L"\"C:\\Program Files (x86)\\Steam\\steamapps\\common\\MMORPG Tycoon 2\\MT2.exe\" -steam +connect_lobby " + text);
    require(steam.found && steam.ok && steam.id == id, "Steam launch line with a quoted path");
    require(parsed(L"MT2.exe +CONNECT_LOBBY " + text).id == id, "argument name ignores case");
    require(parsed(L"MT2.exe +connect_lobby \"" + text + L"\" -windowed").id == id, "quoted value");
    require(parsed(L"MT2.exe +connect_lobby " + text + L" +connect_lobby " + std::to_wstring(lobby_of(9))).id == id, "first occurrence wins");

    auto none = parsed(L"\"C:\\Games\\MT2.exe\" -windowed -steam");
    require(!none.found && none.ok && none.id == 0, "no argument is not an error");
    require(!parsed(L"").found && !parsed(L"+connect_lobbyx 5").found, "empty line and longer argument name");

    auto bare = parsed(L"MT2.exe +connect_lobby");
    require(bare.found && !bare.ok && bare.error.find("no lobby ID") != std::string::npos, "missing value");
    auto word = parsed(L"MT2.exe +connect_lobby abc");
    require(word.found && !word.ok && word.error.find("not a number") != std::string::npos, "non-numeric value");
    auto flag = parsed(L"MT2.exe +connect_lobby -windowed");
    require(flag.found && !flag.ok, "another argument is not a value");
    auto huge = parsed(L"MT2.exe +connect_lobby 99999999999999999999999");
    require(huge.found && !huge.ok && huge.error.find("not a number") != std::string::npos, "value beyond 64 bits");
    auto overflow = parsed(L"MT2.exe +connect_lobby 18446744073709551616");
    require(!overflow.ok, "one beyond the largest 64 bit value");
    auto user = parsed(L"MT2.exe +connect_lobby 76561198000000001");
    require(user.found && !user.ok && user.error.find("not a Steam lobby ID") != std::string::npos, "a user SteamID is no lobby");
    auto zero = parsed(L"MT2.exe +connect_lobby 0");
    require(!zero.ok && zero.id == 0, "zero");
    require(is_lobby_id(id) && !is_lobby_id(0) && !is_lobby_id(lobby_of(0)) && !is_lobby_id(76561198000000001ull), "lobby ID shape");
}

struct Harness {
    std::vector<std::string> log;
    Invite invite{[this](lobby::LogLevel, const std::string& text) { log.push_back(text); }};
    Clock::time_point now{std::chrono::seconds(500)};
    uint64_t id = 0;
    Result poll(Readiness readiness, bool idle = true, uint64_t current = 0) { return invite.poll(readiness, idle, current, now, id); }
    bool logged(const std::string& part) const {
        for (const auto& line : log) if (line.find(part) != std::string::npos) return true;
        return false;
    }
};

void cold_start_waits_for_the_title() {
    Harness h;
    require(h.poll(Readiness::Title) == Result::Idle && !h.invite.pending(), "nothing offered");
    const auto id = lobby_of(77);
    h.invite.offer(id, "", Source::CommandLine, h.now);
    require(h.invite.pending() && h.invite.source() == Source::CommandLine && h.logged("launch argument"), "offered from the launch argument");
    for (int i = 0; i < 5; ++i) {
        h.now += std::chrono::seconds(30);
        require(h.poll(Readiness::Loading) == Result::Waiting && h.invite.pending(), "waits while the game loads");
    }
    require(h.poll(Readiness::Title) == Result::Ready && h.id == id && !h.invite.pending(), "ready at the Title screen");
    require(h.logged("Title screen ready"), "hand-out logged");
    require(h.poll(Readiness::Title) == Result::Idle, "handed out once");
}

void expiry_and_answers() {
    Harness h;
    h.invite.offer(lobby_of(1), "", Source::CommandLine, h.now);
    h.now += wait_limit + std::chrono::seconds(1);
    require(h.poll(Readiness::Loading) == Result::Expired && !h.invite.pending() && h.logged("expired before the Title screen"), "a game that never reaches the Title drops the invite");

    require(!h.invite.accept() && !h.invite.dismiss(), "nothing to answer");
    h.invite.offer(lobby_of(2), "Anna", Source::Callback, h.now);
    require(h.poll(Readiness::InGame) == Result::Held && h.invite.held() && h.invite.from() == "Anna", "a running world holds the invite");
    h.now += wait_limit * 2;
    require(h.poll(Readiness::InGame) == Result::Held && h.poll(Readiness::Loading) == Result::Held && h.poll(Readiness::Title) == Result::Held, "it waits for the player, not for a time");
    require(h.invite.dismiss() && !h.invite.pending() && h.poll(Readiness::Title) == Result::Idle, "dismissed");
    h.invite.offer(lobby_of(3), "", Source::Callback, h.now);
    require(h.poll(Readiness::Title, false, lobby_of(9)) == Result::Held, "another lobby holds the invite");
    require(h.invite.accept() && !h.invite.held() && h.invite.accepted(), "accepted");
    h.now += wait_limit * 2;
    require(h.poll(Readiness::InGame, false) == Result::Waiting && h.poll(Readiness::Title, false) == Result::Waiting && h.poll(Readiness::Loading) == Result::Waiting, "accepted waits for the idle Title");
    require(h.poll(Readiness::Title) == Result::Ready && h.id == lobby_of(3) && !h.invite.pending(), "and joins there");
    h.invite.offer(lobby_of(6), "", Source::Callback, h.now);
    require(h.poll(Readiness::InGame, false, lobby_of(6)) == Result::Idle && !h.invite.pending(), "an invite to the own lobby has nothing to do");
    h.invite.offer(lobby_of(7), "", Source::Callback, h.now);
    require(h.poll(Readiness::InGame) == Result::Held && h.invite.accept(), "accepted once more");
    h.invite.offer(lobby_of(10), "", Source::Callback, h.now);
    require(h.poll(Readiness::InGame) == Result::Held && h.invite.held(), "a newer invite needs its own answer");
    h.invite.dismiss();

    h.invite.offer(0, "", Source::Callback, h.now);
    require(!h.invite.pending() && h.logged("lobby ID zero"), "zero lobby ID refused and logged");
    h.invite.offer(lobby_of(4), "", Source::CommandLine, h.now);
    h.invite.offer(lobby_of(5), "", Source::Callback, h.now);
    require(h.invite.lobby_id() == lobby_of(5) && h.logged("replaced by lobby"), "a newer invite replaces an unstarted one");
}

void duplicates() {
    Harness h;
    const auto id = lobby_of(8);
    h.invite.offer(id, "", Source::CommandLine, h.now);
    require(h.poll(Readiness::Title) == Result::Ready, "first hand-out");
    h.now += std::chrono::seconds(5);
    h.invite.offer(id, "", Source::Callback, h.now);
    require(!h.invite.pending() && h.logged("Duplicate"), "the callback for the same invite right after is a duplicate");
    h.now += repeat_window;
    h.invite.offer(id, "", Source::Callback, h.now);
    require(h.poll(Readiness::Title) == Result::Ready, "the same lobby later is a new invite");
    h.now += std::chrono::seconds(5);
    h.invite.offer(id, "", Source::Callback, h.now);
    require(h.poll(Readiness::Title) == Result::Ready, "the player who presses Join Game again after a failure is not ignored");
}

// The invite ends in the same Lobby::join as a typed lobby ID.
void cold_start_joins_through_the_lobby() {
    lobby::MemoryDirectory directory;
    const auto build = mt2mp::net::session_binding::Build{"1.2.3", "0.6.3", std::string(64, 'a'), std::string(64, 'b'), std::string(64, 'c')};
    std::vector<std::string> host_log, client_log;
    lobby::MemoryBackend host_backend(directory, 1), client_backend(directory, 2);
    lobby::Lobby host(host_backend, build, [&](lobby::LogLevel, const std::string& text) { host_log.push_back(text); });
    lobby::Lobby client(client_backend, build, [&](lobby::LogLevel, const std::string& text) { client_log.push_back(text); });
    Clock::time_point now{std::chrono::seconds(10)};
    std::string error;
    require(host.host(false, "Hosty", now, error) && host.state() == lobby::State::Open, "Host opened a lobby");
    // Steam reports the real lobby ID; the directory's test IDs stand in for it.
    const auto steam_id = host.lobby_id();

    Invite invite([&](lobby::LogLevel, const std::string& text) { client_log.push_back(text); });
    invite.offer(steam_id, "", Source::CommandLine, now);
    uint64_t id = 0;
    require(invite.poll(Readiness::Loading, true, 0, now, id) == Result::Waiting && client.state() == lobby::State::Idle, "still loading, no join yet");
    require(invite.poll(Readiness::Title, client.can(lobby::Action::Join), client.target(), now, id) == Result::Ready, "Title screen with an idle lobby");
    require(client.join(id, now, error) && client.state() == lobby::State::Open && client.role() == lobby::Role::Client, "joined like a typed ID");
    require(directory.lobbies.at(steam_id).members.size() == 2, "both players in the lobby");

    // A second invite while the lobby is in use waits for the player's answer.
    invite.offer(lobby_of(99), "", Source::Callback, now);
    require(invite.poll(Readiness::Title, client.can(lobby::Action::Join), client.target(), now, id) == Result::Held, "invite next to an active lobby");
    require(invite.dismiss(), "answered");

    // A stale invite: the lobby is gone by the time the game reached the Title.
    client.leave(now);
    client.left();
    directory.drop(1);
    invite.offer(steam_id, "", Source::CommandLine, now + std::chrono::seconds(60));
    require(invite.poll(Readiness::Title, true, 0, now + std::chrono::seconds(60), id) == Result::Ready, "stale invite still hands out");
    require(client.join(id, now, error) && client.state() == lobby::State::Failed && client.cause() == lobby::Cause::AdmissionFailed, "closed lobby fails admission");
    client.leave(now);
    client.left();
    require(client.state() == lobby::State::Idle && client.can(lobby::Action::Join), "Leave exits the failure");

    // An invite to a lobby whose Host plays another build ends with the K4 text before any world is shared.
    lobby::MemoryBackend other_backend(directory, 3);
    auto other_build = build;
    other_build.plugin_sha256 = std::string(64, 'f');
    lobby::Lobby other(other_backend, other_build, [&](lobby::LogLevel, const std::string&) {});
    std::string other_error;
    lobby::MemoryBackend second_host_backend(directory, 4);
    lobby::Lobby second_host(second_host_backend, build, [&](lobby::LogLevel, const std::string&) {});
    require(second_host.host(false, "Second", now, other_error), "second Host");
    require(other.join(second_host.lobby_id(), now, other_error) && other.cause() == lobby::Cause::BuildMismatch &&
            other.detail() == "Build mismatch: Your Multiplayer files differ from the host's. Reinstall the same release.", "invite to another build");
}

int main() {
    try {
        argument_parsing();
        cold_start_waits_for_the_title();
        expiry_and_answers();
        duplicates();
        cold_start_joins_through_the_lobby();
    } catch (const std::exception& cause) {
        std::cerr << "net launch invite failed: " << cause.what() << "\n";
        return 1;
    }
    std::cout << checks << " net launch invite cases passed\n";
    return 0;
}
