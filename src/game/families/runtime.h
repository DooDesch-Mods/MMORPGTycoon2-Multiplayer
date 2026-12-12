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

// Native engine services a family runtime needs around its own calls.
class World {
public:
    virtual ~World() = default;
    virtual bool current(const a::Binding&, const std::string& snapshot_uuid, std::string& error) = 0;
    // Retires the shared world rows the pending Controller request produced, before the family retires its receipt.
    virtual bool retire_rows(const a::Request&, const std::vector<std::string>& keys, std::string& error) = 0;
};

struct Native {
    const Family* family = nullptr;
    // Key of the family status in typed_action_runtime::status().
    std::string_view status_key;
    live_host_state::apply_timing::Part timing{};
    bool (*enable)(std::string&) = nullptr;
    // Capture pumps of the ordered session, in order.
    std::span<void (*const)()> pumps{};
    // Per-frame tick of the live state-copy session.
    void (*tick)() = nullptr;
    a::Outcome (*perform)(const a::Binding&, const a::Request&, const a::Evidence*, std::string&) = nullptr;
    bool (*observe)(const a::Binding&, const a::Request&, a::Evidence&, std::string&) = nullptr;
    bool (*retire)(const a::Binding&, const a::Request&, std::string&) = nullptr;
    // True when retirement first retires the shared world rows of the action.
    bool world_rows = false;
    nlohmann::json (*status)() = nullptr;
    bool (*pending_ui)() = nullptr;
    bool (*retire_lobby)(std::string&) = nullptr;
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
a::Outcome perform(const Native&, const a::Binding&, const a::Request&, const a::Evidence* host, std::string& error);
bool observe(const Native&, const a::Binding&, const a::Request&, a::Evidence& out, std::string& error);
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
// Checks the game executable and Mainthread, every code proof and hook body, then creates and enables the hooks.
// image receives the game module base.
bool install(const Family&, uint32_t thread, uintptr_t& image, std::span<const CodeProof> proofs, std::span<const Hook> hooks, std::string& error);
}
