#include "engine.h"
#include "../../selection_move_runtime.h"
#include "../../duplicate_runtime.h"
#include "../../group_runtime.h"
#include <map>

namespace mt2mp::game::families::buildings {
namespace {
a::Outcome run(World& world, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return world.buildings().perform(binding, request, host, error);
}
bool look(World& world, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return world.buildings().observe(binding, request, out, error);
}
bool finish(World& world, const a::Binding& binding, const a::Request& request, std::string& error) {
    return world.buildings().retire(binding, request, error);
}
bool admit_building(World& world, const a::Binding&, const a::Request& request, std::string& error) {
    return world.buildings().admit(request, error);
}
// A selection, duplicate or group history is admitted only while its original native history still resolves.
bool admit_selection(World&, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (selection_history(request)) {
        a::SelectionMoveIntent intent;
        if (!ui_move_runtime::selection_move::history_intent(binding, request, intent, error)) return false;
    }
    return families::ordered(request);
}
bool admit_duplicate(World&, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (duplicate_history(request)) {
        std::map<uint64_t, std::string> targets;
        if (!ui_move_runtime::duplicate_edit::history_targets(binding, request, targets, error)) return false;
    }
    return families::ordered(request);
}
bool admit_group(World&, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (group_history(request) && !ui_move_runtime::group_edit::history_admitted(binding, request, error)) return false;
    return families::ordered(request);
}
constexpr Native bind(const Family& family, bool (*admit)(World&, const a::Binding&, const a::Request&, std::string&) = nullptr) {
    return Native{.family = &family, .perform = run, .observe = look, .retire = finish, .admit = admit};
}
}
const Native& native() {
    static const Native value = bind(family, admit_building);
    return value;
}
const Native& selection_native() {
    static const Native value = bind(selection_family, admit_selection);
    return value;
}
const Native& group_edit_native() {
    static const Native value = bind(group_edit_family, admit_group);
    return value;
}
const Native& duplicate_native() {
    static const Native value = bind(duplicate_family, admit_duplicate);
    return value;
}
const Native& scenery_stroke_native() {
    static const Native value = bind(scenery_stroke_family);
    return value;
}
const Native& group_object_native() {
    static const Native value = bind(group_object_family);
    return value;
}
const Native& modular_native() {
    static const Native value = bind(modular_family);
    return value;
}
}
