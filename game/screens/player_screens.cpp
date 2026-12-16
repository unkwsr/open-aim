#include "player_screens.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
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
    case Screen::combat_report: return "ui/screens/combat_report.rml";
    case Screen::match_overlay: return "ui/screens/match_overlay.rml";
    case Screen::buy_menu: return "ui/screens/buy_menu.rml";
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

bool PlayerScreens::has_asset(std::string_view virtual_path) const
{
    if (virtual_path.empty()) {
        return false;
    }
    const auto rel = virtual_path.front() == '/' ? virtual_path.substr(1) : virtual_path;
    return av::FileLayers::from_content(data_).resolve(std::filesystem::path(rel)).has_value();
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
    if (screen_ == Screen::combat_report) {
        update_combat_report();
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
        if (screen == Screen::collection) {
            document_->AddEventListener("mousescroll", this);
        }
        if (screen == Screen::drills) {
            document_->AddEventListener("mouseover", this);
            document_->AddEventListener("dragstart", this);
            document_->AddEventListener("dragend", this);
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
        } else if (screen == Screen::collection) {
            menus_.set_screen(Screen::drills);
        } else if (screen == Screen::creator) {
            menus_.set_screen(Screen::drills);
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
    if (screen == Screen::collection) {
        sync_collection_strip();
    }
    ui_.render(int(renderer.width()), int(renderer.height()));
    return std::exchange(action_, MenuAction::none);
}

void PlayerScreens::ProcessEvent(Rml::Event& event)
{
    if (screen_ == Screen::creator && handle_creator_detailed_event(event)) return;
    if (event.GetId() == Rml::EventId::Keyup) return;
    if (screen_ == Screen::collection && event.GetId() == Rml::EventId::Mousescroll) {
        // The mouse wheel over the skin strip scrolls it sideways.
        for (auto* el = event.GetTargetElement(); el; el = el->GetParentNode()) {
            if (el->IsClassSet("col-row")) {
                scroll_collection_strip(event.GetParameter("wheel_delta_y", 0.f) * 200.f);
                event.StopPropagation();
                break;
            }
        }
        return;
    }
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
            if (!handle_lobby_input(target, true)) {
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
