#pragma once

// Decodes a VALORANT crosshair code string ("0;P;c;5;...") from the host game's
// al-crosshair-v1 localStorage key into the JSON profile object av::Crosshair draws.
// Mirrors the web game's own decoder in app/site/next/js/BiMsX6Xn.js (hx, Bg, td, Dg).

#include <nlohmann/json.hpp>

#include <optional>
#include <string_view>

namespace aimval {

[[nodiscard]] std::optional<nlohmann::json> decode_host_crosshair(std::string_view code);

}
