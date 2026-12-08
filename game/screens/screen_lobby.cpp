#include "player_screens.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/sim/lobby_data.hpp"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/SystemInterface.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <numbers>
#include <ranges>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#define NOMINMAX
#include <windows.h>

namespace aimval {
namespace {

namespace fs = std::filesystem;

class PlaylistArc : public Rml::Element {
public:
    explicit PlaylistArc(const Rml::String& tag) : Element(tag) {}

    void OnRender() override
    {
        const float progress = std::clamp(GetAttribute<float>("progress", 1.0f), 0.0f, 1.0f);
        if (progress == 0.0f) return;
        const float size = std::min(GetClientWidth(), GetClientHeight());
        const float outer = size * 31.0f / 64.0f;
        const float inner = size * 27.0f / 64.0f;
        const auto color = GetComputedValues().color().ToPremultiplied();
        const int segments = std::max(1, static_cast<int>(std::ceil(96.0f * progress)));
        Rml::Mesh mesh;
        for (int i = 0; i <= segments; ++i) {
            const float fraction = 1.0f - progress + progress * i / segments;
            const float angle = 2.0f * std::numbers::pi_v<float> * fraction - std::numbers::pi_v<float> / 2.0f;
            const float x = std::cos(angle), y = std::sin(angle);
            mesh.vertices.push_back({{size / 2 + x * outer, size / 2 + y * outer}, color, {}});
            mesh.vertices.push_back({{size / 2 + x * inner, size / 2 + y * inner}, color, {}});
            if (i < segments) {
                const int n = i * 2;
                mesh.indices.insert(mesh.indices.end(), {n, n + 1, n + 2, n + 2, n + 1, n + 3});
            }
        }
        auto geometry = GetRenderManager()->MakeGeometry(std::move(mesh));
        geometry.Render(GetAbsoluteOffset());
    }
};

class PlaylistDashedBorder : public Rml::Element {
public:
    explicit PlaylistDashedBorder(const Rml::String& tag) : Element(tag) {}

    void OnRender() override
    {
        const float w = GetClientWidth();
        const float h = GetClientHeight();
        if (w < 2.0f || h < 2.0f) return;
        const auto color = GetComputedValues().color().ToPremultiplied();
        constexpr float dash = 6.0f;
        constexpr float step = 10.0f;
        constexpr float t = 1.0f;
        Rml::Mesh mesh;
        auto add_rect = [&](float x0, float y0, float x1, float y1) {
            const int base = static_cast<int>(mesh.vertices.size());
            mesh.vertices.push_back({{x0, y0}, color, {}});
            mesh.vertices.push_back({{x1, y0}, color, {}});
            mesh.vertices.push_back({{x1, y1}, color, {}});
            mesh.vertices.push_back({{x0, y1}, color, {}});
            mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        };
        for (float x = 0.0f; x < w; x += step) {
            const float x1 = std::min(w, x + dash);
            add_rect(x, 0.0f, x1, t);
            add_rect(x, h - t, x1, h);
        }
        for (float y = 0.0f; y < h; y += step) {
            const float y1 = std::min(h, y + dash);
            add_rect(0.0f, y, t, y1);
            add_rect(w - t, y, w, y1);
        }
        auto geometry = GetRenderManager()->MakeGeometry(std::move(mesh));
        geometry.Render(GetAbsoluteOffset());
    }
};

std::string html_escape(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out.push_back(ch); break;
        }
    }
    return out;
}

fs::path lobby_data_dir(const Menus& menus)
{
    if (const auto* override_dir = _wgetenv(L"AIMVAL_LOBBY_DATA"); override_dir && *override_dir) {
        return fs::path(override_dir);
    }
    if (!menus.settings().profile_directory.empty()) {
        return menus.settings().profile_directory;
    }
    if (const auto* appdata = _wgetenv(L"APPDATA"); appdata && *appdata) {
        return fs::path(appdata) / "AimVal";
    }
    return fs::temp_directory_path() / "AimVal";
}

std::string weapon_icon_name(std::string_view weapon)
{
    if (weapon == "tourdeforce") {
        return "tour-de-force";
    }
    return std::string(weapon);
}

std::string format_count_word(int n, std::string_view singular, std::string_view plural)
{
    return std::format("{} {}", n, n == 1 ? singular : plural);
}

std::string format_score(double value, bool time_based)
{
    if (time_based) {
        return std::format("{:.1f}s", value);
    }
    const auto rounded = static_cast<long long>(std::llround(value));
    const std::string digits = std::to_string(std::abs(rounded));
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            out.push_back(',');
        }
        out.push_back(digits[i]);
    }
    if (rounded < 0) {
        out.insert(out.begin(), '-');
    }
    return out;
}

std::string format_round_len(int seconds)
{
    if (seconds >= 120 && seconds % 60 == 0) {
        return std::format("{} min", seconds / 60);
    }
    return std::format("{} sec", seconds);
}

const av::sim::DrillFile* load_cached_drill(
    std::unordered_map<std::string, av::sim::DrillFile>& cache,
    const fs::path& data_root,
    const av::sim::LobbyDrillEntry& entry)
{
    if (const auto it = cache.find(entry.code); it != cache.end()) {
        return &it->second;
    }
    try {
        av::sim::DrillFile loaded;
        if (entry.code == "aimval-arena") {
            loaded.item.shareCode = entry.code;
            loaded.item.name = entry.fullName;
            loaded.doc = av::sim::parse_scene_doc(av::read_json(data_root / "drills/arena.json"), entry.file);
        } else if (entry.isCreator) {
            const auto path = creator_folder() / entry.file;
            if (!fs::is_regular_file(path)) {
                return nullptr;
            }
            loaded = av::sim::load_drill(path);
        } else {
            fs::path found;
            if (const auto* upstream_env = _wgetenv(L"AIMVAL_UPSTREAM"); upstream_env && *upstream_env) {
                const auto candidate = fs::path(upstream_env) / "scenarios" / entry.file;
                if (fs::is_regular_file(candidate)) {
                    found = candidate;
                }
            }
            if (found.empty()) {
                for (auto dir = data_root; !dir.empty(); dir = dir.parent_path()) {
                    const auto candidate = dir / ".upstream" / "open-aim" / "scenarios" / entry.file;
                    if (fs::is_regular_file(candidate)) {
                        found = candidate;
                        break;
                    }
                    if (dir == dir.root_path()) break;
                }
            }
            if (found.empty()) {
                const auto layers = av::FileLayers::upward(data_root);
                if (auto p = layers.resolve("scenarios/" + entry.file)) {
                    found = *p;
                } else if (auto p2 = layers.resolve(entry.file)) {
                    found = *p2;
                }
            }
            if (found.empty()) {
                return nullptr;
            }
            loaded = av::sim::load_drill(found);
        }
        const auto [it, _] = cache.emplace(entry.code, std::move(loaded));
        return &it->second;
    } catch (const std::exception&) {
        return nullptr;
    }
}

struct TrackOptionSpec {
    std::string_view key;
    std::string_view label;
    std::vector<std::pair<std::string_view, std::string_view>> choices;
    std::string_view def;
};

const std::array<TrackOptionSpec, 4> kTrackSpecs{{
    {"trSpeed", "Bot speed", {{"slow", "Slow"}, {"normal", "Normal"}, {"fast", "Fast"}}, "normal"},
    {"trDist", "Distance", {{"near", "Close"}, {"normal", "Normal"}, {"far", "Far"}}, "normal"},
    {"trMove", "Movement", {{"smooth", "Smooth"}, {"normal", "Normal"}, {"erratic", "Erratic"}}, "normal"},
    {"trBots", "Bots", {{"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"}}, "1"},
}};

struct GunGroup {
    std::string_view heading;
    std::vector<std::string_view> weapons;
};

constexpr std::array<std::pair<std::string_view, std::string_view>, 3> kSorts{{
    {"rec", "Recommended"},
    {"pop", "Most popular"},
    {"az", "A to Z"},
}};

constexpr std::array<std::pair<std::string_view, std::string_view>, 2> kOnly{{
    {"fav", "Favorites"},
    {"new", "Not played"},
}};

void toggle_hidden(Rml::Element* el, bool hidden)
{
    if (el) {
        el->SetClass("hidden", hidden);
    }
}

std::string build_runs_summary_sub(std::size_t shown, std::size_t total_runs, double hours_sec,
                                   const av::sim::LobbyDrillEntry* entry)
{
    std::string sub;
    if (total_runs == 0) {
        sub = "No runs yet";
    } else if (shown == 1) {
        sub = "1 run";
    } else {
        sub = std::format("Last {} runs", shown);
    }
    if (hours_sec >= 60.0) {
        sub += std::format(", {} played", av::sim::format_hours_played(hours_sec));
    } else if (entry && entry->playCount > 0 && total_runs > 0) {
        // Keep clean spacing when played < 60s.
    }
    return sub;
}

} // namespace

