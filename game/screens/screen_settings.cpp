#include "player_screens.hpp"

#include "crosshair.hpp"
#include "crosshair_presets.hpp"
#include "sens_tools.hpp"
#include "valorant_import.hpp"

#include <RmlUi/Core.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <format>
#include <stdexcept>

namespace aimval {
namespace {

constexpr std::array<const char*, 7> settings_tabs{
    "Sensitivity", "Crosshair", "Keybinds", "Video", "Audio", "Language", "Import"
};

constexpr std::array<std::pair<const char*, const char*>, 28> keybind_actions{{
    {"moveForward", "Forward"}, {"moveBack", "Backward"}, {"moveLeft", "Left"},
    {"moveRight", "Right"}, {"jump", "Jump"}, {"walk", "Walk"}, {"crouch", "Crouch"},
    {"fire", "Fire"}, {"ads", "Aim down sights"}, {"adsZoom2", "Scope 2x zoom"}, {"reload", "Reload"}, {"use", "Use"},
    {"equipPrimary", "Primary weapon"}, {"equipSecondary", "Secondary weapon"},
    {"equipMelee", "Melee"}, {"equipSpike", "Spike"}, {"inspect", "Inspect"},
    {"ability1", "Ability 1"}, {"ability2", "Ability 2"}, {"ability3", "Ability 3"},
    {"ultimate", "Ultimate"}, {"bigMap", "Map"}, {"buyMenu", "Buy menu"},
    {"flagStuck", "Flag stuck spawn"}, {"flagSeen", "Flag seen at spawn"},
    {"flagAngle", "Flag unfair angle"}, {"flagOther", "Flag other"},
    {"skipVote", "Skip scene vote"},
}};

constexpr std::array<const char*, 9> xh_colors{
    "White", "Green", "Yellow green", "Green yellow", "Yellow", "Cyan", "Pink", "Red", "Custom"
};
constexpr std::array<const char*, 8> xh_hex{
    "#ffffff", "#00ff00", "#7fff00", "#dfff00", "#ffff00", "#00ffff", "#ff00ff", "#ff0000"
};

std::vector<std::filesystem::path> pick_valorant_files(HWND window)
{
    std::array<wchar_t, 32768> files{};
    const auto directory = valorant_config_root();
    OPENFILENAMEW picker{};
    picker.lStructSize = sizeof(picker);
    picker.hwndOwner = window;
    picker.lpstrFilter = L"VALORANT settings\0*.ini;*.json\0\0";
    picker.lpstrFile = files.data();
    picker.nMaxFile = static_cast<DWORD>(files.size());
    picker.lpstrInitialDir = directory.c_str();
    picker.lpstrTitle = L"Choose settings from one VALORANT account";
    picker.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
        OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&picker)) {
        if (CommDlgExtendedError()) {
            throw std::runtime_error("Could not open the settings picker.");
        }
        return {};
    }
    const std::filesystem::path first(files.data());
    const wchar_t* next = files.data() + wcslen(files.data()) + 1;
    if (!*next) {
        return {first};
    }
    std::vector<std::filesystem::path> result;
    while (*next) {
        result.push_back(first / next);
        next += wcslen(next) + 1;
    }
    return result;
}

nlohmann::json& active_crosshair_node(nlohmann::json& root, std::string_view scope)
{
    if (scope == "ads" && root.value("advancedOptions", false) && !root.value("adsUsePrimary", true)) {
        if (!root.contains("ads") || !root["ads"].is_object()) {
            root["ads"] = nlohmann::json::object();
        }
        return root["ads"];
    }
    return root;
}

bool parse_double(std::string_view text, double& out)
{
    if (text.empty()) {
        return false;
    }
    char* end{};
    std::string copy(text);
    const double val = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(val)) {
        return false;
    }
    out = val;
    return true;
}

bool valid_hex_color(std::string_view text)
{
    if (text.size() != 7 || text.front() != '#') {
        return false;
    }
    return std::ranges::all_of(text.substr(1), [](char ch) {
        const auto uch = static_cast<unsigned char>(ch);
        return std::isxdigit(uch) != 0;
    });
}

std::string tracer_value_label(const TracerRange& range, double value)
{
    if (range.value == &TracerLook::brightness) return std::format("{:.1f}x", value);
    if (range.value == &TracerLook::width) return std::format("{:.1f} cm", value * 100);
    if (range.value == &TracerLook::length) return std::format("{:.1f} m", value);
    if (range.value == &TracerLook::lifetime) return std::format("{:.0f} ms", value * 1000);
    return std::format("{:.0f}%", value * 100);
}

}

