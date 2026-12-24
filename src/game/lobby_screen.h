#pragma once
#include "lobby_cue.h"
#include "lobby_layout.h"
#include "lobby_snapshot.h"

#include <chrono>
#include <cmath>
#include <utility>
#include <vector>

// Turns one lobby snapshot into the widgets of the Multiplayer window: texts, visibility, button states
// and the sprite frames that animate them. It reads the snapshot only and knows no game, Steam or Framework.
namespace mt2mp::game::lobby_ui {

class Presenter {
public:
    using Clock = std::chrono::steady_clock;
    using Widgets = std::map<std::string, Widget>;

    // The sounds the last frames asked for, each once.
    std::vector<Cue> take_cues() { return std::exchange(cues_, {}); }

    // person is the image path of the empty avatar.
    void apply(const lobby_snapshot::Snapshot& now, Widgets& widgets, const std::string& person, Clock::time_point time) {
        using lobby_snapshot::Screen;
        widgets_ = &widgets;
        read_events(now, time);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
        const bool listing = now.list.kind != lobby_snapshot::List::Kind::None;
        const bool member = lobby_snapshot::in_lobby(now.screen);
        const bool session = member && !listing;
        const bool entry = !member && !listing;
        const bool locked = !now.locked_notice.empty();

        // The report page is drawn by its owner; every other control belongs to this screen.
        for (auto& [id, widget] : widgets) {
            if (widget.group == "report") continue;
            widget.visible = widget.group == "shell" || (widget.group == "entry" && entry) ||
                ((widget.group == "session" || widget.group == "party") && session) ||
                (widget.group == "browser" && listing) ||
                (widget.group == "picker" && now.list.kind == lobby_snapshot::List::Kind::Worlds) ||
                (widget.group == "find" && listing);
        }

        header(now, listing, elapsed);
        footer(now, listing);
        if (entry) entry_page(now, locked);
        if (session) {
            // A session that ended without its members shows one card instead of an empty lobby.
            if (now.screen == lobby_snapshot::Screen::Failed && now.members.empty()) ended(widgets);
            else {
                party(now, person, time);
                world(now, time);
                chat(now);
            }
        }
        if (listing) browser(now);
        primary(now, session, elapsed);
        widgets_ = nullptr;
    }

private:
    static constexpr auto flash_frame = std::chrono::milliseconds(90);
    static constexpr auto notice_time = std::chrono::seconds(4);

    Widget& at(const std::string& id) { return widgets_->at(id); }
    void text(const std::string& id, std::string value) { at(id).text = std::move(value); }
    void show(const std::string& id, bool visible) { at(id).visible = visible; }
    // A locked control is dimmed text and stays disabled.
    void enable(const std::string& id, bool enabled) {
        auto& widget = at(id);
        widget.disabled = widget.type != "button" || !enabled;
    }

    void read_events(const lobby_snapshot::Snapshot& now, Clock::time_point time) {
        using lobby_snapshot::EventKind;
        // Events from before the first frame are history, not news.
        if (!started_) {
            started_ = true;
            if (!now.events.empty()) handled_ = now.events.back().sequence;
        }
        for (const auto& event : now.events) {
            if (event.sequence <= handled_) continue;
            handled_ = event.sequence;
            const auto name = event.name.empty() ? std::string("A player") : shortened(event.name, 24);
            if (event.kind == EventKind::MemberJoined) {
                flashes_[event.steam_id] = time;
                news_ = name + " joined.";
                news_until_ = time + notice_time;
                cue(Cue::Joined);
            } else if (event.kind == EventKind::MemberLeft) {
                news_ = name + " left.";
                news_until_ = time + notice_time;
                cue(Cue::Left);
            } else if (event.kind == EventKind::ReadyChanged && event.ready) {
                flashes_[event.steam_id] = time;
                size_t others = 0;
                cue(ready_count(now, others) == others && others ? Cue::EveryoneReady : Cue::Ready);
            } else if (event.kind == EventKind::StartTriggered) {
                cue(Cue::Starting);
            } else if (event.kind == EventKind::InviteReceived) {
                cue(Cue::Invited);
            } else if (event.kind == EventKind::ConnectionLost || event.kind == EventKind::HostLeft) {
                cue(Cue::Failed);
            }
        }
        if (time >= news_until_) news_.clear();
    }

    void cue(Cue value) {
        if (std::find(cues_.begin(), cues_.end(), value) == cues_.end()) cues_.push_back(value);
    }

