#include "family.h"
#include "runtime.h"
#include "../runtime.h"

namespace mt2mp::game::families::management {
namespace {
void (*const pumps[])(){tick_pending, tick_rules_pending, tick_policy_pending};
}
const Native& native() {
    static const Native value{
        .family = &family,
        .status_key = "ui_management",
        .timing = live_host_state::apply_timing::Part::TypedUiManagement,
        .enable = enable,
        .pumps = pumps,
        .tick = tick,
        .perform = perform,
        .observe = observe,
        .retire = retire,
        .status = status,
        .pending_ui = pending_ui,
        .retire_lobby = retire_lobby,
    };
    return value;
}
}
