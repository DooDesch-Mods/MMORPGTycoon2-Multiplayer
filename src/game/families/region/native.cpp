#include "family.h"
#include "../runtime.h"
#include "../../ui_region_runtime.h"

namespace mt2mp::game::families::region {
namespace rt = ui_region_runtime;
namespace {
void (*const pumps[])(){rt::tick};

a::Outcome run(World& world, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    if (!history(request)) return rt::perform(binding, request, host, error);
    if (!world.scope(request, error) || !world.current(binding, request.snapshot_uuid, error)) return a::Outcome::RejectedNoEffect;
    return rt::perform_history(binding, request, host, error);
}
bool look(World& world, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    if (!history(request)) return rt::observe(binding, request, out, error);
    return world.current(binding, request.snapshot_uuid, error) && rt::observe_history(binding, request, out, error);
}
// Rows retire before the receipt; history first re-reads its exact native state.
bool finish(World& world, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (!world.current(binding, request.snapshot_uuid, error)) return false;
    std::vector<std::string> keys;
    if (history(request)) {
        a::Evidence actual;
        if (!rt::observe_history(binding, request, actual, error)) return false;
    } else if (!rt::retired_keys(binding, request, keys, error)) {
        return false;
    }
    if (!world.retire_rows(request, keys, error)) {
        error = "region retirement: " + error;
        return false;
    }
    return history(request) ? rt::retire_history(binding, request, error) : rt::retire(binding, request, error);
}
bool pending() { return rt::status().value("pending_ui", false); }
}
const Native& native() {
    static const Native value{
        .family = &family,
        .timing = live_host_state::apply_timing::Part::TypedUiRegion,
        .pumps = pumps,
        .tick = rt::tick,
        .perform = run,
        .observe = look,
        .retire = finish,
        .pending_ui = pending,
    };
    return value;
}
}
