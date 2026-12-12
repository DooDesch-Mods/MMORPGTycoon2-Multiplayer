#include "family.h"
#include "../runtime.h"
#include "../../monster_zone_action_runtime.h"

namespace mt2mp::game::families::monster_zone {
namespace rt = npc_probe::zone_action_runtime;
namespace {
void (*const pumps[])(){rt::tick};

a::Outcome run(World&, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return rt::perform(binding, request, host, error);
}
bool look(World&, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return rt::observe(binding, request, out, error);
}
// The zone rows retire before the receipt.
bool finish(World& world, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (!world.current(binding, request.snapshot_uuid, error)) return false;
    if (!world.retire_rows(request, {}, error)) {
        error = "monster zone retirement: " + error;
        return false;
    }
    return rt::retire(binding, request, error);
}
}
const Native& native() {
    static const Native value{
        .family = &family,
        .status_key = "ui_monster_zone",
        .timing = live_host_state::apply_timing::Part::TypedUiMonsterZone,
        .pumps = pumps,
        .tick = rt::tick,
        .perform = run,
        .observe = look,
        .retire = finish,
        .status = rt::status,
        .pending_ui = rt::pending_ui,
    };
    return value;
}
}
