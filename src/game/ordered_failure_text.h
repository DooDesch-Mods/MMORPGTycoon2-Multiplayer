#pragma once
#include "mt2mp/net/session_binding.h"
#include <string>
#include <string_view>

namespace mt2mp::game::native_lobby {
// Players read one of these texts. The internal cause stays in the log and in the diagnostic report.
inline constexpr std::string_view report_hint=" Use Report to send the details.";
inline bool loading_phase(std::string_view phase){
    return phase=="selected"||phase=="receiving_world"||phase=="waiting_for_seed"||phase=="waiting_for_verified_files"||
        phase=="loading_shared_world"||phase=="waiting_for_native_bootstrap";
}
inline std::string ordered_failure_text(std::string_view cause,std::string_view failed_phase){
    const auto prefix=net::session_binding::build_mismatch_prefix;
    const auto at=cause.find(prefix);
    if(at!=std::string_view::npos)return std::string(cause.substr(at+prefix.size()));
    const auto has=[&](std::string_view part){return cause.find(part)!=std::string_view::npos;};
    if(has("Host ended")||has("Host or lobby lost")||has("Host connection lost"))return "The host left the session."+std::string(report_hint);
    if(has("connection to the host lost")||has("Ordered session disconnected")||has("handshake timed out")||has("lobby disconnected"))
        return "Connection to the host was lost."+std::string(report_hint);
    if(failed_phase=="waiting_for_matching_worlds")return "The shared worlds did not match."+std::string(report_hint);
    if(loading_phase(failed_phase))return "Loading the shared world failed."+std::string(report_hint);
    return "The session stopped because of an error."+std::string(report_hint);
}
}
