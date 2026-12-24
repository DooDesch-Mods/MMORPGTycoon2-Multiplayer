#include "mt2mp/net/local_lobby_backend.h"
#include "mt2mp/net/memory_lobby.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net::lobby;
using mt2mp::net::session_binding::Build;

unsigned checks = 0;
void require(bool value, const char* cause) { ++checks; if (!value) throw std::runtime_error(std::string(cause) + " (check " + std::to_string(checks) + ")"); }

Build build(char fill = 'a', const char* version = "1.2.3") {
    return {version, "0.6.3", std::string(64, fill), std::string(64, 'b'), std::string(64, 'c')};
}

// One player: an account on the shared directory, its lobby model and a manual clock.
struct Player {
    MemoryBackend backend;
    std::vector<std::string> log;
    Lobby lobby;
    Clock::time_point now{std::chrono::seconds(1000)};
    Progress progress;
    Player(MemoryDirectory& directory, uint64_t user, Build own = build())
        : backend(directory, user), lobby(backend, std::move(own), [this](LogLevel, const std::string& text) { log.push_back(text); }) {}
    void tick(unsigned count = 1, std::chrono::seconds step = std::chrono::seconds(0)) {
        for (unsigned i = 0; i < count; ++i) { now += step; backend.poll(); lobby.update(progress, now); }
    }
    bool logged(const std::string& part) const {
        return std::any_of(log.begin(), log.end(), [&](const std::string& line) { return line.find(part) != std::string::npos; });
    }
    void host(bool is_public = false) { std::string error; require(lobby.host(is_public, "Hosty", now, error), "host accepted"); }
    void join(uint64_t id) { std::string error; require(lobby.join(id, now, error), "join accepted"); }
};

void idle_policy() {
    MemoryDirectory directory;
    Player player(directory, 1);
    require(player.lobby.state() == State::Idle && player.lobby.role() == Role::None, "starts idle");
    for (auto action : {Action::Host, Action::HostPublic, Action::Search, Action::Join}) require(player.lobby.can(action), "entry actions open while idle");
    for (auto action : {Action::PickWorld, Action::NewWorld, Action::Start, Action::Leave, Action::Invite}) require(!player.lobby.can(action), "lobby actions closed while idle");
    player.lobby.leave(player.now);
    player.lobby.left();
    require(player.lobby.state() == State::Idle && player.backend.leaves == 0, "Leave while idle changes nothing");
    std::string error;
    require(!player.lobby.join(0, player.now, error) && error == "Invalid lobby ID" && player.lobby.state() == State::Idle, "zero lobby ID refused");
    require(player.logged("lobby ID is zero"), "refused join is logged");
}

void host_admission() {
    MemoryDirectory directory;
    directory.latency = 2;
    Player host(directory, 1);
    host.host(true);
    require(host.lobby.state() == State::Admitting && host.lobby.role() == Role::Host, "hosting starts admitting");
    require(host.lobby.can(Action::Leave) && !host.lobby.can(Action::Host) && !host.lobby.can(Action::Join), "admitting allows Leave only");
    host.tick();
    require(host.lobby.state() == State::Admitting, "admission waits for the backend");
    host.tick(2);
    require(host.lobby.state() == State::Open && host.lobby.in_lobby(), "admission completes into Open");
    const auto& entry = directory.lobbies.at(host.lobby.lobby_id());
    require(entry.data.at("mt2mp") == "1" && entry.data.at("host_name") == "Hosty" && entry.data.at("mt2mp_version") == "1.2.3", "identity metadata published");
    require(entry.data.at("lobby_state") == "open" && entry.data.at("game_name") == world_unselected && entry.joinable, "open lobby is joinable and shows no world");
    Build published;
    std::string error;
    require(mt2mp::net::session_binding::decode_build(nlohmann::json::parse(entry.data.at("mt2mp_build")), published, error) && published == build(), "build identity published");
    require(host.lobby.can(Action::PickWorld) && host.lobby.can(Action::NewWorld) && !host.lobby.can(Action::Start), "Host may choose a world, not start without one");
    require(host.lobby.can(Action::Invite) && !host.lobby.can(Action::Host), "invite open, entry closed");
    host.progress.world_chosen = true;
    host.tick();
    require(host.lobby.can(Action::Start), "chosen world enables Start");
    require(host.lobby.publish_world("My World", error) && directory.lobbies.at(host.lobby.lobby_id()).data.at("game_name") == "My World", "world published");
    require(!host.lobby.host(false, "Hosty", host.now, error) && error.find("idle Title") != std::string::npos, "second admission refused");
}

