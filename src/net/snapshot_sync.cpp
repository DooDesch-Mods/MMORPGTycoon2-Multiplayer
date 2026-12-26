#include "mt2mp/core/framework_open_paths.h"
#include "mt2mp/core/runtime_paths.h"
#include "mt2mp/net/snapshot_sync.h"
#include "client_save_export_session.h"
#include "mt2mp/net/snapshot_world_path.h"
#include "mt2mp/net/snapshot_buffer.h"
#include "mt2mp/net/transfer_rate.h"
#include "mt2mp/net/software_snapshot.h"
#include "mt2mp/net/sidecar_client.h"
#include "mt2mp/net/session_wire.h"
#include "mt2mp/net/local_session.h"
#include "mt2mp/game/native_engine.h"
#include "mt2mp/game/normal_load_identity.h"
#include "../game/network_identity.h"
#ifndef MT2MP_SNAPSHOT_TEST
#include "../game/time_integration.h"
#include "../game/time_input_diagnostics.h"
#include "../game/native_open_runtime.h"
#include "../game/tutorial_replication/native.h"
#include "../game/hud_time_runtime.h"
#include "../game/hud_calendar_runtime.h"
#endif
#include "mt2mp/net/network_identity_metadata.h"
#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include "mt2mp/core/hash.h"
#include "vendor/nlohmann/json.hpp"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include "native_steps_draft.h"
#include "../game/ordered_proof_owner.h"
#include "../game/typed_action_runtime.h"
#include "../game/ui_region_runtime.h"
#if defined(MT2MP_ORDERED_PRELOAD_TEST)
#include "../game/native_open_runtime.h"
#endif

