#include "mt2mp/core/config.h"
#include "mt2mp/core/logger.h"
#include <windows.h>
#include <shlobj.h>

namespace mt2mp {

// The root CMakeLists.txt sets the version from mod.json; test builds compile this file without it.
#ifndef MT2MP_BUILD_VERSION
#define MT2MP_BUILD_VERSION "0.0.0-dev"
#endif
const char* const MOD_VERSION = MT2MP_BUILD_VERSION;

Config& Config::instance() {
    static Config cfg;
    return cfg;
}

void log_lab_access() {
    const auto& line=Config::instance().lab_access_line;
    if(line.empty()){LOG_WARN("[Framework] lab access was not decided before the log opened; lab hooks stay closed");return;}
    LOG_INFO("[Framework] {}",line);
}

} // namespace mt2mp