void PlayerScreens::update_settings()
{
    const bool in_match = menus_.match_settings();
    for (const char* id : {"nav-lobby", "nav-collection"}) {
        if (auto* element = document_->GetElementById(id)) {
            if (in_match) {
                element->SetProperty("display", "none");
            } else {
                element->RemoveProperty("display");
            }
        }
    }
    const int active_tab = std::clamp(menus_.settings_tab_, 0, int(settings_tabs.size()) - 1);
    std::string tabs_rml;
    for (int i = 0; i < int(settings_tabs.size()); ++i) {
        tabs_rml += std::format(
            "<button action='st-tab' index='{}' class='st-tab es-control {}'>{}</button>",
            i, i == active_tab ? "es-red-left es-red-wash" : "", t(settings_tabs[i]));
    }
    set_text(document_, "st-tabs", tabs_rml);

    const auto num_row = [&](std::string_view id, std::string_view label, const std::string& display,
                             const std::string& edit_value, double step_down, double step_up) {
        std::string ctrl;
        if (num_edit_field_ == id) {
            ctrl = std::format(
                "<input id='active-num-input' type='text' field='{}' class='st-input es-input' value='{}'/>"
                "<button action='num-cancel' class='es-control'>{}</button>",
                markup(id), markup(edit_value), t("Cancel"));
        } else {
            ctrl = std::format(
                "<button action='num-step' field='{}' step='{:.6g}' class='st-step es-control'>-</button>"
                "<button action='num-edit' field='{}' class='st-val es-control'>{}</button>"
                "<button action='num-step' field='{}' step='{:.6g}' class='st-step es-control'>+</button>",
                markup(id), step_down, markup(id), markup(display), markup(id), step_up);
        }
        return std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-ctrl'>{}</div></div>",
            t(label), ctrl);
    };

    const auto toggle_row = [&](std::string_view action, std::string_view field,
                                std::string_view label, bool on,
                                std::optional<VideoChoice> choice = std::nullopt) {
        std::string label_html;
        if (choice && video_choice_requires_restart(*choice)) {
            label_html = std::format(
                "<div class='st-row-text'><span class='st-row-label es-text'>{}</span>"
                "<span class='st-restart-tag es-amber'>{}</span></div>",
                t(label), t("Restart required"));
        } else {
            label_html = std::format("<span class='st-row-label es-text'>{}</span>", t(label));
        }
        return std::format(
            "<div class='st-row es-panel es-line'>{}"
            "<div class='st-ctrl'><button action='{}' field='{}' class='st-toggle es-control {}'>{}</button></div></div>",
            label_html, markup(action), markup(field), on ? "es-red-wash" : "",
            t(on ? "On" : "Off"));
    };

    std::string body;
    if (active_tab == 0) {
        const auto metrics = compute_sens_metrics(menus_.settings_.sensitivity, menus_.settings_.dpi);
        const auto* game = find_sens_game(sens_other_game_);
        const double converted = game ? convert_to_valorant_sens(sens_other_value_, game->yaw) : 0.0;

        body += "<div class='st-columns'><div class='st-col'>";
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Mouse"));
        body += num_row("sens", "Sensitivity",
                        std::format("{:.4f}", menus_.settings_.sensitivity),
                        std::format("{:.4f}", menus_.settings_.sensitivity), -0.02, 0.02);
        body += num_row("ads", "ADS multiplier",
                        std::format("{:.3f}", menus_.settings_.ads),
                        std::format("{:.3f}", menus_.settings_.ads), -0.05, 0.05);
        body += num_row("scope", "Scope multiplier",
                        std::format("{:.3f}", menus_.settings_.scope),
                        std::format("{:.3f}", menus_.settings_.scope), -0.05, 0.05);
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-seg'>"
            "<button action='sens-ads-mode' index='1' class='es-control {}'>{}</button>"
            "<button action='sens-ads-mode' index='0' class='es-control {}'>{}</button>"
            "</div></div>",
            t("ADS mode"),
            menus_.settings_.ads_toggle ? "es-red-wash" : "", t("Toggle"),
            !menus_.settings_.ads_toggle ? "es-red-wash" : "", t("Hold"));
        if (menus_.settings_.ads_toggle) {
            body += std::format(
                "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>{}</span>"
                "<div class='st-seg'><button action='sens-scope-zoom' index='0' class='es-control {}'>{}</button>"
                "<button action='sens-scope-zoom' index='1' class='es-control {}'>{}</button></div></div>",
                t("2x zoom (toggle scope)"),
                !menus_.settings_.scope_zoom_key_only ? "es-red-wash" : "", t("Second click"),
                menus_.settings_.scope_zoom_key_only ? "es-red-wash" : "", t("2x key only"));
        }
        body += num_row("dpi", "Mouse DPI",
                        std::format("{}", menus_.settings_.dpi),
                        std::format("{}", menus_.settings_.dpi), -100, 100);
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<span class='st-val es-raised es-line es-soft'>{:.1f} deg (16:9)</span></div>",
            t("Horizontal FOV"), fov_);

        body += "</div><div class='st-col'>";
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Sensitivity tools"));
        body += std::format(
            "<div class='sens-stats'>"
            "<div class='sens-stat es-panel es-line es-red-top'><span class='es-muted'>{}</span><strong>{}</strong></div>"
            "<div class='sens-stat es-panel es-line es-red-top'><span class='es-muted'>{}</span><strong>{}</strong></div>"
            "<div class='sens-stat es-panel es-line es-red-top'><span class='es-muted'>{}</span><strong>{}</strong></div>"
            "</div>",
            t("eDPI"), metrics.valid ? std::format("{:.1f}", metrics.edpi) : "-",
            t("cm / 360"), metrics.valid ? std::format("{:.1f}", metrics.cm_per_360) : "-",
            t("in / 360"), metrics.valid ? std::format("{:.2f}", metrics.inches_per_360) : "-");

        body += std::format("<h3 class='st-section-title'>{}</h3>", t("Convert from another game"));
        body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                t("Game") + "</span><div class='st-seg'>";
        for (const auto& entry : sens_games) {
            if (entry.id == "valorant") {
                continue;
            }
            body += std::format(
                "<button action='sens-game' field='{}' class='es-control {}'>{}</button>",
                entry.id, entry.id == sens_other_game_ ? "es-red-wash" : "", markup(entry.name));
        }
        body += "</div></div>";
        body += num_row("other-sens", "Sensitivity in that game",
                        std::format("{:.3f}", sens_other_value_),
                        std::format("{:.3f}", sens_other_value_), -0.1, 0.1);
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-ctrl'>"
            "<span class='st-val es-raised es-line es-text'>{}</span>"
            "<button action='sens-use-conv' class='es-primary'>{}</button>"
            "</div></div>",
            t("VALORANT equivalent"),
            converted > 0.0 ? std::format("{:.3f}", converted) : "-",
            t("Use in trainer"));

        body += std::format("<h3 class='st-section-title st-section-gap'>{}</h3>",
                            t("Your VALORANT sensitivity in other games"));
        for (const auto& entry : sens_games) {
            if (entry.id == "valorant") {
                continue;
            }
            const double val = convert_from_valorant_sens(menus_.settings_.sensitivity, entry.yaw);
            body += std::format(
                "<div class='sens-table-row es-panel es-line'>"
                "<span class='es-soft'>{}</span><strong class='es-text'>{:.3f}</strong></div>",
                markup(entry.name), val);
        }
        if (!sens_status_.empty()) {
            body += std::format("<div class='es-green' style='margin-top:8px;'>{}</div>",
                                markup(sens_status_));
        }
        body += "</div></div>";
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-seg'>"
            "<button action='sens-movement' index='1' class='es-control {}'>VALORANT</button>"
            "<button action='sens-movement' index='0' class='es-control {}'>Upstream</button>"
            "</div></div>",
            t("Movement rules"),
            menus_.settings_.movement_ruleset == "valorant" ? "es-red-wash" : "",
            menus_.settings_.movement_ruleset == "upstream" ? "es-red-wash" : "");
    } else if (active_tab == 1) {
        auto& root = menus_.settings_.crosshair;
        auto& cfg = active_crosshair_node(root, xh_scope_);
        const bool is_sniper = xh_scope_ == "sniper";

        av::CrosshairInput preview_in;
        preview_in.stretch = 1.0f;
        preview_in.ads = (xh_scope_ == "ads");
        preview_in.scope = is_sniper ? 1.0f : 0.0f;
        preview_in.movement_error_px = xh_err_preview_ ? 8.0f : 0.0f;
        preview_in.firing_error_px = xh_err_preview_ ? 10.0f : 0.0f;
        const auto rects = av::crosshair_rects(root, preview_in);

        const char* stage_cls = xh_bg_ == 1 ? "es-stage-mid" : xh_bg_ == 2 ? "es-stage-lit" : "es-stage";
        std::string preview_rects;
        constexpr float cx = 160.0f;
        constexpr float cy = 105.0f;
        constexpr float zoom = 2.0f;
        if (is_sniper) {
            preview_rects += "<div class='xh-rect' style='left:0px;top:104px;width:320px;height:1px;background-color:#000000a6;'></div>";
            preview_rects += "<div class='xh-rect' style='left:159px;top:0px;width:1px;height:210px;background-color:#000000a6;'></div>";
            if (!rects.empty()) {
                const auto& c = rects.front().color;
                const float dot_px = std::max(2.0f, root.value("sniperDotThickness", 1.0f) * 2.5f);
                preview_rects += std::format(
                    "<div class='xh-rect' style='left:{:.1f}px;top:{:.1f}px;width:{:.1f}px;height:{:.1f}px;background-color:#{:02x}{:02x}{:02x}{:02x};'></div>",
                    cx - dot_px * 0.5f, cy - dot_px * 0.5f, dot_px, dot_px,
                    int(std::lround(c[0] * 255)), int(std::lround(c[1] * 255)),
                    int(std::lround(c[2] * 255)), int(std::lround(c[3] * 255)));
            }
        } else {
            for (const auto& r : rects) {
                const float x = cx + r.bounds[0] * zoom;
                const float y = cy + r.bounds[1] * zoom;
                const float w = std::max(1.0f, (r.bounds[2] - r.bounds[0]) * zoom);
                const float h = std::max(1.0f, (r.bounds[3] - r.bounds[1]) * zoom);
                preview_rects += std::format(
                    "<div class='xh-rect' style='left:{:.1f}px;top:{:.1f}px;width:{:.1f}px;height:{:.1f}px;background-color:#{:02x}{:02x}{:02x}{:02x};'></div>",
                    x, y, w, h,
                    int(std::lround(r.color[0] * 255)), int(std::lround(r.color[1] * 255)),
                    int(std::lround(r.color[2] * 255)), int(std::lround(r.color[3] * 255)));
            }
        }

        body += "<div class='st-columns'><div class='st-col-fixed'>";
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Preview"));
        body += std::format("<div class='xh-stage {}'>{}</div>", stage_cls, preview_rects);
        body += "<div class='st-seg' style='margin-bottom:10px;'>";
        body += std::format("<button action='xh-bg' index='0' class='es-control {}'>{}</button>",
                            xh_bg_ == 0 ? "es-red-wash" : "", t("Dark"));
        body += std::format("<button action='xh-bg' index='1' class='es-control {}'>{}</button>",
                            xh_bg_ == 1 ? "es-red-wash" : "", t("Mid"));
        body += std::format("<button action='xh-bg' index='2' class='es-control {}'>{}</button>",
                            xh_bg_ == 2 ? "es-red-wash" : "", t("Light"));
        body += std::format("<button action='xh-err' class='es-control {}'>{}</button>",
                            xh_err_preview_ ? "es-red-wash" : "", t("Error preview"));
        body += "</div>";

        const int inner_len = int(std::lround(cfg.value("innerLength", 6.0)));
        const int inner_thk = int(std::lround(cfg.value("innerThickness", 2.0)));
        const int inner_gap = int(std::lround(cfg.value("innerOffset", 3.0)));
        const int outer_len = int(std::lround(cfg.value("outerLength", 2.0)));
        const int outer_thk = int(std::lround(cfg.value("outerThickness", 2.0)));
        const int outer_gap = int(std::lround(cfg.value("outerOffset", 10.0)));
        body += std::format(
            "<div class='xh-readout es-panel es-line es-soft'>"
            "Inner: {} / {} / {} | Outer: {} / {} / {} | Dot: {}"
            "</div>",
            inner_len, inner_thk, inner_gap, outer_len, outer_thk, outer_gap,
            cfg.value("centerDot", false) ? std::format("{:.0f}", cfg.value("centerDotThickness", 2.0)) : "Off");

        body += "<div class='st-seg' style='margin-bottom:12px;'>";
        for (const auto& [mode_id, mode_label] : {
                 std::pair{"primary", "Primary"}, {"ads", "ADS"}, {"sniper", "Sniper"}}) {
            body += std::format(
                "<button action='xh-scope' field='{}' class='es-control {}'>{}</button>",
                mode_id, xh_scope_ == mode_id ? "es-red-wash" : "", t(mode_label));
        }
        body += "</div>";
        body += toggle_row("xh-root-toggle", "advancedOptions", "Use advanced options",
                           root.value("advancedOptions", false));
        body += toggle_row("xh-root-toggle", "adsUsePrimary", "Copy primary crosshair for ADS",
                           root.value("adsUsePrimary", true));
        body += toggle_row("xh-root-toggle", "primaryOnShotguns", "Use primary crosshair on shotguns",
                           root.value("primaryOnShotguns", false));
        body += toggle_row("xh-root-toggle", "fadeWithFiringError", "Fade crosshair with firing error",
                           root.value("fadeWithFiringError", true));
        body += toggle_row("xh-root-toggle", "showSpectatedCrosshair", "Show spectated crosshair",
                           root.value("showSpectatedCrosshair", true));
        body += "</div><div class='st-col'>";

        body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                t("Presets") + "</span><div class='st-seg'>";
        for (unsigned i = 0; i < std::size(crosshair_presets); ++i) {
            const auto& preset = crosshair_presets[i];
            const auto values = preset_settings(preset);
            const bool selected = xh_scope_ == "primary" &&
                std::ranges::all_of(values.items(), [&](const auto& item) {
                    const auto value = root.find(item.key());
                    return value != root.end() && *value == item.value();
                });
            body += std::format(
                "<button action='xh-preset' index='{}' class='es-control {}'>{}</button>",
                i, selected ? "es-red-wash" : "", t(preset.name));
        }
        body += "</div></div>";

        if (is_sniper) {
            body += std::format("<h2 class='st-section-title'>{}</h2>", t("Sniper scope"));
            body += toggle_row("xh-root-toggle", "sniperCenterDot", "Center dot",
                               root.value("sniperCenterDot", true));
            const int s_color = std::clamp(root.value("sniperColorIndex", 7), 0, 8);
            body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                    t("Color") + "</span><div class='st-seg'>";
            for (int i = 0; i < int(xh_colors.size()); ++i) {
                body += std::format(
                    "<button action='xh-sniper-color' index='{}' class='es-control {}'>{}</button>",
                    i, i == s_color ? "es-red-wash" : "", t(xh_colors[i]));
            }
            body += "</div></div>";
            if (s_color == 8) {
                body += std::format(
                    "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>{}</span>"
                    "<div class='st-ctrl'><input type='text' field='xh:sniperColor' class='st-input es-input' value='{}'/></div></div>",
                    t("Custom hex"), markup(root.value("sniperColor", std::string("#ffffff"))));
            }
            body += num_row("xh:sniperDotThickness", "Center dot thickness",
                            std::format("{:.1f}", root.value("sniperDotThickness", 1.0)),
                            std::format("{:.1f}", root.value("sniperDotThickness", 1.0)), -0.5, 0.5);
            body += num_row("xh:sniperDotOpacity", "Center dot opacity",
                            std::format("{:.2f}", root.value("sniperDotOpacity", 0.75)),
                            std::format("{:.2f}", root.value("sniperDotOpacity", 0.75)), -0.05, 0.05);
        } else {
            const bool editing_ads = xh_scope_ == "ads";
            if (editing_ads && (!root.value("advancedOptions", false) || root.value("adsUsePrimary", true))) {
                body += std::format(
                    "<div class='st-row es-panel es-line es-amber'><span>{}</span></div>",
                    t("Turn on Advanced options and turn off Copy primary crosshair to customize ADS independently."));
            }
            const int color_idx = std::clamp(cfg.value("colorIndex", 0), 0, 8);
            body += std::format("<h2 class='st-section-title'>{}</h2>",
                                t(editing_ads ? "ADS crosshair" : "General"));
            body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                    t("Crosshair color") + "</span><div class='st-seg'>";
            for (int i = 0; i < int(xh_colors.size()); ++i) {
                std::string swatch;
                if (i < 8) {
                    swatch = std::format("<span class='inline' style='width:10px;height:10px;background-color:{};margin-right:5px;'></span>",
                                         xh_hex[i]);
                }
                body += std::format(
                    "<button action='xh-color' index='{}' class='es-control {}'>{}{}</button>",
                    i, i == color_idx ? "es-red-wash" : "", swatch, t(xh_colors[i]));
            }
            body += "</div></div>";
            if (color_idx == 8) {
                body += std::format(
                    "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>{}</span>"
                    "<div class='st-ctrl'><input type='text' field='xh:color' class='st-input es-input' value='{}'/></div></div>",
                    t("Custom hex"), markup(cfg.value("color", std::string("#ffffff"))));
            }
            body += toggle_row("xh-toggle", "outlines", "Outlines", cfg.value("outlines", true));
            body += num_row("xh:outlineThickness", "Outline thickness",
                            std::format("{:.0f}", cfg.value("outlineThickness", 1.0)),
                            std::format("{:.0f}", cfg.value("outlineThickness", 1.0)), -1, 1);
            body += num_row("xh:outlineOpacity", "Outline opacity",
                            std::format("{:.2f}", cfg.value("outlineOpacity", 0.5)),
                            std::format("{:.2f}", cfg.value("outlineOpacity", 0.5)), -0.1, 0.1);
            body += toggle_row("xh-toggle", "centerDot", "Center dot", cfg.value("centerDot", false));
            body += num_row("xh:centerDotThickness", "Center dot thickness",
                            std::format("{:.0f}", cfg.value("centerDotThickness", 2.0)),
                            std::format("{:.0f}", cfg.value("centerDotThickness", 2.0)), -1, 1);
            body += num_row("xh:centerDotOpacity", "Center dot opacity",
                            std::format("{:.2f}", cfg.value("centerDotOpacity", 1.0)),
                            std::format("{:.2f}", cfg.value("centerDotOpacity", 1.0)), -0.1, 0.1);
            body += toggle_row("xh-toggle", "overrideErrorOffset", "Override firing error offset",
                               cfg.value("overrideErrorOffset", false));

            const auto line_section = [&](const char* prefix, const char* title, double def_len,
                                          double def_op, double def_gap, bool def_move) {
                const std::string p(prefix);
                std::string out = std::format("<h3 class='st-section-title st-section-gap'>{}</h3>", t(title));
                out += toggle_row("xh-toggle", p + "Lines", "Show lines", cfg.value(p + "Lines", true));
                out += num_row("xh:" + p + "Opacity", "Opacity",
                               std::format("{:.2f}", cfg.value(p + "Opacity", def_op)),
                               std::format("{:.2f}", cfg.value(p + "Opacity", def_op)), -0.1, 0.1);
                out += num_row("xh:" + p + "Length", "Line length",
                               std::format("{:.0f}", cfg.value(p + "Length", def_len)),
                               std::format("{:.0f}", cfg.value(p + "Length", def_len)), -1, 1);
                out += toggle_row("xh-toggle", p + "VerticalSeparate", "Independent vertical length",
                                  cfg.value(p + "VerticalSeparate", false));
                if (cfg.value(p + "VerticalSeparate", false)) {
                    out += num_row("xh:" + p + "VerticalLength", "Vertical length",
                                   std::format("{:.0f}", cfg.value(p + "VerticalLength", def_len)),
                                   std::format("{:.0f}", cfg.value(p + "VerticalLength", def_len)), -1, 1);
                }
                out += num_row("xh:" + p + "Thickness", "Line thickness",
                               std::format("{:.0f}", cfg.value(p + "Thickness", 2.0)),
                               std::format("{:.0f}", cfg.value(p + "Thickness", 2.0)), -1, 1);
                out += num_row("xh:" + p + "Offset", "Line offset",
                               std::format("{:.0f}", cfg.value(p + "Offset", def_gap)),
                               std::format("{:.0f}", cfg.value(p + "Offset", def_gap)), -1, 1);
                out += toggle_row("xh-toggle", p + "MovementError", "Movement error",
                                  cfg.value(p + "MovementError", def_move));
                out += num_row("xh:" + p + "MovementErrorScale", "Movement error multiplier",
                               std::format("{:.2f}", cfg.value(p + "MovementErrorScale", 1.0)),
                               std::format("{:.2f}", cfg.value(p + "MovementErrorScale", 1.0)), -0.25, 0.25);
                out += toggle_row("xh-toggle", p + "FiringError", "Firing error",
                                  cfg.value(p + "FiringError", true));
                out += num_row("xh:" + p + "FiringErrorScale", "Firing error multiplier",
                               std::format("{:.2f}", cfg.value(p + "FiringErrorScale", 1.0)),
                               std::format("{:.2f}", cfg.value(p + "FiringErrorScale", 1.0)), -0.25, 0.25);
                return out;
            };
            body += line_section("inner", "Inner lines", 6.0, 0.8, 3.0, false);
            body += line_section("outer", "Outer lines", 2.0, 0.35, 10.0, true);
        }
        body += "</div></div>";
    } else if (active_tab == 2) {
        body += toggle_row("ctl-invert-y", "", "Invert mouse Y", menus_.settings_.invert_mouse_y);
        body += toggle_row("ctl-raw-input-buffer", "", "Raw input buffer",
                           menus_.settings_.raw_input_buffer);
        body += toggle_row("ctl-default-walk", "", "Default movement: walk",
                           menus_.settings_.default_to_walk);
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-seg'>"
            "<button action='sens-crouch-mode' index='1' class='es-control {}'>{}</button>"
            "<button action='sens-crouch-mode' index='0' class='es-control {}'>{}</button>"
            "</div></div>",
            t("Crouch mode"),
            menus_.settings_.crouch_toggle ? "es-red-wash" : "", t("Toggle"),
            !menus_.settings_.crouch_toggle ? "es-red-wash" : "", t("Hold"));
        {
            std::string buttons;
            constexpr std::array scroll_modes{"Off", "Up", "Down", "Both"};
            for (int i = 0; i < static_cast<int>(scroll_modes.size()); ++i) {
                buttons += std::format(
                    "<button action='scroll-jump' index='{}' class='es-control {}'>{}</button>", i,
                    menus_.settings_.scroll_jump == i ? "es-red-wash" : "", t(scroll_modes[i]));
            }
            body += std::format(
                "<div class='st-row es-panel es-line'>"
                "<span class='st-row-label es-text'>{}</span>"
                "<div class='st-seg'>{}</div></div>",
                t("Scroll jump"), buttons);
        }
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-seg'>"
            "<button action='scroll-cycle' index='1' class='es-control {}'>{}</button>"
            "<button action='scroll-cycle' index='0' class='es-control {}'>{}</button>"
            "</div></div>",
            t("Scroll weapon cycle"),
            menus_.settings_.scroll_cycle ? "es-red-wash" : "", t("On"),
            !menus_.settings_.scroll_cycle ? "es-red-wash" : "", t("Off"));
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-muted'>{}</span></div><div class='kb-grid'>",
            t("Esc cancels. Delete clears the binding."));
        for (const auto& [action_id, label] : keybind_actions) {
            const auto it = menus_.settings_.binds.find(action_id);
            const nlohmann::json keys = it != menus_.settings_.binds.end()
                ? *it : nlohmann::json::array({0, 0});
            std::string slots;
            for (unsigned slot = 0; slot < 2; ++slot) {
                const unsigned vk = slot < keys.size() && keys[slot].is_number_integer()
                    ? keys[slot].get<unsigned>() : 0;
                const bool active = menus_.binding_ == action_id && menus_.bind_slot_ == slot;
                const std::string key_label = active ? tr("Press a key") : format_keybind_code(vk);
                slots += std::format(
                    "<button action='kb-bind' field='{}' index='{}' class='kb-btn es-control {}'>{}</button>",
                    action_id, slot, active ? "es-red-wash" : "", markup(key_label));
            }
            body += std::format(
                "<div class='kb-item es-panel es-line'>"
                "<span class='kb-action es-text'>{}</span>"
                "<div class='kb-slots'>{}</div></div>",
                t(label), slots);
        }
        body += "</div>";
    } else if (active_tab == 3) {
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Video"));
        if (video_restart_pending(menus_.startup_settings_, menus_.settings_)) {
            body += std::format(
                "<div class='st-restart-banner es-panel es-line es-amber'>{}</div>",
                t("Restart required to apply these video changes."));
        }
        body += std::format(
            "<div class='st-row es-panel es-line'>"
            "<span class='st-row-label es-text'>{}</span>"
            "<div class='st-seg'>"
            "<button action='vid-rml' index='1' class='es-control {}'>RmlUi</button>"
            "<button action='vid-rml' index='0' class='es-control {}'>ImGui</button>"
            "</div></div>",
            t("Menu interface"),
            menus_.use_rml_ ? "es-red-wash" : "",
            !menus_.use_rml_ ? "es-red-wash" : "");

        const auto video_label = [&](const char* label, VideoChoice choice, const char* hint = nullptr) {
            const bool restart = video_choice_requires_restart(choice);
            if (!restart && !hint) {
                return std::format("<span class='st-row-label es-text'>{}</span>", t(label));
            }
            std::string out = std::format(
                "<div class='st-row-text'><span class='st-row-label es-text'>{}</span>", t(label));
            if (restart) {
                out += std::format("<span class='st-restart-tag es-amber'>{}</span>",
                                   t("Restart required"));
            }
            if (hint) {
                out += std::format("<span class='st-row-sub es-muted'>{}</span>", t(hint));
            }
            out += "</div>";
            return out;
        };

        // port: app/video-settings.js:8-48 and app/site/next/js/BiMsX6Xn.js:19 @ 91eb5be
        const auto active_preset = effective_graphics_preset(menus_.settings_);
        body += "<div class='st-row es-panel es-line'>" +
                video_label("Graphics preset", VideoChoice::graphics_preset,
                            "Compatibility sets sun shadows off, anti-aliasing off, 2 nearest map lamps, map culling on, and Interface Performance.") +
                "<div class='st-seg'>";
        constexpr std::array<std::pair<GraphicsPreset, const char*>, 4> preset_items{{
            {GraphicsPreset::compat, "Compatibility"},
            {GraphicsPreset::performance, "Performance"},
            {GraphicsPreset::balanced, "Balanced"},
            {GraphicsPreset::quality, "Quality"},
        }};
        for (size_t i = 0; i < preset_items.size(); ++i) {
            const auto [preset_id, preset_label] = preset_items[i];
            body += std::format(
                "<button action='vid-preset' index='{}' class='es-control {}'>{}</button>",
                i, active_preset == preset_id ? "es-red-wash" : "", t(preset_label));
        }
        body += "</div></div>";

        // port: app/interface-mode.js:11-56 and app/video-settings.js:23 @ 91eb5be
        body += std::format(
            "<div class='st-row es-panel es-line'>{}<div class='st-seg'>"
            "<button action='vid-interface' index='0' class='es-control {}'>{}</button>"
            "<button action='vid-interface' index='1' class='es-control {}'>{}</button>"
            "</div></div>",
            video_label("Interface", VideoChoice::interface_mode,
                        "Enhanced: full panel look. Performance: solid panels and fewer effects."),
            menus_.settings_.interface_mode == InterfaceMode::enhanced ? "es-red-wash" : "",
            t("Enhanced"),
            menus_.settings_.interface_mode == InterfaceMode::performance ? "es-red-wash" : "",
            t("Performance"));

        body += std::format(
            "<div class='st-row es-panel es-line'>{}<div class='st-seg'>"
            "<button action='vid-display' index='0' class='es-control {}'>{}</button>"
            "<button action='vid-display' index='1' class='es-control {}'>{}</button>"
            "</div></div>",
            video_label("Display mode", VideoChoice::display_mode),
            menus_.settings_.borderless ? "es-red-wash" : "", t("Borderless"),
            !menus_.settings_.borderless ? "es-red-wash" : "", t("Windowed"));

        const auto video_choices = [&](const char* label, const char* action, int selected,
                                       const auto& choices, const auto& values,
                                       std::optional<VideoChoice> choice = std::nullopt) {
            body += "<div class='st-row es-panel es-line'>" +
                    (choice ? video_label(label, *choice)
                            : std::format("<span class='st-row-label es-text'>{}</span>", t(label))) +
                    "<div class='st-seg'>";
            for (size_t i = 0; i < choices.size(); ++i) {
                body += std::format(
                    "<button action='{}' index='{}' class='es-control {}'>{}</button>",
                    action, values[i], selected == values[i] ? "es-red-wash" : "", t(choices[i]));
            }
            body += "</div></div>";
        };
        video_choices("Anti-Aliasing", "vid-aa", menus_.settings_.anti_aliasing,
                      std::array{"None", "FXAA", "MSAA 2x", "MSAA 4x"}, std::array{0, 1, 2, 3},
                      VideoChoice::anti_aliasing);
        // openVaim 1.5.0 3d-render-scale-v1, Dc2Dm9E6.js:2. The labels are the
        // options' "Render N%" values; the hint carries the current render size.
        int render_scale_index = 2;
        for (std::size_t i = 0; i < render_scale_options.size(); ++i) {
            if (valid_render_scale(menus_.settings_.render_scale) &&
                render_scale_options[i] == menus_.settings_.render_scale) {
                render_scale_index = static_cast<int>(i);
            }
        }
        video_choices("3D render scale", "vid-render-scale", render_scale_index,
                      std::array{"50%", "75%", "100%", "125%"}, std::array{0, 1, 2, 3});
        RECT client{};
        GetClientRect(static_cast<HWND>(menus_.window_), &client);
        const unsigned client_width = client.right > 0 ? static_cast<unsigned>(client.right) : 0;
        const unsigned client_height = client.bottom > 0 ? static_cast<unsigned>(client.bottom) : 0;
        const auto scale_layout = render_scale_layout(client_width, client_height,
                                                      menus_.settings_.render_scale);
        body += std::format(
            "<div class='st-row-note es-text'>{}</div>",
            t(client_width ? render_scale_hint(scale_layout.scene_width, scale_layout.scene_height)
                           : render_scale_hint(0, 0)));
        // openVaim 1.5.0 potato-split-v1 (app/video-settings.js:24-43, 123-145).
        video_choices("Map lamps", "vid-lamps", menus_.settings_.few_map_lamps ? 1 : 0,
                      std::array{"All", "2 nearest"}, std::array{0, 1},
                      VideoChoice::map_lamps);
        video_choices("Map textures", "vid-map-textures",
                      menus_.settings_.flat_map_textures ? 1 : 0,
                      std::array{"Normal", "Flat"}, std::array{0, 1},
                      VideoChoice::map_textures);
        body += toggle_row("vid-sun-shadows", "", "Sun shadows", menus_.settings_.sun_shadows,
                           VideoChoice::sun_shadows);
        body += toggle_row("vid-map-culling", "", "Map culling", menus_.settings_.map_culling);
        body += toggle_row("vid-bot-ragdoll", "", "Bot ragdoll", menus_.settings_.bot_ragdoll);
        body += toggle_row("vid-smooth-aim", "", "Smooth aim", menus_.settings_.smooth_aim);
        video_choices("Anisotropic Filtering", "vid-af", menus_.settings_.anisotropic_filtering,
                      std::array{"Off", "2x", "4x", "8x", "16x"}, std::array{1, 2, 4, 8, 16});
        body += toggle_row("vid-shadow-cascades", "", "Cascaded sun shadows",
                           menus_.settings_.shadow_cascades);
        body += toggle_row("vid-ssao", "", "Ambient occlusion", menus_.settings_.ssao);
        body += toggle_row("vid-map-vfx", "", "Map effects", menus_.settings_.map_vfx);
        body += std::format(
            "<div class='st-row es-panel es-line'><label for='vid-map-vfx-density' "
            "class='st-row-label es-text'>{}</label><div class='st-ctrl'>"
            "<input id='vid-map-vfx-density' field='vid-map-vfx-density' type='range' "
            "class='st-map-density' min='0' max='1' step='0.01' value='{}'/></div></div>",
            t("Map effect density"), menus_.settings_.map_vfx_density);
        video_choices("Agent shadows", "vid-agent-shadows", menus_.settings_.agent_shadows,
                      std::array{"Off", "Blob"}, std::array{0, 1});

        const int monitor_count = std::max(1, GetSystemMetrics(SM_CMONITORS));
        body += "<div class='st-row es-panel es-line'>" +
                video_label("Monitor", VideoChoice::monitor) +
                "<div class='st-seg'>";
        for (int m = 1; m <= monitor_count; ++m) {
            body += std::format(
                "<button action='vid-monitor' index='{}' class='es-control {}'>{}</button>",
                m, menus_.settings_.monitor == m ? "es-red-wash" : "", m);
        }
        body += "</div></div>";

        body += toggle_row("vid-background-limit", "", "Limit FPS in background",
                           menus_.settings_.limit_fps_background);
        body += num_row("background-cap", "Max FPS in background",
                        std::format("{}", menus_.settings_.max_fps_background),
                        std::format("{}", menus_.settings_.max_fps_background), -1, 1);
        body += num_row("cap", "FPS cap (0 for unlimited)",
                        menus_.settings_.cap == 0 ? tr("Unlimited") : std::format("{}", menus_.settings_.cap),
                        std::format("{}", menus_.settings_.cap), -60, 60);
        body += "<div class='st-row es-panel es-line'>" +
                video_label("FPS presets", VideoChoice::fps_cap) +
                "<div class='st-seg'>";
        for (int preset : {0, 144, 240, 360, 480}) {
            body += std::format(
                "<button action='vid-cap' index='{}' class='es-control {}'>{}</button>",
                preset, menus_.settings_.cap == preset ? "es-red-wash" : "",
                preset == 0 ? t("Unlimited") : std::to_string(preset));
        }
        body += "</div></div>";

        // openVaim 1.5.0 Performance counter (app/video-settings.js:83-86,
        // app/frame-meter.js:29-36 at 91eb5be).
        video_choices("Performance counter", "vid-performance-counter",
                      std::clamp(menus_.settings_.performance_counter, 0, 2),
                      std::array{"Off", "On", "On + details"}, std::array{0, 1, 2});

        body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                t("Enemy highlight color") + "</span><div class='st-seg'>";
        const std::array<const char*, 4> highlight_labels{
            "Red (Default)", "Purple (Tritanopia)", "Yellow (Deuteranopia)", "Yellow (Protanopia)"};
        for (int h = 0; h < 4; ++h) {
            body += std::format(
                "<button action='vid-highlight' index='{}' class='es-control {}'>{}</button>",
                h, menus_.settings_.enemy_highlight == h ? "es-red-wash" : "", t(highlight_labels[h]));
        }
        body += "</div></div>";

        if (reflex_available_) {
            body += "<div class='st-row es-panel es-line'>" +
                    video_label("NVIDIA Reflex", VideoChoice::reflex) +
                    "<div class='st-seg'>";
            const std::array<const char*, 3> reflex_labels{"Off", "On", "On + boost"};
            for (int r = 0; r < 3; ++r) {
                body += std::format(
                    "<button action='vid-reflex' index='{}' class='es-control {}'>{}</button>",
                    r, menus_.settings_.reflex == r ? "es-red-wash" : "", t(reflex_labels[r]));
            }
            body += "</div></div>";
        }

        body += std::format(
            "<div class='st-row es-panel es-line'>{}<div class='st-seg'>"
            "<button action='vid-pipeline' index='1' class='es-control {}'>{}</button>"
            "<button action='vid-pipeline' index='0' class='es-control {}'>{}</button>"
            "</div></div>",
            video_label("Pipeline", VideoChoice::pipeline),
            menus_.settings_.threaded ? "es-red-wash" : "", t("VALORANT"),
            !menus_.settings_.threaded ? "es-red-wash" : "", t("Lowest latency"));
        body += toggle_row("vid-killbanner", "", "Kill banner",
                           menus_.settings_.killBanner);
        auto& tracers = menus_.settings_.tracers;
        body += toggle_row("tracer-master", "", "Bullet tracers", tracers.enabled);
        body += std::format(
            "<button action='tracer-expand' class='st-tracer-heading es-control'>{}</button>",
            t("Advanced bullet tracers"));
        if (tracer_controls_open_) {
            // app/advanced-tracers.js:21-33 at 91eb5be.
            body += "<div class='st-tracer-settings es-panel es-line'>";
            video_choices("Appearance", "tracer-mode", int(tracers.custom),
                          std::array{"Original", "Custom"}, std::array{0, 1});
            body += "<button action='tracer-reset' class='es-control'>" + t("Reset tracers") + "</button>";
            if (tracers.custom) {
                const auto tracer_controls = [&](int index) {
                    const auto& look = tracers.look(index);
                    const bool skin = index >= 2;
                    const auto field = std::to_string(index);
                    body += toggle_row("tracer-use", field, skin ? "Use skin tracer" : "Enabled",
                                       look.enabled);
                    body += std::format(
                        "<div class='st-row es-panel es-line'><label for='tracer-color-{}' class='st-row-label'>{}</label>"
                        "<input type='text' id='tracer-color-{}' field='tracer:{}:color' "
                        "class='st-input es-input' maxlength='7' value='{}'/></div>",
                        index, t("Color"), index, index, look.color);
                    for (const auto& range : tracer_ranges) {
                        if (range.value == &TracerLook::chance && (skin || !look.random)) continue;
                        body += std::format(
                            "<div class='st-row es-panel es-line'><label for='tracer-{}-{}' class='st-row-label'>{}</label>"
                            "<span class='st-tracer-value es-muted' id='tracer-value-{}-{}'>{}</span>"
                            "<input type='range' id='tracer-{}-{}' field='tracer:{}:{}' "
                            "class='st-map-density' min='{}' max='{}' step='{}' value='{}'/></div>",
                            index, range.key, t(range.label), index, range.key,
                            tracer_value_label(range, look.*range.value), index, range.key, index, range.key,
                            range.min, range.max, range.step, look.*range.value);
                    }
                    if (!skin) {
                        body += std::format(
                            "<div class='st-row es-panel es-line'><label for='tracer-frequency-{}' class='st-row-label'>{}</label>"
                            "<select id='tracer-frequency-{}' class='es-control' field='tracer:{}:frequency'>",
                            index, t("Frequency"), index, index);
                        for (int frequency = 1; frequency <= 11; ++frequency) {
                            const bool selected = look.random ? frequency == 11 : frequency == look.frequency;
                            const auto label = frequency == 11 ? t("Random") : frequency == 1
                                ? t("Every bullet") : std::format("Every {} bullets", frequency);
                            body += std::format(
                                "<option value='{}' {}>{}</option>", frequency,
                                selected ? "selected" : "", label);
                        }
                        body += "</select></div>";
                    }
                };
                body += "<div class='st-tracer-grid'>";
                for (int index = 0; index < 2; ++index) {
                    body += "<div class='st-tracer-column es-line'><h3>" +
                        t(index == 0 ? "Your shots" : "Enemy shots") + "</h3>";
                    tracer_controls(index);
                    body += "</div>";
                }
                body += "</div><h3>" + t("Skin tracers") + "</h3><div class='st-tracer-grid'>";
                for (int index = 0; index < int(std::size(tracer_skins)); ++index) {
                    const auto& skin = tracer_skins[index];
                    body += std::format("<div class='st-tracer-column es-line'><h4>{} {}</h4>",
                                        t(skin.label), t(skin.weapon));
                    tracer_controls(index + 2);
                    body += "</div>";
                }
                body += "</div>";
            }
            body += "</div>";
        }
        video_choices("Headshot effect", "vid-headshot-effect",
                      static_cast<int>(menus_.settings_.headshot_effect),
                      std::array{"Flash", "Blood"}, std::array{0, 1});
        body += toggle_row("vid-kayo-arms", "", "KAY/O arms in Duels",
                           menus_.settings_.kayo_arms);
        body += toggle_row("vid-valorant-lighting", "", "Valorant lighting",
                           menus_.settings_.valorant_lighting);
        // port: app/video-settings.js:101-105 @91eb5be.
        video_choices("Sky background", "vid-skybox", menus_.settings_.skybox ? 1 : 0,
                      std::array{"Original", "Autumn Field"}, std::array{0, 1});
        body += std::format("<div class='es-muted' style='margin-top:8px;'>{}</div>",
                            t("Display mode, Monitor, FPS cap, NVIDIA Reflex, Pipeline, Anti-aliasing, Map lamps, and Sun shadows changes require restart."));
        body += std::format("<h2 class='st-section-title st-section-gap'>{}</h2>", t("Stats"));
        body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                t("Network buffering") + "</span><div class='st-seg'>";
        const std::array<const char*, 3> buffering_labels{"Minimum", "Moderate", "Maximum"};
        for (int b = 0; b < 3; ++b) {
            body += std::format(
                "<button action='vid-buffering' index='{}' class='es-control {}'>{}</button>",
                b, menus_.settings_.network_buffering == b ? "es-red-wash" : "", t(buffering_labels[b]));
        }
        body += "</div></div>";
        body += toggle_row("vid-network-rtt", "", "Network RTT", menus_.settings_.show_network_rtt);
        body += toggle_row("vid-packet-loss", "", "Packet loss", menus_.settings_.show_packet_loss);
        video_choices("Shooting error graph", "vid-shot-graph", int(menus_.settings_.shot_graph),
                      std::array{"Off", "Graph", "Graph + numbers"}, std::array{0, 1, 2});
        body += "<h2 class='st-section-title st-section-gap'>" + t("Pre-aim aids") + "</h2>";
        body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                t("Preset") + "</span><div class='st-seg'>";
        constexpr std::array<std::pair<const char*, const char*>, 4> aid_presets{
            {{"off", "Off"}, {"easy", "Easy mode"}, {"hard", "Hard mode"}, {"all", "All on"}}};
        for (const auto& [key, label] : aid_presets) {
            const auto preset = angle_aids_preset(key);
            const bool active = menus_.settings_.easy_angle_aids == preset.easy &&
                                menus_.settings_.angle_aids == preset.other;
            body += std::format(
                "<button action='aid-preset' field='{}' class='es-control {}'>{}</button>",
                key, active ? "es-red-wash" : "", t(label));
        }
        body += "</div></div>";
        body += "<div class='st-tracer-grid'>";
        for (const bool easy : {true, false}) {
            const auto& aids = easy ? menus_.settings_.easy_angle_aids : menus_.settings_.angle_aids;
            const auto group = easy ? "easy" : "other";
            body += "<div class='st-tracer-column es-line'><h3>" +
                t(easy ? "Easy drills" : "Other drills") + "</h3>";
            body += toggle_row("aid-order", group, "Kill order", aids.kill_order);
            body += toggle_row("aid-height", group, "Crosshair guide line", aids.height_tick);
            body += toggle_row("aid-xray", group, "Next bot through walls", aids.next_bot_xray);
            body += toggle_row("aid-walls", group, "Head-height wall lines", aids.wall_lines);
            body += "</div>";
        }
        body += "</div>";
    } else if (active_tab == 4) {
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Audio"));
        const int master_pct = int(std::lround(menus_.settings_.volume * 100.0f));
        const int sfx_pct = int(std::lround(menus_.ui_prefs_.sfx_volume * 100.0f));
        const int announcer_pct = int(std::lround(menus_.settings_.announcer_volume * 100.0f));
        body += num_row("vol-master", "Master volume",
                        std::format("{}%", master_pct), std::format("{}", master_pct), -10, 10);
        body += num_row("vol-sfx", "SFX volume",
                        std::format("{}%", sfx_pct), std::format("{}", sfx_pct), -10, 10);
        body += num_row("vol-announcer", "Announcer volume",
                        std::format("{}%", announcer_pct), std::format("{}", announcer_pct), -10, 10);
    } else if (active_tab == 5) {
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Interface language"));
        body += "<div class='lang-grid'>";
        for (const auto& loc : supported_locales) {
            const bool active = loc.id == menus_.ui_prefs_.language;
            body += std::format(
                "<button action='lang-pick' field='{}' class='lang-card es-control {}'>"
                "<div class='lang-card-main'>"
                "<span class='lang-native es-text'>{}</span>"
                "<span class='lang-english es-muted'>{}</span>"
                "</div>"
                "<span class='lang-badge {}'>{}</span>"
                "</button>",
                loc.id, active ? "es-red-wash es-red-line" : "",
                markup(loc.native_name), t(loc.english_name),
                active ? "es-primary" : "es-quiet",
                t(active ? "In use" : "Switch"));
        }
        body += "</div>";

        const auto active_info = locale_info(menus_.ui_prefs_.language);
        body += std::format(
            "<div class='lang-preview es-panel es-line'>"
            "<h3>{} ({})</h3>"
            "<div class='lang-preview-row'>"
            "<span class='lang-chip es-raised es-line'>{}</span>"
            "<span class='lang-chip es-raised es-line'>{}</span>"
            "<span class='lang-chip es-raised es-line'>{}</span>"
            "<span class='lang-chip es-primary'>{}</span>"
            "</div></div>",
            t("Preview"), markup(active_info.native_name),
            t("VALORANT Training"), t("Collection"), t("Settings"), t("Quick start"));
    } else if (active_tab == 6) {
        if (!accounts_scanned_) {
            accounts_scanned_ = true;
            try {
                detected_accounts_ = discover_valorant_accounts(valorant_config_root(), true);
            } catch (const std::exception& err) {
                import_status_ = err.what();
                import_status_bad_ = true;
            }
        }
        const bool can_undo = has_import_backup(menus_.path_);
        body += std::format("<h2 class='st-section-title'>{}</h2>", t("Import VALORANT settings"));
        body += "<div class='imp-actions'>";
        body += std::format("<button action='imp-choose' class='es-primary'>{}</button>",
                            t("Add files..."));
        body += std::format("<button action='imp-detect' class='es-control'>{}</button>",
                            t("Detect VALORANT config"));
        body += std::format("<button action='imp-clear' class='es-control'>{}</button>",
                            t("Clear selected files"));
        body += std::format("<button action='imp-undo' class='es-control' {}>{}</button>",
                            can_undo ? "" : "disabled", t("Undo last import"));
        body += "</div>";

        if (!detected_accounts_.empty()) {
            body += "<div class='st-row es-panel es-line'><span class='st-row-label es-text'>" +
                    t("Detected accounts") + "</span><div class='st-seg'>";
            for (size_t i = 0; i < detected_accounts_.size(); ++i) {
                body += std::format(
                    "<button action='imp-account' index='{}' class='es-control'>{}</button>",
                    i, markup(detected_accounts_[i].account_id.substr(
                           0, std::min<size_t>(12, detected_accounts_[i].account_id.size()))));
            }
            body += "</div></div>";
        }

        if (!import_status_.empty()) {
            body += std::format("<div class='{}' style='margin:6px 0 10px;'>{}</div>",
                                import_status_bad_ ? "es-red-2" : "es-green",
                                markup(import_status_));
        }

        if (import_preview_) {
            body += std::format("<h3 class='st-section-title st-section-gap'>{}</h3>",
                                t("Review import"));
            if (import_preview_->diffs.empty()) {
                body += std::format("<div class='st-row es-panel es-line es-muted'>{}</div>",
                                    t("Imported settings already match your current AimVal values."));
            } else {
                for (const auto& diff : import_preview_->diffs) {
                    body += std::format(
                        "<div class='imp-diff-row es-panel es-line'>"
                        "<span class='es-text'>{}</span>"
                        "<div class='imp-diff-vals'>"
                        "<span class='es-muted'>{}</span>"
                        "<span class='es-red'>-&gt;</span>"
                        "<strong class='es-green'>{}</strong>"
                        "</div></div>",
                        markup(diff.label), markup(diff.before), markup(diff.after));
                }
            }
            body += std::format(
                "<div style='margin-top:12px;'>"
                "<button action='imp-apply' class='es-primary' style='height:38px;line-height:36px;' {}>{}</button>"
                "</div>",
                import_preview_->changed ? "" : "disabled", t("Apply import"));
        } else {
            body += std::format(
                "<div class='st-row es-panel es-line es-muted'><span>{}</span></div>",
                t("RiotUserSettings.ini and BackupKeybinds.json are read only. VALORANT files are never modified."));
        }
    }

    set_text(document_, "st-body", body);
    if (!num_edit_field_.empty()) {
        if (auto* input = document_->GetElementById("active-num-input")) {
            input->Focus();
        }
    }
}

