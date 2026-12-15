#include "session_reload/resync.h"
#include <iostream>
namespace resync=mt2mp::game::session_reload::resync;
int checks=0;
void need(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}
const std::string token="33333333-3333-4333-8333-333333333333",nonce_id="44444444-4444-4444-8444-444444444444";
resync::Packet packet(){
    resync::Packet p;p.session=91;p.token=token;p.meta=std::string("\x00\x01meta\xff",7);
    auto& r=p.record;r.size=sizeof(r);r.version=MT2FW_MT2_RESYNC_RECORD_VERSION;
    r.session=91;r.world_epoch=4;r.tick=812;r.object_id_counter=70001;
    r.default_rng[0]=1;r.default_rng[1]=2;r.default_rng[2]=3;r.default_rng[3]=~uint64_t(0);r.default_rng_extra=-5;
    r.save_bytes=123456;r.meta_bytes=p.meta.size();
    for(unsigned i=0;i<32;++i){r.save_sha256[i]=static_cast<unsigned char>(i);r.meta_sha256[i]=static_cast<unsigned char>(255-i);}
    std::memcpy(r.nonce,nonce_id.data(),36);
    return p;
}
bool decode(const std::string& raw,resync::Packet& out,std::string& error){
    return resync::decode(reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),out,error);
}
void codec(){
    const auto in=packet();const auto raw=resync::encode(in).dump();
    need(resync::claims(reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size())),"encoded packet is not claimed");
    resync::Packet out;std::string error;
    need(decode(raw,out,error),"round trip failed: "+error);
    need(std::memcmp(&out.record,&in.record,sizeof(in.record))==0,"record changed on the wire");
    need(out.session==in.session&&out.token==in.token&&out.meta==in.meta,"packet identity or meta changed on the wire");
    need(resync::nonce(out.record)==nonce_id,"nonce differs");
    const std::string session_packet="{\"kind\":1}";
    need(!resync::claims(reinterpret_cast<const uint8_t*>(session_packet.data()),uint32_t(session_packet.size())),"reload packet claimed as resync");
}
void rejects(){
    std::string error;resync::Packet out;
    const auto with=[](const std::function<void(nlohmann::ordered_json&)>& change){auto value=resync::encode(packet());change(value);return value.dump();};
    need(!decode(with([](auto& v){v["record"]["tick"]=0;}),out,error),"tick zero accepted");
    need(!decode(with([](auto& v){v["record"]["save_sha256"]="00";}),out,error),"short digest accepted");
    need(!decode(with([](auto& v){v["record"]["meta_bytes"]=1;}),out,error),"meta size mismatch accepted");
    need(!decode(with([](auto& v){v["meta"]="0g";}),out,error),"invalid hex accepted");
    need(!decode(with([](auto& v){v["token"]="short";}),out,error),"short token accepted");
    need(!decode(with([](auto& v){v["extra"]=1;}),out,error),"extra field accepted");
    need(!decode(with([](auto& v){v["record"]["default_rng"]={1,2,3};}),out,error),"short Default RNG accepted");
    auto big=packet();big.meta.assign(resync::meta_limit+1,'m');big.record.meta_bytes=big.meta.size();
    need(!decode(resync::encode(big).dump(),out,error),"oversized meta accepted");
    need(!decode("{\"resync\":1,",out,error),"truncated JSON accepted");
}
void policy(){
    resync::Policy p;const uint64_t minute=60*1000;
    for(int i=0;i<3;++i){need(p.allowed(i*minute),"resync refused under the limit");p.count(i*minute);}
    need(!p.allowed(3*minute)&&p.used(3*minute)==3,"fourth resync inside the window allowed");
    need(p.refusal(3*minute)=="resync limit reached (3 within 30 minutes)","refusal text differs: "+p.refusal(3*minute));
    need(p.allowed(30*minute)&&p.used(30*minute)==2,"oldest resync did not leave the window");
}
void bundles(const std::filesystem::path& root){
    std::filesystem::remove_all(root);
    for(int i=0;i<12;++i){
        char stem[32];std::snprintf(stem,sizeof(stem),"resync-2026121%02d-tick%d",i,i);
        const auto path=resync::write_bundle(root,stem,{{"tick",i}});
        need(std::filesystem::exists(path),"bundle not written");
    }
    std::ofstream(root/"other.json")<<"{}";
    resync::write_bundle(root,"resync-2026121999-tick99",{{"tick",99}});
    size_t count=0;for(const auto& entry:std::filesystem::directory_iterator(root))count+=entry.path().filename().string().starts_with("resync-");
    need(count==resync::bundle_keep,"bundle count differs: "+std::to_string(count));
    need(!std::filesystem::exists(root/"resync-202612100-tick0.json")&&std::filesystem::exists(root/"other.json"),"rotation removed the wrong files");
    std::filesystem::remove_all(root);
}
int main(int argc,char** argv){try{
    codec();rejects();policy();
    bundles(argc>1?std::filesystem::path(argv[1]):std::filesystem::temp_directory_path()/"mt2mp-resync-bundles");
    std::cout<<"resync checks="<<checks<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"resync failure after checks="<<checks<<": "<<e.what()<<"\n";return 1;}}
