#include "world_copies.h"
#include "mt2mp/net/snapshot_buffer.h"
#include <iostream>
namespace fs=std::filesystem;
namespace wc=mt2mp::world_copies;
namespace {
int checks=0;
void require(bool condition,const std::string& cause){++checks;if(!condition)throw std::runtime_error(cause);}
void write(const fs::path& path,const std::string& data){
    fs::create_directories(path.parent_path());
    std::ofstream out(path,std::ios::binary);out<<data;out.close();require(bool(out),"fixture write failed");
}
std::string id(int number){return "00000000-0000-4000-8000-00000000000"+std::to_string(number);}
struct Profile {
    fs::path root,records,data;
    std::vector<std::string> notes;
    explicit Profile(const fs::path& where):root(where),records(where/"diagnostics/multiplayer"),data(where/"game-data") {
        fs::create_directories(records);fs::create_directories(data);
    }
    fs::path file(int number,const std::string& world="Welt ä",const std::string& account="123"){
        return data/account/"save"/mt2mp::net::snapshot_world_path::utf8_path(world)/("snapshot-"+id(number)+".vrz");
    }
    fs::path record(int number){return records/("snapshot-"+id(number)+".json");}
    // number orders the copies by age: a higher one is newer.
    void copy(int number,const std::string& world="Welt ä",const fs::path& where={}){
        const auto path=where.empty()?file(number,world):where;const auto text="world "+std::to_string(number);
        write(path,text);write(fs::path(path.wstring()+L".monsters.json"),"{}");
        auto meta=path;meta.replace_extension(".meta.vrz");write(meta,"meta");
        std::string digest,error;uint64_t bytes=0;require(mt2mp::net::hash_snapshot_file(path,digest,bytes,error),error);
        write(record(number),nlohmann::json{{"snapshot_id",id(number)},{"world_name",world},{"bytes",bytes},{"sha256",digest},
            {"path",mt2mp::net::snapshot_world_path::utf8(path)}}.dump());
        for(const auto& file:{path,record(number)})fs::last_write_time(file,fs::file_time_type::clock::now()-std::chrono::hours(10-number));
    }
    wc::Result clean(bool stop=false){
        notes.clear();
        return wc::clean(records,data,mt2mp::net::hash_snapshot_file,[&](const std::string& note){notes.push_back(note);},[=]{return stop;});
    }
};
void run(const fs::path& root) {
    {
        Profile p(root/"sessions");p.copy(1);p.copy(2);p.copy(3);p.copy(4,"Other");
        const auto folder=p.file(1).parent_path();
        write(folder/"autosave.vrz","world 1");write(folder/("snapshot-"+id(9)+".vrz"),"no record");
        write(folder/"incoming-abc.part","part");
        require(p.clean(true).deleted==0&&fs::exists(p.file(1)),"a stopped cleaning deleted a copy");
        const auto result=p.clean();
        require(result.deleted==2&&!result.failed&&!result.changed&&result.freed>0&&p.notes.empty(),"older copies not deleted");
        for(int number:{1,2}){
            auto meta=p.file(number);meta.replace_extension(".meta.vrz");
            require(!fs::exists(p.file(number))&&!fs::exists(meta)&&!fs::exists(fs::path(p.file(number).wstring()+L".monsters.json"))&&
                !fs::exists(p.record(number)),"copy left a file behind");
        }
        require(fs::exists(p.file(3))&&fs::exists(p.record(3))&&fs::exists(fs::path(p.file(3).wstring()+L".monsters.json")),"newest copy of a world deleted");
        require(fs::exists(p.file(4,"Other")),"only copy of another world deleted");
        require(fs::exists(folder/"autosave.vrz")&&fs::exists(folder/("snapshot-"+id(9)+".vrz"))&&fs::exists(folder/"incoming-abc.part"),"foreign file deleted");
        require(p.clean().deleted==0,"second cleaning found something");
    }
    {
        // The copy of an older chosen save is the newest copy, but not the latest save of the world.
        Profile p(root/"times");p.copy(1);p.copy(2);p.copy(3);
        fs::last_write_time(p.file(3),fs::file_time_type::clock::now()-std::chrono::hours(48));
        require(p.clean().deleted==1&&!fs::exists(p.file(1))&&fs::exists(p.file(2))&&fs::exists(p.file(3)),"latest save of a world deleted");
    }
    {
        // The game saved into a copy: same or different length, both stay.
        Profile p(root/"changed");p.copy(1);p.copy(2);p.copy(3);
        write(p.file(1),"World 1");write(p.file(2),"a longer player save");
        const auto result=p.clean();
        require(result.deleted==0&&result.changed==2&&fs::exists(p.file(1))&&fs::exists(p.file(2))&&fs::exists(p.record(1)),"changed copy deleted");
    }
    {
        // A record is trusted only for a copy in a save folder of this profile.
        Profile p(root/"places");p.copy(8);
        p.copy(1,"Welt ä",p.data/"123/mt2fw-resync"/("snapshot-"+id(1)+".vrz"));
        p.copy(2,"Welt ä",root/"elsewhere/123/save/Welt/snapshot-x.vrz");
        p.copy(3,"Welt ä",p.data/"123/save"/mt2mp::net::snapshot_world_path::utf8_path("Welt ä")/"autosave.vrz");
        p.copy(4,"Welt ä",p.data/"notdigits/save"/mt2mp::net::snapshot_world_path::utf8_path("Welt ä")/("snapshot-"+id(4)+".vrz"));
        write(p.record(5),"broken");
        const auto result=p.clean();
        require(result.deleted==0&&p.notes.size()==1,"record outside its place accepted");
        require(fs::exists(p.data/"123/save"/mt2mp::net::snapshot_world_path::utf8_path("Welt ä")/"autosave.vrz"),"player save deleted");
    }
    {
        // A copy that another program holds open stays with its record and goes next time.
        Profile p(root/"held");p.copy(1);p.copy(2);
        {
            std::string error;mt2mp::net::SnapshotFileHandle held;
            require(held.open(p.file(1),GENERIC_READ,OPEN_EXISTING,error),error);
            const auto result=p.clean();
            require(result.failed==1&&p.notes.size()==1&&fs::exists(p.file(1))&&fs::exists(p.record(1)),"held copy lost its record");
        }
        require(p.clean().deleted==1&&!fs::exists(p.file(1)),"interrupted deletion not completed");
    }
}
}
int main(int argc,char** argv) {
    try{
        if(argc!=2)throw std::runtime_error("usage: test_world_copies <empty folder>");
        const auto root=fs::absolute(argv[1])/mt2mp::private_profile::new_run_id();
        run(root);fs::remove_all(root);
        std::cout<<"world_copies: "<<checks<<" checks passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"error: "<<error.what()<<"\n";return 1;}
}
