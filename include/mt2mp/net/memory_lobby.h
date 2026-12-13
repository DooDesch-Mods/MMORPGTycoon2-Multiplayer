#pragma once
#include "mt2mp/net/lobby.h"
#include <map>
#include <memory>
#include <set>

// In-process lobby directory for unit tests. Every MemoryBackend is one player's view of the same
// directory, like one Steam account. Create and join complete after `latency` polls, so the
// Admitting state and its cancellation can be tested; leave() cancels a pending admission the way
// SteamMatchmaking does.
namespace mt2mp::net::lobby {

struct MemoryDirectory {
    struct Entry {
        uint64_t owner = 0;
        std::vector<uint64_t> members;
        std::map<std::string, std::string> data;
        bool joinable = true;
        int limit = max_members;
    };
    std::map<uint64_t, Entry> lobbies;
    uint64_t next_id = 1000;
    unsigned latency = 0;
    bool fail_create = false, fail_join = false, fail_publish = false, stall = false;
    std::set<std::string> fail_keys;

    // A player disappears from every lobby (crashed process); the oldest remaining member becomes owner.
    void drop(uint64_t user) {
        for (auto& [id, entry] : lobbies) {
            std::erase(entry.members, user);
            if (entry.owner == user && !entry.members.empty()) entry.owner = entry.members.front();
        }
        std::erase_if(lobbies, [](const auto& item) { return item.second.members.empty(); });
    }
};

class MemoryBackend final : public Backend {
public:
    MemoryBackend(MemoryDirectory& directory, uint64_t user) : directory_(directory), user_(user) {}

    void create(int limit, bool, Done done) override {
        // Like SteamMatchmaking, one admission at a time: a second request is refused and the first stays pending.
        if (pending_.kind != Pending::None) { admission_error_ = "a lobby admission is already pending"; if (done) done(false, 0); return; }
        admission_error_.clear();
        pending_ = {Pending::Create, 0, limit, std::move(done), directory_.latency};
        ++creates;
        if (!directory_.latency && !directory_.stall) complete();
    }
    void join(uint64_t id, Done done) override {
        if (pending_.kind != Pending::None) { admission_error_ = "a lobby admission is already pending"; if (done) done(false, 0); return; }
        admission_error_.clear();
        pending_ = {Pending::Join, id, 0, std::move(done), directory_.latency};
        ++joins;
        if (!directory_.latency && !directory_.stall) complete();
    }
    void leave() override {
        ++leaves;
        if (pending_.kind != Pending::None) cancelled_ = true;
        if (!lobby_) return;
        auto found = directory_.lobbies.find(lobby_);
        if (found != directory_.lobbies.end()) {
            auto& entry = found->second;
            std::erase(entry.members, user_);
            if (entry.owner == user_ && !entry.members.empty()) entry.owner = entry.members.front();
            if (entry.members.empty()) directory_.lobbies.erase(found);
        }
        lobby_ = 0;
    }
    // Steam completes admissions from its poll; the test calls it once per tick.
    void poll() {
        if (pending_.kind == Pending::None || directory_.stall) return;
        if (pending_.wait) { --pending_.wait; return; }
        complete();
    }
    bool in_lobby() const override { return lobby_ != 0 && directory_.lobbies.contains(lobby_); }
    uint64_t lobby_id() const override { return lobby_; }
    uint64_t owner() const override { const auto* entry = current(); return entry ? entry->owner : 0; }
    std::vector<uint64_t> members() const override { const auto* entry = current(); return entry ? entry->members : std::vector<uint64_t>{}; }
    std::string data(const char* key) const override {
        const auto* entry = current();
        if (!entry) return {};
        const auto found = entry->data.find(key);
        return found == entry->data.end() ? std::string{} : found->second;
    }
    bool publish(const char* key, const std::string& value, std::string& error) override {
        auto* entry = current();
        if (!entry || entry->owner != user_ || directory_.fail_publish || directory_.fail_keys.contains(key)) {
            error = std::string("Steam Host metadata setter rejected key=") + key;
            return false;
        }
        entry->data[key] = value;
        published.push_back(std::string(key) + "=" + value);
        return true;
    }
    bool set_joinable(bool value, std::string& error) override {
        auto* entry = current();
        if (!entry || entry->owner != user_ || directory_.fail_publish) {
            error = "Steam Host SetLobbyJoinable rejected";
            return false;
        }
        entry->joinable = value;
        published.push_back(std::string("joinable=") + (value ? "1" : "0"));
        return true;
    }
    std::string admission_error() const override { return admission_error_; }

    unsigned creates = 0, joins = 0, leaves = 0;
    std::vector<std::string> published;
    bool joinable() const { const auto* entry = current(); return entry && entry->joinable; }

private:
    struct Pending {
        enum Kind { None, Create, Join } kind = None;
        uint64_t id = 0;
        int limit = 0;
        Done done;
        unsigned wait = 0;
    };
    MemoryDirectory::Entry* current() { const auto found = directory_.lobbies.find(lobby_); return found == directory_.lobbies.end() ? nullptr : &found->second; }
    const MemoryDirectory::Entry* current() const { const auto found = directory_.lobbies.find(lobby_); return found == directory_.lobbies.end() ? nullptr : &found->second; }

    void complete() {
        auto pending = std::move(pending_);
        pending_ = {};
        const bool cancelled = cancelled_;
        cancelled_ = false;
        uint64_t id = 0;
        if (pending.kind == Pending::Create && !directory_.fail_create) {
            id = directory_.next_id++;
            auto& entry = directory_.lobbies[id];
            entry.owner = user_;
            entry.members = {user_};
            entry.limit = pending.limit;
            entry.data["created_by_test"] = "1";
        } else if (pending.kind == Pending::Join && !directory_.fail_join) {
            const auto found = directory_.lobbies.find(pending.id);
            if (found != directory_.lobbies.end() && found->second.joinable && int(found->second.members.size()) < found->second.limit) {
                found->second.members.push_back(user_);
                id = pending.id;
            }
        }
        if (!id) admission_error_ = pending.kind == Pending::Create ? "the lobby could not be created" : "the lobby is gone, closed or full";
        if (id && cancelled) {
            // A cancelled admission that still completed leaves the lobby again and reports failure.
            lobby_ = id;
            leave();
            id = 0;
            admission_error_ = "the admission was cancelled";
        }
        lobby_ = id;
        if (pending.done) pending.done(id != 0, id);
    }

    MemoryDirectory& directory_;
    uint64_t user_;
    uint64_t lobby_ = 0;
    Pending pending_;
    bool cancelled_ = false;
    std::string admission_error_;
};

}  // namespace mt2mp::net::lobby
