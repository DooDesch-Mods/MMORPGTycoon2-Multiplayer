#pragma once
#include "vendor/nlohmann/json.hpp"
#include <cstdint>
#include <string>

// A Host whose ordered session fails tells every Client at once. Without it a Client keeps waiting for
// Host steps that never come and only the Host sees the failure.
namespace mt2mp::game::ordered_failure_notice {
inline constexpr uint8_t channel=15;
inline constexpr size_t max_cause=512;

struct Notice {
    uint64_t session=0;
    std::string cause;
    bool operator==(const Notice&)const=default;
};
inline bool valid(const Notice& notice){return notice.session&&!notice.cause.empty()&&notice.cause.size()<=max_cause;}
inline std::string encode(const Notice& notice){
    return nlohmann::json{{"version",1},{"type","ordered_failed"},{"session",notice.session},{"cause",notice.cause}}
        .dump(-1,' ',false,nlohmann::json::error_handler_t::replace);
}
inline bool decode(const uint8_t* bytes,uint32_t size,Notice& out,std::string& error){
    out={};
    if(!bytes||!size||size>4096){error="ordered failure notice size invalid";return false;}
    const auto value=nlohmann::json::parse(bytes,bytes+size,nullptr,false);
    if(!value.is_object()||value.size()!=4||!value.contains("version")||value.at("version")!=1||
       !value.contains("type")||value.at("type")!="ordered_failed"||
       !value.contains("session")||!value.at("session").is_number_unsigned()||
       !value.contains("cause")||!value.at("cause").is_string()){
        error="ordered failure notice schema differs";return false;
    }
    out={value.at("session").get<uint64_t>(),value.at("cause").get<std::string>()};
    if(!valid(out)){out={};error="ordered failure notice session or cause invalid";return false;}
    error.clear();return true;
}
inline std::string shorten(const std::string& cause){
    if(cause.empty())return "Host session failed without a cause";
    return cause.size()<=max_cause?cause:cause.substr(0,max_cause);
}

// Keeps the first Host notice of the current session; a later session never sees an older notice.
class Inbox {
public:
    bool accept(uint64_t sender,uint64_t local,uint64_t session,const uint8_t* bytes,uint32_t size,std::string& error){
        Notice notice;
        if(!decode(bytes,size,notice,error))return false;
        if(sender!=1||local<2||local>4){error="ordered failure notice requires the Host as sender and a Client as receiver";return false;}
        if(notice.session!=session){error="ordered failure notice belongs to another session";return false;}
        if(notice_.session!=session)notice_=notice;
        error.clear();return true;
    }
    bool received(uint64_t session,std::string& cause)const{
        if(!session||notice_.session!=session){cause.clear();return false;}
        cause=notice_.cause;return true;
    }
private:
    Notice notice_;
};

bool initialize(std::string& error);
// Host only: queues the notice to every Client of the current session. Logs the outcome.
void publish_host_failure(const std::string& cause);
// Client only: the Host failure notice of the current session, if one arrived.
bool host_failed(std::string& cause);
}
