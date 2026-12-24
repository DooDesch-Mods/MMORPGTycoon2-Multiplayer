public:
    using SaveIntent=tick_commands::SaveIntent;
    using SaveSubmit=std::function<bool(const SaveIntent&,std::string&,std::string&)>;
    // Reports the outer ordinary save of a submitted nonce; the save owner is released only after it.
    using SaveComplete=std::function<SaveOutcome(const std::string& nonce,std::string& cause)>;
    void save_submit(SaveSubmit submit){save_submit_=std::move(submit);}
    void save_complete(SaveComplete complete){save_complete_=std::move(complete);}
    bool export_owner(uint64_t lease,uint64_t session,uint64_t world,std::string& error){
        if(!current(error))return false;
        if(lease!=lease_||session!=context_.session||world!=world_){error="Client export retained native owner changed";return false;}
        error.clear();return true;
    }
    bool export_cache(const std::string& nonce,std::string& error){
        if(!current(error))return false;
        if(context_.role!=Role::Client||nonce!=save_.queued()||nonce!=snapshot_.nonce||snapshot_.phase!=SnapshotBarrier::Phase::Sealed){
            error="Client cache publication lacks its requested sealed barrier";return false;
        }
        return snapshot_api(MT2FW_MT2_SNAPSHOT_CLIENT_CACHE,error);
    }
    bool ordinary_save_pending()const{return save_.pending();}
    bool quit_pending()const{return quit_pending_;}
    bool quit_ready()const{return quit_ready_;}
    bool request_quit(std::string& error){return exit_save_call(MT2FW_MT2_EXIT_SAVE_BEGIN,{},error);}
    bool legacy_quit(bool reload,std::string& error){
        if(reload&&(!reload_held_||reload_nonce_!=snapshot_.nonce||snapshot_.phase!=SnapshotBarrier::Phase::Released)){
            error="Reload Quit lacks its retained released Snapshot";return false;
        }
        return exit_save_call(reload?MT2FW_MT2_EXIT_SAVE_RELOAD:MT2FW_MT2_EXIT_SAVE_TERMINAL,reload?snapshot_.nonce:std::string{},error);
    }
    nlohmann::json save_request_status()const{
        nlohmann::json out={{"retained",save_.intent().has_value()},{"queued_nonce",save_.queued()},{"client_periodic_delegated",client_periodic_delegated_},
            {"duplicate_periodic_requests",save_duplicates_}};
        auto requests=nlohmann::json::array();
        for(const auto& value:periodic_requests_.last_triggered())if(value)requests.push_back({{"peer",value->peer},{"tick",value->tick},{"invocation",value->invocation}});
        out["client_periodic_triggered"]={{"count",periodic_requests_.trigger_count()},{"requests",requests}};
        out["client_periodic_covered"]=periodic_requests_.covered_count();
        out["periodic_saves_completed"]=periodic_requests_.saves();
        if(const auto& intent=save_.intent()){out["filename"]=intent->filename;out["kind"]=intent->kind;out["option"]=intent->option;}
        out["quit_completion"]=quit_completion_;return out;
    }
