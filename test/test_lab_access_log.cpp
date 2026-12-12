// The lab gate line reaches the plugin log file. framework_profile::configure decides the gate before
// the log file is open, so the plugin logs Config::lab_access_line right after Logger::init.
#include "mt2mp/core/config.h"
#include "mt2mp/core/lab_access.h"
#include "mt2mp/core/logger.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace mt2mp;
void require(bool value,const char* cause){if(!value)throw std::runtime_error(cause);}
std::string read(const std::filesystem::path& path){std::ifstream in(path);std::stringstream text;text<<in.rdbuf();return text.str();}
int main(int argc,char** argv)try{
    require(argc==2,"test log folder required");
    const auto folder=std::filesystem::path(argv[1]);
    std::filesystem::remove_all(folder);std::filesystem::create_directories(folder);
    auto& cfg=Config::instance();
    cfg.lab_access_line.clear();
    Logger::instance().init(folder.string());
    log_lab_access();
    cfg.lab_access_line=lab_access::describe(lab_access::grant(false,"",false));
    log_lab_access();
    cfg.lab_access_line=lab_access::describe(lab_access::grant(true,std::string(32,'a'),true));
    log_lab_access();
    Logger::instance().shutdown();
    const auto text=read(folder/"mt2mp.log");
    require(text.find("[WARN]")!=std::string::npos&&text.find("lab access was not decided before the log opened")!=std::string::npos,
        "an undecided gate did not log its warning");
    require(text.find("[INFO]")!=std::string::npos&&text.find("[Framework] lab hooks closed: no launcher test profile; mailbox, probe operations and pointer input off")!=std::string::npos,
        "the closed gate line did not reach the log file");
    require(text.find("[Framework] lab hooks unlocked by the launcher test profile; transport=loopback")!=std::string::npos,
        "the unlocked gate line did not reach the log file");
    std::cout<<"lab access log lines reached "<<(folder/"mt2mp.log").string()<<'\n';return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
