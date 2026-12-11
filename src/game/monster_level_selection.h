#pragma once
#include <array>
#include <cstdint>
namespace mt2mp::game::monster_level_selection {
// Level selection of the elite monster tool. The tool keeps {minimum, maximum} at behaviour+0x358 and a
// "chosen by the player" byte at +0x360. When the Region changes, the game clamps the old selection into
// the Region's level range and keeps the byte; without a player choice the clamp yields the Region's
// lowest level with the byte still 0. Monster Release stores selection.minimum into the new Monster and
// never reads the byte, so a selection is usable whenever the clamped value is a single level inside
// the range and the level widget shows the same selection. A Region without levels reports -1.
struct Selection {std::array<int32_t,2> levels{-1,-1};bool valid=false;};
inline bool ready(const Selection& tool,const Selection& widget,int32_t minimum,int32_t maximum){
    return widget.valid&&tool.levels==widget.levels&&minimum>=1&&minimum<=maximum&&
        tool.levels[0]>=minimum&&tool.levels[0]<=maximum&&tool.levels[0]==tool.levels[1];
}
}
