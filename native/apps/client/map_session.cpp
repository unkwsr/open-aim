#include "av/core/custom_skins.hpp"

#include "av/core/path_text.hpp"
#include "av/core/skin_levels.hpp"
#include "map_session.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/stock_guns.hpp"
#include "av/core/json.hpp"
#include "av/core/clock.hpp"
#include "av/input/raw_input.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace aimval {
namespace fs = std::filesystem;
namespace {

void validate_id(std::wstring_view id)
{
    if (id.empty() || id.size() > 64 || id.find_first_not_of(
            L"abcdefghijklmnopqrstuvwxyz0123456789_-") != std::wstring::npos) {
        throw std::runtime_error("Invalid map id");
    }
}

std::array<float, 3> hex_color(const std::string& value)
{
    if (value.size() != 7 || value.front() != '#' ||
        value.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) {
        throw std::runtime_error("Invalid map sky color");
    }
    const auto rgb = std::stoul(value.substr(1), nullptr, 16);
    return {static_cast<float>((rgb >> 16) & 255) / 255,
            static_cast<float>((rgb >> 8) & 255) / 255,
            static_cast<float>(rgb & 255) / 255};
}

std::optional<fs::path> resolve_sky_file(const fs::path& root, const fs::path& relative)
{
    if (const auto configured = _wgetenv(L"AIMVAL_CONTENT")) {
        const auto path = fs::path(configured) / relative;
        if (fs::is_regular_file(path)) {
            return path;
        }
    }
    for (auto path = root; !path.empty(); path = path.parent_path()) {
        const auto packaged = av::pack_root(path) / relative;
        if (fs::is_regular_file(packaged)) {
            return packaged;
        }
        if (auto sky = av::FileLayers::from_content(path).resolve(relative)) {
            return *sky;
        }
        if (path == path.root_path()) {
            break;
        }
    }
    return std::nullopt;
}

std::optional<fs::path> find_sky_manifest(const fs::path& root)
{
    for (auto path = root; !path.empty(); path = path.parent_path()) {
        const auto candidate = path / "data" / "map-skyboxes.json";
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
        if (path == path.root_path()) {
            break;
        }
    }
    return std::nullopt;
}

std::string ascii_lower(std::wstring_view text)
{
    std::string out;
    out.reserve(text.size());
    for (wchar_t ch : text) {
        if (ch >= L'A' && ch <= L'Z') {
            out.push_back(static_cast<char>(ch - L'A' + L'a'));
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    return out;
}

}

fs::path map_pack(const fs::path& root, const std::wstring& map)
{
    validate_id(map);
    const fs::path file = fs::path("maps") / (map + L".pack");
    if (const auto configured = _wgetenv(L"AIMVAL_CONTENT")) {
        const auto path = fs::path(configured) / file;
        if (fs::is_regular_file(path)) {
            return path;
        }
        throw std::runtime_error("Map pack missing from AIMVAL_CONTENT: " + av::path_text(path));
    }
    for (auto path = root; ; path = path.parent_path()) {
        const auto candidate = av::pack_root(path) / file;
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
        if (path == path.root_path() || path.empty()) {
            break;
        }
    }
    throw std::runtime_error("Map pack was not found: " + av::path_text(file));
}

fs::path map_collision_path(const fs::path& root, std::string_view map)
{
    const auto name = fs::path("aim-maps") / (std::string(map) + ".collision.json");
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        if (const auto file = av::FileLayers::from_content(dir).resolve(name)) return *file;
        if (dir == dir.root_path()) break;
    }
    throw std::runtime_error("Missing map collision: " + av::path_text(name));
}

av::MapSky map_sky(const fs::path& root, std::wstring_view map)
{
    if (!map.empty()) {
        validate_id(map);
        if (const auto manifest_path = find_sky_manifest(root)) {
            const auto doc = av::read_json(*manifest_path);
            if (const auto maps_it = doc.find("maps"); maps_it != doc.end() && maps_it->is_object()) {
                const auto id = ascii_lower(map);
                if (const auto entry_it = maps_it->find(id); entry_it != maps_it->end() && entry_it->is_object()) {
                    const auto& entry = *entry_it;
                    const auto rel = entry.value("texture", std::string{});
                    if (!rel.empty()) {
                        if (const auto resolved = resolve_sky_file(root, rel)) {
                            av::MapSky sky;
                            sky.path = *resolved;
                            if (entry.value("projection", std::string{}) == "hemisphere") {
                                sky.projection = av::SkyProjection::hemisphere;
                            }
                            sky.yaw_degrees = entry.value("yaw_degrees", 0.0f);
                            sky.v_horizon = entry.value("v_horizon", 1.0f);
                            sky.tint = entry.value("tint", std::array<float, 3>{1.0f, 1.0f, 1.0f});
                            return sky;
                        }
                    }
                }
            }
        }
    }
    // port: app/site/local/sky-background.mjs:13-35 @91eb5be, display panorama only.
    if (const auto fallback = resolve_sky_file(root, "local/skies/autumn-field-puresky-4k.jpg")) {
        return av::MapSky{*fallback};
    }
    return {};
}

// A variant shares the pack path but has its own renderer and audio cache key.
std::string viewmodel_id(const fs::path& pack, const std::wstring& selection)
{
    const auto id = fs::path(selection).string();
    if (const auto* skin = av::custom_skins::find(id); skin && skin->has('D') &&
        pack == skin->folder / "viewmodel" / (skin->base_id + ".pack")) return id;
    return pack.stem().string();
}

fs::path viewmodel_pack(const fs::path& root, const std::wstring& id)
{
    validate_id(id);
    if (const auto* skin = av::custom_skins::find(fs::path(id).string())) {
        const auto file = skin->folder / "viewmodel" / (skin->base_id + ".pack");
        if (fs::is_regular_file(file)) return file;
    }
    // level-looks-v1: the chosen level can be another model; without its pack the skin's own shows.
    if (const auto look = av::skin_levels::look(fs::path(id).string()); !look.empty()) {
        try {
            return viewmodel_pack(root, std::wstring(look.begin(), look.end()));
        } catch (const std::runtime_error&) {
        }
    }
    const auto name = id == L"vandal" ? L"default-vandal" : id;
    if (const auto configured = _wgetenv(L"AIMVAL_CONTENT")) {
        const auto candidate = fs::path(configured) / "viewmodels" / (name + L".pack");
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
    }
    const auto base = id == L"default-vandal" ? std::string("vandal") : fs::path(id).string();
    if (id == L"headhunter" || id == L"tourdeforce" ||
        std::ranges::any_of(av::stock_guns, [&](auto gun) { return gun == base; })) {
        const auto local = fs::path("content/aim-viewmodel") / (name + L".pack");
        if (auto file = av::FileLayers::upward(root).resolve(local)) return *file;
    }
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        const auto candidate = av::pack_root(dir) / "viewmodels" / (name + L".pack");
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    throw std::runtime_error("Viewmodel pack was not found: " + fs::path(name).string());
}

std::vector<MapPose> map_poses(const fs::path& data, const std::wstring& map, double fov)
{
    validate_id(map);
    const auto document = av::read_json(data / "render" / "poses.json");
    const auto key = fs::path(map).string();
    const auto& entry = document.at("maps").at(key);
    std::vector<MapPose> result;
    for (const auto& pose : entry) {
        MapPose value;
        const auto& env = pose.at("environment");
        value.camera.eye = pose.at("eye").get<std::array<float, 3>>();
        value.camera.yaw = pose.at("yaw").get<float>();
        value.camera.pitch = pose.at("pitch").get<float>();
        value.camera.fov_16_9 = static_cast<float>(fov);
        value.environment.sky = hex_color(env.at("skyColor").get<std::string>());
        // openVaim app/site/next/js/BiMsX6Xn.js:4164 (f74986c), r0 environment scales.
        const bool authored_scale = env.value("lightingVersion", 0) >= 2;
        value.environment.ambient = authored_scale ? env.value("ambientIntensity", 1.0f) : 1;
        value.environment.key = authored_scale ? env.value("keyLightIntensity", 1.0f) : 1;
        value.environment.fog = env.value("fogEnabled", true);
        value.environment.fog_near = env.at("fogNear").get<float>();
        value.environment.fog_far = env.at("fogFar").get<float>();
        if (!std::ranges::all_of(value.camera.eye, [](float v) {
                return std::isfinite(v) && std::abs(v) < 100'000;
            }) || !std::isfinite(value.camera.yaw) ||
            std::abs(value.camera.pitch) >= std::numbers::pi_v<float> / 2 ||
            !std::isfinite(value.camera.pitch)) {
            throw std::runtime_error("Invalid map pose");
        }
        result.push_back(value);
    }
    if (result.empty()) {
        throw std::runtime_error("Map has no camera poses");
    }
    return result;
}

nlohmann::json draw_counts(const av::MapDrawStats& counts)
{
    return {{"drawn", counts.drawn}, {"pvs_hidden", counts.pvs_hidden},
            {"frustum_hidden", counts.frustum_hidden}, {"tiny_hidden", counts.tiny_hidden},
            {"triangles", counts.triangles}};
}

FreeCamera::FreeCamera(const fs::path& data, const nlohmann::json& binds,
                       const av::MapCamera& start) : camera_(start)
{
    const auto tuning = av::read_json(data / "render" / "free-camera.json");
    speed_ = tuning.at("metersPerSecond").get<double>();
    fast_multiplier_ = tuning.at("fastMultiplier").get<double>();
    constexpr std::array actions{"moveForward", "moveBack", "moveLeft", "moveRight",
                                 "jump", "crouch", "walk"};
    for (std::size_t i = 0; i < actions.size(); ++i) {
        keys_[i] = binds.at(actions[i]).get<std::vector<unsigned>>();
    }
}

void FreeCamera::step(const av::InputSample& input, double yaw_degrees, double pitch_degrees)
{
    const auto now = av::monotonic_ns();
    const double elapsed = previous_ ? std::min(0.1, static_cast<double>(now - *previous_) / 1e9)
                                     : 0;
    previous_ = now;
    for (const auto& edge : input.edges) {
        if (edge.key < held_.size()) {
            held_.set(edge.key, edge.down);
        }
    }
    const auto pressed = [&](unsigned i) -> int {
        return std::ranges::any_of(keys_[i], [&](unsigned key) {
            return key < held_.size() && held_.test(key);
        });
    };
    constexpr double radians = std::numbers::pi / 180;
    camera_.yaw = static_cast<float>(yaw_degrees * radians);
    camera_.pitch = static_cast<float>(pitch_degrees * radians);
    const auto forward = av::map_forward(camera_.yaw, camera_.pitch);
    const auto right = av::map_forward(camera_.yaw - std::numbers::pi_v<float> / 2, 0);
    const auto z = pressed(0) - pressed(1);
    const auto x = pressed(3) - pressed(2);
    const auto y = pressed(4) - pressed(5);
    const auto speed = static_cast<float>(elapsed * speed_ *
        (pressed(6) ? fast_multiplier_ : 1) / std::max(1.0, std::sqrt(x*x + y*y + z*z)));
    for (unsigned axis = 0; axis < 3; ++axis) {
        camera_.eye[axis] += (forward[axis] * z + right[axis] * x) * speed;
    }
    camera_.eye[1] += y * speed;
}

}
