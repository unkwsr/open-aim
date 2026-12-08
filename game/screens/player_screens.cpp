#include "player_screens.hpp"
#include "duel_preview.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/net/map_assets.hpp"
#include "av/sim/scene_doc.hpp"
#include "updates.hpp"

#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>

#include "av/platform/window.hpp"
#include "av/render/d3d11_renderer.hpp"

#include <RmlUi/Core.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace aimval {
namespace {

constexpr std::array<const char*, 5> type_names{"All types", "Aim", "Hold", "Flash", "Moment"};
constexpr std::array<std::string_view, 5> type_ids{"", "aim", "hold", "flash", "moment"};
constexpr std::array<const char*, 9> ranks{
    "Iron", "Bronze", "Silver", "Gold", "Platinum", "Diamond", "Ascendant", "Immortal", "Radiant"
};
constexpr std::array<const char*, 9> rank_classes{
    "es-rank-iron", "es-rank-bronze", "es-rank-silver", "es-rank-gold", "es-rank-platinum",
    "es-rank-diamond", "es-rank-ascendant", "es-rank-immortal", "es-rank-radiant"
};

std::filesystem::path preference_file(std::filesystem::path settings)
{
    return settings.replace_extension(".imgui-ui");
}

std::string title_case(std::string_view text)
{
    std::string result(text);
    bool cap = true;
    for (char& ch : result) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if (ch == '-' || ch == '_' || ch == ' ') {
            ch = ' ';
            cap = true;
        } else if (cap) {
            ch = static_cast<char>(std::toupper(uch));
            cap = false;
        } else {
            ch = static_cast<char>(std::tolower(uch));
        }
    }
    return result;
}

std::string type_label(std::string_view id)
{
    for (size_t i = 1; i < type_ids.size(); ++i) {
        if (type_ids[i] == id) {
            return type_names[i];
        }
    }
    return title_case(id);
}

std::string verdict_label(std::string_view end_reason)
{
    if (end_reason == "cleared") {
        return "Cleared";
    }
    if (end_reason == "died") {
        return "Eliminated";
    }
    if (end_reason == "time") {
        return "Time's up";
    }
    return "Results";
}

const char* document_name(Screen screen)
{
    switch (screen) {
    case Screen::drills: return "ui/screens/lobby.rml";
    case Screen::settings: return "ui/screens/settings.rml";
    case Screen::collection: return "ui/screens/collection.rml";
    case Screen::agent_picker: return "ui/screens/agent_picker.rml";
    case Screen::creator: return "ui/screens/creator.rml";
    case Screen::pause: return "ui/screens/pause.rml";
    case Screen::results: return "ui/screens/results.rml";
    case Screen::loading: return "ui/screens/loading.rml";
    case Screen::connecting: return "ui/screens/loading.rml";
    case Screen::online: return "ui/screens/online.rml";
    case Screen::duel_lobby: return "ui/screens/duel_lobby.rml";
    case Screen::servers: return "ui/screens/servers.rml";
    case Screen::online_hud: return "ui/screens/online_hud.rml";
    case Screen::duel_setups: return "ui/screens/duel_setups.rml";
    case Screen::combat_report: return "ui/screens/combat_report.rml";
    case Screen::match_overlay: return "ui/screens/match_overlay.rml";
    case Screen::buy_menu: return "ui/screens/buy_menu.rml";
    case Screen::duel_summary: return "ui/screens/duel_summary.rml";
    default: throw std::logic_error("No RmlUi document for this screen");
    }
}

}

std::string PlayerScreens::markup(std::string_view plain)
{
    return Rml::StringUtilities::EncodeRml(Rml::String(plain));
}

void PlayerScreens::update_combat_report()
{
    if (!document_) {
        return;
    }
    const auto& r = menus_.combat_report();
    set_text(document_, "cr-killer-agent", markup(r.killer_agent_name));
    set_text(document_, "cr-killer-name", markup(r.killer_player_name));
    set_text(document_, "cr-killer-hp", markup(combat_killer_status(r)));
    set_text(document_, "cr-killer-weapon", markup(r.killer_weapon_name));

    const bool has_decal = has_asset("/ui/hud/combat_report/decal_corner.png");
    for (const char* id : {"cr-decal-left", "cr-decal-right"}) {
        if (auto* el = document_->GetElementById(id)) {
            el->SetProperty("display", has_decal ? "inline-block" : "none");
        }
    }
    const bool has_doll = has_asset("/ui/hud/combat_report/paperdoll_head.png") &&
                          has_asset("/ui/hud/combat_report/paperdoll_body.png") &&
                          has_asset("/ui/hud/combat_report/paperdoll_legs.png");

    std::string rows;
    for (const auto& opp : r.opponents) {
        const auto portrait = combat_report_agent_texture(opp.agent_id);
        const auto weapon = combat_report_weapon_texture(opp.weapon_id);
        const auto portrait_rml = !has_asset(portrait)
            ? std::string()
            : std::format("<img class='cr-opp-portrait' src='{}'/>", portrait);
        const auto weapon_rml = !has_asset(weapon)
            ? std::string()
            : std::format("<img class='cr-opp-weapon' src='{}'/>", weapon);
        const auto hit_class = [](int hits) { return hits > 0 ? " cr-doll-hit" : ""; };
        const auto doll_rml = [&](const char* side_cls, const CombatHitBreakdown& hits) {
            if (!has_doll) {
                return std::string();
            }
            return std::format(
                "<div class='cr-doll {}'>"
                "<img class='cr-doll-head{}' src='/ui/hud/combat_report/paperdoll_head.png'/>"
                "<img class='cr-doll-body{}' src='/ui/hud/combat_report/paperdoll_body.png'/>"
                "<img class='cr-doll-legs{}' src='/ui/hud/combat_report/paperdoll_legs.png'/>"
                "</div>",
                side_cls, hit_class(hits.head), hit_class(hits.body), hit_class(hits.legs));
        };
        rows += std::format(
            "<div class='cr-row'>"
            "<div class='cr-bar-out'></div>"
            "<div class='cr-dmg-out'>{}</div>"
            "<div class='cr-hits-group'>"
            "<div class='cr-hit-nums'><span>{}</span><span>{}</span><span>{}</span></div>"
            "{}</div>"
            "<div class='cr-center'>{}<div class='cr-opp-meta'>{}<span class='cr-opp-name'>{}</span></div></div>"
            "<div class='cr-hits-group'>{}"
            "<div class='cr-hit-nums'><span>{}</span><span>{}</span><span>{}</span></div>"
            "</div>"
            "<div class='cr-dmg-in'>{}</div>"
            "<div class='cr-bar-in'></div>"
            "</div>",
            std::lround(opp.damage_dealt),
            opp.hits_dealt.head, opp.hits_dealt.body, opp.hits_dealt.legs,
            doll_rml("cr-doll-out", opp.hits_dealt),
            portrait_rml, weapon_rml, markup(opp.player_name),
            doll_rml("cr-doll-in", opp.hits_taken),
            opp.hits_taken.head, opp.hits_taken.body, opp.hits_taken.legs,
            std::lround(opp.damage_taken));
    }
    set_text(document_, "cr-body", rows);
}

