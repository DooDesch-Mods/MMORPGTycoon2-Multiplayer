#include "family.h"
#include "runtime.h"
#include "../runtime.h"

namespace mt2mp::game::families::prices {
namespace {
void (*const pumps[])(){tick};
}
const Native& native() {
    static const Native value{
        .family = &family,
        .status_key = "ui_price",
        .timing = live_host_state::apply_timing::Part::TypedUiPrice,
        .enable = enable,
        .pumps = pumps,
        .tick = tick,
        .perform = perform,
        .observe = observe,
        .retire = retire,
        .world_rows = true,
        .status = status,
        .pending_ui = pending_ui,
    };
    return value;
}
}
