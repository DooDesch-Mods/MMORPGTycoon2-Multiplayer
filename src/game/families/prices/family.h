#pragma once
#include "../family.h"

// Purchase and subscription fee of the MMO. Capture: the two native fee setters, only when called from the
// Business window. Execution: the same setters on the bound Business, inside the consumed ordered command.
namespace mt2mp::game::families::prices {
inline constexpr ActionRow actions[]{{Action::SetPrices}};
inline constexpr std::string_view hooks[]{"Purchase/subscription price"};
inline constexpr Family family{
    .name = "prices",
    .actions = actions,
    .hooks = hooks,
    .executor = Executor::DirectNativeCommit,
    .effects = Cash,
    .identity = "business:prices, one record per world",
};
}
