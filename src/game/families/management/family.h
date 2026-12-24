#pragma once
#include "../family.h"

// Business management: Game Master hire and fire, release funds, loans, ad campaigns, service prices and sync,
// statistics, plus GM policy, design rules and interventions. Capture: the native management windows and
// setters. Execution: the native commit functions on the bound Business inside the consumed ordered command.
namespace mt2mp::game::families::management {
inline constexpr ActionRow actions[]{
    {Action::ManagementCommand},
    {Action::GmPolicy},
    {Action::GameRules},
    {Action::Intervention},
};
inline constexpr std::string_view hooks[]{
    "Co-op source-first management batch",
    "Co-op source-first world and management batch",
    "Co-op source-first service pricing and character Rename UI",
    "Co-op source-first building text, Boss phase order and statistic purchase",
    "Co-op source-first Host-owned GameMaster policy",
    "Private GM Policy UI admission",
    "Private global Design Rules command admission",
    "GameMaster management window command",
    "Private interventions and Boss stream admission",
};
inline bool ordered(const Request& r) {
    switch (r.action) {
    case Action::ManagementCommand: return action_session::ordered_management(r.management);
    case Action::GmPolicy: return action_session::ordered_gm_policy(r.gm_policy);
    case Action::GameRules: return action_session::ordered_game_rules(r.game_rules);
    case Action::Intervention: return true;
    default: return false;
    }
}
// Interventions act on live actors, which the per-tick digest already compares.
inline bool evidence(const Request& r) { return r.action != Action::Intervention && ordered(r); }
inline constexpr Family family{
    .name = "management",
    .actions = actions,
    .hooks = hooks,
    .executor = Executor::DirectNativeCommit,
    .effects = Cash | Random,
    .identity = "management:business, management:gm-policy, management:game-rules; interventions use their target key",
    .ordered = ordered,
    .evidence = evidence,
};
}
