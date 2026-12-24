#pragma once
#include "mt2mp/net/lobby.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// Creating and joining a Steam lobby are asynchronous calls Steam cannot cancel. Admission runs at most
// one of them for the player and keeps every call the player gave up on until Steam answers it, so a
// slow answer neither blocks the next Host or Join nor leaves the account in a lobby nobody shows.
namespace mt2mp::net::lobby {

// EChatRoomEnterResponse of LobbyEnter_t.
inline Refusal join_refusal(uint32_t response) {
    switch (response) {
    case 2: return Refusal::Gone;
    case 3: return Refusal::NotAllowed;
    case 4: return Refusal::Full;
    case 6: case 9: case 10: case 11: return Refusal::Blocked;
    case 7: return Refusal::Limited;
    case 15: return Refusal::RateLimited;
    default: return Refusal::Failed;
    }
}
// EResult of LobbyCreated_t.
inline Refusal create_refusal(uint32_t result) {
    switch (result) {
    case 3: return Refusal::Offline;
    case 15: return Refusal::Limited;
    case 25: return Refusal::RateLimited;
    default: return Refusal::Failed;
    }
}

struct CallAnswer {
    bool completed = false;     // Steam is done with the call
    bool delivered = false;     // and result and lobby carry its answer
    uint32_t result = 0;        // EResult or EChatRoomEnterResponse; 1 is success for both
    uint64_t lobby = 0;
};
class AdmissionPort {
public:
    virtual ~AdmissionPort() = default;
    // Both return the call handle, 0 when Steam refused to start the call.
    virtual uint64_t create(int limit, bool is_public) = 0;
    virtual uint64_t join(uint64_t lobby) = 0;
    virtual CallAnswer answer(uint64_t call, bool create) = 0;
    virtual void leave(uint64_t lobby) = 0;
};

class Admission {
public:
    using Done = std::function<void(bool ok, uint64_t lobby)>;
    // Steam answers within seconds; a call without an answer for this long has no lobby to clean up.
    static constexpr auto forget_after = std::chrono::minutes(5);

    Admission(AdmissionPort& port, LogSink log) : port_(port), log_(std::move(log)) {}

    void create(int limit, bool is_public, Done done, Clock::time_point now) {
        begin(true, 0, now, std::move(done), [&] { return port_.create(limit, is_public); });
    }
    void join(uint64_t lobby, Done done, Clock::time_point now) {
        begin(false, lobby, now, std::move(done), [&] { return port_.join(lobby); });
    }
    // The player gave up on the running call. Its callback never runs; its lobby is left when it arrives.
    void cancel(Clock::time_point now) {
        if (!pending_.call) return;
        log(LogLevel::Info, std::string(pending_.create ? "Lobby creation" : "Lobby join") + " given up; its late answer will be cleaned up");
        pending_.done = {};
        pending_.since = now;
        abandoned_.push_back(std::move(pending_));
        drop_pending();
    }
    bool pending() const { return pending_.call != 0; }
    size_t abandoned() const { return abandoned_.size(); }
    uint64_t lobby() const { return lobby_; }
    bool created() const { return created_; }
    Refusal refusal() const { return refusal_; }
    const std::string& error() const { return error_; }

    void leave() {
        if (!lobby_) return;
        port_.leave(lobby_);
        lobby_ = 0;
        created_ = false;
    }

