#include "valorant_preview.hpp"
#include "valorant_import.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>
#include <system_error>

namespace aimval {
namespace fs = std::filesystem;
namespace {

std::string format_crosshair_summary(const nlohmann::json& profile)
{
    if (!profile.is_object() || profile.empty()) {
        return "Default";
    }
    const bool dot = profile.value("centerDot", false);
    const bool inner = profile.value("innerLines", true);
    const bool outer = profile.value("outerLines", true);
    const auto len = profile.value("innerLength", 6.0);
    const auto thick = profile.value("innerThickness", 2.0);
    const auto gap = profile.value("innerOffset", 3.0);
    std::string out = std::format("len {:.0f} / thk {:.0f} / gap {:.0f}", len, thick, gap);
    if (dot) {
        out += ", dot";
    }
    if (!inner) {
        out += ", no inner";
    }
    if (!outer) {
        out += ", no outer";
    }
    return out;
}

std::string format_bind_pair(const nlohmann::json& arr)
{
    if (!arr.is_array() || arr.empty()) {
        return "Unbound";
    }
    std::string result;
    for (const auto& entry : arr) {
        if (!entry.is_number_integer()) {
            continue;
        }
        const unsigned vk = entry.get<unsigned>();
        if (vk == 0) {
            continue;
        }
        if (!result.empty()) {
            result += ", ";
        }
        result += format_keybind_code(vk);
    }
    return result.empty() ? "Unbound" : result;
}

}

std::string format_keybind_code(unsigned vk)
{
    switch (vk) {
    case 0: return "Unbound";
    case VK_LBUTTON: return "Mouse 1";
    case VK_RBUTTON: return "Mouse 2";
    case VK_MBUTTON: return "Mouse 3";
    case VK_XBUTTON1: return "Mouse 4";
    case VK_XBUTTON2: return "Mouse 5";
    case 255: return "Wheel up";
    case 256: return "Wheel down";
    default: break;
    }
    const auto scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    char name[32]{};
    const auto code = ((scan & 0xff) << 16) | ((scan & 0xff00) ? (1 << 24) : 0);
    return GetKeyNameTextA(code, name, sizeof(name)) ? std::string(name) : std::to_string(vk);
}

fs::path import_backup_path(const fs::path& settings_path)
{
    if (settings_path.empty()) {
        return {};
    }
    return settings_path.parent_path() / (settings_path.stem().wstring() + L".import-backup.json");
}

bool has_import_backup(const fs::path& settings_path)
{
    const auto backup = import_backup_path(settings_path);
    std::error_code ignored;
    return !backup.empty() && fs::is_regular_file(backup, ignored);
}

std::vector<ValorantAccountFiles> discover_valorant_accounts(const fs::path& config_root,
                                                             bool check_running)
{
    if (check_running && valorant_running()) {
        throw std::runtime_error("Close VALORANT before importing.");
    }
    std::vector<std::pair<fs::file_time_type, ValorantAccountFiles>> found;
    std::error_code ec;
    if (config_root.empty() || !fs::is_directory(config_root, ec)) {
        return {};
    }
    for (const auto& entry : fs::directory_iterator(config_root, ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        ValorantAccountFiles account;
        account.account_id = entry.path().filename().string();
        fs::file_time_type newest{};
        const std::array<fs::path, 3> candidates{
            entry.path() / "Windows" / "RiotUserSettings.ini",
            entry.path() / "WindowsClient" / "BackupKeybinds.json",
            entry.path() / "WindowsClient" / "GameUserSettings.ini",
        };
        for (const auto& candidate : candidates) {
            if (fs::is_regular_file(candidate, ec)) {
                account.files.push_back(candidate);
                const auto mtime = fs::last_write_time(candidate, ec);
                if (!ec && mtime > newest) {
                    newest = mtime;
                }
            }
        }
        if (!account.files.empty()) {
            found.emplace_back(newest, std::move(account));
        }
    }
    std::ranges::sort(found, [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<ValorantAccountFiles> result;
    result.reserve(found.size());
    for (auto& [time, account] : found) {
        result.push_back(std::move(account));
    }
    return result;
}

ImportPreview preview_valorant_import(const std::vector<fs::path>& files,
                                      const PlayerSettings& current, bool check_running)
{
    if (check_running && valorant_running()) {
        throw std::runtime_error("Close VALORANT before importing.");
    }
    ImportPreview preview;
    preview.next = current;
    preview.files = files;
    preview.changed = import_valorant(files, preview.next);

    if (std::abs(preview.next.sensitivity - current.sensitivity) > 1e-6) {
        preview.diffs.push_back({
            "Sensitivity",
            std::format("{:.4f}", current.sensitivity),
            std::format("{:.4f}", preview.next.sensitivity),
        });
    }
    if (std::abs(preview.next.ads - current.ads) > 1e-6) {
        preview.diffs.push_back({
            "ADS multiplier",
            std::format("{:.3f}", current.ads),
            std::format("{:.3f}", preview.next.ads),
        });
    }
    if (std::abs(preview.next.scope - current.scope) > 1e-6) {
        preview.diffs.push_back({
            "Scope multiplier",
            std::format("{:.3f}", current.scope),
            std::format("{:.3f}", preview.next.scope),
        });
    }
    if (preview.next.crosshair != current.crosshair) {
        preview.diffs.push_back({
            "Crosshair",
            format_crosshair_summary(current.crosshair),
            format_crosshair_summary(preview.next.crosshair),
        });
    }
    for (const auto& [action, next_keys] : preview.next.binds.items()) {
        const auto prev_it = current.binds.find(action);
        const nlohmann::json prev_keys = prev_it != current.binds.end()
            ? *prev_it : nlohmann::json::array();
        if (next_keys != prev_keys) {
            preview.diffs.push_back({
                "Keybind: " + action,
                format_bind_pair(prev_keys),
                format_bind_pair(next_keys),
            });
        }
    }
    return preview;
}

void apply_valorant_import(const fs::path& settings_path, const PlayerSettings& current,
                           const PlayerSettings& next)
{
    if (!settings_path.empty()) {
        const auto backup = import_backup_path(settings_path);
        save_player_settings(backup, current);
        save_player_settings(settings_path, next);
    }
}

PlayerSettings undo_valorant_import(const fs::path& settings_path, const PlayerSettings& defaults)
{
    const auto backup = import_backup_path(settings_path);
    std::error_code ec;
    if (backup.empty() || !fs::is_regular_file(backup, ec)) {
        throw std::runtime_error("No import backup is available to undo.");
    }
    const auto restored = load_player_settings(backup, defaults);
    save_player_settings(settings_path, restored);
    fs::remove(backup, ec);
    return restored;
}

}
