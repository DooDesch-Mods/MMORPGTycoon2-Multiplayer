#include "lobby_layout.h"

#include <array>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

namespace {
using mt2mp::game::lobby_ui::Widget;
using Layout = std::map<std::string, Widget>;

void require(bool condition, const std::string& reason) {
    if (!condition) throw std::runtime_error(reason);
}

bool interactive(const Widget& widget) {
    return widget.type == "button" || widget.type == "input";
}

bool intersects(const Widget& a, const Widget& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}

bool contains(const Widget& parent, const Widget& child) {
    return parent.x <= child.x && parent.y <= child.y &&
           child.x + child.width <= parent.x + parent.width &&
           child.y + child.height <= parent.y + parent.height;
}

void check_native_contract(const Layout& layout, bool locked = false) {
    require(!layout.empty() && layout.size() <= 80, "Native declaration exceeds the 80-widget budget");
    const std::set<std::string> types{"text", "button", "input", "image", "panel"};
    const std::set<std::string> styles{"button", "tab", "row", "quiet"};
    for (const auto& [id, widget] : layout) {
        require(id == widget.id && !id.empty() && id.size() <= 48,
                "Native widget identity is invalid: " + id);
        require(id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos,
                "Native widget identity contains an unsupported character: " + id);
        require(id.size() < 6 || id.substr(id.size() - 6) != "_label",
                "Native widget identity uses the reserved label suffix: " + id);
        require(types.count(widget.type) != 0, "Unsupported native type: " + id);
        require(widget.width > 0 && widget.height > 0 && widget.x >= 0 && widget.y >= 0 &&
                    widget.x + widget.width <= mt2mp::game::lobby_ui::window_width &&
                    widget.y + widget.height <= mt2mp::game::lobby_ui::window_height,
                "Native widget leaves the content canvas: " + id);
        require(widget.size >= 10 && widget.size <= 30, "Native text size is unsupported: " + id);
        require(widget.text.size() <= 1024, "Native widget text exceeds its byte budget: " + id);
        if (widget.type == "button")
            require(styles.count(widget.style) != 0, "Unsupported native button style: " + id);
        if (widget.type == "input")
            require(widget.max_length >= 1 && widget.max_length <= 1024,
                    "Native input byte limit is unsupported: " + id);
    }
    for (const auto& [id, limit] : std::array<std::pair<const char*, int>, 3>{{
             {"chat_input", 240}, {"report_comment", 1000}, {"lobby_id", 20}}}) {
        if (locked && std::string_view(id) == "lobby_id") continue;
        const auto& input = layout.at(id);
        require(input.type == "input" && input.max_length == limit,
                std::string("Domain/native input byte limits differ: ") + id);
    }
}

struct View {
    std::string name;
    std::set<std::string> groups;
    std::set<std::string> excluded;
};

// Controls the screen shows on demand; each pair takes the same place and only one of it is visible.
const std::array<std::pair<const char*, const char*>, 2> alternatives{{{"leave", "cancel"}, {"start", "ready"}}};

void check_visible_interactions(Layout layout) {
    for (const auto& [first, second] : alternatives) {
        const auto& a = layout.at(first);
        const auto& b = layout.at(second);
        require(a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height,
                std::string("Alternative controls differ in place: ") + first + " / " + second);
    }
    for (const char* id : {"start", "invite_accept", "invite_dismiss"}) layout.at(id).visible = true;
    // Shell Leave is meaningful only for an admitted session. Find has its own Back.
    const std::array<View, 5> views{{
        {"entry", {"entry", "shell"}, {"leave"}},
        {"session", {"session", "party", "shell"}, {}},
        {"world picker", {"browser", "picker", "shell"}, {}},
        {"public discovery", {"browser", "find", "shell"}, {"leave"}},
        {"report", {"report"}, {}},
    }};
    std::set<std::string> exposed;
    for (const auto& view : views) {
        std::vector<const Widget*> controls;
        std::vector<const Widget*> panels;
        for (const auto& [id, widget] : layout) {
            if (!widget.visible || view.groups.count(widget.group) == 0 || view.excluded.count(id)) continue;
            if (interactive(widget)) { controls.push_back(&widget); exposed.insert(id); }
            if (widget.type == "panel") panels.push_back(&widget);
        }
        for (size_t i = 0; i < controls.size(); ++i) {
            for (size_t j = i + 1; j < controls.size(); ++j)
                require(!intersects(*controls[i], *controls[j]),
                        view.name + " has overlapping interactive controls: " +
                        controls[i]->id + " / " + controls[j]->id);
            // A background may contain a control; partial intersections can hide a hit region.
            // Rendering order and actual hit dispatch still require native acceptance.
            for (const auto* panel : panels)
                require(!intersects(*panel, *controls[i]) || contains(*panel, *controls[i]),
                        view.name + " has a panel cutting through an interactive control: " +
                        panel->id + " / " + controls[i]->id);
        }
    }
    const auto& version = layout.at("build_version");
    require(version.type == "text" && version.group == "shell" && version.visible &&
                !intersects(version, layout.at("leave")) && !intersects(version, layout.at("report")),
            "Loaded build version must remain visible beside the footer actions");
    require(layout.at("new_world").group == "picker" && exposed.count("new_world") &&
                layout.at("new_world").text == "Create a new world",
            "The native New Game action is not confined to the Host world picker");
    require(mt2mp::game::lobby_ui::page_size == 2, "Compact native list does not use two rows per page");
    for (size_t row = 0; row < mt2mp::game::lobby_ui::page_size; ++row) {
        const auto& action = layout.at("list" + std::to_string(row));
        require(action.type == "button" && action.group == "browser" && exposed.count(action.id),
                "List row lost its direct action: " + action.id);
    }
    for (size_t seat = 0; seat < 4; ++seat)
        require(exposed.count("slot_invite" + std::to_string(seat)), "An open seat cannot invite");
}

// Panels are drawn first, then the other controls in ID order (std::map order).
void check_draw_order(const Layout& layout) {
    for (const auto& [id, widget] : layout) {
        if (widget.type != "image") continue;
        for (const auto& [other_id, other] : layout) {
            if (other_id >= id || other.type == "panel" || other.type == "image" || other.group != widget.group) continue;
            require(!intersects(widget, other), "An image is drawn over a control: " + id + " / " + other_id);
        }
    }
    for (size_t seat = 0; seat < 4; ++seat) {
        const auto n = std::to_string(seat);
        require("a_card" + n < "avatar" + n && contains(layout.at("a_card" + n), layout.at("avatar" + n)),
                "A player card covers its avatar: " + n);
    }
}

void check_sprites(const Layout& layout) {
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path() / "assets/ui/lobby";
    for (const auto& [id, widget] : layout)
        if (widget.type == "image" && widget.asset.empty()) {
            const auto file = root / std::filesystem::path(widget.text).filename();
            require(widget.text == mt2mp::game::lobby_ui::sprite(file.stem().string()) && std::filesystem::is_regular_file(file),
                    "Sprite is missing from the package sources: " + id + " " + widget.text);
        }
}

void check_locked_entry(const Layout& normal, const Layout& locked) {
    require(locked.at("alert").tone == "error", "Locked notice is not in the warning tone");
    for (const char* id : {"host", "host_public", "search", "join", "lobby_id"}) {
        const auto& widget = locked.at(id);
        require(!interactive(widget) && widget.visible, std::string("Locked entry keeps a usable control: ") + id);
    }
    for (const char* id : {"host", "host_public", "search", "join"}) {
        const auto& text = locked.at(id);
        require(text.type == "text" && text.tone == "muted" && text.text == normal.at(id).text &&
                    contains(normal.at(id), text),
                std::string("Locked stand-in lost its dimmed label or left its control's place: ") + id);
    }
    require(locked.size() == normal.size(), "Locked layout adds or drops widgets");
    require(locked.at("lobby_id").type == "panel" && contains(locked.at("lobby_id"), locked.at("join")), "Locked Lobby ID backing does not hold the Join label");
    for (const auto& [id, widget] : locked)
        if (widget.group == "entry")
            require(!interactive(widget), "Locked entry exposes an interactive widget: " + id);
}

void check_roster_order() {
    using mt2mp::game::lobby_ui::ordered_members;
    std::vector<uint64_t> members{7, 19, 42, 88};
    const std::vector<uint64_t> expected{42, 7, 19, 88};
    do {
        require(ordered_members(members, 42) == expected,
                "Roster slot order changes when Steam membership enumeration changes");
    } while (std::next_permutation(members.begin(), members.end()));
    require(ordered_members({88, 7, 19}, 42) == std::vector<uint64_t>({7, 19, 88}),
            "Roster invented an absent Host or lost a real member");
    require(ordered_members({}, 42).empty(), "An empty roster invented a Host");
    require(ordered_members({42}, 42) == std::vector<uint64_t>({42}), "Single Host roster changed");
    require(ordered_members({88, 7}, 0) == std::vector<uint64_t>({7, 88}),
            "An unknown Host changed deterministic member ordering");
}
}

int main() {
    try {
        const auto layout = mt2mp::game::lobby_ui::make_layout();
        check_native_contract(layout);
        check_visible_interactions(layout);
        check_draw_order(layout);
        check_sprites(layout);
        const auto locked = mt2mp::game::lobby_ui::make_layout(true);
        check_native_contract(locked, true);
        check_visible_interactions(locked);
        check_locked_entry(layout, locked);
        check_roster_order();
        std::cout << "PASS native layout bounds, byte limits, visible hit regions, draw order, sprites, direct actions, locked entry and stable roster\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