void PlayerScreens::lobby_load_state()
{
    const fs::path dir = lobby_data_dir(menus_);
    if (!lobby_state_loaded_) {
        lobby_state_loaded_ = true;
        lobby_picks_ = av::sim::load_lobby_picks(dir / "lobby-picks.json");
        lobby_tweaks_ = av::sim::load_drill_tweaks(dir / "drill-tweaks.json");
        lobby_aim_rush_ = av::sim::load_aim_rush_picks(dir / "aim-rush.json");
        lobby_loadouts_ = av::sim::load_drill_loadouts(dir / "start-weapons.json");
        lobby_ranks_ = av::sim::load_enemy_ranks(dir / "enemy-ranks.json");
        playlists_ = av::sim::load_playlists(dir / "es-playlists-v1.json");
        try {
            auto runs = av::read_json(dir / "es-playlist-runs-v1.json");
            if (runs.is_array()) playlist_runs_ = std::move(runs);
        } catch (const std::exception&) {}
        lobby_playlists_.enabled = true;
        lobby_playlists_.count = static_cast<int>(playlists_.size());
        try { playlist_selected_ = av::read_json(dir / "es-playlist-sel-v1.json").get<std::string>(); }
        catch (const std::exception&) {}
        const auto cap = Menus::lobby_capture_view();
        static bool first_load = true;
        const bool launch_picker = av::sim::lobby_launch_picker(first_load, cap);
        first_load = false;
        if (launch_picker) {
            lobby_picks_.map.clear();
            lobby_picks_.type.clear();
            lobby_picks_.only.clear();
            lobby_menu_ = "map";
            lobby_hovered_map_.clear();
            av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        } else if (cap == "lobby-picker") {
            lobby_menu_ = "map";
            lobby_hovered_map_ = "Ascent";
        } else if (cap == "lobby-stats") {
            lobby_stats_open_ = true;
        } else if (cap == "playlists" || cap == "playlist-edit") {
            lobby_picks_.map = "Playlists";
            playlist_editing_ = cap == "playlist-edit";
        }
    }

    if (lobby_picker_on_show_) {
        lobby_picker_on_show_ = false;
        lobby_menu_ = "map";
        lobby_hovered_map_.clear();
    }

    std::map<std::string, std::string> map_names;
    for (std::size_t i = 0; i < menus_.maps_.size() && i < menus_.map_names_.size(); ++i) {
        if (!menus_.maps_[i].empty() && menus_.maps_[i] != "*") {
            map_names.emplace(menus_.maps_[i], menus_.map_names_[i]);
        }
    }

    std::unique_ptr<av::sim::DrillHistory> history;
    try {
        history = std::make_unique<av::sim::DrillHistory>(menus_.settings_.profile_directory);
        lobby_hours_ = av::sim::load_or_seed_hours_played(dir / "hours-played.json", history.get());
    } catch (const std::exception&) {
        lobby_hours_ = av::sim::load_or_seed_hours_played(dir / "hours-played.json", nullptr);
    }

    std::map<std::string, av::sim::DrillHistory::RunSummary> best_by_drill;
    std::map<std::string, std::int64_t> last_id_by_drill;
    playlist_drill_runs_.clear();
    if (history) {
        try {
            playlist_drill_runs_ = history->all_runs();
            for (const auto& r : playlist_drill_runs_) {
                last_id_by_drill[r.drill] = std::max(last_id_by_drill[r.drill], r.id);
                auto it = best_by_drill.find(r.drill);
                if (it == best_by_drill.end() || r.score > it->second.score) {
                    best_by_drill[r.drill] = r;
                }
            }
        } catch (const std::exception&) {
        }
    }

    lobby_entries_.clear();
    lobby_by_code_.clear();
    for (const auto& drill : menus_.drills_) {
        av::sim::LobbyDrillEntry e;
        e.code = drill.id;
        e.fullName = drill.name;
        e.name = av::sim::normalize_lobby_title(drill.name);
        e.file = drill.file;
        e.mapId = drill.map.empty() ? std::string("range") : drill.map;
        e.mapLabel = av::sim::lobby_map_label(drill.map, drill.name, drill.id, drill.is_creator, map_names);
        e.mapKey = av::sim::lobby_map_key(e.mapLabel, e.mapId);
        e.type = drill.type;
        e.typeLabel = av::sim::lobby_type_label(drill.type);
        e.weapon = drill.weapon;
        e.playCount = drill.play_count;
        e.sortOrder = drill.sort_order;
        e.description = drill.description;
        e.buyMenu = drill.buy_menu;
        e.duration = drill.duration;
        e.trackNoFire = drill.track_no_fire;
        e.isCreator = drill.is_creator;
        e.fav = std::ranges::find(menus_.settings_.favorites, drill.id) != menus_.settings_.favorites.end();
        e.timeBased = e.code.ends_with("00000110") || e.code.ends_with("00000120") ||
                      e.fullName.find("Clear") != std::string::npos;

        if (const auto it = last_id_by_drill.find(e.code); it != last_id_by_drill.end()) {
            e.lastRunId = it->second;
        }
        if (const auto bit = best_by_drill.find(e.code); bit != best_by_drill.end()) {
            e.bestScore = bit->second.score;
            e.bestTime = bit->second.time;
            e.bestDisplay = format_score(e.timeBased ? bit->second.time : bit->second.score, e.timeBased);
        }
        if (e.fullName.starts_with("Easy-")) {
            e.difficultyLevel = 1;
            e.difficultyLabel = "Easy";
        } else if (e.fullName.starts_with("Hard-")) {
            e.difficultyLevel = 3;
            e.difficultyLabel = "Hard";
        }
        lobby_entries_.push_back(e);
        lobby_by_code_.emplace(e.code, e);
    }

    lobby_groups_ = av::sim::build_lobby_groups(lobby_entries_, lobby_picks_.ver, lobby_picks_.at);
    if (menus_.lobby_selection_dirty_ && !menus_.drills_.empty()) {
        const std::string& target_code = menus_.selected().id;
        for (const auto& g : lobby_groups_) {
            const bool match = (g.code == target_code) ||
                std::ranges::any_of(g.versions, [&](const auto& v) { return v.code == target_code; });
            if (match) {
                lobby_picks_.sel = g.key;
                lobby_picks_.ver[g.key] = target_code;
                lobby_picks_.map.clear();
                lobby_picks_.type.clear();
                lobby_picks_.only.clear();
                lobby_groups_ = av::sim::build_lobby_groups(lobby_entries_, lobby_picks_.ver, lobby_picks_.at);
                break;
            }
        }
        menus_.lobby_selection_dirty_ = false;
    }
}

bool PlayerScreens::handle_playlist_action(const std::string& action, Rml::Element* element)
{
    if (!action.starts_with("pl-")) return false;
    const auto dir = lobby_data_dir(menus_);
    const std::string value = element->GetAttribute<Rml::String>("value", {});
    auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
    auto save = [&] {
        av::sim::save_playlists(dir / "es-playlists-v1.json", playlists_);
        lobby_playlists_.count = static_cast<int>(playlists_.size());
    };
    auto select = [&](const std::string& id) {
        playlist_selected_ = id;
        std::filesystem::create_directories(dir);
        const auto file = dir / "es-playlist-sel-v1.json";
        auto temp = file;
        temp += ".tmp";
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << nlohmann::json(id).dump();
        out.close();
        if (!out || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING))
            throw std::runtime_error("Cannot save playlist selection");
    };
    if (action == "pl-new") {
        std::mt19937_64 random(std::random_device{}());
        std::string id;
        do { id = std::format("{:016x}", random()); }
        while (std::ranges::find(playlists_, id, &av::sim::Playlist::id) != playlists_.end());
        playlists_.push_back({id, std::format("Playlist {}", playlists_.size() + 1)});
        save();
        select(id);
        playlist_summary_ = false;
        playlist_editing_ = playlist_picking_ = true;
        return true;
    }
    if (action == "pl-select") {
        select(value);
        playlist_summary_ = false;
        playlist_editing_ = playlist_picking_ = false;
        playlist_delete_pending_ = false;
        return true;
    }
    if (current == playlists_.end()) return true;
    if (action == "pl-edit") playlist_editing_ = !playlist_editing_;
    else if (action == "pl-pick") { playlist_picking_ = true; playlist_pick_map_.clear(); }
    else if (action == "pl-pick-done") { playlist_picking_ = false; playlist_pick_map_.clear(); }
    else if (action == "pl-pick-map") {
        playlist_pick_map_.clear();
        if (!value.empty()) {
            std::set<std::string> maps;
            for (const auto& group : lobby_groups_) {
                if (const auto entry = lobby_by_code_.find(group.code); entry != lobby_by_code_.end()) maps.insert(entry->second.mapLabel);
            }
            try {
                const auto index = std::stoull(value);
                if (index < maps.size()) playlist_pick_map_ = *std::next(maps.begin(), index);
            } catch (const std::exception&) {}
        }
    }
    else if (action == "pl-auto") { current->autoNext = !current->autoNext; save(); }
    else if (action == "pl-shuffle") { current->shuffle = !current->shuffle; save(); }
    else if (action == "pl-share") Rml::GetSystemInterface()->SetClipboardText(av::sim::playlist_share_code(*current));
    else if (action == "pl-start") {
        std::mt19937 random(std::random_device{}());
        playlist_queue_ = av::sim::playlist_queue(*current, random);
        std::erase_if(playlist_queue_, [&](const auto& item) { return !lobby_by_code_.contains(item.code); });
        if (playlist_queue_.empty()) return true;
        playlist_scores_.assign(playlist_queue_.size(), {});
        playlist_index_ = 0;
        playlist_round_ = 0;
        playlist_auto_ = current->autoNext;
        playlist_run_id_ = current->id;
        playlist_running_ = true;
        playlist_paused_ = false;
        playlist_summary_ = false;
        playlist_started_ = std::chrono::steady_clock::now();
        launch_playlist_round();
    }
    else if (action == "pl-resume" && playlist_running_ && playlist_paused_) {
        playlist_paused_ = false;
        launch_playlist_round();
    }
    else if (action == "pl-skip" && playlist_running_ && playlist_paused_) {
        playlist_paused_ = false;
        playlist_round_ = playlist_queue_[playlist_index_].rounds - 1;
        advance_playlist();
    }
    else if (action == "pl-cancel" && playlist_paused_) {
        playlist_running_ = playlist_paused_ = false;
    }
    else if (action == "pl-finish" && playlist_running_ && playlist_paused_) {
        playlist_paused_ = false;
        playlist_index_ = playlist_queue_.size() - 1;
        playlist_round_ = playlist_queue_.back().rounds - 1;
        advance_playlist();
    }
    else if (action == "pl-summary-back") playlist_summary_ = false;
    else if (action == "pl-delete") {
        if (!playlist_delete_pending_) { playlist_delete_pending_ = true; return true; }
        playlist_delete_pending_ = false;
        playlists_.erase(current);
        save();
        select(playlists_.empty() ? std::string{} : playlists_.front().id);
    } else if (action == "pl-add") {
        const auto it = std::ranges::find(current->items, value, &av::sim::PlaylistItem::code);
        if (it == current->items.end()) current->items.push_back({value, 1});
        else std::erase_if(current->items, [&](const auto& item) { return item.code == value; });
        save();
    } else if (action == "pl-less" || action == "pl-more" || action == "pl-remove" ||
               action == "pl-up" || action == "pl-down") {
        std::size_t index;
        try { index = std::stoull(value); } catch (const std::exception&) { return true; }
        if (index >= current->items.size()) return true;
        if (action == "pl-remove") current->items.erase(current->items.begin() + index);
        else if (action == "pl-less") current->items[index].rounds = std::max(1, current->items[index].rounds - 1);
        else if (action == "pl-more") current->items[index].rounds = std::min(9, current->items[index].rounds + 1);
        else if (action == "pl-up" && index > 0) std::swap(current->items[index], current->items[index - 1]);
        else if (action == "pl-down" && index + 1 < current->items.size()) std::swap(current->items[index], current->items[index + 1]);
        save();
    }
    return true;
}

