#include "mt2mp/net/local_membership.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net::local_membership;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    Registry host;std::string error;bool fresh=false;
    require(host.initialize(1,11,error),"Host membership initialization failed");
    require(host.observe(2,22,1,fresh,error)&&fresh,"Client observation rejected");
    require(host.commit_host(error)&&host.generation()==1&&host.mask()==3,"Host roster commit failed");
    BoundaryChange boundary;
    boundary.boundary(host);
    require(!host.changed()&&!boundary.changed(host),"committed roster reported as changed");
    // A departure that the transport worker applies in the middle of a native step.
    require(host.observe(2,22,2,fresh,error,false)&&fresh,"Client departure rejected");
    require(host.changed(),"departure did not change the live roster");
    require(!boundary.changed(host),"departure inside a native step reached the step's binding read");
    require(boundary.retirement_mask()==3,"departure inside a native step changed the latched retirement mask");
    boundary.boundary(host);
    require(boundary.changed(host),"departure stayed hidden after the tick boundary");
    require(host.retirement_mask()==1,"departed Client stayed in the retirement mask");
    require(boundary.retirement_mask()==1,"tick boundary kept the departed Client in its latched retirement mask");
    boundary.reset();
    require(!boundary.changed(host),"reset kept a boundary change");
    Registry rejoin;
    require(rejoin.initialize(1,11,error)&&rejoin.observe(2,22,1,fresh,error)&&rejoin.commit_host(error),"rejoin setup failed");
    rejoin.departed(2);BoundaryChange heartbeat;
    require(!heartbeat.changed(rejoin),"heartbeat timeout inside a native step reached the binding read");
    heartbeat.boundary(rejoin);
    require(heartbeat.changed(rejoin),"heartbeat timeout stayed hidden after the tick boundary");
    require(rejoin.observe(2,22,2,fresh,error)&&rejoin.commit_host(error)&&!heartbeat.changed(rejoin),"recommitted roster still reported as changed");
    std::cout<<"local membership checks passed: "<<checks<<"\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"local membership check failed: "<<error.what()<<"\n";return 1;}
