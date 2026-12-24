#pragma once
#include "vendor/nlohmann/json.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mt2mp::net::session_binding {
using Slots=std::array<uint64_t,5>;
struct Binding {
    uint64_t lobby=0,session=0;
    Slots slots{};
    // One random number per joining of the lobby and slot. A player who left and came back, even with a new
    // process, shows another number, so an epoch made for the earlier stay is not taken for the new one.
    Slots joins{};
    bool operator==(const Binding&)const=default;
};
inline bool valid(const Slots& slots){
    if(slots[0]||!slots[1])return false;
    std::vector<uint64_t> members;
    for(size_t i=1;i<slots.size();++i)if(slots[i])members.push_back(slots[i]);
    std::sort(members.begin(),members.end());
    return std::adjacent_find(members.begin(),members.end())==members.end();
}
// Every occupied slot names its join, every free slot is 0.
inline bool joins_complete(const Slots& slots,const Slots& joins){
    for(size_t i=0;i<slots.size();++i)if(!slots[i]!=!joins[i])return false;
    return true;
}
inline uint64_t parse_join(const std::string& text){
    if(text.empty()||text.size()>20)return 0;
    uint64_t value=0;
    for(const char c:text){
        if(c<'0'||c>'9'||value>(UINT64_MAX-uint64_t(c-'0'))/10)return 0;
        value=value*10+uint64_t(c-'0');
    }
    return value;
}
inline uint8_t mask(const Slots& slots){
    uint8_t result=0;
    for(size_t i=1;i<slots.size();++i)if(slots[i])result|=uint8_t(1u<<(i-1));
    return result;
}
// The members a slot mask leaves over.
inline Slots remaining(Slots slots,uint8_t kept){
    for(size_t i=1;i<slots.size();++i)if(!(kept&(1u<<(i-1))))slots[i]=0;
    return slots;
}
// Slots follow the order of the account IDs, so a departure can move the other players' slots.
inline bool same_members(Slots a,Slots b){std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());return a==b;}
inline bool topology(std::vector<uint64_t> members,uint64_t host,Slots& out,std::string& error){
    out={};
    if(members.empty()||members.size()>4||!host||std::find(members.begin(),members.end(),host)==members.end()){
        error="Steam lobby requires its Host and at most3 other members";return false;
    }
    std::sort(members.begin(),members.end());
    if(!members.front()||std::adjacent_find(members.begin(),members.end())!=members.end()){
        error="Steam lobby physical members contain zero or duplicate IDs";return false;
    }
    Slots slots{};slots[1]=host;size_t index=2;
    for(auto member:members)if(member!=host)slots[index++]=member;
    out=slots;error.clear();return true;
}
// What both sides compare before any world is shared. Versions are the release labels;
// the digests are SHA-256 of the loaded plugin DLL, MT2Framework.dll and MT2.exe files.
// game_data is the Framework's digest of all game values that mods changed and
// of the objects they added, empty without such a mod.
struct Build {
    std::string multiplayer,framework,plugin_sha256,framework_sha256,game_sha256,game_data_sha256;
    bool operator==(const Build&)const=default;
};
// A failure cause with this prefix carries a finished player text after it.
inline constexpr std::string_view build_mismatch_prefix="Build mismatch: ";
inline bool sha256_text(const std::string& value){
    return value.size()==64&&std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline bool version_text(const std::string& value){
    return !value.empty()&&value.size()<=40&&std::all_of(value.begin(),value.end(),[](char c){
        return (c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='.'||c=='-'||c=='+';});
}
inline bool complete(const Build& build){
    return version_text(build.multiplayer)&&version_text(build.framework)&&sha256_text(build.plugin_sha256)&&
        sha256_text(build.framework_sha256)&&sha256_text(build.game_sha256)&&
        (build.game_data_sha256.empty()||sha256_text(build.game_data_sha256));
}
inline nlohmann::json encode_build(const Build& build){
    nlohmann::json value={{"multiplayer",build.multiplayer},{"framework",build.framework},{"plugin",build.plugin_sha256},
        {"framework_file",build.framework_sha256},{"game",build.game_sha256}};
    // Left out for the unmodified game, so releases without this field still read each other's versions.
    if(!build.game_data_sha256.empty())value["game_data"]=build.game_data_sha256;
    return value;
}
inline bool decode_build(const nlohmann::json& value,Build& out,std::string& error){
    const bool changed_data=value.is_object()&&value.contains("game_data");
    if(!value.is_object()||value.size()!=(changed_data?6u:5u)){error="build identity exact fields required";return false;}
    if(changed_data&&(!value.at("game_data").is_string()||value.at("game_data").get_ref<const std::string&>().empty())){
        error="build identity field empty or not text: game_data";return false;
    }
    for(const char* key:{"multiplayer","framework","plugin","framework_file","game"})
        if(!value.contains(key)||!value.at(key).is_string()){error=std::string("build identity field missing or not text: ")+key;return false;}
    Build candidate{value.at("multiplayer").get<std::string>(),value.at("framework").get<std::string>(),value.at("plugin").get<std::string>(),
        value.at("framework_file").get<std::string>(),value.at("game").get<std::string>(),
        changed_data?value.at("game_data").get<std::string>():std::string()};
    if(!complete(candidate)){error="build identity value format invalid";return false;}
    out=candidate;error.clear();return true;
}
// Player text that names which side differs; empty when both builds are equal.
inline std::string build_difference(const Build& local,const Build& remote,bool remote_is_host){
    if(local==remote)return {};
    const std::string other=remote_is_host?"the host":"the other player",others=remote_is_host?"the host's":"the other player's";
    if(local.multiplayer!=remote.multiplayer||local.framework!=remote.framework)
        return "Different builds: you have Multiplayer "+local.multiplayer+", Framework "+local.framework+"; "+other+
            " has Multiplayer "+remote.multiplayer+", Framework "+remote.framework+".";
    if(local.game_sha256!=remote.game_sha256)return "Your game version differs from "+others+".";
    if(local.plugin_sha256!=remote.plugin_sha256)return "Your Multiplayer files differ from "+others+". Reinstall the same release.";
    if(local.framework_sha256!=remote.framework_sha256)return "Your Framework files differ from "+others+". Reinstall the same release.";
    if(local.game_data_sha256.empty())return "A mod of "+other+" changes game values or adds objects. Install the same mod with the same version and settings.";
    if(remote.game_data_sha256.empty())return "One of your mods changes game values or adds objects, and "+other+" does not have it. Turn it off, or both use it with the same settings.";
    return "Your mods change game values or add objects differently from "+others+". Use the same mods, versions and settings.";
}
inline std::string build_mismatch(const Build& local,const Build& remote,bool remote_is_host){
    const auto difference=build_difference(local,remote,remote_is_host);
    return difference.empty()?difference:std::string(build_mismatch_prefix)+difference;
}
inline constexpr int binding_revision=5;
inline nlohmann::json encode(const Binding& binding,const Build& build){
    return {{"revision",binding_revision},{"lobby",binding.lobby},{"session",binding.session},{"host",binding.slots[1]},
        {"build",encode_build(build)},{"slots",binding.slots},{"joins",binding.joins}};
}
inline bool decode(const std::string& text,const Build& local,Binding& out,std::string& error){
    try{
        if(text.empty()||text.size()>2048){error="Steam binding metadata length outside1..2048";return false;}
        const auto value=nlohmann::json::parse(text);
        if(!value.is_object()){error="Steam binding metadata exact fields required";return false;}
        if(!value.contains("revision")||!value.at("revision").is_number_integer()||value.at("revision")!=binding_revision){
            // Hosts before revision 4 published only their release label as "mod".
            if(value.contains("mod")&&value.at("mod").is_string()){
                const auto host=value.at("mod").get<std::string>();
                error=std::string(build_mismatch_prefix)+(host==local.multiplayer?
                    std::string("Your Multiplayer files differ from the host's. Reinstall the same release."):
                    "Different builds: you have Multiplayer "+local.multiplayer+"; the host has Multiplayer "+
                        (version_text(host)?host:std::string("unknown"))+".");
                return false;
            }
            error="Steam binding protocol differs";return false;
        }
        if(value.size()!=7){error="Steam binding metadata exact fields required";return false;}
        for(const char* key:{"revision","lobby","session","host","build","slots","joins"})
            if(!value.contains(key)){error=std::string("Steam binding metadata missing ")+key;return false;}
        Build remote;
        if(!decode_build(value.at("build"),remote,error)){error="Steam binding "+error;return false;}
        if(const auto mismatch=build_mismatch(local,remote,true);!mismatch.empty()){error=mismatch;return false;}
        const auto integer=[](const nlohmann::json& number,uint64_t& result){
            if(!number.is_number_integer()||(!number.is_number_unsigned()&&number.get<int64_t>()<0))return false;
            result=number.get<uint64_t>();return true;
        };
        Binding candidate;uint64_t host=0;
        if(!integer(value.at("lobby"),candidate.lobby)||!candidate.lobby||!integer(value.at("session"),candidate.session)||!candidate.session||
           !integer(value.at("host"),host)||!host){error="Steam binding lobby/session/Host integer invalid";return false;}
        const auto read=[&](const char* key,Slots& target){
            const auto& entries=value.at(key);
            if(!entries.is_array()||entries.size()!=target.size()){error=std::string("Steam binding exact five entries required in ")+key;return false;}
            for(size_t i=0;i<target.size();++i)if(!integer(entries[i],target[i])){error=std::string("Steam binding integer invalid in ")+key;return false;}
            return true;
        };
        if(!read("slots",candidate.slots)||!read("joins",candidate.joins))return false;
        if(!valid(candidate.slots)||host!=candidate.slots[1]){error="Steam binding Host/physical slots invalid";return false;}
        if(!joins_complete(candidate.slots,candidate.joins)){error="Steam binding joins do not match its slots";return false;}
        out=candidate;error.clear();return true;
    }catch(const std::exception& cause){error=std::string("Steam binding decode: ")+cause.what();return false;}
}
// Whether the Host's list counts this stay of the account. Metadata from before the join can already list the
// account of an earlier stay.
inline bool names_join(const Binding& published,uint64_t account,uint64_t join){
    if(!account||!join)return false;
    for(size_t i=1;i<published.slots.size();++i)if(published.slots[i]==account)return published.joins[i]==join;
    return false;
}
// Whether an epoch can no longer carry the world that is about to start. The Host's list decides who takes
// part: a further player in the lobby waits for the next epoch. Only the Host judges a departure, because a
// Client's own view of the lobby can be ahead of that list.
inline bool start_blocked(bool host,bool replaced,const Slots& epoch,const Slots& observed){
    return replaced||(host&&std::any_of(epoch.begin()+1,epoch.end(),[&](uint64_t id){
        return id&&std::find(observed.begin()+1,observed.end(),id)==observed.end();}));
}
enum class Change {Same,Members,HostLost,LobbyLost};
inline Change compare(const Binding& current,uint64_t actual_lobby,const Slots& actual){
    if(!actual_lobby||actual_lobby!=current.lobby)return Change::LobbyLost;
    if(!valid(actual)||actual[1]!=current.slots[1])return Change::HostLost;
    return actual==current.slots?Change::Same:Change::Members;
}
}
