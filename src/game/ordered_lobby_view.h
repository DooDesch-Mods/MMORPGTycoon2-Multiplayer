#pragma once
#include <native_steps_draft.h>
#include <string>
#include <string_view>
namespace mt2mp::game::native_lobby {
struct OrderedView {
    bool started=false,leaving=false;
    std::string phase,failure;
    bool terminal_exit_ready=false;
    bool admission_ready=false;
    std::string admission_error;
    // Phase the session was in when it failed; it selects the player text.
    std::string failed_phase;
};
inline bool ordered_service_receipt(const MT2FW_MT2_StepReceipt& r,uint64_t thread){
    return r.size==sizeof(r)&&r.thread==thread&&r.lease&&r.session&&r.callbacks_inflight==1&&
        (r.phase==MT2FW_MT2_STEP_ARMED||r.phase==MT2FW_MT2_STEP_LOADING||
         (r.phase==MT2FW_MT2_STEP_HELD&&r.workers_held==1)||
         (r.phase==MT2FW_MT2_STEP_RETIRING&&r.workers_held==1)||
         (r.phase==MT2FW_MT2_STEP_FAILED&&r.workers_held==1));
}
inline bool ordered_action_allowed(std::string_view id){
    return id=="leave"||id=="invite"||id.starts_with("slot_invite")||id=="invite_accept"||id=="invite_dismiss"||id=="chat_send"||id=="report"||id=="report_back"||id=="report_send"||id=="report_auto";
}
bool ordered_tick(const OrderedView&,const MT2FW_MT2_StepReceipt&,std::string& error);
// Same lobby UI between world selection and the Step service binding, where no service receipt exists yet.
bool ordered_tick_unbound(const OrderedView&,std::string& error);
}
