// Lab only: changes one state digest component on this peer without an ordered command, so a lab
// chain can make the peers diverge on purpose (resync and mismatch handling proofs).
namespace {
// The Default RNG receiver and its singleton slot, as the Framework step lifecycle verifies them.
constexpr uintptr_t default_rng_slot=0x1650830,default_rng_object=0x1c557a0;
// One xoshiro256 state transition, the step the Default RNG takes for one draw.
std::array<uint64_t,4> xoshiro_next(std::array<uint64_t,4> s){
    const uint64_t t=s[1]<<17;
    s[2]^=s[0];s[3]^=s[1];s[1]^=s[2];s[0]^=s[3];s[2]^=t;s[3]=(s[3]<<45)|(s[3]>>19);
    return s;
}
std::string hex_words(const std::array<uint64_t,4>& words){
    static const char digits[]="0123456789abcdef";std::string out;
    for(const auto word:words){for(int shift=60;shift>=0;shift-=4)out+=digits[(word>>shift)&15];}
    return out;
}
}
bool force_divergence(const std::string& component,ForcedDivergence& out,std::string& error){
    out={};out.component=component;
    if(!check_thread(error))return false;
    if(!in_game())return fail(error,"forced divergence requires an active world");
    if(component=="global_rng"){
        auto* random=singleton(default_rng_slot);
        if(reinterpret_cast<uintptr_t>(random)!=image.load()+default_rng_object)
            return fail(error,"forced divergence Default RNG receiver differs");
        std::array<uint64_t,4> before{},after{};
        if(!read_at(random,0,before))return fail(error,"forced divergence Default RNG unreadable");
        const auto next=xoshiro_next(before);
        std::memcpy(random,next.data(),sizeof(next));
        if(!read_at(random,0,after)||after!=next)return fail(error,"forced divergence Default RNG readback differs");
        out.before=hex_words(before);out.after=hex_words(after);
    }else if(component=="cash"){
        auto* business=singleton(0x13eb220);int32_t before=0,after=0;
        if(!has_vtable(business,0x16dfb70)||!read_at(business,0x38,before))return fail(error,"forced divergence business balance unreadable");
        if(before==INT32_MAX)return fail(error,"forced divergence balance at its maximum");
        *reinterpret_cast<int32_t*>(static_cast<unsigned char*>(business)+0x38)=before+1;
        if(!read_at(business,0x38,after)||after!=before+1)return fail(error,"forced divergence balance readback differs");
        out.before=std::to_string(before);out.after=std::to_string(after);
    }else return fail(error,"forced divergence component must be global_rng or cash");
    LOG_WARN("[Lab] Forced divergence on this peer component={} before={} after={}",component,out.before,out.after);
    error.clear();return true;
}
