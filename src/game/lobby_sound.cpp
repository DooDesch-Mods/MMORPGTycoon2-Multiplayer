#include "lobby_sound.h"
#include <windows.h>
#include <cstring>

namespace mt2mp::game::lobby_sound {
namespace {
// mmoSoundManager::PlaySound(int) of the supported MT2.exe and the singleton it belongs to.
constexpr uintptr_t play_rva = 0x5149b0, instance_rva = 0x13eb450, vtable_rva = 0x1709140;
constexpr int event_count = 107;
constexpr unsigned char play_bytes[32] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x81,0xec,0xc8,
    0x00,0x00,0x00,0x80,0x79,0x20,0x00,0x89,0xd3,0x48,0x89,0xce,0x48,0x63,0xeb,0x74};

// Indices into the game's event name table.
int event_of(lobby_ui::Cue cue) {
    using lobby_ui::Cue;
    switch (cue) {
    case Cue::Joined: return 25;        // event_notif
    case Cue::Left: return 10;          // button_cancel
    case Cue::Ready: return 5;          // slot socket
    case Cue::EveryoneReady: return 9;  // button_confirm
    case Cue::Starting: return 14;      // button_unlock
    case Cue::Invited: return 16;       // general notification
    case Cue::Failed: return 26;        // event_warning
    }
    return -1;
}

// Returns the failed check, or null after the call.
const char* call(uintptr_t image, int event, DWORD& exception) {
    __try {
        const auto* code = reinterpret_cast<const unsigned char*>(image + play_rva);
        if (std::memcmp(code, play_bytes, sizeof(play_bytes)) != 0) return "PlaySound code differs";
        auto* manager = *reinterpret_cast<unsigned char**>(image + instance_rva);
        if (!manager) return "the sound manager does not exist yet";
        if (*reinterpret_cast<uintptr_t*>(manager) != image + vtable_rva) return "the sound manager type differs";
        if (*reinterpret_cast<int*>(manager + 0x18) != event_count) return "the sound event table differs";
        reinterpret_cast<void (*)(void*, int)>(image + play_rva)(manager, event);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return "the call raised an exception";
    }
    return nullptr;
}
}

bool play(uintptr_t image, lobby_ui::Cue cue, std::string& error) {
    const int event = event_of(cue);
    if (!image || event < 0) { error = "Lobby sound: no game image or unknown cue"; return false; }
    DWORD exception = 0;
    const char* problem = call(image, event, exception);
    if (!problem) { error.clear(); return true; }
    error = "Lobby sound event=" + std::to_string(event) + ": " + problem;
    if (exception) error += " code=" + std::to_string(exception);
    return false;
}

}