void PlayerScreens::update_duel_summary()
{
    const auto& summary = menus_.duel_summary_;
    if (!document_ || !summary) return;
    const bool in_party = !menus_.party_state.is_null();
    document_->GetElementById("summary-rematch")->SetProperty("display", in_party ? "block" : "none");
    set_text(document_, "summary-leave", in_party ? "Back to lobby" : "Back to menu");
    const auto ms = [](std::optional<double> value) {
        return value ? std::format("{:.0f} ms", *value) : std::string("-");
    };
    const auto percent = [](std::optional<double> value) {
        return value ? std::format("{:.0f}%", *value * 100) : std::string("-");
    };
    const auto yes_no = [](std::optional<bool> value) {
        if (!value) return std::string("-");
        return *value ? std::string("Yes") : std::string("No");
    };
    set_text(document_, "summary-score", std::format("{} - {}", summary->wins, summary->losses));
    set_text(document_, "summary-map",
             markup(summary->map.empty() ? "Duel" : menus_.map_name(summary->map)));
    set_text(document_, "summary-opponent", markup(summary->opponent));
    set_text(document_, "summary-scenes", std::format("{}", summary->scenes));
    set_text(document_, "summary-won", std::format("{}", summary->wins));
    set_text(document_, "summary-lost", std::format("{}", summary->losses));
    set_text(document_, "summary-skipped", std::format("{}", summary->skipped));
    set_text(document_, "summary-reaction", ms(summary->reactionMs));
    set_text(document_, "summary-ttk", ms(summary->timeToKillMs));
    set_text(document_, "summary-first-shot", percent(summary->firstShotAccuracy));
    set_text(document_, "summary-counter-strafe", percent(summary->counterStrafeRate));
    set_text(document_, "summary-damage-dealt", std::format("{:.0f}", summary->damageDealt / 100.0));
    set_text(document_, "summary-damage-taken", std::format("{:.0f}", summary->damageTaken / 100.0));
    set_text(document_, "summary-hits", std::format("{} / {} / {}", summary->hits[0],
                                                   summary->hits[1], summary->hits[2]));
    set_text(document_, "summary-win-rate",
             summary->scenes ? std::format("{:.0f}%", 100.0 * summary->wins / summary->scenes)
                             : std::string("-"));
    std::string rows;
    for (const auto& round : summary->rounds) {
        const auto result = round.skipped ? std::string("Skipped")
            : round.won ? std::string("Won")
            : round.outcome == av::sim::DuelOutcome::timeout ? std::string("Draw")
            : round.outcome == av::sim::DuelOutcome::trade ? std::string("Trade")
            : round.outcome == av::sim::DuelOutcome::abandoned ? std::string("Abandoned")
            : std::string("Lost");
        const auto result_class = round.won ? "es-green"
            : round.skipped || round.outcome == av::sim::DuelOutcome::timeout ? "es-muted"
            : "es-red-2";
        const auto scene = !round.sceneId.empty() ? markup(round.sceneId)
            : std::format("Scene {}", round.scene);
        rows += std::format(
            "<div class='summary-round-row es-line'><span>{}</span>"
            "<span class='{}'>{}</span><span>{}</span><span>{}</span>"
            "<span>{}</span><span>{}</span><span>{}</span></div>",
            scene, result_class, result,
            round.skipped ? std::string("-")
                : std::format("{:.0f}/{:.0f}", round.damageDealt / 100.0,
                              round.damageTaken / 100.0),
            round.skipped ? std::string("-") : ms(round.reactionMs),
            round.skipped ? std::string("-") : ms(round.timeToKillMs),
            round.skipped ? std::string("-") : yes_no(round.firstShotHit),
            round.skipped ? std::string("-") : yes_no(round.counterStrafe));
    }
    set_text(document_, "summary-rounds",
             rows.empty() ? "<div class='duel-panel-empty es-muted'>No scenes recorded</div>"
                          : rows);
}

void PlayerScreens::set_text(Rml::ElementDocument* doc, const char* id, const std::string& rml)
{
    if (!doc) {
        return;
    }
    if (auto* element = doc->GetElementById(id)) {
        element->SetInnerRML(rml);
    }
}

bool has_imgui_preference(const std::filesystem::path& settings)
{
    std::error_code error;
    return !settings.empty() && std::filesystem::is_regular_file(preference_file(settings), error);
}

void Menus::save_menu_backend()
{
    if (path_.empty()) {
        return;
    }
    try {
        auto preference = preference_file(path_);
        if (!use_rml_) {
            std::filesystem::create_directories(preference.parent_path());
            std::ofstream file(preference, std::ios::app);
            if (!file) {
                throw std::runtime_error("Could not open menu preference");
            }
        } else {
            std::filesystem::remove(preference);
        }
    } catch (const std::exception&) {
        use_rml_ = !has_imgui_preference(path_);
        error_ = "Could not save menu preference.";
    }
}

PlayerScreens::PlayerScreens(Menus& menus, const av::D3D11Renderer& renderer)
    : menus_(menus), ui_(renderer.device(), renderer.context(), av::executable_folder() / "data"),
      data_(av::executable_folder() / "data"),
      i18n_(I18nCatalog::load(data_, menus.ui_prefs_.language)),
      catalog_(CollectionCatalog::load(data_))
{
    register_creator_detail_element();
}

void PlayerScreens::reload_locale()
{
    i18n_ = I18nCatalog::load(data_, menus_.ui_prefs_.language);
    update_ = true;
}

std::string PlayerScreens::creator_place() const
{
    return creator_.value("place", std::string("range"));
}

std::string PlayerScreens::tr(std::string_view text) const
{
    return i18n_.translate(text);
}

std::string PlayerScreens::t(std::string_view text) const
{
    return markup(tr(text));
}

std::string PlayerScreens::cover(const std::string& id) const
{
    if (id.empty()) {
        return {};
    }
    const auto key = "aim-maps/" + id + ".cover.webp";
    return ui_.has_asset(key) ? "/" + key : std::string{};
}

bool PlayerScreens::matches(const Drill& drill) const
{
    return (menus_.map_ == 0 || drill.map == menus_.maps_[menus_.map_]) &&
           (menus_.type_ == 0 || drill.type == type_ids[menus_.type_]) &&
           (!menus_.only_favorites_ ||
            std::ranges::find(menus_.settings_.favorites, drill.id) !=
                menus_.settings_.favorites.end());
}

void PlayerScreens::ensure_selection_matches()
{
    if (menus_.drills_.empty()) {
        return;
    }
    if (menus_.selected_ < menus_.drills_.size() && matches(menus_.selected())) {
        return;
    }
    if (const auto first = std::ranges::find_if(menus_.drills_,
            [this](const Drill& drill) { return matches(drill); });
        first != menus_.drills_.end()) {
        menus_.selected_ = size_t(first - menus_.drills_.begin());
    }
}

void PlayerScreens::apply_translations()
{
    if (!document_) {
        return;
    }
    const auto translate_id = [&](const char* id, std::string_view fallback) {
        set_text(document_, id, t(fallback));
    };
    if (screen_ == Screen::drills) {
        translate_id("brand-title", "VALORANT Training");
        translate_id("quick-start", "Quick start");
        translate_id("nav-creator", "Creator");
        translate_id("nav-collection", "Collection");
        translate_id("nav-settings", "Settings");
        translate_id("nav-quit", "Quit");
    } else if (screen_ == Screen::loading) {
        translate_id("loading-status", "Loading map and drill");
        translate_id("loading-phase", "Preparing");
    } else if (screen_ == Screen::pause) {
        translate_id("pause-title", "Paused");
        translate_id("btn-resume", "Resume");
        translate_id("btn-retry", "Restart");
        translate_id("btn-agent", "Pick your agent");
        translate_id("btn-settings", "Settings");
        translate_id("btn-finish", "End round");
        translate_id("btn-leave", "Back to lobby");
    } else if (screen_ == Screen::results) {
        translate_id("lbl-score", "Score");
        translate_id("lbl-time", "Time");
        translate_id("lbl-hit-rate", "Hit rate");
        translate_id("lbl-kills", "Kills");
        translate_id("lbl-records", "Rank records");
        translate_id("btn-retry", "Play again");
        translate_id("btn-leave", "Drills");
    } else if (screen_ == Screen::match_overlay) {
        translate_id("match-overlay-title", "Match");
        translate_id("btn-overlay-resume", "Resume");
        translate_id("btn-overlay-settings", "Settings");
        translate_id("btn-overlay-leave", "Leave");
    } else if (screen_ == Screen::buy_menu) {
        translate_id("buy-title", "Buy");
        translate_id("buy-close", "Close");
    } else if (screen_ == Screen::settings) {
        translate_id("settings-title", "Settings");
        translate_id("nav-back", "Back");
        translate_id("nav-lobby", "Drills");
        translate_id("nav-collection", "Collection");
        translate_id("st-rail-note", "Saved on this PC");
    } else if (screen_ == Screen::collection) {
        translate_id("col-title", "Collection");
        translate_id("nav-lobby", "Drills");
        translate_id("nav-settings", "Settings");
        translate_id("nav-quit", "Quit");
    } else if (screen_ == Screen::agent_picker) {
        translate_id("ap-title", "Pick your agent");
        translate_id("ap-close", "Close");
        translate_id("ap-hint", "1 / 2 / 3 or click to pick, N or Esc to close");
    }
}

