#include "monster_level_selection.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace mt2mp::game::monster_level_selection;
unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}

int main(){
    try{
        // Region with a single level: the player cannot choose, the tool byte stays 0 and Release places level 1.
        require(ready({{1,1},false},{{1,1},true},1,1),"unchosen single-level selection is usable");
        require(ready({{1,1},true},{{1,1},true},1,1),"chosen single-level selection is usable");
        // Wider Region: the clamped default is the lowest level until the player picks another one.
        require(ready({{1,1},false},{{1,1},true},1,5),"unchosen default level of a wider Region is usable");
        require(ready({{3,3},true},{{3,3},true},1,5),"chosen level inside the Region is usable");
        require(!ready({{3,3},true},{{2,2},true},1,5),"tool and widget selection differ");
        require(!ready({{1,1},false},{{1,1},false},1,1),"widget without a valid selection");
        require(!ready({{6,6},true},{{6,6},true},1,5),"level above the Region range");
        require(!ready({{0,0},true},{{0,0},true},1,5),"level below the Region range");
        require(!ready({{1,3},true},{{1,3},true},1,5),"a range instead of one level");
        require(!ready({{-1,-1},false},{{-1,-1},true},-1,-1),"Region without levels");
        require(!ready({{2,2},false},{{2,2},true},3,1),"inverted Region range");
        std::cout<<"monster level selection checks passed: "<<checks<<"\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<"monster level selection check failed after "<<checks<<" checks: "<<error.what()<<"\n";
        return 1;
    }
}
