#include "typed_action/action_session.h"
#include <iostream>
#include <stdexcept>
using namespace mt2mp::action_session;
namespace {
using json=nlohmann::json;int checks=0;void need(bool ok,const std::string& cause){++checks;if(!ok)throw std::runtime_error(cause);}
json token(int type,uint32_t bits,const std::string& text){return json::array({type,uint64_t(bits),text});}
LogoIntent intent(){auto records=json::array();records.push_back(json::array({int64_t(-1),uint64_t(0),token(1,0,"mmoLogo"),json::array()}));
    records.push_back(json::array({int64_t(0),uint64_t(0),token(1,0,"title"),json::array({token(2,0,"Shared world")})}));
    return {std::string(64,'a'),std::string(64,'b'),records};}
const char* snapshot="11111111-1111-4111-8111-111111111111";const char* id="22222222-2222-4222-8222-222222222222";
Evidence result(){Evidence e;e.before.cash=e.after.cash=100;e.logo_before=LogoState{true,std::string(64,'a')};e.logo_after=LogoState{true,std::string(64,'b')};return e;}
struct S:Session {Context value;S(uint64_t peer):value{17,peer,1,3,peer==1?Role::Host:Role::Client,snapshot}{}bool current(Context& out,std::string&)override{out=value;return true;}};
struct E:Engine {Evidence receipt;int calls=0,mode=0;bool bind(const std::string&,Binding& out,std::string&)override{out={2,4};return true;}bool current(const Binding&,const std::string&,std::string&)override{return true;}
    bool ledger(const Binding&,Ledger& out,std::string&)override{out=calls?receipt.after:result().before;return true;}
    Outcome execute_remove(const Binding&,const Request&,std::string&)override{throw std::runtime_error("wrong old Remove execution");}
    bool observe_remove(const Binding&,const Request&,Evidence&,std::string&)override{throw std::runtime_error("wrong old Remove observation");}
    Outcome execute_action(const Binding&,const Request& request,std::string&)override{need(request.action==Action::SetLogo,"Logo dispatch differs");++calls;receipt=result();return Outcome::Confirmed;}
    bool observe_action(const Binding&,const Request&,Evidence& out,std::string&)override{out=receipt;return true;}
    bool retire(const Binding&,const Request&,std::string&)override{receipt.retirement_confirmed=true;if(mode==3)receipt.after.line_counts[19]++;return true;}};
struct Packet{uint64_t from,to;std::vector<uint8_t> data;};
struct T:Transport {uint64_t peer;std::deque<Packet>& queue;T(uint64_t p,std::deque<Packet>& q):peer(p),queue(q){}bool claim(Handler,std::string&)override{return true;}bool send(uint64_t to,const std::vector<uint8_t>& bytes,std::string&)override{queue.push_back({peer,to,bytes});return true;}};
void codec(){auto original=intent();need(valid_logo(original),"captured Logo value invalid");std::vector<mt2mp::subscriber_lifecycle::Record> records;std::string e;
    need(logo_records(original.records,records,e)&&records.size()==2&&records[1].tokens[0].text=="Shared world",e);
    for(int mode=0;mode<5;++mode){auto bad=original;if(mode==0)bad.records[0][2]=token(1,0,"mmoDungeon");if(mode==1)bad.records[1][0]=1;if(mode==2)bad.records[1][1]=2;if(mode==3)bad.records[1][3][0]=token(3,0x7fc00000,"");if(mode==4)bad.records[1][3][0]=token(2,0,std::string("a\0b",3));need(!valid_logo(bad),"unsafe detached value admitted");}
    Message m;m.session=17;m.request.action=Action::SetLogo;m.request.peer=2;m.request.sequence=1;m.request.action_uuid=id;m.request.snapshot_uuid=snapshot;m.request.canonical_record_key="software:logo";m.request.logo=original;
    std::vector<uint8_t> bytes;Message read;need(encode(m,bytes,e)&&decode(bytes.data(),bytes.size(),read,e)&&read==m,e);auto j=json::parse(bytes);need(j["schema"]==35,"Logo schema differs");j["request"]["logo"]["pointer"]=7;auto text=j.dump();need(!decode(reinterpret_cast<const uint8_t*>(text.data()),text.size(),read,e),"native pointer/extra member admitted");
    m.kind=Kind::HostResult;m.revision=1;m.required_mask=3;m.outcome=Outcome::Confirmed;m.evidence=result();m.evidence.retirement_confirmed=true;need(encode(m,bytes,e)&&decode(bytes.data(),bytes.size(),read,e)&&read==m,e);
    m.evidence.logo_after->sha256=std::string(64,'f');need(!encode(m,bytes,e),"Host result differs from desired detached value");
}
}
int main()try{codec();std::cout<<checks<<" Logo value/codec/Controller assertions passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
