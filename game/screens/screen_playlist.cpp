#include "player_screens.hpp"

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <random>

namespace aimval {
namespace {

std::string format_playlist_int(double value)
{
    const auto rounded = static_cast<long long>(std::llround(value));
    const std::string digits = std::to_string(std::abs(rounded));
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
    }
    if (rounded < 0) out.insert(out.begin(), '-');
    return out;
}

} // namespace

void PlayerScreens::update_playlists()
{
    const bool active = lobby_picks_.map == "Playlists";
    document_->GetElementById("playlist-stage")->SetClass("hidden", !active);
    document_->GetElementById("playlist-foot")->SetClass("hidden", !active);
    document_->GetElementById("ml-plan-img")->SetClass("hidden", active);
    document_->GetElementById("ml-foot")->SetClass("hidden", active);
    if (!active) return;
    ensure_playlist_elements_registered();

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
        const bool on = p.id == playlist_selected_;
        list += std::format(
            "<button action='pl-select' value='{}' class='ml-row {}'><div class='ml-row-info'>"
            "<div class='ml-row-title {}'>{}</div>"
            "<div class='ml-row-sub {}'><span>{}</span><span>{} min</span></div>"
            "</div>{}</button>",
            p.id, on ? "es-red-wash es-red-left" : "",
            on ? "es-text" : "es-soft", markup(p.name),
            on ? "es-soft" : "es-dim",
            av::sim::playlist_plural(static_cast<int>(p.items.size()), "drill"),
            av::sim::playlist_minutes(p),
            best > 0 ? std::format("<span class='ml-row-right es-soft'>{}</span>", format_playlist_int(best)) : std::string{});
    }
    list += "<button action='pl-new' class='ml-row es-control'>+ New playlist</button>";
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
            const std::string thumb = entry != lobby_by_code_.end() ? playlist_drill_thumb(entry->second) : std::string{};
            const std::string thumb_html = thumb.empty()
                ? "<div class='playlist-thumb-box'></div>"
                : std::format("<div class='playlist-thumb-box'><img class='playlist-thumb' src='/{}'/></div>", thumb);
            stage += std::format(
                "<div class='playlist-row'><span class='playlist-num'>{}</span>{}"
                "<div class='playlist-info'><div class='playlist-name'>{}</div></div>"
                "<span class='es-text'>{}</span></div>",
                i + 1, thumb_html, markup(name),
                best ? (timed ? std::format("{:.2f}s", *best) : format_playlist_int(*best)) : std::string("-"));
        }
        stage += "</div>";
        set_text(document_, "playlist-stage", stage);
        set_text(document_, "playlist-foot", std::format(
            "<div class='ml-who'><div class='ml-title-row'><h1 class='es-text'>{} done</h1></div></div>"
            "<div class='ml-act'><button action='pl-summary-back' class='es-control'>Back to playlist</button></div>",
            markup(current->name)));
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
                stage += std::format("<button action='pl-pick-map' value='{}' class='playlist-row es-control'>{}</button>",
                                     index++, std::format("{} ({})", markup(map), count));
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
        const std::string grip_src = ensure_tool_icon_png(lobby_cache_dir(), "grip");
        for (std::size_t i = 0; i < current->items.size(); ++i) {
            const auto& item = current->items[i];
            const auto it = lobby_by_code_.find(item.code);
            const bool found = it != lobby_by_code_.end();
            const std::string title = found ? it->second.name : std::string("Missing drill");
            std::string sub;
            if (found) {
                if (!it->second.mapLabel.empty() && !it->second.typeLabel.empty()) {
                    sub = std::format("{} · {}", it->second.mapLabel, it->second.typeLabel);
                } else {
                    sub = !it->second.mapLabel.empty() ? it->second.mapLabel : it->second.typeLabel;
                }
            } else {
                sub = item.code;
            }
            const std::string thumb = found ? playlist_drill_thumb(it->second) : std::string{};
            const std::string thumb_html = thumb.empty()
                ? "<div class='playlist-thumb-box'></div>"
                : std::format("<div class='playlist-thumb-box'><img class='playlist-thumb' src='/{}'/></div>", thumb);
            stage += std::format(
                "<div class='playlist-row {}' data-pl-index='{}'>"
                "<span class='playlist-grip' data-pl-index='{}'><img class='playlist-grip-ic' src='/{}'/></span>"
                "<span class='playlist-num'>{}</span>"
                "{}"
                "<div class='playlist-info'><div class='playlist-name'>{}</div><div class='playlist-sub'>{}</div></div>"
                "<div class='playlist-step'>"
                "<button action='pl-less' value='{}' class='playlist-step-btn'><span>-</span></button>"
                "<span class='playlist-step-val'>{}</span>"
                "<button action='pl-more' value='{}' class='playlist-step-btn'><span>+</span></button>"
                "</div>"
                "<button action='pl-remove' value='{}' class='playlist-rm'><span>\u00d7</span></button>"
                "</div>",
                found ? "" : "is-gone", i, i, grip_src, i + 1, thumb_html,
                markup(title), markup(sub),
                i, av::sim::playlist_plural(item.rounds, "round"), i, i);
        }
        stage += std::format(
            "<button action='pl-pick' class='playlist-addrow'>"
            "<playlistdashed class='playlist-addrow-border'></playlistdashed>"
            "{}</button>",
            current->items.empty() ? "+ Add your first drill" : "+ Add drill");
    }
    stage += "</div>";
    set_text(document_, "playlist-stage", stage);
    const std::string go_src = ensure_tool_icon_png(lobby_cache_dir(), "go");
    if (playlist_running_ && playlist_paused_ && current->id == playlist_run_id_) {
        set_text(document_, "playlist-foot", std::format(
            "<div class='ml-who'><div class='ml-title-row'><h1 class='es-text'>{}</h1></div>"
            "<div class='ml-facts es-muted'><span>Paused</span></div></div>"
            "<div class='ml-act'>"
            "<button action='pl-cancel' class='es-control'>Stop</button>"
            "<button action='pl-skip' class='es-control'>Skip drill</button>"
            "<button action='pl-finish' class='es-control'>Finish</button>"
            "<button action='pl-resume' class='ml-go es-primary'><img class='ml-go-ic' src='/{}'/><span>Resume</span></button></div>",
            markup(current->name), go_src));
        return;
    }
    int rounds = 0;
    for (const auto& item : current->items) rounds += item.rounds;
    double best = 0;
    for (const auto& run : playlist_runs_) {
        if (run.is_object() && run.contains("pid") && run["pid"].is_string() && run["pid"] == current->id &&
            run.contains("total") && run["total"].is_number()) best = std::max(best, run["total"].get<double>());
    }
    std::string name = playlist_editing_
        ? "<input id='playlist-name' class='ml-rename-input es-raised es-red-line es-text' maxlength='40'/>"
        : std::format("<h1 class='es-text'>{}</h1>", markup(current->name));
    std::string facts = std::format(
        "<span>{}</span><span>{}</span><span>about {} min</span>",
        av::sim::playlist_plural(static_cast<int>(current->items.size()), "drill"),
        av::sim::playlist_plural(rounds, "round"),
        av::sim::playlist_minutes(*current));
    if (best > 0) {
        facts += std::format("<span class='playlist-best'><span>Best</span><b class='es-text'>{}</b></span>",
                             format_playlist_int(best));
    }
    const auto foot = std::format(
        "<div class='ml-who'><div class='ml-title-row'>{}</div><div class='ml-facts es-muted'>{}</div></div>"
        "<div class='ml-act'><button action='pl-edit' class='es-control'>{}</button>"
        "<button action='pl-share' class='es-control'>Share code</button><button action='pl-delete' class='es-control'>{}</button>"
        "<button action='pl-auto' class='es-control'>Auto next: {}</button><button action='pl-shuffle' class='es-control'>Shuffle: {}</button>"
        "<button action='pl-start' class='ml-go es-primary'><img class='ml-go-ic' src='/{}'/><span>Start playlist</span></button></div>",
        name, facts,
        playlist_editing_ ? "Done" : "Edit", playlist_delete_pending_ ? "Confirm delete" : "Delete",
        current->autoNext ? "On" : "Off", current->shuffle ? "On" : "Off", go_src);
    set_text(document_, "playlist-foot", foot);
    if (auto* input = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("playlist-name"))) {
        input->SetValue(current->name);
    }
}

} // namespace aimval