void PlayerScreens::ensure_playlist_elements_registered()
{
    static bool registered = [] {
        static Rml::ElementInstancerGeneric<PlaylistArc> arc_instancer;
        static Rml::ElementInstancerGeneric<PlaylistDashedBorder> dashed_instancer;
        Rml::Factory::RegisterElementInstancer("playlistarc", &arc_instancer);
        Rml::Factory::RegisterElementInstancer("playlistdashed", &dashed_instancer);
        return true;
    }();
    (void)registered;
}

std::string PlayerScreens::playlist_drill_thumb(const av::sim::LobbyDrillEntry& entry)
{
    const av::sim::DrillFile* loaded = load_cached_drill(lobby_scene_cache_, data_, entry);
    if (!loaded) return {};
    av::sim::DrillFile tweaked_file = *loaded;
    av::sim::DrillTweaks tweaks;
    av::sim::AimRushPick rush;
    if (const auto tit = lobby_tweaks_.find(entry.code); tit != lobby_tweaks_.end()) tweaks = tit->second;
    if (const auto ait = lobby_aim_rush_.find(entry.code); ait != lobby_aim_rush_.end()) rush = ait->second;
    if (av::sim::is_aim_rush_card(entry.code)) av::sim::apply_aim_rush_picks(tweaked_file, rush);
    av::sim::apply_drill_tweaks(tweaked_file, tweaks);
    const av::sim::DrillPlan plan = av::sim::build_drill_plan(tweaked_file.doc);
    const std::string suffix = std::format("{}_t{}_{}_r{}_{}",
        entry.code, tweaks.seconds, tweaks.heads ? 1 : 0, rush.bots, rush.mirror ? 1 : 0);
    return ensure_drill_plan_png(lobby_cache_dir(), data_, plan, suffix, false);
}

void PlayerScreens::launch_playlist_round()
{
    const auto& code = playlist_queue_[playlist_index_].code;
    for (const auto& group : lobby_groups_) {
        if (group.code == code || std::ranges::any_of(group.versions, [&](const auto& v) { return v.code == code; })) {
            lobby_picks_.sel = group.key;
            lobby_picks_.ver[group.key] = code;
            break;
        }
    }
    lobby_groups_ = av::sim::build_lobby_groups(lobby_entries_, lobby_picks_.ver, lobby_picks_.at);
    sync_lobby_launch_config();
    playlist_recorded_ = false;
    playlist_card_hidden_ = false;
    action_ = MenuAction::start;
}

void PlayerScreens::advance_playlist()
{
    if (!playlist_running_) return;
    if (av::sim::playlist_advance(playlist_queue_, playlist_index_, playlist_round_)) {
        launch_playlist_round();
        return;
    }
    playlist_running_ = false;
    playlist_summary_ = true;
    playlist_selected_ = playlist_run_id_;
    try {
        const auto file = lobby_data_dir(menus_) / "es-playlist-runs-v1.json";
        nlohmann::json runs = nlohmann::json::array();
        if (std::filesystem::exists(file)) {
            runs = av::read_json(file);
            if (!runs.is_array()) throw std::runtime_error("Invalid playlist history");
        }
        nlohmann::json items = nlohmann::json::array();
        double total = 0;
        for (std::size_t i = 0; i < playlist_queue_.size(); ++i) {
            const auto& item = playlist_queue_[i];
            const auto entry = lobby_by_code_.find(item.code);
            const bool timed = entry != lobby_by_code_.end() && entry->second.timeBased;
            nlohmann::json scores = nlohmann::json::array();
            for (const auto score : playlist_scores_[i]) {
                if (score) { scores.push_back(*score); if (!timed) total += *score; }
                else scores.push_back(nullptr);
            }
            items.push_back({{"code", item.code}, {"name", entry == lobby_by_code_.end() ? item.code : entry->second.name},
                             {"timed", timed}, {"scores", scores}});
        }
        const auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        const auto at = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - playlist_started_).count();
        runs.insert(runs.begin(), {{"id", std::to_string(at)}, {"pid", playlist_selected_},
                    {"name", current == playlists_.end() ? std::string{} : current->name},
                    {"at", at}, {"secs", seconds}, {"total", total}, {"items", items}});
        while (runs.size() > 200) runs.erase(runs.size() - 1);
        std::filesystem::create_directories(file.parent_path());
        auto temp = file;
        temp += ".tmp";
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << runs.dump(2) << '\n';
        out.close();
        if (!out || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            throw std::runtime_error("Cannot save playlist history");
        }
        playlist_runs_ = std::move(runs);
    } catch (const std::exception& error) { menus_.error(error.what()); }
    lobby_picks_.map = "Playlists";
    menus_.set_screen(Screen::drills);
    update_ = true;
}

void PlayerScreens::update_playlist_results()
{
    if (!playlist_running_ || screen_ != Screen::results) return;
    ensure_playlist_elements_registered();
    if (!playlist_recorded_) {
        const auto& result = menus_.result_;
        const auto it = lobby_by_code_.find(playlist_queue_[playlist_index_].code);
        const bool timed = it != lobby_by_code_.end() && it->second.timeBased;
        playlist_prior_best_ = av::sim::playlist_best(
            playlist_drill_runs_, {playlist_queue_[playlist_index_].code}, timed);
        playlist_scores_[playlist_index_].push_back(timed
            ? (result.end_reason == "cleared" ? std::optional(result.seconds) : std::nullopt)
            : result.score);
        playlist_recorded_ = true;
        playlist_card_hidden_ = false;
        playlist_deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    }
    const double seconds = Menus::lobby_capture_view() == "playlist-result" ? 2.5 :
        std::chrono::duration<double>(playlist_deadline_ - std::chrono::steady_clock::now()).count();
    const auto remaining = std::max(0, static_cast<int>(std::ceil(seconds)));
    const double progress = playlist_auto_ ? av::sim::playlist_countdown_progress(seconds) : 1.0;

    auto* result_el = document_->GetElementById("playlist-result");
    if (!playlist_card_hidden_) {
        auto* arc_el = document_->GetElementById("pl-arc-fill");
        auto* num_el = document_->GetElementById("pl-ring-num");
        const std::string ring_text = playlist_auto_ ? std::to_string(remaining) : std::string("Go");
        if (arc_el && num_el) {
            arc_el->SetAttribute("progress", std::format("{:.6f}", progress));
            num_el->SetInnerRML(ring_text);
        } else {
            const auto& current = playlist_queue_[playlist_index_];
            const auto cur_it = lobby_by_code_.find(current.code);
            const bool cur_timed = cur_it != lobby_by_code_.end() && cur_it->second.timeBased;
            const std::string cur_name = cur_it == lobby_by_code_.end() ? current.code : cur_it->second.name;
            const auto score = playlist_scores_[playlist_index_].back();
            const std::string score_text = score
                ? (cur_timed ? std::format("{:.2f}s", *score) : format_score(*score, false))
                : std::string("-");

            std::string pb_html;
            if (score) {
                if (!playlist_prior_best_) {
                    pb_html = "<div class='pl-card-pb'>first score</div>";
                } else if (cur_timed ? (*score < *playlist_prior_best_) : (*score > *playlist_prior_best_)) {
                    const double delta = cur_timed ? (*playlist_prior_best_ - *score) : (*score - *playlist_prior_best_);
                    const std::string delta_str = cur_timed
                        ? std::format("-{:.2f}s", delta)
                        : std::format("+{}", format_score(delta, false));
                    pb_html = std::format("<div class='pl-card-pb'>new best {}</div>", delta_str);
                }
            }

            std::string segs_html;
            for (std::size_t i = 0; i < playlist_queue_.size(); ++i) {
                if (i < playlist_index_) {
                    segs_html += "<div class='pl-seg pl-seg-done'></div>";
                } else if (i == playlist_index_) {
                    const double frac = std::clamp(
                        static_cast<double>(playlist_round_ + 1) / std::max(1, playlist_queue_[i].rounds),
                        0.0, 1.0);
                    segs_html += std::format(
                        "<div class='pl-seg pl-seg-cur'><div class='pl-seg-fill' style='width: {:.1f}%;'></div></div>",
                        frac * 100.0);
                } else {
                    segs_html += "<div class='pl-seg'></div>";
                }
            }

            const bool again = playlist_round_ + 1 < current.rounds;
            const bool done = !again && playlist_index_ + 1 >= playlist_queue_.size();
            const auto& next = again ? current : done ? current : playlist_queue_[playlist_index_ + 1];
            const auto next_it = lobby_by_code_.find(next.code);
            const std::string next_name = done ? std::string("Results")
                : (next_it == lobby_by_code_.end() ? next.code : next_it->second.name);
            const std::string left_kicker = current.rounds > 1
                ? std::format("Finished · round {} of {}", playlist_round_ + 1, current.rounds)
                : std::string("Finished");

            std::string right_html;
            if (done) {
                right_html = "<div class='pl-card-kicker'>Next</div><h2 class='pl-card-title'>Results</h2>";
            } else {
                const std::string next_kicker = again
                    ? std::format("Again · round {} of {}", playlist_round_ + 2, current.rounds)
                    : std::format("Next · {} of {}", playlist_index_ + 2, playlist_queue_.size());
                const std::string next_thumb = next_it != lobby_by_code_.end()
                    ? playlist_drill_thumb(next_it->second)
                    : std::string{};
                const std::string thumb_html = next_thumb.empty()
                    ? "<div class='pl-card-th-box'></div>"
                    : std::format("<div class='pl-card-th-box'><img class='pl-card-th' src='/{}'/></div>", next_thumb);
                right_html = std::format(
                    "<div class='pl-card-kicker'>{}</div><h2 class='pl-card-title'>{}</h2>{}",
                    next_kicker, markup(next_name), thumb_html);
            }

            set_text(document_, "playlist-result", std::format(
                "<div class='pl-card'>"
                "<button action='pl-hide' class='pl-card-hide'><span>\u00d7</span></button>"
                "<div class='pl-card-seg'>{}</div>"
                "<div class='pl-card-in'>"
                "<div class='pl-card-left'><div class='pl-card-kicker'>{}</div><h2 class='pl-card-title'>{}</h2>"
                "<div class='pl-card-sc'>{}</div>{}</div>"
                "<div class='playlist-ring-wrap'>"
                "<playlistarc class='playlist-arc es-playlist-track' progress='1.0'></playlistarc>"
                "<playlistarc id='pl-arc-fill' class='playlist-arc es-red' progress='{:.6f}'></playlistarc>"
                "<button action='pl-next' class='playlist-ring'><span id='pl-ring-num'>{}</span></button>"
                "</div>"
                "<div class='pl-card-nx'>{}</div>"
                "</div>"
                "<div class='pl-card-ft'>"
                "<button action='pl-next' class='pl-card-ft-btn'><span class='pl-kbd'>Space</span><span>go now</span></button>"
                "<button action='retry' class='pl-card-ft-btn'><span class='pl-kbd'>R</span><span>retry</span></button>"
                "<button action='pl-stop' class='pl-card-ft-btn'><span class='pl-kbd'>Esc</span><span>stop playlist</span></button>"
                "</div>"
                "</div>",
                segs_html, left_kicker, markup(cur_name), score_text, pb_html,
                progress, ring_text, right_html));
        }
        if (result_el) result_el->SetClass("hidden", false);
    }
    if (playlist_auto_ && remaining == 0) advance_playlist();
}

