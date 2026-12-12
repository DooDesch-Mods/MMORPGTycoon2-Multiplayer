namespace {
native_memory::ProcessMemory weapon_memory;
uintptr_t weapon_image=0;
bool weapon_initialized=false,weapon_initialize_attempted=false;
std::string weapon_initialize_error;
bool weapon_owner(uintptr_t toon,toon_weapon_visual::Lease& lease,bool& owned,std::string& error){
    owned=false;lease={};auto* runtime=published_runtime.load(std::memory_order_acquire);
    if(!runtime||!runtime->controller.status().started||runtime->lobby_retiring||
       runtime->controller.bound_context().role!=action::Role::Client)return true;
    // Ordered peers execute original gameplay on the same admitted tick.
    if(runtime->ordered_steps)return true;
    uintptr_t ap=0;
    if(!toon_weapon_visual::visual_read(weapon_memory,toon,0,ap,error))return false;
    if(ap!=weapon_image+0x174b230)return true;
    // A started Client outside ordered ticks has no weapon authority, so its Toon is refused.
    owned=true;
    if(runtime->thread!=GetCurrentThreadId())return toon_weapon_visual::visual_fail(error,"Weapon Client authority requires bound Mainthread");
    error="Weapon Client authority locked/unavailable: "+runtime->live_error+" fence="+live_host_state::economic_fence().cause();return false;
}
void weapon_publish(uintptr_t toon,const toon_weapon_visual::Receipt& receipt)noexcept{
    auto* runtime=published_runtime.load(std::memory_order_acquire);
    if(!runtime||!receipt.owned)return;
    runtime->weapon_receipt=receipt;runtime->weapon_toon=toon;
    if(receipt.hook){runtime->weapon_hook_receipt=receipt;runtime->weapon_hook_toon=toon;}
    if(receipt.confirmed)return;
    const auto cause=receipt.cause.empty()?std::string("Weapon Client visual failed without cause"):receipt.cause;
    if(runtime->live_error.empty())runtime->live_error=cause;
    live_host_state::economic_fence().journal_failed(runtime->live_error);
}
bool weapon_initialize(std::string& error){
    if(weapon_initialized)return toon_weapon_visual::verify_hook(error);
    if(weapon_initialize_attempted){error=weapon_initialize_error;return false;}
    weapon_initialize_attempted=true;weapon_image=uintptr_t(GetModuleHandleW(nullptr));
    weapon_initialized=toon_weapon_visual::initialize(weapon_image,{weapon_owner,weapon_publish},weapon_initialize_error);
    error=weapon_initialize_error;return weapon_initialized;
}
nlohmann::json weapon_receipt_status(const toon_weapon_visual::Receipt& r,uintptr_t toon){
    const auto call=[](const toon_weapon_visual::Call& c){return nlohmann::json{{"attempted",c.attempted},{"returned",c.returned},{"exception",c.exception}};};
    auto attachments=nlohmann::json::array();for(const auto& c:r.attachments)attachments.push_back(call(c));
    return {{"toon_address",toon},{"subscriber_id",r.subscriber_id},
        {"owned",r.owned},{"attempted",r.attempted},{"confirmed",r.confirmed},{"unknown",r.unknown},{"deferred",r.deferred},
        {"hook",r.hook},{"forwarded",r.forwarded},{"ilvl",r.ilvl},{"category",r.category},{"variant",r.variant},
        {"model_id",r.model_id},{"bone",r.bone},{"attack",r.attack},{"cause",r.cause},
        {"authority_failure",r.authority_failure},{"native_callers",r.native_callers},
        {"random",{{"before_observed",r.random.before_observed},{"after_observed",r.random.after_observed},
            {"observed",r.random.observed},{"unchanged",r.random.unchanged},{"before",r.random.before},{"after",r.random.after},
            {"before_cause",r.random.before_cause},{"after_cause",r.random.after_cause},{"cause",r.random.cause}}},
        {"scene",call(r.scene)},{"matrix",call(r.matrix)},{"remove",call(r.remove)},{"cache",call(r.cache)},{"attachments",attachments}};
}
nlohmann::json weapon_status(const Runtime& runtime){
    auto result=weapon_receipt_status(runtime.weapon_receipt,runtime.weapon_toon);
    result["last_owned_hook"]=runtime.weapon_hook_receipt.owned&&runtime.weapon_hook_receipt.hook?
        weapon_receipt_status(runtime.weapon_hook_receipt,runtime.weapon_hook_toon):nlohmann::json(nullptr);
    return result;
}
}
