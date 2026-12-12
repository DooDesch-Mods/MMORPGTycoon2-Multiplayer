#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include <string>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace mt2mp::net {
using SidecarHandler = std::function<void(uint64_t sender, const uint8_t* data, uint32_t size)>;
// The connection to the launcher-owned relay. It authenticates the local slot, moves frames between the
// relay socket and its worker thread, and hands every received frame to the session handler; what the
// frames mean is the session's business (local_session.cpp).
class SidecarClient {
public:
    static SidecarClient& instance();
    bool init(uint64_t session_id, uint64_t peer_id, bool is_host);
    void shutdown();
    // Game-thread liveness mark; the worker reports a game thread that stops calling it.
    void tick();
    bool connected() const { return connected_.load(); }
    bool ready() const { return ready_.load(); }
    std::string failure_reason() const;
    bool send(uint8_t channel, const uint8_t* data, uint32_t size, uint64_t target = 0);
    // `handler` receives every data frame on the worker thread; `maintenance` runs on every worker pass.
    void register_session_handler(SidecarHandler handler, std::function<void()> maintenance);
    void request_disconnect(const std::string& reason);
private:
    SidecarClient() = default;
    ~SidecarClient() = default;
    bool connect_control_socket();
    void worker_loop();
    void poll_socket();
    void dispatch_frame(uint8_t type, uint8_t channel, const uint8_t* payload, uint32_t size);
    void close_socket();
    bool queue_packet(std::vector<uint8_t> packet, bool priority);
    uintptr_t sock_ = ~uintptr_t(0);
    bool winsock_ready_ = false;
    std::atomic<bool> connected_{false}, ready_{false}, running_{false};
    std::atomic<bool> disconnect_requested_{false}, failure_recorded_{false};
    std::atomic<int64_t> last_main_tick_ms_{0};
    std::thread worker_;
    std::mutex wait_mutex_;
    std::condition_variable wake_;
    mutable std::mutex failure_mutex_;
    std::string failure_reason_;
    std::mutex queue_mutex_, handler_mutex_;
    std::deque<std::vector<uint8_t>> priority_tx_, pending_tx_;
    size_t queued_tx_bytes_ = 0;
    uint64_t foreign_frames_ = 0;
    SidecarHandler session_handler_;
    std::function<void()> maintenance_;
    std::vector<uint8_t> rx_buffer_, tx_buffer_;
    size_t tx_offset_ = 0;
};
} // namespace mt2mp::net
