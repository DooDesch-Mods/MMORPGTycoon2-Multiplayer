#include "runtime.h"
#include "../native_memory/process_memory.h"
#include "mt2mp/core/hash.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/hooks/minhook_backend.h"
#include <Windows.h>
#include <algorithm>

namespace mt2mp::game::families {
namespace management { const Native& native(); }
namespace prices { const Native& native(); }

std::span<const Native* const> natives() {
    // Enable order: management installs before prices, as before the move.
    static const Native* const list[]{&management::native(), &prices::native()};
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
        if (!entry->enable(error)) {
            error = std::string(entry->family->name) + " family enable: " + error;
            return false;
        }
    return true;
}

void append_pumps(std::vector<void (*)()>& pumps) {
    for (const auto* entry : natives()) pumps.insert(pumps.end(), entry->pumps.begin(), entry->pumps.end());
}

void tick() {
    for (const auto* entry : natives()) {
        live_host_state::apply_timing::Scope measured(entry->timing);
        entry->tick();
    }
}

void status(nlohmann::json& out) {
    for (const auto* entry : natives()) out[std::string(entry->status_key)] = entry->status();
}

bool pending_ui() {
    return std::any_of(natives().begin(), natives().end(), [](const Native* entry) { return entry->pending_ui(); });
}

bool retire_lobby(std::string& error) {
    for (const auto* entry : natives())
        if (entry->retire_lobby && !entry->retire_lobby(error)) {
            error = std::string(entry->family->name) + " family lobby retirement: " + error;
            return false;
        }
    return true;
}

a::Outcome perform(const Native& entry, const a::Binding& binding, const a::Request& request, const a::Evidence* host, std::string& error) {
    return entry.perform(binding, request, host, error);
}

bool observe(const Native& entry, const a::Binding& binding, const a::Request& request, a::Evidence& out, std::string& error) {
    return entry.observe(binding, request, out, error);
}

bool retire(World& world, const Native& entry, const a::Binding& binding, const a::Request& request, std::string& error) {
    if (entry.world_rows) {
        if (!world.current(binding, request.snapshot_uuid, error)) return false;
        if (!world.retire_rows(request, {}, error)) {
            error = std::string(entry.family->name) + " retirement: " + error;
            return false;
        }
    }
    return entry.retire(binding, request, error);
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

bool install(const Family& family, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error) {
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
}
