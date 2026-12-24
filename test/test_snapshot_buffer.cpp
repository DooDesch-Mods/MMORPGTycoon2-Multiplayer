#include "mt2mp/net/snapshot_buffer.h"
#include "mt2mp/net/relay_protocol.h"
#include <fstream>
#include <iostream>
#include <cstdlib>
static void check(bool result,const std::string& name) { if(!result) { std::cerr<<"error: "<<name<<'\n'; std::exit(1); } }
int main(int argc,char** argv) {
    using namespace mt2mp::net;
    const auto root=std::filesystem::absolute(argc>1?std::filesystem::path(argv[1]):std::filesystem::path("snapshot_buffer_evidence"))/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    std::filesystem::create_directories(root);
    std::string error; size_t checks=0;
    auto require=[&](bool result,const std::string& name) { check(result,name+" cause="+error); ++checks; };
    SnapshotSha256 known; const uint8_t abc[]{'a','b','c'}; known.add(abc,3);
    require(known.finish()=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","known SHA256");
    std::vector<uint8_t> first(snapshot_chunk_bytes,8); const uint8_t end[]{3,4,5};
    SnapshotSha256 hash; hash.add(first.data(),first.size()); hash.add(end,3); const auto digest=hash.finish();
    auto stage=[&](const std::string& name) { return root/(name+".incoming"); };
    auto target=[&](const std::string& name) { return root/(name+".vrz"); };
    auto begin=[&](SnapshotBuffer& buffer,const std::string& name) { return buffer.begin(snapshot_chunk_bytes+3,2,stage(name),target(name),digest,error); };
    SnapshotBuffer guard;
    require(!guard.begin(snapshot_max_bytes+1,1,stage("large"),target("large"),digest,error),"oversized manifest rejected");
    require(!guard.begin(1,2,stage("count"),target("count"),digest,error),"chunk manifest mismatch rejected");
    require(!guard.begin(0,0,stage("zero"),target("zero"),digest,error),"empty manifest rejected");
    SnapshotBuffer good; require(begin(good,"good"),"manifest accepted");
    require(good.add(0,first.data(),first.size(),error),"first sequential chunk");
    require(!good.complete()&&!std::filesystem::exists(target("good")),"partial snapshot not committed");
    require(good.add(1,end,3,error)&&good.complete(),"last sequential chunk");
    require(good.commit(error)&&good.committed(),"verified atomic commit");
    std::string actual; uint64_t size=0;
    require(hash_snapshot_file(target("good"),actual,size,error)&&actual==digest&&size==snapshot_chunk_bytes+3,"exact content and size preserved");
    require(!std::filesystem::exists(stage("good")),"staging renamed at commit");
    SnapshotBuffer order; require(begin(order,"order"),"order fixture begins");
    require(!order.add(1,end,3,error)&&error.find("order")!=std::string::npos,"out of order rejected");
    require(!order.commit(error)&&!std::filesystem::exists(target("order")),"out of order cannot commit");
    SnapshotBuffer partial; require(begin(partial,"partial"),"partial fixture begins");
    require(partial.add(0,first.data(),first.size(),error),"partial first chunk");
    require(!partial.commit(error)&&std::filesystem::exists(stage("partial"))&&!std::filesystem::exists(target("partial")),"incomplete transfer retained but not accepted");
    SnapshotBuffer truncated; require(begin(truncated,"truncated"),"truncated fixture begins");
    require(!truncated.add(0,first.data(),2,error),"truncated chunk rejected");
    SnapshotBuffer replay; require(begin(replay,"replay")&&replay.add(0,first.data(),first.size(),error),"replay fixture begins");
    require(!replay.add(0,first.data(),first.size(),error)&&!replay.complete(),"identical replay rejected");
    SnapshotBuffer corrupted; require(begin(corrupted,"corrupted"),"corruption fixture begins");
    auto changed=first; changed[8]^=1;
    require(corrupted.add(0,changed.data(),changed.size(),error)&&corrupted.add(1,end,3,error),"corrupted complete stream received");
    require(!corrupted.commit(error)&&error=="snapshot SHA256 mismatch"&&!std::filesystem::exists(target("corrupted")),"corrupted stream never accepted");
    SnapshotBuffer occupied; require(!begin(occupied,"good")&&error.find("refusing overwrite")!=std::string::npos,"existing final preserved");
    SnapshotBuffer missing; require(!missing.begin(1,1,root/"absent/file.incoming",root/"absent/file.vrz",digest,error)&&error.find("Win32=")!=std::string::npos,"disk open cause retained");
    SnapshotBuffer raced; require(begin(raced,"raced")&&raced.add(0,first.data(),first.size(),error)&&raced.add(1,end,3,error),"commit race fixture begins");
    { std::ofstream file(target("raced"),std::ios::binary); file<<"original"; file.close(); require(bool(file),"owned target race fixture written"); }
    require(!raced.commit(error)&&error.find("snapshot final commit Win32=")!=std::string::npos,"commit race does not overwrite");
    require(std::filesystem::file_size(target("raced"))==8&&std::filesystem::exists(stage("raced")),"existing target and failed stage retained");
    SnapshotFileSender sender; require(sender.begin(target("good"),digest,error),"file sender pinned");
    HANDLE writer=CreateFileW(target("good").c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(writer==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_SHARING_VIOLATION,"concurrent source mutation denied");
    require(!sender.finish(error),"source partial EOF not complete");
    std::vector<uint8_t> sent; require(sender.next(sent,error)&&sent==first,"source reads bounded first chunk");
    require(sender.next(sent,error)&&sent.size()==3&&sent[2]==5,"source reads exact final tail");
    require(!sender.next(sent,error),"extra chunk beyond EOF rejected");
    require(sender.finish(error),"source complete EOF and close");
    SnapshotFileSender bad_sender; require(!bad_sender.begin(target("good"),std::string(64,'0'),error)&&error.find("SHA256 differs")!=std::string::npos,"outbound checksum mismatch rejected");
    {
        const auto part=root/"incoming.part";
        auto resume=[&](SnapshotBuffer& buffer,const std::string& name) { return buffer.begin(snapshot_chunk_bytes+3,2,part,target(name),digest,error,true); };
        {
            SnapshotBuffer interrupted; require(resume(interrupted,"resumed")&&interrupted.received_count()==0,"a first attempt holds nothing");
            require(interrupted.add(0,first.data(),first.size(),error),"first attempt receives a chunk"); interrupted.stop();
        }
        { std::ofstream file(part,std::ios::binary|std::ios::app); file<<"x"; file.close(); require(bool(file),"torn chunk fixture written"); }
        SnapshotBuffer again; require(resume(again,"resumed")&&again.received_count()==1&&again.written_bytes()==snapshot_chunk_bytes,"the next attempt keeps whole chunks and drops the torn one");
        require(again.add(1,end,3,error)&&again.commit(error)&&!std::filesystem::exists(part),"resumed content matches its checksum");
        std::filesystem::copy_file(target("resumed"),part);
        SnapshotBuffer whole; require(resume(whole,"whole")&&whole.complete()&&whole.received_count()==2&&whole.commit(error),"complete local content needs no chunk");
        { std::ofstream file(part,std::ios::binary); file<<std::string(snapshot_chunk_bytes,'z'); }
        SnapshotBuffer wrong; require(resume(wrong,"wrong")&&wrong.received_count()==1&&wrong.add(1,end,3,error),"foreign content is only recognised at the end");
        require(!wrong.commit(error)&&error=="snapshot SHA256 mismatch"&&!std::filesystem::exists(part)&&!std::filesystem::exists(target("wrong")),"content with a wrong checksum is deleted, so the next attempt starts anew");
        { std::ofstream file(part,std::ios::binary); file<<std::string(snapshot_chunk_bytes+4,'z'); }
        SnapshotBuffer longer; require(resume(longer,"longer")&&longer.received_count()==0,"a file longer than the content counts for nothing"); longer.stop();
        SnapshotFileSender skipping; require(skipping.begin(target("whole"),digest,error)&&skipping.skip(1,error)&&skipping.next_index()==1,"sender starts behind the held chunks");
        require(skipping.next(sent,error)&&sent==std::vector<uint8_t>(end,end+3)&&skipping.finish(error),"sender sends the missing tail");
        SnapshotFileSender nothing; require(nothing.begin(target("whole"),digest,error)&&!nothing.skip(3,error)&&nothing.skip(2,error)&&nothing.finish(error),"sender has nothing to send when every chunk is held");
        SnapshotFileSender late; require(late.begin(target("whole"),digest,error)&&late.next(sent,error)&&!late.skip(1,error),"a started stream cannot skip");
    }
    using namespace relay; auto packet=frame(Data,3,first.data(),50); Header header{}; std::vector<uint8_t> payload;
    auto fragments=std::vector<uint8_t>(packet.begin(),packet.begin()+7);
    require(pop(fragments,header,payload)==Parse::Incomplete,"fragmented relay header waits");
    fragments.insert(fragments.end(),packet.begin()+7,packet.end());
    require(pop(fragments,header,payload)==Parse::Complete&&payload.size()==50,"fragmented relay frame completes");
    Header oversized{magic,Data,3,1,max_payload+1}; std::vector<uint8_t> malformed(sizeof(oversized)); memcpy(malformed.data(),&oversized,sizeof(oversized));
    require(pop(malformed,header,payload)==Parse::Invalid,"relay oversized length rejected before allocation");

    for(const size_t stage_length:{size_t(260),size_t(310)}) {
        const auto long_root=root/(stage_length==260?L"long-boundary":L"long-\u6e38\u620f");
        std::filesystem::create_directories(long_root);
        const std::wstring suffix=L".vrz.monsters.json";
        const auto filename_length=stage_length-long_root.native().size()-1-9;
        require(filename_length>suffix.size()&&filename_length+9<=255,"long fixture component bounds");
        const auto final=long_root/(std::wstring(filename_length-suffix.size(),L'x')+suffix);
        auto temporary=final;temporary+=L".incoming";
        require(temporary.native().size()==stage_length,"exact long staging path boundary");
        SnapshotBuffer receiver;
        require(receiver.begin(snapshot_chunk_bytes+3,2,temporary,final,digest,error),"long snapshot manifest accepted length="+std::to_string(stage_length));
        require(receiver.add(0,first.data(),first.size(),error)&&receiver.add(1,end,3,error),"long snapshot complete bytes");
        require(receiver.commit(error)&&receiver.committed(),"long snapshot committed without overwrite");
        bool companion_exists=false;
        require(snapshot_file_exists(final,companion_exists,error)&&companion_exists,"long committed companion remains discoverable by native-load existence check");
        require(receiver.target()==final,"long snapshot retains caller path identity");
        actual.clear();size=0;
        require(hash_snapshot_file(final,actual,size,error)&&actual==digest&&size==snapshot_chunk_bytes+3,"long snapshot checksum and content preserved");
        SnapshotBuffer second;
        require(!second.begin(snapshot_chunk_bytes+3,2,temporary,final,digest,error)&&error.find("refusing overwrite")!=std::string::npos,"long existing target preserved");
        SnapshotFileSender long_sender;
        require(long_sender.begin(final,digest,error),"long sender opens verified committed file");
        require(long_sender.next(sent,error)&&sent==first&&long_sender.next(sent,error)&&sent==std::vector<uint8_t>(end,end+3)&&long_sender.finish(error),"long sender full stream and EOF");
    }
    SnapshotFileHandle unicode_missing;
    require(!unicode_missing.open(root/L"absent-\u6e38\u620f"/L"missing.vrz",GENERIC_READ,OPEN_EXISTING,error)&&error.find("Win32=3")!=std::string::npos,"Unicode missing path retains original Win32 cause without throwing");
    std::cout<<"snapshot file guards passed checks="<<checks<<" root="<<root.string()<<"\n";
}
