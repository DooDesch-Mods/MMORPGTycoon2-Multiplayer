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
    // A running session goes on without a Client that left.
    Registry running;
    require(running.initialize(1,11,error)&&running.observe(2,22,1,fresh,error)&&running.observe(3,33,1,fresh,error)&&running.commit_host(error)&&running.mask()==7,"three member setup failed");
    require(!running.retain(3,error),"a present member was taken out");
    running.departed(3);
    BoundaryChange held;held.boundary(running,true);
    require(!held.changed(running)&&held.retirement_mask()==7,"a held back departure reached the binding read");
    require(running.changed()&&!running.joined()&&running.retain(3,error)&&running.mask()==3&&!running.changed()&&running.generation()==1,"departed member stayed in the running roster");
    running.undo_retain();
    require(running.mask()==7&&running.changed(),"refused smaller roster was kept");
    require(running.cohort(true)==Slots{0,11,22,33,0}&&running.cohort(false)==Slots{0,11,22,0,0},"Host hides a departure only while it is held back");
    require(running.retain(3,error)&&!running.retain(2,error)&&!running.retain(3,error),"roster lost its Host or repeated a departure");
    require(running.observe(3,44,1,fresh,error)&&running.changed()&&running.joined(),"returning player needs no new roster");
    Registry client;
    require(client.initialize(2,22,error)&&client.observe(1,11,1,fresh,error)&&client.stage(1,{0,11,22,33,0},error)&&client.adopt_client(error)&&client.mask()==7,"Client setup failed");
    require(client.cohort(false)==Slots{0,11,22,33,0},"Client of three does not know the process of the other Client");
    require(client.retain(3,error)&&client.mask()==3,"Client kept the departed member");
    require(client.cohort(false)==Slots{0,11,22,0,0},"Client still counts the departed member");
    require(client.stage(1,{0,11,22,33,0},error)&&client.stage(1,{0,11,22,0,0},error),"Host roster of the same session was refused after the departure");
    require(!client.stage(1,{0,11,55,0,0},error),"replaced member accepted without a new generation");
    std::cout<<"local membership checks passed: "<<checks<<"\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"local membership check failed: "<<error.what()<<"\n";return 1;}