void PlayerScreens::update_online()
{
    std::string maps, ranks, weapons = "<option value='any'>Any</option>";
    for (const auto& map : menus_.maps_) {
        if (av::net::map_assets(map)) {
            maps += std::format("<option value='{}'>{}</option>", markup(map),
                                markup(menus_.map_name(map)));
        }
    }
    for (const auto rank : rank_ids) {
        ranks += std::format("<option value='{}'>{}</option>", rank, title_case(rank));
    }
    set_text(document_, "room-map", maps);
    set_text(document_, "room-rank", ranks);
    const auto rules = av::read_json(data_ / "rulesets/duels.json");
    for (const auto& tier : rules.at("loadouts")) {
        const auto label = tier.at("name").get<std::string>();
        for (const auto& entry : tier.at("weapons")) {
            const auto weapon = entry.get<std::string>();
            weapons += std::format("<option value='{}' {}>{} / {}</option>",
                markup(weapon), weapon == "vandal" ? "selected='selected'" : "",
                markup(label), markup(title_case(weapon)));
        }
    }
    set_text(document_, "room-weapon", weapons);
}

void PlayerScreens::draw_online_hud(const av::D3D11Renderer& renderer, const std::string& status)
{
    if (room_status_ != status) {
        room_status_ = status;
        update_ = true;
    }
    (void)draw(renderer, Screen::online_hud, false, fov_, reflex_available_);
}

bool PlayerScreens::has_asset(std::string_view virtual_path) const
{
    if (virtual_path.empty()) {
        return false;
    }
    const auto rel = virtual_path.front() == '/' ? virtual_path.substr(1) : virtual_path;
    return av::FileLayers::from_content(data_).resolve(std::filesystem::path(rel)).has_value();
}

void PlayerScreens::update_duel_lobby()
{
    const auto& lobby = menus_.party_state;
    if (lobby.is_null()) return;
    const auto map = lobby.at("map").get<std::string>();
    const auto image = cover(map);
    set_text(document_, "duel-map", std::format(
        "{}<div class='duel-map-label es-scrim'><strong>{}</strong><span class='es-soft'>{}</span></div>",
        image.empty() ? "" : std::format("<img src='{}'/>", markup(image)),
        markup(lobby.at("mapName").get<std::string>()),
        markup(title_case(lobby.at("weapon").get<std::string>()))));
    set_text(document_, "match-code", markup(lobby.at("code").get<std::string>()));
    const auto& players = lobby.at("players");
    const bool host = lobby.value("host", false);
    const auto& bot = lobby.at("bot");
    const auto show_seconds = [&](const char* key, std::string_view fallback) {
        const auto& seconds = lobby.at(key);
        return seconds.is_null() ? std::string(fallback) : seconds.dump();
    };
    auto* settings = document_->GetElementById("duel-settings");
    const auto revision = lobby.at("revision").get<int>();
    if (settings && settings->GetAttribute<int>("revision", -1) != revision) {
        settings->SetAttribute("revision", revision);
        const int scenes = lobby.at("scenes").get<int>();
        if (host) {
            const auto option = [](std::string_view id, std::string_view label, bool selected) {
                return std::format("<option value='{}'{}>{}</option>", markup(id),
                    selected ? " selected='selected'" : "", markup(label));
            };
            const auto field = [](std::string_view id, std::string_view title, std::string content) {
                return std::format("<div class='duel-settings-field'><label for='{}'>{}</label>{}</div>",
                    id, title, content);
            };
            const auto select = [&](std::string_view id, std::string_view title, std::string options) {
                return field(id, title, std::format("<select class='es-control' id='{}'>{}</select>",
                    id, options));
            };
            auto maps = option("random", "Random", map == "random");
            for (const auto id : av::sim::upstream_map_ids()) {
                maps += option(id, menus_.map_name(std::string(id)), map == id);
            }
            const auto weapon = lobby.at("weapon").get<std::string>();
            std::string weapons = option("any", "Any", weapon == "any");
            std::string counts;
            for (const auto& [tier, list] : menus_.duel_weapon_tiers_) {
                for (const auto& id : list) weapons += option(id, title_case(id), weapon == id);
                weapons += option("random-" + tier, "Random from " + tier, weapon == "random-" + tier);
            }
            for (const int count : {0, 50, 100, 200}) {
                const auto id = std::to_string(count);
                counts += option(id, count ? id : "Unlimited", count == scenes);
            }
            const auto timing = [&](const char* id, const char* title, const char* key) {
                return field(id, title, std::format(
                    "<input class='es-input' id='{}' type='text' maxlength='12' "
                    "placeholder='Scene default' value='{}'/>", id, show_seconds(key, "")));
            };
            auto controls = select("party-map", "Map", std::move(maps)) +
                select("party-weapon", "Weapon", std::move(weapons)) +
                select("party-scenes", "Scenes", std::move(counts));
            if (players.size() == 1) {
                auto ranks = option("", "Off", bot.is_null());
                for (const auto id : rank_ids) {
                    ranks += option(id, title_case(id),
                        !bot.is_null() && bot.get_ref<const std::string&>() == id);
                }
                controls += select("party-bot", "Solo bot rank", std::move(ranks));
            }
            controls += timing("party-freeze", "Freeze (s)", "freezeSeconds") +
                        timing("party-limit", "Time limit (s)", "timeLimitSeconds");
            controls += "<div class='duel-actions'><button action='party-timing' "
                        "class='es-control'>Apply timing</button>";
            if (players.size() == 2)
                controls += "<button action='party-kick' class='es-control'>Kick guest</button>";
            settings->SetInnerRML("<div class='duel-settings'>" + controls + "</div></div>");
        } else {
            settings->SetInnerRML(std::format(
                "<div class='duel-settings es-soft'>Scenes: {}<br/>Freeze (s): {}<br/>"
                "Time limit (s): {}</div>",
                scenes ? std::to_string(scenes) : "Unlimited",
                show_seconds("freezeSeconds", "Scene default"),
                show_seconds("timeLimitSeconds", "Scene default")));
        }
    }
    set_text(document_, "duel-count", std::format("{}/2 players", players.size()));
    static constexpr std::array<const char*, 8> color_names{
        "Purple", "Blue", "Cyan", "Green", "Yellow", "Orange", "Pink", "Red"};
    static constexpr std::array<const char*, 8> color_hexes{
        "#B35DFF", "#3DA4F6", "#2EC6D3", "#89CA63", "#DECB37", "#EA8F5B", "#D780DC", "#ED499D"};
    std::string roster;
    bool ready = false;
    int own_color = std::clamp(menus_.settings_.duel_color, 0, 7);
    for (const auto& player : players) {
        const bool you = player.at("you") == true;
        const bool member_ready = player.at("ready") == true;
        const int seat_color = std::clamp(player.value("color", 0), 0, 7);
        if (you) {
            ready = member_ready;
            own_color = seat_color;
        }
        roster += std::format(
            "<div class='duel-seat es-raised'><span class='duel-seat-name'>"
            "<span class='duel-swatch' style='background-color: {};'></span>"
            "<span class='duel-seat-label'>{}{}</span></span>"
            "<span class='duel-seat-state {}'>{}</span></div>",
            color_hexes[seat_color],
            markup(player.at("name").get<std::string>()), you ? " (you)" : "",
            member_ready ? "es-green" : "es-muted", member_ready ? "Ready" : "Not ready");
    }
    if (!bot.is_null()) {
        roster += std::format("<div class='duel-seat es-raised'>{} bot</div>",
            markup(title_case(bot.get<std::string>())));
    } else if (players.size() == 1) {
        roster += "<div class='duel-seat es-stage es-muted'>Open slot</div>";
    }
    set_text(document_, "duel-roster", roster);
    std::string colors_markup;
    for (int i = 0; i < 8; ++i) {
        colors_markup += std::format(
            "<button action='duel-color' index='{}' class='es-control duel-color-btn {}'>"
            "<span class='duel-swatch' style='background-color: {};'></span>{}</button>",
            i, own_color == i ? "es-red-wash" : "", color_hexes[i], color_names[i]);
    }
    set_text(document_, "duel-colors", colors_markup);
    set_text(document_, "duel-preview",
             duel_preview_markup(own_color, has_asset("/ui/hud/combat_report/agent_kayo.png")));
    set_text(document_, "party-ready", ready ? "Unready" : "Ready");
}

