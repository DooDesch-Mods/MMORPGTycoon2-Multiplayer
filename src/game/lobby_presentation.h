#pragma once
#include "lobby_snapshot.h"
#include "mt2mp/net/lobby.h"
#include <cstdint>
#include <string>
#include <string_view>

// Turns what the world preparation, the transfer and the ordered startup report into the lobby's screen,
// its loading texts and the status every member shows.
namespace mt2mp::game::lobby_presentation {
using lobby_snapshot::LoadPhase;
using lobby_snapshot::Screen;
using lobby_snapshot::Transfer;

// One frame of the flow before the shared world owns the update loop.
struct Flow {
    bool host = false, member = false, pending = false, leaving = false, failed = false, in_game = false;
    bool load_attempted = false;  // the Host started a world for this lobby
    bool refreshing = false;      // the wire admits or retires a member
    bool alone = false;           // the Host plays its world and waits for the first other player
    bool playing = false;
    int preparation = 0;          // lobby_prepare step; 0 is idle
};
// A member that joins or leaves before a world was started refreshes the wire only; the lobby stays open.
inline bool lobby_refresh(const Flow& flow) { return flow.refreshing && !flow.load_attempted && !flow.in_game; }

// What the lobby model needs from the flow. Only a started world closes an otherwise open lobby.
inline net::lobby::Progress lobby_progress(const Flow& flow, bool world_chosen) {
    net::lobby::Progress progress;
    const bool settled = flow.preparation == 0 && !flow.refreshing;
    progress.playing = flow.playing || (flow.alone && settled);
    // A Host that plays alone accepts the next player; the running world is shared with them on arrival.
    progress.session_ready = flow.alone && settled;
    progress.preparing = flow.load_attempted || (flow.preparation != 0 && !lobby_refresh(flow));
    progress.leaving = flow.leaving;
    progress.world_chosen = world_chosen;
    return progress;
}

enum class Phase : uint8_t { Choosing, Selected, Loading, Preparing, Sending, ClientLoading, Starting, Playing, Leaving, Failed, Creating };
inline bool parse_phase(std::string_view value, Phase& phase) {
    if (value.size() == 1 && value[0] >= '0' && value[0] <= '9') { phase = Phase(value[0] - '0'); return true; }
    if (value == "10") { phase = Phase::Creating; return true; }
    return false;
}
// The Host's phase as every other member sees it.
inline Phase host_phase(const Flow& flow, bool transitioning, bool selected, std::string_view transfer, bool creating) {
    if (flow.preparation == 10) return Phase::Failed;
    if (flow.leaving || flow.preparation == 12) return Phase::Leaving;
    if (flow.playing || flow.preparation == 9) return Phase::Playing;
    if (lobby_refresh(flow)) return creating ? Phase::Creating : selected ? Phase::Selected : Phase::Choosing;
    if (transfer == "awaiting_load") return Phase::ClientLoading;
    if (transfer == "transferring" || transfer == "awaiting_receivers" || transfer == "awaiting_verification") return Phase::Sending;
    if (flow.preparation == 8 || flow.preparation == 7) return Phase::Starting;
    if (flow.preparation == 1 || flow.preparation == 4 || flow.preparation == 13 || transitioning) return Phase::Loading;
    if (flow.preparation != 0) return Phase::Preparing;
    if (flow.alone) return Phase::Playing;
    if (creating) return Phase::Creating;
    return selected ? Phase::Selected : Phase::Choosing;
}

inline Screen screen(const Flow& flow, Phase remote) {
    if (flow.leaving) return Screen::Leaving;
    if (flow.failed) return Screen::Failed;
    if (flow.pending) return Screen::Connecting;
    if (!flow.member) return Screen::Entry;
    if (flow.preparation != 0 && !lobby_refresh(flow)) return flow.playing ? Screen::Playing : Screen::Loading;
    if (flow.playing || flow.alone) return Screen::Playing;
    if (flow.host) return flow.load_attempted ? Screen::Loading : Screen::Lobby;
    switch (remote) {
    case Phase::Loading:
    case Phase::Preparing:
    case Phase::Sending:
    case Phase::ClientLoading:
    case Phase::Starting:
    case Phase::Playing: return Screen::Loading;
    default: return Screen::Lobby;
    }
}

struct Bytes { uint64_t done = 0, total = 0, per_second = 0; };
inline int percent(const Bytes& bytes) {
    if (!bytes.total) return -1;
    return bytes.done >= bytes.total ? 100 : int(bytes.done * 100 / bytes.total);
}
inline std::string megabytes(uint64_t bytes, bool tenths) {
    const auto scaled = tenths ? (bytes + 50'000) / 100'000 : (bytes + 500'000) / 1'000'000;
    return tenths ? std::to_string(scaled / 10) + "." + std::to_string(scaled % 10) : std::to_string(scaled);
}
// Amount, speed and remaining time; empty while the speed is unknown and for the last seconds.
inline std::string remaining(const Bytes& bytes) {
    if (!bytes.per_second || bytes.done >= bytes.total) return {};
    const auto seconds = (bytes.total - bytes.done) / bytes.per_second;
    if (seconds < 3) return {};
    // Steps of 5 seconds keep the text from changing every frame.
    const auto left = seconds < 55 ? std::to_string((seconds + 5) / 5 * 5) + " s" : std::to_string((seconds + 59) / 60) + " min";
    return megabytes(bytes.done, false) + " of " + megabytes(bytes.total, false) + " MB at " + megabytes(bytes.per_second, true) + " MB/s, about " + left + " left";
}
inline Transfer moving(bool host, const Bytes& bytes) {
    auto detail = remaining(bytes);
    if (detail.empty()) detail = host ? "Your friends load it next." : "You load it next.";
    return {host ? "Sending the world" : "Receiving the world", std::move(detail), percent(bytes), true};
}

// Loading texts before the shared world owns the update loop. bytes counts what the receivers confirmed on
// the Host and what arrived on a Client.
// A running world reloads for its members when a player joins or leaves.
inline Transfer describe(bool host, Phase phase, std::string_view transfer, const Bytes& bytes, bool reloading = false) {
    if (transfer == "transferring" && bytes.total) return moving(host, bytes);
    if (reloading) return {"Updating the shared world", "The game continues in a moment.", -1, true};
    if (transfer == "awaiting_load" && !host) return {"Loading the world", "You start together.", -1, true};
    switch (phase) {
    case Phase::Loading: return {host ? "Loading your world" : "The host is loading the world", host ? "Your friends join automatically." : "You join automatically.", -1, true};
    case Phase::Sending: return moving(host, {});
    case Phase::ClientLoading: return {host ? "Your friends are loading the world" : "Loading the world", "You start together.", -1, true};
    case Phase::Starting: return {"Starting together", "Almost there.", -1, true};
    case Phase::Playing: return {host ? "Adding a player" : "Joining the running game", host ? "The game continues in a moment." : "The host pauses for a moment.", -1, true};
    default: return {"Preparing the shared world", host ? "Your friends join automatically." : "You join automatically.", -1, true};
    }
}

// The same for the startup phases of the shared world and for a player who joins it while it runs.
inline Transfer describe_startup(bool host, std::string_view phase, const Bytes& bytes) {
    const bool open = bytes.total && bytes.done < bytes.total;
    if (phase == "preparing_membership") return {"Adding a player", "The game continues in a moment.", open ? percent(bytes) : -1, true};
    if (phase == "waiting_for_matching_worlds") return {"Checking the world", "Every player needs the same world.", -1, true};
    if (phase == "loading_shared_world" || phase == "waiting_for_native_bootstrap") return {"Loading the world", "You start together.", -1, true};
    if (open || phase == "receiving_world") return moving(host, open ? bytes : Bytes{});
    return {"Preparing the shared world", "You start together.", -1, true};
}

// What one member shows on its player card.
struct Status {
    bool ready = false;
    LoadPhase phase = LoadPhase::None;
    int percent = -1;
    bool operator==(const Status&) const = default;
};
inline Status startup_status(bool host, bool failed, std::string_view phase, const Bytes& bytes) {
    if (failed) return {false, LoadPhase::Failed, -1};
    if (phase == "loading_shared_world" || phase == "waiting_for_native_bootstrap") return {false, LoadPhase::Loading, -1};
    if (phase == "waiting_for_matching_worlds" || phase == "running") return {false, LoadPhase::Loaded, -1};
    if (!host && bytes.total && bytes.done < bytes.total) return {false, LoadPhase::Receiving, percent(bytes)};
    return {};
}
// Member data travels as text and comes from another process.
inline std::string encode_status(const Status& status) {
    return "1:" + std::to_string(int(status.ready)) + ":" + std::to_string(int(status.phase)) + ":" + std::to_string(status.percent);
}
inline bool parse_status(std::string_view text, Status& out) {
    int values[4]{};
    for (int index = 0; index < 4; ++index) {
        const auto end = index < 3 ? text.find(':') : text.size();
        if (end == std::string_view::npos) return false;
        const auto part = text.substr(0, end);
        text.remove_prefix(index < 3 ? end + 1 : end);
        if (part == "-1" && index == 3) { values[index] = -1; continue; }
        if (part.empty() || part.size() > 3) return false;
        for (const char digit : part) {
            if (digit < '0' || digit > '9') return false;
            values[index] = values[index] * 10 + (digit - '0');
        }
    }
    if (values[0] != 1 || values[1] > 1 || values[2] > int(LoadPhase::Failed) || values[3] > 100) return false;
    out = {values[1] == 1, LoadPhase(values[2]), values[3]};
    return true;
}

}  // namespace mt2mp::game::lobby_presentation
