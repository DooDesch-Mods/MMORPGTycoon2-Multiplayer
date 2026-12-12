#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "placement_tool/tool_reader.h"
namespace placement_ui_probe {
using native_memory::Memory;
using native_memory::ProcessMemory;
using placement_tool::Family;
using placement_tool::Request;
using placement_tool::Context;
using placement_tool::Binding;
using placement_tool::NativePose;
using placement_tool::read_existing_tool;
using placement_tool::read_scenery_mode_window;
using placement_tool::read_scenery_mode_button;
using placement_tool::read_palette_index;
using placement_tool::read_live_pose_and_pending;
using placement_tool::read_scenery_release_pose;
enum class Phase { Rejected, Attempted, ArmedAwaitingGameUpdate, CapturedAwaitingHost, HostConfirmed, Unknown };
struct Receipt { Phase phase{Phase::Rejected}; std::string token,action_uuid,cause; std::uint32_t attempted_mask{},returned_mask{},exception{}; std::uint64_t capture_count{},host_confirmed_count{}; NativePose native_pose;bool native_pose_measured=false; };
bool merge_release_admission(const Request&,const Receipt&,Receipt&,std::string&);
bool classify_actual_admission(const Request&,Receipt&,std::string&);
class RootServices {
public:
    virtual ~RootServices()=default;
    virtual bool actual_context(Context&,std::string&)=0;
    virtual bool actual_input_routes(const Binding&,std::string&)=0;
    virtual bool reserve_job_once(const Request&,const Binding&,std::string&)=0;
    virtual bool read_actual_admission(const Request&,Receipt&,std::string&)=0;
    virtual void record_receipt(const Request&,const Receipt&) noexcept=0;
};
Receipt complete_build_input_at_update(const Request&,const Binding&,Receipt,RootServices&);
class Probe {
public:
    bool initialize(const Context&,std::string&);
    Receipt arm(const Request&,RootServices&);
    Receipt observe(const Request&,RootServices&);
private:
    Context context_{};
};
}
