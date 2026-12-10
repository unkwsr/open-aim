#include "menus.hpp"
#include "player_screens.hpp"

#include "../installer_common/theme.hpp"
#include "av/core/json.hpp"
#include "av/platform/window.hpp"
#include "av/render/d3d11_renderer.hpp"
#include "av/sim/scene_doc.hpp"
#include "creator_map.hpp"
#include "updates.hpp"

#include <commctrl.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <format>
#include <random>
#include <stdexcept>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace aimval {
namespace {
namespace theme = av::installer::theme;
constexpr const char* ranks[]{
    "Iron", "Bronze", "Silver", "Gold", "Platinum",
    "Diamond", "Ascendant", "Immortal", "Radiant"
};
constexpr const char* types[]{"All types", "Aim", "Hold", "Flash", "Moment"};
constexpr std::string_view type_ids[]{"", "aim", "hold", "flash", "moment"};
constexpr float control_height = 32;
bool capture_combat_report_fixture{};
std::string lobby_capture_view_mode;
std::optional<std::array<int, 2>> menu_capture_size;

ImVec4 ink(COLORREF value)
{
    return {GetRValue(value) / 255.f, GetGValue(value) / 255.f,
            GetBValue(value) / 255.f, 1};
}

void set_theme()
{
    auto& style = ImGui::GetStyle();
    for (auto& color : style.Colors) {
        color = ink(theme::border);
    }
    style.Colors[ImGuiCol_Text] = ink(theme::text);
    style.Colors[ImGuiCol_TextDisabled] = ink(theme::muted);
    style.Colors[ImGuiCol_WindowBg] = ink(theme::background);
    style.Colors[ImGuiCol_ChildBg] = ink(theme::panel);
    style.Colors[ImGuiCol_PopupBg] = ink(theme::panel);
    style.Colors[ImGuiCol_ScrollbarBg] = ink(theme::panel);
    style.Colors[ImGuiCol_TableRowBg] = ink(theme::panel);
    style.Colors[ImGuiCol_TableHeaderBg] = ink(theme::raised);
    for (auto color : {ImGuiCol_Button, ImGuiCol_FrameBg,
                      ImGuiCol_Tab, ImGuiCol_TableRowBgAlt, ImGuiCol_ScrollbarGrab}) {
        style.Colors[color] = ink(theme::raised);
    }
    for (auto color : {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_HeaderHovered,
                      ImGuiCol_TabHovered, ImGuiCol_FrameBgActive, ImGuiCol_HeaderActive,
                      ImGuiCol_ScrollbarGrabHovered, ImGuiCol_ScrollbarGrabActive}) {
        style.Colors[color] = ink(theme::hover);
    }
    style.Colors[ImGuiCol_ButtonActive] = ink(theme::border);
    style.Colors[ImGuiCol_Header] = ink(theme::border);
    style.Colors[ImGuiCol_TabSelected] = ink(theme::hover);
    style.Colors[ImGuiCol_CheckMark] = ink(theme::accent);
    style.Colors[ImGuiCol_SliderGrab] = ink(theme::dim);
    style.Colors[ImGuiCol_SliderGrabActive] = ink(theme::dim);
    style.Colors[ImGuiCol_TextSelectedBg] = ink(theme::border);
    style.Colors[ImGuiCol_NavCursor] = ink(theme::accent_hover);
    style.WindowPadding = {24, 20};
    style.FramePadding = {10, 8};
    style.ItemSpacing = {10, 8};
    style.CellPadding = {10, 3};
    style.FrameRounding = 4;
    style.ChildRounding = 4;
    style.PopupRounding = 4;
    style.WindowBorderSize = 0;
    style.FrameBorderSize = 1;
}

LRESULT CALLBACK menu_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp,
                           UINT_PTR id, DWORD_PTR data)
{
    auto& menus = *reinterpret_cast<Menus*>(data);
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(window, menu_proc, id);
    }
    if (menus.message(msg, wp, lp)) {
        return msg == WM_XBUTTONDOWN ? TRUE : 0;
    }
    return DefSubclassProc(window, msg, wp, lp);
}

std::string key_name(unsigned vk)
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
    }
    const auto scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    char name[32]{};
    const auto code = ((scan & 0xff) << 16) | ((scan & 0xff00) ? (1 << 24) : 0);
    return GetKeyNameTextA(code, name, sizeof(name)) ? name : std::to_string(vk);
}
}