bool PlayerScreens::handle_settings_action(const std::string& action, Rml::Element* element)
{
    const int index = element->GetAttribute<int>("index", -1);
    const std::string field = element->GetAttribute<Rml::String>("field", {});
    auto& s = menus_.settings_;

    if (action == "aid-preset") {
        const auto preset = angle_aids_preset(field);
        s.easy_angle_aids = preset.easy;
        s.angle_aids = preset.other;
        menus_.save();
        return true;
    }
    if (action == "aid-order" || action == "aid-height" || action == "aid-xray" || action == "aid-walls") {
        auto& aids = field == "easy" ? s.easy_angle_aids : s.angle_aids;
        auto& value = action == "aid-order"  ? aids.kill_order
                    : action == "aid-height" ? aids.height_tick
                    : action == "aid-xray"   ? aids.next_bot_xray
                                             : aids.wall_lines;
        value = !value;
        menus_.save();
        return true;
    }
    if (action == "vid-shot-graph" && index >= 0 && index < int(shot_graph_mode_names.size())) {
        s.shot_graph = static_cast<ShotGraphMode>(index);
        menus_.save();
        return true;
    }
    if (action == "tracer-expand") {
        tracer_controls_open_ = !tracer_controls_open_;
        return true;
    }
    if (action.starts_with("tracer-")) {
        if (action == "tracer-master") {
            s.tracers.enabled = !s.tracers.enabled;
        } else if (action == "tracer-mode") {
            s.tracers.custom = index == 1;
        } else if (action == "tracer-reset") {
            const bool enabled = s.tracers.enabled;
            s.tracers = {};
            s.tracers.enabled = enabled;
        } else {
            double target{};
            if (!parse_double(field, target) || target < 0 ||
                target >= double(s.tracers.skins.size() + 2)) return false;
            auto& look = s.tracers.look(int(target));
            if (action == "tracer-use") {
                look.enabled = !look.enabled;
            }
        }
        menus_.save();
        return true;
    }
    if (action == "st-tab" && index >= 0 && index < int(settings_tabs.size())) {
        menus_.settings_tab_ = index;
        num_edit_field_.clear();
        menus_.binding_.clear();
        return true;
    }
    if (action == "num-edit" && !field.empty()) {
        num_edit_field_ = field;
        return true;
    }
    if (action == "num-cancel") {
        num_edit_field_.clear();
        return true;
    }
    if (action == "num-step" && !field.empty()) {
        const double delta = element->GetAttribute<double>("step", 0.0);
        if (field == "sens") {
            s.sensitivity = std::clamp(s.sensitivity + delta, 0.001, 10.0);
        } else if (field == "ads") {
            s.ads = std::clamp(s.ads + delta, 0.01, 10.0);
        } else if (field == "scope") {
            s.scope = std::clamp(s.scope + delta, 0.01, 10.0);
        } else if (field == "dpi") {
            s.dpi = std::clamp(s.dpi + int(std::lround(delta)), 50, 32000);
        } else if (field == "other-sens") {
            sens_other_value_ = std::clamp(sens_other_value_ + delta, 0.001, 100.0);
            return true;
        } else if (field == "background-cap") {
            s.max_fps_background = std::clamp(s.max_fps_background + int(std::lround(delta)), 1, 10000);
        } else if (field == "cap") {
            s.cap = std::clamp(s.cap + int(std::lround(delta)), 0, 10000);
        } else if (field == "vol-master") {
            s.volume = std::clamp(s.volume + float(delta) / 100.0f, 0.0f, 1.0f);
        } else if (field == "vol-sfx") {
            menus_.ui_prefs_.sfx_volume = std::clamp(
                menus_.ui_prefs_.sfx_volume + float(delta) / 100.0f, 0.0f, 1.0f);
            menus_.save_ui_prefs();
            return true;
        } else if (field == "vol-announcer") {
            s.announcer_volume = std::clamp(
                s.announcer_volume + float(delta) / 100.0f, 0.0f, 1.0f);
        } else if (field.starts_with("xh:")) {
            const auto key = field.substr(3);
            auto& target = (key == "sniperDotThickness" || key == "sniperDotOpacity")
                ? s.crosshair : active_crosshair_node(s.crosshair, xh_scope_);
            double fallback = 1.0, low = 0.0, high = 10.0;
            if (key.ends_with("Opacity")) {
                fallback = key.starts_with("inner") ? 0.8 : key.starts_with("outer") ? 0.35 : 0.75;
                high = 1.0;
            } else if (key.ends_with("Length")) {
                fallback = key.starts_with("inner") ? 6.0 : 2.0;
                high = key.starts_with("inner") ? 20.0 : 10.0;
            } else if (key.ends_with("Offset")) {
                fallback = key.starts_with("inner") ? 3.0 : 10.0;
                high = key.starts_with("inner") ? 20.0 : 40.0;
            } else if (key.ends_with("Scale")) {
                fallback = 1.0;
                high = 3.0;
            } else if (key == "outlineThickness" || key == "centerDotThickness") {
                fallback = key == "outlineThickness" ? 1.0 : 2.0;
                high = 6.0;
            } else if (key == "sniperDotThickness") {
                fallback = 1.0;
                high = 4.0;
            }
            const double cur = target.value(key, fallback);
            target[key] = std::clamp(cur + delta, low, high);
        }
        menus_.save();
        return true;
    }
    if (action == "sens-ads-mode" && (index == 0 || index == 1)) {
        s.ads_toggle = (index == 1);
        menus_.save();
        return true;
    }
    if (action == "sens-scope-zoom" && (index == 0 || index == 1)) {
        s.scope_zoom_key_only = (index == 1);
        menus_.save();
        return true;
    }
    if (action == "sens-crouch-mode" && (index == 0 || index == 1)) {
        s.crouch_toggle = (index == 1);
        menus_.save();
        return true;
    }
    if (action == "scroll-jump" && index >= 0 && index <= 3) {
        s.scroll_jump = index;
        menus_.save();
        return true;
    }
    if (action == "scroll-cycle" && (index == 0 || index == 1)) {
        s.scroll_cycle = (index == 1);
        menus_.save();
        return true;
    }
    if (action == "sens-movement" && (index == 0 || index == 1)) {
        s.movement_ruleset = index == 1 ? "valorant" : "upstream";
        menus_.save();
        return true;
    }
    if (action == "sens-game" && !field.empty()) {
        sens_other_game_ = field;
        return true;
    }
    if (action == "sens-use-conv") {
        if (const auto* game = find_sens_game(sens_other_game_)) {
            const double val = convert_to_valorant_sens(sens_other_value_, game->yaw);
            if (val > 0.0) {
                s.sensitivity = std::clamp(std::round(val * 1000.0) / 1000.0, 0.001, 10.0);
                menus_.save();
                sens_status_ = std::format("Sensitivity set to {:.3f}.", s.sensitivity);
            }
        }
        return true;
    }
    if (action == "xh-bg" && index >= 0 && index <= 2) {
        xh_bg_ = index;
        return true;
    }
    if (action == "xh-err") {
        xh_err_preview_ = !xh_err_preview_;
        return true;
    }
    if (action == "xh-preset" && index >= 0 && unsigned(index) < std::size(crosshair_presets)) {
        s.crosshair.update(preset_settings(crosshair_presets[index]));
        xh_scope_ = "primary";
        num_edit_field_.clear();
        menus_.save();
        return true;
    }
    if (action == "xh-scope" && !field.empty()) {
        xh_scope_ = field;
        num_edit_field_.clear();
        return true;
    }
    if (action == "xh-color" && index >= 0 && index <= 8) {
        auto& cfg = active_crosshair_node(s.crosshair, xh_scope_);
        cfg["colorIndex"] = index;
        menus_.save();
        return true;
    }
    if (action == "xh-sniper-color" && index >= 0 && index <= 8) {
        s.crosshair["sniperColorIndex"] = index;
        menus_.save();
        return true;
    }
    if (action == "xh-root-toggle" && !field.empty()) {
        s.crosshair[field] = !s.crosshair.value(field, field != "advancedOptions" &&
                                                field != "primaryOnShotguns");
        menus_.save();
        return true;
    }
    if (action == "xh-toggle" && !field.empty()) {
        auto& cfg = active_crosshair_node(s.crosshair, xh_scope_);
        const bool fallback = field != "centerDot" && field != "overrideErrorOffset" &&
            !field.ends_with("VerticalSeparate") && field != "innerMovementError";
        cfg[field] = !cfg.value(field, fallback);
        menus_.save();
        return true;
    }
    if (action == "kb-bind" && !field.empty() && (index == 0 || index == 1)) {
        menus_.binding_ = field;
        menus_.bind_slot_ = static_cast<unsigned>(index);
        return true;
    }
    if (action == "vid-rml" && (index == 0 || index == 1)) {
        menus_.use_rml_ = (index == 1);
        menus_.save_menu_backend();
        return true;
    }
    if (action == "vid-preset" && index >= 0 && index <= 3) {
        constexpr std::array presets{GraphicsPreset::compat, GraphicsPreset::performance,
                                     GraphicsPreset::balanced, GraphicsPreset::quality};
        apply_graphics_preset(s, presets[index]);
        menus_.save();
        return true;
    }
    if (action == "vid-interface" && (index == 0 || index == 1)) {
        s.interface_mode = index == 1 ? InterfaceMode::performance : InterfaceMode::enhanced;
        menus_.save();
        return true;
    }
    if (action == "vid-display" && (index == 0 || index == 1)) {
        s.borderless = (index == 0);
        menus_.save();
        return true;
    }
    if (action == "vid-monitor" && index >= 1) {
        s.monitor = index;
        menus_.save();
        return true;
    }
    if (action == "vid-background-limit") {
        s.limit_fps_background = !s.limit_fps_background;
        menus_.save();
        return true;
    }
    if (action == "vid-cap" && index >= 0) {
        s.cap = index;
        menus_.save();
        return true;
    }
    if (action == "vid-aa" && index >= 0 && index <= 3) {
        s.anti_aliasing = index;
        menus_.save();
        return true;
    }
    if (action == "vid-render-scale" && index >= 0 &&
        index < static_cast<int>(render_scale_options.size())) {
        s.render_scale = render_scale_options[static_cast<std::size_t>(index)];
        menus_.save();
        return true;
    }
    if (action == "vid-lamps" && (index == 0 || index == 1)) {
        s.few_map_lamps = index == 1;
        menus_.save();
        return true;
    }
    if (action == "vid-map-textures" && (index == 0 || index == 1)) {
        s.flat_map_textures = index == 1;
        menus_.save();
        return true;
    }
    if (action == "vid-sun-shadows") {
        s.sun_shadows = !s.sun_shadows;
        menus_.save();
        return true;
    }
    if (action == "vid-map-culling") {
        s.map_culling = !s.map_culling;
        menus_.save();
        return true;
    }
    if (action == "vid-bot-ragdoll") {
        s.bot_ragdoll = !s.bot_ragdoll;
        menus_.save();
        return true;
    }
    if (action == "vid-smooth-aim") {
        s.smooth_aim = !s.smooth_aim;
        menus_.save();
        return true;
    }
    if (action == "vid-performance-counter" && index >= 0 && index <= 2) {
        s.performance_counter = index;
        menus_.save();
        return true;
    }
    if (action == "vid-af" && (index == 1 || index == 2 || index == 4 || index == 8 || index == 16)) {
        s.anisotropic_filtering = index;
        menus_.save();
        return true;
    }
    if (action == "vid-reflex" && index >= 0 && index <= 2) {
        s.reflex = index;
        menus_.save();
        return true;
    }
    if (action == "vid-pipeline" && (index == 0 || index == 1)) {
        s.threaded = (index == 1);
        menus_.save();
        return true;
    }
    if (action == "vid-highlight" && index >= 0 && index <= 3) {
        s.enemy_highlight = index;
        menus_.save();
        return true;
    }
    if (action == "vid-killbanner") {
        s.killBanner = !s.killBanner;
        menus_.save();
        return true;
    }
    if (action == "vid-headshot-effect" && (index == 0 || index == 1)) {
        s.headshot_effect = index == 1 ? HeadshotEffect::blood : HeadshotEffect::flash;
        menus_.save();
        return true;
    }
    if (action == "vid-kayo-arms") {
        s.kayo_arms = !s.kayo_arms;
        menus_.save();
        return true;
    }
    if (action == "ctl-invert-y") {
        s.invert_mouse_y = !s.invert_mouse_y;
        menus_.save();
        return true;
    }
    if (action == "ctl-raw-input-buffer") {
        s.raw_input_buffer = !s.raw_input_buffer;
        menus_.save();
        return true;
    }
    if (action == "ctl-default-walk") {
        s.default_to_walk = !s.default_to_walk;
        menus_.save();
        return true;
    }
    if (action == "vid-valorant-lighting") {
        s.valorant_lighting = !s.valorant_lighting;
        menus_.save();
        return true;
    }
    if (action == "vid-skybox" && (index == 0 || index == 1)) {
        s.skybox = index == 1;
        menus_.save();
        return true;
    }
    if (action == "vid-shadow-cascades") {
        s.shadow_cascades = !s.shadow_cascades;
        menus_.save();
        return true;
    }
    if (action == "vid-ssao") {
        s.ssao = !s.ssao;
        menus_.save();
        return true;
    }
    if (action == "vid-map-vfx") {
        s.map_vfx = !s.map_vfx;
        menus_.save();
        return true;
    }
    if (action == "vid-agent-shadows" && index >= 0 && index <= 1) {
        s.agent_shadows = index;
        menus_.save();
        return true;
    }
    if (action == "vid-buffering" && index >= 0 && index <= 2) {
        s.network_buffering = index;
        menus_.save();
        return true;
    }
    if (action == "vid-network-rtt") {
        s.show_network_rtt = !s.show_network_rtt;
        menus_.save();
        return true;
    }
    if (action == "vid-packet-loss") {
        s.show_packet_loss = !s.show_packet_loss;
        menus_.save();
        return true;
    }
    if (action == "lang-pick" && !field.empty()) {
        menus_.ui_prefs_.language = normalize_locale(field);
        menus_.save_ui_prefs();
        reload_locale();
        return true;
    }
    if (action == "imp-detect") {
        import_status_.clear();
        import_status_bad_ = false;
        try {
            detected_accounts_ = discover_valorant_accounts(valorant_config_root(), true);
            if (detected_accounts_.empty()) {
                import_status_ = "No VALORANT config files found.";
                import_status_bad_ = true;
            } else {
                import_preview_ = preview_valorant_import(detected_accounts_.front().files, s, true);
            }
        } catch (const std::exception& err) {
            import_status_ = err.what();
            import_status_bad_ = true;
        }
        return true;
    }
    if (action == "imp-account" && index >= 0 && size_t(index) < detected_accounts_.size()) {
        import_status_.clear();
        import_status_bad_ = false;
        try {
            import_preview_ = preview_valorant_import(detected_accounts_[index].files, s, true);
        } catch (const std::exception& err) {
            import_status_ = err.what();
            import_status_bad_ = true;
        }
        return true;
    }
    if (action == "imp-choose") {
        import_status_.clear();
        import_status_bad_ = false;
        try {
            if (valorant_running()) {
                throw std::runtime_error("Close VALORANT before importing.");
            }
            const auto files = pick_valorant_files(static_cast<HWND>(menus_.window_));
            if (!files.empty()) {
                import_preview_ = preview_valorant_import(files, s, true);
            }
        } catch (const std::exception& err) {
            import_status_ = err.what();
            import_status_bad_ = true;
        }
        return true;
    }
    if (action == "imp-clear") {
        import_preview_.reset();
        import_status_.clear();
        import_status_bad_ = false;
        return true;
    }
    if (action == "imp-apply" && import_preview_) {
        try {
            apply_valorant_import(menus_.path_, s, import_preview_->next);
            s = import_preview_->next;
            import_preview_.reset();
            import_status_ = "Import applied. Backup saved.";
            import_status_bad_ = false;
        } catch (const std::exception& err) {
            import_status_ = err.what();
            import_status_bad_ = true;
        }
        return true;
    }
    if (action == "imp-undo") {
        try {
            s = undo_valorant_import(menus_.path_, menus_.default_settings_);
            import_preview_.reset();
            import_status_ = "Previous settings restored.";
            import_status_bad_ = false;
        } catch (const std::exception& err) {
            import_status_ = err.what();
            import_status_bad_ = true;
        }
        return true;
    }
    return false;
}

