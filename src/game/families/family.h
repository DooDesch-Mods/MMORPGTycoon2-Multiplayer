#pragma once
#include "../typed_action/action_session.h"
#include <cstdint>
#include <span>
#include <string_view>

// A family is one kind of player action with everything the session needs to share it. Its descriptor is data:
// the actions it owns, the Undo/Redo records it owns, the Framework catalog features its hooks belong to, how the
// ordered tick executes it, which effects its check covers, how its records are named, and when it is ordered.
// The descriptor holds no hook class: src/game/entry_points.json classifies every catalog feature.
//
// Adding a family: put its descriptor in src/game/families/<name>/family.h, add it to all() in register.h and,
// once its runtime lives in the family folder, bind it in families/runtime.cpp. test_family_register fails while
// an action, an Undo/Redo record key or a shared catalog feature has no family.
namespace mt2mp::game::families {
using action_session::Action;
using action_session::Request;

inline constexpr std::string_view no_executor = "no deterministic ordered executor yet; the Controller refuses it before ordering";
inline constexpr std::string_view no_history = "its Undo/Redo has no deterministic ordered executor yet";

enum class Executor : uint8_t {
    // Runs on the old per-action chains in typed_action_runtime.cpp until the family moves into its folder.
    Legacy,
    // Calls the one native commit function of the change, never the receiver's UI.
    DirectNativeCommit,
    // Drives a private tool instance that no player sees.
    PrivateTool,
    // Hooks that keep the simulation identical on every peer; the family owns no player action.
    Authority,
};

// What the effect check of a moved family compares between peers.
enum Effect : uint8_t { Cash = 1, Undo = 2, Random = 4, IdCounters = 8, Region = 16 };

struct ActionRow {
    Action action;
    // Empty when the action is shared. Otherwise the reason the Controller refuses it before ordering: a request
    // the ordered executor rejects after ordering locks the tick executor for the whole session, so an unshared
    // capture is consumed before it is ordered.
    std::string_view unshared{};
};

struct Family {
    std::string_view name;
    std::span<const ActionRow> actions{};
    // Owns UndoBuilding/RedoBuilding requests whose record key belongs to this family.
    bool (*history)(const Request&) = nullptr;
    // Empty when the owned Undo/Redo records are ordered; otherwise why they are not.
    std::string_view history_unshared{};
    // Framework catalog features (keys of "families" in src/game/entry_points.json) of the family's hooks.
    std::span<const std::string_view> hooks{};
    Executor executor = Executor::Legacy;
    uint8_t effects = 0;
    // How the family names its canonical record keys.
    std::string_view identity{};
    // Extra admission of a shared request to the ordered tick; nullptr admits every shared request.
    bool (*ordered)(const Request&) = nullptr;
    // True when peers must agree on the canonical evidence digest of the request.
    bool (*evidence)(const Request&) = nullptr;
};

// Undo/Redo request whose record key is prefix + its target action.
inline bool history_key(const Request& r, std::string_view prefix) {
    if ((r.action != Action::UndoBuilding && r.action != Action::RedoBuilding) || r.target_action_uuid.empty()) return false;
    const auto& key = r.canonical_record_key;
    return key.size() == prefix.size() + r.target_action_uuid.size() && key.starts_with(prefix) && key.ends_with(r.target_action_uuid);
}
}