std::string PlayerScreens::lobby_row(const nlohmann::json& entry) const
{
    const auto map = entry.at("map").get<std::string>();
    const auto image = cover(map);
    return std::format(
            "<div class='server-row es-raised'>{}<div class='server-map'><strong>{}</strong>"
            "<span class='es-muted'>{}</span></div>"
            "<span class='server-count es-soft'>{}/2</span>"
            "<button action='join-server' code='{}' class='es-primary'>Join</button></div>",
            image.empty() ? "" : std::format("<img class='server-thumb' src='{}'/>", markup(image)),
            markup(entry.at("name").get<std::string>()),
            markup(title_case(entry.at("weapon").get<std::string>())),
            entry.at("count").get<int>(), markup(entry.at("code").get<std::string>()));
}

void PlayerScreens::update_servers()
{
    const auto& rooms = menus_.servers;
    std::string rows;
    for (const auto& entry : rooms) rows += lobby_row(entry);
    if (rows.empty()) {
        rows = rooms.is_null() ? "<div class='server-empty es-muted'>Finding lobbies...</div>"
                               : "<div class='server-empty es-muted'>No open duel lobbies</div>";
    }
    set_text(document_, "server-list", rows);
}

void PlayerScreens::initialize_duel_panel()
{
    const auto select = [&](const char* id) -> Rml::ElementFormControlSelect& {
        return *static_cast<Rml::ElementFormControlSelect*>(document_->GetElementById(id));
    };
    auto& maps = select("panel-map");
    maps.Add("Random", "random");
    for (const auto id : av::sim::upstream_map_ids()) {
        maps.Add(markup(menus_.map_name(std::string(id))), std::string(id));
    }
    maps.SetValue(menus_.settings_.duel_map);
    auto& weapons = select("panel-weapon");
    weapons.Add("Any", "any");
    for (const auto& [tier, list] : menus_.duel_weapon_tiers_) {
        for (const auto& weapon : list) weapons.Add(markup(title_case(weapon)), weapon);
        weapons.Add(markup("Random from " + tier), "random-" + tier);
    }
    weapons.SetValue(menus_.settings_.duel_weapon);
    auto& bots = select("panel-bot-rank");
    for (const auto rank : rank_ids) bots.Add(title_case(rank), std::string(rank));
    bots.SetValue(std::string(rank_ids.at(menus_.settings_.duel_bot_rank)));
    static_cast<Rml::ElementFormControl*>(document_->GetElementById("panel-code"))
        ->SetValue(menus_.duel_panel_code_);
    duel_panel_markup_ = {};
    update_duel_panel_ = true;
}

void PlayerScreens::change_duel_panel_control(Rml::Element& target)
{
    auto& field = static_cast<Rml::ElementFormControl&>(target);
    auto value = field.GetValue();
    if (target.GetId() == "panel-code") {
        for (auto& c : value) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        menus_.duel_panel_code_ = value;
        if (field.GetValue() != value) field.SetValue(value);
        return;
    }
    if (value.empty()) return;
    auto& settings = menus_.settings_;
    if (target.GetId() == "panel-map") settings.duel_map = value;
    if (target.GetId() == "panel-weapon") settings.duel_weapon = value;
    if (target.GetId() == "panel-bot-rank") {
        const auto rank = std::ranges::find(rank_ids, value);
        if (rank == rank_ids.end()) return;
        settings.duel_bot_rank = static_cast<int>(rank - rank_ids.begin());
    }
    menus_.save();
}

void PlayerScreens::update_duel_panel()
{
    const auto& result = menus_.duel_list_;
    const auto empty = [](std::string_view value) {
        return std::format("<div class='duel-panel-empty es-muted'>{}</div>", value);
    };
    std::string lobbies;
    if (menus_.duel_list_failed_) {
        lobbies = empty("Lobby service unavailable");
    } else if (!result.is_null()) {
        const auto& rooms = result.at("rooms");
        for (std::size_t i = 0; i < std::min<std::size_t>(rooms.size(), 8); ++i) {
            try {
                lobbies += lobby_row(rooms[i]);
            } catch (const nlohmann::json::exception&) {
                // Ignore malformed rows.
            }
        }
        if (lobbies.empty()) lobbies = empty("No open duel lobbies");
    }

    auto stats = std::string("<div class='duel-panel-stat-row es-muted'>"
                             "<span></span><span>Players</span><span>Bots</span></div>");
    const auto stat = [&](std::string_view label, auto format) {
        stats += std::format("<div class='duel-panel-stat-row'><span class='es-soft'>{}</span>"
                             "<span>{}</span><span>{}</span></div>", label,
                             format(menus_.duel_stats_[0]), format(menus_.duel_stats_[1]));
    };
    const auto ms = [](std::optional<double> value) {
        return value ? std::format("{:.0f}", *value) : std::string("-");
    };
    const auto percent = [](std::optional<double> value) {
        return value ? std::format("{:.0f}%", *value * 100) : std::string("-");
    };
    stat("Scenes", [](const auto& s) { return s.scenes; });
    stat("Won", [](const auto& s) { return s.won; });
    stat("Win rate", [](const auto& s) {
        return s.scenes ? std::format("{:.0f}%", 100.0 * s.won / s.scenes) : std::string("-");
    });
    stat("Reaction (ms)", [&](const auto& s) { return ms(s.reactionMs); });
    stat("Time to kill (ms)", [&](const auto& s) { return ms(s.timeToKillMs); });
    stat("First shot", [&](const auto& s) { return percent(s.firstShotAccuracy); });
    stat("Counter strafe", [&](const auto& s) { return percent(s.counterStrafeRate); });

    std::string history;
    for (std::size_t i = 0; i < menus_.duel_history_.size(); ++i) {
        const auto& record = menus_.duel_history_[i];
        const auto opponent = record.opponent.empty()
            ? (record.bot ? std::string("Bot") : std::string("Opponent")) : record.opponent;
        const auto result = record.skipped ? std::string("Skipped")
            : record.won ? std::string("Won")
            : record.outcome == av::sim::DuelOutcome::timeout ? std::string("Draw")
            : record.outcome == av::sim::DuelOutcome::trade ? std::string("Trade")
            : record.outcome == av::sim::DuelOutcome::abandoned ? std::string("Abandoned")
            : std::string("Lost");
        const auto result_class = record.won ? "es-green"
            : record.skipped || record.outcome == av::sim::DuelOutcome::timeout ? "es-muted"
            : "es-red-2";
        const auto scene = record.sceneId.empty()
            ? std::format("Scene {}", record.scene) : record.sceneId;
        history += std::format(
            "<button class='duel-panel-history-row es-line' action='open-duel-history' index='{}'>"
            "<span class='duel-panel-history-result {}'>{}</span>"
            "<span class='duel-panel-history-meta'>{}</span>"
            "<span class='duel-panel-history-scene es-muted'>{}</span></button>",
            i, result_class, result,
            markup(record.map.empty() ? "Duel" : menus_.map_name(record.map)),
            markup(opponent), markup(scene));
    }
    if (history.empty()) {
        history = "<div class='duel-panel-empty es-muted'>No Duel scenes yet</div>";
    }

    std::string board;
    const auto leaderboard = result.find("leaderboard");
    if (leaderboard != result.end() && leaderboard->is_array()) {
        board = "<div class='duel-panel-board-row es-muted'><span>Rank</span><span>Name</span>"
                "<span>Wins</span><span>Losses</span><span>Win rate</span></div>";
        for (std::size_t i = 0; i < std::min<std::size_t>(leaderboard->size(), 10); ++i) {
            const auto& row = (*leaderboard)[i];
            try {
                const auto name = row.at("name").get<std::string>();
                board += std::format("<div class='duel-panel-board-row {}'><span>{}</span>"
                    "<span>{}</span><span>{}</span><span>{}</span><span>{:.0f}%</span></div>",
                    name == menus_.duel_name ? "es-red-wash" : "", i + 1, markup(name),
                    row.at("wins").get<std::uint64_t>(), row.at("losses").get<std::uint64_t>(),
                    row.at("winRate").get<double>() * 100);
            } catch (const nlohmann::json::exception&) {
                // Ignore malformed rows.
            }
        }
    } else if (!result.is_null() || menus_.duel_list_failed_) {
        board = empty("Leaderboard unavailable");
    }
    const auto update = [&](std::size_t index, const char* id, std::string rml) {
        if (duel_panel_markup_[index] != rml) {
            // The 1.5.0 lobby layout dropped the leaderboard section, so a panel can be absent.
            auto* element = document_->GetElementById(id);
            if (!element) return;
            const auto scroll = element->GetScrollTop();
            element->SetInnerRML(rml);
            element->SetScrollTop(scroll);
            duel_panel_markup_[index] = std::move(rml);
        }
    };
    update(0, "panel-lobbies", std::move(lobbies));
    update(1, "panel-stats", std::move(stats));
    update(2, "panel-history", std::move(history));
    update(3, "panel-leaderboard", std::move(board));
}