bool PlayerScreens::handle_playlist_input(Rml::Element* element, bool commit)
{
    if (element->GetId() == "playlist-import") {
        if (!commit) return true;
        const auto* input = dynamic_cast<Rml::ElementFormControl*>(element);
        const auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
        const auto decoded = input ? av::sim::decode_playlist_share_code(input->GetValue()) : std::nullopt;
        if (current != playlists_.end() && current->items.empty() && decoded && !decoded->items.empty()) {
            current->items = decoded->items;
            if (current->name.starts_with("Playlist ")) current->name = decoded->name;
            av::sim::save_playlists(lobby_data_dir(menus_) / "es-playlists-v1.json", playlists_);
            playlist_editing_ = playlist_picking_ = false;
        } else menus_.error("Invalid playlist code");
        update_ = true;
        return true;
    }
    if (element->GetId() != "playlist-name") return false;
    if (!commit) return true;
    const auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
    const auto* input = dynamic_cast<Rml::ElementFormControl*>(element);
    if (current != playlists_.end() && input && !input->GetValue().empty()) {
        current->name = input->GetValue();
        av::sim::save_playlists(lobby_data_dir(menus_) / "es-playlists-v1.json", playlists_);
    }
    update_ = true;
    return true;
}

void PlayerScreens::handle_playlist_drag(Rml::Event& event)
{
    if (event.GetId() == Rml::EventId::Dragstart) {
        playlist_drag_index_ = -1;
        for (auto* el = event.GetTargetElement(); el; el = el->GetParentNode()) {
            if (el->HasAttribute("data-pl-index")) {
                playlist_drag_index_ = el->GetAttribute<int>("data-pl-index", -1);
                break;
            }
        }
        return;
    }
    if (event.GetId() != Rml::EventId::Dragend || playlist_drag_index_ < 0) return;
    int target = -1;
    for (auto* el = ui_.context().GetHoverElement(); el; el = el->GetParentNode()) {
        if (el->HasAttribute("data-pl-index")) { target = el->GetAttribute<int>("data-pl-index", -1); break; }
    }
    const auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
    if (current != playlists_.end() && target >= 0 &&
        static_cast<std::size_t>(target) < current->items.size() &&
        static_cast<std::size_t>(playlist_drag_index_) < current->items.size()) {
        auto item = current->items[playlist_drag_index_];
        current->items.erase(current->items.begin() + playlist_drag_index_);
        current->items.insert(current->items.begin() + target, std::move(item));
        av::sim::save_playlists(lobby_data_dir(menus_) / "es-playlists-v1.json", playlists_);
        update_ = true;
    }
    playlist_drag_index_ = -1;
}

void PlayerScreens::sync_lobby_launch_config()
{
    Menus::configure_lobby_capture({});
    DrillLaunchConfig cfg;
    const auto* group_it = [&]() -> const av::sim::LobbyDrillGroup* {
        for (const auto& g : lobby_groups_) {
            if (g.key == lobby_picks_.sel) return &g;
        }
        return nullptr;
    }();
    std::string code = group_it ? group_it->code : (menus_.drills_.empty() ? std::string{} : menus_.selected().id);
    if (!code.empty()) {
        for (std::size_t i = 0; i < menus_.drills_.size(); ++i) {
            if (menus_.drills_[i].id == code) {
                menus_.selected_ = i;
                break;
            }
        }
    }

    const auto entry_it = lobby_by_code_.find(code);
    if (entry_it != lobby_by_code_.end()) {
        const auto& entry = entry_it->second;
        const auto* df = load_cached_drill(lobby_scene_cache_, data_, entry);
        if (entry.buyMenu) {
            const auto l_it = lobby_loadouts_.find(code);
            const auto pick = l_it != lobby_loadouts_.end() ? l_it->second : av::sim::DrillLoadoutPick{};
            const auto guns = av::sim::resolve_start_guns(entry.weapon, pick);
            cfg.start_weapon = guns.first;
            cfg.secondary_weapon = guns.side;
            if (guns.main) cfg.primary_weapon = *guns.main;
        }
        if (const auto t_it = lobby_tweaks_.find(code); t_it != lobby_tweaks_.end()) {
            cfg.tweaks = t_it->second;
        }
        if (av::sim::is_aim_rush_card(code)) {
            const auto a_it = lobby_aim_rush_.find(code);
            cfg.aim_rush = a_it != lobby_aim_rush_.end() ? a_it->second : av::sim::AimRushPick{};
        }
        if (df) {
            const auto r_it = lobby_ranks_.find(code);
            const std::string picked = r_it != lobby_ranks_.end() ? r_it->second : std::string{};
            const auto info = av::sim::drill_rank_info(df->doc, entry.type, entry.fullName, picked);
            if (!info.rank.empty()) {
                cfg.rank_id = info.rank;
                for (std::size_t r = 0; r < rank_ids.size(); ++r) {
                    if (rank_ids[r] == info.rank) {
                        menus_.settings_.rank = static_cast<int>(r);
                        break;
                    }
                }
            }
        }
    }
    menus_.launch_config_ = std::move(cfg);
}

