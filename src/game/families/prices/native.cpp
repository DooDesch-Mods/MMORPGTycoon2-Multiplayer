#include "family.h"
#include "runtime.h"
#include "../runtime.h"

namespace mt2mp::game::families::prices {
namespace {
void (*const pumps[])(){tick};
a::Outcome run(World&, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return perform(binding, request, host, error);
}
bool look(World&, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return observe(binding, request, out, error);
}
// The price record replaces the shared business row, so its world rows retire before the receipt.
bool finish(World& world, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (!world.current(binding, request.snapshot_uuid, error)) return false;
    if (!world.retire_rows(request, {}, error)) {
        error = "price retirement: " + error;
        return false;
    }
    return retire(binding, request, error);
}
}
const Native& native() {
    static const Native value{
        .family = &family,
        .status_key = "ui_price",
        .timing = live_host_state::apply_timing::Part::TypedUiPrice,
        .enable = enable,
        .pumps = pumps,
        .tick = tick,
        .perform = run,
        .observe = look,
        .retire = finish,
        .status = status,
        .pending_ui = pending_ui,
    };
    return value;
}
}
