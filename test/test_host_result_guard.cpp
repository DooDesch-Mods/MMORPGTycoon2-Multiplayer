// Guards the removal of the Host-result model. Under command lockstep every peer runs each ordered command itself,
// so no message type, Engine virtual or handler may exist that applies a Host result on a Client.
// Arguments: source roots to scan (src/game and include).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;

// Identifiers of the removed model: the RequestRejected wire kind, the Client apply and Host-before virtuals, the
// Controller handlers and members of the Host/Client exchange, the state-copy bindings of the live session and the
// readers of its frame publisher.
const char* const removed[] = {
    "RequestRejected", "AuthorityReadiness", "apply_remove", "apply_action", "apply_action_native",
    "receive_authority_state", "capture_host_authority_before", "publish_host_authority_before",
    "client_authority_before_ready", "apply_client_authority_before", "before_ready", "reject_request",
    "arm_deadline", "local_request_", "authority_waiting_", "live_result_", "bind_live_state",
    "active_host_evidence_", "enable_live_state", "ActionMeasurement",
    "live_state_available", "admit_before_result", "NetworkActivationReceipt", "FrameApplyAcks",
    "read_intervention_live", "read_character_membership_actors", "observe_startingpoint_submission",
    "vip_alert_authorize", "live_publication_wait", "state_copy",
    "authority_seed", "authority_before", "authority_random", "quest_before_matches",
    "quest_before_difference", "property_same_before",
};

struct Hit {
    std::string where;
    std::string identifier;
};

std::vector<Hit> scan(const std::string& where, const std::string& text) {
    static const auto words = [] {
        std::vector<std::regex> out;
        for (const char* identifier : removed) out.emplace_back(std::string("\\b") + identifier + "\\b");
        return out;
    }();
    std::vector<Hit> hits;
    std::istringstream lines(text);
    std::string line;
    for (unsigned number = 1; std::getline(lines, line); ++number)
        for (size_t index = 0; index < std::size(removed); ++index)
            // The substring test keeps the regex off the lines that cannot match.
            if (line.find(removed[index]) != std::string::npos && std::regex_search(line, words[index]))
                hits.push_back({where + ":" + std::to_string(number), removed[index]});
    return hits;
}

bool source(const fs::path& path) {
    const auto extension = path.extension().string();
    return extension == ".h" || extension == ".hpp" || extension == ".cpp" || extension == ".inc";
}
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: test_host_result_guard <source root>...\n");
        return 2;
    }
    int failures = 0;
    // A planted identifier must be found, or a clean scan proves nothing.
    const auto planted = scan("planted.h", "struct Engine {\n    virtual Outcome apply_action(const Request&);\n};\n");
    if (planted.size() != 1 || planted.front().identifier != "apply_action" || planted.front().where != "planted.h:2") {
        std::printf("FAIL: the scan does not report a planted apply_action\n");
        ++failures;
    }
    if (!scan("planted.h", "bool read_apply_action_row();\n").empty()) {
        std::printf("FAIL: the scan reports an identifier inside a longer name\n");
        ++failures;
    }
    size_t files = 0;
    for (int index = 1; index < argc; ++index) {
        const fs::path root(argv[index]);
        std::error_code error;
        if (!fs::is_directory(root, error)) {
            std::printf("FAIL: source root %s is not a directory%s%s\n", argv[index], error ? ": " : "", error ? error.message().c_str() : "");
            ++failures;
            continue;
        }
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            if (!entry.is_regular_file() || !source(entry.path())) continue;
            std::ifstream in(entry.path(), std::ios::binary);
            if (!in) {
                std::printf("FAIL: cannot read %s\n", entry.path().string().c_str());
                ++failures;
                continue;
            }
            std::stringstream text;
            text << in.rdbuf();
            ++files;
            for (const auto& hit : scan(entry.path().string(), text.str())) {
                std::printf("FAIL: %s names removed Host-result identifier %s\n", hit.where.c_str(), hit.identifier.c_str());
                ++failures;
            }
        }
    }
    if (files < 100) {
        std::printf("FAIL: only %zu source files scanned\n", files);
        ++failures;
    }
    if (failures) return 1;
    std::printf("%zu source files carry no Host-result message type, Engine virtual or handler\n", files);
    return 0;
}