void PlayerScreens::update_content()
{
    if (document_) {
        document_->SetClass("es-ui-performance",
                            menus_.settings_.interface_mode == InterfaceMode::performance);
    }
    if (i18n_.code() != menus_.ui_prefs_.language) {
        i18n_ = I18nCatalog::load(data_, menus_.ui_prefs_.language);
    }
    if (auto* logo = document_->GetElementById("brand-logo")) {
        if (ui_.has_asset("local/aimval-logo.png")) {
            logo->SetAttribute("src", "/local/aimval-logo.png");
            logo->SetProperty("display", "inline-block");
        } else {
            logo->SetProperty("display", "none");
        }
    }
    apply_translations();
    if (screen_ == Screen::match_overlay) {
        return;
    }
    if (screen_ == Screen::buy_menu) {
        update_buy_menu();
        return;
    }
    if (screen_ == Screen::drills) {
        update_lobby();
        return;
    }
    if (screen_ == Screen::online) {
        update_online();
        return;
    }
    if (screen_ == Screen::duel_lobby) {
        update_duel_lobby();
        return;
    }
    if (screen_ == Screen::servers) {
        update_servers();
        return;
    }
    if (screen_ == Screen::online_hud) {
        std::string status;
        std::string_view remaining = room_status_;
        bool first = true;
        while (!remaining.empty()) {
            const auto separator = remaining.find(" | ");
            status += std::format("<span class='{}'>{}</span>",
                first ? "es-red-wash es-text" : "es-line es-soft", markup(remaining.substr(0, separator)));
            if (separator == remaining.npos) break;
            remaining.remove_prefix(separator + 3);
            first = false;
        }
        set_text(document_, "room-status", status);
        return;
    }
    if (screen_ == Screen::settings) {
        update_settings();
        return;
    }
    if (screen_ == Screen::collection) {
        update_collection();
        return;
    }
    if (screen_ == Screen::agent_picker) {
        update_agent_picker();
        return;
    }
    if (screen_ == Screen::creator) {
        update_creator();
        return;
    }
    if (screen_ == Screen::duel_setups) {
        update_duel_setups();
        return;
    }
    if (screen_ == Screen::combat_report) {
        update_combat_report();
        return;
    }
    if (screen_ == Screen::duel_summary) {
        update_duel_summary();
        return;
    }

    if (screen_ == Screen::connecting) {
        set_text(document_, "drill-name", t("Connecting to room..."));
        const auto map = menus_.connecting_map.empty() ? menus_.room_request.map
                                                        : menus_.connecting_map;
        const auto image = cover(map);
        auto* art = document_->GetElementById("cover");
        auto* fallback = document_->GetElementById("cover-fallback");
        if (art) {
            if (!image.empty()) {
                art->SetAttribute("src", image);
                art->SetProperty("display", "block");
            } else {
                art->SetProperty("display", "none");
            }
        }
        if (fallback) {
            fallback->SetProperty("display", "none");
        }
        for (const char* id : {"loading-map", "loading-row", "loading-track"}) {
            if (auto* element = document_->GetElementById(id)) {
                element->SetProperty("display", "none");
            }
        }
        return;
    }

    const auto& drill = menus_.selected();
    set_text(document_, "drill-name", markup(drill.name));

    if (screen_ == Screen::loading) {
        const int rank = std::clamp(menus_.settings_.rank, 0, int(ranks.size()) - 1);
        set_text(document_, "loading-map",
                 std::format("{} | {} | {}", t(menus_.map_name(drill.map)),
                             t(title_case(drill.weapon)), t(ranks[rank])));
        const auto image = cover(drill.map);
        auto* art = document_->GetElementById("cover");
        auto* fallback = document_->GetElementById("cover-fallback");
        if (!image.empty()) {
            if (art) {
                art->SetAttribute("src", image);
                art->SetProperty("display", "block");
            }
            if (fallback) {
                fallback->SetProperty("display", "none");
            }
        } else {
            if (art) {
                art->SetProperty("display", "none");
            }
            if (fallback) {
                fallback->SetInnerRML(t(menus_.map_name(drill.map)));
                fallback->SetProperty("display", "block");
            }
        }
    } else if (screen_ == Screen::results) {
        const auto& result = menus_.result_;
        set_text(document_, "verdict", t(verdict_label(result.end_reason)));
        set_text(document_, "time", std::format("{:.1f} s", result.seconds));
        set_text(document_, "score", result.score ? std::format("{:.0f}", *result.score) : "-");
        set_text(document_, "hit-rate",
                 result.hit_rate ? std::format("{:.1f}%", *result.hit_rate * 100) : "-");
        set_text(document_, "kills", result.kills ? std::format("{}", *result.kills) : "-");

        std::string records;
        for (size_t i = 0; i < ranks.size(); ++i) {
            if (result.best_scores[i]) {
                const bool current = int(i) == result.rank;
                records += std::format(
                    "<span class='record-pill es-raised es-line {} {}'>{}: {:.0f}</span>",
                    rank_classes[i], current ? "es-red-wash" : "",
                    t(ranks[i]), *result.best_scores[i]);
            }
        }
        set_text(document_, "records",
                 records.empty() ? std::format("<span class='es-muted'>{}</span>",
                                               t("No rank records yet"))
                                 : records);
    }
}

