#include "mt2mp/net/lobby_admission.h"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mt2mp::net::lobby;

unsigned checks = 0;
void require(bool value, const char* cause) { ++checks; if (!value) throw std::runtime_error(std::string(cause) + " (check " + std::to_string(checks) + ")"); }

// Steam: every call gets an answer when the test says so.
struct Steam final : AdmissionPort {
    uint64_t next = 100;
    bool refuse = false;
    std::map<uint64_t, CallAnswer> answers;
    std::vector<uint64_t> left;
    uint64_t start() { return refuse ? 0 : ++next; }
    uint64_t create(int, bool) override { return start(); }
    uint64_t join(uint64_t) override { return start(); }
    CallAnswer answer(uint64_t call, bool) override { const auto found = answers.find(call); return found == answers.end() ? CallAnswer{} : found->second; }
    void leave(uint64_t lobby) override { left.push_back(lobby); }
};
struct Harness {
    Steam steam;
    std::vector<std::string> log;
    Admission admission{steam, [this](LogLevel, const std::string& text) { log.push_back(text); }};
    Clock::time_point now{std::chrono::seconds(1000)};
    unsigned done = 0;
    bool ok = false;
    uint64_t id = 0;
    Admission::Done callback() { return [this](bool result, uint64_t lobby) { ++done; ok = result; id = lobby; }; }
    void answer(uint64_t call, uint32_t result, uint64_t lobby, bool delivered = true) { steam.answers[call] = {true, delivered, result, lobby}; }
};

void results() {
    Harness h;
    h.admission.create(4, false, h.callback(), h.now);
    require(h.admission.pending() && !h.done, "a create waits for Steam");
    h.admission.poll(h.now);
    require(h.admission.pending() && !h.done, "no answer yet");
    h.answer(101, 1, 7);
    h.admission.poll(h.now);
    require(h.done == 1 && h.ok && h.id == 7 && h.admission.lobby() == 7 && h.admission.created(), "the created lobby is the current one");
    h.admission.join(9, h.callback(), h.now);
    require(h.done == 2 && !h.ok && h.admission.lobby() == 7, "a second lobby needs a leave first");
    h.admission.leave();
    require(h.steam.left == std::vector<uint64_t>{7} && !h.admission.lobby() && !h.admission.created(), "leave reaches Steam once");
    h.admission.leave();
    require(h.steam.left.size() == 1, "nothing left to leave");

    h.admission.join(9, h.callback(), h.now);
    h.answer(102, 4, 9);
    h.admission.poll(h.now);
    require(h.done == 3 && !h.ok && h.admission.refusal() == Refusal::Full && !h.admission.error().empty(), "a full lobby is named");
    h.admission.join(9, h.callback(), h.now);
    require(h.admission.refusal() == Refusal::None && h.admission.error().empty(), "a new call clears the last reason");
    h.answer(103, 0, 0, false);
    h.admission.poll(h.now);
    require(h.done == 4 && h.admission.refusal() == Refusal::Offline, "an answer Steam could not deliver");
    h.steam.refuse = true;
    h.admission.create(4, true, h.callback(), h.now);
    require(h.done == 5 && !h.ok && !h.admission.pending() && h.admission.refusal() == Refusal::Offline, "a call Steam does not start");

    for (const auto& [code, refusal] : std::map<uint32_t, Refusal>{{2, Refusal::Gone}, {3, Refusal::NotAllowed}, {4, Refusal::Full}, {5, Refusal::Failed},
            {6, Refusal::Blocked}, {7, Refusal::Limited}, {10, Refusal::Blocked}, {15, Refusal::RateLimited}, {99, Refusal::Failed}})
        require(join_refusal(code) == refusal, "enter response mapping");
    require(create_refusal(3) == Refusal::Offline && create_refusal(15) == Refusal::Limited && create_refusal(25) == Refusal::RateLimited && create_refusal(2) == Refusal::Failed, "create result mapping");
}

void abandoned_calls() {
    Harness h;
    h.admission.join(9, h.callback(), h.now);
    h.admission.cancel(h.now);
    require(!h.admission.pending() && h.admission.abandoned() == 1, "a cancelled join waits for its answer");
    h.admission.create(4, false, h.callback(), h.now);
    require(h.admission.pending() && !h.done, "the next call starts at once");
    h.answer(101, 1, 9);
    h.admission.poll(h.now);
    require(h.steam.left == std::vector<uint64_t>{9} && !h.done && !h.admission.abandoned(), "the late lobby is left without a callback");
    h.answer(102, 1, 20);
    h.admission.poll(h.now);
    require(h.done == 1 && h.id == 20 && h.admission.lobby() == 20, "the running call is not disturbed");
}

void same_lobby_again() {
    Harness h;
    h.admission.join(9, h.callback(), h.now);
    h.admission.cancel(h.now);
    h.admission.join(9, h.callback(), h.now);
    h.answer(101, 1, 9);
    h.admission.poll(h.now);
    require(h.steam.left.empty() && h.admission.pending(), "the late answer of the same lobby does not leave it");
    h.answer(102, 1, 9);
    h.admission.poll(h.now);
    require(h.ok && h.admission.lobby() == 9 && h.steam.left.empty(), "the second join owns the lobby");
    h.admission.leave();

    Harness given_up;
    given_up.admission.join(9, given_up.callback(), given_up.now);
    given_up.admission.cancel(given_up.now);
    given_up.admission.join(9, given_up.callback(), given_up.now);
    given_up.answer(101, 1, 9);
    given_up.admission.poll(given_up.now);
    given_up.admission.cancel(given_up.now);
    require(given_up.steam.left == std::vector<uint64_t>{9}, "giving up twice leaves the entered lobby");
}

void forgotten_call() {
    Harness h;
    h.admission.create(4, false, h.callback(), h.now);
    h.admission.cancel(h.now);
    h.now += Admission::forget_after;
    h.admission.poll(h.now);
    require(h.admission.abandoned() == 1, "kept inside the limit");
    h.now += std::chrono::seconds(1);
    h.admission.poll(h.now);
    require(!h.admission.abandoned(), "a call Steam never answers is forgotten");
}

void watch() {
    Clock::time_point now{std::chrono::seconds(10)};
    Watch watch;
    require(!watch.observe(1, {1, 2}, now) && watch.members().empty(), "inactive without a lobby");
    watch.enter(2);
    require(!watch.observe(1, {1, 2}, now) && watch.owner() == 1 && watch.members().size() == 2, "complete view");
    require(!watch.observe(0, {}, now) && watch.owner() == 1 && watch.members().size() == 2, "one empty view changes nothing");
    now += Watch::lost_after;
    require(!watch.observe(0, {}, now) && !watch.lost(), "inside the limit");
    require(!watch.observe(1, {1, 2, 3}, now) && watch.members().size() == 3, "recovered");
    require(!watch.observe(1, {1, 3}, now), "a view without the own player is incomplete");
    now += Watch::lost_after + std::chrono::seconds(1);
    require(watch.observe(1, {1, 3}, now) && watch.lost(), "lost after the limit");
    require(!watch.observe(1, {1, 3}, now), "reported once");
    watch.clear();
    require(!watch.lost() && !watch.owner(), "clear");
}

int main() {
    try {
        results();
        abandoned_calls();
        same_lobby_again();
        forgotten_call();
        watch();
    } catch (const std::exception& cause) {
        std::cerr << "net lobby admission failed: " << cause.what() << "\n";
        return 1;
    }
    std::cout << checks << " net lobby admission cases passed\n";
    return 0;
}
