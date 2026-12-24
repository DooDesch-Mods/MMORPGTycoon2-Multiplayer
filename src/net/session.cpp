#include "mt2mp/net/session.h"
#include "vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cstring>

namespace mt2mp::net::session {
namespace {
using json=nlohmann::json;
constexpr unsigned datagrams_per_service=64;
constexpr size_t max_control_bytes=1024;
uint8_t bit(uint8_t slot){return uint8_t(1u<<(slot-1));}
bool in_mask(uint8_t mask,uint8_t slot){return slot>=1&&slot<=link::max_slot&&(mask&bit(slot));}
const char* decode_name(link::Decode value){
    switch(value){
        case link::Decode::TooShort:return "too short";
        case link::Decode::BadMagic:return "bad magic";
        case link::Decode::BadRevision:return "bad revision";
        case link::Decode::BadLength:return "bad length";
        default:return "ok";
    }
}
}

std::string_view player_text(Cause cause){
    switch(cause){
        case Cause::Left:return "You left the session.";
        case Cause::HostLeft:return "The host left the session.";
        case Cause::HandshakeTimeout:return "The other players did not answer in time.";
        case Cause::BuildMismatch:return "The other player runs a different build.";
        case Cause::HostLost:return "The connection to the host was lost.";
        case Cause::ProtocolError:return "The connection failed because of invalid data.";
        case Cause::TransportLost:return "The network connection failed.";
        default:return "";
    }
}
const char* state_name(State state){
    switch(state){
        case State::Idle:return "Idle";
        case State::Handshaking:return "Handshaking";
        case State::Connected:return "Connected";
        default:return "Ended";
    }
}

Session::Session(link::Link& link,Identity identity,LogSink log):link_(link),id_(std::move(identity)),log_(std::move(log)){
    id_.members&=0x0f;
}

void Session::write(LogLevel level,const std::string& text)const{if(log_)log_(level,"[Session] "+text);}

State Session::state()const{std::lock_guard lock(mutex_);return state_;}
Failure Session::failure()const{std::lock_guard lock(mutex_);return failure_;}
uint8_t Session::members()const{return id_.members;}
uint8_t Session::departed()const{std::lock_guard lock(mutex_);return departed_;}
uint8_t Session::live_members()const{std::lock_guard lock(mutex_);return uint8_t(id_.members&~departed_);}
uint8_t Session::heard()const{
    uint8_t mask=0;
    for(uint8_t slot=1;slot<=link::max_slot;++slot)if(slot!=id_.own&&remote_instance_[slot])mask|=bit(slot);
    return uint8_t(mask&id_.members&~departed_);
}
uint8_t Session::present()const{std::lock_guard lock(mutex_);return uint8_t(bit(id_.own)|heard());}
bool Session::membership_pending()const{std::lock_guard lock(mutex_);return latched_departed_||latched_restarted_;}
uint8_t Session::retirement_mask()const{std::lock_guard lock(mutex_);return uint8_t(id_.members&~latched_departed_);}
uint8_t Session::restarted_mask()const{std::lock_guard lock(mutex_);return restarted_;}
uint64_t Session::remote_instance(uint8_t slot)const{
    std::lock_guard lock(mutex_);return slot>=1&&slot<=link::max_slot?remote_instance_[slot]:0;
}
uint64_t Session::discarded_unknown()const{std::lock_guard lock(mutex_);return discarded_unknown_;}
uint64_t Session::discarded_epoch()const{std::lock_guard lock(mutex_);return discarded_epoch_;}

void Session::boundary(){
    std::lock_guard lock(mutex_);
    const bool before=latched_departed_||latched_restarted_;
    latched_departed_=departed_;latched_restarted_=restarted_;
    if(!before&&(latched_departed_||latched_restarted_))
        write(LogLevel::Info,"Membership change reached the tick boundary retirement_mask="+std::to_string(unsigned(id_.members&~latched_departed_)));
}

void Session::end(Cause cause,const std::string& detail){
    if(state_==State::Ended)return;
    state_=State::Ended;failure_={cause,detail};
    const bool quiet=cause==Cause::Left||cause==Cause::HostLeft;
    write(quiet?LogLevel::Info:LogLevel::Error,std::string("Ended cause=")+std::string(player_text(cause))+" detail="+detail);
}

bool Session::emit(uint8_t slot,uint8_t channel,const uint8_t* data,uint32_t size,bool introduction,std::string& error){
    if(!in_mask(id_.members,slot)||slot==id_.own||in_mask(departed_,slot)){error="target absent, local or departed";return false;}
    if(size>link::max_frame_payload||(size&&!data)){error="payload size invalid";return false;}
    // A stream starts when the peer's process is known: a frame sent earlier could be lost on a path that
    // drops frames for an absent peer, and the receiver would wait for it forever.
    if(!introduction&&!remote_instance_[slot]){error="peer not heard yet";return false;}
    link::FrameHeader header;header.lobby=id_.lobby;header.session=id_.session;header.instance=id_.instance;
    header.target=introduction?0:remote_instance_[slot];header.sequence=introduction?0:sending_[slot].next();header.channel=channel;header.length=size;
    const auto frame=link::encode_frame(header,data);
    if(!link_.send(slot,frame.data(),uint32_t(frame.size()),error))return false;
    error.clear();return true;
}

bool Session::emit_control(uint8_t slot,const char* type,uint64_t for_instance,std::string& error){
    json value={{"type",type},{"for_instance",for_instance}};
    const std::string_view kind=type;
    if(kind=="hello"||kind=="ack")value["build"]=session_binding::encode_build(id_.build);
    const auto text=value.dump();
    return emit(slot,link::control_channel,reinterpret_cast<const uint8_t*>(text.data()),uint32_t(text.size()),kind=="hello",error);
}

void Session::broadcast_control(const char* type,uint64_t for_instance){
    const bool introduction=std::string_view(type)=="hello";
    for(uint8_t slot=1;slot<=link::max_slot;++slot){
        if(slot==id_.own||!in_mask(id_.members,slot)||in_mask(departed_,slot))continue;
        if(!introduction&&!remote_instance_[slot])continue;
        std::string error;
        if(!emit_control(slot,type,for_instance,error)){
            write(LogLevel::Warn,std::string("Control ")+type+" to slot="+std::to_string(slot)+" not sent: "+error);
            if(state_!=State::Ended&&std::string_view(type)!="leave")lose(slot,"control send failed: "+error);
        }
    }
}

bool Session::start(Clock::time_point now,std::string& error){
    std::lock_guard lock(mutex_);
    if(state_!=State::Idle){error="session already started";write(LogLevel::Warn,"Start refused: "+error);return false;}
    if(!id_.lobby||!id_.session||!id_.instance||id_.own<1||id_.own>link::max_slot||!in_mask(id_.members,id_.own)||
       !in_mask(id_.members,1)||!session_binding::complete(id_.build)){
        error="session identity incomplete";end(Cause::ProtocolError,error);return false;
    }
    state_=State::Handshaking;handshake_started_=hello_sent_=now;acked_=bit(id_.own);
    broadcast_control("hello",0);
    if(state_==State::Ended){error=failure_.detail;return false;}
    check_connected();
    write(LogLevel::Info,"Hello queued; awaiting acknowledgements mask="+std::to_string(unsigned(acked_))+" required="+std::to_string(unsigned(id_.members&~id_.optional)));
    error.clear();return true;
}

void Session::repeat_hello(Clock::time_point now){
    if(now-hello_sent_<hello_interval)return;
    hello_sent_=now;
    for(uint8_t slot=1;slot<=link::max_slot&&state_!=State::Ended;++slot){
        if(slot==id_.own||!in_mask(id_.members,slot)||in_mask(departed_,slot))continue;
        const bool waiting=state_==State::Handshaking&&!in_mask(acked_,slot);
        const bool absent=in_mask(uint8_t(id_.optional|excused_),slot)&&!remote_instance_[slot];
        if(!waiting&&!absent)continue;
        std::string error;
        if(!emit_control(slot,"hello",0,error)){
            write(LogLevel::Warn,"Hello to slot="+std::to_string(unsigned(slot))+" not sent: "+error);
            lose(slot,"control send failed: "+error);
        }
    }
}

void Session::check_connected(){
    if(state_!=State::Handshaking)return;
    const uint8_t required=uint8_t(id_.members&~id_.optional&~departed_&~excused_);
    if((acked_&required)!=required)return;
    state_=State::Connected;monitor_.reset();
    write(LogLevel::Info,"Connected slot="+std::to_string(unsigned(id_.own))+" members="+std::to_string(unsigned(required)));
}

void Session::observe_instance(uint8_t slot,uint64_t instance){
    if(remote_instance_[slot]&&remote_instance_[slot]!=instance){
        // The restarted process counts frames from 1 again, and this side starts a new stream to it.
        restarted_|=bit(slot);acked_&=uint8_t(~bit(slot));
        receiving_[slot]=link::ReceiveStream{};sending_[slot]=link::SendStream{};
        write(LogLevel::Info,"Peer process restarted slot="+std::to_string(unsigned(slot))+"; shared snapshot required");
        remote_instance_[slot]=instance;
        if(state_==State::Handshaking){
            // The restarted process never saw this side's hello.
            std::string error;
            if(!emit_control(slot,"hello",0,error))write(LogLevel::Warn,"Hello to restarted slot="+std::to_string(unsigned(slot))+" not sent: "+error);
        }
        return;
    }
    remote_instance_[slot]=instance;
}

void Session::lose(uint8_t slot,const std::string& cause){
    if(state_==State::Ended||!in_mask(id_.members,slot)||slot==id_.own)return;
    if(id_.own!=1){
        // Clients do not judge each other; only the Host's connection is the session.
        if(slot==1)end(Cause::HostLost,cause);
        return;
    }
    if(in_mask(departed_,slot))return;
    departed_|=bit(slot);
    link_.close(slot);
    write(LogLevel::Warn,"Slot="+std::to_string(unsigned(slot))+" lost ("+cause+"); treated as departed until it joins again");
    check_connected();
}

void Session::handle_fault(const link::Fault& fault){
    if(!fault.slot){end(Cause::TransportLost,fault.cause);return;}
    lose(fault.slot,"link fault: "+fault.cause);
}

void Session::handle_datagram(const link::Datagram& datagram,Clock::time_point now){
    // The sender is judged before the size: only a bound member's malformed packet may end the session.
    // A departed optional member is still read, because its restarted process announces itself with a hello.
    const bool returning=datagram.slot&&in_mask(id_.optional,datagram.slot)&&in_mask(departed_,datagram.slot);
    if(!datagram.slot||datagram.slot==id_.own||!in_mask(id_.members,datagram.slot)||(in_mask(departed_,datagram.slot)&&!returning)){
        ++discarded_unknown_;
        if(discarded_unknown_>=discarded_unknown_logged_*2+1){
            discarded_unknown_logged_=discarded_unknown_;
            write(LogLevel::Warn,"Ignored packet outside the current binding bytes="+std::to_string(datagram.size)+" total="+std::to_string(discarded_unknown_));
        }
        return;
    }
    const uint8_t slot=datagram.slot;
    link::FrameHeader header;const uint8_t* payload=nullptr;
    const auto decoded=link::decode_frame(datagram.bytes.data(),datagram.bytes.size(),datagram.size,header,payload);
    if(returning&&decoded!=link::Decode::Ok){++discarded_unknown_;return;}
    if(decoded!=link::Decode::Ok){
        end(Cause::ProtocolError,"packet from slot="+std::to_string(unsigned(slot))+" invalid ("+decode_name(decoded)+") size="+std::to_string(datagram.size));
        return;
    }
    if(header.lobby!=id_.lobby){end(Cause::ProtocolError,"packet from slot="+std::to_string(unsigned(slot))+" belongs to another lobby");return;}
    if(header.session!=id_.session){
        if(++discarded_epoch_==1)write(LogLevel::Warn,"Ignored packet from a retired session epoch; repeats counted");
        return;
    }
    if(!header.instance){end(Cause::ProtocolError,"packet from slot="+std::to_string(unsigned(slot))+" names no process instance");return;}
    if(header.target&&header.target!=id_.instance){
        if(++discarded_epoch_==1)write(LogLevel::Warn,"Ignored packet for a retired process instance; repeats counted");
        return;
    }
    if(returning){
        // Only a restarted process comes back; the old one stays departed.
        if(header.sequence||header.channel!=link::control_channel||header.instance==remote_instance_[slot]){++discarded_unknown_;return;}
        departed_&=uint8_t(~bit(slot));
        write(LogLevel::Info,"Slot="+std::to_string(unsigned(slot))+" returned with a new process");
    }
    observe_instance(slot,header.instance);
    monitor_.heard(slot,now);
    if(!header.sequence){
        // An introduction belongs to no stream.
        if(header.channel!=link::control_channel){end(Cause::ProtocolError,"packet from slot="+std::to_string(unsigned(slot))+" is unsequenced outside the control channel");return;}
        handle_control(slot,header.instance,std::vector<uint8_t>(payload,payload+header.length),true);
        return;
    }
    std::vector<link::Message> ready;
    const auto result=receiving_[slot].accept(header.sequence,header.channel,std::vector<uint8_t>(payload,payload+header.length),now,ready);
    if(result==link::ReceiveStream::Result::Overflow){lose(slot,"receive stream overflow");return;}
    for(auto& message:ready){
        if(state_==State::Ended||in_mask(departed_,slot))return;
        if(message.channel==link::control_channel){handle_control(slot,header.instance,message.payload,false);continue;}
        if(message.channel!=link::membership_channel&&(message.channel<link::first_application_channel||message.channel>link::last_application_channel)){
            end(Cause::ProtocolError,"packet from slot="+std::to_string(unsigned(slot))+" uses channel "+std::to_string(unsigned(message.channel)));return;
        }
        // A peer that finished its handshake first may send before the last acknowledgement reaches this
        // side; the message waits in the inbox until drain() sees the Connected state.
        if(inbox_.size()>=max_inbox_messages||inbox_bytes_+message.payload.size()>max_inbox_bytes){
            end(Cause::ProtocolError,"application inbox overflow: the game thread does not drain it");return;
        }
        inbox_bytes_+=message.payload.size();
        inbox_.push_back(Delivery{message.channel,slot,std::move(message.payload)});
    }
}

void Session::handle_control(uint8_t slot,uint64_t instance,const std::vector<uint8_t>& payload,bool introduction){
    const auto who="slot="+std::to_string(unsigned(slot));
    if(payload.size()>max_control_bytes){end(Cause::ProtocolError,"handshake from "+who+" exceeds 1024 bytes");return;}
    const auto value=json::parse(payload.begin(),payload.end(),nullptr,false);
    if(!value.is_object()||!value.contains("type")||!value.at("type").is_string()||!value.contains("for_instance")||
       !value.at("for_instance").is_number_unsigned()){
        end(Cause::ProtocolError,"control from "+who+" has an invalid shape");return;
    }
    const auto type=value.at("type").get<std::string>();
    const auto for_instance=value.at("for_instance").get<uint64_t>();
    if(introduction!=(type=="hello")){
        end(Cause::ProtocolError,"control from "+who+(introduction?" sends an unsequenced "+type:" sends a hello inside the stream"));return;
    }
    if(type=="hello"||type=="ack"){
        session_binding::Build remote;std::string cause;
        if(!value.contains("build")||!session_binding::decode_build(value.at("build"),remote,cause)){
            end(Cause::ProtocolError,"handshake from "+who+" "+(cause.empty()?"lacks a build identity":cause));return;
        }
        if(const auto mismatch=session_binding::build_mismatch(id_.build,remote,slot==1);!mismatch.empty()){
            // A Client with another build is refused and the Host's session goes on; a Host with another
            // build ends the Client's session.
            if(id_.own==1){
                write(LogLevel::Error,"Client slot="+std::to_string(unsigned(slot))+" refused: "+mismatch);
                lose(slot,mismatch);
            }else end(Cause::BuildMismatch,mismatch);
            return;
        }
    }else if(type!="heartbeat"&&type!="leave"){
        end(Cause::ProtocolError,"control from "+who+" has the unknown type "+type);return;
    }
    if(type=="hello"){
        if(for_instance){end(Cause::ProtocolError,"hello from "+who+" names an acknowledgement target");return;}
        std::string error;
        if(!emit_control(slot,"ack",instance,error)){write(LogLevel::Warn,"Ack to "+who+" not sent: "+error);lose(slot,"ack send failed: "+error);}
    }else if(type=="ack"){
        if(for_instance!=id_.instance){
            if(++discarded_epoch_==1)write(LogLevel::Warn,"Ignored acknowledgement for a retired process instance; repeats counted");
            return;
        }
        acked_|=bit(slot);check_connected();
    }else if(type=="leave"){
        if(slot==1&&id_.own!=1){end(Cause::HostLeft,"the host sent leave");return;}
        if(id_.own==1&&!in_mask(departed_,slot)){
            departed_|=bit(slot);link_.close(slot);check_connected();
            write(LogLevel::Info,"Slot="+std::to_string(unsigned(slot))+" left the session");
        }else if(id_.own!=1&&state_==State::Handshaking){
            write(LogLevel::Info,"Slot="+std::to_string(unsigned(slot))+" left during the handshake");
            excused_|=bit(slot);check_connected();
        }
    }
}

uint8_t Session::watched()const{
    // The Host watches every Client, a Client only the Host; both beat to whom they watch.
    uint8_t mask=id_.own==1?uint8_t(id_.members&~departed_):uint8_t(id_.members&1u&~departed_);
    return uint8_t(mask&heard()&~bit(id_.own));
}

State Session::service(Clock::time_point now){
    std::lock_guard lock(mutex_);
    if(state_==State::Idle||state_==State::Ended)return state_;
    link::Fault fault;
    while(state_!=State::Ended&&link_.fault(fault))handle_fault(fault);
    link::Datagram datagram;
    for(unsigned count=0;count<datagrams_per_service&&state_!=State::Ended&&link_.receive(datagram);++count)handle_datagram(datagram,now);
    if(state_==State::Ended)return state_;
    for(uint8_t slot=1;slot<=link::max_slot;++slot)
        if(slot!=id_.own&&in_mask(id_.members,slot)&&!in_mask(departed_,slot)&&receiving_[slot].gap_expired(now)){
            lose(slot,"frame sequence gap open for "+std::to_string(std::chrono::duration_cast<std::chrono::seconds>(link::ReceiveStream::gap_timeout).count())+" s");
            if(state_==State::Ended)return state_;
        }
    if(state_==State::Handshaking&&now-handshake_started_>id_.handshake_limit&&id_.own==1){
        // One silent Client must not end the session of everyone else; it can join again.
        const uint8_t silent=uint8_t(id_.members&~id_.optional&~departed_&~acked_);
        for(uint8_t slot=2;slot<=link::max_slot;++slot)
            if(in_mask(silent,slot))lose(slot,"no handshake answer for "+std::to_string(id_.handshake_limit.count())+" s");
    }else if(state_==State::Handshaking&&now-handshake_started_>id_.handshake_limit&&in_mask(acked_,1)){
        // The Host answered, so the session stands. The Host drops the silent Client in its next epoch.
        const uint8_t silent=uint8_t(id_.members&~id_.optional&~acked_&~excused_);
        write(LogLevel::Warn,"No handshake answer from other clients mask="+std::to_string(unsigned(silent))+"; going on without them");
        excused_|=silent;check_connected();
    }else if(state_==State::Handshaking&&now-handshake_started_>id_.handshake_limit){
        end(Cause::HandshakeTimeout,"ACK mask="+std::to_string(unsigned(acked_))+" required="+std::to_string(unsigned(id_.members&~id_.optional&~departed_)));
        return state_;
    }
    repeat_hello(now);
    if(state_==State::Ended)return state_;
    if(state_==State::Connected){
        monitor_.watch(watched(),now);
        if(monitor_.ping_due(now))broadcast_control("heartbeat",0);
        if(state_==State::Ended)return state_;
        const auto lost=monitor_.expire(now);
        for(uint8_t slot=1;slot<=link::max_slot;++slot)
            if(in_mask(lost,slot)){
                lose(slot,"no heartbeat for "+std::to_string(monitor_.silence_ms(slot,now))+" ms");
                if(state_==State::Ended)return state_;
            }
    }
    return state_;
}

bool Session::send(uint8_t channel,const uint8_t* data,uint32_t size,uint8_t target,std::string& error){
    std::lock_guard lock(mutex_);
    if(state_!=State::Connected){error="session is not connected";write(LogLevel::Warn,"Send refused channel="+std::to_string(unsigned(channel))+": "+error);return false;}
    const bool known_channel=channel==link::membership_channel||(channel>=link::first_application_channel&&channel<=link::last_application_channel);
    if(!known_channel||!data||!size||size>link::max_frame_payload||target>link::max_slot){
        error="send channel, length or target invalid";write(LogLevel::Warn,"Send refused channel="+std::to_string(unsigned(channel))+": "+error);return false;
    }
    if(target&&(target==id_.own||!in_mask(id_.members,target)||in_mask(departed_,target)||!remote_instance_[target])){
        error="send target absent, local, departed or not heard yet";write(LogLevel::Warn,"Send refused target="+std::to_string(unsigned(target))+": "+error);return false;
    }
    bool all=true;
    for(uint8_t slot=1;slot<=link::max_slot;++slot){
        if(slot==id_.own||!in_mask(id_.members,slot)||in_mask(departed_,slot)||!remote_instance_[slot]||(target&&target!=slot))continue;
        std::string cause;
        if(!emit(slot,channel,data,size,false,cause)){
            all=false;error=cause;
            write(LogLevel::Error,"Send to slot="+std::to_string(unsigned(slot))+" channel="+std::to_string(unsigned(channel))+" failed: "+cause);
            lose(slot,"send failed: "+cause);
            if(state_==State::Ended)return false;
        }
    }
    if(all)error.clear();
    return all;
}

std::vector<Delivery> Session::drain(size_t limit,const std::function<bool(uint8_t)>& wanted){
    std::lock_guard lock(mutex_);
    std::vector<Delivery> out;
    if(state_!=State::Connected)return out;
    for(auto found=inbox_.begin();found!=inbox_.end()&&out.size()<limit;){
        if(wanted&&!wanted(found->channel)){++found;continue;}
        inbox_bytes_-=found->payload.size();
        out.push_back(std::move(*found));found=inbox_.erase(found);
    }
    return out;
}

void Session::leave(Clock::time_point){
    std::lock_guard lock(mutex_);
    if(state_==State::Ended)return;
    if(state_==State::Handshaking||state_==State::Connected)broadcast_control("leave",0);
    end(Cause::Left,"local leave");
}
}
