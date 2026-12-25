#pragma once
#include <cstdint>
#include <string>
namespace mt2mp::game::developer_staff::construction {
// The game keeps a construction Job in its queue after the Building is gone and drops it when a Developer takes it.
// Loading an older world removes objects and leaves such Jobs behind. The weak proxy alone tells the difference: the
// Building pointer next to it can still name freed memory.
template<class Job,class Read>bool expired_job(const Job& job,const Read& read,bool& expired,std::string& error){
    expired=false;if(job.type!=1)return true;
    if(!job.building_proxy){expired=!job.building;return true;}
    uintptr_t weak=0;if(!read(job.building_proxy,&weak,sizeof(weak),error))return false;
    expired=!weak;return true;
}
}