namespace mt2mp::net {
using json=nlohmann::json;
using clock=std::chrono::steady_clock;
#ifdef MT2MP_SNAPSHOT_TEST
static std::chrono::seconds test_clock_offset{0};
#endif
static clock::time_point snapshot_now() {
#ifdef MT2MP_SNAPSHOT_TEST
    return clock::now()+test_clock_offset;
#else
    return clock::now();
#endif
}
static SnapshotBuffer buffer,monster_buffer;
static SnapshotFileSender monster_outbound;
static json incoming_monsters=nullptr,outbound_monsters=nullptr;
static uint32_t monster_chunks(const json& metadata){return metadata.is_null()?0:metadata.at("chunks").get<uint32_t>();}
static json parse_monsters(const json& begin){
    if(!begin.contains("monster_identity"))return nullptr;
    const auto& m=begin.at("monster_identity");
    if(!m.is_object()||m.size()!=4||!m.at("revision").is_number_integer()||m.at("revision")!=1||!m.at("bytes").is_number_unsigned()||
       !m.at("chunks").is_number_unsigned()||!m.at("sha256").is_string())throw std::runtime_error("Monster companion manifest exact schema differs");
    const auto bytes=m.at("bytes").get<uint64_t>(),chunks=m.at("chunks").get<uint64_t>();
    if(!bytes||bytes>32*1024*1024||chunks!=(bytes+snapshot_chunk_bytes-1)/snapshot_chunk_bytes||
       !valid_snapshot_digest(m.at("sha256").get<std::string>()))throw std::runtime_error("Monster companion manifest bounds/SHA invalid");
    return m;
}
static void monster_ack(const json& metadata,const json& ack){
    if(metadata.is_null()){if(ack.contains("monster_identity_sha256"))throw std::runtime_error("Unpromised Monster companion ACK");return;}
    if(!ack.contains("monster_identity_sha256")||ack.at("monster_identity_sha256")!=metadata.at("sha256"))
        throw std::runtime_error("Monster companion ACK missing or SHA differs");
}
static std::string incoming_world_name="MPTestSession";
static std::string incoming_id,incoming_hash,status="Kein Snapshot empfangen";
static bool receiving=false,load_pending=false;
static clock::time_point incoming_started;
static SnapshotLoadWatch incoming_load;
static uint64_t incoming_origin_generation=0;
static std::string outbound_id;
static SnapshotFileSender outbound;
static uint32_t outbound_chunks(){return outbound.chunks()+monster_chunks(outbound_monsters);}
static uint32_t outbound_next(){return outbound.next_index()+monster_outbound.next_index();}

struct SnapshotPeer { uint32_t next=0,held=0; bool verified=false,loaded=false,network_verified=false,ordered_loaded=false; std::string network_error; json loaded_ack; SnapshotLoadWatch load; };
static std::map<uint64_t,SnapshotPeer> outbound_peers;
static size_t outbound_expected_peers=0;
static bool outbound_active=false;
static clock::time_point outbound_progress;
static std::string last_loaded;
static game::native::SoftwareCache incoming_software;
static uint64_t incoming_epoch=0;
static bool snapshot_failed=false;
static bool snapshot_world_valid=false;
static uint64_t discarded_after_failure=0;
static std::string snapshot_failure;
static json host_failure_notice=nullptr;
static uint32_t outbound_queued_chunks=0;
// Paces the chunks from the moment every receiver is ready until the last byte is acknowledged.
static TransferRate outbound_rate;
static TransferMeter transfer_meter;
static bool outbound_paced=false;
static clock::time_point outbound_started;
constexpr int outbound_chunks_per_tick=16;
static uint64_t outbound_bytes(uint32_t chunks){
    const auto native=std::min(chunks,outbound.chunks()),companion=chunks-native;
    return std::min<uint64_t>(outbound.size(),uint64_t(native)*snapshot_chunk_bytes)+
        std::min<uint64_t>(monster_outbound.size(),uint64_t(companion)*snapshot_chunk_bytes);
}
static void stop_pacing(){
    if(!outbound_paced)return;
    outbound_paced=false;session_wire::set_transfer_rate(0);
}
// Starts at the first chunk a receiver lacks. Returns how many chunks may be under way.
static uint32_t pace_outbound(clock::time_point now,uint32_t& acknowledged){
    if(!outbound_paced){
        uint32_t held=outbound.chunks();std::string error;
        for(const auto& [peer,state]:outbound_peers)held=std::min(held,state.held);
        if(held&&!outbound.skip(held,error))throw std::runtime_error(error);
        acknowledged=outbound_queued_chunks=held;
        outbound_paced=true;outbound_started=now;transfer_meter.reset();
        outbound_rate.begin(now,outbound_expected_peers,outbound_bytes(held));session_wire::set_transfer_rate(outbound_rate.rate());
        LOG_NET_INFO("[SNAPSHOT] Transfer started id={} bytes={} held_bytes={} peers={} rate_bytes_s={}",outbound_id,outbound_bytes(outbound_chunks()),outbound_bytes(held),outbound_expected_peers,outbound_rate.rate());
    }
    const auto path=session_wire::transfer_path();const auto confirmed=outbound_bytes(acknowledged);
    transfer_meter.add(now,confirmed);
    if(outbound_rate.update(now,confirmed,outbound_bytes(outbound_next())-confirmed,path.ping_ms)){
        session_wire::set_transfer_rate(outbound_rate.rate());
        LOG_NET_INFO("[SNAPSHOT] Transfer rate_bytes_s={} arrived_bytes_s={} ping_ms={} acknowledged_bytes={}",outbound_rate.rate(),outbound_rate.goodput(),path.ping_ms,confirmed);
    }
    return std::max(1u,std::min(outbound_rate.window_bytes(),path.window_bytes)/snapshot_chunk_bytes);
}
namespace network_meta=network_identity_metadata;
static std::optional<network_meta::Metadata> incoming_network,outbound_network;
static network_meta::Receipt outbound_network_receipt;
static std::string incoming_network_error;
static json last_loaded_ack;
static network_meta::Receipt network_receipt() {
    const auto value=game::network_identity::status_json(0);
    network_meta::Receipt receipt;
    receipt.ready=value.at("ready").get<bool>();
    const auto role=value.at("role").get<std::string>();
    receipt.role=role=="host"?network_meta::Role::Host:role=="client"?network_meta::Role::Client:network_meta::Role::Unknown;
    receipt.uuid=value.at("uuid").get<std::string>(); receipt.snapshot_sha256=value.at("snapshot_sha256").get<std::string>();
    receipt.keys_sha256=value.at("keys_sha256").get<std::string>(); receipt.node_count=value.at("staged_nodes").get<uint64_t>();
    return receipt;
}
static uint64_t software_epoch(const std::string& id) {
    std::vector<uint8_t> bytes(id.begin(),id.end());
    auto epoch=std::stoull(sha256(bytes).substr(0,16),nullptr,16);
    if(!epoch) throw std::runtime_error("snapshot software epoch must be nonzero");
    return epoch;
}
static bool valid_id(const std::string& id) { return id.size()==36&&id.find_first_not_of("0123456789abcdef-")==std::string::npos; }
#include "ordered_snapshot_preload.inc"
static void message(const json& value,uint64_t target=0) {
    auto bytes=value.dump();
    if(!session_wire::send(4,reinterpret_cast<const uint8_t*>(bytes.data()),uint32_t(bytes.size()),target)) throw std::runtime_error("snapshot control queue rejected");
}
static std::filesystem::path write_root() {
    auto module=GetModuleHandleA("libphysfs.dll");
    auto function=module?reinterpret_cast<const char*(*)()>(GetProcAddress(module,"PHYSFS_getWriteDir")):nullptr;
    const char* path=function?function():nullptr;
    if(!path) throw std::runtime_error("PHYSFS write directory unavailable");
    return framework_open_paths::verified_write_root(framework_open_paths::absolute(Config::instance().runtime_root),path);
}
static void fail(const std::string& error) {
    if(snapshot_failed) {
        ++discarded_after_failure;
        if(discarded_after_failure==1) LOG_NET_WARN("[SNAPSHOT] Late transfer event discarded cause={}; first failure retained",error);
        return;
    }
    snapshot_failed=true; discarded_after_failure=0; snapshot_failure=error;
    if(ordered_snapshot&&ordered_failure.empty())ordered_failure=error;
    snapshot_world_valid=false;
    game::network_identity::invalidate_world("snapshot transfer failed: "+error);
    receiving=false; load_pending=false; outbound_active=false; stop_pacing(); outbound.stop(); monster_outbound.stop(); buffer.stop(); monster_buffer.stop(); status="Snapshot fehlgeschlagen: "+error;
    LOG_NET_ERROR("[SNAPSHOT] {}",error);
    if(!snapshot_host()) {
        try { message({{"type","snapshot_error"},{"id",incoming_id},{"cause",error}},1); }
        catch(const std::exception& send_error) { LOG_NET_ERROR("[SNAPSHOT] Failure acknowledgement rejected: {}",send_error.what()); }
    }
}
#include "ordered_snapshot_load.inc"
#include "ordered_snapshot_retirement.inc"
static bool receive_host_world_failure(uint64_t sender,const json& value) {
    if(snapshot_host()||value.at("type")!="snapshot_error")return false;
    if(sender!=1||value.size()!=3||!value.at("id").is_string()||!value.at("cause").is_string())
        throw std::runtime_error("Host world failure requires exact current Host/id/cause fields");
    const auto id=value.at("id").get<std::string>();
    const auto cause=value.at("cause").get<std::string>();
    if(!valid_id(id)||id!=last_loaded||id!=incoming_id||receiving||load_pending||cause.empty())
        throw std::runtime_error("Host world failure snapshot or completed-load identity differs");
    fail("Host synchronization failed: "+cause);return true;
}
bool fail_host_world(const std::string& expected_snapshot,const std::string& cause,std::string& error) {
    if(!snapshot_host()||!valid_id(expected_snapshot)||expected_snapshot!=outbound_id||cause.empty()) {
        error="Host world failure requires exact bound Host snapshot and original cause";return false;
    }
    if(snapshot_failed){error=snapshot_failure;return false;}
    // Invalidate local authority before sending, so no local Apply can resume
    // while the failure notice waits in the existing reliable control queue.
    host_failure_notice={{"id",expected_snapshot},{"cause",cause},{"attempted",false},{"queued",false},{"send_error",""}};
    fail(cause);
    try {
        const auto payload=json{{"type","snapshot_error"},{"id",expected_snapshot},{"cause",cause}};
        if(payload.dump().size()>8192)throw std::runtime_error("Host world failure exceeds existing 8192-byte snapshot control bound");
        host_failure_notice["attempted"]=true;
        message(payload);
        host_failure_notice["queued"]=true;error.clear();return true;
    }catch(const std::exception& send_error){
        error=std::string("Host world failure notice queue failed original=")+send_error.what()+" transport="+session_wire::failure_reason();
        host_failure_notice["send_error"]=error;
        LOG_NET_ERROR("[SNAPSHOT] {} retained_failure={}",error,snapshot_failure);return false;
    }
}
static OrderedClientEntry ordered_client_entry=nullptr;
void configure_ordered_client_entry(OrderedClientEntry entry){ordered_client_entry=entry;}
static void admit_public_ordered_manifest(uint64_t sender,const json& value){
    if(ordered_snapshot||value.at("transport_revision")!=3||!ordered_client_entry)return;
    if(receiving||load_pending||outbound_active||snapshot_world_valid||snapshot_failed)
        throw std::runtime_error("Ordered public entry cannot replace an existing snapshot transfer or world");
    OrderedSnapshotIdentity owner;std::string error;
    if(!ordered_owner(owner,error))throw std::runtime_error(error);
    ordered_validate_manifest(value,sender,owner);
    // An admission failure must acknowledge the verified offered snapshot ID.
    incoming_id=value.at("id").get<std::string>();
    if(!ordered_client_entry(error))throw std::runtime_error(error.empty()?"Ordered Client entry rejected without a cause":error);
    if(!ordered_snapshot)throw std::runtime_error("Ordered Client entry did not retain its preload owner");
}
#include "client_save_export_session.inc"
// The unfinished file is named after its content, so any later offer of the same world continues it.
static std::filesystem::path partial_path(const std::filesystem::path& target,const std::string& digest){
    return target.parent_path()/("incoming-"+digest+".part");
}
// Puts what this computer already has of the offered world into the partial file: an identical save in the
// world's folder saves the whole transfer. Unfinished files of older states are deleted; the Host
// offers a newer one now.
static void collect_local(const std::filesystem::path& partial,const std::filesystem::path& target,const std::string& digest,uint64_t bytes){
    namespace fs=std::filesystem;
    framework_open_paths::regular_or_absent(partial);
    fs::path identical;std::error_code code;
    for(fs::directory_iterator entry(snapshot_api_path(target.parent_path()),code),end;!code&&entry!=end;entry.increment(code)){
        const auto name=entry->path().filename().wstring();std::error_code file_code;
        if(entry->symlink_status(file_code).type()!=fs::file_type::regular||file_code)continue;
        if(name.starts_with(L"incoming-")&&name.ends_with(L".part")&&name!=partial.filename().wstring()){
            if(fs::remove(entry->path(),file_code))LOG_NET_INFO("[SNAPSHOT] Deleted an unfinished older transfer file={}",snapshot_world_path::utf8(entry->path().filename()));
            else LOG_NET_WARN("[SNAPSHOT] Unfinished older transfer not deleted cause={}",file_code.message());
            continue;
        }
        if(!identical.empty()||!name.ends_with(L".vrz")||entry->file_size(file_code)!=bytes||file_code)continue;
        std::string actual,error;uint64_t length=0;
        if(!hash_snapshot_file(entry->path(),actual,length,error))LOG_NET_WARN("[SNAPSHOT] Local save not compared with the offered world: {}",error);
        else if(actual==digest)identical=entry->path();
    }
    if(code)LOG_NET_WARN("[SNAPSHOT] World folder not searched for the offered world: {}",code.message());
    if(identical.empty())return;
    if(!CopyFileW(identical.c_str(),snapshot_api_path(partial).c_str(),FALSE)){
        LOG_NET_WARN("[SNAPSHOT] Identical local save not copied Win32={}; the Host sends it",GetLastError());return;
    }
    LOG_NET_INFO("[SNAPSHOT] World already on this computer file={}; no transfer needed",snapshot_world_path::utf8(identical.filename()));
}
static void complete_receive();
static void receive_control(uint64_t sender,const uint8_t* data,uint32_t length) {
    try {
        if(ordered_snapshot){std::string error;if(!ordered_fresh(error))throw std::runtime_error(error);}
        if(length>8192) throw std::runtime_error("control exceeds 8192 bytes");
        auto value=json::parse(data,data+length); auto type=value.at("type").get<std::string>();
        if(receive_save_export_control(sender,value))return;
        if(ordered_receive_bootstrap(sender,value))return;
        if(receive_host_world_failure(sender,value))return;
        if(snapshot_host()) {
            if(type=="snapshot_ready"||type=="snapshot_chunk_ack"||type=="snapshot_verified"||type=="snapshot_load_progress"||type=="snapshot_loaded"||type=="snapshot_error") {
                auto id=value.at("id").get<std::string>();
                if(type=="snapshot_ready"||type=="snapshot_verified"||type=="snapshot_loaded")ordered_check_ack(value,sender);
                if(!outbound_active&&id==outbound_id&&(type=="snapshot_verified"||type=="snapshot_loaded")) {
                    const auto completed=outbound_peers.find(sender);
                    if(completed!=outbound_peers.end()&&completed->second.loaded) {
                        if(type=="snapshot_loaded"&&value!=completed->second.loaded_ack) throw std::runtime_error("completed native load acknowledgement differs from original");
                        if(type=="snapshot_verified")monster_ack(outbound_monsters,value);
                        if(type=="snapshot_verified"&&value.at("sha256").get<std::string>()!=incoming_hash) throw std::runtime_error("completed file verification SHA differs");
                        LOG_NET_INFO("[SNAPSHOT] Completed snapshot acknowledgement skipped peer={} type={} id={}",sender,type,id); return;
                    }
                }
                if(sender<2||sender>4||id!=outbound_id||!outbound_active) throw std::runtime_error("acknowledgement snapshot identity or active peer differs");
                if(type=="snapshot_error") throw std::runtime_error("peer="+std::to_string(sender)+" snapshot rejected: "+value.at("cause").get<std::string>());
                if(type=="snapshot_ready") {
                    if(outbound_peers.contains(sender)||outbound_peers.size()>=outbound_expected_peers) throw std::runtime_error("duplicate or unexpected snapshot-ready peer");
                    const auto held=value.at("held").get<uint32_t>();
                    if(held>outbound.chunks()) throw std::runtime_error("snapshot-ready peer holds more chunks than the file has actual="+std::to_string(held)+" required<="+std::to_string(outbound.chunks()));
                    SnapshotPeer ready; ready.next=ready.held=held;
                    outbound_peers.emplace(sender,std::move(ready)); outbound_progress=snapshot_now();
                    LOG_NET_INFO("[SNAPSHOT] Ready peer={} id={} held_chunks={} ready={} required={}",sender,id,held,outbound_peers.size(),outbound_expected_peers); return;
                }
                auto found=outbound_peers.find(sender);
                if(found==outbound_peers.end()) throw std::runtime_error("snapshot acknowledgement before peer readiness");
                auto& peer=found->second;
                if(type=="snapshot_loaded"&&peer.loaded) {
                    if(value!=peer.loaded_ack) throw std::runtime_error("native load acknowledgement replay conflicts with original");
                    LOG_NET_INFO("[SNAPSHOT] Matching loaded acknowledgement skipped peer={} id={}",sender,id); return;
                }
                if(type=="snapshot_chunk_ack") {
                    const auto next=value.at("next").get<uint32_t>();
                    if(next<=peer.next||next>outbound_next()) throw std::runtime_error("snapshot acknowledgement offset actual="+std::to_string(next)+" required>"+std::to_string(peer.next)+" and<="+std::to_string(outbound_next()));
                    uint32_t before=outbound_next(); for(const auto& peer_state:outbound_peers) before=std::min(before,peer_state.second.next);
                    peer.next=next;
                    uint32_t after=outbound_next(); for(const auto& peer_state:outbound_peers) after=std::min(after,peer_state.second.next);
                    if(after>before) outbound_progress=snapshot_now();
                    return;
                }
                if(peer.next!=outbound_chunks()) throw std::runtime_error("snapshot completion acknowledgement before all chunks");
                if(type=="snapshot_load_progress") {
                    if(!peer.verified||peer.loaded) throw std::runtime_error("snapshot native load progress outside verified pending load");
                    if(!value.at("active_mode").is_number_integer()||!value.at("requested_mode").is_number_integer()||value.at("active_mode")<0||value.at("active_mode")>=30||value.at("requested_mode")<0||value.at("requested_mode")>=30||!value.at("registrations").is_number_unsigned()) throw std::runtime_error("snapshot native load progress fields invalid");
                    const auto mode=value.at("active_mode").get<int32_t>(),requested=value.at("requested_mode").get<int32_t>();
                    if(!peer.load.observe(mode,requested,value.at("registrations").get<uint64_t>(),snapshot_now())) throw std::runtime_error("snapshot native load progress repeated unchanged observation");
                    if(peer.load.log_due(snapshot_now())) LOG_NET_INFO("[SNAPSHOT] Native load progress peer={} id={} mode={}/{} registrations={} elapsed_ms={} deadline_s={}",sender,id,mode,requested,peer.load.registrations,peer.load.elapsed_ms(snapshot_now()),snapshot_native_load_timeout_seconds);
                    return;
                }
                if(type=="snapshot_verified"||type=="snapshot_loaded")monster_ack(outbound_monsters,value);
                if(type=="snapshot_verified") {
                    if(peer.verified||value.at("sha256").get<std::string>()!=incoming_hash) throw std::runtime_error("duplicate verification or acknowledged SHA256 differs");
                    peer.verified=true; peer.load.begin(snapshot_now());
                    LOG_NET_INFO("[SNAPSHOT] Native load wait peer={} id={} deadline_s={} data_idle_s={}",sender,id,snapshot_native_load_timeout_seconds,snapshot_data_idle_timeout_seconds);
                } else {
                    if(!peer.verified||peer.loaded) throw std::runtime_error("snapshot-loaded acknowledgement before verification or duplicate");
                    if(value.contains("network_identity")&&value.contains("network_identity_error")) throw std::runtime_error("native network acknowledgement contains conflicting success and failure");
                    std::string network_error;
                    if(ordered_snapshot){ordered_validate_loaded_ack(value,sender);peer.ordered_loaded=true;}
                    else if(outbound_network&&value.contains("network_identity_error")&&!value.contains("network_identity")) {
                        if(value.at("sha256")!=incoming_hash||!value.at("network_identity_error").is_string()) throw std::runtime_error("degraded native network acknowledgement shape/SHA invalid");
                        network_error=value.at("network_identity_error").get<std::string>();
                        if(network_error.empty()||network_error.size()>1024) throw std::runtime_error("degraded native network acknowledgement cause length invalid");
                        peer.network_error=network_error;
                        LOG_NET_ERROR("[SNAPSHOT] File loaded peer={} id={} but native network map failed cause={}",sender,id,network_error);
                    } else {
                        if(outbound_network&&!snapshot_world_valid) throw std::runtime_error("native network acknowledgement belongs to retired host world");
                        if(!network_meta::verify_loaded_ack(value,sender,network_receipt(),outbound_network,peer.network_verified,network_error)) throw std::runtime_error(network_error);
                    }
                    peer.loaded_ack=value;
                    peer.loaded=true; peer.load.finish(snapshot_now());
                }
                if(type=="snapshot_verified") outbound_progress=snapshot_now();
                LOG_NET_INFO("[SNAPSHOT] Ack peer={} type={} id={}",sender,type,id);
                status=type+" Peer "+std::to_string(sender);
            }
            return;
        }
        if(sender!=1||type!="snapshot_begin") throw std::runtime_error("snapshot manifest must come from host");
        admit_public_ordered_manifest(sender,value);
        if(value.at("transport_revision")!=(ordered_snapshot?3:2))throw std::runtime_error("Snapshot transport revision differs from explicit selected mode");
        if(ordered_snapshot)ordered_accept_manifest(value,sender);
        else if(value.contains("ordered_simulation"))throw std::runtime_error("Legacy snapshot cannot accept ordered seed agreement");
        auto id=value.at("id").get<std::string>(); auto hash=value.at("sha256").get<std::string>();
        if(!valid_id(id)||hash.size()!=64||hash.find_first_not_of("0123456789abcdef")!=std::string::npos) throw std::runtime_error("invalid snapshot id or SHA256");
        std::optional<network_meta::Metadata> metadata; std::string metadata_error;
        if(ordered_snapshot){
            if(value.contains("network_identity")||value.contains("software"))throw std::runtime_error("Ordered preload cannot mix legacy state-copy metadata");
        }else if(!network_meta::parse_begin(value,sender,metadata,metadata_error)) throw std::runtime_error(metadata_error);
        const auto world_name=snapshot_world_path::from_manifest(value);
        const auto monsters=parse_monsters(value);
        if(id==last_loaded) {
            if(!snapshot_world_valid||snapshot_failed) throw std::runtime_error("completed snapshot belongs to retired world; require new snapshot UUID");
            if(monsters!=incoming_monsters||world_name!=incoming_world_name||hash!=incoming_hash||metadata.has_value()!=incoming_network.has_value()||(metadata&&(metadata->expected_nodes!=incoming_network->expected_nodes||metadata->keys_sha256!=incoming_network->keys_sha256))||last_loaded_ack.is_null()) throw std::runtime_error("completed snapshot manifest differs from original");
            if(last_loaded_ack.contains("network_identity")) {
                json current_ack; network_meta::Disposition disposition;
                if(!network_meta::make_loaded_ack(id,hash,incoming_network,network_receipt(),true,current_ack,disposition,metadata_error))throw std::runtime_error(metadata_error);
                if(!incoming_monsters.is_null())current_ack["monster_identity_sha256"]=incoming_monsters.at("sha256");
                if(current_ack!=last_loaded_ack) throw std::runtime_error("completed native network map no longer current: "+metadata_error);
            }
            if(!incoming_monsters.is_null())last_loaded_ack["monster_identity_sha256"]=incoming_monsters.at("sha256");
            message(last_loaded_ack,1); return;
        }
        if(receiving||load_pending) throw std::runtime_error("snapshot transfer already active");
        if(value.at("transport_revision")!=(ordered_snapshot?3:2)) throw std::runtime_error("snapshot stream revision changed");
        if(!value.at("bytes").is_number_integer()||!value.at("chunks").is_number_integer()) throw std::runtime_error("snapshot size and chunks require integer fields");
        const auto chunks=value.at("chunks").get<uint64_t>();
        if(chunks>std::numeric_limits<uint32_t>::max()) throw std::runtime_error("snapshot chunk count exceeds uint32");
        game::native::SoftwareCache software;
        if(!ordered_snapshot)software=parse_initial_software_cache(value.at("software"));
        std::string error;
        const auto write=write_root();
        auto path=framework_open_paths::snapshot(framework_open_paths::absolute(Config::instance().runtime_root),snapshot_world_path::utf8(write).c_str(),world_name,id,true);
        const auto bytes=value.at("bytes").get<uint64_t>();
        const auto staging=partial_path(path,hash);
        collect_local(staging,path,hash,bytes);
        if(!buffer.begin(bytes,uint32_t(chunks),staging,path,hash,error,true)) throw std::runtime_error(error);
        const auto held=buffer.received_count();
        if(!monsters.is_null()){
            auto target=path;target+=".monsters.json";auto partial=target;partial+=".incoming";
            if(!monster_buffer.begin(monsters.at("bytes").get<uint64_t>(),monster_chunks(monsters),partial,target,monsters.at("sha256").get<std::string>(),error))throw std::runtime_error(error);
        }
        incoming_monsters=monsters;
        if(snapshot_failed) LOG_NET_INFO("[SNAPSHOT] New transfer accepted after failure id={} discarded_events={}",id,discarded_after_failure);
        snapshot_failed=false; discarded_after_failure=0; snapshot_failure.clear();
        host_failure_notice=nullptr;
        incoming_id=id; incoming_hash=hash; incoming_world_name=world_name; incoming_software=software; incoming_epoch=software_epoch(id); incoming_started=snapshot_now(); incoming_load={}; receiving=true; transfer_meter.reset(); status="Snapshot wird empfangen";
        incoming_network=std::move(metadata); incoming_network_error.clear(); last_loaded_ack=nullptr;
        snapshot_world_valid=false;
        LOG_NET_INFO("[SNAPSHOT] Manifest accepted id={} bytes={} held_bytes={}",id,buffer.size(),buffer.written_bytes());
        json ready={{"type","snapshot_ready"},{"id",id},{"held",held}};ordered_attach_ack(ready);message(ready,1);
        if(buffer.complete()){
            if(!buffer.commit(error))throw std::runtime_error(error);
            if(incoming_monsters.is_null())complete_receive();
        }
    } catch(const std::exception& error) { fail(error.what()); }
}
static void receive_chunk(uint64_t sender,const uint8_t* data,uint32_t length) {
    try{if(receive_save_export_chunk(sender,data,length))return;}
    catch(const std::exception& error){if(save_export)save_export->failed(error.what());fail(error.what());return;}
    if(snapshot_host()) return;
    try {
        if(ordered_snapshot){std::string error;if(!ordered_fresh(error))throw std::runtime_error(error);}
        if(sender!=1||length<40||!receiving) throw std::runtime_error("unexpected snapshot chunk");
        std::string id(reinterpret_cast<const char*>(data),36); uint32_t index; memcpy(&index,data+36,4);
        if(id!=incoming_id) throw std::runtime_error("snapshot chunk identity differs");
        std::string error;
        // Another receiver lacked this chunk; the Host sends every chunk to everyone.
        if(index<buffer.received_count()){incoming_started=snapshot_now();return;}
        if(index<uint32_t((buffer.size()+snapshot_chunk_bytes-1)/snapshot_chunk_bytes)){
            if(!buffer.add(index,data+40,length-40,error))throw std::runtime_error(error);
            if(buffer.complete()&&!buffer.commit(error))throw std::runtime_error(error);
        }else{
            if(incoming_monsters.is_null()||!buffer.committed()||!monster_buffer.add(index-uint32_t((buffer.size()+snapshot_chunk_bytes-1)/snapshot_chunk_bytes),data+40,length-40,error))
                throw std::runtime_error(error.empty()?"Monster companion arrived before native file commit":error);
            if(monster_buffer.complete()&&!monster_buffer.commit(error))throw std::runtime_error(error);
        }
        incoming_started=snapshot_now();
        transfer_meter.add(incoming_started,buffer.written_bytes()+(incoming_monsters.is_null()?0:monster_buffer.written_bytes()));
        message({{"type","snapshot_chunk_ack"},{"id",id},{"next",buffer.received_count()+(incoming_monsters.is_null()?0:monster_buffer.received_count())}},1);
        if(!buffer.committed()||(!incoming_monsters.is_null()&&!monster_buffer.committed()))return;
        complete_receive();
    } catch(const std::exception& error) { fail(error.what()); }
}
// Every byte arrived and matches: tells the Host and prepares the native load.
static void complete_receive() {
    try {
        std::string error; const auto id=incoming_id;
        auto path=buffer.target();
        auto runtime=framework_open_paths::absolute(Config::instance().runtime_root);
        { std::ofstream stream(runtime_paths::diagnostics(runtime)/("snapshot-"+id+".json")); stream<<json{{"snapshot_id",id},{"bytes",buffer.size()},{"sha256",incoming_hash},{"path",snapshot_world_path::utf8(path)},{"world_name",incoming_world_name}}.dump(2); stream.close(); if(!stream) throw std::runtime_error("snapshot manifest write failed"); }
        receiving=false; status="Snapshot vollständig geprüft";
        LOG_NET_INFO("[SNAPSHOT] VERIFIED id={} bytes={} sha256={}",id,buffer.size(),incoming_hash);
        json verified={{"type","snapshot_verified"},{"id",id},{"sha256",incoming_hash}};
        if(!incoming_monsters.is_null())verified["monster_identity_sha256"]=incoming_monsters.at("sha256");
        ordered_attach_ack(verified);message(verified,1);
        if(ordered_snapshot){ordered_prepare_received(runtime);return;}
        incoming_load.begin(snapshot_now());
#ifndef MT2MP_SNAPSHOT_TEST
        incoming_origin_generation=0;
        if(!game::native_open_runtime::prepare(runtime,id,incoming_hash,buffer.size(),incoming_origin_generation,error,incoming_world_name))
            throw std::runtime_error("native client snapshot origin preparation failed: "+error);
        if(!game::tutorial_replication::arm_client_load(id,incoming_origin_generation,error))throw std::runtime_error("tutorial Client load arm failed: "+error);
        try {
        game::time_input_diagnostics::suspend("verified snapshot replaces client world");
        if(!game::hud_time_runtime::suspend("verified snapshot replaces client world",error))
            throw std::runtime_error("HUD authority retire before client load failed: "+error);
        if(!game::hud_calendar_runtime::suspend("verified snapshot replaces client world",error))
            throw std::runtime_error("Calendar authority retire before client load failed: "+error);
        if(!game::time_integration::instance().suspend("verified snapshot replaces client world",error))
            throw std::runtime_error("time authority retire before client load failed: "+error);
#endif
        if(!game::native::arm_software_replica(incoming_epoch,error,incoming_world_name)) throw std::runtime_error("software replica arm before load failed: "+error);
        if(!game::normal_load_identity::begin(incoming_hash,id,error)) {
            auto identity_error=error;
            if(!game::native::disarm_software_replica(incoming_epoch,error)) LOG_NET_ERROR("[SNAPSHOT] Replica disarm after identity arm rejection failed: {}",error);
            throw std::runtime_error("normal-load identity arm failed: "+identity_error);
        }
        game::network_identity::invalidate_world("verified snapshot replaces client world");
        if(incoming_network&&!game::network_identity::begin_client_load(id,incoming_hash,incoming_network->expected_nodes,error)) {
            incoming_network_error="native network identity arm failed: "+error;
            LOG_NET_ERROR("[SNAPSHOT] {} id={}",incoming_network_error,id);
        } else if(!incoming_network) LOG_NET_INFO("[SNAPSHOT] Native network identity skipped: host offered file-only snapshot id={}",id);
#ifndef MT2MP_SNAPSHOT_TEST
        } catch(...) {
            std::string cleanup_error;
            if(!game::native_open_runtime::retire_unstarted(incoming_origin_generation,cleanup_error))
                LOG_NET_ERROR("[NativeOpen] Unstarted client load retirement failed generation={} cause={}",incoming_origin_generation,cleanup_error);
            throw;
        }
        if(!game::native_open_runtime::before_request(incoming_origin_generation,error))
            throw std::runtime_error("native client origin request binding failed: "+error);
#endif
        if(!game::native::request_load(snapshot_world_path::load(incoming_world_name,id),error)) {
            auto load_error=error;
            game::normal_load_identity::cancel(load_error);
            if(!game::native::disarm_software_replica(incoming_epoch,error)) LOG_NET_ERROR("[SNAPSHOT] Replica disarm after rejected load failed: {}",error);
            throw std::runtime_error(load_error);
        }
        load_pending=true; status="Snapshot-Laden angefordert";
        LOG_NET_INFO("[SNAPSHOT] Native load requested id={} deadline_s={} data_idle_s={}",id,snapshot_native_load_timeout_seconds,snapshot_data_idle_timeout_seconds);
    } catch(const std::exception& error) { fail(error.what()); }
}
void initialize_snapshot_sync() { session_wire::register_handler(4,receive_control); session_wire::register_handler(5,receive_chunk); }
bool distribute_snapshot(const std::string& id,const std::string& digest,const std::filesystem::path& path,std::string& error,const std::string& world_name) {
    if(!snapshot_host()||!valid_id(id)||outbound_active||!snapshot_world_path::valid_folder(world_name)) {
        error="snapshot distribution requires idle host"; LOG_NET_ERROR("[SNAPSHOT] Distribution rejected: {}",error); return false;
    }
    try {
        if(ordered_snapshot){std::string cause;if(!ordered_fresh(cause))throw std::runtime_error(cause);}
        host_failure_notice=nullptr;
        outbound_id=id; incoming_hash=digest; outbound_peers.clear(); outbound_expected_peers=0; outbound_queued_chunks=0;
        snapshot_failed=false; discarded_after_failure=0; snapshot_failure.clear();
        const auto peers=session_wire::peers();
        if(peers>3||!session_wire::connected()||session_wire::local_peer()!=1||
           (!peers&&session_wire::peer_mask()!=1)) throw std::runtime_error("snapshot distribution requires confirmed Host and0..3 physical peers");
        if(!outbound.begin(path,digest,error)) throw std::runtime_error(error);
        auto companion=path;companion+=".monsters.json";std::string companion_sha;uint64_t companion_bytes=0;
        outbound_monsters=nullptr;
        if(!ordered_snapshot||std::filesystem::exists(companion)){
        if(!hash_snapshot_file(companion,companion_sha,companion_bytes,error)||!companion_bytes||companion_bytes>32*1024*1024||
           !monster_outbound.begin(companion,companion_sha,error))throw std::runtime_error("Monster companion distribution rejected: "+error);
        outbound_monsters={{"revision",1},{"bytes",companion_bytes},{"chunks",monster_outbound.chunks()},{"sha256",companion_sha}};
        }
        game::native::SoftwareState software;
        if(!ordered_snapshot){
            if(!game::native::read_software_state(software,error)) throw std::runtime_error("host software state unavailable: "+error);
        }
        snapshot_failed=false; discarded_after_failure=0; snapshot_failure.clear();
        outbound_id=id; incoming_hash=digest; outbound_expected_peers=peers; outbound_peers.clear(); outbound_active=true; outbound_progress=snapshot_now();
        json begin={{"type","snapshot_begin"},{"transport_revision",2},{"world_name",world_name},{"id",id},{"sha256",digest},{"bytes",outbound.size()},{"chunks",outbound.chunks()},
            {"software",{{"revision",1},{"rating",software.rating},{"fun",software.fun}}}};
        if(!outbound_monsters.is_null())begin["monster_identity"]=outbound_monsters;
        if(ordered_snapshot){begin.erase("software");ordered_host_manifest(begin,path);outbound_network.reset();}
        else{
        outbound_network_receipt=network_receipt(); network_meta::Disposition disposition;
        if(!network_meta::attach_begin(begin,outbound_network_receipt,disposition,error)||!network_meta::parse_begin(begin,1,outbound_network,error)) throw std::runtime_error(error);
        if(disposition==network_meta::Disposition::LegacyFileOnly) LOG_NET_WARN("[SNAPSHOT] Native network writes disabled: host map unavailable id={}",id);
        }
        if(peers)message(begin);
        else{
            if(!outbound.release_unsent(error)||(!outbound_monsters.is_null()&&!monster_outbound.release_unsent(error)))throw std::runtime_error("Host-only validated snapshot source release failed: "+error);
            outbound_active=false;
        }
        snapshot_world_valid=!ordered_snapshot;
        status=peers?"Host-Snapshot wird übertragen":"Host world ready"; return true;
    } catch(const std::exception& failure) { error=failure.what(); fail(error); LOG_NET_ERROR("[SNAPSHOT] Distribution rejected: {}",error); return false; }
}
static void observe_native_load(clock::time_point now) {
    std::string error; game::native::WorldStatus world;
    if(!game::native::read_world_status(world,error)) throw std::runtime_error("snapshot native load mode observation failed: "+error);
    if(world.crash_report_active) throw std::runtime_error("snapshot native load entered crash report mode; no dismiss requested");
    const auto identity=game::normal_load_identity::status();
    if(identity.snapshot_uuid!=incoming_id) throw std::runtime_error("snapshot native load registration observation identity differs");
    const bool changed=incoming_load.observe(world.active_mode_index,world.requested_mode_index,identity.registrations,now);
    if(!changed) return;
    message({{"type","snapshot_load_progress"},{"id",incoming_id},{"active_mode",incoming_load.active_mode},
        {"requested_mode",incoming_load.requested_mode},{"registrations",incoming_load.registrations}},1);
    if(incoming_load.log_due(now)) LOG_NET_INFO("[SNAPSHOT] Native load progress id={} mode={}/{} registrations={} elapsed_ms={} deadline_s={}",incoming_id,incoming_load.active_mode,incoming_load.requested_mode,incoming_load.registrations,incoming_load.elapsed_ms(now),snapshot_native_load_timeout_seconds);
}
void tick_snapshot_sync() {
    try {
        if(save_export)save_export->tick();
        if(ordered_snapshot){std::string error;if(!ordered_fresh(error))throw std::runtime_error(error);}
        if((receiving||load_pending||outbound_active)&&!session_wire::connected()) throw std::runtime_error("snapshot transport ended: "+session_wire::failure_reason());
        uint32_t acknowledged=outbound_next();
        for(const auto& [peer,state]:outbound_peers) acknowledged=std::min(acknowledged,state.next);
        const bool sending=outbound_active&&(outbound.active()||monster_outbound.active())&&outbound_peers.size()==outbound_expected_peers;
        const auto window=sending?pace_outbound(snapshot_now(),acknowledged):0;
        for(int sent=0;sent<outbound_chunks_per_tick&&sending&&outbound_next()<outbound_chunks()&&outbound_next()-acknowledged<window;++sent) {
            const auto index=outbound_next(); std::vector<uint8_t> chunk; std::string error;
            auto& source=index<outbound.chunks()?outbound:monster_outbound;
            if(!source.next(chunk,error))throw std::runtime_error(error);
            std::vector<uint8_t> packet(40+chunk.size()); memcpy(packet.data(),outbound_id.data(),36); memcpy(packet.data()+36,&index,4); memcpy(packet.data()+40,chunk.data(),chunk.size());
            if(!session_wire::send(5,packet.data(),uint32_t(packet.size()))) throw std::runtime_error("snapshot chunk queue rejected");
            ++outbound_queued_chunks;
        }
        if(outbound_active&&(outbound.active()||monster_outbound.active())&&acknowledged==outbound_chunks()) {
            std::string error; if(!outbound.finish(error)||(!outbound_monsters.is_null()&&!monster_outbound.finish(error))) throw std::runtime_error(error);
            stop_pacing();
            LOG_NET_INFO("[SNAPSHOT] Transfer byte-acknowledged id={} bytes={} chunks={} elapsed_ms={}",outbound_id,outbound.size(),outbound_chunks(),
                std::chrono::duration_cast<std::chrono::milliseconds>(snapshot_now()-outbound_started).count());
        }
        if(outbound_active&&outbound_peers.size()==outbound_expected_peers) {
            bool loaded=true; for(const auto& [peer,state]:outbound_peers) loaded=loaded&&state.loaded;
            if(loaded) { outbound_active=false; LOG_NET_INFO("[SNAPSHOT] All peers loaded id={} peers={}",outbound_id,outbound_peers.size()); }
        }
        const auto now=snapshot_now();
        bool awaiting_data=outbound_peers.size()!=outbound_expected_peers;
        for(const auto& [peer,state]:outbound_peers) {
            awaiting_data=awaiting_data||!state.verified;
            if(outbound_active&&state.verified&&!state.loaded&&state.load.expired(now)) throw std::runtime_error("peer="+std::to_string(peer)+" "+state.load.timeout_cause(now));
        }
        if(outbound_active&&awaiting_data&&now-outbound_progress>std::chrono::seconds(snapshot_data_idle_timeout_seconds)) throw std::runtime_error("snapshot acknowledgement progress timeout acknowledged="+std::to_string(acknowledged)+" sent="+std::to_string(outbound_next())+" required idle<="+std::to_string(snapshot_data_idle_timeout_seconds)+"s");
        if(receiving&&now-incoming_started>std::chrono::seconds(snapshot_data_idle_timeout_seconds)) throw std::runtime_error("snapshot receive progress timeout bytes="+std::to_string(buffer.written_bytes())+" required idle<="+std::to_string(snapshot_data_idle_timeout_seconds)+"s");
        if(load_pending&&incoming_load.expired(now)) throw std::runtime_error(incoming_load.timeout_cause(now));
        if(load_pending&&incoming_load.sample_due(now)) observe_native_load(now);
        if(load_pending&&game::native::in_game()) {
            observe_native_load(now);
            std::string error;
#ifndef MT2MP_SNAPSHOT_TEST
            bool origin_pending=false;
            if(!game::native_open_runtime::finish(incoming_origin_generation,origin_pending,error))
                throw std::runtime_error("native client snapshot origin completion failed: "+error);
            if(origin_pending) return;
            bool tutorial_pending=false;
            if(!game::tutorial_replication::finish_client_load(tutorial_pending,error))throw std::runtime_error("tutorial Client load completion failed: "+error);
            if(tutorial_pending)return;
#endif
            game::normal_load_identity::Status identity; std::string identity_error;
            if(!game::normal_load_identity::finalize(identity,identity_error)&&!incoming_monsters.is_null())throw std::runtime_error("Promised Monster normal load identity incomplete: "+identity_error);
            if(!identity_error.empty()) LOG_NET_WARN("[SNAPSHOT] Loaded world identity observation incomplete id={}: {}",incoming_id,identity_error);
            if(incoming_network&&incoming_network_error.empty()&&!game::network_identity::finalize_client_load(error)) incoming_network_error="native network map finalization failed: "+error;
            if(!game::native::set_clock(true,0,error)) throw std::runtime_error("client calendar pause after load failed: "+error);
            game::native::ClockState actual;
            if(!game::native::read_clock(actual,error)||actual.time_scale!=0) throw std::runtime_error("client calendar pause readback failed: "+error);
            game::native::SoftwareState software;
            if(!game::native::read_software_state(software,error)) throw std::runtime_error("client software state unavailable after load: "+error);
            game::native::SoftwareCacheReceipt applied;
            game::native::SoftwareCache expected{software.initial_rating,software.initial_fun};
            if(!game::native::apply_software_cache(incoming_epoch,1,expected,incoming_software,applied,error)) throw std::runtime_error("host software cache application failed: "+error);
            LOG_NET_INFO("[SNAPSHOT] SOFTWARE_CACHE_APPLIED id={} epoch={} revision={} written={} before={}/{} after={}/{}",incoming_id,incoming_epoch,applied.revision,applied.written,applied.before.rating,applied.before.fun,applied.after.rating,applied.after.fun);
            load_pending=false; last_loaded=incoming_id; status="Snapshot-Welt aktiv";
            network_meta::Disposition disposition;
            if(incoming_network_error.empty()&&!network_meta::make_loaded_ack(incoming_id,incoming_hash,incoming_network,network_receipt(),true,last_loaded_ack,disposition,error)) incoming_network_error=error;
            if(!incoming_network_error.empty()) {
                LOG_NET_ERROR("[SNAPSHOT] File world active but native network identity failed id={} cause={}",incoming_id,incoming_network_error);
                last_loaded_ack={{"type","snapshot_loaded"},{"id",incoming_id},{"sha256",incoming_hash},{"network_identity_error",incoming_network_error.substr(0,1024)}};
            }
            if(!incoming_monsters.is_null())last_loaded_ack["monster_identity_sha256"]=incoming_monsters.at("sha256");
            message(last_loaded_ack,1);
            snapshot_world_valid=true;
            incoming_load.finish(snapshot_now());
            LOG_NET_INFO("[SNAPSHOT] WORLD_ACTIVE after native snapshot load id={}",incoming_id);
            LOG_NET_INFO("[SNAPSHOT] Client calendar paused day={} seconds={}; simulation callbacks remain unproven",actual.flat_day,actual.seconds);
        }
    } catch(const std::exception& error) { fail(error.what()); }
}
std::string snapshot_sync_status() { return status; }
std::string current_snapshot_id() { return snapshot_host()?outbound_id:last_loaded; }
uint64_t current_world_epoch() {
    if(snapshot_failed||!snapshot_world_valid) return 0;
    if(ordered_snapshot){OrderedSnapshotIdentity proof;std::string error;
        return ordered_load_acknowledged&&read_ordered_snapshot(proof,error)&&proof.loaded?software_epoch(proof.snapshot_uuid):0;
    }
    if(snapshot_host()) return valid_id(outbound_id)?software_epoch(outbound_id):0;
    return !receiving&&!load_pending&&!last_loaded.empty()?incoming_epoch:0;
}
uint64_t current_world_epoch(game::building_mixed_identity::opened_file::ReadOriginTransaction& transaction) {
    if(snapshot_failed||!snapshot_world_valid) return 0;
    if(ordered_snapshot){OrderedSnapshotIdentity proof;std::string error;
        return ordered_load_acknowledged&&read_ordered_snapshot(proof,error,transaction)&&proof.loaded?software_epoch(proof.snapshot_uuid):0;
    }
    return current_world_epoch();
}
void invalidate_snapshot_world(const std::string& reason) {
    if(ordered_snapshot&&ordered_failure.empty())ordered_failure="Ordered preload invalidated: "+reason;
#ifndef MT2MP_SNAPSHOT_TEST
    game::tutorial_replication::invalidate(reason);
#endif
    snapshot_world_valid=false;
    last_loaded_ack=nullptr;
    for(auto& [peer,state]:outbound_peers) {
        state.network_verified=false; state.network_error="world authority invalidated: "+reason;
    }
    if(outbound_active||receiving||load_pending) fail("active snapshot world invalidated: "+reason);
    LOG_NET_INFO("[SNAPSHOT] World authority invalidated cause={}",reason);
}
std::string pending_snapshot_load_id() { return load_pending&&!snapshot_failed?incoming_id:std::string{}; }
static json load_watch_json(const SnapshotLoadWatch& watch,clock::time_point now) {
    return {{"started",watch.active},{"observed",watch.observed},{"completed",watch.completed},{"deadline_seconds",snapshot_native_load_timeout_seconds},
        {"elapsed_ms",watch.elapsed_ms(now)},{"progress_idle_ms",watch.progress_idle_ms(now)},{"active_mode",watch.active_mode},
        {"requested_mode",watch.requested_mode},{"registrations",watch.registrations},{"progress_events",watch.progress_events}};
}
nlohmann::json snapshot_progress() {
    const bool host=snapshot_host();
    const auto native_total=host?outbound.size():buffer.size();
    const auto& companion=host?outbound_monsters:incoming_monsters;
    const auto companion_total=companion.is_null()?0:companion.at("bytes").get<uint64_t>();
    const auto total=native_total+companion_total;
    const auto native_chunks=uint32_t((native_total+snapshot_chunk_bytes-1)/snapshot_chunk_bytes);
    const auto chunks=native_chunks+monster_chunks(companion);
    const auto byte_offset=[&](uint32_t count){return std::min<uint64_t>(native_total,uint64_t(std::min(count,native_chunks))*snapshot_chunk_bytes)+
        std::min<uint64_t>(companion_total,uint64_t(count>native_chunks?count-native_chunks:0)*snapshot_chunk_bytes);};
    uint32_t acknowledged=outbound_queued_chunks;
    size_t verified=0,loaded=0; json peer_loads=json::array(); const auto now=snapshot_now();
    for(const auto& [peer,state]:outbound_peers) {
        acknowledged=std::min(acknowledged,state.next); verified+=state.verified; loaded+=state.loaded;
        auto observation=load_watch_json(state.load,now); observation["peer"]=peer; observation["verified"]=state.verified; observation["loaded"]=state.loaded;
        observation["network_verified"]=state.network_verified;observation["ordered_load_verified"]=state.ordered_loaded; observation["network_error"]=state.network_error;
        peer_loads.push_back(std::move(observation));
    }
    if(outbound_peers.size()!=outbound_expected_peers||!outbound_expected_peers) acknowledged=0;
    std::string phase="idle";
    if(snapshot_failed) phase="failed";
    else if(ordered_snapshot&&ordered_snapshot->file_verified){
        const bool peers_done=!host||loaded==outbound_expected_peers;
        phase=ordered_load_acknowledged&&peers_done&&ordered_bootstrap_ready?"active":ordered_load_acknowledged?"ordered_bootstrap":ordered_load_requested?"awaiting_load":ordered_snapshot->native_prepared?"ordered_preload":"ordered_host_fresh_load_required";
    }
    else if(host&&!outbound_id.empty()) {
        if(!outbound_expected_peers&&!outbound_active&&snapshot_world_valid) phase="active";
        else if(outbound_active&&outbound_peers.size()!=outbound_expected_peers) phase="awaiting_receivers";
        else if(acknowledged<chunks) phase="transferring";
        else if(verified<outbound_expected_peers) phase="awaiting_verification";
        else if(loaded<outbound_expected_peers) phase="awaiting_load";
        else phase="active";
    } else if(!host) {
        if(receiving) phase="transferring";
        else if(load_pending) phase="awaiting_load";
        else if(!last_loaded.empty()&&last_loaded==incoming_id) phase="active";
    }
    return {{"direction",host?"send":"receive"},{"id",host?outbound_id:incoming_id},{"phase",phase},{"state",status},
        {"bytes_total",total},{"bytes_per_second",(host?outbound_paced:receiving)?transfer_meter.per_second():0},{"chunks_total",chunks},{"bytes_queued",host?byte_offset(outbound_queued_chunks):0},
        {"initial_covered_witness",{{"attempted",ordered_covered_attempted},{"hashes",ordered_covered_hashes},{"ready_sha256",ordered_covered_ready_hash},{"evidence_path",ordered_covered_evidence_path},{"complete_world_state",false}}},
        {"last_ordered_retirement",ordered_last_retirement},{"chunks_queued",host?outbound_queued_chunks:0},{"bytes_written",host?0:buffer.written_bytes()+(companion.is_null()?0:monster_buffer.written_bytes())},{"chunks_received",host?0:buffer.received_count()+(companion.is_null()?0:monster_buffer.received_count())},
        {"acknowledged_min",host?acknowledged:0},{"bytes_acknowledged_min",host?byte_offset(acknowledged):0},
        {"peers_expected",host?outbound_expected_peers:0},{"peers_ready",host?outbound_peers.size():0},{"peers_verified",host?verified:0},{"peers_loaded",host?loaded:0},
        {"data_idle_timeout_seconds",snapshot_data_idle_timeout_seconds},{"native_load_timeout_seconds",snapshot_native_load_timeout_seconds},
        {"native_load",host?json(nullptr):load_watch_json(incoming_load,now)},{"peer_loads",peer_loads},
        {"world_authority_valid",snapshot_world_valid&&!snapshot_failed},
        {"network_manifest_offered",host?outbound_network.has_value():incoming_network.has_value()},{"network_identity_error",host?std::string{}:incoming_network_error},
        {"pending_load",load_pending},{"transfer_active",host?outbound_active:receiving},{"first_failure",snapshot_failure},{"host_failure_notice",host_failure_notice},{"discarded_after_failure",discarded_after_failure}};
}
#ifdef MT2MP_SNAPSHOT_TEST
namespace testing { void advance_snapshot_clock(uint32_t seconds) { test_clock_offset+=std::chrono::seconds(seconds); } }
#endif
}
