#include "player_screens.hpp"
#include "creator_detailed.hpp"

#include "av/core/json.hpp"
#include "av/core/file_layers.hpp"
#include "av/sim/collision.hpp"
#include "av/sim/studio.hpp"

#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Factory.h>
#include <d3d11.h>
#include <wrl/client.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

// The Creator screen: a top down map with the packed minimap, item markers,
// routes and trigger lines, plus the drill settings and the Runs library. The
// drill object and the export are the av::sim::studio ports of
// app/studio/drill.js and tools/export-studio-drills.mjs @f74986c.

namespace aimval {
namespace {

using nlohmann::json;

class CreatorDetailElement : public Rml::Element {
public:
    explicit CreatorDetailElement(const Rml::String& tag) : Element(tag) {}
    ID3D11ShaderResourceView* texture{};
    void OnRender() override
    {
        if (!texture) return;
        const float w = GetClientWidth(), h = GetClientHeight();
        const Rml::ColourbPremultiplied white(255, 255, 255, 255);
        const std::array<Rml::Vertex, 4> vertices{{
            {{0, 0}, white, {0, 0}}, {{w, 0}, white, {1, 0}},
            {{w, h}, white, {1, 1}}, {{0, h}, white, {0, 1}}}};
        const std::array<int, 6> indices{0, 1, 2, 0, 2, 3};
        auto* renderer = Rml::GetRenderInterface();
        const auto geometry = renderer->CompileGeometry({vertices.data(), vertices.size()},
            {indices.data(), indices.size()});
        renderer->RenderGeometry(geometry, GetAbsoluteOffset(),
            reinterpret_cast<Rml::TextureHandle>(texture));
        renderer->ReleaseGeometry(geometry);
    }
};

constexpr const char* range_size_names[] = {"small", "medium", "large"};

bool parse_number(const std::string& text, double& value)
{
    if (text.empty()) {
        return false;
    }
    std::size_t used = 0;
    try {
        const double parsed = std::stod(text, &used);
        if (used != text.size() || !std::isfinite(parsed)) {
            return false;
        }
        value = parsed;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::string number_text(double value)
{
    return std::format("{:.2f}", value);
}

std::string letter_for(const json& item)
{
    const auto kind = item.value("kind", std::string());
    if (kind == "bot") {
        if (item.value("form", std::string()) == "dot") {
            return "D";
        }
        const auto move = item.value("move", std::string());
        return move == "mirror" ? "M" : move == "hunter" ? "Hu" : "H";
    }
    if (kind == "targets") {
        return "T";
    }
    if (kind == "smoke") {
        return item.value("agent", std::string()) == "cypher" ? "C" : "S";
    }
    if (kind == "wall") {
        return "W";
    }
    if (kind == "block") {
        return "B";
    }
    return "?";
}

std::string class_for(const json& item)
{
    const auto kind = item.value("kind", std::string());
    if (kind == "bot") {
        return item.value("form", std::string()) == "dot" ? "creator-dot" : "creator-bot";
    }
    return "creator-" + kind;
}

std::string pick_file(bool save)
{
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.lpstrFilter = L"AimVal JSON\0*.json\0All files\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) {
        return std::string(file, file + std::wcslen(file));
    }
    return {};
}

std::string read_text(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

void write_text(const std::filesystem::path& path, const std::string& text)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
}

} // namespace

void register_creator_detail_element()
{
    static Rml::ElementInstancerGeneric<CreatorDetailElement> instancer;
    Rml::Factory::RegisterElementInstancer("creatordetail", &instancer);
}

void PlayerScreens::draw_creator_detailed(const av::D3D11Renderer& renderer)
{
    auto* stage = document_->GetElementById("creator-map");
    auto* element = dynamic_cast<CreatorDetailElement*>(document_->GetElementById("creator-detail"));
    if (!stage || !element) return;
    element->texture = nullptr;
    const auto place = creator_.value("place", std::string("range"));
    if (!creator_detailed_ || place == "range") {
        creator_fly_keys_ = 0;
        creator_fly_last_ = {};
        stage->SetClass("is-detailed", false);
        return;
    }
    try {
        if (!creator_detail_scene_ || creator_detail_place_ != place) {
            const auto pack = creator_map_pack(data_, place);
            if (pack.empty()) throw std::runtime_error("Map pack unavailable");
            auto scene = std::make_shared<CreatorDetailed>(renderer.device(), data_.parent_path(), pack, place);
            creator_detail_scene_ = std::move(scene);
            creator_detail_place_ = place;
            creator_detail_levels_ = {};
            if (const auto collision = av::FileLayers::upward(data_.parent_path()).resolve(
                    std::filesystem::path("aim-maps") / (place + ".collision.json"))) {
                try { creator_detail_levels_ = av::sim::CollisionWorld::load_studio_levels(*collision); }
                catch (const std::exception&) { creator_detail_levels_ = {}; }
            }
            const auto& start = creator_.at("start");
            creator_orbit_target_ = {start.value("x", 0.0), start.value("y", 0.0), start.value("z", 0.0)};
            creator_orbit_yaw_ = start.value("facing", 0.0) * std::numbers::pi / 180.0;
            creator_orbit_pitch_ = 40.0 * std::numbers::pi / 180.0;
            creator_orbit_distance_ = 26;
        }
        const auto now = std::chrono::steady_clock::now();
        if (creator_fly_last_ != std::chrono::steady_clock::time_point{}) {
            const double dt = std::chrono::duration<double>(now - creator_fly_last_).count();
            creator_fly(creator_orbit_target_, creator_orbit_yaw_,
                int(bool(creator_fly_keys_ & 1)) - int(bool(creator_fly_keys_ & 2)),
                int(bool(creator_fly_keys_ & 8)) - int(bool(creator_fly_keys_ & 4)),
                int(bool(creator_fly_keys_ & 16)) - int(bool(creator_fly_keys_ & 32)),
                (creator_fly_keys_ & 64) != 0, dt);
        }
        creator_fly_last_ = now;
        av::MapCamera camera;
        const auto yaw = creator_orbit_yaw_, pitch = creator_orbit_pitch_, dist = creator_orbit_distance_;
        camera.eye = {float(creator_orbit_target_[0] + std::sin(yaw) * std::cos(pitch) * dist),
            float(creator_orbit_target_[1] + std::sin(pitch) * dist),
            float(creator_orbit_target_[2] + std::cos(yaw) * std::cos(pitch) * dist)};
        camera.yaw = float(yaw);
        camera.pitch = float(-pitch);
        camera.fov_16_9 = float(2 * std::atan(std::tan(25.0 * std::numbers::pi / 180.0) * 16 / 9) * 180 / std::numbers::pi);
        std::vector<std::string> looks;
        std::vector<av::agents::Instance> agents;
        const auto& items = creator_.at("items");
        looks.reserve(items.size()); agents.reserve(items.size());
        for (const auto& item : items) {
            if (item.value("kind", std::string()) != "bot" || item.value("form", std::string()) == "dot") continue;
            looks.push_back(item.value("look", std::string("phoenix")));
            av::agents::Instance agent;
            agent.id = unsigned(agents.size() + 1);
            agent.position = {item.value("x", 0.f), item.value("y", 0.f), item.value("z", 0.f)};
            agent.yaw = creator_agent_yaw(item, creator_.at("start"));
            agent.crouch = item.value("crouch", false) ? 1.f : 0.f;
            agent.look = looks.back(); agent.motion = "stand"; agent.outline = false;
            agents.push_back(agent);
        }
        element->texture = creator_detail_scene_->render(renderer.context(),
            unsigned(std::max(1.f, stage->GetClientWidth())), unsigned(std::max(1.f, stage->GetClientHeight())), camera, agents);
        stage->SetClass("is-detailed", element->texture != nullptr);
    } catch (const std::exception& error) {
        stage->SetClass("is-detailed", false);
        creator_detail_scene_.reset(); creator_detail_place_.clear();
        creator_status_ = std::string("Detailed map unavailable: ") + error.what();
        set_text(document_, "creator-status", markup(creator_status_));
        document_->GetElementById("creator-status")->SetClass("is-hidden", false);
        creator_detailed_ = false;
    }
}

bool PlayerScreens::handle_creator_detailed_event(Rml::Event& event)
{
    if (!creator_detailed_ || !creator_detail_scene_) return false;
    auto* stage = document_->GetElementById("creator-map");
    if (!stage || !stage->IsClassSet("is-detailed")) return false;
    const auto id = event.GetId();
    if (id == Rml::EventId::Keydown || id == Rml::EventId::Keyup) {
        auto* focused = ui_.context().GetFocusElement();
        const bool typing = focused && (focused->GetTagName() == "input" ||
            focused->GetTagName() == "textarea" || focused->GetTagName() == "select");
        const auto key = static_cast<Rml::Input::KeyIdentifier>(event.GetParameter("key_identifier", 0));
        unsigned bit = 0;
        switch (key) {
        case Rml::Input::KI_W: bit = 1; break;
        case Rml::Input::KI_S: bit = 2; break;
        case Rml::Input::KI_A: bit = 4; break;
        case Rml::Input::KI_D: bit = 8; break;
        case Rml::Input::KI_SPACE: bit = 16; break;
        case Rml::Input::KI_LCONTROL: case Rml::Input::KI_RCONTROL: bit = 32; break;
        case Rml::Input::KI_LSHIFT: case Rml::Input::KI_RSHIFT: bit = 64; break;
        default: break;
        }
        const bool modified = event.GetParameter("alt_key", false) || event.GetParameter("meta_key", false);
        if (bit && (id == Rml::EventId::Keyup || (!typing && !modified))) {
            if (id == Rml::EventId::Keyup) creator_fly_keys_ &= ~bit;
            else creator_fly_keys_ |= bit;
            event.StopPropagation();
            return true;
        }
        if (typing) creator_fly_keys_ = 0;
        return false;
    }
    const float x = event.GetParameter("mouse_x", 0.f), y = event.GetParameter("mouse_y", 0.f);
    const auto offset = stage->GetAbsoluteOffset();
    const bool inside = x >= offset.x && y >= offset.y && x < offset.x + stage->GetClientWidth()
        && y < offset.y + stage->GetClientHeight();
    if (id == Rml::EventId::Mousedown && inside) {
        const int button = event.GetParameter("button", 0);
        creator_camera_drag_ = button == 0 && !event.GetParameter("shift_key", false) ? 0 : 1;
        creator_drag_x_ = x; creator_drag_y_ = y;
        creator_camera_travel_ = 0;
        return true;
    }
    if (id == Rml::EventId::Mouseup && creator_camera_drag_ >= 0) {
        creator_camera_drag_ = -1;
        return true;
    }
    if (id == Rml::EventId::Mousemove && creator_camera_drag_ >= 0) {
        const double dx = x - creator_drag_x_, dy = y - creator_drag_y_;
        creator_drag_x_ = x; creator_drag_y_ = y;
        creator_camera_travel_ += std::abs(dx) + std::abs(dy);
        // port: app/studio/view3d.js:851-872 @91eb5be.
        if (creator_camera_drag_ == 0) {
            creator_orbit_yaw_ -= dx * .006;
            creator_orbit_pitch_ = std::clamp(creator_orbit_pitch_ + dy * .006,
                8 * std::numbers::pi / 180, 88 * std::numbers::pi / 180);
        } else {
            const double forward = dy * creator_orbit_distance_ * .0015;
            const double right = -dx * creator_orbit_distance_ * .0015;
            creator_orbit_target_[0] += -std::sin(creator_orbit_yaw_) * forward + std::cos(creator_orbit_yaw_) * right;
            creator_orbit_target_[2] += -std::cos(creator_orbit_yaw_) * forward - std::sin(creator_orbit_yaw_) * right;
        }
        return true;
    }
    if (id == Rml::EventId::Mousescroll && inside) {
        const auto delta = event.GetParameter("wheel_delta_y", 0.f);
        creator_orbit_distance_ = std::clamp(creator_orbit_distance_ * std::exp(delta * .15), 3.0, 400.0);
        return true;
    }
    if (id == Rml::EventId::Click && inside && creator_camera_travel_ >= 4) {
        creator_camera_travel_ = 0;
        return true;
    }
    return false;
}

double PlayerScreens::creator_x() const
{
    return creator_cursor_x_;
}

double PlayerScreens::creator_z() const
{
    return creator_cursor_z_;
}

void PlayerScreens::creator_new()
{
    creator_ = av::sim::new_drill("range");
    creator_selected_ = -1;
    creator_cursor_x_ = 0;
    creator_cursor_y_ = 0;
    creator_cursor_top_ = false;
    creator_cursor_z_ = -2;
    creator_loaded_ = true;
    creator_place_loaded_.clear();
    creator_status_.clear();
}

void PlayerScreens::creator_load()
{
    const auto draft = creator_folder() / "draft.json";
    std::error_code error;
    if (std::filesystem::is_regular_file(draft, error)) {
        try {
            const auto saved = av::read_json(draft);
            creator_ = av::sim::is_creator_draft(saved)
                ? av::sim::import_creator_draft(saved)
                : saved;
            av::sim::normalize(creator_);
        } catch (const std::exception&) {
            creator_new();
            creator_status_ = "The draft could not be read; started a new drill.";
        }
    } else {
        creator_new();
    }
    creator_loaded_ = true;
    creator_selected_ = creator_.contains("items") && !creator_["items"].empty() ? 0 : -1;
    creator_map_ = {};
    creator_place_loaded_.clear();
}

void PlayerScreens::creator_save_draft()
{
    try {
        write_text(creator_folder() / "draft.json", av::sim::export_creator_draft(creator_).dump(1));
    } catch (const std::exception& error) {
        creator_status_ = std::string("Could not save the draft: ") + error.what();
    }
}

void PlayerScreens::creator_export()
{
    creator_export_ok_ = false;
    try {
        const auto exported = export_creator_scenario(av::FileLayers::upward(data_.parent_path()),
            creator_);
        const auto name = av::sim::export_file_name(creator_);
        const auto path = creator_folder() / name;
        write_text(path, exported.dump(1));
        menus_.refresh_creator_drills();
        creator_export_ok_ = true;
        creator_status_.clear();
    } catch (const std::exception& error) {
        creator_status_ = std::string("Export failed: ") + error.what();
    }
}

void PlayerScreens::creator_import()
{
    const auto file = pick_file(false);
    if (file.empty()) {
        return;
    }
    try {
        const auto contents = av::read_json(file);
        if (av::sim::is_creator_draft(contents)) {
            creator_ = av::sim::import_creator_draft(contents);
        } else {
            const auto drill = av::sim::load_drill(std::filesystem::path(file));
            creator_ = av::sim::import_drill(drill);
        }
        av::sim::normalize(creator_);
        creator_selected_ = creator_["items"].empty() ? -1 : 0;
        creator_place_loaded_.clear();
        creator_cursor_top_ = false;
        creator_status_.clear();
    } catch (const std::exception& error) {
        creator_status_ = std::string("Import failed: ") + error.what();
    }
}

void PlayerScreens::creator_import_run()
{
    const auto file = pick_file(false);
    if (file.empty()) {
        return;
    }
    try {
        const auto take = av::read_json(std::filesystem::path(file));
        av::sim::StudioDrill bot = av::sim::new_bot("copycat", {0, 0, 0});
        json track;
        if (take.contains("take")) {
            track = av::sim::track_from_take(take["take"], bot, {0, 0, 10});
        } else if (take.contains("ticks")) {
            track = av::sim::track_from_take(take, bot, {0, 0, 10});
        } else if (take.contains("track")) {
            track = take["track"];
        }
        if (track.is_null()) {
            creator_status_ = "That file has no movement take.";
            return;
        }
        const auto name = std::filesystem::path(file).stem().string();
        const auto destination = creator_folder() / "runs" / (name + ".json");
        write_text(destination, json{{"name", name}, {"track", track}}.dump(1));
        creator_status_.clear();
    } catch (const std::exception& error) {
        creator_status_ = std::string("Run import failed: ") + error.what();
    }
}

void PlayerScreens::creator_add_bot(std::string_view move)
{
    const av::sim::ScenePoint at{creator_cursor_x_, creator_cursor_y_, creator_cursor_z_};
    const auto bot = av::sim::new_bot(move, at);
    creator_["items"].push_back(bot);
    creator_remember_top();
    creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
    creator_status_.clear();
}

void PlayerScreens::creator_remember_top()
{
    if (!creator_cursor_top_) return;
    auto& tops = creator_["mapTops"];
    if (!tops.is_array()) tops = nlohmann::json::array();
    const auto found = std::ranges::any_of(tops, [&](const auto& top) {
        return top.is_array() && top.size() == 3 && top[0].is_number() && top[1].is_number() &&
            top[2].is_number() && std::abs(top[0].get<double>() - creator_cursor_x_) < .006 &&
            std::abs(top[1].get<double>() - creator_cursor_z_) < .006 &&
            std::abs(top[2].get<double>() - creator_cursor_y_) < .005;
    });
    if (!found) tops.push_back({creator_cursor_x_, creator_cursor_z_, creator_cursor_y_});
}

void PlayerScreens::creator_ensure_wave()
{
    if (!creator_.contains("round") || !creator_["round"].is_object()) {
        creator_["round"] = json::object();
    }
    auto& round = creator_["round"];
    round["order"] = "waves";
    if (!round.contains("waves") || !round["waves"].is_object()) {
        round["waves"] = json{{"first", 1}, {"pause", 2}, {"groupPause", 0.5},
            {"hp", true}, {"ammo", false}, {"repeat", false},
            {"waves", json::array({json{{"id", "wave-a"}, {"name", "Wave A"},
                {"groups", json::array({json{{"id", "group-a1"}, {"bots", json::array()}}})}}})}};
    }
}

std::array<double, 4> PlayerScreens::creator_world_bounds() const
{
    if (creator_map_.image) {
        return {creator_map_.x0, creator_map_.x1, creator_map_.z0, creator_map_.z1};
    }
    static const double sizes[]{24.0, 40.0, 70.0};
    std::size_t preset = 1;
    const auto range = creator_.value("rangeSize", std::string("medium"));
    if (range == "small") {
        preset = 0;
    } else if (range == "large") {
        preset = 2;
    }
    double half = sizes[preset] / 2.0;
    if (creator_.contains("arenaSize") && creator_["arenaSize"].is_number()) {
        half = creator_["arenaSize"].get<double>() / 2.0;
    }
    double x0 = -half;
    double x1 = half;
    double z0 = -half;
    double z1 = half;
    if (creator_.contains("arena") && creator_["arena"].is_object()) {
        const auto& arena = creator_["arena"];
        x0 = arena.value("x0", -half);
        x1 = arena.value("x1", half);
        z0 = arena.value("z0", -half);
        z1 = arena.value("z1", half);
    }
    // A little margin so the arena edge is visible and items at the edge are not
    // cut by the stage border.
    const double pad_x = (x1 - x0) * 0.12;
    const double pad_z = (z1 - z0) * 0.12;
    return {x0 - pad_x, x1 + pad_x, z0 - pad_z, z1 + pad_z};
}

void PlayerScreens::creator_project(double x, double z, double& left, double& top) const
{
    const auto bounds = creator_world_bounds();
    const double width = std::max(0.01, bounds[1] - bounds[0]);
    const double depth = std::max(0.01, bounds[3] - bounds[2]);
    const double u = (x - bounds[0]) / width;
    const double v = (z - bounds[2]) / depth;
    // Markers and the image share the fitted world-space rectangle.
    left = u * 100.0;
    top = v * 100.0;
}

void PlayerScreens::creator_unproject(double left, double top, double& x, double& z) const
{
    const auto bounds = creator_world_bounds();
    const double u = std::clamp(left / 100.0, 0.0, 1.0);
    const double v = std::clamp(top / 100.0, 0.0, 1.0);
    x = bounds[0] + u * (bounds[1] - bounds[0]);
    z = bounds[2] + v * (bounds[3] - bounds[2]);
}

std::string PlayerScreens::creator_view_markup()
{
    const auto& drill = creator_;
    const auto at = [&](double x, double z) {
        double left = 0;
        double top = 0;
        creator_project(x, z, left, top);
        return std::format("left: {:.4f}%; top: {:.4f}%", left, top);
    };
    std::string markup;
    if (!creator_map_.image) {
        // The arena floor and its wall line. The view is padded around it.
        const auto bounds = creator_world_bounds();
        double x0 = -(bounds[1] - bounds[0]) / 2.24;
        double x1 = -x0;
        double z0 = x0;
        double z1 = -x0;
        if (drill.contains("arena") && drill["arena"].is_object()) {
            const auto& arena = drill["arena"];
            x0 = arena.value("x0", x0);
            x1 = arena.value("x1", x1);
            z0 = arena.value("z0", z0);
            z1 = arena.value("z1", z1);
        }
        double left = 0, top = 0, right = 0, bottom = 0;
        creator_project(x0, z0, left, top);
        creator_project(x1, z1, right, bottom);
        markup += std::format(
            "<div class='creator-arena' style='left: {:.4f}%; top: {:.4f}%; "
            "width: {:.4f}%; height: {:.4f}%'></div>",
            left, top, right - left, bottom - top);
    }
    if (drill.contains("start") && drill["start"].is_object()) {
        const auto x = drill["start"].value("x", 0.0);
        const auto z = drill["start"].value("z", 0.0);
        markup += std::format(
            "<div class='creator-marker creator-start' style='{}' title='Your start'>S</div>",
            at(x, z));
    }
    if (drill.contains("items") && drill["items"].is_array()) {
        for (std::size_t i = 0; i < drill["items"].size(); ++i) {
            const auto& item = drill["items"][i];
            const double x = item.value("x", 0.0);
            const double z = item.value("z", 0.0);
            const bool selected = static_cast<int>(i) == creator_selected_;
            markup += std::format(
                "<div class='creator-marker {} {}' style='{}' action='creator-select' "
                "index='{}' title='{}'>{}</div>",
                class_for(item), selected ? "is-on" : "", at(x, z), i,
                PlayerScreens::markup(av::sim::item_name(drill, item)), letter_for(item));
            if (creator_detailed_ && item.contains("route") && item["route"].is_array()) {
                for (const auto& point : item["route"]) {
                    markup += std::format(
                        "<div class='creator-dotpoint' style='{}'></div>",
                        at(point.value("x", 0.0), point.value("z", 0.0)));
                }
            }
            if (item.value("kind", std::string()) == "bot"
                && item.value("move", std::string()) == "hunter"
                && (selected || creator_detailed_)) {
                // Port: app/studio/studio.js:2522-2541, 2831-2847 @91eb5be.
                const auto handle = [&](std::string_view field, int index, double x, double z,
                                        std::string_view label, std::string_view color) {
                    if (selected) {
                        markup += std::format(
                            "<div id='hunter-{}-{}' hunter-field='{}' hunter-index='{}' "
                            "class='creator-hunter-handle {}' style='{}' title='{}'></div>",
                            field, index, field, index, color, at(x, z), label);
                    } else {
                        const auto cls = field == "hunterStop" || field == "hunterDots"
                            ? "creator-dotpoint" : "creator-triggerpoint";
                        markup += std::format("<div class='{}' style='{}'></div>", cls, at(x, z));
                    }
                };
                if (av::sim::is_hunter2(item)) {
                    const auto points = [&](const char* field, std::string_view label,
                                            std::string_view color) {
                        const auto it = item.find(field);
                        if (it == item.end() || !it->is_array()) {
                            return;
                        }
                        for (std::size_t j = 0; j < it->size(); ++j) {
                            const auto& pt = (*it)[j];
                            if (pt.is_object() && pt.contains("x") && pt["x"].is_number()
                                && pt.contains("z") && pt["z"].is_number()) {
                                handle(field, static_cast<int>(j), pt["x"].get<double>(),
                                    pt["z"].get<double>(), label, color);
                            }
                        }
                    };
                    points("hunterVias", "Way in", "es-rank-gold");
                    points("hunterDots", "Peek spot", "es-red-line");
                } else if (const auto fight = item.find("hunterFight");
                           fight == item.end() || *fight != "rush") {
                    if (item.contains("hunterStop") && item["hunterStop"].is_object()) {
                        const auto& st = item["hunterStop"];
                        handle("hunterStop", 0, st.value("x", 0.0), st.value("z", 0.0),
                            "Stop spot", "es-red-line");
                    } else if (fight != item.end() && *fight == "peek") {
                        const auto [a, b] = av::sim::hunter_peek_segment(item, drill);
                        if (selected) {
                            markup += "<div id='hunter-line' hunter-field='hunterLine' "
                                      "class='creator-hunter-line' title='Peek line'>"
                                      "<div class='creator-hunter-line-stroke es-red-line'></div></div>";
                        }
                        handle("hunterLine", 0, a.x, a.z, "Peek line start", "es-red-line");
                        handle("hunterLine", 1, b.x, b.z, "Peek line end", "es-red-line");
                    }
                }
            }
            if (creator_detailed_ && item.contains("trigger") && item["trigger"].is_object()) {
                const auto& trigger = item["trigger"];
                if (trigger.contains("a") && trigger.contains("b")) {
                    markup += std::format("<div class='creator-triggerpoint' style='{}'></div>",
                        at(trigger["a"].value("x", 0.0), trigger["a"].value("z", 0.0)));
                    markup += std::format("<div class='creator-triggerpoint' style='{}'></div>",
                        at(trigger["b"].value("x", 0.0), trigger["b"].value("z", 0.0)));
                }
            }
        }
    }
    markup += std::format("<div class='creator-cursor' style='{}'></div>",
        at(creator_cursor_x_, creator_cursor_z_));
    return markup;
}

std::string PlayerScreens::creator_items_markup()
{
    std::string markup;
    if (!creator_.contains("items") || creator_["items"].empty()) {
        return "<span class='es-muted'>No bots yet. Click the map, then Add a bot.</span>";
    }
    for (std::size_t i = 0; i < creator_["items"].size(); ++i) {
        const auto& item = creator_["items"][i];
        const bool selected = static_cast<int>(i) == creator_selected_;
        markup += std::format(
            "<div class='creator-item {}'>"
            "<span class='creator-item-kind'>{}</span>"
            "<button class='creator-item-name' action='creator-select' index='{}'>{}</button>"
            "<button action='creator-delete' index='{}' class='es-control'>x</button>"
            "</div>",
            selected ? "is-on" : "", item.value("kind", std::string()), i,
            PlayerScreens::markup(av::sim::item_name(creator_, item)), i);
    }
    return markup;
}

std::string PlayerScreens::creator_props_markup()
{
    std::string markup;
    const auto& drill = creator_;
    const auto& round = drill.contains("round") ? drill["round"] : json::object();
    const auto goal = round.value("goal", std::string("score"));
    const auto order = round.value("order", std::string("together"));
    markup += std::format(
        "<h2 class='creator-heading'>Round</h2>"
        "<div class='creator-prop-actions'>"
        "<button action='creator-goal-score' class='es-control {}'>Score</button>"
        "<button action='creator-goal-track' class='es-control {}'>Track</button>"
        "<button action='creator-goal-clear' class='es-control {}'>Clear</button>"
        "</div>"
        "<div class='creator-prop-actions'>"
        "<button action='creator-order-together' class='es-control {}'>All at once</button>"
        "<button action='creator-order-random' class='es-control {}'>One by one</button>"
        "<button action='creator-order-waves' class='es-control {}'>Waves</button>"
        "</div>",
        goal == "score" ? "es-red-wash" : "", goal == "track" ? "es-red-wash" : "",
        goal == "clear" ? "es-red-wash" : "", order == "together" ? "es-red-wash" : "",
        order == "random" || order == "inOrder" ? "es-red-wash" : "",
        order == "waves" ? "es-red-wash" : "");
    const auto weapon = round.value("weapon", std::string("vandal"));
    // Upstream app/studio/drill.js:21-26 (WEAPONS) @ 91eb5be.
    static constexpr std::pair<const char*, const char*> creator_weapons[]{
        {"classic", "Classic"}, {"shorty", "Shorty"}, {"frenzy", "Frenzy"},
        {"ghost", "Ghost"}, {"bandit", "Bandit"}, {"sheriff", "Sheriff"},
        {"headhunter", "Headhunter"}, {"stinger", "Stinger"}, {"spectre", "Spectre"},
        {"bucky", "Bucky"}, {"judge", "Judge"}, {"bulldog", "Bulldog"},
        {"guardian", "Guardian"}, {"warden", "Warden"}, {"phantom", "Phantom"},
        {"vandal", "Vandal"}, {"marshal", "Marshal"}, {"outlaw", "Outlaw"},
        {"operator", "Operator"}, {"tourdeforce", "Tour de Force"}, {"ares", "Ares"},
        {"odin", "Odin"},
    };
    std::string weapon_options;
    bool known_weapon = false;
    for (const auto& [id, label] : creator_weapons) {
        const bool selected = weapon == id;
        known_weapon |= selected;
        weapon_options += std::format("<option value='{}'{}>{}</option>", id,
            selected ? " selected='selected'" : "", label);
    }
    if (!known_weapon && !weapon.empty()) {
        weapon_options += std::format("<option value='{}' selected='selected'>{}</option>",
            PlayerScreens::markup(weapon), PlayerScreens::markup(weapon));
    }
    markup += std::format(
        "<div class='creator-field'><label>Time (s)</label>"
        "<input class='text' type='text' field='creator:time' value='{}'/></div>"
        "<div class='creator-field'><label>Weapon</label>"
        "<select class='es-control' id='creator-weapon'>{}</select></div>"
        "<div class='creator-field'><label>Pause (s)</label>"
        "<input class='text' type='text' field='creator:gap' value='{}'/></div>"
        "<div class='creator-field'><label>At once</label>"
        "<input class='text' type='text' field='creator:atOnce' value='{}'/></div>",
        number_text(round.value("time", 60.0)), weapon_options,
        number_text(round.value("gap", 1.0)), static_cast<int>(round.value("atOnce", 1.0)));
    const bool heal_on = round.value("heal", false);
    const bool shield_on = round.contains("shield") && round["shield"].is_boolean()
        ? round["shield"].get<bool>()
        : heal_on;
    markup += std::format(
        "<div class='creator-prop-actions'>"
        "<button action='creator-round-heal' class='es-control {}'>Refill HP when I kill a bot</button>"
        "<button action='creator-round-shield' class='es-control {}'>Refill shield when I kill a bot</button>"
        "</div>",
        heal_on ? "es-red-wash" : "", shield_on ? "es-red-wash" : "");
    if (heal_on) {
        markup += std::format(
            "<div class='creator-field'><label>HP per kill</label>"
            "<input class='text' type='text' field='creator:healHp' value='{}'/></div>",
            number_text(round.value("healHp", 100.0)));
    }
    if (shield_on) {
        markup += std::format(
            "<div class='creator-field'><label>Shield per kill</label>"
            "<input class='text' type='text' field='creator:shieldAmt' value='{}'/></div>",
            number_text(round.value("shieldAmt", 50.0)));
    }
    if (order == "waves") {
        markup += "<div class='creator-prop-actions'>"
                  "<button action='creator-wave-add' class='es-control'>Add to wave A</button>"
                  "<button action='creator-wave-new' class='es-control'>New wave</button>"
                  "<button action='creator-wave-clear' class='es-control'>Clear waves</button>"
                  "</div>";
    }
    if (!drill.contains("items") || creator_selected_ < 0
        || static_cast<std::size_t>(creator_selected_) >= drill["items"].size()) {
        markup += "<p class='es-muted'>Select an item to edit it.</p>";
        return markup;
    }
    const auto& item = drill["items"][creator_selected_];
    markup += std::format("<h2 class='creator-heading'>{}</h2>",
        PlayerScreens::markup(av::sim::item_name(drill, item)));
    const auto field = [&](const char* label, const char* key, double value) {
        return std::format(
            "<div class='creator-field'><label>{}</label>"
            "<input class='text' type='text' field='creator:{}' value='{}'/></div>",
            label, key, number_text(value));
    };
    markup += field("X", "x", item.value("x", 0.0));
    markup += field("Z", "z", item.value("z", 0.0));
    markup += field("Y", "y", item.value("y", 0.0));
    if (item.contains("turn")) {
        markup += field("Turn", "turn", item.value("turn", 0.0));
    }
    if (item.value("kind", std::string()) == "block") {
        markup += field("Width", "w", item.value("w", 2.0));
        markup += field("Depth", "d", item.value("d", 2.0));
        markup += field("Height", "h", item.value("h", 1.2));
    } else if (item.value("kind", std::string()) == "wall") {
        markup += field("Length", "length", item.value("length", 4.0));
        markup += field("Height", "height", item.value("height", 2.0));
    } else if (item.value("kind", std::string()) == "targets") {
        markup += field("Width", "width", item.value("width", 6.0));
        markup += field("Height", "height", item.value("height", 2.5));
        markup += field("Count", "count", item.value("count", 1.0));
    } else if (item.value("kind", std::string()) == "bot") {
        if (av::sim::is_dot(item)) {
            markup += field("HP", "dotHp", item.value("dotHp", 1.0));
            markup += field("Leaves after", "leaveAfter", item.value("leaveAfter", 0.0));
            markup += field("Width", "width", item.value("width", 2.0));
            markup +=
                "<div class='creator-prop-actions'>"
                "<button action='creator-move-here' class='es-control'>Move to cursor</button>"
                "<button action='creator-trigger' class='es-control'>Trigger line</button>"
                "</div>";
        } else {
            markup += field("HP", "hp", item.value("hp", 150.0));
            markup += field("Comes back", "backAfter", item.value("backAfter", 1.5));
            markup += field("Leaves after", "leaveAfter", item.value("leaveAfter", 0.0));
            if (item.value("move", std::string()) == "mirror") {
                const bool flip = item.value("mirrorSide", std::string("same")) == "flip";
                const bool away = item.value("mirrorDepth", std::string("toward")) == "away";
                markup += std::format(
                    "<div class='creator-field'><label>Left and right</label></div>"
                    "<div class='creator-prop-actions'>"
                    "<button action='creator-mirror-side' side='same' class='es-control {}'>Same as you</button>"
                    "<button action='creator-mirror-side' side='flip' class='es-control {}'>Flipped</button>"
                    "</div>"
                    "<div class='creator-field'><label>Forward and back</label></div>"
                    "<div class='creator-prop-actions'>"
                    "<button action='creator-mirror-depth' depth='toward' class='es-control {}'>Comes to you</button>"
                    "<button action='creator-mirror-depth' depth='away' class='es-control {}'>Backs off</button>"
                    "</div>",
                    flip ? "" : "es-red-wash", flip ? "es-red-wash" : "",
                    away ? "" : "es-red-wash", away ? "es-red-wash" : "");
                markup += field("Delay", "mirrorDelay", item.value("mirrorDelay", 0.0));
                markup += field("Distance", "mirrorReach", item.value("mirrorReach", 1.0));
            } else if (item.value("move", std::string()) == "hunter") {
                if (av::sim::is_hunter2(item)) {
                    const auto contains_val = [&](const char* k, std::string_view v) {
                        if (!item.contains(k) || !item[k].is_array()) {
                            return false;
                        }
                        for (const auto& entry : item[k]) {
                            if (entry.is_string() && entry.get<std::string>() == v) {
                                return true;
                            }
                        }
                        return false;
                    };
                    const std::size_t dot_count = item.contains("hunterDots")
                            && item["hunterDots"].is_array()
                        ? item["hunterDots"].size()
                        : 0;
                    const std::size_t via_count = item.contains("hunterVias")
                            && item["hunterVias"].is_array()
                        ? item["hunterVias"].size()
                        : 0;
                    markup += "<div class='creator-field'><label>Peek spots</label></div>"
                              "<div class='creator-prop-actions'>";
                    if (dot_count < 4) {
                        markup += "<button action='creator-hunter2-add-dot' class='es-control'>Add a spot</button>";
                    }
                    if (dot_count > 0) {
                        markup += "<button action='creator-hunter2-rem-dot' class='es-control'>Remove last</button>";
                    }
                    markup += "</div><div class='creator-field'><label>Ways in</label></div>"
                              "<div class='creator-prop-actions'>";
                    if (via_count < 3) {
                        markup += "<button action='creator-hunter2-add-via' class='es-control'>Add a way in</button>";
                    }
                    if (via_count > 0) {
                        markup += "<button action='creator-hunter2-rem-via' class='es-control'>Remove last</button>";
                    }
                    markup += "</div>";
                    auto multi_row = [&](const char* label, const char* key,
                                         std::initializer_list<std::pair<const char*, const char*>> opts) {
                        markup += std::format("<div class='creator-field'><label>{}</label></div>"
                                              "<div class='creator-prop-actions'>",
                            label);
                        for (const auto& [val, text] : opts) {
                            markup += std::format(
                                "<button action='creator-hunter2-toggle' field='{}' val='{}' "
                                "class='es-control {}'>{}</button>",
                                key, val, contains_val(key, val) ? "es-red-wash" : "", text);
                        }
                        markup += "</div>";
                    };
                    multi_row("Peek moves", "hunterMoves",
                        {{"wide", "Wide swing"}, {"jiggle", "Jiggle first"}, {"delay", "Waits first"},
                            {"crouch", "Crouch peek"}, {"jump", "Jump peek"}, {"hold", "Just holds"}});
                    multi_row("After it peeks", "hunterAfter",
                        {{"hold", "Holds the angle"}, {"repeek", "Falls back, re-peeks"},
                            {"push", "Pushes you"}});
                    multi_row("While it shoots", "hunterFights",
                        {{"stand", "Stand"}, {"ad", "A-D"}, {"crouch", "Crouch"}, {"jump", "Jump"}});
                    markup += field("Randomness", "hunterChaos", item.value("hunterChaos", 50.0));
                } else {
                    markup += "<div class='creator-prop-actions'>"
                              "<button action='creator-hunter-to-v2' class='es-control es-red-wash'>"
                              "Switch to the new Hunter</button></div>";
                    const auto fit = item.find("hunterFight");
                    const bool fight_false = fit != item.end() && fit->is_boolean()
                        && !fit->get<bool>();
                    const std::string fight_str = fit != item.end() && fit->is_string()
                        ? fit->get<std::string>()
                        : std::string{};
                    const std::string fight_mode = fight_str == "peek" ? "peek"
                        : fight_str == "rush"                        ? "rush"
                        : fight_false                                ? "still"
                                                                     : "ad";
                    markup += "<div class='creator-field'><label>When it gets to you</label></div>"
                              "<div class='creator-prop-actions'>";
                    for (const auto& [val, label] :
                        std::initializer_list<std::pair<const char*, const char*>>{
                            {"peek", "Wide peek once"}, {"ad", "Swing + A-D"},
                            {"still", "Stand still"}, {"rush", "Run in"}}) {
                        markup += std::format(
                            "<button action='creator-hunter-fight' mode='{}' class='es-control {}'>{}</button>",
                            val, fight_mode == val ? "es-red-wash" : "", label);
                    }
                    markup += "</div>";
                    if (fight_mode == "peek") {
                        const auto j2 = item.value("hunterJiggle2", std::string("none"));
                        markup += "<div class='creator-field'><label>Before the wide peek</label></div>"
                                  "<div class='creator-prop-actions'>";
                        for (const auto& [val, label] :
                            std::initializer_list<std::pair<const char*, const char*>>{
                                {"none", "Wide only"}, {"jiggle", "Jiggle first"}, {"random", "Random"}}) {
                            markup += std::format(
                                "<button action='creator-hunter-jiggle2' val='{}' class='es-control {}'>{}</button>",
                                val, j2 == val ? "es-red-wash" : "", label);
                        }
                        markup += "</div>";
                    }
                    if (fight_mode != "rush") {
                        const bool has_stop = item.contains("hunterStop") && item["hunterStop"].is_object();
                        markup += std::format(
                            "<div class='creator-field'><label>Where it stops</label></div>"
                            "<div class='creator-prop-actions'>"
                            "<button action='creator-hunter-stop-mode' val='sees' class='es-control {}'>When it sees you</button>"
                            "<button action='creator-hunter-stop-mode' val='spot' class='es-control {}'>At a spot I pick</button>"
                            "</div>",
                            has_stop ? "" : "es-red-wash", has_stop ? "es-red-wash" : "");
                        const auto pose = item.value("hunterPose", std::string("stand"));
                        markup += "<div class='creator-field'><label>While it fights</label></div>"
                                  "<div class='creator-prop-actions'>";
                        for (const auto& [val, label] :
                            std::initializer_list<std::pair<const char*, const char*>>{
                                {"stand", "Stand"}, {"crouch", "Crouch"}, {"jump", "Jump"},
                                {"random", "Random"}}) {
                            markup += std::format(
                                "<button action='creator-hunter-pose' val='{}' class='es-control {}'>{}</button>",
                                val, pose == val ? "es-red-wash" : "", label);
                        }
                        markup += "</div>";
                        if (fight_mode == "peek" && !has_stop) {
                            markup += field("Peek line", "hunterPeek", item.value("hunterPeek", 5.0));
                            markup += "<div class='creator-prop-actions'>"
                                      "<button action='creator-hunter-reset-line' class='es-control'>Reset line</button>"
                                      "</div>";
                        } else if (fight_mode != "peek") {
                            markup += field(fight_mode == "ad" ? "Fights when it sees you within"
                                                               : "Stops when it sees you within",
                                "hunterHold", item.value("hunterHold", 10.0));
                            if (fight_mode == "ad" || fight_mode == "still") {
                                markup += field("Jiggle m", "hunterJiggle", item.value("hunterJiggle", 0.0));
                            }
                        }
                    }
                }
            } else {
                markup += field("Wait", "wait", item.value("wait", 1.2));
                markup += field("Width", "width", item.value("width", 3.0));
            }
            markup += "<div class='creator-field'><label>Crosshair sensor</label></div>"
                      "<div class='creator-prop-actions'>";
            const bool ct_on = item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()
                && !item["crosshairTrigger"].value("target", std::string()).empty();
            std::string ct_label = "Off";
            if (ct_on) {
                const auto tid = item["crosshairTrigger"].value("target", std::string());
                ct_label = tid;
                for (const auto& other : drill["items"]) {
                    if (other.value("id", std::string()) == tid) {
                        ct_label = av::sim::item_name(drill, other);
                        break;
                    }
                }
            }
            markup += std::format(
                "<button action='creator-ct-target' class='es-control {}'>Watch: {}</button>",
                ct_on ? "" : "es-red-wash", PlayerScreens::markup(ct_label));
            if (ct_on) {
                markup += "<button action='creator-ct-clear' class='es-control es-red-wash'>Clear</button>";
            }
            markup += "</div>";
            if (ct_on) {
                const auto& ct = item["crosshairTrigger"];
                const auto mode = ct.value("mode", std::string("hold"));
                const auto zone = ct.value("zone", std::string("any"));
                const bool sight = ct.value("requireSight", true);
                const bool repeat = ct.value("repeatable", true);
                const bool reset = ct.value("resetOnLeave", true);
                const bool hold_shoot = ct.value("holdShooter", false);
                markup += std::format(
                    "<div class='creator-prop-actions'>"
                    "<button action='creator-ct-mode' mode='hold' class='es-control {}'>Hold &amp; swing</button>"
                    "<button action='creator-ct-mode' mode='spawn' class='es-control {}'>Spawn on aim</button>"
                    "</div>"
                    "<div class='creator-prop-actions'>"
                    "<button action='creator-ct-zone' zone='any' class='es-control {}'>Any</button>"
                    "<button action='creator-ct-zone' zone='head' class='es-control {}'>Head</button>"
                    "<button action='creator-ct-zone' zone='body' class='es-control {}'>Body</button>"
                    "</div>",
                    mode == "hold" ? "" : "es-red-wash", mode == "spawn" ? "" : "es-red-wash",
                    zone == "any" ? "" : "es-red-wash", zone == "head" ? "" : "es-red-wash",
                    zone == "body" ? "" : "es-red-wash");
                markup += field("Cone (deg)", "ct-cone", ct.value("coneDeg", 0.0));
                markup += field("Dwell (s)", "ct-dwell", ct.value("dwell", 0.0));
                markup += field("Delay (s)", "ct-delay", ct.value("delay", 0.0));
                markup += std::format(
                    "<div class='creator-prop-actions'>"
                    "<button action='creator-ct-sight' class='es-control {}'>Sight req.</button>"
                    "<button action='creator-ct-repeat' class='es-control {}'>Repeatable</button>"
                    "<button action='creator-ct-reset' class='es-control {}'>Reset leave</button>"
                    "{}"
                    "</div>",
                    sight ? "" : "es-red-wash",
                    repeat ? "" : "es-red-wash",
                    reset ? "" : "es-red-wash",
                    mode == "hold"
                        ? std::format("<button action='creator-ct-shoot' class='es-control {}'>Hold shoot</button>",
                              hold_shoot ? "" : "es-red-wash")
                        : std::string{});
            }
            markup += std::format(
                "<div class='creator-prop-actions'>"
                "<button action='creator-move-here' class='es-control'>Move to cursor</button>"
                "<button action='creator-trigger' class='es-control'>Trigger line</button>"
                "<button action='creator-run-import' class='es-control'>Import run</button>"
                "</div>");
        }
    } else if (item.value("kind", std::string()) == "smoke") {
        const auto agent = item.value("agent", std::string("omen"));
        markup += std::format(
            "<div class='creator-field'><label>Smoke</label><div class='creator-row'>"
            "<button action='creator-smoke-omen' class='es-control{}'>Omen</button>"
            "<button action='creator-smoke-cypher' class='es-control{}'>Cypher</button>"
            "</div></div>",
            agent == "omen" ? " is-active" : "", agent == "cypher" ? " is-active" : "");
        markup += field("Height", "height", item.value("height", 0.0));
        markup += field("Life", "life", item.value("life", 0.0));
    }
    markup += std::format(
        "<div class='creator-field'><label>Start X</label>"
        "<input class='text' type='text' field='creator:start-x' value='{}'/></div>"
        "<div class='creator-field'><label>Start Z</label>"
        "<input class='text' type='text' field='creator:start-z' value='{}'/></div>",
        number_text(drill["start"].value("x", 0.0)), number_text(drill["start"].value("z", 0.0)));
    return markup;
}

void PlayerScreens::update_creator()
{
    if (!creator_loaded_) {
        creator_load();
    }
    if (!document_) {
        return;
    }
    const auto place = creator_.value("place", std::string("range"));
    if (place != creator_place_loaded_) {
        creator_map_ = load_creator_map(data_, place);
        creator_place_loaded_ = place;
    }
    if (auto* image = document_->GetElementById("creator-map-img")) {
        if (creator_map_.image) {
            image->SetAttribute("src", creator_map_.source);
            image->SetClass("is-hidden", false);
        } else {
            image->SetClass("is-hidden", true);
        }
    }
    if (auto* map = document_->GetElementById("creator-map")) {
        map->SetClass("is-detailed", creator_detailed_);
    }
    // Name and note inputs are only written when the document is first shown or
    // the value changed, so typing is not interrupted.
    if (auto* name = document_->GetElementById("creator-name")) {
        if (name->GetAttribute<Rml::String>("value", {}) != creator_.value("name", std::string())) {
            name->SetAttribute("value", creator_.value("name", std::string()));
        }
    }
    if (auto* note = document_->GetElementById("creator-note")) {
        if (note->GetAttribute<Rml::String>("value", {}) != creator_.value("note", std::string())) {
            note->SetAttribute("value", creator_.value("note", std::string()));
        }
    }
    std::string maps;
    const auto place_now = creator_.value("place", std::string("range"));
    const bool boxyard_on =
        place_now == "range" && creator_.value("floorSurface", std::string()) == "crates";
    maps += std::format("<button action='creator-place' map-id='range' class='es-control {}'>Range</button>",
        place_now == "range" && !boxyard_on ? "es-red-wash" : "");
    for (const auto map_id : av::sim::upstream_map_ids()) {
        maps += std::format(
            "<button action='creator-place' map-id='{}' class='es-control {}'>{}</button>",
            map_id, place_now == map_id ? "es-red-wash" : "",
            PlayerScreens::markup(menus_.map_name(std::string(map_id))));
        if (map_id == "aimrush2") {
            maps += std::format(
                "<button action='creator-place' map-id='boxyard' class='es-control {}'>Boxyard</button>",
                boxyard_on ? "es-red-wash" : "");
        }
    }
    set_text(document_, "creator-maps", maps);

    std::string adds;
    for (const auto& [action, label] : std::vector<std::pair<const char*, const char*>>{
             {"holder", "Holder"}, {"strafe", "Strafer"}, {"peek", "Peeker"},
             {"cross", "Runner"}, {"patrol", "Rusher"}, {"copycat", "Copycat"},
             {"mirror", "Mirror"}, {"hunter", "Hunter"}}) {
        adds += std::format("<button action='creator-add-bot' move='{}' class='es-control'>{}</button>",
            action, label);
    }
    adds += "<button action='creator-add-dot' class='es-control'>Dot</button>";
    adds += "<button action='creator-add-wall' class='es-control'>Wall</button>";
    adds += "<button action='creator-add-targets' class='es-control'>Targets</button>";
    adds += "<button action='creator-add-smoke' class='es-control'>Smoke</button>";
    for (const auto& [shape, label] : std::vector<std::pair<const char*, const char*>>{
             {"box", "Box"}, {"floor", "Floor"}, {"ramp", "Ramp"}, {"stairs", "Stairs"},
             {"window", "Window"}, {"door", "Door"}, {"pillar", "Pillar"}, {"room", "Room"}}) {
        adds += std::format(
            "<button action='creator-add-block' shape='{}' class='es-control'>{}</button>", shape,
            label);
    }
    set_text(document_, "creator-adds", adds);
    set_text(document_, "creator-items", creator_items_markup());
    set_text(document_, "creator-props", creator_props_markup());
    set_text(document_, "creator-markers", creator_view_markup());

    std::string runs;
    std::error_code error;
    const auto runs_dir = creator_folder() / "runs";
    std::vector<std::filesystem::path> run_files;
    for (const auto& entry : std::filesystem::directory_iterator(runs_dir, error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            run_files.push_back(entry.path());
        }
    }
    std::sort(run_files.begin(), run_files.end());
    for (std::size_t i = 0; i < run_files.size(); ++i) {
        runs += std::format(
            "<button action='creator-run-apply' index='{}' class='creator-run es-control'>{}</button>",
            i, PlayerScreens::markup(run_files[i].stem().string()));
    }
    if (runs.empty()) {
        runs = "<span class='es-muted'>No runs yet. Import a take JSON.</span>";
    }
    set_text(document_, "creator-runs", runs);
    set_text(document_, "creator-status", PlayerScreens::markup(creator_status_));
    if (auto* status = document_->GetElementById("creator-status")) {
        status->SetClass("is-hidden", creator_status_.empty());
    }
}

void PlayerScreens::layout_creator_map()
{
    auto* stage = document_->GetElementById("creator-map");
    if (!stage) return;
    const auto bounds = creator_world_bounds();
    const auto rect = creator_map_fit(stage->GetClientWidth(), stage->GetClientHeight(),
        bounds[1] - bounds[0], bounds[3] - bounds[2]);
    for (const auto* id : {"creator-map-img", "creator-markers"}) {
        if (auto* element = document_->GetElementById(id)) {
            element->SetProperty("left", std::format("{:.3f}px", rect[0]));
            element->SetProperty("top", std::format("{:.3f}px", rect[1]));
            element->SetProperty("width", std::format("{:.3f}px", rect[2]));
            element->SetProperty("height", std::format("{:.3f}px", rect[3]));
        }
    }
}

bool PlayerScreens::creator_pointer(Rml::Event& event, double& x, double& z) const
{
    auto* canvas = document_ ? document_->GetElementById("creator-markers") : nullptr;
    if (!canvas || canvas->GetClientWidth() <= 0 || canvas->GetClientHeight() <= 0) {
        return false;
    }
    const auto offset = canvas->GetAbsoluteOffset();
    const double u = (event.GetParameter("mouse_x", 0.0f) - offset.x) / canvas->GetClientWidth();
    const double v = (event.GetParameter("mouse_y", 0.0f) - offset.y) / canvas->GetClientHeight();
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    creator_unproject(u * 100.0, v * 100.0, x, z);
    return true;
}

void PlayerScreens::handle_creator_map(Rml::Event& event)
{
    if (creator_detailed_ && creator_detail_scene_) {
        auto* stage = document_->GetElementById("creator-map");
        if (!stage || !stage->IsClassSet("is-detailed")) return;
        const auto offset = stage->GetAbsoluteOffset();
        const float x = event.GetParameter("mouse_x", 0.f) - offset.x;
        const float y = event.GetParameter("mouse_y", 0.f) - offset.y;
        if (x < 0 || y < 0) return;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        // The rendering context is the immediate context belonging to this scene's device.
        // Obtained from the active renderer through the texture's owning device.
        auto* element = dynamic_cast<CreatorDetailElement*>(document_->GetElementById("creator-detail"));
        if (!element || !element->texture) return;
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        element->texture->GetDevice(&device);
        device->GetImmediateContext(&context);
        bool placed = false;
        if (const auto point = creator_detail_scene_->pick(context.Get(), unsigned(x), unsigned(y))) {
            const auto standing = creator_stand_on(*point, creator_detail_levels_,
                event.GetParameter("alt_key", false), [&](const auto& at) {
                    return creator_detail_scene_->visible(context.Get(), at);
                });
            if (standing) {
                creator_cursor_x_ = (*standing)[0]; creator_cursor_y_ = (*standing)[1]; creator_cursor_z_ = (*standing)[2];
                creator_cursor_top_ = point->normal[1] >= .5f;
                creator_status_.clear(); placed = true; update_ = true;
            }
        }
        if (!placed) {
            creator_status_ = "Nothing to stand on there.";
            update_ = true;
        }
        return;
    }
    if (creator_pointer(event, creator_cursor_x_, creator_cursor_z_)) {
        creator_cursor_y_ = 0;
        creator_cursor_top_ = false;
        update_ = true;
    }
}

void PlayerScreens::position_creator_hunter_line()
{
    auto* line = document_->GetElementById("hunter-line");
    if (!line) {
        return;
    }
    const auto endpoints = av::sim::hunter_peek_segment(creator_["items"][creator_selected_], creator_);
    auto* canvas = line->GetParentNode();
    double left, top, right, bottom;
    creator_project(endpoints[0].x, endpoints[0].z, left, top);
    creator_project(endpoints[1].x, endpoints[1].z, right, bottom);
    const double dx = (right - left) * canvas->GetClientWidth() / 100;
    const double dy = (bottom - top) * canvas->GetClientHeight() / 100;
    line->SetProperty("left", std::format("{:.4f}%", left));
    line->SetProperty("top", std::format("{:.4f}%", top));
    line->SetProperty("width", std::format("{:.2f}px", std::hypot(dx, dy)));
    line->SetProperty("transform", std::format("rotate({:.6f}rad)", std::atan2(dy, dx)));
}

void PlayerScreens::handle_creator_hunter_drag(Rml::Event& event)
{
    auto* handle = event.GetTargetElement();
    if (!handle) {
        return;
    }
    const auto field = handle->GetAttribute<Rml::String>("hunter-field", {});
    if (field.empty() || creator_selected_ < 0
        || static_cast<std::size_t>(creator_selected_) >= creator_["items"].size()) {
        return;
    }
    if (event.GetId() == Rml::EventId::Dragend) {
        creator_hunter_dragging_ = false;
        update_ = true;
        return;
    }
    double x, z;
    if (!creator_pointer(event, x, z)) {
        return;
    }
    auto& item = creator_["items"][creator_selected_];
    if (event.GetId() == Rml::EventId::Dragstart) {
        creator_hunter_dragging_ = true;
        creator_hunter_drag_from_ = {x, z};
        if (field == "hunterLine") {
            creator_hunter_drag_line_ = av::sim::hunter_peek_segment(item, creator_);
        }
        return;
    }
    if (!creator_hunter_dragging_) {
        return;
    }
    const bool free = event.GetParameter("alt_key", 0) != 0;
    const auto snap = [free](double value) {
        return free ? value : std::floor(value * 10 + 0.5) / 10;
    };
    const auto position = [&](Rml::Element* marker, const json& point) {
        if (!marker) {
            return;
        }
        double left, top;
        creator_project(point["x"].get<double>(), point["z"].get<double>(), left, top);
        marker->SetProperty("left", std::format("{:.4f}%", left));
        marker->SetProperty("top", std::format("{:.4f}%", top));
    };
    const int index = handle->GetAttribute<int>("hunter-index", -1);
    const auto point = json{{"x", snap(x)}, {"z", snap(z)}};
    if (field == "hunterLine") {
        auto& line = item[field];
        for (int i = 0; i < 2; ++i) {
            const auto& from = creator_hunter_drag_line_[i];
            const auto end = i == 0 ? "a" : "b";
            if (index < 0) {
                line[end] = {{"x", snap(from.x + x - creator_hunter_drag_from_.x)},
                             {"z", snap(from.z + z - creator_hunter_drag_from_.z)}};
            } else {
                line[end] = index == i ? point : json{{"x", from.x}, {"z", from.z}};
            }
            position(document_->GetElementById(std::format("hunter-hunterLine-{}", i)), line[end]);
        }
    } else {
        if (field == "hunterStop") {
            item[field] = point;
        } else {
            item[field][index] = point;
        }
        position(handle, point);
    }
}

bool PlayerScreens::handle_creator_field(const std::string& field, const std::string& raw)
{
    const auto key = field.substr(std::string("creator:").size());
    if (key == "name") {
        creator_["name"] = raw;
        return true;
    }
    if (key == "note") {
        creator_["note"] = raw;
        return true;
    }
    if (key == "weapon") {
        creator_["round"]["weapon"] = raw;
        return true;
    }
    double value = 0;
    if (!parse_number(raw, value)) {
        return false;
    }
    if (key == "time") {
        creator_["round"]["time"] = value;
        return true;
    }
    if (key == "gap") {
        creator_["round"]["gap"] = value;
        return true;
    }
    if (key == "atOnce") {
        creator_["round"]["atOnce"] = std::max(1.0, std::round(value));
        return true;
    }
    if (key == "healHp") {
        creator_["round"]["healHp"] = std::clamp(std::round(value), 10.0, 100.0);
        return true;
    }
    if (key == "shieldAmt") {
        if (!creator_["round"].contains("shield") || !creator_["round"]["shield"].is_boolean()) {
            creator_["round"]["shield"] = creator_["round"].value("heal", false);
        }
        creator_["round"]["shieldAmt"] = std::clamp(std::round(value), 5.0, 50.0);
        return true;
    }
    if (key == "start-x") {
        creator_["start"]["x"] = value;
        return true;
    }
    if (key == "start-z") {
        creator_["start"]["z"] = value;
        return true;
    }
    if (creator_selected_ < 0 || !creator_.contains("items")
        || static_cast<std::size_t>(creator_selected_) >= creator_["items"].size()) {
        return false;
    }
    auto& item = creator_["items"][creator_selected_];
    if (key == "hp" || key == "dotHp") {
        item[key] = std::clamp(std::round(value), 1.0, 1000.0);
    } else if (key == "leaveAfter") {
        item[key] = std::clamp(value, 0.0, 30.0);
    } else if (key == "mirrorDelay") {
        item[key] = std::clamp(value, 0.0, 1.0);
    } else if (key == "mirrorReach") {
        item[key] = std::clamp(value, 0.5, 2.0);
    } else if (key == "hunterHold") {
        item[key] = std::clamp(std::round(value), 3.0, 60.0);
    } else if (key == "hunterJiggle") {
        item[key] = std::clamp(value, 0.0, 2.0);
    } else if (key == "hunterPeek") {
        item[key] = std::clamp(value, 1.0, 30.0);
    } else if (key == "hunterChaos") {
        item[key] = std::clamp(std::round(value), 0.0, 100.0);
    } else if (key == "ct-cone") {
        if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
            item["crosshairTrigger"]["coneDeg"] = std::clamp(value, 0.0, 90.0);
        }
    } else if (key == "ct-dwell") {
        if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
            item["crosshairTrigger"]["dwell"] = std::clamp(value, 0.0, 10.0);
        }
    } else if (key == "ct-delay") {
        if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
            item["crosshairTrigger"]["delay"] = std::clamp(value, 0.0, 10.0);
        }
    } else {
        item[key] = value;
    }
    return true;
}