void host_failures() {
    MemoryDirectory directory;
    {
        directory.fail_create = true;
        Player host(directory, 1);
        host.host();
        require(host.lobby.state() == State::Failed && host.lobby.cause() == Cause::AdmissionFailed, "failed create ends in Failed");
        require(host.logged("admission_failed") && host.lobby.can(Action::Leave) && !host.lobby.can(Action::Host), "failure is logged, Leave works");
        require(host.lobby.detail() == "lobby admission rejected: the lobby could not be created" &&
                host.logged("[Lobby] admission_failed: lobby admission rejected: the lobby could not be created"), "a refusal names the backend's reason");
        host.lobby.leave(host.now);
        require(host.lobby.state() == State::Leaving, "Leave from Failed goes through Leaving");
        host.tick();
        require(host.lobby.state() == State::Idle && host.lobby.can(Action::Host), "no lobby joined, Idle again");
        directory.fail_create = false;
    }
    {
        directory.fail_keys = {"mt2mp_build"};
        Player host(directory, 2);
        host.host();
        require(host.lobby.state() == State::Failed && host.lobby.cause() == Cause::MetadataFailed, "metadata refusal ends in Failed");
        require(host.lobby.detail().find("mt2mp_build") != std::string::npos && host.lobby.in_lobby(), "cause names the key and the lobby stays joined");
        require(host.backend.in_lobby() && !host.lobby.can(Action::Start) && !host.lobby.can(Action::Invite), "lobby still joined, nothing but Leave");
        host.lobby.leave(host.now);
        host.lobby.left();
        require(host.lobby.state() == State::Idle && !host.backend.in_lobby() && directory.lobbies.empty(), "left() leaves the Steam lobby");
        directory.fail_keys.clear();
    }
}

void admission_timeout_and_cancel() {
    MemoryDirectory directory;
    directory.stall = true;
    Player host(directory, 1);
    host.host();
    host.tick(1, std::chrono::seconds(19));
    require(host.lobby.state() == State::Admitting, "19 s is within the limit");
    host.tick(1, std::chrono::seconds(2));
    require(host.lobby.state() == State::Failed && host.lobby.cause() == Cause::AdmissionTimeout && host.backend.leaves == 1, "20 s limit cancels the admission");
    directory.stall = false;
    host.tick();
    require(directory.lobbies.empty() && host.lobby.state() == State::Failed, "the timed-out create opens nothing later");
    host.lobby.leave(host.now);
    host.tick();
    require(host.lobby.state() == State::Idle, "Leave exits the failure");

    directory.latency = 3;
    Player other(directory, 2);
    other.host();
    other.lobby.leave(other.now);
    require(other.lobby.state() == State::Idle && other.backend.leaves == 1, "Leave cancels a pending admission at once");
    other.host();
    require(other.lobby.state() == State::Admitting, "the next admission starts at once");
    other.tick(4);
    require(other.lobby.state() == State::Open && directory.lobbies.size() == 1, "and opens the only lobby");
}

