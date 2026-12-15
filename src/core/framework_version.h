#pragma once
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

// cmake/framework_pin.cmake sets these from the Framework tag in .github/framework-sdk.json.
#if !defined(MT2MP_FRAMEWORK_MAJOR) || !defined(MT2MP_FRAMEWORK_MINOR) || !defined(MT2MP_FRAMEWORK_PATCH)
#error "MT2MP_FRAMEWORK_MAJOR/MINOR/PATCH are not defined; build through CMake"
#endif
#define MT2MP_FRAMEWORK_TEXT2(value) #value
#define MT2MP_FRAMEWORK_TEXT(value) MT2MP_FRAMEWORK_TEXT2(value)
#define MT2MP_FRAMEWORK_REQUIRED "Framework " MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MAJOR) "." \
    MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MINOR) "." MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_PATCH) " or newer required: "

namespace mt2mp::framework_version {
using Parts=std::array<uint16_t,4>;
// Reads the file and product versions from a VS_VERSION_INFO resource; reason names the defect.
inline bool fixed_resource_versions(const void* resource,size_t bytes,Parts& file,Parts& product,const char*& reason){
    constexpr char16_t key[]=u"VS_VERSION_INFO";
    constexpr size_t fixed_offset=(6+sizeof(key)+3)&~size_t(3);
    constexpr size_t fixed_size=52;
    if(!resource||bytes<fixed_offset+fixed_size){reason="missing or truncated loaded version resource";return false;}
    const auto* raw=static_cast<const unsigned char*>(resource);
    uint16_t length=0,value_length=0,type=0;
    std::memcpy(&length,raw,2);std::memcpy(&value_length,raw+2,2);std::memcpy(&type,raw+4,2);
    if(length<fixed_offset+fixed_size||length>bytes||value_length!=fixed_size||type!=0||std::memcmp(raw+6,key,sizeof(key))!=0){
        reason="malformed loaded version resource";return false;
    }
    std::array<uint32_t,6> fields{};std::memcpy(fields.data(),raw+fixed_offset,sizeof(fields));
    if(fields[0]!=0xfeef04bdu||fields[1]!=0x00010000u){reason="invalid fixed version information";return false;}
    const auto parts=[](uint32_t high,uint32_t low){return Parts{uint16_t(high>>16),uint16_t(high),uint16_t(low>>16),uint16_t(low)};};
    file=parts(fields[2],fields[3]);product=parts(fields[4],fields[5]);return true;
}
inline bool fixed_resource_at_least(const void* resource,size_t bytes,std::string& error){
    Parts file{},product{};const char* reason=nullptr;
    if(!fixed_resource_versions(resource,bytes,file,product,reason)){error=std::string(MT2MP_FRAMEWORK_REQUIRED)+reason;return false;}
    constexpr Parts minimum{MT2MP_FRAMEWORK_MAJOR,MT2MP_FRAMEWORK_MINOR,MT2MP_FRAMEWORK_PATCH,0};
    if(file<minimum||product<minimum){error=std::string(MT2MP_FRAMEWORK_REQUIRED)+"loaded Framework version is too old";return false;}
    error.clear();return true;
}
inline bool loaded_resource(HMODULE module,const void*& data,size_t& bytes,std::string& error){
    if(!module){error=MT2MP_FRAMEWORK_REQUIRED "loaded module is absent";return false;}
    const auto resource=FindResourceW(module,MAKEINTRESOURCEW(1),MAKEINTRESOURCEW(16));
    if(!resource){error=MT2MP_FRAMEWORK_REQUIRED "loaded version resource is absent";return false;}
    bytes=SizeofResource(module,resource);const auto loaded=LoadResource(module,resource);
    data=loaded?LockResource(loaded):nullptr;return true;
}
inline bool loaded_module_at_least(HMODULE module,std::string& error){
    const void* data=nullptr;size_t bytes=0;
    return loaded_resource(module,data,bytes,error)&&fixed_resource_at_least(data,bytes,error);
}
// "major.minor.patch" of the loaded Framework file version, as players see it in release names.
inline bool loaded_module_version(HMODULE module,std::string& version,std::string& error){
    const void* data=nullptr;size_t bytes=0;Parts file{},product{};const char* reason=nullptr;
    if(!loaded_resource(module,data,bytes,error))return false;
    if(!fixed_resource_versions(data,bytes,file,product,reason)){error=std::string("Framework version unreadable: ")+reason;return false;}
    version=std::to_string(file[0])+"."+std::to_string(file[1])+"."+std::to_string(file[2]);
    error.clear();return true;
}
// The player-facing notice of the locked mode that a too-old Framework starts.
inline std::string too_old_notice(HMODULE module){
    std::string installed,ignored;
    if(!loaded_module_version(module,installed,ignored))installed="unknown";
    return "Multiplayer needs Framework " MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MAJOR) "." MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MINOR) "."
        MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_PATCH) " or newer. Installed: "+installed+".";
}
// The player-facing cause when the loaded Framework lacks a service this build was made for.
inline std::string service_mismatch(HMODULE module,const std::string& detail){
    std::string installed,ignored;
    if(!loaded_module_version(module,installed,ignored))installed="unknown";
    return "Multiplayer needs Framework " MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MAJOR) "." MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_MINOR) "."
        MT2MP_FRAMEWORK_TEXT(MT2MP_FRAMEWORK_PATCH) ". Installed: "+installed+" ("+detail+").";
}
}
