#pragma once
#include "mt2mp/net/steam_link.h"
#include <string>

// Binds SteamLink to the installed steam_api64.dll: resolves the flat ISteamNetworkingMessages exports and
// forwards the two session callbacks to the link that is currently active.
namespace mt2mp::net::link {
// Fills `api` from the DLL exports; false with the missing export named in `error`.
bool load_steam_messages_api(SteamMessagesApi& api,std::string& error);
// Fills `api` from the DLL exports; false with the cause when this Steam API cannot be configured.
bool load_steam_config_api(SteamConfigApi& api,std::string& error);
// Registers the session request and failure callbacks once; they run inside SteamAPI_RunCallbacks.
bool register_steam_messages_callbacks(std::string& error);
void unregister_steam_messages_callbacks();
// The link that receives the callbacks; nullptr before the link is destroyed.
void set_active_steam_link(SteamLink* link);
}
