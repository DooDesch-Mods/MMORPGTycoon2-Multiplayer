#pragma once
#include <cstdint>

namespace mt2mp::game::coop_cursor {
// A local, timed notice marker: shown once at the cursor, hidden after its duration.
// A new notice while one is shown restarts the duration at the new position.
class NoticeSchedule {
public:
    static constexpr uint64_t duration_ms=3000;
    void shown(uint64_t now){until_=now+duration_ms;visible_=true;}
    bool hide_due(uint64_t now)const{return visible_&&now>=until_;}
    void hidden(){visible_=false;until_=0;}
    bool visible()const{return visible_;}
private:
    uint64_t until_=0;
    bool visible_=false;
};
}
