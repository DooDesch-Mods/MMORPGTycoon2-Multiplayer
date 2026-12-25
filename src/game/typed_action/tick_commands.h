#pragma once
#include "action_session.h"
#include "ordered_building_family.h"
#include "../families/register.h"
#include "state_digest.h"
#include "../time_session.h"
#include <variant>
#include <algorithm>

namespace mt2mp::action_session::tick_commands {
// Both existing input streams keep their own peer sequence. Host order is shared.
struct TimeRequest {
    uint64_t peer=0,sequence=0,observed_revision=0;
    game::time_session::Intent intent=game::time_session::Intent::Pause;
    bool operator==(const TimeRequest&)const=default;
};
// Resync captures the Host's world after a divergence; the peers' covered witnesses differ by definition.
enum class SnapshotPurpose : uint8_t { Ordinary = 0, HostPeriodic = 1, Resync = 2 };
inline constexpr uint8_t snapshot_purpose_limit=2;
struct SnapshotRequest {
    uint64_t peer=0,sequence=0,observed_revision=0;
    std::string nonce;
    SnapshotPurpose purpose=SnapshotPurpose::Ordinary;
    bool operator==(const SnapshotRequest&)const=default;
};
struct Input {
    uint64_t session=0;
    std::string snapshot_uuid;
    std::variant<Request,TimeRequest,SnapshotRequest> command;
    bool operator==(const Input&)const=default;
};
struct Assigned {
    uint64_t order=0;
    Input input;
    bool operator==(const Assigned&)const=default;
};
struct Batch {
    uint64_t session=0,tick=0,previous_order=0;
    uint8_t peer_mask=0;
    std::string snapshot_uuid;
    std::vector<Assigned> commands;
    bool operator==(const Batch&)const=default;
};
// Each family descriptor says which of its requests need an agreed canonical evidence digest.
inline bool requires_evidence(const Input& input){
    const auto* r=std::get_if<Request>(&input.command);
    return r&&game::families::requires_evidence(*r);
}
struct CommandEvidence {
    uint64_t order=0;
    std::string sha256;
    bool operator==(const CommandEvidence&)const=default;
};
// A gameplay command that did not take effect as ordered. RejectedNoEffect: the peer refused it
// before any write, which is a harmless no-op when every peer refuses the same order. Unknown:
// the native call failed part way, so this peer's world needs the Host's resync.
struct CommandFault {
    uint64_t order=0;
    Outcome outcome=Outcome::RejectedNoEffect;
    bool operator==(const CommandFault&)const=default;
};
inline bool evidence_digest(const std::string& value){
    return value.size()==64&&std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
struct Receipt {
    uint64_t session=0,tick=0,last_order=0;
    std::string snapshot_uuid;
    size_t completed_commands=0;
    Outcome outcome=Outcome::Pending;
    bool tick_attempted=false,tick_completed=false;
    std::string cause;
    std::vector<CommandEvidence> command_evidence;
    // Counted in completed_commands; such a command binds no evidence.
    std::vector<CommandFault> faults;
    // World state after this tick. The Host compares it with its own.
    state_digest::Digest digest;
    bool operator==(const Receipt&)const=default;
};
struct CompletedAction {
    std::string action_uuid,snapshot_uuid;
    uint64_t session=0,order=0,tick=0,peer=0,sequence=0;
    uint8_t required_mask=0,ack_mask=0;
    Outcome outcome=Outcome::Confirmed;
};

enum class Admission { Accepted,Duplicate,Rejected };
struct Config {
    Context context;
    uint64_t first_tick=1,initial_order=0;
    // Included in a future join checkpoint. Streams: gameplay, time, snapshot.
    std::array<std::array<uint64_t,5>,3> sequences{};
    // Reads the world digest after a completed tick. Empty disables the comparison.
    std::function<state_digest::Digest()> observe;
    // Set when a resync may repair a divergence: a session digest mismatch is recorded and
    // the session keeps running until the Host's resync replaces every peer's world.
    bool resync_divergence=false;
    // Appended to the cause that ends the session when a mismatch cannot be repaired.
    std::string resync_refusal;
};
// The first tick on which a peer's session digest differed from the Host's.
struct Divergence {
    uint64_t tick=0,peer=0;
    std::string mismatch;
    state_digest::Digest local,remote;
    bool operator==(const Divergence&)const=default;
};
// The latest local command that did not take effect, for status and the player notice.
struct FaultReport {
    uint64_t tick=0,order=0,peer=0;
    Action action{};
    Outcome outcome=Outcome::RejectedNoEffect;
    std::string cause;
};
struct State {
    bool locked=false,consuming=false;
    uint64_t next_tick=0,next_assignment_tick=0,assigned_order=0,sealed_order=0,completed_order=0;
    size_t queued=0,in_flight=0;
    uint64_t evidence_tick=0,evidence_order=0;
    uint8_t evidence_ack_mask=0;
    std::string cause;
    // Latest local digest, the last tick every peer agreed on (Host only), the first mismatch
    // that ends the session and the first difference that is only reported.
    uint64_t digest_tick=0,digest_agreed_tick=0;
    state_digest::Digest digest;
    std::string digest_mismatch,digest_report;
    std::optional<Divergence> divergence;
    std::optional<FaultReport> fault;
    uint64_t refused_commands=0,unknown_commands=0;
};
inline nlohmann::json divergence_json(const Divergence& value){
    return {{"tick",value.tick},{"peer",value.peer},{"mismatch",value.mismatch},
        {"components",state_digest::difference(value.local,value.remote,state_digest::session_components())},
        {"local",state_digest::json(value.local)},{"remote",state_digest::json(value.remote)}};
}
inline nlohmann::json digest_status(const State& state){
    return {{"tick",state.digest_tick},{"components",state_digest::json(state.digest)},
        {"agreed_tick",state.digest_agreed_tick},{"mismatch",state.digest_mismatch},{"report",state.digest_report},
        {"report_only",state_digest::names(state_digest::report_only_components())},
        {"divergence",state.divergence?divergence_json(*state.divergence):nlohmann::json(nullptr)}};
}
// This is an owned queue for the existing session controller, not a transport or
// another native executor. Wire admission and current-world guards remain callers.
class Queue {
public:
    static constexpr size_t batch_limit=64,history_limit=64,in_flight_limit=128;
    using Validate=std::function<bool(const Input&,std::string&)>;
    using Capacity=std::function<bool(const Batch&,std::string&)>;
    using Current=std::function<bool(std::string&)>;
    using Execute=std::function<Outcome(const Assigned&,std::string&)>;
    using Advance=std::function<Outcome(uint64_t,std::string&)>;
    Queue(Config,Validate);
    Queue(const Queue&)=delete;
    Queue& operator=(const Queue&)=delete;
    Admission offer(uint64_t authenticated_sender,const Input&,Assigned&,std::string&,const Capacity& = {});
    bool seal(Batch&,std::string&,const Capacity& = {});
    Admission admit(uint64_t authenticated_host,const Batch&,std::string&);
    // Same completed batch returns its retained receipt without invoking callbacks.
    bool consume(uint64_t boundary_tick,const Current&,const Execute&,const Advance&,Receipt&,std::string&);
    bool acknowledge(uint64_t authenticated_peer,const Receipt&,std::string&);
    bool bind_evidence(const Assigned&,const std::string& sha256,std::string&);
    // Keeps the session running after a gameplay command without its ordered effect. False when the
    // active command cannot be contained: an Unknown outcome needs a resync that may still run.
    bool bind_fault(const Assigned&,Outcome,const std::string& fault,std::string&);
    State state()const;
    std::string retirement_diagnostic()const;
    // Every sealed tick is complete and, on the Host, confirmed by all remaining members.
    bool drained(uint8_t remaining)const;
    // Takes departed members out between two ticks. Only a drained queue shrinks; the next batch names the
    // remaining members.
    bool retain(uint8_t remaining,std::string&);
    bool can_retire_recovery(uint64_t completed_tick)const;
    // True while an admission, a consumed command or a tick advance is inside the queue.
    bool executing()const noexcept{return busy_||active_execution_||active_tick_||active_receipt_||state_.consuming;}
    bool recovery_boundary_matches(uint64_t tick,uint8_t mask)const;
    const std::deque<CompletedAction>& completed_actions()const noexcept{return completed_actions_;}
    bool current_execution(const Assigned&,Context&,uint64_t& tick,std::string&)const;
private:
    Config config_;
    Validate validate_;
    std::thread::id thread_;
    State state_;
    bool busy_=false;
    const Assigned* active_execution_=nullptr;
    uint64_t active_tick_=0;
    Receipt* active_receipt_=nullptr;
    std::vector<Assigned> queued_;
    std::deque<Assigned> history_;
    struct Slot {
        Batch batch;
        std::optional<Receipt> receipt;
        uint8_t acknowledgements=0;
        std::array<std::optional<Receipt>,5> peer_receipts{};
    };
    std::deque<Slot> in_flight_,completed_;
    std::deque<CompletedAction> completed_actions_;
    bool guard(std::string&);
    bool reject(const std::string&,std::string&,bool lock=false);
    // True when the mismatch is kept as the session's divergence instead of ending it.
    bool diverge(uint64_t peer,const Receipt& local,const Receipt& remote,const std::string& mismatch);
    std::string unrepaired(const std::string& mismatch)const;
    bool input(const Input&,std::string&);
    bool capacity(const Capacity&,const Batch&,std::string&);
    void remember(const Assigned&);
    Slot* find(uint64_t tick);
    void retire();
};
}
