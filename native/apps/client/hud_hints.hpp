#pragma once
// The HUD's hint sentences ("N change agent · B buy menu", "Press F to grab the rope") cut into words and key caps,
// so the keys can be drawn as keys. No ImGui, so the tests can run it.

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct HintPiece {
    std::string text;
    bool key{};
    friend bool operator==(const HintPiece&, const HintPiece&) = default;
};

// Anything it does not know stays one plain piece: a hint is never lost.
[[nodiscard]] inline std::vector<HintPiece> hint_pieces(std::string_view hint)
{
    using namespace std::string_view_literals;
    constexpr auto dot = " \xc2\xb7 "sv;
    std::vector<HintPiece> out;
    const auto plain = [&](std::string_view s) { if (!s.empty()) out.push_back({std::string(s), false}); };
    const auto key = [&](std::string_view s) { out.push_back({std::string(s), true}); };
    while (!hint.empty()) {
        const auto end = hint.find(dot);
        auto part = hint.substr(0, end);
        hint = end == hint.npos ? std::string_view{} : hint.substr(end + dot.size());
        if (part.starts_with("Press "sv)) {
            plain("Press"sv);
            part.remove_prefix(6);
        }
        std::size_t at = part.npos;
        for (const auto action : {" change agent"sv, " buy menu"sv, " to "sv}) {
            if (const auto found = part.find(action); found != part.npos && found > 0) {
                at = found;
                break;
            }
        }
        if (at == part.npos) {
            plain(part);
        } else {
            key(part.substr(0, at));
            plain(part.substr(at + 1));
        }
    }
    return out;
}

} // namespace aimval