void PlayerScreens::update_lobby()
{
    lobby_load_state();

    if (auto* logo = document_->GetElementById("brand-logo")) {
        if (ui_.has_asset("local/aimval-logo.png")) {
            logo->SetAttribute("src", "/local/aimval-logo.png");
            logo->SetProperty("display", "inline-block");
        } else {
            logo->SetProperty("display", "none");
        }
    }
    set_text(document_, "ml-hours", std::format("Played {}", av::sim::format_hours_played(lobby_hours_.total)));

    const fs::path cache = lobby_cache_dir();

    // Ensure displayed selection exists cleanly inside the active filters.
    auto shown = av::sim::filter_and_sort_groups(
        lobby_groups_, lobby_by_code_, lobby_picks_.map, lobby_picks_.type,
        lobby_picks_.only, lobby_picks_.sort, lobby_search_);
    if (shown.empty() && !lobby_groups_.empty() &&
        (!lobby_picks_.type.empty() || !lobby_picks_.only.empty())) {
        // If filters match nothing, fall back cleanly only when map has no entries at all.
    }
    const av::sim::LobbyDrillGroup* active = nullptr;
    for (const auto* g : shown) {
        if (g->key == lobby_picks_.sel) {
            active = g;
            break;
        }
    }
    if (!active && !shown.empty()) {
        active = shown.front();
        lobby_picks_.sel = active->key;
    } else if (!active && !lobby_groups_.empty()) {
        for (const auto& g : lobby_groups_) {
            if (g.key == lobby_picks_.sel) {
                active = &g;
                break;
            }
        }
        if (!active) {
            active = &lobby_groups_.front();
            lobby_picks_.sel = active->key;
        }
    }

    const auto picker_items = av::sim::build_lobby_map_picker(
        lobby_groups_, lobby_by_code_, lobby_playlists_.enabled, lobby_playlists_.count);

    // Left Banner
    std::string active_map_id = "all";
    int active_map_count = static_cast<int>(lobby_groups_.size());
    for (const auto& item : picker_items) {
        if (!item.isCreate && ((lobby_picks_.map.empty() && item.id == "all") || item.label == lobby_picks_.map)) {
            active_map_id = item.id;
            active_map_count = item.count;
            break;
        }
    }
    if (auto* bimg = document_->GetElementById("ml-banner-img")) {
        bimg->SetAttribute("src", "/" + ensure_banner_png(cache, data_, active_map_id));
    }
    if (auto* bico = document_->GetElementById("ml-banner-icon")) {
        bico->SetAttribute("src", "/" + ensure_map_icon_png(cache, data_, active_map_id, false));
    }
    set_text(document_, "ml-banner-name", markup(lobby_picks_.map.empty() ? std::string("All maps") : lobby_picks_.map));
    set_text(document_, "ml-banner-count", lobby_picks_.map == "Playlists"
        ? format_count_word(active_map_count, "playlist", "playlists")
        : format_count_word(active_map_count, "drill", "drills"));

    // Type Tabs
    const auto tabs = av::sim::lobby_tabs_for_map(lobby_groups_, lobby_by_code_, lobby_picks_.map);
    if (!lobby_picks_.type.empty() && std::ranges::find(tabs, lobby_picks_.type) == tabs.end()) {
        lobby_picks_.type.clear();
        shown = av::sim::filter_and_sort_groups(
            lobby_groups_, lobby_by_code_, lobby_picks_.map, lobby_picks_.type,
            lobby_picks_.only, lobby_picks_.sort, lobby_search_);
        if (!shown.empty()) {
            active = shown.front();
            lobby_picks_.sel = active->key;
        }
    }
    std::string tabs_rml;
    auto add_tab = [&](std::string_view label, std::string_view value) {
        const bool on = lobby_picks_.type == value;
        tabs_rml += std::format(
            "<button action='ml-type' value='{}' class='ml-tab {}'>{}</button>",
            html_escape(value),
            on ? "ml-tab-on es-text es-red-bottom" : "es-muted es-line",
            markup(label));
    };
    add_tab("All", "");
    for (const auto& tab_label : tabs) {
        add_tab(tab_label, tab_label);
    }
    set_text(document_, "ml-tabs", tabs_rml);

    // Drill List
    std::string list_rml;
    for (const auto* g : shown) {
        const auto& entry = lobby_by_code_.at(g->code);
        const bool on = active && g->key == active->key;
        std::string sub;
        if (!entry.typeLabel.empty()) {
            sub += std::format("<span>{}</span>", markup(entry.typeLabel));
        }
        if (lobby_picks_.map.empty() && !entry.mapLabel.empty()) {
            sub += std::format("<span>{}</span>", markup(entry.mapLabel));
        }
        if (!entry.difficultyLabel.empty()) {
            sub += std::format("<span>{}</span>", markup(entry.difficultyLabel));
        }
        std::string right;
        if (!entry.bestDisplay.empty()) {
            right = std::format("<span class='ml-row-right es-soft'>{}</span>", markup(entry.bestDisplay));
        } else if (entry.isNew) {
            right = "<span class='ml-row-new es-red-2'>New</span>";
        }
        list_rml += std::format(
            "<button action='ml-sel' value='{}' class='ml-row {}'>"
            "<div class='ml-row-info'><div class='ml-row-title {}'>{}</div>"
            "<div class='ml-row-sub {}'>{}</div></div>{}</button>",
            html_escape(g->key),
            on ? "es-red-wash es-red-left" : "",
            on ? "es-text" : "es-soft",
            markup(g->name),
            on ? "es-soft" : "es-dim",
            sub,
            right);
    }
    if (list_rml.empty()) {
        list_rml = "<div class='ml-empty es-muted'>No drills match this filter.</div>";
    }
    set_text(document_, "ml-list", list_rml);

    // Bottom search + sort dropdown
    if (auto* sic = document_->GetElementById("ml-search-ic")) {
        sic->SetAttribute("src", "/" + ensure_tool_icon_png(cache, "search"));
    }
    if (auto* clr = document_->GetElementById("ml-search-clear")) {
        toggle_hidden(clr, lobby_search_.empty());
    }
    if (auto* schev = document_->GetElementById("ml-sort-chev")) {
        schev->SetAttribute("src", "/" + ensure_tool_icon_png(cache, lobby_menu_ == "sort" ? "chev-down" : "chev-up"));
    }
    std::string sort_label = "Recommended";
    for (const auto& [k, lbl] : kOnly) {
        if (lobby_picks_.only == k) sort_label = std::string(lbl);
    }
    if (lobby_picks_.only.empty()) {
        for (const auto& [k, lbl] : kSorts) {
            if (lobby_picks_.sort == k) sort_label = std::string(lbl);
        }
    }
    set_text(document_, "ml-sort-label", markup(sort_label));

    if (auto* smenu = document_->GetElementById("ml-sort-menu")) {
        toggle_hidden(smenu, lobby_menu_ != "sort");
        if (lobby_menu_ == "sort") {
            std::string menu_rml;
            for (const auto& [k, lbl] : kSorts) {
                const bool on = lobby_picks_.sort == k && lobby_picks_.only.empty();
                menu_rml += std::format(
                    "<button action='ml-sort' value='{}' class='ml-sort-opt {}'>{}</button>",
                    k, on ? "es-red-left es-red-wash es-text" : "es-soft", markup(lbl));
            }
            menu_rml += "<div class='ml-menu-sep es-line'></div>";
            for (const auto& [k, lbl] : kOnly) {
                const bool on = lobby_picks_.only == k;
                menu_rml += std::format(
                    "<button action='ml-only' value='{}' class='ml-sort-opt {}'>{}</button>",
                    k, on ? "es-red-left es-red-wash es-text" : "es-soft", markup(lbl));
            }
            smenu->SetInnerRML(menu_rml);
        }
    }

    // Slanted Map Picker Overlay
    auto* picker_el = document_->GetElementById("ml-picker");
    toggle_hidden(picker_el, lobby_menu_ != "map");
    if (lobby_menu_ == "map") {
        std::string fan_rml;
        const int total_rows = static_cast<int>(picker_items.size());
        std::string preview_id = "all";
        std::string preview_name = "All maps";
        int preview_count = static_cast<int>(lobby_groups_.size());
        const std::string target_label = lobby_hovered_map_.empty()
            ? (lobby_picks_.map.empty() ? std::string("All maps") : lobby_picks_.map)
            : lobby_hovered_map_;

        for (int i = 0; i < total_rows; ++i) {
            const auto& item = picker_items[i];
            const bool is_selected = item.isCreate
                ? false
                : ((lobby_picks_.map.empty() && item.id == "all") || lobby_picks_.map == item.label);
            const bool is_hover = (target_label == item.label) ||
                                  (item.isCreate && target_label == "Create");
            if (is_hover) {
                preview_id = item.id;
                preview_name = item.label;
                preview_count = item.count;
            }
            const std::string act = item.isCreate ? "ml-create" : "ml-map";
            const std::string val = item.isCreate ? std::string("create")
                                                  : (item.id == "all" ? std::string{} : item.label);
            const std::string strip_src = ensure_picker_strip_png(
                cache, data_, item.id, i, total_rows, is_selected || is_hover);
            const std::string ico_src = ensure_map_icon_png(
                cache, data_, item.id, item.isCreate || is_selected);
            const std::string count_html = item.isCreate
                ? std::string{}
                : std::format("<span class='ml-band-n es-soft'>{}</span>", item.count);
            fan_rml += std::format(
                "<button action='{}' value='{}' data-preview-map='{}' class='ml-band {}'>"
                "<img src='/{}' class='ml-band-bg'/>"
                "<img src='/{}' class='ml-band-ic'/>"
                "<span class='ml-band-nm {}'>{}</span>{}</button>",
                act, html_escape(val), html_escape(item.label),
                is_selected ? "es-red-left" : "",
                strip_src, ico_src,
                item.isCreate ? "es-red-2" : "es-text",
                markup(item.label), count_html);
        }
        set_text(document_, "ml-fan-list", fan_rml);
        if (auto* hbg = document_->GetElementById("ml-fan-head-bg")) {
            hbg->SetAttribute("src", "/" + ensure_picker_head_png(cache));
        }
        if (auto* simg = document_->GetElementById("ml-scene-img")) {
            simg->SetAttribute("src", "/" + ensure_picker_scene_png(cache, data_, preview_id));
        }
        if (auto* edge = document_->GetElementById("ml-fan-edge")) {
            edge->SetAttribute("src", "/" + ensure_picker_slash_png(cache));
        }
        set_text(document_, "ml-scene-title", markup(preview_name));
        set_text(document_, "ml-scene-count",
                 preview_id == "create" ? std::string("Scenario studio")
                                        : format_count_word(preview_count, "drill", "drills"));
    }

    update_playlists();
    if (lobby_picks_.map == "Playlists") return;

    // Active Drill Stage + Controls
    if (!active) {
        set_text(document_, "ml-title", "No drill");
        set_text(document_, "ml-facts", {});
        set_text(document_, "ml-vers", {});
        set_text(document_, "ml-tweaks", {});
        set_text(document_, "ml-gun-btn", {});
        set_text(document_, "ml-rank-step", {});
        sync_lobby_launch_config();
        return;
    }

    const auto& entry = lobby_by_code_.at(active->code);
    const av::sim::DrillFile* loaded = load_cached_drill(lobby_scene_cache_, data_, entry);
    av::sim::DrillFile tweaked_file;
    av::sim::DrillPlan plan;
    av::sim::DrillTweaks tweaks;
    av::sim::AimRushPick rush;
    if (const auto tit = lobby_tweaks_.find(entry.code); tit != lobby_tweaks_.end()) {
        tweaks = tit->second;
    }
    if (const auto ait = lobby_aim_rush_.find(entry.code); ait != lobby_aim_rush_.end()) {
        rush = ait->second;
    }

    if (loaded) {
        tweaked_file = *loaded;
        if (av::sim::is_aim_rush_card(entry.code)) {
            av::sim::apply_aim_rush_picks(tweaked_file, rush);
        }
        av::sim::apply_drill_tweaks(tweaked_file, tweaks);
        plan = av::sim::build_drill_plan(tweaked_file.doc);
    }

    if (auto* pimg = document_->GetElementById("ml-plan-img")) {
        const std::string suffix = std::format("{}_t{}_{}_r{}_{}",
            entry.code, tweaks.seconds, tweaks.heads ? 1 : 0, rush.bots, rush.mirror ? 1 : 0);
        pimg->SetAttribute("src", "/" + ensure_drill_plan_png(cache, data_, plan, suffix, lobby_full_map_));
    }

    // Title or Inline Rename input (Creator drills)
    if (lobby_renaming_ && entry.isCreator) {
        set_text(document_, "ml-title-row",
                 std::format("<input id='ml-rename-input' type='text' maxlength='55' value='{}' "
                             "class='ml-rename-input es-raised es-red-line es-text'/>",
                             html_escape(entry.fullName)));
    } else {
        set_text(document_, "ml-title-row",
                 std::format("<h1 id='ml-title' class='es-text'>{}</h1>", markup(active->name)));
    }

    // Facts & Icon Tools
    std::string facts_rml;
    if (plan.count > 0) {
        facts_rml += std::format("<span>{}</span>",
                                 format_count_word(plan.count, plan.people ? "bot" : "target",
                                                   plan.people ? "bots" : "targets"));
    }
    if (plan.spots > 0 && plan.spots != plan.count) {
        facts_rml += std::format("<span>{}</span>", format_count_word(plan.spots, "spot", "spots"));
    } else if (plan.moving) {
        facts_rml += "<span>Moving</span>";
    }
    if (!entry.bestDisplay.empty()) {
        facts_rml += std::format("<span>Best <b class='es-text'>{}</b></span>", markup(entry.bestDisplay));
    }
    const double played_s = [&]() {
        const auto it = lobby_hours_.codes.find(entry.code);
        return it != lobby_hours_.codes.end() ? it->second : 0.0;
    }();
    if (played_s >= 60.0) {
        facts_rml += std::format("<span>Played <b class='es-text'>{}</b></span>",
                                 markup(av::sim::format_hours_played(played_s)));
    }
    facts_rml += "<div class='ml-tools'>";
    if (plan.map && !plan.map->empty()) {
        facts_rml += std::format(
            "<button action='ml-full' class='ml-tool-btn {}'><img src='/{}' class='ml-tool-ic'/></button>",
            lobby_full_map_ ? "es-red-wash" : "",
            ensure_tool_icon_png(cache, "full", lobby_full_map_));
    }
    facts_rml += std::format(
        "<button action='ml-fav' class='ml-tool-btn'><img src='/{}' class='ml-tool-ic'/></button>",
        ensure_tool_icon_png(cache, "fav", entry.fav));
    facts_rml += std::format(
        "<button action='ml-stats' class='ml-tool-btn {}'><img src='/{}' class='ml-tool-ic'/></button>",
        lobby_stats_open_ ? "es-red-wash" : "",
        ensure_tool_icon_png(cache, "stats", lobby_stats_open_));
    if (entry.isCreator) {
        facts_rml += std::format(
            "<button action='ml-rename' class='ml-tool-btn {}'><img src='/{}' class='ml-tool-ic'/></button>",
            lobby_renaming_ ? "es-red-wash" : "",
            ensure_tool_icon_png(cache, "rename", lobby_renaming_));
    }
    facts_rml += "</div>";
    set_text(document_, "ml-facts", facts_rml);

    // Version Switch (Play / Explore or Easy / Hard)
    std::string vers_rml;
    if (active->versions.size() > 1) {
        for (const auto& ver : active->versions) {
            const bool on = ver.code == active->code;
            vers_rml += std::format(
                "<button action='ml-ver' value='{}' class='ml-ver-btn {}'>{}</button>",
                html_escape(ver.code),
                on ? "es-text es-red-bottom" : "es-muted es-line",
                markup(ver.label));
        }
    }
    set_text(document_, "ml-vers", vers_rml);

    // Per-drill Tweaks (Round length, Headshots only, Tracking, Aim Rush Bots & Mirror)
    std::string tweaks_rml;
    if (loaded && loaded->doc.rules.duration > 0.0) {
        const int def_sec = static_cast<int>(std::llround(loaded->doc.rules.duration));
        std::vector<int> lengths(av::sim::lobby_round_lengths.begin(), av::sim::lobby_round_lengths.end());
        if (std::ranges::find(lengths, def_sec) == lengths.end()) {
            lengths.push_back(def_sec);
            std::sort(lengths.begin(), lengths.end());
        }
        const int now = tweaks.seconds > 0 ? tweaks.seconds : def_sec;
        auto it = std::ranges::find(lengths, now);
        const int idx = it != lengths.end() ? static_cast<int>(it - lengths.begin()) : 0;
        const int prev_len = lengths[std::max(0, idx - 1)];
        const int next_len = lengths[std::min<int>(static_cast<int>(lengths.size()) - 1, idx + 1)];
        tweaks_rml += std::format(
            "<div class='ml-step'>"
            "<button action='ml-len' value='{}' class='ml-step-btn es-muted' {}>&lt;</button>"
            "<div class='ml-step-mid'><div class='ml-step-txt'>"
            "<span class='ml-step-val {}'>{}</span>"
            "<span class='ml-step-cap es-muted'>Round</span></div></div>"
            "<button action='ml-len' value='{}' class='ml-step-btn es-muted' {}>&gt;</button>"
            "</div>",
            prev_len, idx <= 0 ? "disabled" : "",
            now != def_sec ? "es-red-2" : "es-text",
            format_round_len(now),
            next_len, idx + 1 >= static_cast<int>(lengths.size()) ? "disabled" : "");
    }
    if (loaded && av::sim::heads_allowed(loaded->doc, entry.fullName)) {
        tweaks_rml += std::format(
            "<button action='ml-heads' class='ml-flag'>"
            "<span class='ml-step-val {}'>{}</span>"
            "<span class='ml-step-cap es-muted'>Headshots only</span></button>",
            tweaks.heads ? "es-red-2" : "es-text",
            tweaks.heads ? "On" : "Off");
    }
    const auto tr_kind = loaded ? av::sim::tracking_kind(loaded->doc) : av::sim::TrackingKind::none;
    if (tr_kind != av::sim::TrackingKind::none) {
        for (const auto& spec : kTrackSpecs) {
            if (tr_kind == av::sim::TrackingKind::air) {
                if (spec.key != "trSpeed" && spec.key != "trBots") continue;
            } else {
                if (spec.key == "trBots") continue;
            }
            const std::string& cur = spec.key == "trSpeed" ? tweaks.trSpeed
                : spec.key == "trDist" ? tweaks.trDist
                : spec.key == "trMove" ? tweaks.trMove
                : tweaks.trBots;
            const std::string_view now = cur.empty() ? spec.def : std::string_view(cur);
            int idx = 0;
            for (int i = 0; i < static_cast<int>(spec.choices.size()); ++i) {
                if (spec.choices[i].first == now) {
                    idx = i;
                    break;
                }
            }
            const int last_idx = static_cast<int>(spec.choices.size()) - 1;
            const auto prev_v = spec.choices[std::max(0, idx - 1)].first;
            const auto next_v = spec.choices[std::min(last_idx, idx + 1)].first;
            tweaks_rml += std::format(
                "<div class='ml-step'>"
                "<button action='ml-track' value='{}:{}' class='ml-step-btn es-muted' {}>&lt;</button>"
                "<div class='ml-step-mid'><div class='ml-step-txt'>"
                "<span class='ml-step-val {}'>{}</span>"
                "<span class='ml-step-cap es-muted'>{}</span></div></div>"
                "<button action='ml-track' value='{}:{}' class='ml-step-btn es-muted' {}>&gt;</button>"
                "</div>",
                spec.key, prev_v, idx <= 0 ? "disabled" : "",
                now != spec.def ? "es-red-2" : "es-text",
                spec.choices[idx].second, spec.label,
                spec.key, next_v, idx >= last_idx ? "disabled" : "");
        }
    }
    if (av::sim::is_aim_rush_card(entry.code)) {
        tweaks_rml += std::format(
            "<div class='ml-step'>"
            "<button action='ml-ar-bots' value='{}' class='ml-step-btn es-muted' {}>&lt;</button>"
            "<div class='ml-step-mid'><div class='ml-step-txt'>"
            "<span class='ml-step-val {}'>{}</span>"
            "<span class='ml-step-cap es-muted'>Bots</span></div></div>"
            "<button action='ml-ar-bots' value='{}' class='ml-step-btn es-muted' {}>&gt;</button>"
            "</div>"
            "<button action='ml-ar-mirror' class='ml-flag'>"
            "<span class='ml-step-val {}'>{}</span>"
            "<span class='ml-step-cap es-muted'>Mirror</span></button>",
            std::max(1, rush.bots - 1), rush.bots <= 1 ? "disabled" : "",
            rush.bots != 5 ? "es-red-2" : "es-text", rush.bots,
            std::min(5, rush.bots + 1), rush.bots >= 5 ? "disabled" : "",
            rush.mirror ? "es-red-2" : "es-text",
            rush.mirror ? "On" : "Off");
    }
    set_text(document_, "ml-tweaks", tweaks_rml);

    // Start Weapon button & 4-column popup
    auto* gun_btn = document_->GetElementById("ml-gun-btn");
    auto* gun_pop = document_->GetElementById("ml-gun-popup");
    const bool hide_gun = tr_kind != av::sim::TrackingKind::none || entry.weapon == "melee";
    if (gun_btn) {
        if (hide_gun) {
            gun_btn->SetProperty("display", "none");
        } else {
            gun_btn->SetProperty("display", "flex");
            const auto l_it = lobby_loadouts_.find(entry.code);
            const auto pick = l_it != lobby_loadouts_.end() ? l_it->second : av::sim::DrillLoadoutPick{};
            const auto guns = av::sim::resolve_start_guns(entry.weapon, pick);
            const std::string held = entry.buyMenu ? guns.first : entry.weapon;
            const std::string ico_rel = "local/equipment-icons/" + weapon_icon_name(held) + ".png";
            const std::string ico_tag = ui_.has_asset(ico_rel)
                ? std::format("<img src='/{}' class='ml-gun-ic'/>", ico_rel)
                : std::string{};
            const std::string sec_cap = (entry.buyMenu && guns.main && guns.side != guns.ownSide)
                ? std::format("Start + {}", av::sim::lobby_weapon_name(guns.side))
                : std::string("Start weapon");
            gun_btn->SetInnerRML(std::format(
                "{}<div class='ml-step-txt'><span class='ml-step-val {}'>{}</span>"
                "<span class='ml-step-cap es-muted'>{}</span></div>",
                ico_tag,
                lobby_menu_ == "gun" ? "es-red" : "es-text",
                av::sim::lobby_weapon_name(held),
                sec_cap));
        }
    }
    if (gun_pop) {
        const bool show_gun = lobby_menu_ == "gun" && !hide_gun && entry.buyMenu;
        toggle_hidden(gun_pop, !show_gun);
        if (show_gun) {
            const auto l_it = lobby_loadouts_.find(entry.code);
            const auto pick = l_it != lobby_loadouts_.end() ? l_it->second : av::sim::DrillLoadoutPick{};
            const auto guns = av::sim::resolve_start_guns(entry.weapon, pick);
            const std::string held = guns.first;
            const std::string secondary = guns.side;

            static const std::array<std::vector<GunGroup>, 4> cols{{
                {{"Sidearms", {"classic", "shorty", "frenzy", "ghost", "sheriff"}}, {"SMGs", {"stinger", "spectre"}}},
                {{"Shotguns", {"bucky", "judge"}}, {"Machine guns", {"ares", "odin"}}},
                {{"Rifles", {"bulldog", "guardian", "phantom", "vandal"}}},
                {{"Snipers", {"marshal", "outlaw", "operator"}}},
            }};
            std::string cols_rml = "<div class='ml-gun-cols'>";
            for (const auto& col : cols) {
                cols_rml += "<div class='ml-gun-col'>";
                for (const auto& grp : col) {
                    cols_rml += std::format("<div class='ml-gun-head es-muted'>{}</div>", grp.heading);
                    for (const auto w : grp.weapons) {
                        const bool is_on = (w == held || w == secondary);
                        const bool is_side = (w == secondary && guns.main && *guns.main != secondary);
                        const std::string ico = "local/equipment-icons/" + weapon_icon_name(w) + ".png";
                        const std::string img = ui_.has_asset(ico)
                            ? std::format("<img src='/{}' class='ml-gun-opt-ic'/>", ico)
                            : std::string{};
                        cols_rml += std::format(
                            "<button action='ml-gun' value='{}' class='ml-gun-opt es-control {}'>"
                            "<span>{}</span>{}{}</button>",
                            w, is_on ? "es-red-wash" : "",
                            av::sim::lobby_weapon_name(w),
                            is_side ? "<span class='ml-gun-side-tag es-muted'>Side</span>" : "",
                            img);
                    }
                }
                cols_rml += "</div>";
            }
            cols_rml += "</div>";
            const bool customized = !pick.gun.empty() || !pick.other.empty() || !pick.hold.empty();
            cols_rml += std::format(
                "<div class='ml-gun-foot'>"
                "<button action='ml-gun' value='reset' class='ml-gun-reset es-soft' {}>Use drill weapon</button>"
                "</div>",
                customized ? "" : "disabled");
            gun_pop->SetInnerRML(cols_rml);
        }
    }

    // Enemy Rank Stepper
    if (auto* rank_el = document_->GetElementById("ml-rank-step")) {
        if (tr_kind != av::sim::TrackingKind::none) {
            rank_el->SetProperty("display", "none");
        } else {
            rank_el->SetProperty("display", "flex");
            const auto r_it = lobby_ranks_.find(entry.code);
            const std::string picked = r_it != lobby_ranks_.end() ? r_it->second : std::string{};
            const auto info = loaded
                ? av::sim::drill_rank_info(loaded->doc, entry.type, entry.fullName, picked)
                : av::sim::RankEligibility{};
            const std::string rank_id = info.rank.empty() ? std::string("gold") : info.rank;
            int idx = 4;
            for (int i = 0; i < static_cast<int>(av::sim::lobby_rank_ids.size()); ++i) {
                if (av::sim::lobby_rank_ids[i] == rank_id) {
                    idx = i;
                    break;
                }
            }
            const std::string rank_lbl = info.eligible
                ? av::sim::lobby_rank_name(rank_id)
                : (info.made.empty() ? std::string("Target") : info.made);
            const std::string ico_rel = "studio/icons/ranks/" + rank_id + ".png";
            const std::string rank_img = (info.eligible && rank_id != "off" && ui_.has_asset(ico_rel))
                ? std::format("<img src='/{}' class='ml-step-ic'/>", ico_rel)
                : std::string{};
            const std::string rank_cls = "es-rank-" + rank_id;
            const auto prev_r = av::sim::lobby_rank_ids[std::max(0, idx - 1)];
            const auto next_r = av::sim::lobby_rank_ids[std::min(9, idx + 1)];
            const char* sub_cap = !info.healFrom.empty()
                ? "Instant heal"
                : (info.eligible ? "Enemy rank" : "Only you shoot");
            rank_el->SetInnerRML(std::format(
                "<button action='ml-rank' value='{}' class='ml-step-btn es-muted' {}>&lt;</button>"
                "<div class='ml-step-mid ml-rank-mid'>{}<div class='ml-step-txt'>"
                "<span class='ml-step-val {}'>{}</span>"
                "<span class='ml-step-cap es-muted'>{}</span></div></div>"
                "<button action='ml-rank' value='{}' class='ml-step-btn es-muted' {}>&gt;</button>",
                prev_r, (!info.eligible || idx <= 0) ? "disabled" : "",
                rank_img,
                info.eligible ? rank_cls : "es-muted",
                markup(rank_lbl),
                sub_cap,
                next_r, (!info.eligible || idx >= 9) ? "disabled" : ""));
        }
    }

    if (auto* go_ic = document_->GetElementById("ml-go-ic")) {
        go_ic->SetAttribute("src", "/" + ensure_tool_icon_png(cache, "go"));
    }

    // Stats Drawer
    auto* stats_el = document_->GetElementById("ml-stats");
    toggle_hidden(stats_el, !lobby_stats_open_);
    if (lobby_stats_open_) {
        // port: app/match-lobby.js runsOf and stats @91eb5be: every run oldest first, the chart
        // shows the last 20 and Best is taken over all runs.
        std::vector<av::sim::DrillHistory::RunSummary> all_runs;
        try {
            av::sim::DrillHistory history(menus_.settings_.profile_directory);
            all_runs = history.drill_runs(entry.code, 100000); // oldest to latest
        } catch (const std::exception&) {
        }
        const std::size_t shown_runs = std::min<std::size_t>(20, all_runs.size());
        const std::vector<av::sim::DrillHistory::RunSummary> runs(
            all_runs.end() - static_cast<std::ptrdiff_t>(shown_runs), all_runs.end());
        std::string stats_rml;
        const std::string sub = build_runs_summary_sub(shown_runs, all_runs.size(), played_s, &entry);
        stats_rml += std::format(
            "<div class='ml-stats-head'>"
            "<div class='ml-stats-title-wrap'>"
            "<h2 id='ml-stats-title' class='es-text'>{}</h2>"
            "<span id='ml-stats-meta' class='ml-stats-meta es-muted'>{}</span>"
            "</div>"
            "<button action='ml-stats-close' class='ml-tool-btn es-control'>"
            "<img src='/{}' class='ml-tool-ic'/></button></div>",
            markup(active->name), markup(sub), ensure_tool_icon_png(cache, "close"));

        if (!runs.empty()) {
            const bool timed = entry.timeBased;
            double best = timed ? all_runs.front().time : all_runs.front().score;
            for (const auto& r : all_runs) {
                const double v = timed ? r.time : r.score;
                best = timed ? std::min(best, v) : std::max(best, v);
            }
            const std::string chart_src = ensure_stats_chart_png(cache, entry.code, runs, timed, best);
            stats_rml += std::format(
                "<div class='ml-stats-chart-box es-stage'>"
                "<img src='/{}' class='ml-stats-chart-img'/>"
                "<div class='ml-chart-best'><span class='es-muted'>Best</span>"
                "<span class='es-red-2'>{}</span></div>"
                "{}"
                "</div>",
                chart_src,
                format_score(best, timed),
                runs.size() > 1
                    ? "<span class='ml-chart-old es-dim'>Oldest</span>"
                      "<span class='ml-chart-new es-dim'>Latest</span>"
                    : std::string{});

            stats_rml += "<div class='ml-stats-runs'>";
            for (auto it = runs.rbegin(); it != runs.rend(); ++it) {
                const std::string date = it->playedAt.size() >= 10 ? it->playedAt.substr(0, 10) : it->playedAt;
                stats_rml += std::format(
                    "<div class='ml-stats-run-row es-panel es-line'>"
                    "<span class='es-rank-{}'>{}</span>"
                    "<span class='es-text'>{}</span>"
                    "<span class='es-muted'>{:.1f} s</span>"
                    "<span class='es-dim'>{}</span></div>",
                    html_escape(it->rank),
                    markup(av::sim::lobby_rank_name(it->rank)),
                    format_score(timed ? it->time : it->score, timed),
                    it->time,
                    markup(date));
            }
            stats_rml += "</div>";
        }
        set_text(document_, "ml-stats-pan", stats_rml);
    }

    // Duels Slide-over Drawer
    toggle_hidden(document_->GetElementById("duels"), !lobby_duels_open_);
    if (auto* btn = document_->GetElementById("btn-duels-drawer")) {
        btn->SetClass("es-red-wash", lobby_duels_open_);
    }

    sync_lobby_launch_config();
}

