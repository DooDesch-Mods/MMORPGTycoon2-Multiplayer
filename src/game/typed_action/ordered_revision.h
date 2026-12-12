#pragma once
#include "tick_commands.h"
#include <cstdint>
namespace mt2mp::action_session::ordered_revision {
// The revision every peer agrees on in ordered mode is the simulation tick. While the queue
// consumes tick T (its commands and the original Go), world changes belong to T; between two
// ticks they belong to the last completed one. Zero means no tick has run yet or the queue is
// locked, so nothing may publish against it.
inline uint64_t agreed(const tick_commands::State& state) noexcept {
    if(state.locked||!state.next_tick)return 0;
    return state.consuming?state.next_tick:state.next_tick-1;
}
}
