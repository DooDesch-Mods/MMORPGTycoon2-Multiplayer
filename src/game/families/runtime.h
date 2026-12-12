#pragma once
#include "register.h"
#include "../live_host_state/apply_timing.h"
#include "vendor/nlohmann/json.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The generic runtime of every family that lives in its folder. It installs the family hooks, runs their capture
// pumps, executes, observes and retires their ordered commands, reports their status and clears them on Leave.
// Families still marked Executor::Legacy keep their calls in typed_action_runtime.cpp.
namespace mt2mp::game::families {
namespace a = action_session;
namespace buildings { class Engine; }

// Native engine services a family runtime needs around its own calls.
class World {
public:
    virtual ~World() = default;
    // The binding still names the loaded world and snapshot.
    virtual bool current(const a::Binding&, const std::string& snapshot_uuid, std::string& error) = 0;
    // The request targets the scene that is loaded (world or one Dungeon).
    virtual bool scope(const a::Request&, std::string& error) = 0;
    // Host revision of the Controller request that is executing now.
    virtual uint64_t revision() = 0;
    // Retires the shared world rows an action produced; keys are rows the action removed or replaced.
    virtual bool retire_effects(uint64_t revision, const a::Request&, const std::vector<std::string>& keys, std::string& error) = 0;
    // Re-binds the Building rows an Undo brought back and publishes them as restored.
    virtual bool restore_buildings(uint64_t revision, const a::Request&, const std::vector<std::string>& keys, std::string& error) = 0;
    // retire_effects for the pending Controller request; fails when the Controller holds another request.
    virtual bool retire_rows(const a::Request&, const std::vector<std::string>& keys, std::string& error) = 0;
    // Receipts of the building families. They live as long as this engine, so no receipt outlives its session.
    virtual buildings::Engine& buildings() = 0;
};

struct Native {
    const Family* family = nullptr;
    // Key of the family status in typed_action_runtime::status(); empty when another surface reports it.
    std::string_view status_key;
    live_host_state::apply_timing::Part timing{};
    // Hook installation of the action session; nullptr when the family installs at its own step of the start sequence.
    bool (*enable)(std::string&) = nullptr;
    // Capture pumps of the ordered session, in order.
    std::span<void (*const)()> pumps{};
    // Per-frame tick of the live state-copy session.
    void (*tick)() = nullptr;
    a::Outcome (*perform)(World&, const a::Binding&, const a::Request&, const a::Evidence*, std::string&) = nullptr;
    bool (*observe)(World&, const a::Binding&, const a::Request&, a::Evidence&, std::string&) = nullptr;
    bool (*retire)(World&, const a::Binding&, const a::Request&, std::string&) = nullptr;
    nlohmann::json (*status)() = nullptr;
    // True while a captured edit waits in the family; Leave waits for it.
    bool (*pending_ui)() = nullptr;
    bool (*retire_lobby)(std::string&) = nullptr;
    // Ordered admission that reads the family's retained state; nullptr leaves admission to families::ordered().
    bool (*admit)(World&, const a::Binding&, const a::Request&, std::string&) = nullptr;
};

std::span<const Native* const> natives();
// The runtime of the family that owns the request, or nullptr while that family is still legacy.
const Native* native(const a::Request&);

bool enable(std::string& error);
void append_pumps(std::vector<void (*)()>& pumps);
void tick();
void status(nlohmann::json& out);
bool pending_ui();
bool retire_lobby(std::string& error);
a::Outcome perform(World&, const Native&, const a::Binding&, const a::Request&, const a::Evidence* host, std::string& error);
bool observe(World&, const Native&, const a::Binding&, const a::Request&, a::Evidence& out, std::string& error);
bool retire(World&, const Native&, const a::Binding&, const a::Request&, std::string& error);

// Hook installation shared by every family.
inline constexpr std::string_view game_sha256 = "7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb";
struct CodeProof {
    uintptr_t rva = 0;
    size_t size = 0;
    std::string_view sha256;
};
struct Hook {
    // Catalog feature of the route; must be one of the family's hooks.
    std::string_view feature;
    CodeProof body;
    void* detour = nullptr;
    void** original = nullptr;
};
// Checks the game executable and Mainthread, every code proof and every hook body; image receives the game module base.
bool prove(const Family&, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error);
// Creates and enables proven hooks.
bool attach(const Family&, uintptr_t image, std::span<const Hook> hooks, std::string& error);
// prove, then attach.
bool install(const Family&, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error);
}
