#include "ordered_failure_notice.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::game::ordered_failure_notice;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
bool feed(Inbox& inbox,uint64_t sender,uint64_t local,uint64_t session,const std::string& raw,std::string& error){
    return inbox.accept(sender,local,session,reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),error);
}
int main()try{
    std::string error,cause;Notice decoded;
    const Notice notice{77,"Step proof callback failed"};
    const auto raw=encode(notice);
    require(decode(reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),decoded,error)&&decoded==notice,"notice roundtrip changed");
    for(const auto& bad:{std::string("{}"),std::string("[]"),std::string("not json"),
            nlohmann::json{{"version",2},{"type","ordered_failed"},{"session",77},{"cause","x"}}.dump(),
            nlohmann::json{{"version",1},{"type","host_left"},{"session",77},{"cause","x"}}.dump(),
            nlohmann::json{{"version",1},{"type","ordered_failed"},{"session",0},{"cause","x"}}.dump(),
            nlohmann::json{{"version",1},{"type","ordered_failed"},{"session",77},{"cause",""}}.dump(),
            nlohmann::json{{"version",1},{"type","ordered_failed"},{"session",77},{"cause",std::string(513,'x')}}.dump(),
            nlohmann::json{{"version",1},{"type","ordered_failed"},{"session",77},{"cause","x"},{"extra",1}}.dump()})
        require(!decode(reinterpret_cast<const uint8_t*>(bad.data()),uint32_t(bad.size()),decoded,error)&&!error.empty(),"invalid notice admitted");
    require(shorten(std::string(900,'y')).size()==max_cause&&shorten("")=="Host session failed without a cause","cause shortening differs");

    Inbox inbox;
    require(!inbox.received(77,cause),"empty inbox reported a failure");
    require(!feed(inbox,2,1,77,raw,error),"Client sender admitted as Host");
    require(!feed(inbox,1,1,77,raw,error),"Host admitted its own notice");
    require(!feed(inbox,1,2,78,raw,error)&&!inbox.received(78,cause),"notice of another session admitted");
    require(feed(inbox,1,2,77,raw,error)&&inbox.received(77,cause)&&cause==notice.cause,"Host notice not delivered to the Client");
    require(feed(inbox,1,2,77,encode({77,"second"}),error)&&inbox.received(77,cause)&&cause==notice.cause,"later notice replaced the first cause");
    require(!inbox.received(78,cause)&&cause.empty(),"old session notice reached a new session");
    require(feed(inbox,1,3,78,encode({78,"next"}),error)&&inbox.received(78,cause)&&cause=="next","new session notice not delivered");
    std::cout<<"ordered failure notice checks passed: "<<checks<<"\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"ordered failure notice check failed: "<<error.what()<<"\n";return 1;}
