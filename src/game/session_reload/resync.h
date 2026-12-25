#pragma once
#include "native_steps_draft.h"
#include "vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// A divergence on a running ordered session is repaired by a resync: the Host
// captures its held tick through the Framework, every peer loads those bytes
// and the session continues at the next tick.
namespace mt2mp::game::session_reload::resync {
// At most `limit` resyncs inside `window_ms`; the next divergence ends the session.
struct Policy {
    // A long game may need a few repairs. Only a world that keeps drifting apart ends the session.
    static constexpr size_t limit=4;
    static constexpr uint64_t window_ms=10ull*60*1000;
    std::deque<uint64_t> recent;
    void expire(uint64_t now){while(!recent.empty()&&now-recent.front()>=window_ms)recent.pop_front();}
    bool allowed(uint64_t now){expire(now);return recent.size()<limit;}
    void count(uint64_t now){expire(now);recent.push_back(now);}
    size_t used(uint64_t now){expire(now);return recent.size();}
    std::string refusal(uint64_t now){
        expire(now);
        return "resync limit reached ("+std::to_string(recent.size())+" within "+std::to_string(window_ms/60000)+" minutes)";
    }
};

inline constexpr size_t meta_limit=16*1024;
inline constexpr size_t bundle_keep=10;

inline std::string hex(const unsigned char* bytes,size_t count){
    static constexpr char digits[]="0123456789abcdef";
    std::string out;out.reserve(count*2);
    for(size_t i=0;i<count;++i){out+=digits[bytes[i]>>4];out+=digits[bytes[i]&15];}
    return out;
}
inline bool unhex(const std::string& text,std::string& out){
    if(text.size()%2)return false;
    const auto value=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;};
    out.assign(text.size()/2,'\0');
    for(size_t i=0;i<out.size();++i){
        const int high=value(text[i*2]),low=value(text[i*2+1]);
        if(high<0||low<0)return false;
        out[i]=char((high<<4)|low);
    }
    return true;
}
inline std::string nonce(const MT2FW_MT2_ResyncRecord& record){return std::string(record.nonce,strnlen(record.nonce,sizeof(record.nonce)));}

// The record a Host sends its Clients before Captured: it names the bytes each
// peer stages, and carries the small meta part the file distribution does not.
struct Packet {
    uint64_t session=0;
    std::string token,meta;
    MT2FW_MT2_ResyncRecord record{};
};
// Ordered keys keep "resync" first, which claims() relies on.
inline nlohmann::ordered_json encode(const Packet& value){
    const auto& r=value.record;
    return {{"resync",1},{"session",value.session},{"token",value.token},
        {"record",{{"session",r.session},{"world_epoch",r.world_epoch},{"tick",r.tick},{"object_id_counter",r.object_id_counter},
            {"default_rng",{r.default_rng[0],r.default_rng[1],r.default_rng[2],r.default_rng[3]}},{"default_rng_extra",r.default_rng_extra},
            {"save_bytes",r.save_bytes},{"meta_bytes",r.meta_bytes},
            {"save_sha256",hex(r.save_sha256,32)},{"meta_sha256",hex(r.meta_sha256,32)},{"nonce",nonce(r)}}},
        {"meta",hex(reinterpret_cast<const unsigned char*>(value.meta.data()),value.meta.size())}};
}
// True when the bytes are a resync packet, whatever its validity.
inline bool claims(const uint8_t* bytes,uint32_t size){
    static constexpr char prefix[]="{\"resync\":";
    return bytes&&size>=sizeof(prefix)-1&&std::memcmp(bytes,prefix,sizeof(prefix)-1)==0;
}
inline bool decode(const uint8_t* bytes,uint32_t size,Packet& out,std::string& error){
    if(!claims(bytes,size)||size>64*1024){error="resync packet prefix or length invalid";return false;}
    try{
        const auto value=nlohmann::json::parse(bytes,bytes+size);
        if(!value.is_object()||value.size()!=5||value.at("resync")!=1){error="resync packet fields differ";return false;}
        const auto& r=value.at("record");
        if(!r.is_object()||r.size()!=11){error="resync record fields differ";return false;}
        Packet packet;packet.session=value.at("session").get<uint64_t>();packet.token=value.at("token").get<std::string>();
        auto& record=packet.record;record.size=sizeof(record);record.version=MT2FW_MT2_RESYNC_RECORD_VERSION;
        record.session=r.at("session").get<uint64_t>();record.world_epoch=r.at("world_epoch").get<uint64_t>();
        record.tick=r.at("tick").get<uint64_t>();record.object_id_counter=r.at("object_id_counter").get<uint64_t>();
        const auto rng=r.at("default_rng").get<std::vector<uint64_t>>();
        if(rng.size()!=4){error="resync record Default RNG differs";return false;}
        std::copy(rng.begin(),rng.end(),record.default_rng);record.default_rng_extra=r.at("default_rng_extra").get<int32_t>();
        record.save_bytes=r.at("save_bytes").get<uint64_t>();record.meta_bytes=r.at("meta_bytes").get<uint64_t>();
        std::string save_sha,meta_sha,meta;
        const auto id=r.at("nonce").get<std::string>();
        if(!unhex(r.at("save_sha256").get<std::string>(),save_sha)||save_sha.size()!=32||
           !unhex(r.at("meta_sha256").get<std::string>(),meta_sha)||meta_sha.size()!=32||
           !unhex(value.at("meta").get<std::string>(),meta)||meta.size()!=record.meta_bytes||meta.size()>meta_limit||
           id.size()!=36||packet.token.size()!=36||!packet.session||!record.session||!record.tick||!record.save_bytes){
            error="resync record digest, meta, nonce or identity invalid";return false;
        }
        std::memcpy(record.save_sha256,save_sha.data(),32);std::memcpy(record.meta_sha256,meta_sha.data(),32);
        std::memcpy(record.nonce,id.data(),36);packet.meta=std::move(meta);
        out=std::move(packet);error.clear();return true;
    }catch(const std::exception& cause){error=std::string("resync packet decode: ")+cause.what();return false;}
}

// Writes the bundle that names the divergence before the resync replaces the
// diverged worlds, and keeps the newest `bundle_keep` of them.
inline std::filesystem::path write_bundle(const std::filesystem::path& directory,const std::string& stem,const nlohmann::json& bundle){
    std::filesystem::create_directories(directory);
    const auto target=directory/(stem+".json");
    {
        std::ofstream stream(target,std::ios::binary|std::ios::trunc);
        stream<<bundle.dump(2);
        if(!stream)throw std::runtime_error("resync report bundle write failed");
    }
    std::vector<std::filesystem::path> bundles;
    for(const auto& entry:std::filesystem::directory_iterator(directory)){
        const auto name=entry.path().filename().string();
        if(entry.is_regular_file()&&name.starts_with("resync-")&&name.ends_with(".json"))bundles.push_back(entry.path());
    }
    std::sort(bundles.begin(),bundles.end());
    while(bundles.size()>bundle_keep){std::filesystem::remove(bundles.front());bundles.erase(bundles.begin());}
    return target;
}
}
