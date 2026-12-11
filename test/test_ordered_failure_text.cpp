#include "ordered_failure_text.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::game::native_lobby;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    namespace binding=mt2mp::net::session_binding;
    const binding::Build host{"1.2.0-beta.34","0.6.2",std::string(64,'a'),std::string(64,'b'),std::string(64,'c')};
    auto client=host;client.multiplayer="1.2.0-beta.33";
    const auto mismatch=binding::build_mismatch(client,host,true);
    require(ordered_failure_text("Ordered session disconnected: "+mismatch,"receiving_world")==
        "Different builds: you have Multiplayer 1.2.0-beta.33, Framework 0.6.2; the host has Multiplayer 1.2.0-beta.34, Framework 0.6.2.",
        "build mismatch text lost or kept the internal cause");
    require(ordered_failure_text("Host ended the selected ordered session","running")=="The host left the session.","host departure text");
    require(ordered_failure_text("Steam original Host or lobby lost; session ended","loading_shared_world")=="The host left the session.","Steam host loss text");
    require(ordered_failure_text("Ordered session disconnected: Steam connection to the host lost: no packet for 10012 ms","running")==
        "Connection to the host was lost.","heartbeat loss text");
    require(ordered_failure_text("Steam handshake timed out ACK mask=1 required=3","selected")=="Connection to the host was lost.","handshake text");
    require(ordered_failure_text("bootstrap witness differs","waiting_for_matching_worlds")=="The shared worlds did not match. Use Report to send the details.","world mismatch text");
    require(ordered_failure_text("native open failed code=5","loading_shared_world")=="Loading the shared world failed. Use Report to send the details.","load text");
    require(ordered_failure_text("Controller lock","running")=="The session stopped because of an error. Use Report to send the details.","generic text");
    for(const auto* phase:{"selected","receiving_world","waiting_for_seed","waiting_for_verified_files","loading_shared_world","waiting_for_native_bootstrap"})
        require(loading_phase(phase),"loading phase not recognised");
    require(!loading_phase("running")&&!loading_phase("waiting_for_matching_worlds"),"non-loading phase counted as loading");
    std::cout<<checks<<" ordered failure text cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
