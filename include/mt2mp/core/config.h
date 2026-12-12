#pragma once

#include <string>
#include <cstdint>

namespace mt2mp {

// Version
extern const char* const MOD_VERSION;
constexpr const char* MOD_NAME = "MT2_Multiplayer";

// Network
constexpr int NET_CHANNEL_RELIABLE = 0;
constexpr int NET_CHANNEL_UNRELIABLE = 1;
constexpr int CURSOR_UPDATE_HZ = 30;
constexpr int TIME_SYNC_INTERVAL_SEC = 5;
constexpr int DESYNC_CHECK_INTERVAL_SEC = 60;
constexpr int SAVE_CHUNK_SIZE = 64 * 1024; // 64 KB
constexpr int HEARTBEAT_INTERVAL_MS = 2000;
constexpr int HEARTBEAT_TIMEOUT_MS = 10000;

// Region locking
constexpr int REGION_LOCK_TIMEOUT_SEC = 30;

// Paths (populated at runtime)
struct Config {
    std::string game_dir;
    std::string user_data_dir;
    std::string log_file;
    std::string original_steam_dll;
    bool is_host = false;
    bool local_test = false;
    bool installed_profile_verified = false;
    bool framework_profile_verified = false;
    std::string framework_profile_directory;
    bool diagnostic_mailbox_enabled = false;
    // The lab gate decision of framework_profile::configure, logged by log_lab_access() once the
    // log file is open; configure runs before Logger::init.
    std::string lab_access_line;
    std::string runtime_root;
    std::string run_id;
    uint64_t peer_id = 0;
    uint64_t session_id = 0;
    std::string session_token;

    // Sidecar relay
    bool relay_enabled = true;
    std::string relay_host = "127.0.0.1";
    uint16_t relay_port = 47010;
    uint16_t sidecar_control_port = 47001;

    static Config& instance();
private:
    Config() = default;
};

namespace lab {
// The one gate for every test hook: diagnostic mailbox, probe and fixture operations, lab evidence,
// pointer input and lab window setup. Only the launcher test profile opens it (lab_access.h).
// Config::local_test only selects the loopback transport and never stands in for this gate.
inline bool unlocked() { return Config::instance().diagnostic_mailbox_enabled; }
}

// Writes Config::lab_access_line to the log at info level. Call it right after Logger::init, on every
// profile, so the log shows whether the lab hooks are open or closed.
void log_lab_access();

} // namespace mt2mp
