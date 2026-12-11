#pragma once
#include <atomic>

namespace mt2mp::plugin_stop {
// Set once when the Framework sends "stop" (game quit). Native continuations and
// transports check it so no Multiplayer work starts after the quit request.
inline std::atomic<bool> requested{false};
inline bool active() noexcept { return requested.load(std::memory_order_acquire); }
inline void request() noexcept { requested.store(true, std::memory_order_release); }
}
