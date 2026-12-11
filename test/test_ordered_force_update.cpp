#include "ordered_force_update.h"
#include <cstdio>

namespace force=mt2mp::game::ordered_force_update;
namespace {
int failures=0;
void check(bool condition,const char* name){if(!condition){++failures;std::printf("FAILED: %s\n",name);}}
}

int main(){
    volatile uint8_t storage=0;
    const auto image=reinterpret_cast<uintptr_t>(&storage)-force::flag_rva;
    uintptr_t pointer=image+force::flag_rva;bool fail=false;
    const auto read=[&](uintptr_t address,uintptr_t& value,std::string& error){
        if(fail){error="read failed";return false;}
        if(address!=image+force::flag_pointer_rva){error="unexpected address";return false;}
        value=pointer;return true;
    };
    volatile uint8_t* flag=nullptr;std::string error;

    check(force::locate(read,image,flag,error)&&flag==&storage,"flag is located through the game's own pointer");
    pointer=image+0x10;flag=&storage;
    check(!force::locate(read,image,flag,error)&&!flag&&error=="Ordered force-update flag pointer differs","other pointer target is refused");
    fail=true;
    check(!force::locate(read,image,flag,error)&&error=="read failed","read failure keeps its cause");
    check(!force::locate(read,0,flag,error)&&!flag,"missing image is refused");

    {force::Scope scope(&storage);check(storage==1,"scope sets the flag");}
    check(storage==0,"scope restores a cleared flag");
    storage=1;
    {force::Scope scope(&storage);check(storage==1,"scope inside the save flush keeps the flag set");}
    check(storage==1,"scope inside the save flush restores the flush value");

    if(failures)return 1;
    std::printf("8 ordered force-update checks passed\n");
    return 0;
}
