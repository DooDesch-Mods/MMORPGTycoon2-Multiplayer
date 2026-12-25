#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "production.h"
#include "protocol.h"
#include "resync.h"
#include "recovery_wire.h"
#include "native_open_witness.h"
#include "../../core/framework_version.h"
#include "mt2mp/core/framework_open_paths.h"
#include "mt2mp/core/runtime_paths.h"
#include "monster_snapshot_companion.h"
#include "mt2mp/net/snapshot_buffer.h"
namespace mt2mp { void ordered_snapshot_diagnostics(); }
#include "typed_action_runtime.h"
#include "prepare_flow.h"
#include "ordered_startup.h"
#include "lobby_operations.h"
#include "time_integration.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/snapshot_sync.h"
#include <Windows.h>
#include <bcrypt.h>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>

namespace mt2mp::game::session_reload {
namespace {
using json=nlohmann::json;
enum class Phase {Idle,Capture,ReturnTitle,Retire,Peers,Handshake,Prepare,Playing,Failed,CaptureReady,CaptureWait};
Phase phase=Phase::Idle;
Barrier barrier;
DWORD thread=0;
bool initialized=false,manual_requested=false,was_host=false,had_world=false,title_requested=false;
bool client_request_pending=false,ordered_reload=false;
uint64_t retirement_before=0;
uint64_t client_request_began=0;
uint64_t began=0,request_count=0,completed_count=0,rejected_count=0,ordered_handoffs=0;
uint64_t old_session=0;
float resume_scale=0;
std::string operation,saved_snapshot,saved_world_name,first_failure,last_wait;
std::string last_failure;
json last_ordered_handoff=json::object();
// The active ordered reload repairs a divergence.
bool resync_reload=false;
// The completed resync capture: Save file, identities and companion.
json resync_capture_result=nullptr;
// Outlives each reload: the resync limit, and the bytes and record between the
// Host's capture and the next session's bind and activation.
struct ResyncState {
    resync::Policy policy;
    struct Held {resync::Packet packet;std::string world,save;bool host=false;};
    std::optional<Held> held;
    std::optional<MT2FW_MT2_ResyncRecord> bound;
    uint64_t reported_session=0,reported_tick=0,completed=0,dropped=0;
    json last_report=nullptr;
};
ResyncState resync_state;
std::string physfs_write_dir(){
    using GetWriteDir=const char*(*)();
    const auto module=GetModuleHandleW(L"libphysfs.dll");
    const auto getter=module?reinterpret_cast<GetWriteDir>(GetProcAddress(module,"PHYSFS_getWriteDir")):nullptr;
    const auto* actual=getter?getter():nullptr;
    if(!actual||!*actual)throw std::runtime_error("PHYSFS write directory unavailable");
    return actual;
}
std::filesystem::path snapshot_file(const std::string& world,const std::string& uuid,bool create){
    return framework_open_paths::snapshot(framework_open_paths::absolute(Config::instance().runtime_root),physfs_write_dir().c_str(),world,uuid,create);
}
void write_exclusive(const std::filesystem::path& path,const std::string& bytes){
    const auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("resync file create failed Win32="+std::to_string(GetLastError())+" path="+path.string());
    DWORD written=0;
    const bool wrote=bytes.size()<=MAXDWORD&&WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size();
    const auto write_error=wrote?0:GetLastError();
    if(!CloseHandle(file))throw std::runtime_error("resync file close failed Win32="+std::to_string(GetLastError()));
    if(!wrote)throw std::runtime_error("resync file write failed Win32="+std::to_string(write_error)+" path="+path.string());
}
// Runs inside the Host's held service once the Framework holds the save of the held tick.
// The save becomes this world's snapshot file so the next selection distributes it.
bool keep_host_resync(const MT2FW_MT2_ResyncRecord& record,std::string&& save,std::string&& meta,std::string& error){
    try{
        if(meta.size()>resync::meta_limit){error="Resync meta part exceeds "+std::to_string(resync::meta_limit)+" bytes";return false;}
        std::string world;if(!native::read_active_world_folder(world,error))return false;
        const auto id=resync::nonce(record);
        const auto path=snapshot_file(world,id,true);
        auto meta_path=path;meta_path.replace_extension(".meta.vrz");
        write_exclusive(path,save);write_exclusive(meta_path,meta);
        ResyncState::Held held;held.packet.record=record;held.packet.meta=std::move(meta);held.world=world;held.save=std::move(save);held.host=true;
        resync_state.held=std::move(held);
        LOG_INFO("[Resync] Host save kept nonce={} tick={} world={} save_bytes={} meta_bytes={}",id,record.tick,world,record.save_bytes,record.meta_bytes);
        error.clear();return true;
    }catch(const std::exception& cause){error=std::string("Resync Host save not kept: ")+cause.what();return false;}
}
// Names the divergence before the resync replaces the diverged worlds.
void write_resync_report(const json& divergence,uint64_t now){
    std::string framework,version_error;
    if(!framework_version::loaded_module_version(GetModuleHandleW(L"MT2Framework.dll"),framework,version_error))framework=version_error;
    SYSTEMTIME utc{};GetSystemTime(&utc);
    std::array<char,32> stamp{};
    std::snprintf(stamp.data(),stamp.size(),"%04u%02u%02uT%02u%02u%02u%03u",utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds);
    json bundle={{"schema","mt2mp-resync-report-v1"},{"utc",stamp.data()},{"session",net::session_wire::session_id()},
        {"snapshot_uuid",net::current_snapshot_id()},{"divergence",divergence},
        {"state_digest",typed_action_runtime::ordered_snapshot_status().value("state_digest",json(nullptr))},
        {"multiplayer_version",MOD_VERSION},{"framework_version",framework},
        {"resync_count",resync_state.policy.used(now)},{"resync_limit",resync::Policy::limit},{"window_minutes",resync::Policy::window_ms/60000}};
    try{
        const auto path=resync::write_bundle(runtime_paths::diagnostics(framework_open_paths::absolute(Config::instance().runtime_root)),
            std::string("resync-")+stamp.data()+"-tick"+std::to_string(divergence.value("tick",uint64_t(0))),bundle);
        bundle["path"]=path.string();
        LOG_INFO("[Resync] Report bundle written path={}",path.string());
    }catch(const std::exception& cause){bundle["write_error"]=cause.what();LOG_ERROR("[Resync] Report bundle not written: {}",cause.what());}
    resync_state.last_report=std::move(bundle);
}
bool bind_thread(std::string& error){
    if(thread){
        if(thread==GetCurrentThreadId())return true;
        error="world reload caller differs from bound game thread";return false;
    }
    uintptr_t image=0;uint32_t actual=0;std::string sha;
    if(!native::read_resolver_receipt(image,actual,sha,error))return false;
    if(!image||!actual||actual!=GetCurrentThreadId()||
       sha!="7efd8ee7b97f78362e7a2f8116b327fa6b756bdce23114b68143c4c9d2dd50eb"){
        error="world reload exact native image/game-thread binding differs";return false;
    }
    thread=actual;error.clear();return true;
}
const char* label(){
    switch(phase){
    case Phase::Idle:return "Connected";
    case Phase::Capture:case Phase::CaptureReady:case Phase::CaptureWait:return "Saving shared world";
    case Phase::ReturnTitle:case Phase::Retire:case Phase::Peers:return "Preparing shared world";
    case Phase::Handshake:return "Connecting players";
    case Phase::Prepare:return "Loading shared world";
    case Phase::Playing:return "Synchronizing world";
    case Phase::Failed:return "Session unavailable";
    }
    return "Session unavailable";
}
void enter(Phase value){phase=value;began=GetTickCount64();last_wait.clear();LOG_INFO("[WorldReload] {}",label());}
void wait(const std::string& cause){
    if(last_wait!=cause){LOG_INFO("[WorldReload] Waiting: {}",cause);last_wait=cause;}
}
std::string token(std::string& error){
    std::array<uint8_t,16> bytes{};
    const auto result=BCryptGenRandom(nullptr,bytes.data(),ULONG(bytes.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if(result<0){error="world reload token generation NTSTATUS="+std::to_string(result);return {};}
    bytes[6]=uint8_t((bytes[6]&15)|64);bytes[8]=uint8_t((bytes[8]&63)|128);
    std::array<char,37> text{};
    std::snprintf(text.data(),text.size(),"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        bytes[0],bytes[1],bytes[2],bytes[3],bytes[4],bytes[5],bytes[6],bytes[7],bytes[8],bytes[9],bytes[10],bytes[11],bytes[12],bytes[13],bytes[14],bytes[15]);
    return text.data();
}
bool send(uint64_t peer,const Packet& packet,std::string& error){
    if(!valid(packet)){error="world reload outbound identity invalid";return false;}
    const auto raw=encode(packet).dump(-1,' ',false,json::error_handler_t::replace);
    if(!net::session_wire::send(channel,reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),peer)){
        error="world reload send not acknowledged: "+net::session_wire::failure_reason();return false;
    }
    error.clear();return true;
}
bool send_required(const Packet& packet,std::string& error){
    for(uint64_t peer=2;peer<=4;++peer)if(packet.required&(1u<<(peer-1)))if(!send(peer,packet,error))return false;
    return true;
}
void fail(const std::string& cause,bool notify=true){
    if(first_failure.empty())first_failure=cause.empty()?"world reload failed without cause":cause;
    last_failure=first_failure;
    if(phase!=Phase::Failed){
        LOG_ERROR("[WorldReload] Failed phase={} cause={}",label(),first_failure);
        if(notify&&barrier.active()&&net::session_wire::connected()&&net::session_wire::session_id()==old_session){
            auto packet=barrier.packet();packet.kind=Kind::Failed;packet.cause=first_failure.substr(0,512);
            std::string error;
            const bool queued=was_host?send_required(packet,error):send(1,packet,error);
            if(!queued)LOG_ERROR("[WorldReload] Failure notification not acknowledged: {}",error);
        }
        phase=Phase::Failed;
    }
}
bool freeze(std::string& error){
    if(native::in_game()&&!native::set_clock(true,1,error))return false;
    return typed_action_runtime::begin_world_reload(error);
}
bool host_begin(std::string& error,bool resync=false){
    const auto controller=typed_action_runtime::controller_status();
    if(controller.value("pending",false)||lobby_operations::pending()||!lobby_operations::executor_idle()){
        error="current action or native operation is still active";return false;
    }
    if(controller.value("locked",false)||controller.value("live_failure_terminal",false)){
        error="existing Controller failed: "+controller.value("cause",std::string{});fail(error);return false;
    }
    const auto prepare=lobby_prepare::status();
    if(prepare.value("state",0)!=0&&!prepare.value("playing",false)){
        error="initial shared world preparation is still active";return false;
    }
    const auto id=token(error);if(id.empty()){fail(error);return false;}
    ordered_reload=ordered_startup::selected();
    const auto required=net::session_wire::peer_mask();
    if(ordered_reload&&ordered_startup::started()&&!resync&&!typed_action_runtime::ordered_admission_ready()){
        error="the running world still saves or finishes its start";return false;
    }
    if(ordered_reload&&(!ordered_startup::started()||net::session_wire::membership_retirement_mask()!=required)){
        error="Ordered reload requires every original process before shared capture";fail(error);return false;
    }
    if(resync&&!ordered_reload){error="Resync requires the running ordered session";fail(error);return false;}
    resync_reload=resync;
    if(resync)resync_state.held.reset();
    Packet packet{resync?Kind::ResyncBegin:ordered_reload?Kind::OrderedBegin:Kind::Begin,net::session_wire::session_id(),
        ordered_reload?required:net::session_wire::membership_retirement_mask(),id,{}};
    if(!barrier.begin(packet,1,error)){fail(error);return false;}
    old_session=packet.session;was_host=true;had_world=native::in_game();resume_scale=0;title_requested=false;
    if(had_world){native::ClockState clock;if(!native::read_clock(clock,error)){fail(error);return false;}resume_scale=ordered_reload?clock.time_scale:(clock.paused?0:clock.time_scale);}
    if(ordered_reload){
        if(!had_world||!typed_action_runtime::hold_ordered_snapshot_for_reload(id,error)||
           !barrier.capture_ready(1,barrier.capture_ready_packet(),error)){fail(error);return false;}
    }else if(!freeze(error)){fail(error);return false;}
    if(!send_required(packet,error)){fail(error);return false;}
    manual_requested=false;++request_count;
    if(ordered_reload){last_ordered_handoff=json::object();enter(Phase::CaptureReady);return true;}
    if(had_world){
        if(!lobby_operations::submit("capture_local_snapshot",json::object(),operation,error)){fail(error);return false;}
        enter(Phase::Capture);
    }else enter(Phase::ReturnTitle);
    return true;
}
#include "recovery_runtime.inc"
// A Client keeps the Host's resync record until its next bind stages the matching bytes.
void resync_receive(uint64_t sender,const uint8_t* bytes,uint32_t size){
    resync::Packet packet;std::string error;
    if(!resync::decode(bytes,size,packet,error)){++rejected_count;LOG_WARN("[Resync] Record rejected sender={} cause={}",sender,error);return;}
    const auto local=net::session_wire::local_peer();
    if(sender!=1||local==1||packet.session!=net::session_wire::session_id()||!barrier.active()||barrier.packet().kind!=Kind::ResyncBegin||
       packet.token!=barrier.packet().token||phase!=Phase::CaptureWait||!resync_reload){
        ++rejected_count;LOG_WARN("[Resync] Record outside its resync reload sender={} phase={}",sender,label());return;
    }
    ResyncState::Held held;held.packet=std::move(packet);
    LOG_INFO("[Resync] Record received nonce={} tick={} save_bytes={}",resync::nonce(held.packet.record),held.packet.record.tick,held.packet.record.save_bytes);
    resync_state.held=std::move(held);
}
void receive(uint64_t sender,const uint8_t* bytes,uint32_t size){
    if(resync::claims(bytes,size)){
        std::string error;if(!bind_thread(error)){fail(error,false);return;}
        resync_receive(sender,bytes,size);return;
    }
    if(bytes&&size&&size<=4096&&recovery_receive(sender,bytes,size))return;
    Packet packet;std::string error;
    if(!bind_thread(error)){fail(error,false);return;}
    if(!decode(bytes,size,packet,error)){++rejected_count;LOG_WARN("[WorldReload] Packet rejected sender={} cause={}",sender,error);return;}
    if(packet.session!=net::session_wire::session_id()){++rejected_count;return;}
    const auto local=net::session_wire::local_peer();
    const auto mask=net::session_wire::peer_mask();
    if(sender<1||sender>4||sender==local||!(mask&(1u<<(sender-1)))){++rejected_count;LOG_WARN("[WorldReload] Physical sender outside current binding");return;}
    if(packet.kind==Kind::Request){
        if(local!=1||phase!=Phase::Idle||packet.required!=mask){++rejected_count;return;}
        manual_requested=true;return;
    }
    if(packet.kind==Kind::Begin||ordered_begin(packet.kind)){
        if(sender!=1||local==1||!(packet.required&(1u<<(local-1)))||(packet.required&~mask)){
            ++rejected_count;LOG_WARN("[WorldReload] Begin requires current physical Host/quorum");return;
        }
        // The Host can start the next change before this frame saw the new epoch connect. It sends Begin only once.
        admit_refreshed_ordered_client();
        if(barrier.active()){
            if(barrier.packet()!=packet){++rejected_count;LOG_WARN("[WorldReload] Conflicting Begin while world retirement active");}
            return;
        }
        if(ordered_begin(packet.kind)!=ordered_startup::selected()||
           (ordered_begin(packet.kind)&&(!ordered_startup::started()||packet.required!=mask))){
            fail("Reload Begin mode or full ordered cohort differs");return;
        }
        if(phase!=Phase::Idle||!barrier.begin(packet,uint8_t(local),error)){fail(error.empty()?"world reload Begin while native operation active":error);return;}
        old_session=packet.session;was_host=false;had_world=native::in_game();title_requested=false;++request_count;
        client_request_pending=false;
        ordered_reload=ordered_begin(packet.kind);
        resync_reload=packet.kind==Kind::ResyncBegin;
        if(resync_reload){resync_state.held.reset();LOG_ERROR("[Resync] Host repairs a divergence session={} token={}",packet.session,packet.token);}
        if(ordered_reload){
            if(!had_world||!typed_action_runtime::hold_ordered_snapshot_for_reload(packet.token,error)||
               !send(1,barrier.capture_ready_packet(),error)){fail(error);return;}
            last_ordered_handoff=json::object();enter(Phase::CaptureWait);return;
        }
        if(!freeze(error)){fail(error);return;}
        enter(Phase::ReturnTitle);return;
    }
    if(!barrier.active()||packet.token!=barrier.packet().token||packet.required!=barrier.packet().required){++rejected_count;return;}
    if(packet.kind==Kind::CaptureReady){
        if(!ordered_reload||local!=1||!barrier.capture_ready(sender,packet,error)){
            fail(error.empty()?"Unexpected ordered reload CaptureReady":error);return;
        }
        return;
    }
    if(packet.kind==Kind::Captured){
        if(ordered_reload&&sender==1&&local!=1&&(phase==Phase::ReturnTitle||phase==Phase::Retire||phase==Phase::Handshake))return;
        if(!ordered_reload||sender!=1||local==1||phase!=Phase::CaptureWait||
           !typed_action_runtime::ordered_snapshot_reload_held(packet.token,error)){
            fail(error.empty()?"Ordered reload Captured lacks exact released hold":error);return;
        }
        if(resync_reload&&!resync_state.held){fail("Resync Captured arrived without the Host's record");return;}
        enter(Phase::ReturnTitle);return;
    }
    if(packet.kind==Kind::Failed){fail("peer="+std::to_string(sender)+" world reload: "+packet.cause,false);return;}
    if(packet.kind!=Kind::Ready||local!=1||!barrier.acknowledge(sender,packet,error)){
        ++rejected_count;LOG_WARN("[WorldReload] Ready rejected: {}",error);return;
    }
}
void clear(){
    recovery_state={};
    barrier.clear();phase=Phase::Idle;manual_requested=was_host=had_world=title_requested=client_request_pending=false;old_session=began=client_request_began=0;
    ordered_reload=resync_reload=false;resync_capture_result=nullptr;retirement_before=0;operation.clear();saved_snapshot.clear();saved_world_name.clear();first_failure.clear();last_wait.clear();
}
}
bool bind_recovery(recovery::Owner& owner,ordered_session::ProofOwner& proof,const MT2FW_MT2_StepRecoveryDraftV1& api,
                   const MT2FW_MT2_StepReceipt& armed,uint8_t mask,std::string& error){
    if(recovery_state.owner||phase!=Phase::Idle){error="Recovery binding conflicts with an existing reload owner";return false;}
    recovery_state.owner=&owner;
    return owner.bind(api,armed,mask,proof,[](auto& cohort,std::string& cause){
        if(Config::instance().local_test)net::tick_local_session();
        else if(!net::session_wire::tick(cause))return false;
        return net::session_wire::read_process_cohort(cohort,cause);
    },[](auto& current,const auto& receipt,std::string& cause){
        if(recovery_service(current,receipt,cause))return true;
        fail(cause,false);
        if(recovery_state.active){
            auto packet=recovery_packet(recovery::Kind::Failed);packet.cause=first_failure.substr(0,512);
            if(recovery::valid(packet)){
                std::string notification;
                if(!(was_host?recovery_send_survivors(packet,notification):recovery_send(packet,1,notification)))
                    LOG_ERROR("[WorldReload] Recovery failure notification failed: {}",notification);
            }
        }
        return false;
    },&typed_action_runtime::recovery_witness,[](const auto&,const auto& expected,std::string& cause){
        MT2FW_MT2_RecoveryPublication actual{};if(!recovery_file(actual,cause))return false;
        if(expected.size!=sizeof(expected)||expected.reserved||expected.file_bytes!=actual.file_bytes||expected.companion_bytes!=actual.companion_bytes||
           std::memcmp(expected.file_sha256,actual.file_sha256,32)||std::memcmp(expected.companion_sha256,actual.companion_sha256,32)){
            cause="Recovery publication changed during actual complete file/companion readback";return false;
        }
        cause.clear();return true;
    },error);
}
bool recovery_capture_pending(const std::string& id){
    return phase!=Phase::Failed&&first_failure.empty()&&recovery_state.active&&was_host&&recovery_state.owner&&recovery_state.owner->cause().empty()&&recovery_state.prepared&&!recovery_state.published&&
        !id.empty()&&id==recovery_state.capture_id&&id==operation;
}
bool retire_recovery_owner(const recovery::Owner& owner,std::string& error){
    if(recovery_state.owner&&recovery_state.owner!=&owner){error="Recovery retirement owner differs from the actual unbound Step";return false;}
    recovery_state.owner=nullptr;error.clear();return true;
}
bool recovery_capture_consumed(const std::string& id,std::string& error){
    if(!recovery_capture_pending(id)){error="Recovery capture lacks its retained Host request";return false;}
    MT2FW_MT2_RecoveryReceipt receipt{};if(!recovery_state.owner->read(receipt,error))return false;
    if(receipt.phase!=MT2FW_MT2_RECOVERY_CONSUMED||receipt.capture_attempted!=1||receipt.capture_returned!=0){
        error="Recovery capture requires the exact consumed receipt before its original Save";return false;
    }
    error.clear();return true;
}
bool recovery_capture_completed(const std::string& id){
    return recovery_capture_pending(id)&&recovery_state.last.phase==MT2FW_MT2_RECOVERY_CAPTURED&&recovery_state.last.capture_returned==1;
}
bool recovery_active(){
    return ordered_startup::selected()&&recovery_state.owner&&
        recovery_state.owner->receipt().phase>=MT2FW_MT2_RECOVERY_INTERRUPTED;
}
bool retain_recovery_capture(const std::string& id,recovery::Owner::Capture capture,std::string& error){
    if(!recovery_capture_pending(id)||recovery_state.captured||recovery_state.capture||!capture||
       recovery_state.last.phase!=MT2FW_MT2_RECOVERY_SEALED){error="Recovery capture callback lacks its single sealed Host request";return false;}
    recovery_state.capture=std::move(capture);error.clear();return true;
}
bool recovery_read(const std::string& id,const std::function<bool(std::string&)>& read,std::string& error){
    if(!recovery_capture_pending(id)||!recovery_state.owner){error="Recovery completion read lacks its owned capture request";return false;}
    MT2FW_MT2_RecoveryReceipt receipt{};if(!recovery_state.owner->read(receipt,error))return false;
    return typed_action_runtime::read_recovery_snapshot(receipt,read,error);
}
bool initialize(std::string& error){
    if(initialized){error.clear();return true;}
    if(!net::session_wire::claim_handler(channel,receive,error))return false;
    initialized=true;error.clear();return true;
}
bool busy(){return phase!=Phase::Idle;}
void admit_refreshed_ordered_client(){
    if(!was_host&&phase==Phase::Handshake&&GetCurrentThreadId()==thread&&
       !ordered_startup::selected()&&net::session_wire::connected()&&net::session_wire::session_id()!=old_session){
        ++(ordered_reload?ordered_handoffs:completed_count);
        LOG_INFO("[WorldReload] Connected again; ready for the Host's next message session={}",net::session_wire::session_id());
        clear();
    }
}
bool release_for_leave(std::string& error){
    if(recovery_state.active){error="Original-peer recovery still owns its native export and survivor retirement";return false;}
    if(GetCurrentThreadId()!=thread||lobby_operations::pending()){
        error="world reload Leave waits for the current native operation; it was not cancelled";return false;
    }
    if(resync_state.held){LOG_INFO("[Resync] Leave drops the unbound resync bytes nonce={}",resync::nonce(resync_state.held->packet.record));resync_state.held.reset();}
    clear();error.clear();return true;
}
bool request_resync(std::string& error){
    if(!initialized||!bind_thread(error)||phase!=Phase::Idle||manual_requested||client_request_pending||!net::session_wire::connected()){
        error="resync requires the idle current game-thread session";return false;
    }
    if(net::session_wire::local_peer()==1){manual_requested=true;error.clear();return true;}
    const auto id=token(error);if(id.empty())return false;
    if(!send(1,{Kind::Request,net::session_wire::session_id(),net::session_wire::peer_mask(),id,{}},error))return false;
    client_request_pending=true;client_request_began=GetTickCount64();return true;
}
void tick()try{
    if(!initialized)return;
    std::string thread_error;if(!bind_thread(thread_error)){fail(thread_error);return;}
    std::string recovery_error;
    if(recovery_tick(recovery_error))return;
    if(phase==Phase::Idle){
        if(recovery_state.owner&&ordered_startup::started()&&net::session_wire::membership_pending()){
            bool interrupted=false;
            if(!recovery_state.owner->transport_interrupted(interrupted,recovery_error)){fail(recovery_error,false);return;}
            if(interrupted){wait("awaiting original-peer recovery admission at the held Step boundary");return;}
        }
        if(client_request_pending&&GetTickCount64()-client_request_began>=uint64_t(net::snapshot_native_load_timeout_seconds)*1000){
            fail("world reload request timed out waiting for the Host begin; request was not replayed");return;
        }
        // The Host repairs a recorded divergence before any other reload.
        if(net::session_wire::connected()&&net::session_wire::local_peer()==1&&ordered_startup::started()){
            const auto divergence=typed_action_runtime::ordered_divergence();
            if(!divergence.is_null()){
                const auto session=net::session_wire::session_id();const auto tick=divergence.value("tick",uint64_t(0));
                if(resync_state.reported_session!=session||resync_state.reported_tick!=tick){
                    const auto now=GetTickCount64();
                    resync_state.reported_session=session;resync_state.reported_tick=tick;resync_state.policy.count(now);
                    LOG_ERROR("[Resync] Divergence session={} tick={} peer={} components={} resync={}/{}",session,tick,
                        divergence.value("peer",uint64_t(0)),divergence.value("components",std::string{}),resync_state.policy.used(now),resync::Policy::limit);
                    write_resync_report(divergence,now);
                }
                std::string error;if(!host_begin(error,true)&&phase!=Phase::Failed)wait(error);
                return;
            }
        }
        if(net::session_wire::connected()&&net::session_wire::local_peer()==1&&
           (manual_requested||net::session_wire::membership_pending())){
            std::string error;if(!host_begin(error)&&phase!=Phase::Failed)wait(error);
        }
        return;
    }
    if(phase==Phase::Failed)return;
    if(GetTickCount64()-began>=uint64_t(net::snapshot_native_load_timeout_seconds)*1000){
        fail("world reload timeout phase="+std::string(label())+" required<900s; native operation retained");return;
    }
    if(!net::session_wire::connected()&&phase!=Phase::Handshake&&phase!=Phase::Prepare&&phase!=Phase::Playing){
        fail("world reload lost original transport: "+net::session_wire::failure_reason());return;
    }
    std::string error;
    if(ordered_reload&&phase!=Phase::Handshake&&phase!=Phase::Prepare&&phase!=Phase::Playing&&
       net::session_wire::membership_retirement_mask()!=barrier.packet().required){
        fail("Ordered reload lost an original process; cohort cannot shrink");return;
    }
    if(phase==Phase::CaptureWait)return;
    if(phase==Phase::CaptureReady){
        if(!barrier.capture_complete())return;
        if(resync_reload){
            resync_capture_result=nullptr;
            if(!lobby_operations::submit("capture_resync_snapshot",json::object(),operation,error)){fail(error);return;}
            enter(Phase::Capture);return;
        }
        if(!lobby_operations::submit("capture_local_snapshot",json::object(),operation,error)){fail(error);return;}
        enter(Phase::Capture);
    }
    if(phase==Phase::Capture&&resync_reload){
        if(resync_capture_result.is_null()){
            json response;if(!lobby_operations::take_response(operation,response)){wait("resync capture of the held tick");return;}
            if(!response.value("ok",false)){fail("Resync capture failed: "+response.value("error",json::object()).value("message",std::string("no cause")));return;}
            const auto& result=response.at("result");
            if(result.value("state",std::string{})!="snapshot_file_complete"||!result.value("export_only",false)||
               !result.value("companion_complete",false)||result.value("distribution_requested",true)||
               result.value("snapshot_identities_published",true)||!result.value("building_bindings_confirmed",false)){
                fail("Resync capture lacks isolated completed Save, identities and companion: "+result.value("building_identity_error",std::string{}));return;
            }
            resync_capture_result=result;
        }
        const auto snapshot=typed_action_runtime::ordered_snapshot_status();
        if(snapshot.value("phase",std::string{})=="failed"){fail("Resync capture failed: "+snapshot.value("cause",std::string{}));return;}
        std::string held_error;
        if(!resync_state.held||!typed_action_runtime::ordered_snapshot_reload_held(barrier.packet().token,held_error)){wait("resync bytes and release of the held tick");return;}
        auto& held=*resync_state.held;
        const auto id=resync_capture_result.value("snapshot_id",std::string{});
        if(!held.host||resync::nonce(held.packet.record)!=id||resync_capture_result.value("sha256",std::string{})!=resync::hex(held.packet.record.save_sha256,32)||
           held.world!=resync_capture_result.value("world_name",std::string{})){
            fail("Resync bytes differ from the captured Save");return;
        }
        saved_snapshot=id;saved_world_name=held.world;operation.clear();
        last_ordered_handoff["capture"]={{"snapshot_id",saved_snapshot},{"world_name",saved_world_name},{"tick",held.packet.record.tick},
            {"bytes",held.packet.record.save_bytes},{"sha256",resync_capture_result.at("sha256")},{"companion_complete",true},
            {"witness_differences",snapshot.value("witness_differences",std::string{})}};
        auto record=held.packet;record.session=old_session;record.token=barrier.packet().token;
        const auto raw=resync::encode(record).dump();
        for(uint64_t peer=2;peer<=4;++peer)if(barrier.packet().required&(1u<<(peer-1))){
            if(!net::session_wire::send(channel,reinterpret_cast<const uint8_t*>(raw.data()),uint32_t(raw.size()),peer)){
                fail("Resync record send not acknowledged: "+net::session_wire::failure_reason());return;
            }
        }
        LOG_INFO("[Resync] Record sent nonce={} tick={} bytes={}",saved_snapshot,held.packet.record.tick,raw.size());
        auto captured=barrier.packet();captured.kind=Kind::Captured;
        if(!send_required(captured,error)){fail(error);return;}
        enter(Phase::ReturnTitle);
    }
    if(phase==Phase::Capture){
        if(saved_snapshot.empty()){
            json response;if(!lobby_operations::take_response(operation,response))return;
            if(!response.value("ok",false)){fail(response.value("error",json::object()).value("message",std::string("shared capture failed")));return;}
            const auto& result=response.at("result");
            if(ordered_reload){
                if(result.value("state",std::string{})!="snapshot_file_complete"||!result.value("export_only",false)||
                   !result.value("companion_complete",false)||result.value("distribution_requested",true)||
                   result.value("snapshot_identities_published",true)){
                    fail("Ordered reload capture lacks isolated completed native file and companion");return;
                }
                for(const char* field:{"snapshot_id","sha256","bytes","path","world_name","companion_complete"})
                    last_ordered_handoff["capture"][field]=result.at(field);
            }
            if(!result.value("building_bindings_confirmed",false)){fail("world reload capture identity incomplete: "+result.value("building_identity_error",std::string{}));return;}
            saved_snapshot=result.at("snapshot_id").get<std::string>();
            saved_world_name=result.value("world_name",std::string{});
            if(!net::snapshot_world_path::valid_folder(saved_world_name)){fail("world reload capture native world folder invalid");return;}
            if(!uuid(saved_snapshot)){fail("world reload capture snapshot ID invalid");return;}
            operation.clear();
        }
        if(ordered_reload){
            // Every player releases the saved tick before the Host does, so the hold follows the file some frames later.
            const auto snapshot=typed_action_runtime::ordered_snapshot_status();
            if(snapshot.value("phase",std::string{})=="failed"){fail("Ordered reload capture failed: "+snapshot.value("cause",std::string{}));return;}
            if(!typed_action_runtime::ordered_snapshot_reload_held(barrier.packet().token,error)){wait("every player releasing the saved tick");return;}
            auto captured=barrier.packet();captured.kind=Kind::Captured;
            if(!send_required(captured,error)){fail(error);return;}
        }
        enter(Phase::ReturnTitle);
    }
    if(phase==Phase::ReturnTitle&&ordered_reload){
        last_ordered_handoff["session"]=old_session;last_ordered_handoff["token"]=barrier.packet().token;
        last_ordered_handoff["required_mask"]=barrier.packet().required;
        last_ordered_handoff["snapshot_barrier"]=typed_action_runtime::ordered_snapshot_status();
        retirement_before=ordered_startup::reload_confirmed;
        if(!ordered_startup::request_reload_retirement(barrier.packet().token,error)){fail(error);return;}
        title_requested=true;enter(Phase::Retire);return;
    }
    if(phase==Phase::ReturnTitle){
        native::WorldStatus actual;if(!native::read_world_status(actual,error)){fail(error);return;}
        if(actual.active_mode_index==2&&!actual.title_transition_pending&&actual.saves_in_progress<=0){enter(Phase::Retire);}
        else if(!title_requested&&!actual.title_transition_pending){
            if(actual.saves_in_progress>0){wait("native save is still active");return;}
            if(!native::in_game()){wait("native mode transition is still active");return;}
            title_requested=true;
            if(!native::request_return_to_title(error)){fail(error);return;}
            return;
        }else return;
    }
    if(phase==Phase::Retire){
        bool done=false;
        if(ordered_reload){
            if(ordered_startup::selected())return;
            if(ordered_startup::reload_confirmed!=retirement_before+1){fail("Ordered reload lost exact Title retirement acknowledgement");return;}
            done=true;
        }else if(!typed_action_runtime::finish_world_reload(done,error)){fail(error);return;}
        if(!done)return;
        if(!lobby_prepare::reset_after_world_reload(error)){fail(error);return;}
        if(was_host){
            if(!barrier.acknowledge(1,barrier.ready_packet(),error)){fail(error);return;}
            enter(Phase::Peers);
        }else{
            if(!send(1,barrier.ready_packet(),error)){fail(error);return;}
            enter(Phase::Handshake);
        }
    }
    if(phase==Phase::Peers){
        if(!barrier.retain_members(net::session_wire::membership_retirement_mask(),error)){fail(error);return;}
        if(!barrier.complete())return;
        if(!net::session_wire::refresh_membership(error)){
            if(error.starts_with("info:")){wait(error);return;}
            fail(error);return;
        }
        enter(Phase::Handshake);
    }
    if(phase==Phase::Handshake){
        if(!net::session_wire::connected())return;
        if(net::session_wire::session_id()==old_session)return;
        // Only a Host with a world shares it again. A Client goes back to idle, the state that admits the world
        // the Host starts later.
        if(was_host&&had_world){
            if(!lobby_prepare::prepare_snapshot(saved_snapshot,error,saved_world_name)||!lobby_prepare::start(error)){fail(error);return;}
            if(ordered_startup::selected()){
                if(!ordered_startup::retain_resume_scale(resume_scale,error)){fail(error);return;}
                // The common ordered startup now owns the shared load and its
                // subsequent clock command; this retired reload must not tick it.
                ++ordered_handoffs;clear();return;
            }
            if(lobby_prepare::loading_alone()){
                LOG_INFO("[WorldReload] No other player left; the Host continues its world snapshot={} session={}",saved_snapshot,net::session_wire::session_id());
                ++completed_count;clear();return;
            }
            enter(Phase::Prepare);
        }else{
            ++(ordered_reload?ordered_handoffs:completed_count);
            LOG_INFO("[WorldReload] Connected again without a world to load session={}",net::session_wire::session_id());
            clear();return;
        }
    }
    if(phase==Phase::Prepare){
        if(!lobby_prepare::tick(error)){fail(error);return;}
        if(lobby_prepare::status().value("playing",false))enter(Phase::Playing);
    }
    if(phase==Phase::Playing){
        if(resume_scale>0){
            const auto intent=resume_scale==1?time_session::Intent::Normal:resume_scale==3?time_session::Intent::Fast:time_session::Intent::Fastest;
            if(resume_scale!=1&&resume_scale!=3&&resume_scale!=9){fail("world reload previous speed outside original1/3/9 scales");return;}
            const auto receipt=time_integration::instance().submit(intent);
            if(receipt.disposition!=time_session::Disposition::Accepted&&receipt.disposition!=time_session::Disposition::Duplicate){
                fail("world reload time restoration rejected: "+receipt.cause);return;
            }
            native::ClockState actual;
            if(!native::read_clock(actual,error)||actual.paused||actual.time_scale!=resume_scale){
                fail("world reload time restoration readback differs scale="+std::to_string(actual.time_scale)+
                    " required="+std::to_string(resume_scale)+" cause="+error);return;
            }
        }
        ++completed_count;LOG_INFO("[WorldReload] Shared reload completed session={} snapshot={}",net::session_wire::session_id(),net::current_snapshot_id());clear();
    }
}catch(const std::exception& cause){fail(std::string("world reload: ")+cause.what());}
bool keep_resync_bytes(const MT2FW_MT2_ResyncRecord& record,std::string&& save,std::string&& meta,std::string& error){
    if(!resync_reload||phase!=Phase::Capture||record.tick==0){error="Resync bytes arrived outside the Host's resync capture";LOG_ERROR("[Resync] {}",error);return false;}
    return keep_host_resync(record,std::move(save),std::move(meta),error);
}
bool stage_resync(const MT2FW_MT2_StepServiceDraftV1& steps,const net::OrderedSnapshotIdentity& identity,
                  const MT2FW_MT2_ResyncRecord*& record,std::string& error){
    record=nullptr;resync_state.bound.reset();
    if(!resync_state.held){error.clear();return true;}
    auto held=std::move(*resync_state.held);resync_state.held.reset();
    const auto& value=held.packet.record;
    const auto sha=resync::hex(value.save_sha256,32);
    // Only the world the resync distributed carries these bytes; any other selection loads normally.
    if(identity.sha256!=sha||identity.bytes!=value.save_bytes){
        ++resync_state.dropped;
        LOG_WARN("[Resync] Bytes of nonce={} do not match the selected world sha256={}; the session loads its file normally",resync::nonce(value),identity.sha256);
        error.clear();return true;
    }
    try{
        std::string save=std::move(held.save);
        if(!held.host){
            const auto path=snapshot_file(identity.world_name,identity.snapshot_uuid,false);
            std::ifstream stream(path,std::ios::binary);
            if(!stream){error="Resync world file unopened: "+path.string();return false;}
            save.assign(std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>());
            if(stream.bad()){error="Resync world file unreadable: "+path.string();return false;}
        }
        if(save.size()!=value.save_bytes||held.packet.meta.size()!=value.meta_bytes){error="Resync bytes differ in size from their record";return false;}
        const std::string folder=identity.world_name,name="snapshot-"+identity.snapshot_uuid;
        MT2FW_MT2_ResyncStage stage{};stage.size=sizeof(stage);stage.record=&value;
        stage.world_folder=folder.c_str();stage.save_name=name.c_str();stage.save=save.data();stage.meta=held.packet.meta.data();
        const auto result=steps.resync_stage(steps.context,&stage);
        if(result!=MT2FW_MT2_OK){error="Framework resync stage rejected result="+std::to_string(result)+" nonce="+resync::nonce(value);return false;}
        if(!building_mixed_identity::opened_file::accept_resync_archive(identity.snapshot_uuid,identity.sha256,error))
            {error="Resync archive not admitted for the pinned snapshot: "+error;return false;}
    }catch(const std::exception& cause){error=std::string("Resync stage failed: ")+cause.what();return false;}
    resync_state.bound=value;record=&*resync_state.bound;
    LOG_INFO("[Resync] Bytes staged nonce={} tick={} world={} snapshot={}",resync::nonce(value),value.tick,identity.world_name,identity.snapshot_uuid);
    error.clear();return true;
}
uint64_t first_tick(){return resync_state.bound?resync_state.bound->tick+1:1;}
bool divergence_repairable(std::string& refusal){
    const auto now=GetTickCount64();
    if(resync_state.policy.allowed(now)){refusal.clear();return true;}
    refusal=resync_state.policy.refusal(now);return false;
}
void resync_activated(const MT2FW_MT2_StepServiceDraftV1& steps,uint64_t first){
    if(!resync_state.bound)return;
    const auto id=resync::nonce(*resync_state.bound);
    const auto result=steps.resync_release?steps.resync_release(steps.context):MT2FW_MT2_UNAVAILABLE;
    if(result!=MT2FW_MT2_OK)LOG_ERROR("[Resync] Framework resync bytes not released result={} nonce={}",int(result),id);
    ++resync_state.completed;resync_state.bound.reset();
    LOG_INFO("[Resync] Session continues session={} first_tick={} nonce={} resyncs={}",net::session_wire::session_id(),first,id,resync_state.completed);
}
const std::string& failure_reason(){return first_failure;}
json status(){return {{"active",busy()},{"state",int(phase)},{"label",label()},{"session",old_session},
    {"token",barrier.active()?barrier.packet().token:std::string{}},{"pending_peer_mask",barrier.pending()},
    {"queued",manual_requested||client_request_pending},{"ordered",ordered_reload},{"capture_ready",barrier.capture_complete()},
    {"operation_id",operation},{"snapshot_id",saved_snapshot},{"requested",request_count},{"completed",completed_count},{"ordered_handoffs",ordered_handoffs},
    {"last_ordered_handoff",last_ordered_handoff},{"rejected_packets",rejected_count},{"wait",last_wait},{"error",first_failure},{"last_failure",last_failure},
    {"resync",{{"active",resync_reload},{"held",resync_state.held.has_value()},{"bound",resync_state.bound.has_value()},
        {"completed",resync_state.completed},{"dropped",resync_state.dropped},{"limit",resync::Policy::limit},
        {"window_minutes",resync::Policy::window_ms/60000},{"last_report",resync_state.last_report}}}};}
}
