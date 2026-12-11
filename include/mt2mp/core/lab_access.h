#pragma once
#include <string>
#include <string_view>

namespace mt2mp::lab_access {
// Lab and players run the same DLL. The lab launcher writes a test configuration with a 32-hex
// session token into an isolated profile; only that profile unlocks the diagnostic mailbox, its probe
// operations and pointer input. A player profile has no test configuration, so every lab hook stays
// closed. The transport choice (loopback relay or Steam) is separate and never unlocks anything.
struct Grant {
    bool diagnostics=false;
    bool loopback_transport=false;
};
inline bool launcher_token(std::string_view token){
    if(token.size()!=32)return false;
    for(const char c:token)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
inline Grant grant(bool test_profile,std::string_view token,bool loopback){
    const bool unlocked=test_profile&&launcher_token(token);
    return {unlocked,unlocked&&loopback};
}
inline std::string describe(const Grant& grant){
    if(!grant.diagnostics)return "lab hooks closed: no launcher test profile; mailbox, probe operations and pointer input off";
    return std::string("lab hooks unlocked by the launcher test profile; transport=")+(grant.loopback_transport?"loopback":"steam");
}
}
