// The game's own periodic autosave timer. Mode::Update (0x4a70a0) adds its frame dt to the
// float seconds at Mode+0xc8 while autosave is enabled (prefs+0x182), and opens the
// AutosaveWindow countdown (Show, vtable +0x1d0) once floor(seconds/60) reaches the
// minutes in prefs+0x184; the countdown then runs the original SetMode(Saving) path.
// In an ordered session the frame dt is the Framework's fixed 1/64 s per tick.
namespace {
constexpr uintptr_t prefs_slot=0x13eb1e0;
bool autosave_timer_code(std::string& error){
    struct Pin {uintptr_t rva;size_t bytes;const char* hash;};
    static constexpr Pin pins[]={
        {0x4a71a4,0x1b,"2c69a70bfb604a1a1f04bcd7f39df478b340b9952d6b4e197d8ffaba780fabdd"},  // prefs+0x182 enabled guard
        {0x4a773e,0x94,"eb68cfa07dceb5438f2fa2ef82461724237a5fe19f2c1f1f3fc881e08a322101"},  // Mode+0xc8 += dt, minutes compare, Show
        {0xb2dcd0,0x13,"3f1b16b1208a98ba89b521d2e9e34376da40db54412cbcf3e6f503c48b0ac443"},  // prefs singleton getter
    };
    const auto module=image.load();
    for(const auto& pin:pins){
        const auto entry=module+pin.rva;std::string cause;
        if(!readable(reinterpret_cast<void*>(entry),pin.bytes)||
           !hooks::framework::verify_original_hash(entry,reinterpret_cast<void*>(entry),pin.bytes,pin.hash,cause))
            return fail(error,"autosave timer original body differs RVA="+std::to_string(pin.rva)+": "+cause);
    }
    return true;
}
}
bool read_autosave_timer(AutosaveTimer& out,std::string& error){
    out={};if(!check_thread(error))return false;
    auto* mode=singleton(mode_slot);auto* prefs=singleton(prefs_slot);
    if(!in_game()||!mode)return fail(error,"autosave timer requires an active world Mode");
    if(!prefs||!read_at(prefs,0x182,out.enabled)||!read_at(prefs,0x184,out.minutes))return fail(error,"autosave preferences unavailable");
    if(!read_at(mode,0xc8,out.seconds))return fail(error,"autosave timer unreadable");
    void* window=nullptr;
    if(read_at(mode,0x90,window)&&has_vtable(window,0x1718900)){
        out.window=true;read_at(window,0x45f,out.countdown_visible);read_at(window,0x4e4,out.countdown);
    }
    error.clear();return true;
}
bool request_autosave_due(AutosaveTimer& before,float& due,std::string& error){
    due=0;if(!read_autosave_timer(before,error))return false;
    if(!autosave_timer_code(error))return false;
    auto* mode=singleton(mode_slot);int saves=-1;
    if(!read_at(mode,0x30c,saves)||saves!=0)return fail(error,"autosave due requires an idle Mode without a running save actual="+std::to_string(saves));
    if(!before.enabled)return fail(error,"autosave due requires autosave enabled in the game options");
    if(before.minutes<1||before.minutes>24*60)return fail(error,"autosave due interval outside 1 to 1440 minutes actual="+std::to_string(before.minutes));
    if(!before.window||before.countdown_visible)return fail(error,"autosave due requires the hidden Mode-owned AutosaveWindow");
    // The original Update crosses the threshold on its next frame and resets the timer itself.
    due=float(before.minutes)*60.0f;
    auto* slot=reinterpret_cast<float*>(static_cast<unsigned char*>(mode)+0xc8);
    if(!readable(slot,sizeof(float)))return fail(error,"autosave timer unwritable");
    *slot=due;
    float after=0;if(!read_at(mode,0xc8,after)||after!=due)return fail(error,"autosave timer readback differs");
    LOG_INFO("[Native] Autosave timer set due seconds={} before={} minutes={}",due,before.seconds,before.minutes);
    error.clear();return true;
}
