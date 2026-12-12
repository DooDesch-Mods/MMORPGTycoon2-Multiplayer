#include "mt2mp/net/link_frame.h"
#include "mt2mp/net/memory_link.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::net::link;
unsigned checks=0;
void require(bool value,const char* cause){++checks;if(!value)throw std::runtime_error(cause);}
using Clock=ReceiveStream::Clock;
std::vector<uint8_t> bytes(std::initializer_list<uint8_t> values){return std::vector<uint8_t>(values);}
std::vector<uint8_t> frame(uint64_t sequence,uint8_t channel,const std::vector<uint8_t>& payload,uint64_t lobby=7,uint64_t session=9){
    FrameHeader header;header.lobby=lobby;header.session=session;header.instance=11;header.target=13;header.sequence=sequence;header.channel=channel;
    header.length=uint32_t(payload.size());
    return encode_frame(header,payload.data());
}
void frames(){
    const auto data=frame(5,9,bytes({1,2,3}));
    require(data.size()==frame_header_size+3,"frame size is header plus payload");
    FrameHeader header;const uint8_t* payload=nullptr;
    require(decode_frame(data.data(),data.size(),data.size(),header,payload)==Decode::Ok,"valid frame decodes");
    require(header.lobby==7&&header.session==9&&header.instance==11&&header.target==13&&header.sequence==5&&header.channel==9&&header.length==3,
        "header fields survive");
    require(payload==data.data()+frame_header_size&&payload[2]==3,"payload follows the header");
    const auto empty=frame(1,0,{});
    require(decode_frame(empty.data(),empty.size(),empty.size(),header,payload)==Decode::Ok&&header.length==0,"empty payload decodes");
    require(decode_frame(data.data(),10,10,header,payload)==Decode::TooShort,"short frame refused");
    require(decode_frame(data.data(),data.size()-1,data.size(),header,payload)==Decode::BadLength,"truncated frame refused");
    require(decode_frame(data.data(),data.size(),data.size()+1,header,payload)==Decode::BadLength,"frame with extra reported bytes refused");
    auto wrong=data;wrong[0]='X';
    require(decode_frame(wrong.data(),wrong.size(),wrong.size(),header,payload)==Decode::BadMagic,"wrong magic refused");
    wrong=data;wrong[4]^=1;
    require(decode_frame(wrong.data(),wrong.size(),wrong.size(),header,payload)==Decode::BadRevision,"wrong revision refused");
    wrong=data;const uint32_t huge=max_frame_payload+1;std::memcpy(wrong.data()+52,&huge,4);
    require(decode_frame(wrong.data(),wrong.size(),wrong.size(),header,payload)==Decode::BadLength,"oversize declared length refused");
}
void streams(){
    const auto start=Clock::time_point{}+std::chrono::hours(1);
    const auto at=[&](int64_t ms){return start+std::chrono::milliseconds(ms);};
    SendStream sender;
    require(sender.next()==1&&sender.next()==2&&sender.last()==2,"send sequence starts at 1");
    ReceiveStream receiver;std::vector<Message> ready;
    require(receiver.accept(1,4,bytes({1}),at(0),ready)==ReceiveStream::Result::Delivered&&ready.size()==1,"in-order frame delivered");
    require(receiver.accept(3,4,bytes({3}),at(1),ready)==ReceiveStream::Result::Waiting&&ready.size()==1&&receiver.waiting()==1,"frame ahead waits");
    require(receiver.accept(4,5,bytes({4}),at(2),ready)==ReceiveStream::Result::Waiting,"second frame ahead waits");
    require(receiver.accept(2,4,bytes({2}),at(3),ready)==ReceiveStream::Result::Delivered,"missing frame releases the waiting ones");
    require(ready.size()==4&&ready[1].payload[0]==2&&ready[2].payload[0]==3&&ready[3].payload[0]==4&&ready[3].channel==5,"delivery follows sequence across channels");
    require(receiver.expected()==5&&receiver.waiting()==0,"stream caught up");
    require(receiver.accept(2,4,bytes({2}),at(4),ready)==ReceiveStream::Result::Duplicate&&receiver.accept(0,4,bytes({0}),at(4),ready)==ReceiveStream::Result::Duplicate,
        "delivered frame and sequence 0 dropped");
    require(receiver.duplicates()==2&&ready.size()==4,"duplicates counted, not delivered");
    require(receiver.accept(7,4,bytes({7}),at(5),ready)==ReceiveStream::Result::Waiting&&receiver.accept(7,4,bytes({7}),at(6),ready)==ReceiveStream::Result::Duplicate,
        "frame already waiting dropped");
    require(!receiver.gap_expired(at(5+10000))&&receiver.gap_expired(at(5+10001)),"gap expires 10 s after it opened");
    require(receiver.accept(5,4,bytes({5}),at(20000),ready)==ReceiveStream::Result::Delivered&&receiver.waiting()==1&&receiver.gap_expired(at(20000)),
        "in-order traffic does not restart the clock of an open hole");
    require(receiver.accept(6,4,bytes({6}),at(20001),ready)==ReceiveStream::Result::Delivered&&receiver.waiting()==0&&!receiver.gap_expired(at(90000)),"closed gap never expires");
    ReceiveStream stepwise;std::vector<Message> steps;
    stepwise.accept(3,4,bytes({3}),at(0),steps);stepwise.accept(6,4,bytes({6}),at(1000),steps);
    require(stepwise.accept(1,4,bytes({1}),at(2000),steps)==ReceiveStream::Result::Delivered&&stepwise.accept(2,4,bytes({2}),at(12000),steps)==ReceiveStream::Result::Delivered&&
        steps.size()==3&&stepwise.waiting()==1&&!stepwise.gap_expired(at(22000))&&stepwise.gap_expired(at(22001)),"a closed hole restarts the clock for the next one");
    ReceiveStream flooded;std::vector<Message> sink;
    for(uint64_t sequence=2;sequence<2+ReceiveStream::max_waiting;++sequence)
        require(flooded.accept(sequence,4,bytes({1}),at(0),sink)==ReceiveStream::Result::Waiting,"waiting buffer takes its limit");
    require(flooded.accept(1000,4,bytes({1}),at(0),sink)==ReceiveStream::Result::Overflow,"waiting buffer refuses frames past its limit");
    ReceiveStream heavy;
    require(heavy.accept(2,4,std::vector<uint8_t>(3u*1024u*1024u),at(0),sink)==ReceiveStream::Result::Waiting&&
        heavy.accept(3,4,std::vector<uint8_t>(2u*1024u*1024u),at(0),sink)==ReceiveStream::Result::Overflow,"waiting buffer limits bytes");
}
void memory_link(){
    MemoryNetwork network;auto& a=network.endpoint(1);auto& b=network.endpoint(2);network.endpoint(3);
    std::string error;Datagram datagram;Fault fault;
    const uint8_t one[]{1,2,3};
    require(a.send(2,one,3,error)&&b.receive(datagram)&&datagram.slot==1&&datagram.size==3&&datagram.bytes.size()==3,"datagram arrives with its sender");
    require(!b.receive(datagram),"inbox empty after reading");
    require(!a.send(1,one,3,error)&&!a.send(0,one,3,error)&&!a.send(5,one,3,error)&&!a.send(2,one,0,error)&&!a.send(2,nullptr,3,error),"invalid targets and sizes refused");
    require(!a.send(2,one,70001,error)&&!error.empty(),"oversize datagram refused with a cause");
    network.hold(1,2);
    const uint8_t two[]{2},three[]{3};
    require(a.send(2,one,3,error)&&a.send(2,two,1,error)&&a.send(2,three,1,error)&&!b.receive(datagram),"held datagrams do not arrive");
    network.release(1,2,true);
    require(b.receive(datagram)&&datagram.bytes[0]==3&&b.receive(datagram)&&datagram.bytes[0]==2&&b.receive(datagram)&&datagram.bytes[0]==1,"release can reverse the order");
    network.duplicate_next(1,2);
    require(a.send(2,two,1,error)&&b.queued()==2&&a.send(2,two,1,error)&&b.queued()==3,"only the next datagram is duplicated");
    while(b.receive(datagram)){}
    network.truncate_next(1,2,2);
    require(a.send(2,one,3,error)&&b.receive(datagram)&&datagram.size==3&&datagram.bytes.size()==2,"truncation keeps the reported size");
    network.inject(2,0,bytes({9,9}));
    require(b.receive(datagram)&&datagram.slot==0&&datagram.size==2,"injected datagram from an unknown sender");
    network.fail(1,2,"cable");
    require(a.fault(fault)&&fault.slot==2&&fault.cause=="cable"&&b.fault(fault)&&fault.slot==1&&!a.fault(fault),"both sides see the broken connection once");
    require(!a.send(2,one,3,error)&&error.find("broken")!=std::string::npos&&!network.endpoint(2).send(1,one,3,error),"broken connection refuses sends both ways");
    require(network.endpoint(3).send(1,one,3,error),"other connections stay up");
    network.endpoint(3).close(1);
    require(!network.endpoint(1).send(3,one,3,error),"close breaks the connection");
    network.fail_transport(3,"adapter gone");
    require(network.endpoint(3).fault(fault)&&fault.slot==0&&fault.cause=="adapter gone","transport failure reports slot 0");
}
void end_to_end(){
    // Frames sent through a reordering link come out of the stream in sending order.
    MemoryNetwork network;auto& a=network.endpoint(1);auto& b=network.endpoint(2);
    SendStream out;ReceiveStream in;std::string error;std::vector<Message> ready;
    network.hold(1,2);
    for(uint8_t value=1;value<=5;++value){const auto data=frame(out.next(),uint8_t(4+value%2),bytes({value}));require(a.send(2,data.data(),uint32_t(data.size()),error),"frame sent");}
    network.release(1,2,true);
    Datagram datagram;const auto now=Clock::time_point{}+std::chrono::hours(1);
    while(b.receive(datagram)){
        FrameHeader header;const uint8_t* payload=nullptr;
        require(decode_frame(datagram.bytes.data(),datagram.bytes.size(),datagram.size,header,payload)==Decode::Ok,"frame decodes after the link");
        in.accept(header.sequence,header.channel,std::vector<uint8_t>(payload,payload+header.length),now,ready);
    }
    require(ready.size()==5,"all frames delivered");
    for(uint8_t index=0;index<5;++index)require(ready[index].payload[0]==index+1,"delivery order equals sending order");
}
int main()try{
    frames();streams();memory_link();end_to_end();
    std::cout<<checks<<" net link cases passed\n";return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
