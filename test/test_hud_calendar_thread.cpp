// PanelUpdate runs on the world loader thread once per load. That call must run the original
// alone, read no calendar state and report no failure while no Client calendar is bound.
#include "hud_calendar.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace hud=mt2mp::game::hud_time;
namespace {
int checks=0;
void need(bool good,const std::string& error){++checks;if(!good)throw std::runtime_error(error);}
constexpr uintptr_t image=0x140000000;
constexpr uint32_t game_thread=100,loader_thread=200;
uint32_t current_thread=game_thread;
int panel_calls=0,context_calls=0,reads_off_thread=0;
// Native prologue bytes that the reader and the calendar verify at initialization.
const std::vector<std::pair<uintptr_t,std::string>> memory{
    {image+0x6331d0,std::string("\x41\x57\x41\x56\x41\x55\x41\x54\x55\x57\x56\x53\x48\x83\xec\x78",16)},
    {image+0x58a2e0,std::string("\x57\x56\x53\x48\x83\xec\x20\x48\x8b\x05\xf2\x62\x0c\x01",14)},
    {image+0x587e80,std::string("\x41\x57\x41\x56\x41\x55\x41\x54\x55\x57\x56\x53\x48\x81\xec\xc8",16)},
    {image+0x211510,std::string("\x48\x8b\x05\x89\xa4\x1d\x01\x48\x85\xc0\x74\x25\xf3\x0f\x10\x40",16)},
    {image+0x25d250,std::string("\x41\x57\x41\x56\x41\x55\x41\x54\x55\x57\x56\x53\x48\x81\xec\x28\x05\x00\x00",19)},
    {image+0x633203,std::string("\xe8\x48\xa0\xc2\xff",5)},
    {image+0x633400,std::string("\x48\x83\xe9\x18\xe9\xc7\xfd\xff\xff",9)},
};
uint32_t thread_id(void*){return current_thread;}
bool read(void*,uintptr_t address,void* out,size_t bytes,std::string& error){
    if(current_thread!=game_thread)++reads_off_thread;
    for(const auto& [base,data]:memory)if(address>=base&&address+bytes<=base+data.size()){std::memcpy(out,data.data()+(address-base),bytes);return true;}
    error="unmapped";return false;
}
bool context(void*,hud::CalendarContext& out,std::string& error){++context_calls;out={};error.clear();return true;}
bool call_panel(void*,hud::OriginalPanelUpdate original,void* receiver,float dt,std::string&){original(receiver,dt);return true;}
void original_panel(void*,float){++panel_calls;}
void* original_formatter(void* result,void*){return result;}

void initialize(hud::Calendar& calendar){
    std::string error;
    need(calendar.initialize({image,game_thread,"7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb"},
        {nullptr,thread_id,read},{nullptr,context,call_panel},error),"calendar initialization failed: "+error);
    need(calendar.set_hook_mask(3,error),"hook mask refused: "+error);
}
void loader_thread_runs_original_alone(){
    hud::Calendar calendar;initialize(calendar);
    panel_calls=0;context_calls=0;reads_off_thread=0;current_thread=loader_thread;
    std::string error;int receiver=0;
    const bool ok=calendar.panel_update(&receiver,0.05f,original_panel,error);
    current_thread=game_thread;
    need(ok&&error.empty(),"loader thread PanelUpdate reported a failure: "+error);
    need(panel_calls==1,"loader thread PanelUpdate did not run the original once");
    need(context_calls==0&&reads_off_thread==0,"loader thread PanelUpdate read calendar state");
    const auto status=calendar.status();
    need(status.panel_foreign_thread==1&&status.panel_foreign_thread_id==loader_thread,"foreign PanelUpdate was not counted");
    need(status.error.empty()&&!status.locked,"foreign PanelUpdate left a calendar error");
}
void game_thread_unchanged(){
    hud::Calendar calendar;initialize(calendar);
    panel_calls=0;std::string error;int receiver=0;
    need(calendar.panel_update(&receiver,0.05f,original_panel,error)&&error.empty(),"game thread PanelUpdate failed: "+error);
    need(panel_calls==1&&calendar.status().panel_foreign_thread==0,"game thread PanelUpdate counted as foreign");
}
void loader_thread_formatter_keeps_original(){
    hud::Calendar calendar;initialize(calendar);
    reads_off_thread=0;current_thread=loader_thread;
    int out=0,clock=0;
    void* result=calendar.format(&out,&clock,0x633208,original_formatter);
    current_thread=game_thread;
    need(result==&out&&reads_off_thread==0,"loader thread formatter read calendar state");
    const auto status=calendar.status();
    need(status.formatter_substituted==0&&status.rejected==0&&status.error.empty(),"loader thread formatter changed the calendar");
}
}
int main(){
    try{loader_thread_runs_original_alone();game_thread_unchanged();loader_thread_formatter_keeps_original();}
    catch(const std::exception& failure){std::fprintf(stderr,"hud calendar thread test failed: %s\n",failure.what());return 1;}
    std::printf("hud calendar thread checks passed: %d\n",checks);return 0;
}
