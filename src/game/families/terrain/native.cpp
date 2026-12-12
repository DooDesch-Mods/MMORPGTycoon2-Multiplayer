#include "family.h"
#include "../runtime.h"
#include "../../ui_terrain_runtime.h"

namespace mt2mp::game::families::terrain {
namespace rt = ui_terrain_runtime;
namespace {
void (*const pumps[])(){rt::tick};

// Undo removes the rows the stroke created and brings back the Buildings it cleared; Redo clears them again.
a::Outcome perform_history(World& world, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    if (!world.scope(request, error) || !world.current(binding, request.snapshot_uuid, error)) return a::Outcome::RejectedNoEffect;
    const auto result = rt::perform_history(binding, request, host, error);
    if (result != a::Outcome::Confirmed) return result;
    std::vector<std::string> keys;
    if (!rt::history_keys(binding, request, keys, error)) return a::Outcome::Unknown;
    const auto revision = world.revision();
    if (request.action == a::Action::RedoBuilding || keys.empty())
        return world.retire_effects(revision, request, keys, error) ? a::Outcome::Confirmed : a::Outcome::Unknown;
    return world.restore_buildings(revision, request, keys, error) ? a::Outcome::Confirmed : a::Outcome::Unknown;
}
a::Outcome run(World& world, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return history(request) ? perform_history(world, binding, request, host, error) : rt::perform(binding, request, host, error);
}
bool look(World& world, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    if (!history(request)) return rt::observe(binding, request, out, error);
    return world.current(binding, request.snapshot_uuid, error) && rt::observe_history(binding, request, out, error);
}
bool finish(World& world, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (!world.current(binding, request.snapshot_uuid, error)) return false;
    if (history(request)) return rt::retire_history(binding, request, error);
    std::vector<std::string> keys;
    if (!rt::retired_keys(binding, request, keys, error)) return false;
    if (!world.retire_rows(request, keys, error)) {
        error = "terrain retirement: " + error;
        return false;
    }
    return rt::retire(binding, request, error);
}
}
const Native& native() {
    static const Native value{
        .family = &family,
        .timing = live_host_state::apply_timing::Part::TypedUiTerrain,
        .pumps = pumps,
        .tick = rt::tick,
        .perform = run,
        .observe = look,
        .retire = finish,
    };
    return value;
}
}
