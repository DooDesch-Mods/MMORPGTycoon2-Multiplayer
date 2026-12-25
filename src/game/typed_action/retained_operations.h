#pragma once
#include <cstddef>
#include <map>
#include <string>

namespace mt2mp::action_session {
// Finished native actions stay readable for their acknowledgement and for Undo.
// A long session must not run out of room for them: at `limit` entries the oldest
// retired one leaves. `keep` names an entry the current request still needs.
// False means that every entry still waits for its acknowledgement.
template<class Operation,class Retired,class Revision>
bool make_room(std::map<std::string,Operation>& operations,size_t limit,const std::string& keep,
               Retired retired,Revision revision){
    while(operations.size()>=limit){
        auto oldest=operations.end();
        for(auto it=operations.begin();it!=operations.end();++it)
            if(it->first!=keep&&retired(it->second)&&
               (oldest==operations.end()||revision(it->second)<revision(oldest->second)))oldest=it;
        if(oldest==operations.end())return false;
        operations.erase(oldest);
    }
    return true;
}
}
