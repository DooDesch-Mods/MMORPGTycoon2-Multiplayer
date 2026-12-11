#pragma once
#include "vendor/nlohmann/json.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

// Hashes that peers compare to find the first point where their worlds differ. Each part is
// hashed on its own, so a mismatch names the part. Pure data; the native reader is separate.
namespace mt2mp::action_session::tick_commands::state_digest {
struct Hash {
    uint64_t value=1469598103934665603ull; // FNV-1a
    Hash& bytes(const void* data,size_t size){
        const auto* byte=static_cast<const unsigned char*>(data);
        for(size_t i=0;i<size;++i){value^=byte[i];value*=1099511628211ull;}
        return *this;
    }
    template<class T>Hash& add(const T& item){
        static_assert(std::has_unique_object_representations_v<T>,"hash only padding-free integer data");
        return bytes(&item,sizeof(item));
    }
};
// Per-tick world digest.
enum Component : size_t {GlobalRng,RegionRng,IdCounters,Cash,Clock,ObjectCounts,component_count};
inline constexpr std::array<const char*,component_count> component_names{
    "global_rng","region_rng","id_counters","cash","clock","object_counts"};
inline constexpr uint8_t all_components=uint8_t((1u<<component_count)-1);
struct Digest {
    // Bit per component that this peer could read.
    uint8_t present=0;
    std::array<uint64_t,component_count> values{};
    void set(Component component,uint64_t value){values[component]=value;present|=uint8_t(1u<<component);}
    bool has(size_t component)const{return (present&(1u<<component))!=0;}
    bool operator==(const Digest&)const=default;
};
inline void append_name(std::string& list,const char* name){if(!list.empty())list+=',';list+=name;}
// Names of the components that both peers read and that differ. Empty when none do.
inline std::string difference(const Digest& left,const Digest& right){
    std::string out;
    for(size_t i=0;i<component_count;++i)if(left.has(i)&&right.has(i)&&left.values[i]!=right.values[i])append_name(out,component_names[i]);
    return out;
}
inline std::string hex(uint64_t value){
    std::string out(16,'0');
    for(size_t i=16;i--;value>>=4)out[i]="0123456789abcdef"[value&15];
    return out;
}
inline nlohmann::json json(const Digest& digest){
    nlohmann::json out=nlohmann::json::object();
    for(size_t i=0;i<component_count;++i)out[component_names[i]]=digest.has(i)?nlohmann::json(hex(digest.values[i])):nlohmann::json(nullptr);
    return out;
}

// Sections of the covered save witness, in wire order.
inline constexpr size_t section_count=14;
inline constexpr std::array<const char*,section_count> section_names{
    "default_rng","default_rng_extra","clock","ledger","developers","subscribers","logged_in_subscribers",
    "finished_tasks","root_npcs","region_rng","development_project","region_construction","root_buildings","path_graph"};
// Zero marks a section that the observation does not contain.
using Sections=std::array<uint64_t,section_count>;
inline Sections section_hashes(const nlohmann::json& observation){
    Sections out{};
    if(!observation.is_object()||!observation.contains("canonical"))return out;
    const auto& canonical=observation.at("canonical");
    const auto put=[&](size_t index,const nlohmann::json& owner,const char* key){
        if(!owner.is_object()||!owner.contains(key))return;
        const auto text=owner.at(key).dump();out[index]=Hash{}.bytes(text.data(),text.size()).value;
    };
    // The first nine section names are the witness keys themselves.
    for(size_t i=0;i<9;++i)put(i,canonical,section_names[i]);
    put(9,canonical,"regions");
    put(10,canonical,"development_project");
    if(canonical.is_object()&&canonical.contains("static_construction")){
        const auto& construction=canonical.at("static_construction");
        put(11,construction,"regions");put(12,construction,"root_buildings");put(13,construction,"path_graph");
    }
    return out;
}
inline std::string difference(const Sections& left,const Sections& right){
    std::string out;
    for(size_t i=0;i<section_count;++i)if(left[i]!=right[i])append_name(out,section_names[i]);
    return out;
}
}
