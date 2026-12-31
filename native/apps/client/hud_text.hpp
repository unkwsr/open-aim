#pragma once

// hud-text-v1: Settings > Language for the text the engine draws itself (HUD, buy menu, replay bar,
// frame meter). The host page translates everything else. Same catalog as the page, app/i18n/<code>.json;
// an installed game keeps it inside app.asar, so native-round.js writes it to AIMVAL_LANG_DIR/i18n.
//
// Code keeps its English text and asks hud_tr() where it draws. A line the catalog does not have
// stays in English.

#include "../../game/screens/i18n.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace aimval {
namespace hud_text_detail {

// The settings arrive on the main thread; the HUD draws on the render thread.
struct State {
    std::mutex mutex;
    std::string code{"en"};
    std::shared_ptr<const I18nCatalog> catalog;
};
inline State& state()
{
    static State value;
    return value;
}
inline std::shared_ptr<const I18nCatalog> catalog()
{
    auto& s = state();
    const std::lock_guard lock(s.mutex);
    return s.catalog;
}

} // namespace hud_text_detail

// Languages the HUD fonts can draw and whose catalog has the HUD lines. The fonts are baked with Latin-1
// only (ingame_hud.cpp, overlay.cpp): add glyph ranges there before adding ko, ja, zh or ru.
inline constexpr std::array<std::string_view, 1> hud_languages{"es-419"};

inline void set_hud_language(std::string_view code)
{
    const std::string next(std::ranges::find(hud_languages, code) != hud_languages.end() ? code : "en");
    auto& s = hud_text_detail::state();
    {
        const std::lock_guard lock(s.mutex);
        if (s.code == next) return;
    }
    std::shared_ptr<const I18nCatalog> loaded;
    if (next != "en") {
        const auto* dir = _wgetenv(L"AIMVAL_LANG_DIR");
        auto catalog = std::make_shared<const I18nCatalog>(
            I18nCatalog::load(dir ? std::filesystem::path(dir) : std::filesystem::path{}, next));
        if (!catalog->loaded()) return; // keep what is on screen; the next load tries again
        loaded = std::move(catalog);
    }
    const std::lock_guard lock(s.mutex);
    s.code = next;
    s.catalog = std::move(loaded);
}

[[nodiscard]] inline std::string hud_tr(std::string_view text)
{
    const auto catalog = hud_text_detail::catalog();
    if (!catalog) return std::string(text);
    // One space between words, as in the catalog (the HUD spaces its separators wider).
    std::string line;
    for (const char ch : text) {
        if (ch != ' ' || (!line.empty() && line.back() != ' ')) line.push_back(ch);
    }
    while (!line.empty() && line.back() == ' ') line.pop_back();
    if (line.empty()) return std::string(text);
    auto out = catalog->translate(line);
    return out == line ? std::string(text) : out;
}

// Upper case for ASCII and the Latin-1 letters (UTF-8 C3 A0..BE, without the division sign).
[[nodiscard]] inline std::string hud_upper(std::string_view text)
{
    std::string out(text);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto ch = static_cast<unsigned char>(out[i]);
        if (ch >= 'a' && ch <= 'z') {
            out[i] = static_cast<char>(ch - ('a' - 'A'));
        } else if (ch == 0xC3 && i + 1 < out.size()) {
            const auto low = static_cast<unsigned char>(out[++i]);
            if (low >= 0xA0 && low <= 0xBE && low != 0xB7) out[i] = static_cast<char>(low - 0x20);
        }
    }
    return out;
}

[[nodiscard]] inline std::string hud_tr_upper(std::string_view text) { return hud_upper(hud_tr(text)); }

} // namespace aimval
