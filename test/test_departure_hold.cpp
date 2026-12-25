#include "mt2mp/net/departure_hold.h"
#include "mt2mp/net/session_binding.h"
#include <iostream>
#include <stdexcept>
using mt2mp::net::DepartureHold;
namespace binding=mt2mp::net::session_binding;
unsigned checks=0;
void need(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    DepartureHold hold;
    need(!hold.hide(7,3,false,100)&&!hold.remaining()&&!hold.covers(),"a session that did not ask for it lost sight of a departure");
    hold.enable(true);
    need(hold.covers()&&!hold.hide(7,7,false,100)&&!hold.remaining(),"a complete session held something back");
    need(hold.hide(7,3,false,200)&&hold.remaining()==3,"departure was not held back");
    need(hold.hide(7,1,false,300)&&hold.remaining()==1,"second departure was not added");
    need(!hold.hide(1,1,false,400)&&!hold.remaining()&&hold.covers(),"the smaller list did not end the hold");
    need(hold.hide(15,7,false,500),"next departure was not held back");
    hold.release();
    need(!hold.hide(15,7,false,600)&&!hold.covers()&&!hold.remaining(),"released departure stayed hidden");
    need(!hold.hide(7,7,false,700)&&hold.covers(),"a new session epoch kept the released state");
    need(hold.hide(7,3,false,800)&&!hold.hide(7,3,true,900)&&!hold.covers(),"a joining player was hidden");
    hold.enable(false);hold.enable(true);
    need(hold.hide(7,3,false,1000)&&hold.hide(7,3,false,1000+DepartureHold::limit_ms-1),"hold ended early");
    need(!hold.hide(7,3,false,1000+DepartureHold::limit_ms)&&!hold.covers(),"an unserved hold never ended");
    // A lower account ID that leaves moves the others to other lobby slots.
    std::string error;binding::Slots before{},after{};
    need(binding::topology({10,20,30,40},40,before,error)&&binding::topology({20,30,40},40,after,error),"lobby setup failed");
    const auto kept=binding::remaining(before,uint8_t(binding::mask(before)&~2u));
    need(before[2]==10&&after[2]==20&&kept!=after&&binding::same_members(kept,after),"moved lobby slots look like other members");
    need(!binding::same_members(before,after),"a departure looks like the same members");
    std::cout<<checks<<" departure hold checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAILED: "<<error.what()<<'\n';return 1;}
