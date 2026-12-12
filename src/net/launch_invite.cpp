#include "mt2mp/net/launch_invite.h"
#include <cwctype>
#include <vector>

namespace mt2mp::net::launch_invite {

namespace {
// Windows command line rules, reduced to what the launch argument needs: whitespace separates, a
// double quote groups.
std::vector<std::wstring> tokens(std::wstring_view line) {
    std::vector<std::wstring> result;
    std::wstring current;
    bool quoted = false, open = false;
    for (const wchar_t ch : line) {
        if (ch == L'"') { quoted = !quoted; open = true; continue; }
        if (!quoted && std::iswspace(ch)) {
            if (open) { result.push_back(std::move(current)); current.clear(); open = false; }
            continue;
        }
        current.push_back(ch);
        open = true;
    }
    if (open) result.push_back(std::move(current));
    return result;
}

bool same_argument(const std::wstring& token) {
    const std::string_view name = argument;
    if (token.size() != name.size()) return false;
    for (size_t i = 0; i < name.size(); ++i)
        if (std::towlower(token[i]) != wchar_t(name[i])) return false;
    return true;
}
}  // namespace

bool parse(std::wstring_view command_line, uint64_t& lobby_id, bool& found, std::string& error) {
    found = false;
    lobby_id = 0;
    const auto parts = tokens(command_line);
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!same_argument(parts[i])) continue;
        found = true;
        if (i + 1 >= parts.size()) { error = std::string(argument) + " has no lobby ID"; return false; }
        const auto& text = parts[i + 1];
        uint64_t value = 0;
        bool valid = !text.empty() && text.size() <= 20;
        for (const wchar_t ch : text) {
            if (ch < L'0' || ch > L'9') { valid = false; break; }
            const uint64_t digit = uint64_t(ch - L'0');
            if (value > (UINT64_MAX - digit) / 10) { valid = false; break; }
            value = value * 10 + digit;
        }
        if (!valid) { error = std::string(argument) + " value is not a number"; return false; }
        if (!is_lobby_id(value)) { error = std::string(argument) + " value " + std::to_string(value) + " is not a Steam lobby ID"; return false; }
        lobby_id = value;
        error.clear();
        return true;
    }
    error.clear();
    return true;
}

void Invite::offer(uint64_t lobby_id, Source source, Clock::time_point now) {
    const char* origin = source == Source::CommandLine ? "launch argument" : "Steam callback";
    if (!lobby_id) { log(lobby::LogLevel::Error, std::string("[LaunchInvite] ") + origin + " offered lobby ID zero"); return; }
    if (lobby_id == handed_ && now - handed_at_ < repeat_window) {
        log(lobby::LogLevel::Info, std::string("[LaunchInvite] Duplicate ") + origin + " for lobby " + std::to_string(lobby_id) + " ignored");
        return;
    }
    if (lobby_ && lobby_ != lobby_id)
        log(lobby::LogLevel::Warn, "[LaunchInvite] Invite for lobby " + std::to_string(lobby_) + " replaced by lobby " + std::to_string(lobby_id));
    lobby_ = lobby_id;
    source_ = source;
    offered_ = now;
    log(lobby::LogLevel::Info, std::string("[LaunchInvite] Invite for lobby ") + std::to_string(lobby_id) + " from " + origin);
}

Result Invite::poll(Readiness readiness, bool lobby_idle, Clock::time_point now, uint64_t& lobby_id, std::string& reason) {
    lobby_id = 0;
    reason.clear();
    if (!lobby_) return Result::Idle;
    if (readiness == Readiness::Loading) {
        if (now - offered_ <= wait_limit) return Result::Waiting;
        reason = "Steam invite for lobby " + std::to_string(lobby_) + " expired before the Title screen";
        log(lobby::LogLevel::Warn, "[LaunchInvite] " + reason);
        lobby_ = 0;
        return Result::Expired;
    }
    if (readiness == Readiness::InGame || !lobby_idle) {
        reason = "Steam invite requires the main menu without an active lobby or pending admission";
        log(lobby::LogLevel::Error, "[LaunchInvite] " + reason);
        lobby_ = 0;
        return Result::Rejected;
    }
    lobby_id = lobby_;
    handed_ = lobby_;
    handed_at_ = now;
    lobby_ = 0;
    log(lobby::LogLevel::Info, "[LaunchInvite] Title screen ready, joining lobby " + std::to_string(lobby_id));
    return Result::Ready;
}

}  // namespace mt2mp::net::launch_invite