MenuAction PlayerScreens::draw(const av::D3D11Renderer& renderer, Screen screen, bool escape,
                               double fov, bool reflex_available, float combat_report_opacity)
{
    if (screen == Screen::drills) {
        const auto width = renderer.width();
        const int columns = width >= 1600 ? 4 : width >= 1200 ? 3 : width >= 960 ? 2 : 1;
        if (drill_columns_ != columns) {
            drill_columns_ = columns;
            update_ = true;
        }
    }
    if (std::abs(fov_ - fov) > 1e-6 || reflex_available_ != reflex_available) {
        fov_ = fov;
        reflex_available_ = reflex_available;
        if (screen == Screen::settings) {
            update_ = true;
        }
    }
    auto& context = ui_.context();
    if (!document_ || screen != screen_) {
        creator_fly_keys_ = 0;
        creator_fly_last_ = {};
        creator_camera_drag_ = -1;
        if (document_) {
            document_->Close();
        }
        screen_ = screen;
        if (screen == Screen::results && Menus::lobby_capture_view() == "playlist-result") {
            if (!lobby_state_loaded_) {
                lobby_load_state();
            }
            playlist_running_ = true;
            playlist_auto_ = true;
            playlist_recorded_ = false;
            playlist_card_hidden_ = false;
            if (!playlists_.empty() && !playlists_.front().items.empty()) {
                playlist_queue_ = playlists_.front().items;
            } else {
                playlist_queue_ = {{"36afa3da2e3134c5", 2}, {"becafa3cd2560b03", 1}};
            }
            playlist_scores_.assign(playlist_queue_.size(), {});
            playlist_index_ = 0;
            playlist_round_ = 0;
        }
        document_ = context.LoadDocument(document_name(screen));
        if (!document_) {
            throw std::runtime_error("Could not load AimVal's RmlUi screen");
        }
        if (screen == Screen::drills) initialize_duel_panel();
        document_->AddEventListener("click", this);
        document_->AddEventListener("keydown", this);
        document_->AddEventListener("change", this);
        document_->AddEventListener("blur", this, true);
        creator_hunter_dragging_ = false;
        if (screen == Screen::creator) {
            document_->AddEventListener("dragstart", this);
            document_->AddEventListener("drag", this);
            document_->AddEventListener("dragend", this);
            document_->AddEventListener("mousedown", this);
            document_->AddEventListener("mouseup", this);
            document_->AddEventListener("mousemove", this);
            document_->AddEventListener("mousescroll", this);
            document_->AddEventListener("keyup", this);
        }
        if (screen == Screen::drills) {
            document_->AddEventListener("mouseover", this);
            document_->AddEventListener("dragstart", this);
            document_->AddEventListener("dragend", this);
        }
        if (screen == Screen::duel_lobby) {
            if (auto* name = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("duel-name"))) {
                name->SetValue(menus_.duel_name);
            }
        }
        document_->Show();
        document_->SetClass("es-ui-performance",
                            menus_.settings_.interface_mode == InterfaceMode::performance);
        if (screen == Screen::agent_picker) {
            agent_focus_ = 0;
            for (size_t i = 0; i < catalog_.agents.size(); ++i) {
                if (catalog_.agents[i].id == menus_.ui_prefs_.agent) {
                    agent_focus_ = int(i);
                    break;
                }
            }
        }
        update_ = true;
        error_.clear();
    }
    if (escape) {
        auto* focused = context.GetFocusElement();
        Rml::Element* active_input =
            (focused && focused->GetTagName() == "input") ? focused : nullptr;
        if (!active_input && !num_edit_field_.empty()) {
            active_input = document_->GetElementById("active-num-input");
        }
        if (active_input || !num_edit_field_.empty()) {
            if (active_input) {
                handle_input_commit(active_input, false);
                if (active_input->GetParentNode()) {
                    suppress_blur_commit_ = true;
                    active_input->Blur();
                    suppress_blur_commit_ = false;
                }
            } else {
                num_edit_field_.clear();
                update_ = true;
            }
            escape = false;
        }
    }
    if (!creator_hunter_dragging_ && std::exchange(update_, false)) {
        update_content();
    }
    if (screen == Screen::results && playlist_running_ && !playlist_paused_) update_playlist_results();
    if (screen == Screen::drills && std::exchange(update_duel_panel_, false)) update_duel_panel();
    if (error_ != menus_.error_) {
        error_ = menus_.error_;
        set_text(document_, "error", markup(error_));
    }
    if (escape) {
        if (screen == Screen::pause || screen == Screen::agent_picker) {
            action_ = MenuAction::resume;
        } else if (screen == Screen::results) {
            if (!playlist_paused_) playlist_running_ = false;
            action_ = MenuAction::leave;
        } else if (screen == Screen::duel_summary) {
            menus_.close_duel_summary();
        } else if (screen == Screen::collection) {
            menus_.set_screen(Screen::drills);
        } else if (screen == Screen::creator || screen == Screen::online) {
            if (!menus_.connecting && !menus_.party_busy) menus_.set_screen(Screen::drills);
        } else if (screen == Screen::servers) {
            if (!menus_.party_busy) menus_.set_screen(Screen::online);
        } else if (screen == Screen::duel_lobby) {
            menus_.duel_lobby_action("leave");
        } else if (screen == Screen::duel_setups) {
            if (!menus_.connecting) menus_.set_screen(Screen::creator);
        } else if (screen == Screen::settings) {
            menus_.return_from_settings();
        }
    }
    if (screen == Screen::match_overlay) {
        const auto controls = menus_.match_controls();
        auto* scene = document_->GetElementById("overlay-scene");
        scene->SetProperty("display", controls.duel ? "flex" : "none");
        auto* map_controls = document_->GetElementById("overlay-map-controls");
        const bool show_map_picker = controls.host || controls.map_picker;
        map_controls->SetProperty("display", show_map_picker ? "flex" : "none");
        if (show_map_picker) {
            auto* maps = static_cast<Rml::ElementFormControlSelect*>(
                document_->GetElementById("overlay-map"));
            auto* switch_btn = document_->GetElementById("btn-overlay-map");
            const std::string key = std::string(controls.host ? "1:" : "0:") + controls.map +
                ":" + std::to_string(controls.available_maps.size());
            if (maps->GetAttribute<Rml::String>("current-map", "-") != key) {
                maps->SetAttribute("current-map", key);
                maps->RemoveAll();
                if (controls.host) {
                    maps->Add("Random", "random");
                    for (const auto id : av::sim::upstream_map_ids()) {
                        if (id != controls.map) {
                            maps->Add(markup(menus_.map_name(std::string(id))), std::string(id));
                        }
                    }
                    maps->SetValue("random");
                    if (switch_btn) switch_btn->RemoveAttribute("disabled");
                } else if (controls.available_maps.empty()) {
                    const auto label = controls.map.empty()
                        ? std::string("Arena") : menus_.map_name(controls.map);
                    maps->Add(markup(label), controls.map);
                    maps->SetValue(controls.map);
                    if (switch_btn) switch_btn->SetAttribute("disabled", "");
                } else {
                    for (const auto& id : controls.available_maps) {
                        maps->Add(markup(menus_.map_name(id)), id);
                    }
                    maps->SetValue(controls.available_maps.front());
                    if (switch_btn) switch_btn->RemoveAttribute("disabled");
                }
            }
        }
        auto* host = document_->GetElementById("overlay-host");
        host->SetProperty("display", controls.host ? "flex" : "none");
        if (controls.host) {
            set_text(document_, "overlay-pause", controls.paused ? "Resume match" : "Pause match");
        }
        auto* status = document_->GetElementById("overlay-status");
        status->SetProperty("display", controls.status.empty() ? "none" : "block");
        set_text(document_, "overlay-status", markup(controls.status));
    }
    if (screen == Screen::combat_report) {
        if (auto* panel = document_->GetElementById("combat-report-panel"))
            panel->SetProperty("opacity", std::format("{:.3f}", combat_report_opacity));
    }
    auto* target = renderer.target();
    renderer.context()->OMSetRenderTargets(1, &target, nullptr);
    if (screen == Screen::creator) {
        layout_creator_map();
        position_creator_hunter_line();
        draw_creator_detailed(renderer);
        renderer.context()->OMSetRenderTargets(1, &target, nullptr);
    }
    ui_.render(int(renderer.width()), int(renderer.height()));
    return std::exchange(action_, MenuAction::none);
}

