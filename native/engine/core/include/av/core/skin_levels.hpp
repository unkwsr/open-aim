#pragma once

// Upgrade levels of gun skins, as in VALORANT: every level unlocks a part of the skin (effects,
// animation, finisher). data/skins/levels.json lists what each level does not have yet.
// The catalog never changes after mount(); only the chosen level per skin does.

#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace av::skin_levels {

enum class Part : unsigned {
    equip_clip, equip_sound, equip_fx, reload_clip, reload_sound, reload_fx,
    inspect_clip, inspect_sound, inspect_fx, fire_clip, fire_sound, fire_fx,
    idle_clip, banner, finisher, kill_fx, counter, top_frag, count
};

// Reads <root>/data/skins/levels.json. A missing or broken file leaves every skin complete.
void mount(const std::filesystem::path& root);
void load(const nlohmann::json& document);

// Applies the menu's "es-skin-levels" value, {"family": level from 1}. Skins it does not name go
// back to their highest level. False when the text is not such an object (all levels are highest).
bool choose(std::string_view text);

// The level in use, from 1. 0 for a skin without level data. A colour other than the first one
// needs the highest level, so it always plays at that level.
[[nodiscard]] int level(std::string_view skin);
[[nodiscard]] int level_count(std::string_view skin);

// level-looks-v1: a level that looks different in VALORANT has a pack of its own ("look" in the data).
// It is not a skin of its own: it stands in for the first colour while such a level is chosen, and
// everything about it (level, locked, rows) answers for that pack.
// The pack that stands in for this skin right now, empty when its own pack shows the level.
[[nodiscard]] std::string_view look(std::string_view skin);
// The skin a look belongs to; any other skin comes back unchanged.
[[nodiscard]] std::string_view owner(std::string_view skin);

// True when the level in use does not have the part yet.
[[nodiscard]] bool locked(std::string_view skin, Part part);

// The part levels.json calls `name` ("killFx", "counter", ...).
[[nodiscard]] std::optional<Part> part(std::string_view name);

// Removes what the level does not have from a skin's effects (vfx::Effect: when it plays).
template <class Effects>
void gate_effects(std::string_view skin, Effects& effects)
{
    const bool equip = locked(skin, Part::equip_fx), reload = locked(skin, Part::reload_fx);
    const bool inspect = locked(skin, Part::inspect_fx), fire = locked(skin, Part::fire_fx);
    // Events only some effect types have.
    const auto rare = [](const auto& effect) {
        bool on = false;
        if constexpr (requires { effect.on_finisher; }) on = on || effect.on_finisher;
        if constexpr (requires { effect.on_kill; }) on = on || effect.on_kill;
        return on;
    };
    const auto starts = [&](const auto& effect) {
        return effect.on_idle || effect.on_fire || effect.on_ads || effect.on_equip ||
               effect.on_reload || effect.on_inspect || rare(effect);
    };
    // A level without the finisher or kill effects drops the effects only those events start.
    const bool finisher = locked(skin, Part::finisher), kill = locked(skin, Part::kill_fx);
    std::erase_if(effects, [&](auto& effect) {
        const bool before = rare(effect);
        if constexpr (requires { effect.on_finisher; }) effect.on_finisher = effect.on_finisher && !finisher;
        if constexpr (requires { effect.on_kill; }) effect.on_kill = effect.on_kill && !kill;
        return before && !starts(effect);
    });
    if (!equip && !reload && !inspect && !fire) return;
    std::erase_if(effects, [&](auto& effect) {
        if (equip) effect.on_equip = false;
        if (reload) effect.on_reload = false;
        if (inspect) effect.on_inspect = false;
        if (fire) effect.on_fire = false;
        // Effects that are always there come with the first effects level.
        if (equip && fire) effect.on_idle = false;
        return !starts(effect);
    });
}

// Sound rows (registry order) the level already plays. Null: no limit.
[[nodiscard]] const std::vector<unsigned>* rows(std::string_view skin, Part sound);

// Installed skins that carry the plain gun's own inspect clip, best first.
[[nodiscard]] const std::vector<std::string>& stock_inspect(std::string_view weapon);
[[nodiscard]] std::string_view weapon(std::string_view skin);

}
