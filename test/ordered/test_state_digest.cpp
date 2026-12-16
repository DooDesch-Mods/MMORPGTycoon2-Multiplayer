#include "snapshot_barrier.h"
#include <iostream>
using namespace mt2mp::action_session;
namespace tc=mt2mp::action_session::tick_commands;
namespace sd=mt2mp::action_session::tick_commands::state_digest;
int checks=0;
void need(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}
bool has(const std::string& text,const std::string& part){return text.find(part)!=std::string::npos;}
const std::string world="11111111-1111-4111-8111-111111111111",nonce_id="22222222-2222-4222-8222-222222222222";
sd::Digest full(){sd::Digest d;for(size_t i=0;i<sd::component_count;++i)d.set(sd::Component(i),100+i);return d;}
// One Host and one Client queue whose world digests the test controls.
struct Peers {
    sd::Digest host_world=full(),client_world=full();
    tc::Queue host,client;
    std::string error;
    explicit Peers(bool resync=false,std::string refusal={})
        :host{config(1,&host_world,resync,refusal),valid},client{config(2,&client_world,resync,refusal),valid}{}
    static bool valid(const tc::Input&,std::string&){return true;}
    static tc::Config config(uint64_t peer,const sd::Digest* source,bool resync=false,std::string refusal={}){
        tc::Config c;c.context={77,peer,1,3,peer==1?Role::Host:Role::Client,world};
        if(source)c.observe=[source]{return *source;};
        c.resync_divergence=resync;c.resync_refusal=std::move(refusal);
        return c;
    }
    static bool consume(tc::Queue& queue,uint64_t tick,tc::Receipt& receipt,std::string& cause){
        return queue.consume(tick,[](std::string&){return true;},[](const tc::Assigned&,std::string&){return Outcome::Confirmed;},
            [](uint64_t,std::string&){return Outcome::Confirmed;},receipt,cause);
    }
    // Seals one tick and returns the Client's completion receipt for it.
    tc::Receipt client_tick(){
        tc::Batch batch;tc::Receipt receipt;
        need(host.seal(batch,error),error);need(client.admit(1,batch,error)==tc::Admission::Accepted,error);
        need(consume(client,batch.tick,receipt,error),error);return receipt;
    }
    void host_tick(uint64_t tick){tc::Receipt receipt;need(consume(host,tick,receipt,error),error);}
};
void compare(){
    auto a=full(),b=full();
    need(sd::difference(a,b).empty(),"equal digests differ");
    b.values[sd::RegionRng]++;b.values[sd::Cash]++;
    need(sd::difference(a,b)=="region_rng,cash","differing components are not named: "+sd::difference(a,b));
    b.present^=uint16_t(1u<<sd::Cash);
    need(sd::difference(a,b)=="region_rng"&&sd::difference(b,a)=="region_rng","a component one peer could not read was compared");
    need(sd::difference(sd::Digest{},full()).empty(),"an empty digest was compared");
    need(sd::json(b).at("cash").is_null()&&sd::json(b).at("clock")=="0000000000000068","digest JSON differs");
}
void first_divergent_tick(){
    Peers p;
    const auto first=p.client_tick();p.host_tick(1);
    need(p.host.acknowledge(2,first,p.error),p.error);
    need(p.host.state().digest_agreed_tick==1&&p.host.state().digest_tick==1,"equal tick was not recorded as agreed");
    p.client_world.values[sd::RegionRng]++;p.client_world.values[sd::Cash]++;
    const auto second=p.client_tick();p.host_tick(2);
    const auto third=p.client_tick();p.host_tick(3);
    need(!p.host.acknowledge(2,second,p.error)&&p.host.state().locked,"divergent digest did not lock the Host");
    need(has(p.error,"State digest differs tick=2 peer=2 components=region_rng,cash")&&has(p.error,"cash="),"report lacks tick or components: "+p.error);
    need(p.host.state().digest_mismatch==p.error&&p.host.state().digest_agreed_tick==1,"status lost the first mismatch");
    need(!p.host.acknowledge(2,third,p.error)&&p.host.state().digest_mismatch.find("tick=2")!=std::string::npos,"a later tick replaced the first mismatch");
    const auto status=tc::digest_status(p.host.state());
    need(status.at("tick")==3&&status.at("agreed_tick")==1&&has(status.at("mismatch"),"tick=2")&&status.at("components").size()==sd::component_count,"diagnostic status differs");
}
// A difference in the next object ID is recorded and play continues. The other parts still end it.
void report_only_component(){
    Peers p;p.client_world.values[sd::ObjectIds]+=3;
    const auto first=p.client_tick();p.host_tick(1);
    need(p.host.acknowledge(2,first,p.error)&&!p.host.state().locked,"a report-only difference locked the Host: "+p.error);
    need(has(p.host.state().digest_report,"tick=1 peer=2 components=object_ids"),"report lacks tick or component: "+p.host.state().digest_report);
    need(p.host.state().digest_agreed_tick==1&&p.host.state().digest_mismatch.empty(),"report-only difference changed the session state");
    const auto second=p.client_tick();p.host_tick(2);
    need(p.host.acknowledge(2,second,p.error)&&has(p.host.state().digest_report,"tick=1"),"a later tick replaced the first report");
    p.client_world.values[sd::Buildings]++;
    const auto third=p.client_tick();p.host_tick(3);
    need(!p.host.acknowledge(2,third,p.error)&&has(p.error,"components=buildings ")&&!has(p.error,"object_ids"),"session mismatch differs: "+p.error);
    need(has(tc::digest_status(p.host.state()).at("report"),"object_ids"),"diagnostic status lacks the report");
    need(tc::digest_status(p.host.state()).at("report_only")==nlohmann::json::array({"object_ids"}),"diagnostic status does not name the report-only part");
}
// The redirect routes allocations by Framework tick phase, so previews no longer move the shared
// count and a differing object_ids is a real divergence.
void redirect_makes_object_ids_fatal(){
    sd::mark_preview_id_redirect_installed();
    Peers p;p.client_world.values[sd::ObjectIds]++;
    const auto first=p.client_tick();p.host_tick(1);
    need(!p.host.acknowledge(2,first,p.error)&&p.host.state().locked&&has(p.error,"components=object_ids "),"installed redirect left object_ids report-only: "+p.error);
    need(p.host.state().digest_report.empty(),"a fatal difference was also reported as harmless");
    need(tc::digest_status(p.host.state()).at("report_only").empty(),"diagnostic status still names a report-only part");
    sd::preview_id_redirect.store(false);
}
void client_before_host(){
    Peers p;p.client_world.values[sd::Clock]++;
    const auto early=p.client_tick();
    need(p.host.acknowledge(2,early,p.error),p.error);
    tc::Receipt receipt;
    need(!Peers::consume(p.host,1,receipt,p.error)&&p.host.state().locked&&has(p.error,"components=clock"),"early divergent receipt was accepted: "+p.error);
}
void without_observer(){
    tc::Queue host(Peers::config(1,nullptr),Peers::valid);tc::Batch batch;tc::Receipt receipt;std::string error;
    need(host.seal(batch,error)&&Peers::consume(host,1,receipt,error),error);
    need(!receipt.digest.present&&!host.state().digest_tick,"digest appeared without an observer");
}
void wire_round_trip(){
    Peers p;const auto receipt=p.client_tick();std::string error;std::vector<uint8_t> bytes;tc::wire::Packet out;
    need(receipt.digest==full(),"Client receipt lacks its digest");
    need(tc::wire::encode({3,receipt},bytes,error),error);
    need(tc::wire::decode(bytes.data(),bytes.size(),out,error)&&std::get<tc::Receipt>(out.value)==receipt,"receipt digest did not survive the wire: "+error);
    need(!tc::wire::decode(bytes.data(),bytes.size()-1,out,error),"truncated digest accepted");
    auto invalid=receipt;invalid.digest.present=uint16_t(1u<<sd::component_count);
    need(!tc::wire::encode({3,invalid},bytes,error),"unknown component bit encoded");
    tc::wire::SnapshotControl control{77,5,8,world,nonce_id,tc::wire::SnapshotPhase::Prepared,2};
    control.witness.fill(7);control.sections[3]=42;
    need(tc::wire::encode({3,control},bytes,error),error);
    need(tc::wire::decode(bytes.data(),bytes.size(),out,error)&&std::get<tc::wire::SnapshotControl>(out.value)==control,"witness sections did not survive the wire: "+error);
}
nlohmann::json observation(){
    return {{"canonical",{{"ledger",{{"cash",10}}},{"regions",{1,2}},
        {"static_construction",{{"regions",{3}},{"root_buildings",{4}},{"path_graph",{5}}}}}}};
}
void witness_sections(){
    const auto base=sd::section_hashes(observation());
    need(sd::difference(base,sd::section_hashes(observation())).empty(),"equal observations differ");
    auto changed=observation();changed["canonical"]["ledger"]["cash"]=11;changed["canonical"]["static_construction"]["path_graph"]={6};
    need(sd::difference(base,sd::section_hashes(changed))=="ledger,path_graph","changed sections are not named: "+sd::difference(base,sd::section_hashes(changed)));
    need(sd::section_hashes(nlohmann::json::object())==sd::Sections{},"missing observation produced hashes");

    const Context context{77,1,1,3,Role::Host,world};std::string error;
    std::array<uint8_t,32> mine{},theirs{};mine.fill(7);theirs.fill(8);
    for(const bool early:{false,true}){
        tc::SnapshotBarrier barrier;need(barrier.arm(context,{1,1,0,nonce_id},5,8,error),error);
        auto remote=barrier.packet(tc::wire::SnapshotPhase::Prepared,2);remote.witness=theirs;remote.sections=sd::section_hashes(changed);
        if(early)need(barrier.receive(2,remote,error),error);
        const bool sealed=barrier.seal(mine,error,base);
        if(!early)need(sealed&&!barrier.receive(2,remote,error),"late differing witness accepted");
        else need(!sealed,"early differing witness accepted");
        need(has(error,"peer=2 tick=5 sections=ledger,path_graph"),"witness failure does not name sections: "+error);
    }
}
// A session that may resync records its first divergence and keeps running until the Host captures.
void divergence_awaits_resync(){
    Peers p(true);
    const auto first=p.client_tick();p.host_tick(1);
    need(p.host.acknowledge(2,first,p.error),p.error);
    p.client_world.values[sd::Cash]++;
    const auto second=p.client_tick();p.host_tick(2);
    const auto third=p.client_tick();p.host_tick(3);
    need(p.host.acknowledge(2,second,p.error)&&!p.host.state().locked,"a repairable divergence locked the Host: "+p.error);
    const auto& divergence=p.host.state().divergence;
    need(divergence&&divergence->tick==2&&divergence->peer==2&&has(divergence->mismatch,"components=cash"),"first divergence not recorded");
    need(p.host.acknowledge(2,third,p.error)&&p.host.state().divergence->tick==2,"a later tick replaced the first divergence");
    need(p.host.state().digest_agreed_tick==1,"a diverged tick was recorded as agreed");
    const auto json=tc::divergence_json(*divergence);
    need(json.at("tick")==2&&json.at("peer")==2&&json.at("components")=="cash","divergence report differs: "+json.dump());
    need(tc::digest_status(p.host.state()).at("divergence").at("tick")==2,"diagnostic status lacks the divergence");
}
// Past the resync limit the divergence ends the session and names the limit.
void divergence_past_limit(){
    Peers p(false,"resync limit reached (3 within 30 minutes)");
    p.client_world.values[sd::Cash]++;
    const auto first=p.client_tick();p.host_tick(1);
    need(!p.host.acknowledge(2,first,p.error)&&p.host.state().locked,"divergence past the limit did not lock the Host");
    need(has(p.error,"components=cash")&&has(p.error,"; resync limit reached (3 within 30 minutes)"),"refusal does not name the limit: "+p.error);
    need(!p.host.state().divergence,"a refused divergence was recorded for resync");
}
// A resync capture accepts a differing world witness and names it; an ordinary one refuses it.
void resync_barrier_accepts_witness(){
    const Context context{77,1,1,3,Role::Host,world};std::string error;
    std::array<uint8_t,32> mine{},theirs{};mine.fill(7);theirs.fill(8);
    auto changed=observation();changed["canonical"]["ledger"]["cash"]=11;
    tc::SnapshotBarrier barrier;
    need(barrier.arm(context,{1,1,0,nonce_id,tc::SnapshotPurpose::Resync},5,8,error),error);
    auto remote=barrier.packet(tc::wire::SnapshotPhase::Prepared,2);remote.witness=theirs;remote.sections=sd::section_hashes(changed);
    need(barrier.seal(mine,error,sd::section_hashes(observation())),error);
    need(barrier.receive(2,remote,error),"resync refused a differing witness: "+error);
    need(has(barrier.witness_differences,"peer=2 tick=5 sections=ledger"),"resync did not name the differing witness: "+barrier.witness_differences);
    tc::SnapshotBarrier too_high;
    need(!too_high.arm(context,{1,1,0,nonce_id,tc::SnapshotPurpose(tc::snapshot_purpose_limit+1)},5,8,error),"unknown snapshot purpose armed");
}
int main(){try{
    compare();first_divergent_tick();report_only_component();redirect_makes_object_ids_fatal();client_before_host();without_observer();wire_round_trip();witness_sections();
    divergence_awaits_resync();divergence_past_limit();resync_barrier_accepts_witness();
    std::cout<<"state digest checks="<<checks<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"state digest failure after checks="<<checks<<": "<<e.what()<<"\n";return 1;}}