void PlayerScreens::ProcessEvent(Rml::Event& event)
{
    if (screen_ == Screen::creator && handle_creator_detailed_event(event)) return;
    if (event.GetId() == Rml::EventId::Keyup) return;
    if (event.GetId() == Rml::EventId::Mousedown || event.GetId() == Rml::EventId::Mouseup ||
        event.GetId() == Rml::EventId::Mousemove || event.GetId() == Rml::EventId::Mousescroll) return;
    if (event.GetId() == Rml::EventId::Dragstart || event.GetId() == Rml::EventId::Drag
        || event.GetId() == Rml::EventId::Dragend) {
        if (screen_ == Screen::drills) { handle_playlist_drag(event); return; }
        handle_creator_hunter_drag(event);
        return;
    }
    if (event.GetId() == Rml::EventId::Mouseover) {
        handle_lobby_hover(event.GetTargetElement());
        return;
    }
    if (event.GetId() == Rml::EventId::Keydown) {
        handle_keydown(event);
        return;
    }
    if (event.GetId() == Rml::EventId::Change) {
        const bool linebreak = event.GetParameter<bool>("linebreak", false);
        auto* target = event.GetTargetElement();
        if (screen_ == Screen::drills && target && target->GetId().starts_with("panel-")) {
            change_duel_panel_control(*target);
            return;
        }
        if (handle_lobby_input(target, linebreak)) {
            if (linebreak && target && target->GetTagName() == "input") {
                suppress_blur_commit_ = true;
                target->Blur();
                suppress_blur_commit_ = false;
            }
            return;
        }
        if (screen_ == Screen::creator && target && target->GetId() == "creator-weapon") {
            creator_["round"]["weapon"] =
                static_cast<Rml::ElementFormControl*>(target)->GetValue();
            return;
        }
        if (screen_ == Screen::duel_lobby && target && target->GetTagName() == "select") {
            const auto& id = target->GetId();
            const auto value = static_cast<Rml::ElementFormControl*>(target)->GetValue();
            if (id == "party-map") menus_.duel_lobby_settings({{"map", value}});
            if (id == "party-weapon") menus_.duel_lobby_settings({{"weapon", value}});
            if (id == "party-scenes" && !value.empty())
                menus_.duel_lobby_settings({{"scenes", std::stoi(value)}});
            if (id == "party-bot")
                menus_.duel_lobby_settings({{"bot", value.empty()
                    ? nlohmann::json(nullptr) : nlohmann::json(value)}});
            return;
        }
        handle_input_commit(target, !linebreak);
        if (linebreak && target && target->GetTagName() == "input") {
            suppress_blur_commit_ = true;
            target->Blur();
            suppress_blur_commit_ = false;
        }
        return;
    }
    if (event.GetId() == Rml::EventId::Blur) {
        if (suppress_blur_commit_) {
            return;
        }
        auto* target = event.GetTargetElement();
        if (!target || target->GetTagName() != "input") {
            return;
        }
        if (target->GetId() == "playlist-import") return;
        for (auto* el = ui_.context().GetHoverElement(); el; el = el->GetParentNode()) {
            if (el->GetAttribute<Rml::String>("action", {}) == "num-cancel") {
                return;
            }
        }
        const std::string field = target->GetAttribute<Rml::String>("field", {});
        bool creator_to_creator = false;
        if (field.starts_with("creator:")) {
            for (auto* el = ui_.context().GetHoverElement(); el; el = el->GetParentNode()) {
                if (el->GetTagName() == "input" &&
                    el->GetAttribute<Rml::String>("field", {}).starts_with("creator:")) {
                    creator_to_creator = true;
                    break;
                }
            }
        }
        if (handle_lobby_input(target, true)) {
            return;
        }
        handle_input_commit(target, creator_to_creator);
        return;
    }
    auto* element = event.GetTargetElement();
    while (element && !element->HasAttribute("action")) {
        element = element->GetParentNode();
    }
    if (!element) {
        return;
    }
    handle_click(element, &event);
}

void PlayerScreens::handle_keydown(Rml::Event& event)
{
    const auto key = static_cast<Rml::Input::KeyIdentifier>(
        event.GetParameter("key_identifier", 0));
    auto* target = event.GetTargetElement();
    if (screen_ == Screen::results && playlist_running_ && !playlist_paused_) {
        if (key == Rml::Input::KI_SPACE || key == Rml::Input::KI_RETURN) {
            advance_playlist();
            event.StopPropagation();
            return;
        }
        if (key == Rml::Input::KI_R) {
            if (!playlist_scores_[playlist_index_].empty()) playlist_scores_[playlist_index_].pop_back();
            playlist_recorded_ = false;
            playlist_card_hidden_ = false;
            action_ = MenuAction::start;
            event.StopPropagation();
            return;
        }
    }
    if (handle_lobby_keydown(event)) {
        return;
    }
    if (target && target->GetTagName() == "input") {
        if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
            if (screen_ == Screen::drills && target->GetId() == "panel-code") {
                menus_.duel_lobby_action("join", menus_.duel_panel_code_);
            } else if (!handle_lobby_input(target, true)) {
                handle_input_commit(target, false);
            }
            event.StopPropagation();
        }
        return;
    }
    if (screen_ == Screen::agent_picker) {
        const int n = int(catalog_.agents.size());
        if (n <= 0) {
            return;
        }
        if (key == Rml::Input::KI_N) {
            action_ = MenuAction::resume;
            event.StopPropagation();
        } else if (key == Rml::Input::KI_1 || key == Rml::Input::KI_NUMPAD1) {
            menus_.ui_prefs_.agent = catalog_.agents[0].id;
            menus_.save_ui_prefs();
            action_ = MenuAction::start;
            event.StopPropagation();
        } else if ((key == Rml::Input::KI_2 || key == Rml::Input::KI_NUMPAD2) && n > 1) {
            menus_.ui_prefs_.agent = catalog_.agents[1].id;
            menus_.save_ui_prefs();
            action_ = MenuAction::start;
            event.StopPropagation();
        } else if ((key == Rml::Input::KI_3 || key == Rml::Input::KI_NUMPAD3) && n > 2) {
            menus_.ui_prefs_.agent = catalog_.agents[2].id;
            menus_.save_ui_prefs();
            action_ = MenuAction::start;
            event.StopPropagation();
        } else if (key == Rml::Input::KI_LEFT || key == Rml::Input::KI_UP) {
            agent_focus_ = (agent_focus_ + n - 1) % n;
            update_ = true;
            event.StopPropagation();
        } else if (key == Rml::Input::KI_RIGHT || key == Rml::Input::KI_DOWN) {
            agent_focus_ = (agent_focus_ + 1) % n;
            update_ = true;
            event.StopPropagation();
        } else if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
            menus_.ui_prefs_.agent = catalog_.agents[std::clamp(agent_focus_, 0, n - 1)].id;
            menus_.save_ui_prefs();
            action_ = MenuAction::start;
            event.StopPropagation();
        }
    }
}

