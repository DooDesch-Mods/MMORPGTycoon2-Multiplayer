#pragma once
#include <cstdint>
#include <string>

// MMORPG Tycoon 2 simulates actors differently depending on the local camera: a region's monster
// manager runs time-sliced updates with batched time, and monster, NPC and Toon updates skip
// spawn waits and run their observed branches only near the camera. Peers in ordered co-op look at
// different places, so the same tick took different branches and their worlds drifted apart.
// The game's own force-update flag, which its save flush sets so every actor updates as observed,
// removes the camera from all of these choices. Its only readers are the region update and the
// monster, NPC and Toon updates. The ordered step runs with the flag set, so every peer simulates
// every actor the same way.
namespace mt2mp::game::ordered_force_update {
inline constexpr uintptr_t flag_pointer_rva=0x16506e0;
inline constexpr uintptr_t flag_rva=0x1a393a0;

// read(address,value,error) reads one pointer. The game reaches the flag through the pointer at
// flag_pointer_rva; a different target means another executable layout.
template<class Read>
bool locate(Read&& read,uintptr_t image,volatile uint8_t*& flag,std::string& error){
    flag=nullptr;
    if(!image){error="Ordered force-update flag needs the game image";return false;}
    uintptr_t target=0;
    if(!read(image+flag_pointer_rva,target,error))return false;
    if(target!=image+flag_rva){error="Ordered force-update flag pointer differs";return false;}
    flag=reinterpret_cast<volatile uint8_t*>(target);
    return true;
}

// Sets the flag for one ordered step and restores the previous value, so a step nested in the
// game's own save flush keeps the value the flush set.
class Scope {
    volatile uint8_t* flag_;
    uint8_t previous_;
public:
    explicit Scope(volatile uint8_t* flag):flag_(flag),previous_(*flag){*flag_=1;}
    ~Scope(){*flag_=previous_;}
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
};
}
