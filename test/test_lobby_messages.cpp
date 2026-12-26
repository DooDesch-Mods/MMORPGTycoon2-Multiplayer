#include "lobby_messages.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::game;
using lobby_snapshot::EventKind;
using lobby_snapshot::Reason;
using lobby_snapshot::Role;
using lobby_snapshot::Screen;
using mt2mp::net::lobby::Cause;
using mt2mp::net::lobby::Refusal;

unsigned checks = 0;
void require(bool value, const std::string& cause) { ++checks; if (!value) throw std::runtime_error(cause); }

void texts() {
    for (int value = 1; value <= int(Reason::ActionFailed); ++value) {
        const auto message = lobby_messages::message(Reason(value));
        require(message && message.text.size() > 10 && message.text.back() == '.', "reason without a finished text: " + std::to_string(value));
        require(message.text.size() < 130, "text does not fit two lines: " + message.text);
    }
    require(!lobby_messages::message(Reason::None) && lobby_messages::message(Reason::None).text.empty(), "no reason has no text");
}

void session_texts() {
    namespace binding = mt2mp::net::session_binding;
    const binding::Build host{"0.1.0-beta.33", "0.6.3", std::string(64, 'a'), std::string(64, 'b'), std::string(64, 'c')};
    auto client = host;
    client.multiplayer = "0.1.0-beta.34";
    const auto mismatch = lobby_messages::session_message("Ordered session disconnected: " + binding::build_mismatch(client, host, true), "receiving_world", false);
    require(mismatch.reason == Reason::BuildMismatch && mismatch.text ==
        "Different builds: you have Multiplayer 0.1.0-beta.34, Framework 0.6.3; the host has Multiplayer 0.1.0-beta.33, Framework 0.6.3.", "build text lost or kept the internal cause");
    const auto reason = [](const char* cause, const char* phase, bool is_host = false) { return lobby_messages::session_message(cause, phase, is_host).reason; };
    require(reason("", "", false) == Reason::None, "healthy session");
    require(reason("Host ended the selected ordered session", "running") == Reason::HostLeft, "local host departure");
    require(reason("Ordered session disconnected: Steam session ended: Host left the session", "running") == Reason::HostLeft, "Steam host departure");
    require(reason("Steam original Host or lobby lost; session ended", "loading_shared_world") == Reason::HostLost, "Steam host loss");
    require(reason("Ordered session disconnected: Steam connection to the host lost: no heartbeat for 20012 ms", "running") == Reason::HostLost, "heartbeat loss");
    require(reason("Native step consumer reported unknown command effects; Session ended: connection to the host lost", "running") == Reason::HostLost, "a lost Host that surfaces as a failed step");
    require(reason("Steam handshake timed out ACK mask=1 required=3", "selected") == Reason::HostLost, "handshake");
    require(reason("Steam lobby disconnected", "running") == Reason::LobbyLost && reason("Steam lobby disconnected", "running", true) == Reason::LobbyLost, "lost Steam lobby");
    require(reason("Ordered session disconnected: Steam network connection failed", "running", true) == Reason::PlayerNotConnected, "the Host loses its players, not itself");
    require(reason("bootstrap witness differs", "waiting_for_matching_worlds") == Reason::WorldsDiffer, "world mismatch");
    require(reason("snapshot data idle", "receiving_world") == Reason::TransferFailed, "transfer");
    require(reason("native open failed code=5", "loading_shared_world") == Reason::LoadFailed, "load");
    require(reason("Route prepare failed: Native hook target already owned: quest.setup", "loading_shared_world") == Reason::ModConflict, "a hook another mod holds");
    require(reason("Controller lock", "running") == Reason::SessionError, "anything else");
    require(lobby_messages::session_message("Controller lock", "running", false).text.ends_with("Use Report to send the details."), "an error offers the report");
    require(lobby_messages::session_message("Host ended the selected ordered session", "running", false).text == "The host closed the lobby.", "an ordinary end does not");
}

