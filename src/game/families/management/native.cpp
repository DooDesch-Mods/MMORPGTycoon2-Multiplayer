#include "family.h"
#include "runtime.h"
#include "../runtime.h"
#include "../../control_input/control_runtime.h"

namespace mt2mp::game::families::management {
namespace {
void (*const pumps[])(){tick_pending, tick_rules_pending, tick_policy_pending, tick_intervention_pending, control_input::runtime::tick};
a::Outcome run(World&, const a::Binding& binding, const a::Request& request, std::string& error) {
    return perform(binding, request, error);
}
bool look(World&, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return observe(binding, request, out, error);
}
bool finish(World&, const a::Binding& binding, const a::Request& request, std::string& error) {
    return retire(binding, request, error);
}
}
const Native& native() {
    static const Native value{
        .family = &family,
        .status_key = "ui_management",
        .timing = live_host_state::apply_timing::Part::TypedUiManagement,
        .enable = enable,
        .pumps = pumps,
        .tick = tick,
        .perform = run,
        .observe = look,
        .retire = finish,
        .status = status,
        .pending_ui = pending_ui,
        .retire_lobby = retire_lobby,
    };
    return value;
}
}