bool Menus::button(const char* text, float width, bool primary)
{
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Text, ink(theme::background));
        ImGui::PushStyleColor(ImGuiCol_Button, ink(theme::accent));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ink(theme::accent_hover));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ink(theme::pressed));
    }
    const bool clicked = ImGui::Button(text, {width, control_height});
    if (primary) {
        ImGui::PopStyleColor(4);
    }
    return clicked;
}

void Menus::configure_menu_size(std::optional<std::array<int, 2>> capture_size)
{
    menu_capture_size = capture_size;
}

void Menus::configure_combat_report_fixture(bool enabled)
{
    capture_combat_report_fixture = enabled;
}

void Menus::configure_lobby_capture(std::string view)
{
    lobby_capture_view_mode = std::move(view);
}

std::string_view Menus::lobby_capture_view()
{
    return lobby_capture_view_mode;
}

namespace {

}

Menus::Menus(const av::D3D11Renderer& renderer, void* window, std::filesystem::path file,
             PlayerSettings settings, Screen initial, int initial_tab, bool use_rml,
             std::optional<std::string> movement_ruleset)
    : window_(window), path_(std::move(file)), settings_(std::move(settings)),
      default_settings_(settings_), startup_settings_(settings_),
      session_movement_ruleset_(std::move(movement_ruleset)),
      ui_prefs_path_(ui_preferences_path(path_)),
      ui_prefs_(load_ui_preferences(ui_prefs_path_)), screen_(initial),
      settings_tab_(initial_tab), use_rml_(use_rml && !has_imgui_preference(path_))
{
    const auto data = av::executable_folder() / "data";
    settings_.profile_directory = default_settings_.profile_directory = path_.parent_path();
    const auto duel_rules = av::read_json(data / "rulesets/duels.json");
    for (const auto& tier : duel_rules.at("loadouts")) {
        duel_weapon_tiers_.emplace_back(tier.at("name").get<std::string>(),
                                       tier.at("weapons").get<std::vector<std::string>>());
    }
    if (capture_combat_report_fixture) {
        combat_report_ = combat_report_fixture();
    }
    if (lobby_capture_view_mode == "playlist-result") {
        result_.seconds = 42.3;
        result_.score = 1850.0;
        result_.hit_rate = 0.64;
        result_.kills = 18;
        result_.end_reason = "cleared";
        result_.rank = 4;
    }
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
    maps_ = {"*", ""};
    map_names_ = {"All maps", "Arena"};
    const auto maps = av::read_json(data / "maps.json").at("maps");
    for (const auto& [id, map] : maps.items()) {
        maps_.push_back(id);
        map_names_.push_back(map.at("name"));
    }
    IMGUI_CHECKVERSION();
    context_ = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NoMouseCursorChange;
    const auto windows = _wgetenv(L"WINDIR");
    if (windows) {
        const auto font = std::filesystem::path(windows) / "Fonts/bahnschrift.ttf";
        if (std::filesystem::exists(font)) {
            io.Fonts->AddFontFromFileTTF(font.string().c_str(), theme::body + 1.f);
            io.Fonts->AddFontFromFileTTF(font.string().c_str(), theme::heading);
        }
    }
    set_theme();
    const auto hwnd = static_cast<HWND>(window_);
    if (menu_capture_size && !SetWindowPos(hwnd, nullptr, 0, 0, (*menu_capture_size)[0],
        (*menu_capture_size)[1], SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER)) {
        ImGui::DestroyContext(context_);
        throw std::runtime_error("Cannot size the AimVal menu capture");
    }
    const bool win32 = ImGui_ImplWin32_Init(hwnd);
    const bool dx11 = win32 && ImGui_ImplDX11_Init(renderer.device(), renderer.context());
    if (!dx11 || !SetWindowSubclass(hwnd, menu_proc, 1, reinterpret_cast<DWORD_PTR>(this))) {
        if (dx11) {
            ImGui_ImplDX11_Shutdown();
        }
        if (win32) {
            ImGui_ImplWin32_Shutdown();
        }
        ImGui::DestroyContext(context_);
        throw std::runtime_error("Cannot initialize AimVal menus");
    }
}

Menus::~Menus()
{
    RemoveWindowSubclass(static_cast<HWND>(window_), menu_proc, 1);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext(context_);
}