void PlayerScreens::handle_click(Rml::Element* element, Rml::Event* event)
{
    const auto action = element->GetAttribute<Rml::String>("action", {});
    const int index = element->GetAttribute<int>("index", -1);
    if (screen_ == Screen::pause && action == "leave" && playlist_running_) {
        playlist_paused_ = true;
        lobby_picks_.map = "Playlists";
        playlist_selected_ = playlist_run_id_;
    }
    if (screen_ == Screen::results && playlist_running_ && !playlist_paused_) {
        if (action == "pl-next") { advance_playlist(); return; }
        if (action == "leave") { advance_playlist(); return; }
        if (action == "pl-hide") {
            playlist_card_hidden_ = true;
            document_->GetElementById("playlist-result")->SetClass("hidden", true);
            return;
        }
        if (action == "pl-stop") {
            playlist_running_ = false;
            playlist_card_hidden_ = false;
            document_->GetElementById("playlist-result")->SetClass("hidden", true);
            return;
        }
        if (action == "retry") {
            if (!playlist_scores_[playlist_index_].empty()) playlist_scores_[playlist_index_].pop_back();
            playlist_recorded_ = false;
            playlist_card_hidden_ = false;
        }
    }
    if (handle_lobby_action(action, element)) {
        update_ = true;
        return;
    }
    if (action == "summary-leave" || action == "summary-rematch") {
        menus_.close_duel_summary(action == "summary-rematch");
        return;
    }
    if (action == "open-duel-history" && index >= 0) {
        menus_.open_duel_history(static_cast<std::size_t>(index));
        return;
    }
    if (action == "creator-map" && event) {
        handle_creator_map(*event);
        return;
    }
    if (action == "map" && index >= 0 && size_t(index) < menus_.maps_.size()) {
        menus_.map_ = index;
        ensure_selection_matches();
        update_ = true;
    } else if (action == "type" && index >= 0 && size_t(index) < type_names.size()) {
        menus_.type_ = index;
        ensure_selection_matches();
        update_ = true;
    } else if (action == "favorites") {
        menus_.only_favorites_ = !menus_.only_favorites_;
        ensure_selection_matches();
        update_ = true;
    } else if (action == "rank" || action == "rank-next" || action == "rank-prev") {
        const int count = int(ranks.size());
        const int delta = action == "rank-prev" ? count - 1 : 1;
        menus_.settings_.rank = (menus_.settings_.rank + delta) % count;
        menus_.save();
        update_ = true;
    } else if ((action == "select" || action == "play" || action == "favorite") && index >= 0 &&
               size_t(index) < menus_.drills_.size()) {
        if (action == "select") {
            menus_.selected_ = size_t(index);
        } else if (action == "play") {
            menus_.selected_ = size_t(index);
            action_ = MenuAction::start;
        } else {
            auto& list = menus_.settings_.favorites;
            const auto& id = menus_.drills_[index].id;
            if (!std::erase(list, id)) {
                list.push_back(id);
            }
            menus_.save();
        }
        update_ = true;
    } else if (action == "quick-start") {
        ensure_selection_matches();
        if (!menus_.drills_.empty() && matches(menus_.selected())) {
            action_ = MenuAction::start;
        }
    } else if (action == "collection") {
        menus_.return_to_ = screen_;
        menus_.set_screen(Screen::collection);
    } else if (action == "online") {
        menus_.error({});
        menus_.set_screen(Screen::online);
    } else if (action == "servers") {
        menus_.duel_lobby_action("servers");
    } else if (action == "online-back") {
        if (!menus_.party_busy) menus_.set_screen(Screen::online);
    } else if (action == "join-server") {
        menus_.duel_lobby_action("join", element->GetAttribute<Rml::String>("code", {}));
    } else if (action == "panel-join") {
        menus_.duel_lobby_action("join", menus_.duel_panel_code_);
    } else if (action == "panel-refresh") {
        menus_.refresh_duel_panel();
    } else if (action == "panel-host" || action == "panel-solo") {
        action_ = menus_.launch_panel_duel(action == "panel-solo");
    } else if (action == "copy-code" || action == "copy-invite") {
        if (!menus_.party_state.is_null()) menus_.copy_match_code(action == "copy-invite");
    } else if (action == "party-kick") {
        menus_.duel_lobby_action("kick");
    } else if (action == "party-timing") {
        const auto value = [&](const char* id) {
            auto* field = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById(id));
            return field ? field->GetValue() : std::string{};
        };
        menus_.duel_lobby_timing(value("party-freeze"), value("party-limit"));
    } else if (action == "leave-party") {
        menus_.duel_lobby_action("leave");
    } else if (action == "duel-color") {
        const int index = element->GetAttribute<int>("index", -1);
        if (index >= 0 && index <= 7) {
            menus_.duel_lobby_action("color", std::to_string(index));
        }
    } else if (action == "save-name" || action == "ready-party") {
        auto* field = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("duel-name"));
        if (field) {
            menus_.duel_lobby_action(action == "ready-party" ? "ready" : "name", field->GetValue());
        }
    } else if (action == "host-pvp" || action == "host-duels" ||
               action == "host-solo" || action == "join-room") {
        if (menus_.connecting || menus_.party_busy) return;
        const auto value = [&](const char* id) {
            auto* field = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById(id));
            return field ? field->GetValue() : std::string{};
        };
        if (action == "join-room") {
            menus_.duel_lobby_action("join", value("room-code"));
        } else {
            menus_.room_request = {{}, value("room-map"), action == "host-pvp" ? "pvp" : "duels",
                                   action == "host-solo" ? value("room-rank") : std::string{},
                                   action != "host-pvp" ? value("room-weapon") : std::string{}};
            if (action == "host-duels") {
                menus_.duel_lobby_action("host");
            } else {
                action_ = MenuAction::connect;
            }
        }
    } else if (action == "duel-setups") {
        menus_.error({});
        menus_.set_screen(Screen::duel_setups);
    } else if (action == "creator") {
        menus_.return_to_ = screen_;
        menus_.set_screen(Screen::creator);
    } else if (action == "agent-picker") {
        menus_.return_to_ = screen_;
        menus_.set_screen(Screen::agent_picker);
    } else if (action == "settings") {
        menus_.return_to_ = screen_;
        menus_.set_screen(Screen::settings);
    } else if (action == "updates") {
        // The launcher owns updates; the game only asks it to show this build's notes.
        if (!open_updates_notes(running_build_version(av::executable_folder()))) {
            menus_.error("Could not open the AimVal launcher.");
        }
    } else if (action == "settings-back") {
        menus_.return_from_settings();
    } else if (action == "overlay-resume") {
        menus_.request_match_overlay(MatchOverlayAction::resume);
    } else if (action == "overlay-settings") {
        menus_.request_match_overlay(MatchOverlayAction::settings);
    } else if (action == "overlay-leave") {
        menus_.request_match_overlay(MatchOverlayAction::leave);
    } else if (action == "overlay-pause") {
        menus_.request_match_overlay(menus_.match_controls().paused
            ? MatchOverlayAction::unpause : MatchOverlayAction::pause);
    } else if (action == "overlay-map") {
        auto* switch_btn = document_->GetElementById("btn-overlay-map");
        if (switch_btn && switch_btn->HasAttribute("disabled")) return;
        auto* maps = static_cast<Rml::ElementFormControl*>(document_->GetElementById("overlay-map"));
        menus_.request_match_overlay(MatchOverlayAction::change_map, maps->GetValue());
    } else if (action == "overlay-lobby") {
        menus_.request_match_overlay(MatchOverlayAction::back_to_lobby);
    } else if (action == "overlay-end") {
        menus_.request_match_overlay(MatchOverlayAction::end_session);
    } else if (action == "overlay-skip") {
        menus_.request_match_overlay(MatchOverlayAction::skip);
    } else if (action == "overlay-flag") {
        auto* reason = static_cast<Rml::ElementFormControl*>(document_->GetElementById("overlay-flag"));
        const auto value = reason->GetValue();
        const auto command = value == "stuck" ? MatchOverlayAction::flag_stuck :
            value == "seen" ? MatchOverlayAction::flag_seen :
            value == "angle" ? MatchOverlayAction::flag_angle : MatchOverlayAction::flag_other;
        menus_.request_match_overlay(command);
    } else if (action == "buy-weapon") {
        menus_.request_buy_weapon(element->GetAttribute<Rml::String>("weapon", {}));
    } else if (action == "buy-close") {
        menus_.close_buy_menu();
    } else if (action == "resume") {
        action_ = MenuAction::resume;
    } else if (action == "finish") {
        action_ = MenuAction::finish;
    } else if (action == "retry") {
        action_ = MenuAction::start;
    } else if (action == "leave") {
        if (menus_.connecting || menus_.party_busy) return;
        if (screen_ == Screen::settings || screen_ == Screen::collection) {
            menus_.set_screen(Screen::drills);
        } else {
            action_ = MenuAction::leave;
        }
    } else if (action == "quit") {
        action_ = MenuAction::quit;
    } else if (handle_settings_action(action, element)) {
        update_ = true;
    } else if (handle_collection_action(action, element)) {
        update_ = true;
    } else if (handle_agent_action(action, element)) {
        update_ = true;
    } else if (handle_duel_setup_action(action, element, event)) {
        update_ = true;
    } else if (handle_creator_action(action, element)) {
        update_ = true;
    }
}

bool PlayerScreens::message(unsigned msg, std::uintptr_t wp, std::intptr_t lp)
{
    if (msg == WM_KILLFOCUS) creator_fly_keys_ = 0;
    if (!document_ || (screen_ != menus_.screen_ && screen_ != Screen::match_overlay &&
                        screen_ != Screen::buy_menu)) {
        return false;
    }
    return ui_.process_message(menus_.window_, msg, wp, lp);
}

void PlayerScreens::update_buy_menu()
{
    const auto active = menus_.buy_weapon();
    if (buy_menu_weapon_ == active) return;
    buy_menu_weapon_ = active;
    std::string html;
    for (const auto& [group, weapons] : menus_.duel_buy_groups()) {
        html += std::format("<div class='buy-group'><h2 class='es-muted'>{}</h2>", markup(group));
        for (const auto& id : weapons) {
            const auto icon = std::format("/ui/hud/weapons/{}.png", id);
            const auto icon_html = has_asset(icon)
                ? std::format("<img class='buy-weapon-icon' src='{}'/>", markup(icon))
                : std::string{};
            html += std::format(
                "<button action='buy-weapon' weapon='{}' class='buy-weapon es-control{}'>"
                "<span>{}</span>{}</button>",
                markup(id), id == active ? " es-red-wash" : "", markup(title_case(id)), icon_html);
        }
        html += "</div>";
    }
    set_text(document_, "buy-groups", html);
}

}