private:
    SaveComplete save_complete_;
    SaveSubmit save_submit_;SaveOwner save_;uint64_t save_duplicates_=0;
    bool save_callback_=false;uint64_t client_periodic_delegated_=0;
    std::optional<wire::PeriodicRequest> client_periodic_outbound_;
    PeriodicRequests periodic_requests_;
    std::function<bool(std::string&)> periodic_trigger_;
    bool periodic_service(const MT2FW_MT2_StepReceipt& receipt,std::string& error){
        if(client_periodic_outbound_){
            if(!controller_.send_ordered_periodic(*client_periodic_outbound_,error))return false;
            client_periodic_outbound_.reset();
        }
        if(context_.role!=Role::Host){error.clear();return true;}
        bool ready=false;const bool busy=ordinary_save_pending()||snapshot_active()||controller_.status().pending||quit_pending_;
        if(!periodic_requests_.ready(receipt.tick,now_(),busy,ready,error)||!ready)return error.empty();
        if(periodic_requests_.covered()){
            periodic_requests_.cover();
            LOG_INFO("[NativeSave] Client periodic request satisfied by the completed Host periodic save tick={} saves={}",
                receipt.tick,periodic_requests_.saves());
            error.clear();return true;
        }
        if(!periodic_trigger_){error="Client periodic request lacks original Host Save trigger";return false;}
        if(!periodic_trigger_(error))return false;
        const auto& active=save_.active();
        if(!active||active->kind!=MT2FW_MT2_SAVE_PERIODIC||active->filename!="periodic"||active->option){
            error="Original Host periodic Save did not retain its native owner";return false;
        }
        periodic_requests_.completed();
        LOG_INFO("[NativeSave] Client periodic request triggered the Host periodic save tick={} saves={}",receipt.tick,periodic_requests_.saves());
        error.clear();return true;
    }
    bool quit_pending_=false,quit_ready_=false,quit_requires_save_=false;
    nlohmann::json quit_completion_;
    void retain_quit_completion(const std::string& nonce){
        quit_completion_={{"state","save-complete-before-original-quit"},{"lease",lease_},{"session",context_.session},
            {"world_epoch",world_},{"origin_peer",context_.local_peer},{"native_autosave_required",quit_requires_save_},
            {"nonce",nonce},{"filename",quit_requires_save_?"autosave":""},
            {"final_host_ack",context_.role==Role::Client&&quit_requires_save_},
            {"barrier",quit_requires_save_?snapshot_status():nlohmann::json{}}};
    }
    bool exit_save_call(uint32_t operation,const std::string& nonce,std::string& error){
        if(!thread(error)||!started_||!lease_||retiring_||borrowed_||!service_.exit_save){
            error="Quit Save operation lacks its retained held owner";return false;
        }
        MT2FW_MT2_StepReceipt receipt{};receipt.size=sizeof(receipt);
        const auto result=service_.exit_save(service_.context,lease_,operation,nonce.c_str(),&receipt);
        if(result!=MT2FW_MT2_OK){error=api_cause("Quit Save",result,receipt);return false;}
        if(!identity(receipt)||(receipt.phase!=MT2FW_MT2_STEP_HELD&&receipt.phase!=MT2FW_MT2_STEP_FAILED)||
            receipt.callbacks_inflight!=1||receipt.workers_held!=1){error="Quit Save operation changed its retained receipt";return false;}
        error.clear();return true;
    }
    bool retain_save(const MT2FW_MT2_SaveRequest* request,std::string& error){
        if(!thread(error)||!request||request->size!=sizeof(*request)||request->reserved||request->reserved1||
           request->option>1||(request->kind!=MT2FW_MT2_SAVE_ASYNC&&request->kind!=MT2FW_MT2_SAVE_BLOCKING&&request->kind!=MT2FW_MT2_SAVE_PERIODIC&&request->kind!=MT2FW_MT2_SAVE_QUIT)||
           !request->filename||!request->filename_bytes||request->filename_bytes>4096||
           std::memchr(request->filename,0,request->filename_bytes)){
            error="Ordered Save request shape or owner thread differs";return false;
        }
        if(save_callback_||!reload_token_.empty()||(!ordinary_save_pending()&&snapshot_active())||!save_submit_||retiring_||leave_hold_||!failure_.empty()){
            error="Ordered Save request lacks its idle retained owner";return false;
        }
        if(!current(error))return false;
        MT2FW_MT2_StepReceipt receipt{};receipt.size=sizeof(receipt);
        const auto result=service_.read(service_.context,lease_,&receipt);
        if(result!=MT2FW_MT2_OK){error=api_cause("Save request read",result,receipt);return false;}
        if(!identity(receipt)||request->lease!=lease_||request->session!=context_.session||
           request->world_epoch!=world_||request->thread!=framework_thread_||request->tick!=receipt.tick||
           request->invocation!=receipt.invocation||!request->mode||!request->caller_rva||
           (receipt.phase!=MT2FW_MT2_STEP_HELD&&receipt.phase!=MT2FW_MT2_STEP_ENTERED)){
            error="Ordered Save request has stale native execution identity";return false;
        }
        if(request->kind==MT2FW_MT2_SAVE_QUIT){
            if(quit_pending_||ordinary_save_pending()||request->caller_rva!=0x4a5b80||request->filename_bytes!=8||
                std::memcmp(request->filename,"autosave",8)){
                error="Quit Save intent differs from the untouched original branch";return false;
            }
            quit_pending_=true;quit_requires_save_=request->option!=0;
            if(!quit_requires_save_)return true;
        }
        if(request->kind==MT2FW_MT2_SAVE_PERIODIC&&(request->option||request->filename_bytes!=8||std::memcmp(request->filename,"periodic",8))){
            error="Periodic Save request changed its fixed filename/options";return false;
        }
        if(context_.role==Role::Client&&request->kind==MT2FW_MT2_SAVE_PERIODIC){
            if(client_periodic_outbound_||!request->tick||!request->invocation){error="Client periodic request lacks a fresh original invocation";return false;}
            client_periodic_outbound_=wire::PeriodicRequest{context_.session,request->tick,request->invocation,context_.local_peer,context_.snapshot_uuid};
            ++client_periodic_delegated_;return true;
        }
        // These bytes belong to the requesting process. A Client pathname must
        // never become the Host's native output target.
        save_callback_=true;struct Clear {bool& value;~Clear(){value=false;}} clear{save_callback_};
        SaveIntent owned{request->kind==MT2FW_MT2_SAVE_QUIT?uint32_t(MT2FW_MT2_SAVE_ASYNC):request->kind,request->kind==MT2FW_MT2_SAVE_QUIT?false:request->option!=0,request->lease,request->session,request->world_epoch,
            request->tick,request->invocation,request->mode,request->caller_rva,
            std::string(request->filename,request->filename_bytes)};
        bool duplicate=false;
        if(!save_.retain(std::move(owned),MT2FW_MT2_SAVE_PERIODIC,duplicate,error))return false;
        if(duplicate&&!save_duplicates_++)LOG_INFO("[NativeSave] Repeated periodic request joined the save in progress queued={}",save_.queued());
        return true;
    }
    bool submit_save(std::string& error){
        if(!save_.intent())return true;
        if(save_callback_||borrowed_||!current(error)){
            if(error.empty())error="Ordered Save submit requires its current held service";return false;
        }
        if(controller_.status().pending)return true;
        auto request=save_.take_intent();std::string nonce;
        if(!save_submit_(*request,nonce,error)){
            if(error.empty())error="Ordered Save submit failed without original cause; no replay";return false;
        }
        return save_.submitted(std::move(nonce),error);
    }
    bool finish_save_request(std::string& error){
        if(quit_pending_&&!quit_requires_save_&&!quit_ready_){
            if(!exit_save_call(MT2FW_MT2_EXIT_SAVE_COMPLETE,{},error))return false;
            retain_quit_completion({});quit_ready_=true;leave_hold_=true;
        }
        const auto nonce=save_.queued();
        if(nonce.empty())return true;
        const bool released=snapshot_.nonce==nonce&&snapshot_.phase==SnapshotBarrier::Phase::Released&&!snapshot_clock_pending();
        if(!released)return true;
        if(!save_complete_){error="Ordered Save release lacks its outer save owner";return false;}
        std::string cause;
        const auto outer=save_complete_(nonce,cause);
        const bool periodic=context_.role==Role::Host&&save_.active()&&save_.active()->kind==MT2FW_MT2_SAVE_PERIODIC;
        if(!save_.release(released,outer))return true;
        if(periodic)periodic_requests_.save_finished(outer==SaveOutcome::Completed,snapshot_.tick);
        if(outer==SaveOutcome::Failed){
            const auto reason="Ordered Save outer write failed nonce="+nonce+": "+(cause.empty()?std::string("no cause"):cause);
            // A quit must not complete on a file that was never written.
            if(quit_pending_&&!quit_ready_){error=reason;return false;}
            LOG_WARN("[NativeSave] {}; the session continues and the next due save runs",reason);return true;
        }
        if(quit_pending_&&!quit_ready_){
            if(!exit_save_call(MT2FW_MT2_EXIT_SAVE_COMPLETE,nonce,error))return false;
            retain_quit_completion(nonce);quit_ready_=true;leave_hold_=true;
        }
        return true;
    }
    static MT2FW_MT2_Result MT2FW_CALL save_request_call(void* user,const MT2FW_MT2_SaveRequest* request,char* cause,uint32_t capacity){
        if(!user)return MT2FW_MT2_INVALID;
        auto& self=*static_cast<OrderedRuntime*>(user);std::string error;
        try{if(self.retain_save(request,error))return MT2FW_MT2_OK;}
        catch(const std::exception& problem){error=std::string("Ordered Save capture exception: ")+problem.what();}
        catch(...){error="Ordered Save capture unknown exception";}
        if(cause&&capacity){const auto count=std::min<size_t>(error.size(),capacity-1);std::memcpy(cause,error.data(),count);cause[count]=0;}
        return MT2FW_MT2_FAILED;
    }
