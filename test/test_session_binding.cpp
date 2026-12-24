#include "mt2mp/net/session_binding.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net::session_binding;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
int main()try{
    Slots slots;std::string error;
    require(topology({55},55,slots,error)&&slots[1]==55&&mask(slots)==1,"solo Host topology rejected");
    require(topology({77,22,55},55,slots,error)&&slots==Slots{0,55,22,77,0},"physical slot mapping not canonical");
    const Slots joins{0,901,902,903,0};
    const Binding current{100,1000,slots,joins};
    const Build build{"0.1.0-beta.33","0.6.3",std::string(64,'a'),std::string(64,'b'),std::string(64,'c')};
    auto raw=encode(current,build);Binding decoded;
    require(decode(raw.dump(),build,decoded,error)&&decoded==current,"binding roundtrip changed physical identity");
    require(compare(current,100,slots)==Change::Same,"unchanged lobby restarted");
    auto after=slots;after[3]=0;
    require(compare(current,100,after)==Change::Members,"departure failed to request a world barrier");
    after=slots;after[4]=99;
    require(compare(current,100,after)==Change::Members,"late join failed to request a world barrier");
    after[1]=77;after[3]=55;
    require(compare(current,100,after)==Change::HostLost,"Steam Host migration silently resumed simulation");
    require(compare(current,101,slots)==Change::LobbyLost,"foreign lobby retained authority");
    require(names_join(current,77,903)&&!names_join(current,77,904),"list for an earlier stay taken for this one");
    require(!names_join(current,99,903)&&!names_join(current,0,0)&&!names_join(current,77,0),"player outside the Host's list adopted it");
    auto more=slots,fewer=slots;more[4]=99;fewer[3]=0;
    require(!start_blocked(true,false,slots,slots)&&!start_blocked(false,false,slots,slots),"unchanged lobby blocked the start");
    require(!start_blocked(true,false,slots,more)&&!start_blocked(false,false,slots,more),"a further player in the lobby ended the start for everyone");
    const Slots reordered{0,55,11,22,77};
    require(!start_blocked(true,false,slots,reordered),"a further player with a smaller account number ended the start for everyone");
    require(start_blocked(true,false,slots,fewer),"Host started a world for a player who left");
    require(!start_blocked(false,false,slots,fewer),"Client judged another Client's departure");
    require(start_blocked(true,true,slots,slots)&&start_blocked(false,true,slots,slots),"replaced epoch carried a new world");
    for(const auto& members:{std::vector<uint64_t>{},std::vector<uint64_t>{0,55},std::vector<uint64_t>{55,55},std::vector<uint64_t>{55,1,2,3,4}})
        require(!topology(members,55,slots,error)&&!error.empty(),"invalid physical topology admitted");
    const auto reject=[&](nlohmann::json value){return !decode(value.dump(),build,decoded,error)&&!error.empty();};
    for(const auto& bad:{nlohmann::json(-1),nlohmann::json(0),nlohmann::json(1.0),nlohmann::json(true),nlohmann::json("1000")}){
        auto value=raw;value["session"]=bad;require(reject(value),"invalid session epoch admitted");
    }
    const auto mixed=[&](const char* field,const std::string& actual,const std::string& expected){
        auto value=raw;value["build"][field]=actual;
        return reject(value)&&error==std::string(build_mismatch_prefix)+expected;
    };
    require(mixed("multiplayer","0.1.0-beta.34","Different builds: you have Multiplayer 0.1.0-beta.33, Framework 0.6.3; the host has Multiplayer 0.1.0-beta.34, Framework 0.6.3."),
        "mixed Multiplayer version admitted or not named");
    require(mixed("framework","0.6.2","Different builds: you have Multiplayer 0.1.0-beta.33, Framework 0.6.3; the host has Multiplayer 0.1.0-beta.33, Framework 0.6.2."),
        "mixed Framework version admitted or not named");
    require(mixed("game",std::string(64,'d'),"Your game version differs from the host's."),"mixed executable admitted or not named");
    require(mixed("plugin",std::string(64,'d'),"Your Multiplayer files differ from the host's. Reinstall the same release."),"mixed plugin bytes admitted");
    require(mixed("framework_file",std::string(64,'d'),"Your Framework files differ from the host's. Reinstall the same release."),"mixed Framework bytes admitted");
    auto modded=build;modded.game_data_sha256=std::string(64,'e');
    require(!raw["build"].contains("game_data")&&encode_build(modded).at("game_data")==modded.game_data_sha256,"changed game data not published");
    require(decode(encode(current,modded).dump(),modded,decoded,error)&&decoded==current,"equal changed game data refused");
    require(mixed("game_data",std::string(64,'e'),"A mod of the host changes game values or adds objects. Install the same mod with the same version and settings."),
        "Host with changed game data admitted or not named");
    require(!decode(raw.dump(),modded,decoded,error)&&error==std::string(build_mismatch_prefix)+
        "One of your mods changes game values or adds objects, and the host does not have it. Turn it off, or both use it with the same settings.",
        "changed game data against an unmodified Host admitted or not named");
    auto other_data=modded;other_data.game_data_sha256=std::string(64,'f');
    require(build_difference(modded,other_data,true)=="Your mods change game values or add objects differently from the host's. Use the same mods, versions and settings.",
        "different changed game data not named");
    for(const auto& bad:{nlohmann::json(""),nlohmann::json("ABC"),nlohmann::json(1)}){
        auto broken=raw;broken["build"]["game_data"]=bad;require(reject(broken),"malformed game data digest admitted");
    }
    auto value=raw;value["build"]["game"]="ABC";require(reject(value)&&error.find("format")!=std::string::npos,"malformed build digest admitted");
    value=raw;value["build"].erase("plugin");require(reject(value),"incomplete build identity admitted");
    value=raw;value["build"]["extra"]="x";require(reject(value),"unknown build field admitted");
    const nlohmann::json legacy={{"revision",3},{"lobby",100},{"session",1000},{"host",55},{"mod","0.1.0-beta.34"},{"game","x"},{"slots",slots}};
    require(reject(legacy)&&error==std::string(build_mismatch_prefix)+"Different builds: you have Multiplayer 0.1.0-beta.33; the host has Multiplayer 0.1.0-beta.34.",
        "revision 3 Host with another release not named");
    auto same_label=legacy;same_label["mod"]="0.1.0-beta.33";
    require(reject(same_label)&&error==std::string(build_mismatch_prefix)+"Your Multiplayer files differ from the host's. Reinstall the same release.",
        "revision 3 Host with the same release label not refused");
    value=raw;value["revision"]=1;require(reject(value)&&error=="Steam binding protocol differs","old fixed-membership protocol admitted");
    value=raw;value["revision"]=5.0;require(reject(value),"floating-point protocol revision admitted");
    require(build_difference(build,build,true).empty()&&build_mismatch(build,build,false).empty(),"equal builds reported a difference");
    auto client=build;client.game_sha256=std::string(64,'e');
    require(build_difference(build,client,false)=="Your game version differs from the other player's.","Client side text does not name the other player");
    require(complete(build)&&!complete(Build{}),"build completeness check wrong");
    value=raw;value["slots"][0]=1;require(reject(value),"reserved slot admitted");
    value=raw;value["slots"][2]=55;require(reject(value),"duplicate physical sender admitted");
    value=raw;value["host"]=22;require(reject(value),"metadata Host differs from physical Host slot");
    value=raw;value["joins"][2]=0;require(reject(value),"member without its join number admitted");
    value=raw;value["joins"][4]=904;require(reject(value),"join number of a free slot admitted");
    value=raw;value["joins"]=nlohmann::json::array({0,901});require(reject(value),"short join list admitted");
    value=raw;value.erase("joins");require(reject(value),"binding without joins admitted");
    require(parse_join("18446744073709551615")==UINT64_MAX&&!parse_join("18446744073709551616")&&!parse_join("")&&!parse_join("12a")&&!parse_join("-1"),"join number parser");
    value=raw;value["extra"]=1;require(reject(value),"unknown binding field admitted");
    require(!decode(std::string(2049,'x'),build,decoded,error),"oversized metadata admitted");
    std::cout<<checks<<" actual membership/epoch codec cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
