#pragma once

#include <cstdint>
#include <string>

namespace mt2mp::net {

class SteamNetworking {
public:
    static SteamNetworking& instance();

    bool init();
    void shutdown();

    std::string get_persona_name(uint64_t steam_id);

    // Get local Steam ID
    uint64_t local_steam_id() const;

private:
    SteamNetworking() = default;
    bool initialized_ = false;
};

} // namespace mt2mp::net