    static size_t ready_count(const lobby_snapshot::Snapshot& now, size_t& others) {
        size_t ready = 0;
        others = 0;
        for (const auto& member : now.members)
            if (!member.host) {
                ++others;
                if (member.ready) ++ready;
            }
        return ready;
    }

    void header(const lobby_snapshot::Snapshot& now, bool listing, long long elapsed) {
        using lobby_snapshot::Screen;
        using lobby_snapshot::Role;
        const bool host = now.role == Role::Host;
        std::string heading = "Play together", detail = "Build one world with up to three friends.";
        bool busy = false;
        switch (now.screen) {
        case Screen::Entry:
            if (now.in_game) detail = "Return to the main menu to host or join a game.";
            break;
        case Screen::Connecting:
            heading = host ? "Opening your lobby" : "Joining the lobby";
            detail = "Talking to Steam...";
            busy = true;
            break;
        case Screen::Lobby: {
            size_t others = 0;
            const auto ready = ready_count(now, others);
            if (now.world_name.empty()) {
                heading = host ? "Choose your world" : "The host is choosing a world";
                detail = host ? "Load a save or create a new world." : "You can get ready once it is chosen.";
            } else if (host) {
                heading = !others ? "Invite your friends" : ready == others ? "Everyone is ready" : "Waiting for your friends";
                detail = !others ? "Or start alone, friends can still join." : "You decide when to start.";
            } else {
                const auto* self = own(now);
                const bool done = self && self->ready;
                heading = done ? "Waiting for the host" : "Get ready";
                detail = done ? "You start together." : "Press I'm ready when you are.";
            }
            break;
        }
        case Screen::Loading:
            heading = now.transfer.heading.empty() ? "Loading the world" : now.transfer.heading;
            detail = now.transfer.detail;
            busy = true;
            break;
        case Screen::Playing:
            heading = "Playing together";
            detail = host || now.host_name.empty() ? "Your friends can still join." : "Host: " + now.host_name;
            break;
        case Screen::Leaving:
            heading = "Leaving the lobby";
            detail.clear();
            busy = true;
            break;
        case Screen::Failed:
            heading = "Session ended";
            detail = "Leave the lobby to start again.";
            break;
        }
        if (listing) {
            const bool worlds = now.list.kind == lobby_snapshot::List::Kind::Worlds;
            heading = worlds ? "Choose a world" : "Find a game";
            detail = worlds ? "Pick the save you want to share." : "Public lobbies of other players.";
            busy = now.list.pending;
        }
        if (!news_.empty()) detail = news_;

        const bool invited = now.invite.lobby_id != 0;
        if (invited) {
            heading = now.invite.from.empty() ? "You are invited" : shortened(now.invite.from, 24) + " invites you";
            detail = member_of(now) ? "Joining leaves your current lobby." : now.in_game ? "You join after you return to the main menu." : "Join their lobby?";
        }
        show("invite_accept", invited);
        show("invite_dismiss", invited);

        std::string alert = now.failure ? now.failure.text : now.notice ? now.notice.text : now.locked_notice;
        text("load_status", heading);
        text("load_detail", detail);
        text("alert", alert);
        show("alert", !alert.empty() && !invited);
        show("load_detail", alert.empty() || invited);

        // One sprite slot: the Multiplayer icon at rest, a spinner while something runs.
        text("spinner", busy ? sprite("spin_" + two(size_t(elapsed / 90 % 12))) : std::string("assets/multiplayer.png"));
    }

    static bool member_of(const lobby_snapshot::Snapshot& now) { return lobby_snapshot::in_lobby(now.screen); }
    static const lobby_snapshot::Member* own(const lobby_snapshot::Snapshot& now) {
        for (const auto& member : now.members)
            if (member.self) return &member;
        return nullptr;
    }
    // Cuts a long Steam name at a character boundary so it stays on its line.
    static std::string shortened(const std::string& value, size_t limit) {
        size_t characters = 0;
        for (size_t at = 0; at < value.size(); ++at)
            if ((static_cast<unsigned char>(value[at]) & 0xc0) != 0x80 && characters++ == limit)
                return value.substr(0, at) + "...";
        return value;
    }
    static std::string two(size_t value) { return (value < 10 ? "0" : "") + std::to_string(value); }

