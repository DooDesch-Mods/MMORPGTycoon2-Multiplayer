#pragma once
#include "mt2mp/net/lobby.h"
#include <map>

namespace mt2mp::net {

// The relay has one lobby, so a join names this id, the backend ignores it and every admission reports it.
inline constexpr uint64_t relay_lobby_id = 1;

// What the local relay lobby needs from the launcher-owned peer connection. It offers no session or
// membership generation on purpose: that number starts at 0 and changes with membership, so it cannot
// name the lobby.
class LocalRelay {
public:
    virtual ~LocalRelay() = default;
    virtual bool connected() const = 0;
    // 1 is the Host, 2 through 4 are Clients; 0 while the launcher has not assigned a peer.
    virtual uint64_t peer() const = 0;
    virtual uint8_t peer_mask() const = 0;
    // Joins the local lobby on the relay.
    virtual bool join(std::string& error) = 0;
};

// The local relay lobby behind lobby::Lobby. The launcher decides who is Host, so create() is refused for a
// Client and join() for the Host. Admission completes at once. The relay carries no lobby metadata between
// processes: the Host keeps what it publishes in memory and a Client reads nothing, so the model runs with
// its build check off here (the launcher starts every peer from one build).
class LocalLobbyBackend final : public lobby::Backend {
public:
    explicit LocalLobbyBackend(LocalRelay& relay) : relay_(relay) {}

    void create(int, bool, Done done) override { admit(true, std::move(done)); }
    void join(uint64_t, Done done) override { admit(false, std::move(done)); }
    void leave() override { joined_ = false; }
    bool in_lobby() const override { return joined_ && relay_.connected(); }
    uint64_t lobby_id() const override { return joined_ ? relay_lobby_id : 0; }
    uint64_t owner() const override { return joined_ ? 1 : 0; }
    std::vector<uint64_t> members() const override {
        std::vector<uint64_t> out;
        if (!joined_) return out;
        for (uint64_t peer = 1; peer <= lobby::max_members; ++peer)
            if (relay_.peer_mask() & (1u << (peer - 1))) out.push_back(peer);
        return out;
    }
    std::string data(const char* key) const override {
        const auto found = published_.find(key);
        return found == published_.end() ? std::string() : found->second;
    }
    bool publish(const char* key, const std::string& value, std::string& error) override {
        if (!in_lobby()) { error = "local lobby is not joined"; return false; }
        published_[key] = value;
        return true;
    }
    bool set_joinable(bool, std::string& error) override {
        if (!in_lobby()) { error = "local lobby is not joined"; return false; }
        return true;
    }
    // The relay's own cause for the last refused admission.
    std::string admission_error() const override { return last_error_; }
    lobby::Refusal refusal() const override { return last_error_.empty() ? lobby::Refusal::None : lobby::Refusal::Failed; }

private:
    void admit(bool as_host, Done done) {
        last_error_.clear();
        published_.clear();
        const auto peer = relay_.peer();
        if (!relay_.connected() || peer < 1 || peer > lobby::max_members) {
            last_error_ = "local lobby admission awaits confirmed launcher peer membership";
        } else if (as_host != (peer == 1)) {
            last_error_ = "local lobby action differs from launcher-owned Host/Client role";
        } else if (!relay_.join(last_error_)) {
            if (last_error_.empty()) last_error_ = "local relay refused the lobby";
        } else {
            joined_ = true;
            done(true, relay_lobby_id);
            return;
        }
        joined_ = false;
        done(false, 0);
    }

    LocalRelay& relay_;
    bool joined_ = false;
    std::string last_error_;
    std::map<std::string, std::string> published_;
};

}  // namespace mt2mp::net