bool Menus::message(unsigned msg, std::uintptr_t wp, std::intptr_t lp)
{
    const bool overlay_visible = match_overlay_visible_.load() || buy_menu_open_.load();
    if (!open() && !overlay_visible) {
        return false;
    }
    if (!open() && overlay_visible) {
        const bool is_buy = buy_menu_open_.load() && !match_overlay_visible_.load();
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
            if (!(lp & (1 << 30))) {
                if (is_buy) close_buy_menu();
                else request_match_overlay(MatchOverlayAction::resume);
            }
            return true;
        }
        if (is_buy && msg == WM_KEYDOWN && !(lp & (1 << 30))) {
            if (const auto it = settings_.binds.find("buyMenu"); it != settings_.binds.end() &&
                it->is_array() && std::ranges::any_of(*it, [&](const auto& code) {
                    return code.is_number_integer() && code.template get<int>() == static_cast<int>(wp);
                })) {
                close_buy_menu();
                return true;
            }
        }
        const bool input = msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN ||
            msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP ||
            msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP || msg == WM_MOUSEWHEEL ||
            msg == WM_MOUSEHWHEEL || msg == WM_MOUSELEAVE || msg == WM_KEYDOWN ||
            msg == WM_KEYUP || msg == WM_CHAR;
        if (input) {
            std::lock_guard lock(match_message_mutex_);
            match_messages_.push_back({msg, wp, lp});
            return true;
        }
        return false;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        if (!(lp & (1 << 30))) {
            if (!binding_.empty()) {
                binding_.clear();
            } else {
                escape_ = true;
            }
        }
        return true;
    }
    if (!binding_.empty()) {
        unsigned key{};
        switch (msg) {
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            key = static_cast<unsigned>(wp);
            if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU) {
                key = MapVirtualKeyW((lp >> 16 & 0xff) | (lp & (1 << 24) ? 0xe000 : 0),
                                     MAPVK_VSC_TO_VK_EX);
            }
            break;
        case WM_LBUTTONDOWN: key = VK_LBUTTON; break;
        case WM_RBUTTONDOWN: key = VK_RBUTTON; break;
        case WM_MBUTTONDOWN: key = VK_MBUTTON; break;
        case WM_XBUTTONDOWN: key = GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
            break;
        case WM_MOUSEWHEEL: key = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 255 : 256; break;
        }
        if (key) {
            settings_.binds.at(binding_)[bind_slot_] = key == VK_DELETE ? 0 : key;
            for (auto& slot : settings_.binds.at(binding_)) {
                if (slot.is_null()) {
                    slot = 0;
                }
            }
            binding_.clear();
            changed_binding_ = true;
            if (use_rml_ && player_screens_) {
                save();
                player_screens_->invalidate();
            }
            return true;
        }
        return true;
    }
    if (use_rml_ && player_screens_) {
        return player_screens_->message(msg, wp, lp);
    }
    return ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(window_), msg, wp, lp) != 0;
}

void Menus::save()
{
    if (!path_.empty()) {
        try {
            save_player_settings(path_, settings_);
            error_.clear();
        } catch (const std::exception&) {
            error_ = "Could not save AimVal settings.";
        }
    }
}

void Menus::save_ui_prefs()
{
    if (!ui_prefs_path_.empty()) {
        try {
            save_ui_preferences(ui_prefs_path_, ui_prefs_);
            error_.clear();
        } catch (const std::exception&) {
            error_ = "Could not save AimVal UI preferences.";
        }
    }
}

void Menus::set_language(std::string_view code)
{
    ui_prefs_.language = normalize_locale(code);
    if (player_screens_) {
        player_screens_->reload_locale();
    }
}

void Menus::open_agent_picker()
{
    return_to_ = screen_;
    set_screen(Screen::agent_picker);
}

void Menus::set_screen(Screen next)
{
    if (next != Screen::playing && next != Screen::settings) {
        match_overlay_.close();
        publish_match_overlay();
        clear_match_messages();
    }
    if (screen_ == Screen::playing || next == Screen::playing) {
        auto& io = ImGui::GetIO();
        io.ClearInputKeys();
        io.ClearInputMouse();
        io.ClearEventsQueue();
    }
    if (player_screens_ && next != Screen::playing) {
        player_screens_->invalidate();
    }
    screen_ = next;
    binding_.clear();
}

void Menus::escape()
{
    if (screen_ == Screen::playing) {
        set_screen(Screen::pause);
    }
}

void Menus::publish_match_overlay()
{
    match_overlay_open_ = match_overlay_.open;
    match_overlay_visible_ = match_overlay_.visible();
    match_settings_ = match_overlay_.settings;
}

void Menus::clear_match_messages()
{
    std::lock_guard lock(match_message_mutex_);
    match_messages_.clear();
}

