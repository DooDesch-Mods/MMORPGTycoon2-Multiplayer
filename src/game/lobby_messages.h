#pragma once
#include "lobby_snapshot.h"
#include "mt2mp/net/lobby.h"
#include "mt2mp/net/session_binding.h"
#include <string>
#include <string_view>

// Every sentence a player reads about a lobby or session that did not work. The internal cause stays in
// the log and in the diagnostic report.
namespace mt2mp::game::lobby_messages {
using lobby_snapshot::Message;
using lobby_snapshot::Reason;

inline constexpr std::string_view report_hint = " Use Report to send the details.";

inline std::string_view text(Reason reason) {
    switch (reason) {
    case Reason::None: return "";
    case Reason::SteamUnavailable: return "Steam is not available. Start the game through Steam.";
    case Reason::SteamOffline: return "Steam has no connection right now.";
    case Reason::CreateFailed: return "Steam could not create the lobby.";
    case Reason::LobbyGone: return "This lobby no longer exists.";
    case Reason::LobbyFull: return "This lobby is full.";
    case Reason::LobbyClosed: return "The host is not taking new players right now.";
    case Reason::JoinRefused: return "Steam did not let you into this lobby. Ask the host for an invite.";
    case Reason::JoinBlocked: return "Steam does not allow you to join this lobby.";
    case Reason::RateLimited: return "Too many attempts. Wait a minute and try again.";
    case Reason::AccountLimited: return "Your Steam account is limited and cannot use lobbies.";
    case Reason::TimedOut: return "Steam did not answer in time. Try again.";
    case Reason::NotMultiplayer: return "This lobby does not belong to the Multiplayer mod.";
    case Reason::BuildMismatch: return "The host runs a different build.";
    case Reason::InvalidLobbyId: return "Enter a valid Lobby ID.";
    case Reason::SearchFailed: return "Could not load the public lobbies.";
    case Reason::InviteExpired: return "The invite expired while the game was loading.";
    case Reason::WorldUnreadable: return "This save cannot be read. Choose another world.";
    case Reason::HostLeft: return "The host closed the lobby.";
    case Reason::HostLost: return "The connection to the host was lost.";
    case Reason::LobbyLost: return "The connection to the Steam lobby was lost.";
    case Reason::LobbyDataRejected: return "Steam did not accept the lobby data. Leave and host again.";
    case Reason::PlayerNotConnected: return "The connection to the other players was lost.";
    case Reason::PlayerNotAdded: return "The new player could not be added to the shared world.";
    case Reason::TransferFailed: return "The shared world could not be transferred.";
    case Reason::LoadFailed: return "Loading the shared world failed.";
    case Reason::WorldsDiffer: return "The shared worlds did not match.";
    case Reason::ModConflict: return "Another mod blocks the shared world. Restart the game and try again.";
    case Reason::SessionError: return "The session stopped because of an error.";
    case Reason::OverlayDisabled: return "The Steam overlay is off. Invite from your Steam friends list or share the Lobby ID.";
    case Reason::InviteUnavailable: return "Steam cannot open the invite window right now.";
    case Reason::InviteWaits: return "Return to the main menu to join this lobby.";
    case Reason::LeaveWaits: return "The game is still busy. Try again in a moment.";
    case Reason::ActionFailed: return "That did not work. Try again.";
    }
    return "";
}
// Only these are worth a report; the others are ordinary and end with the sentence itself.
inline bool reportable(Reason reason) {
    return reason == Reason::TransferFailed || reason == Reason::LoadFailed || reason == Reason::WorldsDiffer || reason == Reason::ModConflict || reason == Reason::SessionError;
}
inline Message message(Reason reason) {
    std::string value(text(reason));
    if (reportable(reason)) value += report_hint;
    return {reason, std::move(value)};
}

inline bool transfer_phase(std::string_view phase) { return phase == "receiving_world" || phase == "waiting_for_verified_files"; }
inline bool loading_phase(std::string_view phase) {
    return phase == "selected" || phase == "waiting_for_seed" || phase == "loading_shared_world" || phase == "waiting_for_native_bootstrap";
}

// What ended a running or starting session. failed_phase is the startup phase it happened in, if any.
inline Message session_message(std::string_view cause, std::string_view failed_phase, bool host) {
    if (cause.empty()) return {};
    const auto prefix = net::session_binding::build_mismatch_prefix;
    if (const auto at = cause.find(prefix); at != std::string_view::npos)
        return {Reason::BuildMismatch, std::string(cause.substr(at + prefix.size()))};
    const auto has = [&](std::string_view part) { return cause.find(part) != std::string_view::npos; };
    if (has("lobby disconnected")) return message(Reason::LobbyLost);
    if (!host && (has("Host ended") || has("Host left the session"))) return message(Reason::HostLeft);
    if (!host && (has("Host or lobby lost") || has("Host connection lost") || has("connection to the host lost") || has("handshake timed out") ||
        has("Ordered session disconnected") || has("transport lost"))) return message(Reason::HostLost);
    if (has("Ordered session disconnected") || has("transport lost") || has("lost its physical peer")) return message(Reason::PlayerNotConnected);
    // The Framework refuses a hook that another mod still holds.
    if (has("hook target already owned")) return message(Reason::ModConflict);
    if (failed_phase == "waiting_for_matching_worlds") return message(Reason::WorldsDiffer);
    if (transfer_phase(failed_phase)) return message(Reason::TransferFailed);
    if (loading_phase(failed_phase)) return message(Reason::LoadFailed);
    return message(Reason::SessionError);
}

// What ended the lobby model or refused the admission.
inline Message lobby_message(net::lobby::Cause cause, net::lobby::Refusal refusal, const std::string& detail, bool host) {
    using net::lobby::Cause;
    using net::lobby::Refusal;
    switch (cause) {
    case Cause::None: return {};
    case Cause::AdmissionTimeout: return message(Reason::TimedOut);
    case Cause::NotJoinable: return message(detail.find("not a Multiplayer lobby") != std::string::npos ? Reason::NotMultiplayer : Reason::LobbyClosed);
    case Cause::MetadataFailed: return message(Reason::LobbyDataRejected);
    case Cause::HostLeft: return message(Reason::HostLeft);
    case Cause::HostLost: return message(Reason::HostLost);
    case Cause::LobbyLost: return message(Reason::LobbyLost);
    case Cause::BuildMismatch:
    case Cause::SessionFailed: return session_message(detail, {}, host);
    case Cause::AdmissionFailed: break;
    }
    switch (refusal) {
    case Refusal::Unavailable: return message(Reason::SteamUnavailable);
    case Refusal::Offline: return message(Reason::SteamOffline);
    case Refusal::Gone: return message(Reason::LobbyGone);
    case Refusal::Full: return message(Reason::LobbyFull);
    case Refusal::NotAllowed: return message(Reason::JoinRefused);
    case Refusal::Blocked: return message(Reason::JoinBlocked);
    case Refusal::Limited: return message(Reason::AccountLimited);
    case Refusal::RateLimited: return message(Reason::RateLimited);
    case Refusal::None:
    case Refusal::Failed: break;
    }
    return host ? message(Reason::CreateFailed) : message(Reason::JoinRefused);
}

}  // namespace mt2mp::game::lobby_messages