bool PlayerScreens::handle_lobby_action(const std::string& action, Rml::Element* element)
{
    if (screen_ != Screen::drills) {
        return false;
    }
    const fs::path dir = lobby_data_dir(menus_);
    const std::string val = element->GetAttribute<Rml::String>("value", {});

    if (handle_playlist_action(action, element)) return true;

    if (action == "ml-toggle-map") {
        lobby_menu_ = (lobby_menu_ == "map") ? "" : "map";
        lobby_hovered_map_.clear();
        Menus::configure_lobby_capture({});
        return true;
    }
    if (action == "ml-toggle-sort") {
        lobby_menu_ = (lobby_menu_ == "sort") ? "" : "sort";
        return true;
    }
    if (action == "ml-toggle-gun") {
        lobby_menu_ = (lobby_menu_ == "gun") ? "" : "gun";
        return true;
    }
    if (action == "ml-toggle-duels") {
        lobby_duels_open_ = !lobby_duels_open_;
        lobby_menu_.clear();
        return true;
    }
    if (action == "ml-map") {
        if (!lobby_picks_.sel.empty()) {
            lobby_picks_.at[lobby_picks_.map] = lobby_picks_.sel;
        }
        lobby_picks_.map = val;
        lobby_search_.clear();
        if (auto* input = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("ml-search-input"))) input->SetValue("");
        lobby_picks_.type.clear();
        if (const auto it = lobby_picks_.at.find(lobby_picks_.map); it != lobby_picks_.at.end()) {
            lobby_picks_.sel = it->second;
        }
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-create") {
        lobby_menu_.clear();
        menus_.return_to_ = screen_;
        menus_.set_screen(Screen::creator);
        return true;
    }
    if (action == "ml-type") {
        lobby_picks_.type = val;
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-sort") {
        lobby_picks_.sort = val;
        lobby_picks_.only.clear();
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-only") {
        lobby_picks_.only = (lobby_picks_.only == val) ? "" : val;
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-search-clear") {
        lobby_search_.clear();
        if (auto* inp = dynamic_cast<Rml::ElementFormControlInput*>(document_->GetElementById("ml-search-input"))) {
            inp->SetValue("");
        }
        return true;
    }
    if (action == "ml-sel") {
        lobby_picks_.sel = val;
        lobby_picks_.at[lobby_picks_.map] = val;
        lobby_renaming_ = false;
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-ver") {
        lobby_picks_.ver[lobby_picks_.sel] = val;
        lobby_menu_.clear();
        av::sim::save_lobby_picks(dir / "lobby-picks.json", lobby_picks_);
        return true;
    }
    if (action == "ml-full") {
        lobby_full_map_ = !lobby_full_map_;
        return true;
    }
    if (action == "ml-stats") {
        lobby_stats_open_ = !lobby_stats_open_;
        lobby_menu_.clear();
        return true;
    }
    if (action == "ml-stats-close") {
        lobby_stats_open_ = false;
        Menus::configure_lobby_capture({});
        return true;
    }
    if (action == "ml-fav") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            auto& favs = menus_.settings_.favorites;
            if (!std::erase(favs, g.code)) {
                favs.push_back(g.code);
            }
            menus_.save();
            break;
        }
        return true;
    }
    if (action == "ml-rename") {
        lobby_renaming_ = !lobby_renaming_;
        return true;
    }
    if (action == "ml-len") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            const auto& entry = lobby_by_code_.at(g.code);
            const auto* df = load_cached_drill(lobby_scene_cache_, data_, entry);
            const int def_sec = df ? static_cast<int>(std::llround(df->doc.rules.duration)) : 0;
            int chosen = 0;
            try { chosen = std::stoi(val); } catch (...) { return true; }
            auto& t = lobby_tweaks_[g.code];
            t.seconds = (chosen == def_sec) ? 0 : chosen;
            t = av::sim::clean_drill_tweaks(t);
            av::sim::save_drill_tweaks(dir / "drill-tweaks.json", lobby_tweaks_);
            break;
        }
        return true;
    }
    if (action == "ml-heads") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            auto& t = lobby_tweaks_[g.code];
            t.heads = !t.heads;
            t = av::sim::clean_drill_tweaks(t);
            av::sim::save_drill_tweaks(dir / "drill-tweaks.json", lobby_tweaks_);
            break;
        }
        return true;
    }
    if (action == "ml-track") {
        const auto colon = val.find(':');
        if (colon == std::string::npos) return true;
        const std::string key = val.substr(0, colon);
        const std::string v = val.substr(colon + 1);
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            auto& t = lobby_tweaks_[g.code];
            if (key == "trSpeed") t.trSpeed = v;
            else if (key == "trDist") t.trDist = v;
            else if (key == "trMove") t.trMove = v;
            else if (key == "trBots") t.trBots = v;
            t = av::sim::clean_drill_tweaks(t);
            av::sim::save_drill_tweaks(dir / "drill-tweaks.json", lobby_tweaks_);
            break;
        }
        return true;
    }
    if (action == "ml-ar-bots") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            int n = 5;
            try { n = std::stoi(val); } catch (...) {}
            auto& p = lobby_aim_rush_[g.code];
            p.bots = n;
            p = av::sim::clean_aim_rush_pick(p);
            av::sim::save_aim_rush_picks(dir / "aim-rush.json", lobby_aim_rush_);
            break;
        }
        return true;
    }
    if (action == "ml-ar-mirror") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            auto& p = lobby_aim_rush_[g.code];
            p.mirror = !p.mirror;
            p = av::sim::clean_aim_rush_pick(p);
            av::sim::save_aim_rush_picks(dir / "aim-rush.json", lobby_aim_rush_);
            break;
        }
        return true;
    }
    if (action == "ml-gun") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            const auto& entry = lobby_by_code_.at(g.code);
            const auto next = av::sim::toggle_start_gun(entry.weapon, lobby_loadouts_[g.code], val);
            if (next == av::sim::DrillLoadoutPick{}) {
                lobby_loadouts_.erase(g.code);
            } else {
                lobby_loadouts_[g.code] = next;
            }
            av::sim::save_drill_loadouts(dir / "start-weapons.json", lobby_loadouts_);
            if (val == "reset") {
                lobby_menu_.clear();
            }
            break;
        }
        return true;
    }
    if (action == "ml-rank") {
        for (const auto& g : lobby_groups_) {
            if (g.key != lobby_picks_.sel) continue;
            if (av::sim::is_lobby_rank(val)) {
                lobby_ranks_[g.code] = val;
                av::sim::save_enemy_ranks(dir / "enemy-ranks.json", lobby_ranks_);
            }
            break;
        }
        return true;
    }
    if (action == "ml-start" || action == "quick-start") {
        lobby_menu_.clear();
        sync_lobby_launch_config();
        if (!menus_.drills_.empty()) {
            action_ = MenuAction::start;
        }
        return true;
    }

    return false;
}

