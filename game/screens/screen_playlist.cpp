#include "player_screens.hpp"

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <random>

namespace aimval {

void PlayerScreens::update_playlists()
{
    const bool active = lobby_picks_.map == "Playlists";
    document_->GetElementById("playlist-stage")->SetClass("hidden", !active);
    document_->GetElementById("playlist-foot")->SetClass("hidden", !active);
    document_->GetElementById("ml-plan-img")->SetClass("hidden", active);
    document_->GetElementById("ml-foot")->SetClass("hidden", active);
    if (!active) return;

    auto current = std::ranges::find(playlists_, playlist_selected_, &av::sim::Playlist::id);
    if (current == playlists_.end() && !playlists_.empty()) {
        current = playlists_.begin();
        playlist_selected_ = current->id;
    }
    std::string list;
    auto query = lobby_search_;
    std::ranges::transform(query, query.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& p : playlists_) {
        auto name = p.name;
        std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (!query.empty() && name.find(query) == std::string::npos) continue;
        double best = 0;
        for (const auto& run : playlist_runs_) {
            if (run.is_object() && run.contains("pid") && run["pid"].is_string() && run["pid"] == p.id &&
                run.contains("total") && run["total"].is_number()) best = std::max(best, run["total"].get<double>());
        }
        list += std::format("<button action='pl-select' value='{}' class='ml-row {}'><div class='ml-row-info'>"
                            "<div class='ml-row-title es-text'>{}</div><div class='ml-row-sub es-soft'>"
                            "{} drills | {} min</div></div><span class='es-soft'>{}</span></button>",
                            p.id, p.id == playlist_selected_ ? "es-red-wash es-red-left" : "",
                            markup(p.name), p.items.size(), av::sim::playlist_minutes(p),
                            best ? std::format("{:.0f}", best) : std::string{});
    }
    list += "<button action='pl-new' class='ml-row es-control'>New playlist</button>";
    set_text(document_, "ml-list", list);
    set_text(document_, "ml-tabs", {});

    if (current == playlists_.end()) {
        set_text(document_, "playlist-stage", "<div class='playlist-empty'><h2>No playlists yet</h2>"
                 "<button action='pl-new' class='es-primary'>New playlist</button></div>");
        set_text(document_, "playlist-foot", {});
        return;
    }
    if (playlist_summary_) {
        std::string stage = "<div class='playlist-list'>";
        for (std::size_t i = 0; i < playlist_queue_.size(); ++i) {
            const auto& item = playlist_queue_[i];
            const auto entry = lobby_by_code_.find(item.code);
            const auto name = entry == lobby_by_code_.end() ? item.code : entry->second.name;
            const bool timed = entry != lobby_by_code_.end() && entry->second.timeBased;
            std::optional<double> best;
            for (const auto score : playlist_scores_[i]) {
                if (score && (!best || (timed ? *score < *best : *score > *best))) best = score;
            }
            stage += std::format("<div class='playlist-row es-line'><span class='playlist-name'>{}</span><span>{}</span></div>",
                                 markup(name), best ? std::format("{:.2f}", *best) : std::string("-"));
        }
        stage += "</div>";
        set_text(document_, "playlist-stage", stage);
        set_text(document_, "playlist-foot", std::format(
            "<h1>{} done</h1><button action='pl-summary-back' class='es-control'>Back to playlist</button>", markup(current->name)));
        return;
    }
    std::string stage = "<div class='playlist-list'>";
    if (playlist_picking_) {
        stage += "<button action='pl-pick-done' class='es-control'>Done</button>";
        if (current->items.empty())
            stage += "<input id='playlist-import' class='es-input' placeholder='Paste playlist code and press Enter'/>";
        if (playlist_pick_map_.empty()) {
            std::map<std::string, int> maps;
            for (const auto& g : lobby_groups_) {
                if (const auto entry = lobby_by_code_.find(g.code); entry != lobby_by_code_.end()) ++maps[entry->second.mapLabel];
            }
            int index = 0;
            for (const auto& [map, count] : maps) {
                stage += std::format("<button action='pl-pick-map' value='{}' class='playlist-row es-control'>{} ({})</button>",
                                     index++, markup(map), count);
            }
        } else {
            stage += "<button action='pl-pick-map' value='' class='es-control'>All maps</button>";
            for (const auto& g : lobby_groups_) {
                const auto entry = lobby_by_code_.find(g.code);
                if (entry == lobby_by_code_.end() || entry->second.mapLabel != playlist_pick_map_) continue;
                const bool chosen = std::ranges::any_of(current->items, [&](const auto& i) { return i.code == g.code; });
                stage += std::format("<button action='pl-add' value='{}' class='playlist-row es-control'>{} {}</button>",
                                     g.code, markup(g.name), chosen ? "Remove" : "Add");
            }
        }
    } else {
        for (std::size_t i = 0; i < current->items.size(); ++i) {
            const auto& item = current->items[i];
            const auto it = lobby_by_code_.find(item.code);
            const auto name = it == lobby_by_code_.end() ? item.code : it->second.name;
            const bool timed = it != lobby_by_code_.end() && it->second.timeBased;
            const auto best = av::sim::playlist_best(playlist_drill_runs_, {item.code}, timed);
            stage += std::format("<div class='playlist-row es-line' data-pl-index='{}'>"
                "<span class='playlist-grip' data-pl-index='{}'>Move</span><span class='playlist-name'>{}</span><span>{}</span>"
                "<button action='pl-up' value='{}' class='es-control'>Up</button>"
                "<button action='pl-down' value='{}' class='es-control'>Down</button>"
                "<button action='pl-less' value='{}' class='es-control'>-</button><span>{} rounds</span>"
                "<button action='pl-more' value='{}' class='es-control'>+</button>"
                "<button action='pl-remove' value='{}' class='es-control'>Remove</button></div>",
                i, i, markup(name), best ? (timed ? std::format("{:.2f}s", *best) : std::format("{:.0f}", *best)) : std::string{},
                i, i, i, item.rounds, i, i);
        }
        stage += "<button action='pl-pick' class='es-control'>Add drill</button>";
    }
    stage += "</div>";
    set_text(document_, "playlist-stage", stage);
    if (playlist_running_ && playlist_paused_ && current->id == playlist_run_id_) {
        set_text(document_, "playlist-foot", std::format(
            "<div class='ml-who'><h1>{}</h1><span>Paused</span></div><div class='ml-act'>"
            "<button action='pl-cancel' class='es-control'>Stop</button>"
            "<button action='pl-skip' class='es-control'>Skip drill</button>"
            "<button action='pl-finish' class='es-control'>Finish</button>"
            "<button action='pl-resume' class='es-primary'>Resume</button></div>", markup(current->name)));
        return;
    }
    int rounds = 0;
    for (const auto& item : current->items) rounds += item.rounds;
    std::string name = playlist_editing_
        ? "<input id='playlist-name' class='es-input' maxlength='40'/>"
        : std::format("<h1>{}</h1>", markup(current->name));
    const auto foot = std::format("<div class='ml-who'>{}<div class='ml-facts es-muted'>{} drills | {} rounds | "
        "about {} min</div></div><div class='ml-act'><button action='pl-edit' class='es-control'>{}</button>"
        "<button action='pl-share' class='es-control'>Share code</button><button action='pl-delete' class='es-control'>{}</button>"
        "<button action='pl-auto' class='es-control'>Auto next: {}</button><button action='pl-shuffle' class='es-control'>Shuffle: {}</button>"
        "<button action='pl-start' class='es-primary'>Start playlist</button></div>",
        name, current->items.size(), rounds, av::sim::playlist_minutes(*current),
        playlist_editing_ ? "Done" : "Edit", playlist_delete_pending_ ? "Confirm delete" : "Delete",
        current->autoNext ? "On" : "Off", current->shuffle ? "On" : "Off");
    set_text(document_, "playlist-foot", foot);
    if (auto* input = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("playlist-name"))) {
        input->SetValue(current->name);
    }
}

} // namespace aimval
