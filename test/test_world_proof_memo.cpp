#include "world_proof_memo.h"
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace w=mt2mp::game::world_proof;
namespace {
uint64_t assertions=0;
void need(bool value,const std::string& cause){++assertions;if(!value)throw std::runtime_error(cause);}

// Fake process memory: exact addresses hold one value each; any other address faults.
struct Memory {
    std::map<uintptr_t,uint64_t> cells;
    std::set<uintptr_t> faults;
    std::vector<uintptr_t> reads;
    bool read(uintptr_t address,void* out,size_t bytes){
        reads.push_back(address);
        const auto found=cells.find(address);
        if(found==cells.end()||faults.count(address)||bytes>sizeof(uint64_t))return false;
        std::memcpy(out,&found->second,bytes);return true;
    }
};

constexpr uintptr_t image=0x140000000;
const w::Layout at{};
w::Pointers proven{reinterpret_cast<void*>(0x10000),reinterpret_cast<void*>(0x20000),reinterpret_cast<void*>(0x30000),
                   reinterpret_cast<void*>(0x40000),reinterpret_cast<void*>(0x50000)};
uintptr_t address(void* p){return reinterpret_cast<uintptr_t>(p);}

Memory loaded_world(){
    Memory m;
    m.cells[image+at.mode_static]=address(proven.mode);
    m.cells[image+at.game_static]=address(proven.game);
    m.cells[image+at.world_static]=address(proven.world);
    m.cells[image+at.map_static]=address(proven.map);
    m.cells[address(proven.mode)]=image+at.mode_vtable;
    m.cells[address(proven.mode)+at.mode_state]=uint64_t(at.active_mode_state);
    m.cells[address(proven.mode)+at.mode_game_state]=address(proven.state);
    m.cells[address(proven.game)]=image+at.game_vtable;
    m.cells[address(proven.game)+at.game_active]=address(proven.mode);
    m.cells[address(proven.state)]=image+at.state_vtable;
    m.cells[address(proven.state)+at.state_world]=address(proven.world);
    m.cells[address(proven.world)]=image+at.world_vtable;
    m.cells[address(proven.world)+at.world_map]=address(proven.map);
    m.cells[address(proven.map)]=image+at.map_vtable;
    return m;
}
w::Fingerprint check(Memory& m){
    return w::fingerprint(image,proven,[&](uintptr_t a,void* out,size_t bytes){return m.read(a,out,bytes);});
}
}

int main(){try{
    {
        auto m=loaded_world();
        need(check(m)==w::Fingerprint::Same,"intact proven chain must fingerprint Same");
        need(m.reads.size()==14,"fingerprint must read the whole chain, reads="+std::to_string(m.reads.size()));
    }
    // Every world change a load, leave, resync or world exit makes inside one tick.
    struct Change {const char* name;std::function<void(Memory&)> apply;w::Fingerprint expected;};
    const std::vector<Change> changes{
        {"world exit clears the World static",[](Memory& m){m.cells[image+at.world_static]=0;},w::Fingerprint::Differs},
        {"world load replaces the World static",[](Memory& m){m.cells[image+at.world_static]=0x60000;},w::Fingerprint::Differs},
        {"new GameMode singleton",[](Memory& m){m.cells[image+at.mode_static]=0x61000;},w::Fingerprint::Differs},
        {"Game static replaced",[](Memory& m){m.cells[image+at.game_static]=0x62000;},w::Fingerprint::Differs},
        {"Map static replaced",[](Memory& m){m.cells[image+at.map_static]=0x63000;},w::Fingerprint::Differs},
        {"leave: GameMode state no longer active",[](Memory& m){m.cells[address(proven.mode)+at.mode_state]=2;},w::Fingerprint::Differs},
        {"freed GameMode object",[](Memory& m){m.cells[address(proven.mode)]=0xdeadbeef;},w::Fingerprint::Differs},
        {"Game active mode replaced",[](Memory& m){m.cells[address(proven.game)+at.game_active]=0x61000;},w::Fingerprint::Differs},
        {"resync: GameState replaced",[](Memory& m){m.cells[address(proven.mode)+at.mode_game_state]=0x64000;},w::Fingerprint::Differs},
        {"GameState freed",[](Memory& m){m.cells[address(proven.state)]=0;},w::Fingerprint::Differs},
        {"GameState World replaced",[](Memory& m){m.cells[address(proven.state)+at.state_world]=0x60000;},w::Fingerprint::Differs},
        {"World freed",[](Memory& m){m.cells[address(proven.world)]=0;},w::Fingerprint::Differs},
        {"World Map replaced",[](Memory& m){m.cells[address(proven.world)+at.world_map]=0x63000;},w::Fingerprint::Differs},
        {"Map freed",[](Memory& m){m.cells[address(proven.map)]=0;},w::Fingerprint::Differs},
        {"GameMode page released",[](Memory& m){m.faults.insert(address(proven.mode)+at.mode_state);},w::Fingerprint::Unreadable},
        {"World page released",[](Memory& m){m.faults.insert(address(proven.world));},w::Fingerprint::Unreadable},
        {"image static unreadable",[](Memory& m){m.faults.insert(image+at.map_static);},w::Fingerprint::Unreadable},
    };
    unsigned detected=0;
    for(const auto& change:changes){
        auto m=loaded_world();change.apply(m);
        need(check(m)==change.expected,std::string("world change not detected: ")+change.name);
        // The memo built under the same key must refuse after the change and run the full proof next.
        w::Memo memo;const w::Key key{7,3,11,5,5};
        auto intact=loaded_world();
        need(!memo.reuse(key,[&](const w::Pointers&){return check(intact);}),"empty memo reused");
        memo.store(key,proven);
        need(memo.reuse(key,[&](const w::Pointers&){return check(intact);}),"intact chain under the same key must reuse");
        need(!memo.reuse(key,[&](const w::Pointers&){return check(m);}),std::string("memo reused after ")+change.name);
        need(!memo.reuse(key,[&](const w::Pointers&){return check(intact);}),"refused memo must stay dropped until the next full proof");
        need(memo.refusals()==1&&memo.hits()==1,"memo counters wrong after refusal");
        ++detected;
    }
    // A replaced static is compared before the object behind it is read.
    {
        auto m=loaded_world();m.cells[image+at.world_static]=0x60000;m.reads.clear();
        check(m);
        for(const auto a:m.reads)need(a<0x60000||a>=0x61000,"unproven World object was dereferenced");
    }
    // Each key part on its own forces the full proof.
    {
        const w::Key base{7,3,11,5,5};
        const std::vector<w::Key> moved{{8,3,11,5,5},{7,4,11,5,5},{7,3,12,5,5},{7,3,11,6,5},{7,3,11,5,6}};
        auto intact=loaded_world();
        for(const auto& key:moved){
            w::Memo memo;memo.store(base,proven);
            need(!memo.reuse(key,[&](const w::Pointers&){return check(intact);}),"changed key part reused the memo");
            need(memo.misses()==1,"key miss not counted");
        }
        w::Memo memo;memo.store(base,proven);memo.clear();
        need(!memo.reuse(base,[&](const w::Pointers&){return check(intact);}),"cleared memo reused");
    }
    // The tick serial moves on every advance, so a new tick never reuses the previous proof.
    {
        const auto before=w::current_tick();w::advance_tick();
        need(w::current_tick()==before+1,"tick serial did not advance");
    }
    std::cout<<"PASS: world proof memo: "<<detected<<" in-tick world changes detected, "<<assertions<<" assertions\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"error: world proof memo: "<<e.what()<<'\n';return 1;}}