bool PlayerScreens::handle_creator_action(const std::string& action, Rml::Element* element)
{
    if (!action.starts_with("creator-")) {
        return false;
    }
    if (action == "creator-new") {
        creator_new();
    } else if (action == "creator-save") {
        creator_save_draft();
    } else if (action == "creator-export") {
        creator_export();
    } else if (action == "creator-import") {
        creator_import();
    } else if (action == "creator-run-import") {
        creator_import_run();
    } else if (action == "creator-back") {
        creator_save_draft();
        lobby_picker_on_show_ = true;
        menus_.set_screen(Screen::drills);
    } else if (action == "creator-detailed") {
        creator_detailed_ = !creator_detailed_;
    } else if (action == "creator-play") {
        creator_save_draft();
        creator_export();
        if (creator_export_ok_) {
            try {
                const auto name = av::sim::export_file_name(creator_);
                menus_.select_drill(name);
                action_ = MenuAction::start;
            } catch (const std::exception& error) {
                creator_status_ = std::string("Could not start the drill: ") + error.what();
            }
        }
    } else if (action == "creator-place") {
        const auto picked = element->GetAttribute<Rml::String>("map-id", "range");
        creator_cursor_top_ = false;
        if (picked == "boxyard") {
            creator_ = av::sim::boxyard_drill();
            creator_selected_ = creator_["items"].empty() ? -1 : 0;
        } else {
            creator_["place"] = picked;
        }
        creator_place_loaded_.clear();
        creator_status_.clear();
    } else if (action == "creator-add-bot") {
        creator_add_bot(element->GetAttribute<Rml::String>("move", "still"));
    } else if (action == "creator-add-dot") {
        const av::sim::ScenePoint at{creator_cursor_x_, creator_cursor_y_, creator_cursor_z_};
        creator_["items"].push_back(av::sim::new_dot(at));
        creator_remember_top();
        creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
        creator_status_.clear();
    } else if (action == "creator-add-wall") {
        creator_["items"].push_back(av::sim::new_wall({creator_cursor_x_, creator_cursor_y_, creator_cursor_z_}));
        creator_remember_top();
        creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
    } else if (action == "creator-add-block") {
        creator_["items"].push_back(av::sim::new_block(
            element->GetAttribute<Rml::String>("shape", "box"),
            {creator_cursor_x_, creator_cursor_y_, creator_cursor_z_}));
        creator_remember_top();
        creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
    } else if (action == "creator-add-targets") {
        creator_["items"].push_back(
            av::sim::new_targets({creator_cursor_x_, creator_cursor_y_, creator_cursor_z_}));
        creator_remember_top();
        creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
    } else if (action == "creator-add-smoke") {
        creator_["items"].push_back(
            av::sim::new_smoke({creator_cursor_x_, creator_cursor_y_, creator_cursor_z_}));
        creator_remember_top();
        creator_selected_ = static_cast<int>(creator_["items"].size()) - 1;
    } else if (action == "creator-smoke-omen" || action == "creator-smoke-cypher") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.value("kind", std::string()) == "smoke") {
                item["agent"] = action == "creator-smoke-cypher" ? "cypher" : "omen";
            }
        }
    } else if (action == "creator-select") {
        creator_selected_ = element->GetAttribute<int>("index", -1);
    } else if (action == "creator-delete") {
        const int index = element->GetAttribute<int>("index", -1);
        if (index >= 0 && static_cast<std::size_t>(index) < creator_["items"].size()) {
            creator_["items"].erase(creator_["items"].begin() + index);
            creator_selected_ = std::min<int>(index, static_cast<int>(creator_["items"].size()) - 1);
        }
    } else if (action == "creator-move-here") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            const double old_x = item.value("x", 0.0);
            const double old_z = item.value("z", 0.0);
            item["x"] = creator_cursor_x_;
            item["y"] = creator_cursor_y_;
            creator_remember_top();
            item["z"] = creator_cursor_z_;
            if (item.contains("route") && item["route"].is_array()) {
                const double dx = creator_cursor_x_ - old_x;
                const double dz = creator_cursor_z_ - old_z;
                for (auto& point : item["route"]) {
                    point["x"] = point.value("x", 0.0) + dx;
                    point["z"] = point.value("z", 0.0) + dz;
                }
            }
        }
    } else if (action == "creator-trigger") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.value("kind", std::string()) == "bot") {
                const av::sim::ScenePoint start{creator_["start"].value("x", 0.0), 0,
                    creator_["start"].value("z", 0.0)};
                item["trigger"] = av::sim::new_trigger(item, start);
                creator_status_.clear();
            }
        }
    } else if (action == "creator-ct-target") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.value("kind", std::string()) == "bot") {
                const auto self_id = item.value("id", std::string());
                std::vector<std::string> others;
                for (const auto& other : creator_["items"]) {
                    if (other.value("kind", std::string()) == "bot"
                        && other.value("id", std::string()) != self_id) {
                        others.push_back(other.value("id", std::string()));
                    }
                }
                if (others.empty()) {
                    creator_status_ = "Add another bot first to watch with Crosshair sensor.";
                } else {
                    if (!item.contains("crosshairTrigger") || !item["crosshairTrigger"].is_object()) {
                        item["crosshairTrigger"] = json{
                            {"target", others.front()},
                            {"mode", "hold"},
                            {"zone", "any"},
                            {"coneDeg", 0.0},
                            {"requireSight", true},
                            {"dwell", 0.0},
                            {"delay", 0.0},
                            {"resetOnLeave", true},
                            {"repeatable", true},
                            {"holdShooter", false}};
                    } else {
                        const auto cur = item["crosshairTrigger"].value("target", std::string());
                        const auto it = std::ranges::find(others, cur);
                        const std::size_t next = (it == others.end())
                            ? 0
                            : static_cast<std::size_t>(std::distance(others.begin(), it) + 1) % others.size();
                        item["crosshairTrigger"]["target"] = others[next];
                    }
                    creator_status_.clear();
                }
            }
        }
    } else if (action == "creator-ct-clear") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            creator_["items"][creator_selected_]["crosshairTrigger"] = nullptr;
        }
    } else if (action == "creator-ct-mode" && element) {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
                item["crosshairTrigger"]["mode"] = element->GetAttribute<Rml::String>("mode", "hold");
            }
        }
    } else if (action == "creator-ct-zone" && element) {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
                item["crosshairTrigger"]["zone"] = element->GetAttribute<Rml::String>("zone", "any");
            }
        }
    } else if (action == "creator-ct-sight" || action == "creator-ct-repeat"
               || action == "creator-ct-reset" || action == "creator-ct-shoot") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& item = creator_["items"][creator_selected_];
            if (item.contains("crosshairTrigger") && item["crosshairTrigger"].is_object()) {
                const char* field_key = action == "creator-ct-sight" ? "requireSight"
                    : action == "creator-ct-repeat" ? "repeatable"
                    : action == "creator-ct-reset" ? "resetOnLeave"
                    : "holdShooter";
                const bool cur = item["crosshairTrigger"].value(field_key, field_key != std::string_view("holdShooter"));
                item["crosshairTrigger"][field_key] = !cur;
            }
        }
    } else if (action == "creator-goal-score") {
        creator_["round"]["goal"] = "score";
    } else if (action == "creator-goal-track") {
        creator_["round"]["goal"] = "track";
    } else if (action == "creator-goal-clear") {
        creator_["round"]["goal"] = "clear";
    } else if (action == "creator-order-together") {
        creator_["round"]["order"] = "together";
    } else if (action == "creator-order-random") {
        creator_["round"]["order"] = "random";
    } else if (action == "creator-order-waves") {
        creator_ensure_wave();
    } else if (action == "creator-round-heal") {
        auto& round = creator_["round"];
        if (!round.contains("shield") || !round["shield"].is_boolean()) {
            round["shield"] = round.value("heal", false);
        }
        round["heal"] = !round.value("heal", false);
    } else if (action == "creator-round-shield") {
        auto& round = creator_["round"];
        const bool cur = round.contains("shield") && round["shield"].is_boolean()
            ? round["shield"].get<bool>()
            : round.value("heal", false);
        round["shield"] = !cur;
    } else if (action == "creator-mirror-side") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto side = element->GetAttribute<Rml::String>("side", "same");
            creator_["items"][creator_selected_]["mirrorSide"] = side == "flip" ? "flip" : "same";
        }
    } else if (action == "creator-mirror-depth") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto depth = element->GetAttribute<Rml::String>("depth", "toward");
            creator_["items"][creator_selected_]["mirrorDepth"] = depth == "away" ? "away" : "toward";
        }
    } else if (action == "creator-hunter-to-v2") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            av::sim::to_hunter2(creator_["items"][creator_selected_]);
        }
    } else if (action == "creator-hunter-fight") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto mode = element->GetAttribute<Rml::String>("mode", "peek");
            auto& bot = creator_["items"][creator_selected_];
            if (mode == "peek" || mode == "rush") {
                bot["hunterFight"] = std::string(mode);
            } else if (mode == "still") {
                bot["hunterFight"] = false;
            } else {
                bot["hunterFight"] = true;
            }
        }
    } else if (action == "creator-hunter-jiggle2") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto val = element->GetAttribute<Rml::String>("val", "none");
            creator_["items"][creator_selected_]["hunterJiggle2"] =
                (val == "jiggle" || val == "random") ? std::string(val) : std::string("none");
        }
    } else if (action == "creator-hunter-stop-mode") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            const auto val = element->GetAttribute<Rml::String>("val", "sees");
            if (val == "spot") {
                const double sx = creator_["start"].value("x", 0.0);
                const double sz = creator_["start"].value("z", 0.0);
                const double mx = std::round(((bot.value("x", 0.0) + sx) * 0.5) * 10.0) / 10.0;
                const double mz = std::round(((bot.value("z", 0.0) + sz) * 0.5) * 10.0) / 10.0;
                bot["hunterStop"] = json{{"x", mx}, {"z", mz}};
            } else {
                bot["hunterStop"] = nullptr;
            }
        }
    } else if (action == "creator-hunter-pose") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto val = element->GetAttribute<Rml::String>("val", "stand");
            creator_["items"][creator_selected_]["hunterPose"] =
                (val == "crouch" || val == "jump" || val == "random") ? std::string(val)
                                                                      : std::string("stand");
        }
    } else if (action == "creator-hunter-reset-line") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            bot["hunterLine"] = nullptr;
            bot["hunterPeek"] = 5;
        }
    } else if (action == "creator-hunter2-add-dot") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            if (!bot.contains("hunterDots") || !bot["hunterDots"].is_array()) {
                bot["hunterDots"] = json::array();
            }
            auto& dots = bot["hunterDots"];
            if (dots.size() < 4) {
                const double sx = creator_["start"].value("x", 0.0);
                const double sz = creator_["start"].value("z", 0.0);
                const double bx = bot.value("x", 0.0);
                const double bz = bot.value("z", 0.0);
                const int k = static_cast<int>(dots.size());
                const double x = std::round(((bx + sx) * 0.5 + (k % 2 ? 2 : -2) * k) * 10.0) / 10.0;
                const double z = std::round(((bz + sz) * 0.5) * 10.0) / 10.0;
                dots.push_back(json{{"x", x}, {"z", z}});
            }
        }
    } else if (action == "creator-hunter2-rem-dot") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            if (bot.contains("hunterDots") && bot["hunterDots"].is_array()
                && !bot["hunterDots"].empty()) {
                bot["hunterDots"].erase(bot["hunterDots"].end() - 1);
            }
        }
    } else if (action == "creator-hunter2-add-via") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            if (!bot.contains("hunterVias") || !bot["hunterVias"].is_array()) {
                bot["hunterVias"] = json::array();
            }
            auto& vias = bot["hunterVias"];
            if (vias.size() < 3) {
                double tox = creator_["start"].value("x", 0.0);
                double toz = creator_["start"].value("z", 0.0);
                if (bot.contains("hunterDots") && bot["hunterDots"].is_array()
                    && !bot["hunterDots"].empty()) {
                    tox = bot["hunterDots"][0].value("x", tox);
                    toz = bot["hunterDots"][0].value("z", toz);
                }
                const double bx = bot.value("x", 0.0);
                const double bz = bot.value("z", 0.0);
                const double L = std::hypot(tox - bx, toz - bz) > 1e-6
                    ? std::hypot(tox - bx, toz - bz)
                    : 1.0;
                const double side = (vias.size() % 2) != 0 ? 1.0 : -1.0;
                const double x =
                    std::round((((bx + tox) * 0.5) + (-(toz - bz) / L) * 3.0 * side) * 10.0) / 10.0;
                const double z =
                    std::round((((bz + toz) * 0.5) + ((tox - bx) / L) * 3.0 * side) * 10.0) / 10.0;
                vias.push_back(json{{"x", x}, {"z", z}});
            }
        }
    } else if (action == "creator-hunter2-rem-via") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            if (bot.contains("hunterVias") && bot["hunterVias"].is_array()
                && !bot["hunterVias"].empty()) {
                bot["hunterVias"].erase(bot["hunterVias"].end() - 1);
            }
        }
    } else if (action == "creator-hunter2-toggle") {
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            auto& bot = creator_["items"][creator_selected_];
            const std::string field_key = element->GetAttribute<Rml::String>("field", "");
            const std::string val = element->GetAttribute<Rml::String>("val", "");
            if ((field_key == "hunterMoves" || field_key == "hunterAfter"
                    || field_key == "hunterFights")
                && !val.empty()) {
                if (!bot.contains(field_key) || !bot[field_key].is_array()) {
                    bot[field_key] = json::array();
                }
                auto& arr = bot[field_key];
                auto it = std::find_if(arr.begin(), arr.end(),
                    [&](const json& e) { return e.is_string() && e.get<std::string>() == val; });
                if (it != arr.end()) {
                    if (arr.size() > 1) {
                        arr.erase(it);
                    }
                } else {
                    arr.push_back(val);
                }
            }
        }
    } else if (action == "creator-wave-add") {
        creator_ensure_wave();
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto& item = creator_["items"][creator_selected_];
            if (item.value("kind", std::string()) == "bot") {
                auto& waves = creator_["round"]["waves"]["waves"];
                if (!waves.empty()) {
                    auto& groups = waves[waves.size() - 1]["groups"];
                    if (!groups.empty()) {
                        groups[groups.size() - 1]["bots"].push_back(
                            json{{"bot", item.value("id", std::string())}, {"at", 0}});
                    }
                }
            }
        }
    } else if (action == "creator-wave-new") {
        creator_ensure_wave();
        if (creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            const auto& item = creator_["items"][creator_selected_];
            if (item.value("kind", std::string()) == "bot") {
                auto& waves = creator_["round"]["waves"]["waves"];
                const auto index = waves.size() + 1;
                waves.push_back(json{{"id", "wave-" + std::to_string(index)},
                    {"name", "Wave " + std::string(1, static_cast<char>('A' + (index - 1) % 26))},
                    {"groups", json::array({json{{"id", "group-" + std::to_string(index) + "1"},
                        {"bots", json::array({json{{"bot", item.value("id", std::string())},
                            {"at", 0}}})}}})}});
            }
        }
    } else if (action == "creator-wave-clear") {
        if (creator_.contains("round") && creator_["round"].contains("waves")) {
            creator_["round"].erase("waves");
        }
        creator_["round"]["order"] = "together";
    } else if (action == "creator-run-apply") {
        const int index = element->GetAttribute<int>("index", -1);
        std::vector<std::filesystem::path> runs;
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(creator_folder() / "runs", error)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                runs.push_back(entry.path());
            }
        }
        std::sort(runs.begin(), runs.end());
        if (index >= 0 && static_cast<std::size_t>(index) < runs.size() && creator_selected_ >= 0
            && static_cast<std::size_t>(creator_selected_) < creator_["items"].size()) {
            try {
                const auto run = av::read_json(runs[index]);
                auto& item = creator_["items"][creator_selected_];
                if (item.value("kind", std::string()) == "bot" && run.contains("track")) {
                    item["track"] = run["track"];
                    item["move"] = "copycat";
                    item["shoots"] = item.value("shoots", std::string("gold"));
                    creator_status_.clear();
                } else {
                    creator_status_ = "Select a bot before applying a run.";
                }
            } catch (const std::exception& error) {
                creator_status_ = std::string("Run could not be read: ") + error.what();
            }
        }
    } else {
        return false;
    }
    return true;
}

} // namespace aimval