bool PlayerScreens::handle_lobby_input(Rml::Element* element, bool commit_or_enter)
{
    if (screen_ != Screen::drills || !element) {
        return false;
    }
    if (handle_playlist_input(element, commit_or_enter)) return true;
    const std::string& id = element->GetId();
    if (id == "ml-search-input") {
        auto* inp = dynamic_cast<Rml::ElementFormControl*>(element);
        if (!inp) return false;
        lobby_search_ = inp->GetValue();
        update_ = true;
        return true;
    }
    if (id == "ml-rename-input") {
        if (!commit_or_enter) {
            return true;
        }
        auto* inp = dynamic_cast<Rml::ElementFormControl*>(element);
        std::string next_name = inp ? inp->GetValue() : std::string{};
        std::string trimmed;
        bool last_space = true;
        for (unsigned char ch : next_name) {
            if (std::isspace(ch)) {
                if (!last_space) trimmed.push_back(' ');
                last_space = true;
            } else {
                trimmed.push_back(static_cast<char>(ch));
                last_space = false;
            }
        }
        while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
        lobby_renaming_ = false;
        if (!trimmed.empty()) {
            for (const auto& g : lobby_groups_) {
                if (g.key != lobby_picks_.sel) continue;
                const auto& entry = lobby_by_code_.at(g.code);
                if (!entry.isCreator) break;
                const fs::path file = creator_folder() / entry.file;
                try {
                    auto j = av::read_json(file);
                    if (j.contains("item") && j["item"].is_object()) {
                        j["item"]["name"] = trimmed;
                    }
                    j["name"] = trimmed;
                    std::ofstream out(file, std::ios::binary | std::ios::trunc);
                    out << j.dump(2);
                    menus_.refresh_creator_drills();
                } catch (const std::exception&) {
                }
                break;
            }
        }
        update_ = true;
        return true;
    }
    return false;
}

