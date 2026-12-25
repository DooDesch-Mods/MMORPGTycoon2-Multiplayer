#pragma once

#include "mt2mp/net/chat_core.h"
#include <mutex>

namespace mt2mp::net::chat {

struct Snapshot {
    bool connected = false;
    uint64_t session = 0;
    uint8_t local_peer = 0;
    std::vector<Entry> entries;
    uint64_t conversation = 0;
    bool retired = false;
};

class Runtime {
public:
    static Runtime& instance();
    bool initialize(std::string& error);
    // Native lobby owner calls this on confirmed admission and before wire retirement.
    // Mode changes preserve admission; repeated identical calls do not start a new conversation.
    void set_lobby_admitted(bool admitted);
    // Lobby and title: also prepares the session, so the Host's metadata is published before a world exists.
    void tick();
    // Loading or running world: its step service pumps the session, only the chat's own messages remain.
    void serve();
    bool submit(const std::string& text, std::string& error, uint64_t* sequence = nullptr);
    Snapshot snapshot() const;

private:
    Runtime() = default;
    void receive(uint64_t sender, const uint8_t* bytes, uint32_t size);
    void exchange(bool connected);
    mutable std::mutex mutex_;
    Core core_;
    bool initialized_ = false;
    uint64_t session_ = 0;
    uint8_t local_ = 0;
    bool admitted_ = false;
    uint64_t admission_ = 0;
};

} // namespace mt2mp::net::chat