    void poll(Clock::time_point now) {
        poll_abandoned(now);
        if (!pending_.call) return;
        const auto answer = port_.answer(pending_.call, pending_.create);
        if (!answer.completed) return;
        auto finished = std::move(pending_);
        const bool entered = answer.delivered && answer.result == 1 && answer.lobby && (finished.create || answer.lobby == finished.target);
        if (entered) {
            drop_pending(false);
            lobby_ = answer.lobby;
            created_ = finished.create;
            log(LogLevel::Info, std::string("Lobby ") + (finished.create ? "created: " : "joined: ") + std::to_string(lobby_));
        } else {
            drop_pending();
            refusal_ = !answer.delivered ? Refusal::Offline : finished.create ? create_refusal(answer.result) : join_refusal(answer.result);
            error_ = std::string(finished.create ? "Steam lobby creation failed" : "Steam lobby join failed") +
                (answer.delivered ? (finished.create ? " (result=" : " (response=") + std::to_string(answer.result) + ")" : std::string(" (Steam returned no answer)"));
            log(LogLevel::Error, error_);
        }
        if (finished.done) finished.done(entered, entered ? lobby_ : 0);
    }

private:
    struct Call {
        uint64_t call = 0, target = 0;
        bool create = false;
        Clock::time_point since{};
        Done done;
    };
    void log(LogLevel level, const std::string& text) const { if (log_) log_(level, text); }
    template <class Start>
    void begin(bool create, uint64_t target, Clock::time_point now, Done done, Start start) {
        refusal_ = Refusal::None;
        error_.clear();
        cancel(now);
        if (lobby_) return refuse(Refusal::Failed, "a lobby is still joined", done);
        const auto call = start();
        if (!call) return refuse(Refusal::Offline, "Steam started no lobby call", done);
        pending_ = {call, target, create, now, std::move(done)};
        log(LogLevel::Info, (create ? std::string("Creating a lobby") : "Joining lobby " + std::to_string(target)) + " call=" + std::to_string(call));
    }
    void refuse(Refusal refusal, const char* error, const Done& done) {
        refusal_ = refusal;
        error_ = error;
        log(LogLevel::Error, error_);
        if (done) done(false, 0);
    }
    // leave_target: an abandoned join already entered the lobby this call was meant for, and nobody keeps it.
    void drop_pending(bool leave_target = true) {
        if (leave_target && target_entered_) {
            log(LogLevel::Info, "Leaving lobby " + std::to_string(target_entered_) + " that an abandoned join had entered");
            port_.leave(target_entered_);
        }
        target_entered_ = 0;
        pending_ = {};
    }
    void poll_abandoned(Clock::time_point now) {
        std::erase_if(abandoned_, [&](const Call& call) {
            const auto answer = port_.answer(call.call, call.create);
            if (!answer.completed) {
                if (now - call.since <= forget_after) return false;
                log(LogLevel::Warn, "Abandoned lobby call=" + std::to_string(call.call) + " got no answer from Steam; forgotten");
                return true;
            }
            if (!answer.delivered || answer.result != 1 || !answer.lobby) {
                log(LogLevel::Info, "Abandoned lobby call=" + std::to_string(call.call) + " ended without a lobby");
            } else if (answer.lobby == lobby_) {
                log(LogLevel::Info, "Abandoned join answered for the current lobby; nothing to clean up");
            } else if (pending_.call && !pending_.create && answer.lobby == pending_.target) {
                target_entered_ = answer.lobby;
                log(LogLevel::Info, "Abandoned join answered for the lobby that is being joined again");
            } else {
                port_.leave(answer.lobby);
                log(LogLevel::Info, "Abandoned lobby " + std::to_string(answer.lobby) + " left again");
            }
            return true;
        });
    }

    AdmissionPort& port_;
    LogSink log_;
    Call pending_;
    std::vector<Call> abandoned_;
    uint64_t lobby_ = 0, target_entered_ = 0;
    bool created_ = false;
    Refusal refusal_ = Refusal::None;
    std::string error_;
};

// Steam's view of the joined lobby. A single empty reading happens while Steam reconnects or hands the
// ownership over, so the last complete reading stands until readings stayed incomplete for lost_after.
class Watch {
public:
    static constexpr auto lost_after = std::chrono::seconds(15);
    void enter(uint64_t self) { *this = {}; self_ = self; active_ = true; }
    void clear() { *this = {}; }
    // Returns true in the call that finds the lobby lost.
    bool observe(uint64_t owner, std::vector<uint64_t> members, Clock::time_point now) {
        if (!active_ || lost_) return false;
        const auto has = [&](uint64_t id) { return std::find(members.begin(), members.end(), id) != members.end(); };
        if (owner && has(owner) && (!self_ || has(self_))) {
            owner_ = owner;
            members_ = std::move(members);
            incomplete_ = false;
            return false;
        }
        if (!incomplete_) { incomplete_ = true; since_ = now; return false; }
        if (now - since_ <= lost_after) return false;
        lost_ = true;
        return true;
    }
    uint64_t owner() const { return owner_; }
    const std::vector<uint64_t>& members() const { return members_; }
    bool lost() const { return lost_; }

private:
    uint64_t self_ = 0, owner_ = 0;
    std::vector<uint64_t> members_;
    bool active_ = false, incomplete_ = false, lost_ = false;
    Clock::time_point since_{};
};

}  // namespace mt2mp::net::lobby