void lobby_texts() {
    const auto reason = [](Cause cause, Refusal refusal, const char* detail = "", bool host = false) { return lobby_messages::lobby_message(cause, refusal, detail, host).reason; };
    require(reason(Cause::None, Refusal::None) == Reason::None, "no cause");
    require(reason(Cause::AdmissionFailed, Refusal::Full) == Reason::LobbyFull && reason(Cause::AdmissionFailed, Refusal::Gone) == Reason::LobbyGone, "full and gone lobby");
    require(reason(Cause::AdmissionFailed, Refusal::Failed) == Reason::JoinRefused && reason(Cause::AdmissionFailed, Refusal::Failed, "", true) == Reason::CreateFailed, "unnamed refusal");
    require(reason(Cause::AdmissionFailed, Refusal::Offline) == Reason::SteamOffline && reason(Cause::AdmissionTimeout, Refusal::None) == Reason::TimedOut, "Steam offline and silent");
    require(reason(Cause::NotJoinable, Refusal::None, "native selected lobby is not ready to join: state=preparing") == Reason::LobbyClosed, "closed lobby");
    require(reason(Cause::NotJoinable, Refusal::None, "joined lobby is not a Multiplayer lobby") == Reason::NotMultiplayer, "foreign lobby");
    require(reason(Cause::HostLeft, Refusal::None) == Reason::HostLeft && reason(Cause::HostLost, Refusal::None) == Reason::HostLost && reason(Cause::LobbyLost, Refusal::None) == Reason::LobbyLost, "lobby ends");
    require(reason(Cause::MetadataFailed, Refusal::None, "x", true) == Reason::LobbyDataRejected, "refused metadata");
    require(lobby_messages::lobby_message(Cause::BuildMismatch, Refusal::None, "Build mismatch: Your game version differs from the host's.", false).text == "Your game version differs from the host's.", "build text");
    require(reason(Cause::SessionFailed, Refusal::None, "Steam handshake timed out") == Reason::HostLost, "session cause");
}

struct Feed {
    lobby_snapshot::EventFeed feed;
    uint64_t seen = 0;
    std::vector<EventKind> next(lobby_snapshot::Snapshot& now) {
        feed.observe(now);
        std::vector<EventKind> kinds;
        for (const auto& event : now.events) if (event.sequence > seen) { seen = event.sequence; kinds.push_back(event.kind); }
        return kinds;
    }
};
void events() {
    using Kinds = std::vector<EventKind>;
    Feed feed;
    lobby_snapshot::Snapshot now;
    require(feed.next(now).empty(), "an empty screen says nothing");
    now.screen = Screen::Lobby; now.role = Role::Host; now.lobby_id = 5;
    now.members = {{1, "Anna", "", true, true}};
    require(feed.next(now) == Kinds{EventKind::LobbyOpened} && feed.next(now).empty(), "opened once");
    now.members.push_back({2, "Ben"});
    require(feed.next(now) == Kinds{EventKind::MemberJoined} && now.events.back().name == "Ben", "player joined");
    now.members[1].ready = true;
    require(feed.next(now) == Kinds{EventKind::ReadyChanged} && now.events.back().ready, "player ready");
    now.world_name = "Mythora";
    require(feed.next(now) == Kinds{EventKind::WorldChosen}, "world chosen");
    now.screen = Screen::Loading;
    require(feed.next(now) == Kinds{EventKind::StartTriggered}, "started");
    now.screen = Screen::Playing;
    require(feed.next(now) == Kinds{EventKind::SessionStarted}, "running");
    now.invite = {77, "Cleo"};
    require(feed.next(now) == Kinds{EventKind::InviteReceived} && feed.next(now).empty(), "invite once");
    now.members.pop_back();
    require(feed.next(now) == Kinds{EventKind::MemberLeft}, "player left");
    now.failure = lobby_messages::message(Reason::LobbyLost); now.screen = Screen::Failed;
    require(feed.next(now) == Kinds{EventKind::ConnectionLost}, "connection lost");
    now = {};
    require(feed.next(now) == Kinds{EventKind::LeftLobby}, "left");
    now.screen = Screen::Lobby; now.lobby_id = 6; now.role = Role::Client; now.members = {{1, "Anna", "", true}, {2, "Ben", "", false, true}};
    require(feed.next(now) == Kinds{EventKind::LobbyJoined}, "joined");
    now = {}; now.notice = lobby_messages::message(Reason::HostLeft);
    require(feed.next(now) == Kinds({EventKind::HostLeft, EventKind::LeftLobby}), "the host closed the lobby");
}

int main() try {
    texts();
    session_texts();
    lobby_texts();
    events();
    std::cout << checks << " lobby message cases passed\n";
    return 0;
} catch (const std::exception& cause) {
    std::cerr << cause.what() << '\n';
    return 1;
}