    void footer(const lobby_snapshot::Snapshot& now, bool listing) {
        const bool member = member_of(now);
        const bool cancel = now.actions.cancel && !listing;
        show("cancel", cancel);
        show("leave", (member || now.screen == lobby_snapshot::Screen::Leaving) && !listing && !cancel);
        text("leave", now.in_game ? "Leave game" : "Leave lobby");
        enable("leave", now.actions.leave);
        enable("cancel", true);
        show("list_back", listing);
        auto version = now.build_version;
        if (!version.empty() && version.front() != 'v') version = "v" + version;
        text("build_version", version);
        std::string id;
        if (member && !now.local_test && now.lobby_id) {
            using lobby_snapshot::Visibility;
            id = now.visibility == Visibility::Public ? "Public - " : now.visibility == Visibility::Friends ? "Friends only - " : "";
            id += "Lobby ID " + std::to_string(now.lobby_id);
        }
        text("session_id", id);
    }

    void entry_page(const lobby_snapshot::Snapshot& now, bool locked) {
        enable("host", !locked && now.actions.host);
        enable("host_public", !locked && now.actions.host_public);
        enable("search", !locked && now.actions.search);
        enable("join", !locked && now.actions.join);
        show("entry_hint", !locked && !now.local_test);
    }

    void ended(Widgets& widgets) {
        for (auto& [id, widget] : widgets)
            if (widget.group == "session" || widget.group == "party") widget.visible = false;
        show("a_card0", true);
        show("player0", true);
        text("a_card0", sprite("card_ended"));
        text("player0", "No longer connected\nLeave, then host or join again.");
    }

    void party(const lobby_snapshot::Snapshot& now, const std::string& person, Clock::time_point time) {
        using lobby_snapshot::LoadPhase;
        using lobby_snapshot::Screen;
        text("players_heading", "Party " + std::to_string(now.members.size()) + "/" + std::to_string(now.member_limit));
        for (size_t seat = 0; seat < 4; ++seat) {
            const auto n = std::to_string(seat);
            const bool exists = seat < now.member_limit;
            const bool taken = seat < now.members.size();
            show("a_card" + n, exists);
            show("player" + n, exists);
            show("avatar" + n, taken);
            show("slot_invite" + n, exists && !taken && now.actions.invite);
            enable("slot_invite" + n, now.actions.invite);
            if (!taken) {
                text("a_card" + n, sprite("card_empty"));
                text("player" + n, now.actions.invite ? "Open seat\nInvite a friend" : "Open seat\nWaiting for a friend");
                continue;
            }
            const auto& member = now.members[seat];
            text("avatar" + n, member.avatar_path.empty() ? person : member.avatar_path);
            std::string status, card = "card_player";
            if (member.load_phase == LoadPhase::Failed) {
                card = "card_failed";
                status = "Could not load the world";
            } else if (member.load_phase == LoadPhase::Receiving || member.load_phase == LoadPhase::Loading) {
                status = member.load_phase == LoadPhase::Receiving ? "Receiving the world" : "Loading the world";
                if (member.load_percent >= 0) {
                    const auto percent = std::min(member.load_percent, 100);
                    card = "card_load_" + two(size_t(percent / 10));
                    status += " " + std::to_string(percent) + " %";
                }
            } else if (member.load_phase == LoadPhase::Loaded && now.screen == Screen::Loading) {
                card = "card_ready";
                status = "World loaded";
            } else if (member.host) {
                card = "card_host";
                status = "Host";
            } else if (now.screen == Screen::Lobby) {
                card = member.ready ? "card_ready" : "card_waiting";
                status = member.ready ? "Ready" : "Not ready yet";
            } else if (now.screen == Screen::Playing) {
                status = "Playing";
            } else if (now.screen == Screen::Loading) {
                card = "card_waiting";
                status = "Waiting for the world";
            }
            const auto flash = flashes_.find(member.steam_id);
            if (flash != flashes_.end()) {
                const auto frame = (time - flash->second) / flash_frame;
                if (frame < 4) card = "card_flash_" + std::to_string(frame);
                else flashes_.erase(flash);
            }
            text("a_card" + n, sprite(card));
            text("player" + n, shortened(member.name, 20) + (member.self ? " (You)" : "") + "\n" + status);
        }
        show("invite", now.actions.invite);
        enable("invite", now.actions.invite);
    }