void join_paths() {
    MemoryDirectory directory;
    Player host(directory, 1);
    host.host();
    const auto id = host.lobby.lobby_id();

    Player client(directory, 2);
    client.join(id);
    require(client.lobby.state() == State::Open && client.lobby.role() == Role::Client && client.lobby.in_lobby(), "client joins into Open");
    require(!client.lobby.can(Action::PickWorld) && !client.lobby.can(Action::Start) && client.lobby.can(Action::Invite) && client.lobby.can(Action::Leave), "client actions");
    require(client.logged("Lobby joined"), "join logged");

    Player stranger(directory, 3, build('d'));
    stranger.join(id);
    require(stranger.lobby.state() == State::Failed && stranger.lobby.cause() == Cause::BuildMismatch, "other build refused after joining");
    require(stranger.lobby.detail() == mt2mp::net::session_binding::build_mismatch(build('d'), build(), true), "finished K4 text");
    require(stranger.lobby.detail().starts_with("Build mismatch: Your Multiplayer files differ from the host's."), "text names the difference");
    require(!stranger.backend.in_lobby() && directory.lobbies.at(id).members.size() == 2, "mismatching player left the lobby");
    stranger.lobby.leave(stranger.now);
    stranger.tick();
    require(stranger.lobby.state() == State::Idle, "mismatch exits through Leave");

    Player other_game(directory, 4, [] { auto value = build(); value.game_sha256 = std::string(64, 'e'); return value; }());
    other_game.join(id);
    require(other_game.lobby.detail() == "Build mismatch: Your game version differs from the host's.", "game version text");
    Player modded(directory, 5, [] { auto value = build(); value.game_data_sha256 = std::string(64, 'e'); return value; }());
    modded.join(id);
    require(modded.lobby.cause() == Cause::BuildMismatch && !modded.backend.in_lobby() &&
            modded.lobby.detail() == "Build mismatch: One of your mods changes game values or adds objects, and the host does not have it. Turn it off, or both use it with the same settings.",
        "changed game values refused in the lobby");

    MemoryDirectory::Entry legacy;
    legacy.owner = 9;
    legacy.members = {9};
    legacy.data = {{"mt2mp", "1"}, {"lobby_state", "open"}, {"mt2mp_version", "0.9.1"}};
    directory.lobbies[77] = legacy;
    Player old_host_client(directory, 5);
    old_host_client.join(77);
    require(old_host_client.lobby.cause() == Cause::BuildMismatch &&
            old_host_client.lobby.detail() == "Build mismatch: Different builds: you have Multiplayer 1.2.3; the host has Multiplayer 0.9.1.", "host without build key");
    directory.lobbies[77].data["mt2mp_build"] = "{not json";
    Player garbled(directory, 6);
    garbled.join(77);
    require(garbled.lobby.cause() == Cause::BuildMismatch && garbled.logged("build metadata unreadable"), "unreadable build metadata");

    directory.lobbies[78] = legacy;
    directory.lobbies[78].data.erase("mt2mp");
    Player foreign(directory, 7);
    foreign.join(78);
    require(foreign.lobby.cause() == Cause::NotJoinable && foreign.lobby.detail().find("not a Multiplayer lobby") != std::string::npos, "foreign lobby");
    directory.lobbies[79] = legacy;
    directory.lobbies[79].data["lobby_state"] = "preparing";
    Player late(directory, 8);
    late.join(79);
    require(late.lobby.cause() == Cause::NotJoinable && late.lobby.detail().find("state=preparing") != std::string::npos && !late.backend.in_lobby(), "preparing lobby refused");

    Player missing(directory, 10);
    missing.join(4040);
    require(missing.lobby.cause() == Cause::AdmissionFailed && missing.lobby.refusal() == Refusal::Gone, "unknown lobby fails admission");
    directory.fail_join = true;
    Player blocked(directory, 11);
    blocked.join(id);
    require(blocked.lobby.cause() == Cause::AdmissionFailed, "Steam join failure");
}

void published_states() {
    MemoryDirectory directory;
    Player host(directory, 1);
    host.host();
    auto& entry = directory.lobbies.at(host.lobby.lobby_id());
    require(entry.data.at("lobby_state") == "open" && entry.joinable, "Open publishes open and joinable");

    host.backend.published.clear();
    host.progress.preparing = true;
    host.tick();
    require(host.lobby.state() == State::Preparing && entry.data.at("lobby_state") == "preparing" && !entry.joinable, "Preparing closes the lobby");
    require(host.backend.published == std::vector<std::string>({"joinable=0", "lobby_state=preparing"}), "admission closes before the state changes");
    host.backend.published.clear();
    host.tick(3);
    require(host.backend.published.empty(), "an unchanged state is not published again");
    require(!host.lobby.can(Action::Start) && !host.lobby.can(Action::PickWorld) && !host.lobby.can(Action::Invite), "preparing closes the Host actions");

    host.progress.playing = true;
    host.tick();
    require(host.lobby.state() == State::Playing && entry.data.at("lobby_state") == "playing" && !entry.joinable, "playing without a ready session stays closed");
    require(!host.lobby.can(Action::Invite), "no invite before the session accepts players");
    host.backend.published.clear();
    host.progress.session_ready = true;
    host.tick();
    require(entry.joinable && host.lobby.can(Action::Invite), "a ready session opens the lobby");
    require(host.backend.published == std::vector<std::string>({"joinable=0", "lobby_state=playing", "joinable=1"}), "reopened only after the state was accepted");

    Player second(directory, 2), third(directory, 3), fourth(directory, 4);
    second.join(host.lobby.lobby_id());
    third.join(host.lobby.lobby_id());
    host.tick();
    require(entry.joinable && host.lobby.can(Action::Invite), "three of four members keep the lobby open");
    fourth.join(host.lobby.lobby_id());
    host.tick();
    require(!entry.joinable && !host.lobby.can(Action::Invite), "a full lobby closes");
    require(fourth.lobby.state() == State::Open, "fourth player joined");
    Player fifth(directory, 5);
    fifth.join(host.lobby.lobby_id());
    require(fifth.lobby.cause() == Cause::AdmissionFailed && fifth.lobby.refusal() == Refusal::Full, "fifth player refused");
    require(fifth.lobby.target() == 0 && fourth.lobby.target() == host.lobby.lobby_id(), "target names the joined lobby");
    fifth.lobby.left();
    require(fifth.lobby.refusal() == Refusal::None, "the reason ends with the failure");
}

