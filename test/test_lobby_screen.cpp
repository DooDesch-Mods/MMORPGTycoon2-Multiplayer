#include "lobby_screen.h"

#include <iostream>
#include <set>
#include <stdexcept>

namespace {
namespace model = mt2mp::game::lobby_snapshot;
using mt2mp::game::lobby_ui::Presenter;
using mt2mp::game::lobby_ui::Widget;
using Layout = Presenter::Widgets;
using namespace std::chrono_literals;

void require(bool condition, const std::string& reason) {
    if (!condition) throw std::runtime_error(reason);
}

// Every button the screen may show; each needs a command in framework_lobby_view.inc.
const std::set<std::string> commands{"report", "host", "host_public", "search", "join", "invite", "slot_invite0",
    "slot_invite1", "slot_invite2", "slot_invite3", "pick", "new_world", "start", "ready", "leave", "cancel",
    "invite_accept", "invite_dismiss", "chat_send", "list_refresh", "list_previous", "list_next", "list_back",
    "list0", "list1"};

bool shown(const Layout& widgets, const std::string& id) { return widgets.at(id).visible && widgets.at(id).group != "report"; }

void check_frame(const Layout& widgets, const std::string& name) {
    std::vector<const Widget*> controls;
    for (const auto& [id, widget] : widgets) {
        if (!shown(widgets, id) || (widget.type != "button" && widget.type != "input")) continue;
        if (widget.type == "button") require(commands.count(id) != 0, name + ": button without a command: " + id);
        for (const auto* other : controls)
            require(!(widget.x < other->x + other->width && other->x < widget.x + widget.width &&
                      widget.y < other->y + other->height && other->y < widget.y + widget.height),
                    name + ": controls overlap: " + id + " / " + other->id);
        controls.push_back(&widget);
    }
    for (const auto& [id, widget] : widgets)
        require(widget.text.size() <= 1024, name + ": text exceeds the byte budget: " + id);
}

model::Member member(uint64_t id, const char* name, bool host, bool self, bool ready = false) {
    model::Member value;
    value.steam_id = id; value.name = name; value.host = host; value.self = self; value.ready = ready;
    return value;
}

model::Snapshot lobby(model::Role role) {
    model::Snapshot value;
    value.screen = model::Screen::Lobby; value.role = role; value.lobby_id = 1097752; value.world_name = "Mythora";
    value.build_version = "0.1.0";
    const bool host = role == model::Role::Host;
    value.members = {member(1, "Anna", true, host), member(2, "Ben", false, !host, true), member(3, "Cleo", false, false)};
    value.actions.invite = value.actions.leave = true;
    value.actions.choose_world = value.actions.start = host;
    value.actions.ready = !host;
    return value;
}

struct Screen {
    Presenter presenter;
    Layout widgets = mt2mp::game::lobby_ui::make_layout();
    Presenter::Clock::time_point time = Presenter::Clock::time_point{} + 100s;
    void apply(const model::Snapshot& snapshot, const std::string& name) {
        presenter.apply(snapshot, widgets, "cache/person.png", time);
        check_frame(widgets, name);
    }
    const std::string& text(const std::string& id) const { return widgets.at(id).text; }
};

void check_entry_and_connecting() {
    Screen screen;
    model::Snapshot value;
    value.actions.host = value.actions.search = value.actions.join = value.actions.host_public = true;
    screen.apply(value, "entry");
    require(shown(screen.widgets, "host") && !shown(screen.widgets, "a_card0") && !shown(screen.widgets, "start") &&
            !shown(screen.widgets, "leave") && screen.text("spinner") == "assets/multiplayer.png", "Entry shows the wrong controls");
    value.screen = model::Screen::Connecting; value.role = model::Role::Client; value.actions = {}; value.actions.cancel = true;
    screen.apply(value, "connecting");
    const auto first = screen.text("spinner");
    require(shown(screen.widgets, "cancel") && screen.widgets.at("host").disabled &&
            screen.text("load_status") == "Joining the lobby", "Connecting cannot be cancelled");
    screen.time += 90ms;
    screen.apply(value, "connecting later");
    require(screen.text("spinner") != first, "The spinner does not turn");
}

void check_locked() {
    Screen screen;
    screen.widgets = mt2mp::game::lobby_ui::make_layout(true);
    model::Snapshot value;
    value.locked_notice = "Update the Framework.";
    value.actions.host = true;
    screen.apply(value, "locked");
    require(screen.widgets.at("host").disabled && shown(screen.widgets, "alert") && screen.text("alert") == value.locked_notice,
            "The locked entry hides its reason");
}

void check_host_lobby() {
    Screen screen;
    auto value = lobby(model::Role::Host);
    screen.apply(value, "host lobby");
    require(screen.text("start") == "Start anyway (1/2 ready)" && !shown(screen.widgets, "glow") && !shown(screen.widgets, "ready"),
            "The start button does not tell who is missing");
    require(screen.text("a_card0") == "assets/lobby/card_host.png" && screen.text("a_card1") == "assets/lobby/card_ready.png" &&
            screen.text("a_card2") == "assets/lobby/card_waiting.png" && screen.text("a_card3") == "assets/lobby/card_empty.png",
            "A seat shows the wrong state");
    require(!shown(screen.widgets, "slot_invite0") && shown(screen.widgets, "slot_invite3") && !shown(screen.widgets, "avatar3"),
            "Only an open seat offers an invite");
    require(screen.text("player0") == "Anna (You)\nHost" && screen.text("avatar0") == "cache/person.png", "A seat names the wrong player");
    value.members[2].ready = true;
    value.events.push_back({1, model::EventKind::ReadyChanged, 3, "Cleo", true});
    screen.apply(value, "all ready");
    require(screen.text("start") == "Start together" && shown(screen.widgets, "glow"), "A full party does not light the start button");
    require(screen.text("a_card2") == "assets/lobby/card_flash_0.png", "A player who got ready does not light up");
    require(screen.presenter.take_cues() == std::vector{mt2mp::game::lobby_ui::Cue::EveryoneReady} &&
            screen.presenter.take_cues().empty(), "The last ready does not sound once");
    screen.time += 400ms;
    screen.apply(value, "after flash");
    require(screen.text("a_card2") == "assets/lobby/card_ready.png", "The flash does not end");
}

void check_join_and_client() {
    Screen screen;
    auto value = lobby(model::Role::Client);
    value.members[1].ready = false;
    screen.apply(value, "client lobby");
    require(screen.text("ready") == "I'm ready" && !shown(screen.widgets, "start") && shown(screen.widgets, "glow"),
            "A client is not asked to get ready");
    value.events.push_back({5, model::EventKind::MemberJoined, 3, "Cleo", false});
    screen.apply(value, "join");
    require(screen.text("load_detail") == "Cleo joined." && screen.text("a_card2") == "assets/lobby/card_flash_0.png",
            "A join is not announced");
    require(screen.presenter.take_cues() == std::vector{mt2mp::game::lobby_ui::Cue::Joined}, "A join is silent");
    screen.time += 5s;
    screen.apply(value, "news over");
    require(screen.text("load_detail") != "Cleo joined.", "The join line stays forever");
}

void check_loading_failure_invite() {
    Screen screen;
    auto value = lobby(model::Role::Host);
    value.screen = model::Screen::Loading; value.actions = {}; value.actions.leave = true;
    value.transfer = {"Sending world", "You start together.", 50, true};
    value.members[1].load_phase = model::LoadPhase::Receiving; value.members[1].load_percent = 70;
    screen.apply(value, "loading");
    screen.time += 1s;
    screen.apply(value, "loading later");
    require(screen.text("bar") == "assets/lobby/bar_10.png" && screen.text("a_card1") == "assets/lobby/card_load_07.png" &&
            !shown(screen.widgets, "start") && !shown(screen.widgets, "pick"), "Loading does not show its progress");
    require(screen.text("player2") == "Cleo\nWaiting for the world" && screen.text("a_card2") == "assets/lobby/card_waiting.png",
            "A player without progress shows no state");
    value.screen = model::Screen::Failed; value.failure = {model::Reason::HostLost, "The host is gone."};
    screen.apply(value, "failed");
    require(shown(screen.widgets, "alert") && screen.text("alert") == "The host is gone." && shown(screen.widgets, "leave") &&
            !shown(screen.widgets, "load_detail"), "A failed session hides its reason");
    value.invite = {42, "Dana"};
    screen.apply(value, "invite");
    require(shown(screen.widgets, "invite_accept") && shown(screen.widgets, "invite_dismiss") &&
            screen.text("load_status") == "Dana invites you", "An invite cannot be answered");
}

void check_ended_and_long_names() {
    Screen screen;
    auto value = lobby(model::Role::Client);
    value.members[0].name = "Alexandrina-the-very-long-named";
    screen.apply(value, "long name");
    require(screen.text("player0") == "Alexandrina-the-very...\nHost", "A long name is not shortened");
    value.screen = model::Screen::Failed; value.members.clear(); value.failure = {model::Reason::SessionError, "Stopped."};
    screen.apply(value, "ended");
    require(shown(screen.widgets, "a_card0") && screen.text("a_card0") == "assets/lobby/card_ended.png" &&
            !shown(screen.widgets, "avatar0") && !shown(screen.widgets, "a_card1") && !shown(screen.widgets, "world") &&
            !shown(screen.widgets, "chat_input") && !shown(screen.widgets, "players_heading"),
            "An ended session still shows an empty lobby");
}

void check_chat_alone() {
    Screen screen;
    auto value = lobby(model::Role::Host);
    value.members.resize(1);
    value.chat = {"", "Chat connecting", false};
    screen.apply(value, "alone");
    require(screen.text("chat_status") == "Chat" && screen.text("chat_transcript") == "Chat opens when a friend joins.",
            "A lone host seems to wait for a connection");
    value = lobby(model::Role::Host);
    value.chat = {"", "Chat connecting", false};
    screen.apply(value, "connecting peers");
    require(screen.text("chat_status") == "Chat connecting" && screen.text("chat_transcript").empty(),
            "A party that is still connecting does not say so");
}

void check_lists() {
    Screen screen;
    auto value = lobby(model::Role::Host);
    value.list.kind = model::List::Kind::Worlds; value.list.rows = {{"Mythora", "", true}, {"Skyreach", "", true}};
    value.list.next = true; value.actions.new_world = true;
    screen.apply(value, "worlds");
    require(shown(screen.widgets, "list1") && screen.text("list0") == "Choose" && shown(screen.widgets, "new_world") &&
            shown(screen.widgets, "list_back") && !shown(screen.widgets, "leave") && !shown(screen.widgets, "a_card0") &&
            !shown(screen.widgets, "start"), "The world picker shows the wrong controls");
    model::Snapshot find;
    find.list.kind = model::List::Kind::Lobbies; find.list.rows = {{"Anna", "Mythora - 2/4", true}};
    screen.apply(find, "lobbies");
    require(screen.text("list0") == "Join" && !shown(screen.widgets, "list1") && !shown(screen.widgets, "new_world") &&
            !shown(screen.widgets, "host"), "The lobby list shows the wrong controls");
}
}

int main() {
    try {
        check_entry_and_connecting();
        check_locked();
        check_host_lobby();
        check_join_and_client();
        check_loading_failure_invite();
        check_ended_and_long_names();
        check_chat_alone();
        check_lists();
        std::cout << "PASS screen states, button labels, events, progress and no overlapping controls\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