bool PlayerScreens::handle_lobby_keydown(Rml::Event& event)
{
    if (screen_ != Screen::drills) {
        return false;
    }
    const auto key = static_cast<Rml::Input::KeyIdentifier>(
        event.GetParameter("key_identifier", 0));
    if (key == Rml::Input::KI_ESCAPE) {
        if (lobby_renaming_) {
            lobby_renaming_ = false;
            update_ = true;
            event.StopPropagation();
            return true;
        }
        if (lobby_stats_open_) {
            lobby_stats_open_ = false;
            update_ = true;
            event.StopPropagation();
            return true;
        }
        if (lobby_duels_open_) {
            lobby_duels_open_ = false;
            update_ = true;
            event.StopPropagation();
            return true;
        }
        if (!lobby_menu_.empty()) {
            lobby_menu_.clear();
            update_ = true;
            event.StopPropagation();
            return true;
        }
    }
    return false;
}

void PlayerScreens::handle_lobby_hover(Rml::Element* element)
{
    if (screen_ != Screen::drills || lobby_menu_ != "map" || !element) {
        return;
    }
    for (auto* el = element; el; el = el->GetParentNode()) {
        if (el->HasAttribute("data-preview-map")) {
            const std::string label = el->GetAttribute<Rml::String>("data-preview-map", {});
            if (label != lobby_hovered_map_) {
                lobby_hovered_map_ = label;
                const fs::path cache = lobby_cache_dir();
                const auto items = av::sim::build_lobby_map_picker(
                    lobby_groups_, lobby_by_code_, lobby_playlists_.enabled, lobby_playlists_.count);
                for (const auto& item : items) {
                    if (item.label == label || (item.isCreate && label == "Create")) {
                        if (auto* simg = document_->GetElementById("ml-scene-img")) {
                            simg->SetAttribute("src", "/" + ensure_picker_scene_png(cache, data_, item.id));
                        }
                        set_text(document_, "ml-scene-title", markup(item.label));
                        set_text(document_, "ml-scene-count",
                                 item.id == "create" ? std::string("Scenario studio")
                                                     : format_count_word(item.count, "drill", "drills"));
                        break;
                    }
                }
            }
            return;
        }
    }
}

} // namespace aimval