void failures_in_play() {
    MemoryDirectory directory;
    Player host(directory, 1), client(directory, 2);
    host.host();
    client.join(host.lobby.lobby_id());
    host.progress.playing = true;
    host.progress.session_ready = true;
    host.tick();
    host.progress.failure = "host cause";
    host.tick();
    require(host.lobby.state() == State::Failed && host.lobby.cause() == Cause::SessionFailed && host.lobby.detail() == "host cause", "session failure ends in Failed");
    auto& entry = directory.lobbies.at(host.lobby.lobby_id());
    require(entry.data.at("lobby_state") == "unavailable" && !entry.joinable, "failed Host lobby is unavailable");
    require(host.lobby.can(Action::Leave) && !host.lobby.can(Action::Start) && !host.lobby.can(Action::Invite), "only Leave stays");
    client.tick();
    require(client.lobby.state() == State::Open || client.lobby.state() == State::Playing, "Client keeps its state until its own session reports");
    client.progress.failure = "client cause";
    client.tick();
    require(client.lobby.state() == State::Failed && client.lobby.cause() == Cause::SessionFailed, "Client session failure");

    MemoryDirectory second_directory;
    Player lost_host(second_directory, 1), lost_client(second_directory, 2);
    lost_host.host();
    lost_client.join(lost_host.lobby.lobby_id());
    second_directory.drop(1);
    lost_client.tick();
    require(lost_client.lobby.state() == State::Failed && lost_client.lobby.cause() == Cause::HostLost, "Host crash with others left in the lobby");
    lost_client.lobby.leave(lost_client.now);
    require(lost_client.lobby.state() == State::Leaving, "Client leaves after the Host was lost");
    lost_client.lobby.left();
    require(lost_client.lobby.state() == State::Idle && !lost_client.backend.in_lobby(), "and the session retirement ends it");

    MemoryDirectory closed_directory;
    Player closing_host(closed_directory, 1), closed_client(closed_directory, 2);
    closing_host.host();
    closed_client.join(closing_host.lobby.lobby_id());
    closing_host.lobby.leave(closing_host.now);
    closed_client.tick();
    require(closed_client.lobby.state() == State::Open, "a leaving Host is still the owner");
    closing_host.lobby.left();
    closed_client.tick();
    require(closed_client.lobby.cause() == Cause::HostLeft, "a Host that closed the lobby is not a lost Host");

    MemoryDirectory handover_directory;
    Player handover_host(handover_directory, 1), handover_client(handover_directory, 2);
    handover_host.host();
    handover_client.join(handover_host.lobby.lobby_id());
    auto& handover = handover_directory.lobbies.at(handover_host.lobby.lobby_id());
    handover.owner = 0;
    handover_client.tick();
    require(handover_client.lobby.state() == State::Open, "no owner for a moment is not a lost Host");
    handover.owner = 1;
    handover_client.tick();
    require(handover_client.lobby.state() == State::Open, "the same owner goes on");

    MemoryDirectory third_directory;
    Player alone(third_directory, 1);
    alone.host();
    third_directory.drop(1);
    alone.tick();
    require(alone.lobby.cause() == Cause::LobbyLost, "lobby gone");
}

