#include "world_copies.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/runtime_paths.h"
#include "mt2mp/net/snapshot_buffer.h"
#include <atomic>
#include <thread>

namespace mt2mp::world_copies {
namespace {
std::atomic<bool> stopping{false};
// Heap-held and never destroyed unless joined: a joinable std::thread destructor at CRT detach terminates the game.
std::thread* worker=nullptr;
void work(const fs::path records,const fs::path game_data) noexcept {
    try {
        // Reading large copies must not slow down the start of the game.
        if(!SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN))LOG_WARN("[WorldCopies] Background priority refused Win32={}",GetLastError());
        const auto result=clean(records,game_data,net::hash_snapshot_file,
            [](const std::string& cause){LOG_WARN("[WorldCopies] {}",cause);},[]{return stopping.load();});
        LOG_INFO("[WorldCopies] Copies of earlier sessions deleted={} freed_bytes={} kept_changed={} failed={}",result.deleted,result.freed,result.changed,result.failed);
    } catch(const std::exception& error){LOG_ERROR("[WorldCopies] Cleaning failed: {}",error.what());}
}
}
void record(const nlohmann::json& copy) noexcept {
    try {
        const auto target=runtime_paths::diagnostics(fs::path(private_profile::wide_utf8(Config::instance().runtime_root.c_str())))/
            net::snapshot_world_path::utf8_path("snapshot-"+copy.at("snapshot_id").get<std::string>()+".json");
        std::ofstream stream(target,std::ios::binary);
        stream<<copy.dump(2);stream.close();
        if(!stream)throw std::runtime_error("write failed");
    } catch(const std::exception& error){LOG_WARN("[WorldCopies] Copy not recorded, so no later start deletes it: {}",error.what());}
}
void start(const fs::path& records,const fs::path& game_data) {
    if(worker)return;
    stopping=false;worker=new std::thread(work,records,game_data);
}
void shutdown() {
    if(!worker)return;
    stopping=true;worker->join();delete worker;worker=nullptr;
}
}