    void world(const lobby_snapshot::Snapshot& now, Clock::time_point time) {
        const bool host = now.role == lobby_snapshot::Role::Host;
        text("world", now.world_name.empty() ? std::string("No world yet")
            : shortened(now.world_name, 26) + (host ? "\nChosen by you" : "\nChosen by the host"));
        show("pick", now.actions.choose_world);
        enable("pick", now.actions.choose_world);
        text("pick", now.world_name.empty() ? "Choose a world" : "Change world");
        const bool measured = now.screen == lobby_snapshot::Screen::Loading && now.transfer.percent >= 0;
        show("bar", measured);
        if (!measured) {
            progress_ = 0;
            progress_time_ = time;
            return;
        }
        // The bar glides to each new value instead of jumping.
        const auto seconds = std::chrono::duration<double>(time - progress_time_).count();
        progress_time_ = time;
        const double target = std::min(now.transfer.percent, 100) / 100.0;
        if (target < progress_) progress_ = target;
        else progress_ += (target - progress_) * std::min(1.0, seconds * 6);
        text("bar", sprite("bar_" + two(size_t(std::lround(progress_ * 20)))));
    }

    void chat(const lobby_snapshot::Snapshot& now) {
        // Chat needs a second player, so a lone host waits for a friend and not for a connection.
        const bool alone = now.members.size() < 2 && !now.chat.can_send;
        const auto& status = now.chat.status;
        text("chat_status", status.empty() || (alone && status == "Chat connecting") ? std::string("Chat") : status);
        auto transcript = now.chat.transcript;
        if (transcript.empty() && now.chat.can_send) transcript = "Say hello to your party.";
        else if (transcript.empty() && alone) transcript = "Chat opens when a friend joins.";
        text("chat_transcript", std::move(transcript));
        enable("chat_send", now.chat.can_send);
    }

    void browser(const lobby_snapshot::Snapshot& now) {
        const bool worlds = now.list.kind == lobby_snapshot::List::Kind::Worlds;
        text("list_status", now.list.status);
        for (size_t row = 0; row < page_size; ++row) {
            const auto n = std::to_string(row);
            const bool present = row < now.list.rows.size();
            for (const char* id : {"list_panel", "list_icon", "list_text", "list"}) show(id + n, present);
            if (!present) continue;
            const auto& entry = now.list.rows[row];
            const auto detail = entry.detail.empty() && worlds ? std::string("Saved world") : entry.detail;
            text("list_text" + n, detail.empty() ? entry.title : entry.title + "\n" + detail);
            text("list" + n, worlds ? "Choose" : "Join");
            enable("list" + n, entry.enabled);
        }
        show("new_world", worlds);
        enable("new_world", now.actions.new_world);
        const bool pages = now.list.previous || now.list.next;
        show("list_previous", pages);
        show("list_next", pages);
        enable("list_previous", now.list.previous && !now.list.pending);
        enable("list_next", now.list.next && !now.list.pending);
        enable("list_refresh", !now.list.pending);
    }

    // The one big button: the host starts, everyone else says when they are ready.
    void primary(const lobby_snapshot::Snapshot& now, bool session, long long elapsed) {
        const bool lobby = session && now.screen == lobby_snapshot::Screen::Lobby;
        const bool host = now.role == lobby_snapshot::Role::Host;
        const bool start = lobby && host && now.actions.start;
        const bool ready = lobby && !host && now.actions.ready;
        show("start", start);
        show("ready", ready);
        enable("start", start);
        enable("ready", ready);
        bool attention = false;
        if (start) {
            size_t others = 0;
            const auto count = ready_count(now, others);
            // The count names who is still missing, so a full party needs none.
            text("start", !others ? std::string("Start alone") : count == others ? std::string("Start together")
                : "Start anyway (" + std::to_string(count) + "/" + std::to_string(others) + " ready)");
            attention = others && count == others;
        }
        if (ready) {
            const auto* self = own(now);
            const bool done = self && self->ready;
            text("ready", done ? "Cancel ready" : "I'm ready");
            attention = !done;
        }
        show("glow", attention);
        if (attention) text("glow", sprite("glow_" + std::to_string(elapsed / 130 % 6)));
    }

    Widgets* widgets_ = nullptr;
    bool started_ = false;
    uint64_t handled_ = 0;
    std::vector<Cue> cues_;
    std::map<uint64_t, Clock::time_point> flashes_;
    std::string news_;
    Clock::time_point news_until_{}, progress_time_{};
    double progress_ = 0;
};

}  // namespace mt2mp::game::lobby_ui
