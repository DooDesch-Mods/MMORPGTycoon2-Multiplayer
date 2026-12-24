#include "lobby_presentation.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::game::lobby_presentation;

unsigned checks = 0;
void require(bool value, const char* cause) { ++checks; if (!value) throw std::runtime_error(cause); }

Flow lobby_flow(bool host) {
    Flow flow;
    flow.host = host;
    flow.member = true;
    return flow;
}

void model_progress() {
    auto flow = lobby_flow(true);
    require(!lobby_progress(flow, false).preparing && !lobby_progress(flow, false).playing, "a lobby without a started world stays open");
    require(lobby_progress(flow, true).world_chosen && !lobby_progress(flow, true).preparing, "a chosen world does not close the lobby");
    flow.preparation = 11; flow.refreshing = true;
    require(!lobby_progress(flow, true).preparing, "a joining player does not close the lobby for the next one");
    flow.load_attempted = true;
    require(lobby_progress(flow, true).preparing, "a started world closes the lobby");
    flow = lobby_flow(true);
    for (int step = 1; step <= 13; ++step) {
        flow.preparation = step;
        require(lobby_progress(flow, false).preparing, "active preparation left the lobby open");
    }
    flow = lobby_flow(true); flow.load_attempted = flow.alone = flow.in_game = true;
    require(lobby_progress(flow, true).playing && lobby_progress(flow, true).session_ready, "a Host that plays alone accepts the first player");
    flow.preparation = 2;
    require(!lobby_progress(flow, true).session_ready, "not while its world is captured");
    flow = lobby_flow(true); flow.leaving = true;
    require(lobby_progress(flow, true).leaving, "leaving is passed on");
}

void host_phases() {
    auto flow = lobby_flow(true);
    const auto phase = [&](bool transitioning, bool selected, const char* transfer, bool creating = false) { return host_phase(flow, transitioning, selected, transfer, creating); };
    require(phase(false, false, "idle") == Phase::Choosing && phase(false, true, "idle") == Phase::Selected && phase(false, false, "idle", true) == Phase::Creating, "lobby phases");
    require(phase(true, false, "idle") == Phase::Loading && phase(true, false, "idle", true) == Phase::Loading, "a native world transition is loading");
    flow.preparation = 1;
    require(phase(false, true, "idle") == Phase::Loading, "selected save loads");
    flow.preparation = 13;
    require(phase(false, true, "idle") == Phase::Loading, "world the Host plays alone loads");
    flow.preparation = 6;
    require(phase(false, true, "awaiting_load") == Phase::ClientLoading && phase(false, true, "transferring") == Phase::Sending, "transfer phases");
    flow.preparation = 10;
    require(phase(true, true, "transferring") == Phase::Failed && phase(false, false, "idle", true) == Phase::Failed, "failure first");
    flow = lobby_flow(true); flow.preparation = 11; flow.refreshing = true;
    require(phase(false, true, "idle") == Phase::Selected && phase(false, false, "idle") == Phase::Choosing, "a joining player does not change the phase");
    flow = lobby_flow(true); flow.alone = true;
    require(phase(false, true, "idle") == Phase::Playing, "a Host that plays alone is playing");
    for (unsigned i = 0; i <= 10; ++i) { Phase value = Phase::Failed; require(parse_phase(std::to_string(i), value) && unsigned(value) == i, "published phase did not round-trip"); }
    for (const auto text : {"", "11", "-1", "010", "1x", " 1"}) { Phase value = Phase::Playing; require(!parse_phase(text, value) && value == Phase::Playing, "invalid phase changed the last confirmed state"); }
}

void screens() {
    Flow flow;
    require(screen(flow, Phase::Choosing) == Screen::Entry, "no lobby");
    flow.pending = true;
    require(screen(flow, Phase::Choosing) == Screen::Connecting, "admission");
    flow = lobby_flow(true);
    require(screen(flow, Phase::Choosing) == Screen::Lobby, "host lobby");
    flow.preparation = 11; flow.refreshing = true;
    require(screen(flow, Phase::Choosing) == Screen::Lobby, "a joining player keeps the lobby on screen");
    flow.load_attempted = true;
    require(screen(flow, Phase::Choosing) == Screen::Loading, "started");
    flow = lobby_flow(true); flow.load_attempted = flow.alone = flow.in_game = true;
    require(screen(flow, Phase::Playing) == Screen::Playing, "alone in the world");
    flow.preparation = 2;
    require(screen(flow, Phase::Preparing) == Screen::Loading, "the first player joins the running world");
    flow = lobby_flow(false);
    require(screen(flow, Phase::Choosing) == Screen::Lobby && screen(flow, Phase::Creating) == Screen::Lobby && screen(flow, Phase::Selected) == Screen::Lobby, "client waits in the lobby");
    for (auto phase : {Phase::Loading, Phase::Preparing, Phase::Sending, Phase::ClientLoading, Phase::Starting, Phase::Playing})
        require(screen(flow, phase) == Screen::Loading, "client follows the started world");
    flow.failed = true;
    require(screen(flow, Phase::Playing) == Screen::Failed, "failure first");
    flow.leaving = true;
    require(screen(flow, Phase::Playing) == Screen::Leaving, "leaving hides the failure");
}

