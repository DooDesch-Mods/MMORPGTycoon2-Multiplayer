#include "coop_cursor/notice.h"
#include <iostream>
#include <stdexcept>
#include <string>
using mt2mp::game::coop_cursor::NoticeSchedule;
unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause);}

int main(){
    try{
        NoticeSchedule notice;
        require(!notice.visible()&&!notice.hide_due(0)&&!notice.hide_due(UINT64_MAX/2),"idle notice wants to hide");
        notice.shown(1000);
        require(notice.visible(),"shown notice is not visible");
        require(!notice.hide_due(1000)&&!notice.hide_due(3999),"notice hides before 3 s");
        require(notice.hide_due(4000)&&notice.hide_due(9000),"notice stays after 3 s");
        notice.shown(3500);
        require(!notice.hide_due(4000)&&!notice.hide_due(6499)&&notice.hide_due(6500),"repeat notice did not restart its 3 s");
        notice.hidden();
        require(!notice.visible()&&!notice.hide_due(10000),"hidden notice still wants to hide");
        std::cout<<checks<<" co-op notice checks passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<" checks: "<<error.what()<<'\n';return 1;}
}
