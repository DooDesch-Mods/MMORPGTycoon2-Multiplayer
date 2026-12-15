#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

// Current-world proofs run hundreds of times per ordered tick. The full proof
// (page metadata, two equal reads, write-origin attributes) runs once per key;
// every later proof under the same key re-reads the same native fields without
// page queries and must find the proven pointers again. A world exit, load or
// resync changes those fields or the key, so it is still seen on the next read.
namespace mt2mp::game::world_proof {

// Advanced once per frame and around each original simulation step, so the full
// proof (including the write-origin file attributes) runs at least once per tick.
inline std::atomic<uint64_t> tick_serial{0};
inline void advance_tick(){tick_serial.fetch_add(1,std::memory_order_relaxed);}
inline uint64_t current_tick(){return tick_serial.load(std::memory_order_relaxed);}

struct Pointers {
    void* game=nullptr;void* mode=nullptr;void* state=nullptr;void* world=nullptr;void* map=nullptr;
    bool operator==(const Pointers&)const=default;
};

struct Key {
    uint64_t tick=0,revision=0,generation=0,origin_epoch=0,world_epoch=0;
    bool operator==(const Key&)const=default;
};

// Native layout of the current-world chain (build 26719430).
struct Layout {
    uintptr_t mode_static=0x13eb320,game_static=0x13eb8f0,world_static=0x13eb9c0,map_static=0x13eb8c0;
    uintptr_t mode_vtable=0x16ecad0,game_vtable=0x1749ae0,state_vtable=0x16e4cc0,world_vtable=0x1751290,map_vtable=0x1748c00;
    size_t mode_state=0x2c4,game_active=0x28,mode_game_state=0x58,state_world=0x160,world_map=0x158;
    int32_t active_mode_state=4;
};

enum class Fingerprint {Same,Differs,Unreadable};

// One pass over the proven chain. Pointers read from the image statics are
// compared before anything behind them is read, so only proven objects are
// dereferenced. Read(address,output,bytes) returns false when the copy faulted
// and keeps its own cause.
template<class Read>
Fingerprint fingerprint(uintptr_t image,const Pointers& expected,Read&& read,const Layout& at=Layout{}){
    const auto value=[&](uintptr_t address,auto& out){return read(address,&out,sizeof out);};
    const auto object=[](void* p){return reinterpret_cast<uintptr_t>(p);};
    void* mode=nullptr;void* game=nullptr;void* world=nullptr;void* map=nullptr;
    if(!value(image+at.mode_static,mode)||!value(image+at.game_static,game)||
       !value(image+at.world_static,world)||!value(image+at.map_static,map))return Fingerprint::Unreadable;
    if(mode!=expected.mode||game!=expected.game||world!=expected.world||map!=expected.map||
       !expected.mode||!expected.game||!expected.state||!expected.world||!expected.map)return Fingerprint::Differs;
    uintptr_t vt=0;int32_t state_value=-1;void* pointer=nullptr;
    if(!value(object(expected.mode),vt))return Fingerprint::Unreadable;
    if(vt!=image+at.mode_vtable)return Fingerprint::Differs;
    if(!value(object(expected.mode)+at.mode_state,state_value))return Fingerprint::Unreadable;
    if(state_value!=at.active_mode_state)return Fingerprint::Differs;
    if(!value(object(expected.game),vt))return Fingerprint::Unreadable;
    if(vt!=image+at.game_vtable)return Fingerprint::Differs;
    if(!value(object(expected.game)+at.game_active,pointer))return Fingerprint::Unreadable;
    if(pointer!=expected.mode)return Fingerprint::Differs;
    if(!value(object(expected.mode)+at.mode_game_state,pointer))return Fingerprint::Unreadable;
    if(pointer!=expected.state)return Fingerprint::Differs;
    if(!value(object(expected.state),vt))return Fingerprint::Unreadable;
    if(vt!=image+at.state_vtable)return Fingerprint::Differs;
    if(!value(object(expected.state)+at.state_world,pointer))return Fingerprint::Unreadable;
    if(pointer!=expected.world)return Fingerprint::Differs;
    if(!value(object(expected.world),vt))return Fingerprint::Unreadable;
    if(vt!=image+at.world_vtable)return Fingerprint::Differs;
    if(!value(object(expected.world)+at.world_map,pointer))return Fingerprint::Unreadable;
    if(pointer!=expected.map)return Fingerprint::Differs;
    if(!value(object(expected.map),vt))return Fingerprint::Unreadable;
    if(vt!=image+at.map_vtable)return Fingerprint::Differs;
    return Fingerprint::Same;
}

// The last fully proven witness and the key it was proven under.
class Memo {
    std::optional<Key> key_;
    Pointers proven_{};
    uint64_t hits_=0,misses_=0,refusals_=0;
public:
    // True only when the key is unchanged and the fresh fingerprint finds the
    // proven chain again; anything else drops the memo so the full proof runs.
    template<class Check>
    bool reuse(const Key& key,Check&& check){
        if(!key_||*key_!=key){key_.reset();++misses_;return false;}
        if(check(static_cast<const Pointers&>(proven_))!=Fingerprint::Same){key_.reset();++refusals_;return false;}
        ++hits_;return true;
    }
    void store(const Key& key,const Pointers& proven){key_=key;proven_=proven;}
    void clear(){key_.reset();}
    const Pointers& proven()const{return proven_;}
    uint64_t hits()const{return hits_;}
    uint64_t misses()const{return misses_;}
    uint64_t refusals()const{return refusals_;}
};
}