void Menus::open_match_overlay()
{
    match_overlay_.open = true;
    match_overlay_.settings = false;
    publish_match_overlay();
    clear_match_messages();
}

void Menus::close_match_overlay()
{
    match_overlay_.close();
    publish_match_overlay();
    clear_match_messages();
}

void Menus::request_match_overlay(MatchOverlayAction action, std::string map)
{
    std::lock_guard lock(match_message_mutex_);
    match_request_ = {action, std::move(map)};
}

MatchOverlayRequest Menus::poll_match_overlay()
{
    std::lock_guard lock(match_message_mutex_);
    return std::exchange(match_request_, {});
}

void Menus::set_match_controls(MatchOverlayControls value)
{
    std::lock_guard lock(match_message_mutex_);
    match_controls_ = std::move(value);
}

MatchOverlayControls Menus::match_controls()
{
    std::lock_guard lock(match_message_mutex_);
    return match_controls_;
}

void Menus::open_match_settings()
{
    if (!match_overlay_.enter_settings()) {
        return;
    }
    publish_match_overlay();
    return_to_ = Screen::playing;
    set_screen(Screen::settings);
}

void Menus::return_from_settings()
{
    if (match_overlay_.open) {
        match_overlay_.leave_settings();
        publish_match_overlay();
        set_screen(Screen::playing);
        return;
    }
    set_screen(return_to_);
}

void Menus::draw_match_overlay(const av::D3D11Renderer& renderer, double fov,
                               bool reflex_available)
{
    if (!match_overlay_visible_.load()) {
        return;
    }
    std::vector<OverlayMessage> messages;
    {
        std::lock_guard lock(match_message_mutex_);
        messages.swap(match_messages_);
    }
    if (use_rml_ && player_screens_) {
        (void)player_screens_->draw(renderer, Screen::match_overlay, false, fov,
                                    reflex_available);
        for (const auto& message : messages) {
            player_screens_->message(message.message, message.wp, message.lp);
        }
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    for (const auto& message : messages) {
        ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(window_), message.message,
                                       message.wp, message.lp);
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(renderer.width()),
                      static_cast<float>(renderer.height())};
    ImGui::NewFrame();
    // The back buffer can be narrower than the window (VALORANT stretch); map the mouse to it.
    if (const auto client = renderer.client_size(); client.cx > 0 && ImGui::IsMousePosValid()) {
        io.MousePos.x *= static_cast<float>(renderer.width()) / static_cast<float>(client.cx);
    }
    ImGui::GetBackgroundDrawList()->AddRectFilled(
        {0, 0}, io.DisplaySize, IM_COL32(4, 7, 10, 160));
    ImGui::SetNextWindowPos({io.DisplaySize.x * .5f, io.DisplaySize.y * .5f},
                            ImGuiCond_Always, {.5f, .5f});
    ImGui::Begin("Match", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextUnformatted("Match");
    ImGui::Spacing();
    if (ImGui::Button("Resume", {260, 36})) {
        request_match_overlay(MatchOverlayAction::resume);
    }
    if (ImGui::Button("Settings", {260, 36})) {
        request_match_overlay(MatchOverlayAction::settings);
    }
    if (ImGui::Button("Leave", {260, 36})) {
        request_match_overlay(MatchOverlayAction::leave);
    }
    const auto controls = match_controls();
    if (controls.duel) {
        if (ImGui::Button("Vote to skip", {260, 36})) request_match_overlay(MatchOverlayAction::skip);
        if (ImGui::BeginCombo("Flag scene", "Choose reason")) {
            for (const auto& [label, action] : {
                std::pair{"Stuck spawn", MatchOverlayAction::flag_stuck},
                std::pair{"Seen at spawn", MatchOverlayAction::flag_seen},
                std::pair{"Unfair angle", MatchOverlayAction::flag_angle},
                std::pair{"Other", MatchOverlayAction::flag_other}}) {
                if (ImGui::Selectable(label)) request_match_overlay(action);
            }
            ImGui::EndCombo();
        }
    }
    if (controls.host) {
        if (ImGui::Button(controls.paused ? "Resume match" : "Pause match", {260, 36}))
            request_match_overlay(controls.paused ? MatchOverlayAction::unpause : MatchOverlayAction::pause);
    }
    if (controls.host || controls.map_picker) {
        const bool can_switch = controls.host || !controls.available_maps.empty();
        if (controls.host) {
            if (match_map_selection_ != "random" &&
                (match_map_selection_ == controls.map ||
                 !av::sim::is_upstream_map(match_map_selection_))) {
                match_map_selection_ = "random";
            }
        } else if (can_switch) {
            if (std::ranges::find(controls.available_maps, match_map_selection_) ==
                controls.available_maps.end()) {
                match_map_selection_ = controls.available_maps.front();
            }
        } else {
            match_map_selection_ = controls.map;
        }
        const std::string preview = controls.host && match_map_selection_ == "random"
            ? "Random"
            : (match_map_selection_.empty() ? "Arena" : map_name(match_map_selection_));
        if (ImGui::BeginCombo("Map", preview.c_str())) {
            if (controls.host) {
                if (ImGui::Selectable("Random", match_map_selection_ == "random"))
                    match_map_selection_ = "random";
                for (const auto& id : controls.available_maps) {
                    if (id != controls.map && ImGui::Selectable(map_name(std::string(id)),
                                                                 match_map_selection_ == id))
                        match_map_selection_ = id;
                }
            } else if (can_switch) {
                for (const auto& id : controls.available_maps) {
                    if (ImGui::Selectable(map_name(id), match_map_selection_ == id))
                        match_map_selection_ = id;
                }
            } else {
                ImGui::Selectable(preview.c_str(), true);
            }
            ImGui::EndCombo();
        }
        ImGui::BeginDisabled(!can_switch);
        if (ImGui::Button("Switch map", {260, 36}))
            request_match_overlay(MatchOverlayAction::change_map, match_map_selection_);
        ImGui::EndDisabled();
    }
    if (controls.host) {
        if (ImGui::Button("Back to lobby", {260, 36}))
            request_match_overlay(MatchOverlayAction::back_to_lobby);
        if (ImGui::Button("End session", {260, 36}))
            request_match_overlay(MatchOverlayAction::end_session);
    }
    if (!controls.status.empty()) ImGui::TextUnformatted(controls.status.c_str());
    ImGui::End();
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);
}