void PlayerScreens::handle_input_commit(Rml::Element* element, bool blur_only)
{
    if (!element) {
        return;
    }
    const std::string field = element->GetAttribute<Rml::String>("field", {});
    if (element->GetTagName() != "input" &&
        !(element->GetTagName() == "select" && field.starts_with("tracer:"))) return;
    auto* control = dynamic_cast<Rml::ElementFormControl*>(element);
    const std::string raw = control ? control->GetValue()
                                    : element->GetAttribute<Rml::String>("value", {});
    if (field.empty()) {
        return;
    }
    if (field.starts_with("tracer:")) {
        const auto separator = field.find(':', 7);
        double target{};
        auto& tracers = menus_.settings_.tracers;
        if (separator == std::string::npos ||
            !parse_double(std::string_view(field).substr(7, separator - 7), target) ||
            target < 0 || target >= double(tracers.skins.size() + 2)) return;
        auto& look = tracers.look(int(target));
        const auto key = std::string_view(field).substr(separator + 1);
        if (key == "color") {
            if (!valid_tracer_color(raw) || raw == look.color) return;
            look.color = raw;
        } else if (key == "frequency") {
            double value{};
            if (target >= 2 || !parse_double(raw, value) || value < 1 || value > 11) return;
            const bool random = value == 11;
            update_ = look.random != random;
            look.random = random;
            if (!random) look.frequency = int(value);
        } else {
            const auto range = std::ranges::find(tracer_ranges, key, &TracerRange::key);
            double value{};
            if (range == std::end(tracer_ranges) || !parse_double(raw, value)) return;
            value = std::clamp(value, range->min, range->max);
            if (look.*range->value == value) return;
            look.*range->value = value;
            if (auto* label = document_->GetElementById(std::format("tracer-value-{}-{}", int(target), range->key)))
                label->SetInnerRML(tracer_value_label(*range, value));
        }
        menus_.save();
        return;
    }
    if (field == "vid-map-vfx-density") {
        double value{};
        if (parse_double(raw, value)) {
            const float density = static_cast<float>(std::clamp(value, 0.0, 1.0));
            if (menus_.settings_.map_vfx_density != density) {
                menus_.settings_.map_vfx_density = density;
                menus_.save();
            }
        }
        return;
    }
    if (field.starts_with("creator:")) {
        if (handle_creator_field(field, raw) && !blur_only) {
            update_ = true;
        }
        return;
    }
    if (field == "xh:color" || field == "xh:sniperColor") {
        if (valid_hex_color(raw)) {
            if (field == "xh:sniperColor") {
                menus_.settings_.crosshair["sniperColor"] = raw;
                menus_.settings_.crosshair["sniperColorIndex"] = 8;
            } else {
                auto& cfg = active_crosshair_node(menus_.settings_.crosshair, xh_scope_);
                cfg["color"] = raw;
                cfg["colorIndex"] = 8;
            }
            menus_.save();
        }
        if (!blur_only) {
            update_ = true;
        }
        return;
    }
    if (blur_only) {
        return;
    }
    double val = 0.0;
    if (!parse_double(raw, val)) {
        num_edit_field_.clear();
        update_ = true;
        return;
    }
    auto& s = menus_.settings_;
    if (field == "sens") {
        s.sensitivity = std::clamp(val, 0.001, 10.0);
    } else if (field == "ads") {
        s.ads = std::clamp(val, 0.01, 10.0);
    } else if (field == "scope") {
        s.scope = std::clamp(val, 0.01, 10.0);
    } else if (field == "dpi") {
        s.dpi = std::clamp(int(std::lround(val)), 50, 32000);
    } else if (field == "other-sens") {
        sens_other_value_ = std::clamp(val, 0.001, 100.0);
        num_edit_field_.clear();
        update_ = true;
        return;
    } else if (field == "background-cap") {
        s.max_fps_background = std::clamp(int(std::lround(val)), 1, 10000);
    } else if (field == "cap") {
        s.cap = std::clamp(int(std::lround(val)), 0, 10000);
    } else if (field == "vol-master") {
        s.volume = std::clamp(float(val) / 100.0f, 0.0f, 1.0f);
    } else if (field == "vol-sfx") {
        menus_.ui_prefs_.sfx_volume = std::clamp(float(val) / 100.0f, 0.0f, 1.0f);
        menus_.save_ui_prefs();
        num_edit_field_.clear();
        update_ = true;
        return;
    } else if (field == "vol-announcer") {
        s.announcer_volume = std::clamp(float(val) / 100.0f, 0.0f, 1.0f);
    } else if (field.starts_with("xh:")) {
        const auto key = field.substr(3);
        auto& target = (key == "sniperDotThickness" || key == "sniperDotOpacity")
            ? s.crosshair : active_crosshair_node(s.crosshair, xh_scope_);
        double high = 10.0;
        if (key.ends_with("Opacity")) {
            high = 1.0;
        } else if (key.ends_with("Length")) {
            high = key.starts_with("inner") ? 20.0 : 10.0;
        } else if (key.ends_with("Offset")) {
            high = key.starts_with("inner") ? 20.0 : 40.0;
        } else if (key.ends_with("Scale")) {
            high = 3.0;
        } else if (key == "outlineThickness" || key == "centerDotThickness") {
            high = 6.0;
        } else if (key == "sniperDotThickness") {
            high = 4.0;
        }
        target[key] = std::clamp(val, 0.0, high);
    }
    menus_.save();
    num_edit_field_.clear();
    update_ = true;
}

}
