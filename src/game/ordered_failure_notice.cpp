#include "ordered_failure_notice.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/net/session_wire.h"

namespace mt2mp::game::ordered_failure_notice {
namespace {
bool initialized=false;
Inbox inbox;
uint64_t published_session=0;
}
bool initialize(std::string& error){
    if(initialized){error.clear();return true;}
    if(!net::session_wire::claim_handler(channel,[](uint64_t sender,const uint8_t* bytes,uint32_t size){
        std::string cause;
        if(!inbox.accept(sender,net::session_wire::local_peer(),net::session_wire::session_id(),bytes,size,cause)){
            LOG_WARN("[OrderedFailure] Notice rejected sender={} cause={}",sender,cause);return;
        }
        std::string text;inbox.received(net::session_wire::session_id(),text);
        LOG_INFO("[OrderedFailure] Host failure notice received session={} cause={}",net::session_wire::session_id(),text);
    },error))return false;
    initialized=true;error.clear();return true;
}
void publish_host_failure(const std::string& cause){
    const auto session=net::session_wire::session_id();
    if(net::session_wire::local_peer()!=1){LOG_INFO("[OrderedFailure] Notice not sent: local peer is a Client");return;}
    if(!session||!net::session_wire::connected()){LOG_WARN("[OrderedFailure] Notice not sent: no connected session");return;}
    if(published_session==session){LOG_INFO("[OrderedFailure] Notice already sent session={}",session);return;}
    published_session=session;
    const auto raw=encode({session,shorten(cause)});
    if(!net::session_wire::send(channel,reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),0)){
        LOG_ERROR("[OrderedFailure] Notice queue failed session={} cause={}",session,net::session_wire::failure_reason());return;
    }
    LOG_INFO("[OrderedFailure] Host failure notice sent to all Clients session={}",session);
}
bool host_failed(std::string& cause){
    if(net::session_wire::local_peer()==1){cause.clear();return false;}
    return inbox.received(net::session_wire::session_id(),cause);
}
}