// Every state offers Leave, and every exit ends in Idle with the lobby left.
void leave_from_every_state() {
    for (int scenario = 0; scenario < 8; ++scenario) {
        MemoryDirectory directory;
        Player host(directory, 1), client(directory, 2);
        Player& subject = (scenario & 1) ? client : host;
        const int step = scenario >> 1;
        directory.latency = step == 0 ? 3 : 0;
        host.host();
        if (step == 0) {
            if (&subject == &client) { directory.latency = 0; host.tick(4); directory.latency = 3; client.join(host.lobby.lobby_id()); }
            require(subject.lobby.state() == State::Admitting && subject.lobby.can(Action::Leave), "Admitting offers Leave");
            subject.lobby.leave(subject.now);
            require(subject.lobby.state() == State::Idle, "Leave in Admitting is immediate");
            continue;
        }
        if (&subject == &client) client.join(host.lobby.lobby_id());
        host.progress.preparing = step >= 2;
        host.progress.playing = step == 3;
        host.progress.session_ready = step == 3;
        client.progress = host.progress;
        host.tick();
        client.tick();
        require(subject.lobby.can(Action::Leave), "Leave offered");
        subject.lobby.leave(subject.now);
        require(subject.lobby.state() == State::Leaving && !subject.lobby.can(Action::Leave), "Leaving once");
        subject.lobby.leave(subject.now);
        require(subject.lobby.state() == State::Leaving, "a second Leave changes nothing");
        if (&subject == &host) {
            const auto& entry = directory.lobbies.at(host.lobby.lobby_id());
            require(entry.data.at("lobby_state") == "leaving" && !entry.joinable, "Host announces leaving and closes the lobby");
        }
        subject.tick();
        require(subject.lobby.state() == State::Leaving && subject.backend.in_lobby(), "the lobby is kept until the game retired its session");
        subject.tick(1, leaving_limit + std::chrono::seconds(1));
        require(subject.lobby.state() == State::Idle && !subject.backend.in_lobby(), "the limit forces the exit");
        require(subject.logged("no retirement for 10 seconds"), "forced exit logged");
        require(subject.lobby.can(Action::Host) && subject.lobby.cause() == Cause::None, "ready for the next lobby");
    }
    {
        MemoryDirectory directory;
        Player host(directory, 1);
        host.host();
        host.lobby.leave(host.now);
        host.progress.leaving = true;
        host.tick(5, leaving_limit);
        require(host.lobby.state() == State::Leaving && host.backend.in_lobby(), "a long save keeps the lobby until it is done");
        host.lobby.left();
        require(host.lobby.state() == State::Idle && directory.lobbies.empty(), "left() ends Leaving at once");
    }
    {
        MemoryDirectory directory;
        Player host(directory, 1);
        host.host();
        directory.fail_publish = true;
        host.progress.preparing = true;
        host.tick();
        require(host.lobby.state() == State::Failed && host.lobby.cause() == Cause::MetadataFailed, "refused publication fails");
        host.lobby.leave(host.now);
        require(host.lobby.state() == State::Leaving && host.logged("Leaving state not published"), "Leave works after a publication failure and logs it");
        host.lobby.left();
        require(host.lobby.state() == State::Idle, "and exits");
    }
}

void search_rows() {
    require(row_joinable("open", 1, 4) && row_joinable("playing", 3, 4), "open and playing rows with a free slot");
    require(!row_joinable("preparing", 1, 4) && !row_joinable("leaving", 1, 4) && !row_joinable("unavailable", 1, 4) && !row_joinable("", 1, 4), "other states are closed");
    require(!row_joinable("open", 4, 4) && !row_joinable("open", 0, 4) && !row_joinable("open", 1, 5), "full, empty or oversized rows are closed");
    for (auto state : {State::Idle, State::Admitting, State::Open, State::Preparing, State::Playing, State::Leaving, State::Failed}) require(std::string(state_name(state)) != "unknown", "state named");
    for (auto cause : {Cause::None, Cause::AdmissionFailed, Cause::AdmissionTimeout, Cause::NotJoinable, Cause::BuildMismatch, Cause::MetadataFailed, Cause::HostLeft, Cause::HostLost, Cause::LobbyLost, Cause::SessionFailed})
        require(std::string(cause_name(cause)) != "unknown", "cause named");
    for (auto refusal : {Refusal::None, Refusal::Failed, Refusal::Unavailable, Refusal::Offline, Refusal::Gone, Refusal::Full, Refusal::NotAllowed, Refusal::Blocked, Refusal::Limited, Refusal::RateLimited})
        require(std::string(refusal_name(refusal)) != "unknown", "refusal named");
}

