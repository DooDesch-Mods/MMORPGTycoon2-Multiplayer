#pragma once
#include <cstdint>

namespace mt2mp::game {
// Itanium typeinfo of mmoDungeonInstance in game build 26719430, the target of the __dynamic_cast
// (game +0x1270eb0) from the vsNullObject base that a type-2 shard stores at +0x20.
inline constexpr uintptr_t dungeon_instance_typeinfo=0x166a6c0;
}