void Menus::open_buy_menu()
{
    {
        std::lock_guard lock(buy_mutex_);
        buy_weapon_request_.clear();
    }
    buy_menu_open_ = true;
}

void Menus::close_buy_menu()
{
    buy_menu_open_ = false;
}

void Menus::set_buy_weapon(std::string weapon)
{
    std::lock_guard lock(buy_mutex_);
    current_buy_weapon_ = std::move(weapon);
}

std::string Menus::buy_weapon() const
{
    std::lock_guard lock(buy_mutex_);
    return current_buy_weapon_;
}

void Menus::request_buy_weapon(std::string weapon)
{
    if (weapon.empty()) return;
    {
        std::lock_guard lock(buy_mutex_);
        buy_weapon_request_ = std::move(weapon);
    }
    buy_menu_open_ = false;
}

std::string Menus::poll_buy_weapon()
{
    std::lock_guard lock(buy_mutex_);
    return std::exchange(buy_weapon_request_, {});
}

std::vector<std::pair<std::string, std::vector<std::string>>> Menus::duel_buy_groups() const
{
    constexpr std::array<std::string_view, 6> group_names{
        "Sidearms", "SMGs", "Shotguns", "Rifles", "Snipers", "Machine guns"};
    auto category_for = [](std::string_view id) -> std::size_t {
        if (id == "classic" || id == "shorty" || id == "frenzy" || id == "ghost" || id == "sheriff")
            return 0;
        if (id == "stinger" || id == "spectre") return 1;
        if (id == "bucky" || id == "judge") return 2;
        if (id == "bulldog" || id == "guardian" || id == "phantom" || id == "vandal") return 3;
        if (id == "marshal" || id == "outlaw" || id == "operator") return 4;
        if (id == "ares" || id == "odin") return 5;
        return 3;
    };
    std::array<std::vector<std::string>, 6> buckets;
    for (const auto& [tier, weapons] : duel_weapon_tiers_) {
        (void)tier;
        for (const auto& id : weapons) {
            auto& bucket = buckets[category_for(id)];
            if (std::ranges::find(bucket, id) == bucket.end()) bucket.push_back(id);
        }
    }
    std::vector<std::pair<std::string, std::vector<std::string>>> out;
    for (std::size_t i = 0; i < group_names.size(); ++i) {
        if (!buckets[i].empty()) {
            out.emplace_back(std::string(group_names[i]), std::move(buckets[i]));
        }
    }
    return out;
}

