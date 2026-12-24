#include "mt2mp/net/lobby.h"
#include <exception>

namespace mt2mp::net::lobby {

const char* state_name(State state) {
    switch (state) {
    case State::Idle: return "idle";
    case State::Admitting: return "admitting";
    case State::Open: return "open";
    case State::Preparing: return "preparing";
    case State::Playing: return "playing";
    case State::Leaving: return "leaving";
    case State::Failed: return "failed";
    }
    return "unknown";
}

const char* cause_name(Cause cause) {
    switch (cause) {
    case Cause::None: return "none";
    case Cause::AdmissionFailed: return "admission_failed";
    case Cause::AdmissionTimeout: return "admission_timeout";
    case Cause::NotJoinable: return "not_joinable";
    case Cause::BuildMismatch: return "build_mismatch";
    case Cause::MetadataFailed: return "metadata_failed";
    case Cause::HostLeft: return "host_left";
    case Cause::HostLost: return "host_lost";
    case Cause::LobbyLost: return "lobby_lost";
    case Cause::SessionFailed: return "session_failed";
    }
    return "unknown";
}

const char* refusal_name(Refusal refusal) {
    switch (refusal) {
    case Refusal::None: return "none";
    case Refusal::Failed: return "failed";
    case Refusal::Unavailable: return "unavailable";
    case Refusal::Offline: return "offline";
    case Refusal::Gone: return "gone";
    case Refusal::Full: return "full";
    case Refusal::NotAllowed: return "not_allowed";
    case Refusal::Blocked: return "blocked";
    case Refusal::Limited: return "limited";
    case Refusal::RateLimited: return "rate_limited";
    }
    return "unknown";
}

Lobby::Lobby(Backend& backend, session_binding::Build local, LogSink log)
    : backend_(backend), local_(std::move(local)), log_(std::move(log)) {}

std::string Lobby::published_state() const {
    switch (state_) {
    case State::Open: return "open";
    case State::Preparing: return "preparing";
    case State::Playing: return "playing";
    case State::Leaving: return "leaving";
    case State::Failed: return "unavailable";
    default: return {};
    }
}

bool Lobby::free_slot() const {
    const auto count = backend_.members().size();
    return count >= 1 && count < size_t(max_members);
}

bool Lobby::can(Action action) const {
    const bool is_host = role_ == Role::Host;
    switch (action) {
    case Action::Host:
    case Action::HostPublic:
    case Action::Search:
    case Action::Join: return state_ == State::Idle;
    case Action::PickWorld:
    case Action::NewWorld: return is_host && state_ == State::Open;
    case Action::Start: return is_host && state_ == State::Open && progress_.world_chosen && !publication_failed_;
    case Action::Leave: return state_ != State::Idle && state_ != State::Leaving;
    case Action::Invite:
        return in_lobby() && !publication_failed_ && free_slot() &&
            (state_ == State::Open || (state_ == State::Playing && progress_.session_ready));
    }
    return false;
}

void Lobby::fail(Cause cause, std::string detail) {
    log(LogLevel::Error, std::string("[Lobby] ") + cause_name(cause) + ": " + detail);
    if (state_ == State::Failed) return;
    cause_ = cause;
    detail_ = std::move(detail);
    if (cause == Cause::MetadataFailed) publication_failed_ = true;
    state_ = State::Failed;
}

bool Lobby::host(bool is_public, const std::string& host_name, Clock::time_point now, std::string& error) {
    if (state_ != State::Idle) {
        error = "lobby admission rejected: idle Title and no active lobby required";
        log(LogLevel::Warn, "[Lobby] " + error);
        return false;
    }
    role_ = Role::Host;
    target_ = 0;
    state_ = State::Admitting;
    started_ = now;
    host_name_ = host_name;
    const auto generation = ++generation_;
    log(LogLevel::Info, std::string("[Lobby] Hosting ") + (is_public ? "public" : "friends-only") + " lobby generation=" + std::to_string(generation));
    backend_.create(max_members, is_public, [this, generation](bool ok, uint64_t id) { admitted(true, ok, id, generation); });
    error.clear();
    return true;
}

bool Lobby::join(uint64_t lobby_id, Clock::time_point now, std::string& error) {
    if (state_ != State::Idle) {
        error = "lobby admission rejected: idle Title and no active lobby required";
        log(LogLevel::Warn, "[Lobby] " + error);
        return false;
    }
    if (!lobby_id) {
        error = "Invalid lobby ID";
        log(LogLevel::Warn, "[Lobby] join rejected: lobby ID is zero");
        return false;
    }
    role_ = Role::Client;
    target_ = lobby_id;
    state_ = State::Admitting;
    started_ = now;
    const auto generation = ++generation_;
    log(LogLevel::Info, "[Lobby] Joining lobby " + std::to_string(lobby_id) + " generation=" + std::to_string(generation));
    backend_.join(lobby_id, [this, generation](bool ok, uint64_t id) { admitted(false, ok, id, generation); });
    error.clear();
    return true;
}

void Lobby::admitted(bool as_host, bool ok, uint64_t id, uint64_t generation) {
    if (generation != generation_ || state_ != State::Admitting) {
        log(LogLevel::Warn, "[Lobby] Cancelled admission callback discarded generation=" + std::to_string(generation));
        return;
    }
    if (!ok) {
        role_ = Role::None;
        const auto reason = backend_.admission_error();
        refusal_ = backend_.refusal();
        fail(Cause::AdmissionFailed, "lobby admission rejected: " + (reason.empty() ? std::string("no reason given") : reason));
        return;
    }
    if (!id) {
        // The backend reported success without naming its lobby; leave it rather than run a lobby without identity.
        role_ = Role::None;
        backend_.leave();
        fail(Cause::AdmissionFailed, "lobby admission returned no lobby ID");
        return;
    }
    if (as_host) {
        if (!publish_identity(host_name_)) return;
    } else if (!check_joined_lobby()) {
        return;
    }
    host_id_ = backend_.owner();
    state_ = State::Open;
    log(LogLevel::Info, std::string("[Lobby] ") + (as_host ? "Lobby open" : "Lobby joined") + " id=" + std::to_string(id));
}

bool Lobby::publish_identity(const std::string& host_name) {
    std::string error;
    const auto build = session_binding::encode_build(local_).dump();
    if (!backend_.publish(key_marker, "1", error) || !backend_.publish(key_host_name, host_name, error) ||
        !backend_.publish(key_version, local_.multiplayer, error) || !backend_.publish(key_build, build, error) ||
        !backend_.publish(key_world, world_unselected, error) || !backend_.publish(key_state, "open", error) ||
        !backend_.set_joinable(true, error)) {
        fail(Cause::MetadataFailed, error);
        return false;
    }
    published_ = {backend_.lobby_id(), "open", true};
    return true;
}

// The lobby is already joined. Anything that makes it unusable leaves it again before the cause is reported.
bool Lobby::check_joined_lobby() {
    if (!check_build_) {
        log(LogLevel::Info, "[Lobby] Host build not compared: this lobby carries no metadata between players");
        return true;
    }
    const auto reject = [&](Cause cause, std::string detail) {
        backend_.leave();
        fail(cause, std::move(detail));
        return false;
    };
    if (backend_.data(key_marker) != "1") return reject(Cause::NotJoinable, "joined lobby is not a Multiplayer lobby");
    const auto state = backend_.data(key_state);
    if (!joinable_state(state)) return reject(Cause::NotJoinable, "native selected lobby is not ready to join: state=" + state);

    // Hosts before the build key only published their release label.
    const auto unknown_build = [&] {
        const auto version = backend_.data(key_version);
        return std::string(session_binding::build_mismatch_prefix) + "Different builds: you have Multiplayer " + local_.multiplayer +
            "; the host has Multiplayer " + (session_binding::version_text(version) ? version : std::string("unknown")) + ".";
    };
    const auto text = backend_.data(key_build);
    session_binding::Build remote;
    std::string error;
    if (text.empty()) return reject(Cause::BuildMismatch, unknown_build());
    try {
        if (!session_binding::decode_build(nlohmann::json::parse(text), remote, error))
            return reject(Cause::BuildMismatch, unknown_build());
    } catch (const std::exception& cause) {
        log(LogLevel::Warn, std::string("[Lobby] Host build metadata unreadable: ") + cause.what());
        return reject(Cause::BuildMismatch, unknown_build());
    }
    const auto mismatch = session_binding::build_mismatch(local_, remote, true);
    if (!mismatch.empty()) return reject(Cause::BuildMismatch, mismatch);
    return true;
}

bool Lobby::publish_world(const std::string& name, std::string& error) {
    if (role_ != Role::Host || !backend_.in_lobby() || publication_failed_ ||
        (state_ != State::Open && state_ != State::Preparing && state_ != State::Playing)) {
        error = "world metadata needs the Host of an open lobby";
        log(LogLevel::Warn, "[Lobby] " + error);
        return false;
    }
    if (!backend_.publish(key_world, name, error)) {
        fail(Cause::MetadataFailed, error);
        return false;
    }
    error.clear();
    return true;
}

void Lobby::sync_publication() {
    if (role_ != Role::Host || !backend_.in_lobby() || publication_failed_) return;
    const auto name = published_state();
    if (name.empty()) return;
    const bool joinable = state_ == State::Open ? free_slot() : state_ == State::Playing && progress_.session_ready && free_slot();
    const auto id = backend_.lobby_id();
    if (published_.lobby == id && published_.state == name && published_.joinable == joinable) return;
    // Close admission before a state changes; open it again only after Steam accepted the new state.
    std::string error;
    if (!backend_.set_joinable(false, error) || !backend_.publish(key_state, name, error) ||
        (joinable && !backend_.set_joinable(true, error))) {
        fail(Cause::MetadataFailed, error);
        return;
    }
    published_ = {id, name, joinable};
    log(LogLevel::Info, "[Lobby] Published state=" + name + " joinable=" + (joinable ? "yes" : "no"));
}

void Lobby::leave(Clock::time_point now) {
    switch (state_) {
    case State::Idle:
    case State::Leaving: return;
    case State::Admitting:
        ++generation_;
        log(LogLevel::Info, "[Lobby] Leave cancelled the pending admission");
        finish_leave();
        return;
    default: break;
    }
    if (role_ == Role::Host && backend_.in_lobby()) {
        std::string error;
        if (publication_failed_) log(LogLevel::Warn, "[Lobby] Leaving state not published: Host metadata is unavailable");
        else if (!backend_.set_joinable(false, error) || !backend_.publish(key_state, "leaving", error))
            log(LogLevel::Warn, "[Lobby] Leaving state not published: " + error);
    }
    state_ = State::Leaving;
    started_ = now;
    log(LogLevel::Info, "[Lobby] Leaving");
}

void Lobby::left() {
    if (state_ == State::Idle) return;
    finish_leave();
}

void Lobby::finish_leave() {
    backend_.leave();
    state_ = State::Idle;
    role_ = Role::None;
    cause_ = Cause::None;
    refusal_ = Refusal::None;
    detail_.clear();
    host_id_ = 0;
    progress_ = {};
    publication_failed_ = false;
    published_ = {};
    host_name_.clear();
}

void Lobby::update(const Progress& progress, Clock::time_point now) {
    progress_ = progress;
    switch (state_) {
    case State::Idle: return;
    case State::Admitting:
        if (now - started_ > admission_limit) {
            ++generation_;
            backend_.leave();
            fail(Cause::AdmissionTimeout, "Lobby admission timed out after 20 seconds");
        }
        return;
    case State::Leaving:
        // The session still needs its lobby while the game saves; the limit counts from the end of that work.
        if (progress.leaving) started_ = now;
        else if (!backend_.in_lobby()) finish_leave();
        else if (now - started_ > leaving_limit) {
            log(LogLevel::Warn, "[Lobby] The game reported no retirement for 10 seconds; leaving the lobby now");
            finish_leave();
        }
        return;
    case State::Failed: sync_publication(); return;
    default: break;
    }
    if (!backend_.in_lobby()) {
        fail(Cause::LobbyLost, "The lobby is no longer joined");
        return;
    }
    if (role_ == Role::Client) {
        // Steam can name no owner for a moment; only another owner means that the Host is gone.
        const auto owner = backend_.owner();
        if (!host_id_) host_id_ = owner;
        if (owner && owner != host_id_) {
            if (backend_.data(key_state) == "leaving") fail(Cause::HostLeft, "The Host closed the lobby");
            else fail(Cause::HostLost, "The Host left the lobby without closing it");
            return;
        }
    }
    if (!progress.failure.empty()) fail(Cause::SessionFailed, progress.failure);
    else state_ = progress.playing ? State::Playing : progress.preparing ? State::Preparing : State::Open;
    sync_publication();
}

}  // namespace mt2mp::net::lobby