void texts() {
    require(describe(false, Phase::Loading, "idle", {}).heading == "The host is loading the world", "client sees the Host load");
    auto view = describe(false, Phase::Sending, "transferring", {64, 128});
    require(view.heading == "Receiving the world" && view.percent == 50 && view.busy, "client counts received bytes");
    require(view.detail == "You load it next.", "an unknown speed promises no time");
    require(describe(false, Phase::Sending, "transferring", {38'000'000, 122'728'152, 4'150'000}).detail == "38 of 123 MB at 4.2 MB/s, about 25 s left", "amount, speed and time of a running transfer");
    require(describe(true, Phase::Sending, "transferring", {0, 122'728'152, 1'000'000}).detail == "0 of 123 MB at 1.0 MB/s, about 3 min left", "long transfers count minutes");
    require(describe(true, Phase::Sending, "transferring", {122'000'000, 122'728'152, 1'000'000}).detail == "Your friends load it next.", "the last seconds show what follows");
    view = describe(true, Phase::Sending, "transferring", {0, 128});
    require(view.heading == "Sending the world" && view.percent == 0, "Host counts confirmed bytes");
    require(describe(false, Phase::Sending, "transferring", {}).percent == -1, "unknown length has no percentage");
    require(describe(false, Phase::Sending, "awaiting_load", {128, 128}).heading == "Loading the world", "complete bytes are not a loaded world");
    require(describe(false, Phase::Playing, "idle", {}).heading == "Joining the running game", "joining a Host that already plays");
    require(describe(true, Phase::Preparing, "idle", {}, true).heading == "Updating the shared world", "a running world reloads for its members");
    require(describe(true, Phase::Sending, "transferring", {64, 128}, true).percent == 50, "a reload still shows the transfer");
    for (const auto phase : {"selected", "receiving_world", "waiting_for_seed", "waiting_for_verified_files", "loading_shared_world", "waiting_for_native_bootstrap", "waiting_for_matching_worlds", "preparing_membership"})
        for (const bool host : {true, false}) {
            const auto text = describe_startup(host, phase, {5, 10});
            require(!text.heading.empty() && !text.detail.empty() && text.busy, "startup phase without text");
        }
    require(describe_startup(false, "receiving_world", {5, 10}).percent == 50 && describe_startup(false, "loading_shared_world", {5, 10}).percent == -1, "only the transfer has a percentage");
    require(describe_startup(true, "waiting_for_verified_files", {10, 10}).heading == "Preparing the shared world", "after the transfer");
}

void member_status() {
    using mt2mp::game::lobby_snapshot::LoadPhase;
    for (const auto& status : {Status{}, Status{true, LoadPhase::None, -1}, Status{false, LoadPhase::Receiving, 0}, Status{false, LoadPhase::Receiving, 100}, Status{false, LoadPhase::Failed, -1}}) {
        Status parsed;
        require(parse_status(encode_status(status), parsed) && parsed == status, "status did not round-trip");
    }
    for (const auto text : {"", "1", "1:0:0", "2:0:0:-1", "1:2:0:-1", "1:0:5:-1", "1:0:0:101", "1:0:0:-2", "1:0:0:1:1", "1::0:1", "1:0:0:", "1:a:0:1", "1:-1:0:1", "1:0:0:99999999999"}) {
        Status status{true, LoadPhase::Loaded, 7};
        const auto before = status;
        require(!parse_status(text, status) && status == before, "foreign status accepted");
    }
    require(startup_status(false, false, "receiving_world", {5, 10}) == Status{false, LoadPhase::Receiving, 50}, "client receives");
    require(startup_status(true, false, "receiving_world", {5, 10}) == Status{}, "the Host sends, it does not receive");
    require(startup_status(false, false, "loading_shared_world", {10, 10}).phase == LoadPhase::Loading && startup_status(false, false, "running", {}).phase == LoadPhase::Loaded, "load and loaded");
    require(startup_status(false, true, "running", {}).phase == LoadPhase::Failed, "failed");
}

int main() {
    try {
        model_progress();
        host_phases();
        screens();
        texts();
        member_status();
        std::cout << checks << " lobby presentation cases passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
