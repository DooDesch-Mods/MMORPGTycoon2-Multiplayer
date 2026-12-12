#pragma once
#include "family.h"
#include "../runtime.h"
#include "../../developer_staff/construction_types.h"
#include <memory>
#include <string>
#include <vector>

namespace mt2mp::world_state { class Table; }
namespace mt2mp::game::live_host_state { class Bridge; }
namespace mt2mp::action_session::ui_capture { struct Replay; }

namespace mt2mp::game::families::buildings {
// Engine services the building engine needs besides families::World.
class Services : public World {
public:
    // Shared world rows of the bound snapshot.
    virtual world_state::Table& table() = 0;
    // Live state-copy bridge; nullptr until the live session binds it and in the ordered session.
    virtual live_host_state::Bridge* const& live_state() = 0;
    // current(), then the full Ledger.
    virtual bool ledger(const a::Binding&, a::Ledger&, std::string& error) = 0;
    virtual bool read_ledger(a::Ledger&, std::string& error) = 0;
};

// Retained receipts of every building family request and the calls that run, observe and retire them. The engine
// lives as long as its Services, so no receipt outlives the session that confirmed it.
class Engine {
public:
    virtual ~Engine() = default;
    // Runs the request; host is the Host evidence when a Client applies a Host result.
    virtual a::Outcome perform(const a::Binding&, const a::Request&, const a::Evidence* host, std::string& error) = 0;
    virtual bool observe(const a::Binding&, const a::Request&, a::Evidence& out, std::string& error) = 0;
    virtual bool retire(const a::Binding&, const a::Request&, std::string& error) = 0;
    // Ordered admission of a Building request; its history needs the exact retained source mutation.
    virtual bool admit(const a::Request&, std::string& error) = 0;
    // The request targets the scene that is prepared now: the world, or the one Dungeon its request scopes.
    virtual bool scope(const a::Request&, std::string& error) = 0;
    virtual nlohmann::json building_move_receipt(const std::string& id) const = 0;
    virtual bool dungeon_history_scene(const std::string& id, const std::string& key, std::string& scene, bool& matched, std::string& error) = 0;
    // Construction Jobs the snapshot load brought; the engine retires them once the native queue drops them.
    virtual void bind_loaded_construction(const a::Binding&, const std::string& snapshot, std::vector<developer_staff::construction::LocalJob> jobs) = 0;
    virtual bool construction_jobs(const a::Binding&, const std::string& snapshot, std::vector<developer_staff::construction::LocalJob>& out,
                                   std::string& error) = 0;
    // A Remove UI replay runs only inside the exact Remove request this engine executes now.
    virtual bool authorize_ui_replay(const a::ui_capture::Replay&, const a::Context&, const a::Status& controller, std::string& error) = 0;
};

std::unique_ptr<Engine> make(Services&);
}
