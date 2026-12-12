#include "remove_diagnostics.h"
#include "world_targets.h"

namespace mt2mp::game::remove_diagnostics {
nlohmann::json status(){return world_targets::status();}
bool bindings(nlohmann::json& out,std::string& error){return world_targets::bindings(out,error);}
bool remove(const nlohmann::json& args,nlohmann::json& out,std::string& error){return world_targets::remove(args,out,error);}
bool retire(const nlohmann::json& args,nlohmann::json& out,std::string& error){return world_targets::retire(args,out,error);}
}
