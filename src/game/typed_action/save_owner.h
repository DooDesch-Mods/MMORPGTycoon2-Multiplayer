#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace mt2mp::action_session::tick_commands {
struct SaveIntent {
    uint32_t kind=0;bool option=false;
    uint64_t lease=0,session=0,world_epoch=0,tick=0,invocation=0,mode=0,caller_rva=0;
    std::string filename;
};
// Result of the outer ordinary save that writes the file for one submitted nonce.
enum class SaveOutcome {Pending,Completed,Failed};
// The single owner of one ordered save: from the native request through the snapshot release
// until the outer ordinary save has finished too. While it owns a save, a new request is the
// same due periodic save or a conflict, never a second submission.
class SaveOwner {
    std::optional<SaveIntent> intent_,active_;
    std::string queued_;
public:
    bool pending()const{return intent_.has_value()||!queued_.empty();}
    const std::optional<SaveIntent>& active()const{return active_;}
    const std::optional<SaveIntent>& intent()const{return intent_;}
    const std::string& queued()const{return queued_;}
    // Native Update repeats a due periodic save until the original outer call resets its timer,
    // so the same periodic request is accepted again while the owner holds it.
    bool retain(SaveIntent owned,uint32_t periodic_kind,bool& duplicate,std::string& error){
        duplicate=false;
        if(pending()){
            if(active_&&owned.kind==periodic_kind&&active_->kind==periodic_kind&&active_->lease==owned.lease&&
               active_->session==owned.session&&active_->world_epoch==owned.world_epoch&&active_->mode==owned.mode&&
               active_->filename==owned.filename){duplicate=true;error.clear();return true;}
            error="Ordered Save request differs from its pending retained owner";return false;
        }
        active_=owned;intent_=std::move(owned);error.clear();return true;
    }
    // Hands the retained intent to its submission; the owner stays pending until release.
    std::optional<SaveIntent> take_intent(){auto out=std::move(intent_);intent_.reset();return out;}
    bool submitted(std::string nonce,std::string& error){
        if(intent_||!queued_.empty()||nonce.empty()||!active_){error="Ordered Save submission lacks its single retained owner";return false;}
        queued_=std::move(nonce);error.clear();return true;
    }
    // Releases once the snapshot of the queued nonce is released and the outer save has finished,
    // completed or failed; the caller decides what a failed write means. Returns true when this
    // call released the owner.
    bool release(bool snapshot_released,SaveOutcome outer){
        if(queued_.empty()||!snapshot_released||outer==SaveOutcome::Pending)return false;
        queued_.clear();active_.reset();return true;
    }
};
}