// The local relay lobby: admission completes at once, the launcher decides the role and no metadata crosses processes.
// LocalRelay offers no session or membership generation, so the backend cannot report one as the lobby ID; the
// game's relay had generation 0 at admission, which the lobby model refused as a missing ID.
struct FakeRelay final : mt2mp::net::LocalRelay {
    bool up = true, refuse = false;
    uint64_t peer_id = 1;
    uint8_t mask = 0b0011;
    unsigned joins = 0;
    bool connected() const override { return up; }
    uint64_t peer() const override { return peer_id; }
    uint8_t peer_mask() const override { return mask; }
    bool join(std::string& error) override {
        ++joins;
        if (refuse) { error = "relay says no"; return false; }
        return true;
    }
};

struct LocalPlayer {
    FakeRelay relay;
    mt2mp::net::LocalLobbyBackend backend{relay};
    std::vector<std::string> log;
    Lobby lobby;
    Clock::time_point now{std::chrono::seconds(1000)};
    Progress progress;
    LocalPlayer() : lobby(backend, build(), [this](LogLevel, const std::string& text) { log.push_back(text); }) { lobby.set_build_check(false); }
    bool logged(const std::string& part) const {
        return std::any_of(log.begin(), log.end(), [&](const std::string& line) { return line.find(part) != std::string::npos; });
    }
};

void local_relay_lobby() {
    std::string error;
    LocalPlayer host;
    require(host.lobby.host(false, "Local", host.now, error), "local Host accepted");
    require(host.lobby.state() == State::Open && host.lobby.role() == Role::Host && host.lobby.lobby_id() == mt2mp::net::relay_lobby_id, "local Host admission completes at once");
    require(host.backend.data("lobby_state") == "open" && host.backend.data("mt2mp_build") != "", "the Host keeps its published identity in memory");
    host.progress.preparing = true;
    host.lobby.update(host.progress, host.now);
    require(host.lobby.state() == State::Preparing && host.backend.data("lobby_state") == "preparing", "the state follows the game progress");
    host.progress.playing = true;
    host.progress.session_ready = true;
    host.lobby.update(host.progress, host.now);
    require(host.lobby.state() == State::Playing && host.backend.data("lobby_state") == "playing", "playing is published");
    host.lobby.leave(host.now);
    require(host.lobby.state() == State::Leaving && host.backend.in_lobby() && host.backend.data("lobby_state") == "leaving", "Leave publishes leaving and waits for the game");
    host.lobby.left();
    require(host.lobby.state() == State::Idle && !host.backend.in_lobby(), "left() leaves the local lobby");
    require(host.lobby.host(false, "Local", host.now, error) && host.lobby.state() == State::Open && host.relay.joins == 2, "the Host can open the lobby again");

    LocalPlayer client;
    client.relay.peer_id = 2;
    require(client.lobby.join(1, client.now, error), "local Client accepted");
    require(client.lobby.state() == State::Open && client.lobby.role() == Role::Client, "local Client joins without metadata");
    require(client.logged("build not compared"), "the skipped build check is logged");
    require(client.backend.members() == std::vector<uint64_t>({1, 2}), "members follow the relay peer mask");
    client.relay.up = false;
    client.lobby.update(client.progress, client.now);
    require(client.lobby.state() == State::Failed && client.lobby.cause() == Cause::LobbyLost, "a dropped relay is a lost lobby");
    client.lobby.leave(client.now);
    client.lobby.left();
    require(client.lobby.state() == State::Idle, "Leave works after the relay dropped");

    LocalPlayer wrong_role;
    wrong_role.relay.peer_id = 2;
    require(wrong_role.lobby.host(false, "Local", wrong_role.now, error), "a Host request is started for a Client peer");
    require(wrong_role.lobby.state() == State::Failed && wrong_role.lobby.cause() == Cause::AdmissionFailed, "the launcher role wins over the request");
    require(wrong_role.backend.admission_error() == "local lobby action differs from launcher-owned Host/Client role", "the relay cause is kept");
    LocalPlayer client_as_host_peer;
    require(client_as_host_peer.lobby.join(1, client_as_host_peer.now, error) && client_as_host_peer.lobby.state() == State::Failed &&
            client_as_host_peer.backend.admission_error() == "local lobby action differs from launcher-owned Host/Client role", "a Join request is refused for the Host peer");

    LocalPlayer offline;
    offline.relay.up = false;
    require(offline.lobby.host(false, "Local", offline.now, error) && offline.lobby.state() == State::Failed &&
            offline.backend.admission_error() == "local lobby admission awaits confirmed launcher peer membership", "no admission without a connected relay");
    LocalPlayer refused;
    refused.relay.refuse = true;
    require(refused.lobby.host(false, "Local", refused.now, error) && refused.lobby.state() == State::Failed && refused.backend.admission_error() == "relay says no",
            "a relay refusal keeps its cause");
    require(refused.lobby.detail() == "lobby admission rejected: relay says no" && refused.logged("[Lobby] admission_failed: lobby admission rejected: relay says no"),
            "the model text carries the relay cause, not a transport name");
    refused.lobby.left();
    refused.relay.refuse = false;
    require(refused.lobby.host(false, "Local", refused.now, error) && refused.lobby.state() == State::Open, "admission works again after a refusal");
    require(!offline.backend.publish("x", "y", error) && !offline.backend.set_joinable(true, error), "a lobby that was never joined takes no metadata");
}