void Menus::draw_buy_menu(const av::D3D11Renderer& renderer, double fov, bool reflex_available)
{
    if (!buy_menu_open_.load()) return;
    std::vector<OverlayMessage> messages;
    {
        std::lock_guard lock(match_message_mutex_);
        messages.swap(match_messages_);
    }
    if (use_rml_ && player_screens_) {
        (void)player_screens_->draw(renderer, Screen::buy_menu, false, fov, reflex_available);
        for (const auto& message : messages) {
            player_screens_->message(message.message, message.wp, message.lp);
        }
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    for (const auto& message : messages) {
        ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(window_), message.message,
                                       message.wp, message.lp);
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(renderer.width()),
                      static_cast<float>(renderer.height())};
    ImGui::NewFrame();
    // The back buffer can be narrower than the window (VALORANT stretch); map the mouse to it.
    if (const auto client = renderer.client_size(); client.cx > 0 && ImGui::IsMousePosValid()) {
        io.MousePos.x *= static_cast<float>(renderer.width()) / static_cast<float>(client.cx);
    }
    ImGui::GetBackgroundDrawList()->AddRectFilled(
        {0, 0}, io.DisplaySize, IM_COL32(4, 7, 10, 160));
    ImGui::SetNextWindowPos({io.DisplaySize.x * .5f, io.DisplaySize.y * .5f},
                            ImGuiCond_Always, {.5f, .5f});
    ImGui::Begin("Buy", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextUnformatted("Buy");
    ImGui::SameLine();
    if (ImGui::Button("Close")) close_buy_menu();
    ImGui::Spacing();
    const auto active = buy_weapon();
    for (const auto& [group, weapons] : duel_buy_groups()) {
        ImGui::TextUnformatted(group.c_str());
        for (const auto& id : weapons) {
            auto label = id;
            if (!label.empty()) label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
            if (id == active) label += " *";
            if (ImGui::Button((label + "##" + id).c_str(), {180, 32})) {
                request_buy_weapon(id);
            }
        }
        ImGui::Spacing();
    }
    ImGui::End();
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);
}

void Menus::results(DrillResult result)
{
    result_ = result;
    set_screen(Screen::results);
}

