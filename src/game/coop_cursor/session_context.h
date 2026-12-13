#pragma once
#include "core.h"
#include "typed_action/action_session.h"
#include <cstdint>
#include <string>
namespace mt2mp::game::coop_cursor {
// The ordered session context, read at the agreed tick, decides which peers and which world the
// cursor publishes for. It applies on every peer; the transport must describe the same session.
inline bool session_context(bool active,bool controller_idle,const action_session::Context& actual,uint64_t session,uint64_t local_peer,
                            uint8_t peer_mask,std::string scene,Context& out,std::string& error){
    out={};
    // While the Controller holds the session for an ordered step (a save, a pending command) the cursor
    // has no context; that is an expected state and not an error.
    if(!active||!controller_idle){error.clear();return true;}
    if(actual.session!=session||actual.local_peer!=local_peer||actual.peer_mask!=peer_mask){
        error="cursor Controller and transport session differ";return false;
    }
    out={actual.session,actual.local_peer,actual.peer_mask,actual.snapshot_uuid,std::move(scene)};
    error.clear();return true;
}
}
