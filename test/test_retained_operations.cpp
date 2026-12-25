#include "typed_action/retained_operations.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>

using mt2mp::action_session::make_room;
struct Operation {uint64_t revision=0;bool retired=false;};
size_t checks=0;
void need(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main(){try{
    const auto retired=[](const auto& row){return row->retired;};
    const auto revision=[](const auto& row){return row->revision;};
    std::map<std::string,std::unique_ptr<Operation>> rows;
    const auto add=[&](const char* id,uint64_t at,bool done){rows.emplace(id,std::make_unique<Operation>(Operation{at,done}));};
    add("d",1,true);add("c",2,true);add("b",3,false);
    need(make_room(rows,4,{},retired,revision)&&rows.size()==3,"an entry left before the limit");
    need(make_room(rows,3,{},retired,revision)&&rows.size()==2&&!rows.contains("d"),"the oldest retired entry did not leave");
    add("a",4,true);
    need(make_room(rows,3,"c",retired,revision)&&rows.contains("c")&&!rows.contains("a"),"the entry the request needs left");
    add("e",5,false);rows.at("c")->retired=false;
    need(!make_room(rows,3,{},retired,revision)&&rows.size()==3,"an unacknowledged entry left");
    std::cout<<"retained operation checks="<<checks<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"retained operation failure after checks="<<checks<<": "<<e.what()<<"\n";return 1;}}