void Menus::select_drill(std::string_view file)
{
    const auto found = std::ranges::find(drills_, file, &Drill::file);
    if (found == drills_.end()) {
        throw std::runtime_error("Unknown drill file: " + std::string(file));
    }
    selected_ = static_cast<std::size_t>(found - drills_.begin());
    lobby_selection_dirty_ = true;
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
            // A half-written or hand-edited export does not hide the lobby.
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

void Menus::keybinds()
{
    constexpr std::pair<const char*, const char*> actions[]{
        {"moveForward", "Forward"}, {"moveBack", "Backward"}, {"moveLeft", "Left"},
        {"moveRight", "Right"}, {"jump", "Jump"}, {"walk", "Walk"}, {"crouch", "Crouch"},
        {"fire", "Fire"}, {"ads", "Aim down sights"}, {"adsZoom2", "Scope 2x zoom"}, {"reload", "Reload"}, {"use", "Use"},
        {"equipPrimary", "Primary weapon"}, {"equipSecondary", "Secondary weapon"},
        {"equipMelee", "Melee"}, {"equipSpike", "Spike"}, {"inspect", "Inspect"},
        {"ability1", "Ability 1"}, {"ability2", "Ability 2"}, {"ability3", "Ability 3"},
        {"ultimate", "Ultimate"}, {"bigMap", "Map"}, {"buyMenu", "Buy menu"},
    };
    ImGui::TextDisabled("Esc cancels. Delete clears the binding.");
    const int columns = ImGui::GetContentRegionAvail().x >= 950 ? 2 : 1;
    if (!ImGui::BeginTable("Bindings", columns, ImGuiTableFlags_SizingFixedSame)) {
        return;
    }
    for (std::size_t i = 0; i < std::size(actions); ++i) {
        ImGui::TableNextColumn();
        const auto& [action, title] = actions[i];
        ImGui::PushID(action);
        for (unsigned slot = 0; slot < 2; ++slot) {
            ImGui::PushID(slot);
            const auto& keys = settings_.binds.at(action);
            const auto vk = slot < keys.size() ? keys[slot].get<unsigned>() : 0;
            const auto name = binding_ == action && slot == bind_slot_ ? "Press a key" :
                key_name(vk);
            if (button((name + "###key").c_str(), 136)) {
                binding_ = action;
                bind_slot_ = slot;
            }
            ImGui::PopID();
            ImGui::SameLine();
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

const char* Menus::map_name(const std::string& map) const
{
    const auto it = std::ranges::find(maps_, map);
    return it == maps_.end() ? map.c_str() : map_names_[it - maps_.begin()].c_str();
}

MenuAction Menus::drill_list()
{
    ImGui::SetNextItemWidth(160);
    if (ImGui::BeginCombo("##map", map_names_[map_].c_str())) {
        for (int i = 0; i < static_cast<int>(maps_.size()); ++i) {
            if (ImGui::Selectable(map_names_[i].c_str(), i == map_)) {
                map_ = i;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140);
    ImGui::Combo("##type", &type_, types, std::size(types));
    ImGui::SameLine();
    ImGui::Checkbox("Favorites only", &only_favorites_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(128);
    if (ImGui::Combo("Enemy rank", &settings_.rank, ranks, std::size(ranks))) {
        save();
    }
    const auto matches = [&](const Drill& row) {
        return (map_ == 0 || row.map == maps_[map_]) &&
            (type_ == 0 || row.type == type_ids[type_]) &&
            (!only_favorites_ || std::ranges::find(settings_.favorites, row.id) !=
                                 settings_.favorites.end());
    };
    const bool can_play = selected_ < drills_.size() && matches(drills_[selected_]);
    ImGui::BeginDisabled(!can_play);
    const bool start = button("Play", 120, can_play);
    ImGui::EndDisabled();
    if (ImGui::BeginTable("drills", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                         {0, -16})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Drill", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Map", ImGuiTableColumnFlags_WidthFixed, 125);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableSetupColumn("Favorite", ImGuiTableColumnFlags_WidthFixed, 94);
        ImGui::TableHeadersRow();
        bool any = false;
        for (std::size_t i = 0; i < drills_.size(); ++i) {
            const auto& row = drills_[i];
            if (!matches(row)) {
                continue;
            }
            any = true;
            ImGui::PushID(row.id.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (i == selected_) {
                const auto fill = ImGui::GetColorU32(ImGuiCol_Header);
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, fill);
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, fill);
            }
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(row.name.c_str(), i == selected_, 0, {0, 24})) {
                selected_ = i;
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(map_name(row.map));
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const auto type = std::ranges::find(type_ids, row.type);
            ImGui::TextUnformatted(type == std::end(type_ids) ? row.type.c_str()
                                                              : types[type - type_ids]);
            ImGui::TableNextColumn();
            auto favorite = std::ranges::find(settings_.favorites, row.id);
            const bool saved = favorite != settings_.favorites.end();
            if (button(saved ? "Remove" : "Add", 82)) {
                if (saved) {
                    settings_.favorites.erase(favorite);
                } else {
                    settings_.favorites.push_back(row.id);
                }
                save();
            }
            ImGui::PopID();
        }
        if (!any) {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted("No drills match these filters.");
        }
        ImGui::EndTable();
    }
    return start ? MenuAction::start : MenuAction::none;
}

std::string Menus::creator_map() const
{
    return player_screens_ ? player_screens_->creator_place() : std::string{};
}

MenuAction Menus::draw(const av::D3D11Renderer& renderer, double fov, bool reflex_available)
{
    if (use_rml_) {
        try {
            if (!player_screens_) {
                player_screens_ = std::make_unique<PlayerScreens>(*this, renderer);
            }
            return player_screens_->draw(renderer, screen_, std::exchange(escape_, false),
                                         fov, reflex_available);
        } catch (const std::exception& failure) {
            use_rml_ = false;
            player_screens_.reset();
            error_ = failure.what();
        }
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
    ImGui::NewFrame();
    // The back buffer can be narrower than the window (VALORANT stretch); map the mouse to it.
    if (const auto client = renderer.client_size(); client.cx > 0 && ImGui::IsMousePosValid()) {
        io.MousePos.x *= static_cast<float>(renderer.width()) / static_cast<float>(client.cx);
    }
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("AimVal", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::GetWindowDrawList()->AddRectFilled({0, 0}, {io.DisplaySize.x, 3},
                                            ImGui::GetColorU32(ink(theme::accent)));
    const auto title = screen_ == Screen::settings ? "Settings"
        : screen_ == Screen::collection ? "Collection"
        : screen_ == Screen::agent_picker ? "Pick your agent"
        : screen_ == Screen::pause ? "Paused"
        : screen_ == Screen::results ? "Results"
        : screen_ == Screen::match_overlay ? "Match" : "Drills";
    const bool heading = io.Fonts->Fonts.Size > 1;
    if (heading) {
        ImGui::PushFont(io.Fonts->Fonts[1]);
    }
    ImGui::TextUnformatted(title);
    if (heading) {
        ImGui::PopFont();
    }
    if (!error_.empty()) {
        ImGui::TextColored(ink(theme::accent_hover), "%s", error_.c_str());
    }
    const bool esc = std::exchange(escape_, false);
    MenuAction action{};
    switch (screen_) {
    case Screen::drills:
        if (button("Settings")) {
            return_to_ = Screen::drills;
            screen_ = Screen::settings;
        }
        ImGui::SameLine();
        if (button("Updates")) {
            if (!open_updates_notes(running_build_version(av::executable_folder()))) {
                error("Could not open the AimVal launcher.");
            }
        }
        ImGui::SameLine();
        if (button("Quit")) {
            action = MenuAction::quit;
        } else if (screen_ == Screen::drills) {
            const auto list_action = drill_list();
            if (list_action != MenuAction::none) {
                action = list_action;
            }
        }
        break;
    case Screen::settings:
        if (button("Back") || esc) {
            return_from_settings();
        } else {
            settings_page(fov, reflex_available);
        }
        break;
    case Screen::pause:
        if (button("Resume", 120, true) || esc) {
            action = MenuAction::resume;
        }
        ImGui::SameLine();
        if (button("Settings")) {
            return_to_ = Screen::pause;
            screen_ = Screen::settings;
        }
        ImGui::SameLine();
        if (button("End round")) {
            action = MenuAction::finish;
        }
        break;
    case Screen::results:
        ImGui::Text("Drill   %s", selected().name.c_str());
        ImGui::Text("Time   %.1f s", result_.seconds);
        if (result_.score) {
            ImGui::Text("Score   %.0f", *result_.score);
        }
        if (result_.hit_rate) {
            ImGui::Text("Hit rate   %.1f%%", *result_.hit_rate * 100);
        }
        if (std::ranges::any_of(result_.best_scores, [](const auto& best) { return bool(best); })) {
            ImGui::TextUnformatted("Rank records");
            for (std::size_t i = 0; i < result_.best_scores.size(); ++i) {
                if (const auto best = result_.best_scores[i]) {
                    ImGui::Text("%s   %.0f", ranks[i], *best);
                }
            }
        } else {
            ImGui::TextDisabled("No rank records yet");
        }
        if (button("Play again", 120, true)) {
            action = MenuAction::start;
        }
        ImGui::SameLine();
        if (button("Drills") || esc) {
            action = MenuAction::leave;
        }
        break;
    case Screen::collection:
        if (button("Back") || esc) {
            set_screen(Screen::drills);
        }
        break;
    case Screen::agent_picker:
        for (const char* name : {"jett", "neon", "chamber"}) {
            if (button(name, 140, ui_prefs_.agent == name)) {
                ui_prefs_.agent = name;
                save_ui_prefs();
                action = MenuAction::start;
            }
            ImGui::SameLine();
        }
        if (button("Close") || esc) {
            action = MenuAction::resume;
        }
        break;
    case Screen::match_overlay:
        (void)button("Resume", 260, true);
        (void)button("Settings", 260);
        (void)button("Leave", 260);
        break;
    case Screen::buy_menu:
    case Screen::playing:
    case Screen::loading:
    case Screen::combat_report:
        break;
    }
    ImGui::End();
    ImGui::Render();
    auto* target = renderer.target();
    renderer.context()->OMSetRenderTargets(1, &target, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    return action;
}

void Menus::draw_combat_report(const av::D3D11Renderer& renderer, const CombatReport& report,
                               float opacity)
{
    if (!player_screens_) player_screens_ = std::make_unique<PlayerScreens>(*this, renderer);
    if (combat_report_ != report) {
        set_combat_report(report);
        player_screens_->invalidate();
    }
    (void)player_screens_->draw(renderer, Screen::combat_report, false, 103.0, false, opacity);
}

void Menus::draw_loading(av::D3D11Renderer& renderer)
{
    if (!use_rml_) {
        return;
    }
    try {
        if (!player_screens_) {
            player_screens_ = std::make_unique<PlayerScreens>(*this, renderer);
        }
        player_screens_->draw(renderer, Screen::loading, false, 103.0, false);
        (void)renderer.present(false);
    } catch (const std::exception& failure) {
        use_rml_ = false;
        player_screens_.reset();
        error_ = failure.what();
    }
}

}
