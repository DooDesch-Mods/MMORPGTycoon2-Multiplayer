#include "mt2mp/core/lab_access.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::lab_access;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    const std::string token(32,'a');
    const auto player=grant(false,"",false);
    require(!player.diagnostics&&!player.loopback_transport,"player profile unlocked a lab hook");
    require(describe(player).find("mailbox, probe operations and pointer input off")!=std::string::npos,"player log line does not name the closed hooks");
    require(!grant(false,token,true).diagnostics,"a token without a test profile unlocked the lab hooks");
    const auto steam_lab=grant(true,token,false);
    require(steam_lab.diagnostics&&!steam_lab.loopback_transport,"Steam lab profile not unlocked or switched to loopback");
    const auto loopback_lab=grant(true,token,true);
    require(loopback_lab.diagnostics&&loopback_lab.loopback_transport,"loopback lab profile not unlocked");
    require(describe(loopback_lab).find("transport=loopback")!=std::string::npos,"lab log line does not name the transport");
    for(const auto* bad:{"","0123456789abcdef0123456789abcde","0123456789abcdef0123456789abcdef0","0123456789ABCDEF0123456789abcdef","0123456789abcdeg0123456789abcdef"})
        require(!grant(true,bad,true).diagnostics,"malformed launcher token unlocked the lab hooks");
    std::cout<<checks<<" lab access cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
