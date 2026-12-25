#pragma once
#include "mt2mp/core/private_profile_paths.h"
#include "mt2mp/net/snapshot_world_path.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

// Every shared world start writes a copy of the world into its save folder, "snapshot-<id>.vrz", and a record with the
// SHA-256 of that copy into the diagnostics folder. The next game start deletes the copies of earlier runs.
namespace mt2mp::world_copies {
namespace fs=std::filesystem;
struct Copy {
    std::string id,sha;
    uint64_t bytes=0;
    fs::path file,record;
    fs::file_time_type created{},written{};
};
struct Result {
    size_t deleted=0,changed=0,failed=0;
    uint64_t freed=0;
};
using Hash=std::function<bool(const fs::path&,std::string& digest,uint64_t& bytes,std::string& error)>;
using Note=std::function<void(const std::string&)>;

inline bool plain_file(const fs::path& path) {
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES) {
        const auto cause=GetLastError();
        if(cause==ERROR_FILE_NOT_FOUND||cause==ERROR_PATH_NOT_FOUND)return false;
        throw std::runtime_error("attributes unavailable Win32="+std::to_string(cause));
    }
    if(attributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("link or folder instead of a file");
    return true;
}
// The game writes to its user folder or to one folder per Steam account below it.
inline bool owned_place(const fs::path& file,const fs::path& game_data,const std::string& world,const std::string& id) {
    if(private_profile::equal(file,net::snapshot_world_path::physical(game_data,world,id)))return true;
    const auto account=file.parent_path().parent_path().parent_path();
    const auto digits=account.filename().wstring();
    return !digits.empty()&&digits.size()<=20&&digits.find_first_not_of(L"0123456789")==std::wstring::npos&&
        private_profile::equal(account.parent_path(),game_data)&&
        private_profile::equal(file,net::snapshot_world_path::physical(account,world,id));
}
// The copies that earlier runs recorded and that still exist, per world folder.
inline std::map<fs::path,std::vector<Copy>> recorded(const fs::path& records,const fs::path& game_data,const Note& note) {
    std::map<fs::path,std::vector<Copy>> worlds;
    if(!fs::is_directory(records))return worlds;
    for(const auto& entry:fs::directory_iterator(records)) {
        const auto name=entry.path().filename().wstring();
        if(!name.starts_with(L"snapshot-")||!name.ends_with(L".json"))continue;
        try {
            if(!plain_file(entry.path()))continue;
            if(entry.file_size()>16*1024*1024)throw std::runtime_error("larger than 16 MB");
            std::ifstream stream(entry.path(),std::ios::binary);
            const auto value=nlohmann::json::parse(stream);
            const auto id=value.at("snapshot_id").get<std::string>(),world=value.at("world_name").get<std::string>();
            net::snapshot_world_path::require(world,id);
            Copy copy{id,value.at("sha256").get<std::string>(),value.at("bytes").get<uint64_t>(),
                net::snapshot_world_path::utf8_path(value.at("path").get<std::string>()).lexically_normal(),entry.path(),entry.last_write_time()};
            // Exports and resync captures keep the same kind of record, but their file lies elsewhere.
            if(name!=net::snapshot_world_path::utf8_path("snapshot-"+id+".json").wstring()||!owned_place(copy.file,game_data,world,id))continue;
            if(!plain_file(copy.file))continue;
            copy.written=fs::last_write_time(copy.file);
            worlds[copy.file.parent_path()].push_back(std::move(copy));
        } catch(const std::exception& error) {
            note("Record "+net::snapshot_world_path::utf8(entry.path().filename())+" skipped: "+error.what());
        }
    }
    return worlds;
}
// Runs before this process has a session. The newest copy of a world stays: a Client may have no other save of that
// world, and an identical copy saves the next transfer. The copy of a chosen save keeps the time of that save, so the
// one with the latest file time stays too: the lobby loads the latest save of a world. A copy whose content differs
// from its record stays as well, because the game wrote into it later.
inline Result clean(const fs::path& records,const fs::path& game_data,const Hash& hash,const Note& note,const std::function<bool()>& stop) {
    Result result;
    for(const auto& [folder,copies]:recorded(records,game_data,note)) {
        const auto newest=std::max_element(copies.begin(),copies.end(),[](const Copy& a,const Copy& b){return a.created<b.created;})->id;
        const auto latest=std::max_element(copies.begin(),copies.end(),[](const Copy& a,const Copy& b){return a.written<b.written;})->id;
        for(const auto& copy:copies) {
            if(copy.id==newest||copy.id==latest)continue;
            if(stop())return result;
            try {
                private_profile::DirectoryPins pins;pins.verify(folder);
                std::string digest,error;uint64_t bytes=0;
                if(fs::file_size(copy.file)==copy.bytes&&!hash(copy.file,digest,bytes,error))throw std::runtime_error(error);
                if(digest!=copy.sha||bytes!=copy.bytes){++result.changed;continue;}
                auto meta=copy.file;meta.replace_extension(L".meta.vrz");
                // The world file and its record go last, so the next start completes an interrupted deletion.
                for(const auto& file:{fs::path(copy.file.wstring()+L".monsters.json"),meta,copy.file,copy.record})if(plain_file(file)) {
                    const auto size=fs::file_size(file);
                    fs::remove(file);
                    result.freed+=size;
                }
                ++result.deleted;
            } catch(const std::exception& error) {
                ++result.failed;note("World copy "+copy.id+" not deleted: "+error.what());
            }
        }
    }
    return result;
}

// Records a copy that this process just wrote.
void record(const nlohmann::json& copy) noexcept;
void start(const fs::path& records,const fs::path& game_data);
void shutdown();
}
