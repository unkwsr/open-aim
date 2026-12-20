#include "menus.hpp"

#include "av/core/json.hpp"
#include "av/platform/window.hpp"
#include "av/sim/scene_doc.hpp"
#include "creator_map.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <stdexcept>

namespace aimval {

Menus::Menus(std::filesystem::path file, PlayerSettings settings,
             std::optional<std::string> movement_ruleset)
    : path_(std::move(file)), settings_(std::move(settings)),
      session_movement_ruleset_(std::move(movement_ruleset)),
      ui_prefs_(load_ui_preferences(ui_preferences_path(path_)))
{
    const auto data = av::executable_folder() / "data";
    settings_.profile_directory = path_.parent_path();
    const auto catalog = av::read_json(data / "ui/drills.json");
    for (const auto& row : catalog) {
        drills_.push_back({
            row.at("id"),
            row.at("name"),
            row.at("map"),
            row.at("type"),
            row.at("weapon"),
            row.at("file"),
            row.value("playCount", std::int64_t{0}),
            row.value("sort", std::int64_t{0}),
            row.value("description", std::string{}),
            row.value("buyMenu", true),
            row.value("duration", 0.0),
            row.value("trackNoFire", false),
            false,
        });
    }
    drills_.push_back({
        "aimval-arena", "Arena targets", "", "aim", "vandal", "arena.json",
        0, 9999, {}, true, 0.0, false, false
    });
    catalog_size_ = drills_.size();
    refresh_creator_drills();
}

MenuAction Menus::draw()
{
    // Results stay up (the play-test loop ends the session two seconds later); anything else
    // that is not a round ends the session.
    switch (screen_) {
    case Screen::playing:
    case Screen::results:
        return MenuAction::none;
    case Screen::drills:
    case Screen::pause:
        break;
    }
    return MenuAction::quit;
}

void Menus::escape()
{
    if (screen_ == Screen::playing) {
        screen_ = Screen::pause;
    }
}

void Menus::set_language(std::string_view code)
{
    ui_prefs_.language = normalize_locale(code);
}

void Menus::results(DrillResult result)
{
    result_ = result;
    screen_ = Screen::results;
}

void Menus::select_drill(std::string_view file)
{
    const auto found = std::ranges::find(drills_, file, &Drill::file);
    if (found == drills_.end()) {
        throw std::runtime_error("Unknown drill file: " + std::string(file));
    }
    selected_ = static_cast<std::size_t>(found - drills_.begin());
}

void Menus::refresh_creator_drills()
{
    // Creator exports are ordinary lobby drill files saved under
    // %APPDATA%/AimVal/creator. They play through the same loader.
    const auto previous = drills_.size() > selected_ ? drills_[selected_].file : std::string();
    drills_.resize(catalog_size_);
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(creator_folder(), error)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") {
            continue;
        }
        try {
            const auto drill = av::sim::load_drill(entry.path());
            std::string type = std::string(av::sim::to_string(drill.item.type));
            drills_.push_back({
                drill.item.shareCode,
                drill.item.name,
                drill.doc.environment.map.value_or(""),
                type,
                drill.doc.rules.weapon,
                entry.path().filename().string(),
                0,
                0,
                drill.item.description,
                drill.doc.rules.extras.value("buyMenu", true) && drill.doc.rules.weapon != "melee",
                drill.doc.rules.duration,
                drill.doc.rules.extras.value("trackNoFire", false),
                true,
            });
        } catch (const std::exception&) {
            // A half-written or hand-edited export is skipped.
            continue;
        }
    }
    if (!previous.empty()) {
        const auto found = std::ranges::find(drills_, previous, &Drill::file);
        if (found != drills_.end()) {
            selected_ = static_cast<std::size_t>(found - drills_.begin());
        }
    }
    if (selected_ >= drills_.size()) {
        selected_ = 0;
    }
}

}
