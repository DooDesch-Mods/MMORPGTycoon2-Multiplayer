#include "runtime.h"
#include "../native_memory/process_memory.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/hooks/minhook_backend.h"
#include <Windows.h>
#include <algorithm>

namespace mt2mp::game::families {
namespace region { const Native& native(); }
namespace terrain { const Native& native(); }
namespace management { const Native& native(); }
namespace prices { const Native& native(); }
namespace paths { const Native& native(); }
namespace monster_zone { const Native& native(); }
namespace buildings {
const Native& native();
const Native& selection_native();
const Native& group_edit_native();
const Native& duplicate_native();
const Native& scenery_stroke_native();
const Native& group_object_native();
const Native& modular_native();
}

std::span<const Native* const> natives() {
    // Pump and tick order follows the old chains: region, terrain, management, prices, paths, monster zone.
    // Enable order: management installs before prices. Region, terrain and paths install during capture preparation,
    // the monster zone at its place in enable_action_features. The building families install, pump and report
    // through their old steps in typed_action_runtime.cpp; their entries only route execution.
    static const Native* const list[]{&region::native(), &terrain::native(), &management::native(), &prices::native(),
                                      &paths::native(), &monster_zone::native(), &buildings::native(),
                                      &buildings::selection_native(), &buildings::group_edit_native(), &buildings::duplicate_native(),
                                      &buildings::scenery_stroke_native(), &buildings::group_object_native(), &buildings::modular_native()};
    return list;
}

const Native* native(const a::Request& request) {
    const auto* family = find(request);
    if (!family) return nullptr;
    for (const auto* entry : natives())
        if (entry->family == family) return entry;
    return nullptr;
}

bool enable(std::string& error) {
    for (const auto* entry : natives())
        if (entry->enable && !entry->enable(error)) {
            error = std::string(entry->family->name) + " family enable: " + error;
            return false;
        }
    return true;
}

void append_pumps(std::vector<void (*)()>& pumps) {
    for (const auto* entry : natives()) pumps.insert(pumps.end(), entry->pumps.begin(), entry->pumps.end());
}

void tick() {
    // A family without a tick opens no timing scope.
    for (const auto* entry : natives()) {
        if (!entry->tick) continue;
        live_host_state::apply_timing::Scope measured(entry->timing);
        entry->tick();
    }
}

void status(nlohmann::json& out) {
    for (const auto* entry : natives())
        if (!entry->status_key.empty()) out[std::string(entry->status_key)] = entry->status();
}

bool pending_ui() {
    return std::any_of(natives().begin(), natives().end(), [](const Native* entry) { return entry->pending_ui && entry->pending_ui(); });
}

bool retire_lobby(std::string& error) {
    for (const auto* entry : natives())
        if (entry->retire_lobby && !entry->retire_lobby(error)) {
            error = std::string(entry->family->name) + " family lobby retirement: " + error;
            return false;
        }
    return true;
}

a::Outcome perform(World& world, const Native& entry, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return entry.perform(world, binding, request, host, error);
}

bool observe(World& world, const Native& entry, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return entry.observe(world, binding, request, out, error);
}

bool retire(World& world, const Native& entry, const a::Binding& binding, const a::Request& request, std::string& error) {
    return entry.retire(world, binding, request, error);
}

namespace {
bool fail(std::string& error, std::string why) {
    error = std::move(why);
    return false;
}
bool proven(native_memory::ProcessMemory& memory, uintptr_t image, const CodeProof& proof, std::string_view family, std::string& error) {
    std::vector<unsigned char> body(proof.size);
    if (!memory.copy(image + proof.rva, body.data(), body.size(), error)) return false;
    if (sha256(body) != proof.sha256) return fail(error, std::string(family) + " original code differs RVA=" + std::to_string(proof.rva));
    return true;
}
}

bool prove(const Family& family, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error) {
    const std::string name(family.name);
    uint32_t game_thread = 0;
    std::string executable;
    if (!native::read_resolver_receipt(image, game_thread, executable, error)) return fail(error, name + " hooks: game executable receipt unavailable: " + error);
    if (executable != game_sha256 || game_thread != thread) return fail(error, name + " hooks require the exact game executable and its Mainthread");
    native_memory::ProcessMemory memory;
    for (const auto& proof : proofs)
        if (!proven(memory, image, proof, family.name, error)) return false;
    for (const auto& hook : hooks) {
        if (std::find(family.hooks.begin(), family.hooks.end(), hook.feature) == family.hooks.end())
            return fail(error, name + " hook RVA=" + std::to_string(hook.body.rva) + " names feature '" + std::string(hook.feature) + "' outside the family");
        if (!proven(memory, image, hook.body, family.name, error)) return false;
    }
    return true;
}

bool attach(const Family& family, uintptr_t image, std::span<const Hook> hooks, std::string& error) {
    const std::string name(family.name);
    std::vector<uintptr_t> targets;
    for (const auto& hook : hooks) {
        const auto created = MH_CreateHook(reinterpret_cast<void*>(image + hook.body.rva), hook.detour, hook.original);
        if (created != MH_OK || !*hook.original)
            return fail(error, name + " hook create failed RVA=" + std::to_string(hook.body.rva) + " status=" + std::to_string(created));
        targets.push_back(image + hook.body.rva);
    }
    const auto label = name + " hooks";
    return ::mt2mp::hooks::enable_prepared_targets(targets, label.c_str(), error);
}

bool install(const Family& family, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error) {
    return prove(family, thread, image, proofs, hooks, error) && attach(family, image, hooks, error);
}
}
