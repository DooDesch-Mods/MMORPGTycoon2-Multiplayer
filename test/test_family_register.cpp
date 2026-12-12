// Coverage of the family register: every action, every Undo/Redo record key and every shared catalog feature has
// exactly the family it needs. Arguments: path of action_session.h, path of src/game/entry_points.json.
#include "families/register.h"
#include "vendor/nlohmann/json.hpp"
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace f = mt2mp::game::families;
using mt2mp::action_session::Action;
using mt2mp::action_session::Request;

namespace {
int failures = 0;
void need(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++failures;
    }
}
std::string read(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Enumerators of enum class Action with their values, implicit values included.
std::map<std::string, unsigned> enumerators(const std::string& header) {
    std::map<std::string, unsigned> out;
    std::smatch body;
    if (!std::regex_search(header, body, std::regex(R"(enum class Action\s*:\s*uint8_t\s*\{([^}]*)\})"))) return out;
    const std::regex item(R"(\s*([A-Za-z][A-Za-z0-9]*)\s*(?:=\s*(\d+))?\s*)");
    unsigned next = 0;
    std::stringstream list(body[1].str());
    for (std::string part; std::getline(list, part, ',');) {
        std::smatch match;
        if (!std::regex_match(part, match, item)) continue;
        const unsigned value = match[2].matched ? unsigned(std::stoul(match[2].str())) : next;
        out[match[1].str()] = value;
        next = value + 1;
    }
    return out;
}

std::vector<std::string> action_problems(const std::map<std::string, unsigned>& actions) {
    std::vector<std::string> problems;
    std::set<unsigned> values;
    for (const auto& [name, value] : actions) {
        values.insert(value);
        size_t owners = 0;
        for (const auto* family : f::all())
            for (const auto& row : family->actions)
                if (unsigned(row.action) == value) ++owners;
        if (owners != 1) problems.push_back("action " + name + " has " + std::to_string(owners) + " families");
    }
    for (const auto* family : f::all())
        for (const auto& row : family->actions)
            if (!values.contains(unsigned(row.action)))
                problems.push_back("family " + std::string(family->name) + " names action value " + std::to_string(unsigned(row.action)) + " outside the enum");
    return problems;
}

Request history(Action action, const std::string& prefix, const std::string& target) {
    Request r;
    r.action = action;
    r.target_action_uuid = target;
    r.canonical_record_key = prefix + target;
    return r;
}
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::printf("usage: test_family_register <action_session.h> <entry_points.json>\n");
        return 2;
    }
    const auto actions = enumerators(read(argv[1]));
    need(actions.size() > 60, "enum class Action parsed with " + std::to_string(actions.size()) + " enumerators");
    for (const auto& problem : action_problems(actions)) need(false, problem);

    // A new action without a family is reported.
    auto extended = actions;
    extended["ActionWithoutFamily"] = 250;
    need(action_problems(extended).size() == 1, "an action without family is reported once");

    // Every Undo/Redo record key belongs to one family; unknown keys stay with buildings.
    const std::string target = "00000000-0000-4000-8000-000000000001";
    const std::map<std::string, std::string> owners{
        {"terrain:", "terrain"}, {"path:", "paths"}, {"selection:", "selection_move"}, {"groups:", "group_edit"},
        {"duplicate:", "duplicate"}, {"scenery-stroke:", "scenery_stroke"}, {"group-object:", "group_object"},
        {"district-edit:", "district_edit"}, {"district-stroke:", "district_stroke"}, {"zone-edit:", "zone_edit"},
        {"modular:", "modular"}, {"quests:", "quest_list"}, {"dungeon-input:", "dungeon_input"}, {"dungeon-tiles:", "dungeon_input"},
        {"npc-history:", "npc"}, {"monster-history:", "monster"}, {"network:", "network"}, {"building:", "buildings"}};
    for (const auto action : {Action::UndoBuilding, Action::RedoBuilding})
        for (const auto& [prefix, owner] : owners) {
            const auto request = history(action, prefix, target);
            size_t claims = 0;
            for (const auto* family : f::all()) claims += family->history && family->history(request);
            const auto* family = f::find(request);
            need(family && family->name == owner, prefix + " history belongs to " + owner);
            need(claims <= 1, prefix + " history is claimed by " + std::to_string(claims) + " families");
        }
    Request region;
    region.action = Action::UndoBuilding;
    region.canonical_record_key = "region:7";
    need(f::find(region) && f::find(region)->name == "region", "region history belongs to region");
    Request dungeon;
    dungeon.action = Action::RemoveSnapshotBuilding;
    dungeon.dungeon_building = true;
    need(f::find(dungeon) == &f::legacy::buildings, "Dungeon building requests belong to buildings");

    // An unshared action is never ordered and never needs evidence.
    for (const auto* family : f::all())
        for (const auto& row : family->actions) {
            Request r;
            r.action = row.action;
            if (!row.unshared.empty()) need(!f::ordered(r), std::string(family->name) + " orders an unshared action");
            if (!row.unshared.empty()) need(!f::requires_evidence(r), std::string(family->name) + " requires evidence of an unshared action");
        }

    // Moved families describe their executor, effects and record identity.
    std::set<std::string> names;
    for (const auto* family : f::all()) {
        need(names.insert(std::string(family->name)).second, "family name " + std::string(family->name) + " is unique");
        if (family->executor == f::Executor::Authority) need(family->actions.empty(), std::string(family->name) + " authority family owns actions");
        if (family->executor == f::Executor::DirectNativeCommit || family->executor == f::Executor::PrivateTool)
            need(!family->identity.empty() && family->effects != 0, std::string(family->name) + " lacks identity or effects");
    }

    // Every shared catalog feature has a family, and every family hook names a feature of the table.
    const auto table = nlohmann::json::parse(read(argv[2]));
    std::set<std::string> named;
    for (const auto* family : f::all())
        for (const auto feature : family->hooks) {
            named.insert(std::string(feature));
            need(table.at("families").contains(std::string(feature)),
                 std::string(family->name) + " hook names unknown catalog feature '" + std::string(feature) + "'");
        }
    for (const auto& [feature, record] : table.at("families").items())
        if (record.at("class") == "shared_world") need(named.contains(feature), "shared catalog feature '" + feature + "' has no family");

    if (failures) return 1;
    std::printf("family register: %zu families, %zu actions, %zu shared features covered\n", f::all().size(), actions.size(), named.size());
    return 0;
}
