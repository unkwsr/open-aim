#pragma once

// Round-only mode: turns the host game's settings into AimVal settings for one session.
// The host sends its localStorage snapshot (key -> string value) with every "load"; the
// same keys the web game's Worker mode copies. The full key list, with what each one maps
// to or why it is skipped, is in docs/HOST_SETTINGS_MAP.md. Nothing here is ever saved.

#include "player_settings.hpp"
#include "ui_preferences.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct HostSettingsReport {
    std::vector<std::string> applied;  // storage keys that changed a setting
    std::vector<std::string> invalid;  // known keys whose value could not be read
};

// Browser KeyboardEvent.code / mouse names ("KeyW", "Mouse0", "WheelUp") to the
// Windows virtual-key numbers AimVal binds use. 0 when unknown.
[[nodiscard]] unsigned host_key_code(std::string_view code);

// Applies every key it knows from storage onto settings/prefs. Unknown keys are ignored.
HostSettingsReport apply_host_storage(const nlohmann::json& storage, PlayerSettings& settings,
                                      UiPreferences& prefs);

// "iron".."radiant" or 0..8; nullopt when not a rank.
[[nodiscard]] std::optional<int> host_rank(const nlohmann::json& value);

// Maps a web enemyHighlightColor ("#ffec03", "#ff00e7", "#ff1b00" or any #rrggbb)
// to AimVal's VALORANT outline palette: 0 Red, 1 Purple (Tritanopia), 2 Yellow (Deuteranopia).
[[nodiscard]] int host_enemy_highlight(std::string_view color);

}
