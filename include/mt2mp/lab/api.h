#pragma once
#include "vendor/nlohmann/json.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

// The lab API: the typed operations of the diagnostic mailbox that address the game by UI element and read
// game state without parsing logs. Every operation is declared once in specs() (name, kind, fields) and
// bound to a handler at startup. Registry::dispatch is the only entry point and answers nothing while the
// lab gate is closed, so a player profile cannot reach an operation, not even by name.
namespace mt2mp::lab::api {
using json=nlohmann::json;

enum class Level{Info,Warn,Error};
using Log=std::function<void(Level,const std::string&)>;
using Gate=std::function<bool()>;

enum class Type{String,Integer,Boolean};
// Read operations change nothing and stay available while an ordered snapshot holds the session.
// Act operations change the game and must report whether the result was confirmed.
enum class Kind{Read,Act};

struct Field{
    std::string name;
    Type type=Type::String;
    bool required=false;
    std::string doc;
    // String: allowed values (empty = any string of 1..256 characters). Integer: inclusive bounds.
    std::vector<std::string> values;
    int64_t min=0,max=0;
};

struct Spec{
    std::string name;
    Kind kind=Kind::Read;
    std::string doc;
    std::vector<Field> fields;
};

using Handler=std::function<bool(const json& args,json& result,std::string& error)>;

// The declared operations in a fixed order; tools/mcp/lab_api_ops.json is generated from this table.
const std::vector<Spec>& specs();
const Spec* find_spec(const std::string& name);
// Checks the arguments against a spec: an object, no unknown field, every required field present, each
// value of its declared type, inside its bounds and in its value list.
bool validate(const Spec& spec,const json& args,std::string& error);
// The machine-readable protocol description served by api_describe and checked into tools/mcp.
json describe();

enum class Outcome{NotLab,Handled};

class Registry{
public:
    Registry(Gate gate,Log log);
    // Binds the handler of a declared operation. A name that is not in specs(), or bound twice, is refused.
    bool bind(const std::string& name,Handler handler);
    // Names of declared operations that have no handler yet.
    std::vector<std::string> unbound() const;
    // NotLab: the gate is closed or the name is not a lab API operation; the response stays untouched.
    // Handled: the response holds ok, result (with its schema name) and, on failure, error.code and message.
    Outcome dispatch(const std::string& op,const json& args,json& response);
    // True for a declared Read operation. Says nothing about the gate; the caller checks it first.
    bool is_read(const std::string& op) const;
    bool is_lab_operation(const std::string& op) const;
private:
    Gate gate_;
    Log log_;
    std::map<std::string,Handler> handlers_;
};
}