// A backend that reports success without a lobby ID, the shape of the relay bug.
struct NoIdBackend final : Backend {
    unsigned leaves = 0;
    void create(int, bool, Done done) override { done(true, 0); }
    void join(uint64_t, Done done) override { done(true, 0); }
    void leave() override { ++leaves; }
    bool in_lobby() const override { return false; }
    uint64_t lobby_id() const override { return 0; }
    uint64_t owner() const override { return 0; }
    std::vector<uint64_t> members() const override { return {}; }
    std::string data(const char*) const override { return {}; }
    bool publish(const char*, const std::string&, std::string& error) override { error = "no lobby"; return false; }
    bool set_joinable(bool, std::string& error) override { error = "no lobby"; return false; }
    std::string admission_error() const override { return {}; }
    Refusal refusal() const override { return Refusal::None; }
};

void admission_ids() {
    // The relay backend reports its lobby ID on every admission, for the Host and for a Client.
    FakeRelay host_relay;
    mt2mp::net::LocalLobbyBackend host_backend{host_relay};
    bool ok = false;
    uint64_t id = 0;
    host_backend.create(4, false, [&](bool done_ok, uint64_t done_id) { ok = done_ok; id = done_id; });
    require(ok && id == mt2mp::net::relay_lobby_id && host_backend.lobby_id() == id, "Host admission reports the relay lobby ID");
    FakeRelay client_relay;
    client_relay.peer_id = 3;
    mt2mp::net::LocalLobbyBackend client_backend{client_relay};
    ok = false;
    id = 0;
    client_backend.join(mt2mp::net::relay_lobby_id, [&](bool done_ok, uint64_t done_id) { ok = done_ok; id = done_id; });
    require(ok && id == mt2mp::net::relay_lobby_id && client_backend.lobby_id() == id, "Client admission reports the relay lobby ID");

    // Success without an ID is its own failure, logged with its own text, and the backend is left.
    NoIdBackend backend;
    std::vector<std::string> log;
    Lobby lobby(backend, build(), [&](LogLevel, const std::string& text) { log.push_back(text); });
    std::string error;
    require(lobby.host(false, "Hosty", Clock::time_point{std::chrono::seconds(1000)}, error), "admission with no ID is started");
    require(lobby.state() == State::Failed && lobby.cause() == Cause::AdmissionFailed && lobby.detail() == "lobby admission returned no lobby ID",
            "success without an ID fails with its own text");
    require(std::find(log.begin(), log.end(), "[Lobby] admission_failed: lobby admission returned no lobby ID") != log.end(), "the missing ID is logged");
    require(backend.leaves == 1, "the backend is left after a success without an ID");
}

int main() {
    try {
        local_relay_lobby();
        admission_ids();
        idle_policy();
        host_admission();
        host_failures();
        admission_timeout_and_cancel();
        join_paths();
        published_states();
        failures_in_play();
        leave_from_every_state();
        search_rows();
    } catch (const std::exception& cause) {
        std::cerr << "net lobby failed: " << cause.what() << "\n";
        return 1;
    }
    std::cout << checks << " net lobby cases passed\n";
    return 0;
}
