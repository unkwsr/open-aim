#include "../client/buy_menu_layout.hpp"
#include "../client/hud_hints.hpp"
#include "../client/ingame_hud_data.hpp"

#include <ostream> // before doctest, which prints std::string_view with it

#include <ostream>

#include <doctest/doctest.h>

#include <array>
#include <set>
#include <string>
#include <utility>

TEST_CASE("Buy menu tiles are drawn where they are clicked, on every screen shape")
{
    using namespace aimval;
    constexpr std::array<std::pair<unsigned, unsigned>, 6> screens{{
        {1920, 1080}, {2560, 1440}, {1366, 768}, {1280, 960}, {1280, 1024}, {3440, 1440}}};
    for (const auto& [w, h] : screens) {
        CAPTURE(w);
        CAPTURE(h);
        const auto& layout = buy_menu_layout(w, h);
        const auto stage = buy_menu_stage(w, h);
        CHECK(stage.left >= 0.f);
        CHECK(stage.top >= 0.f);
        std::set<std::string_view> ids;
        for (const auto& t : layout.tiles) {
            CAPTURE(t.id);
            ids.insert(t.id);
            CHECK_FALSE(buy_price(t.id).empty());
            CHECK(t.x >= 0.f);
            CHECK(t.x + t.w <= layout.detail_x);
            CHECK(t.y + t.h < layout.foot_y);
            // Just inside each corner is this tile, so no two overlap; just outside is not.
            const auto hit = [&](float x, float y) {
                return buy_menu_hit(w, h, stage.left + x * stage.scale, stage.top + y * stage.scale);
            };
            CHECK(hit(t.x + 1, t.y + 1) == t.id);
            CHECK(hit(t.x + t.w - 1, t.y + 1) == t.id);
            CHECK(hit(t.x + 1, t.y + t.h - 1) == t.id);
            CHECK(hit(t.x + t.w - 1, t.y + t.h - 1) == t.id);
            CHECK(hit(t.x + t.w * .5f, t.y - 2) != t.id);
        }
        CHECK(ids.size() == 22 + 3);
        CHECK(layout.tiles.size() == ids.size());
        CHECK(layout.heads.size() == 8);
        CHECK(buy_menu_hit(w, h, stage.left + (layout.detail_x + 20) * stage.scale,
                           stage.top + (layout.detail_y + 20) * stage.scale).empty());
    }
    CHECK(buy_menu_layout(1920, 1080).wide);
    CHECK_FALSE(buy_menu_layout(1280, 960).wide);
    CHECK(buy_menu_stage(1920, 1080).scale == doctest::Approx(1.f));
    CHECK(buy_menu_stage(1280, 960).scale == doctest::Approx(1.f));
}

TEST_CASE("HUD hints split into words and keys and never lose text")
{
    using aimval::hint_pieces;
    using Pieces = std::vector<aimval::HintPiece>;
    CHECK(hint_pieces("N change agent \xc2\xb7 B buy menu") ==
          Pieces{{"N", true}, {"change agent", false}, {"B", true}, {"buy menu", false}});
    CHECK(hint_pieces("Mouse 4 buy menu") == Pieces{{"Mouse 4", true}, {"buy menu", false}});
    CHECK(hint_pieces("Press F to grab the rope") == Pieces{{"Press", false}, {"F", true}, {"to grab the rope", false}});
    CHECK(hint_pieces("Press F to let go \xc2\xb7 Space to jump off") ==
          Pieces{{"Press", false}, {"F", true}, {"to let go", false}, {"Space", true}, {"to jump off", false}});
    CHECK(hint_pieces("Something else") == Pieces{{"Something else", false}});
    CHECK(hint_pieces("").empty());
}

TEST_CASE("The alive strip keeps places up to five and shows the standing ones beyond that")
{
    using aimval::pick_side_faces;
    using aimval::SideFace;
    const auto few = pick_side_faces({{"jett", true}, {"sova", false}, {"", true}});
    CHECK(few.shown.size() == 3);
    CHECK(few.shown[1].agent == "sova");
    CHECK_FALSE(few.shown[1].alive);
    CHECK(few.more == 0);
    std::vector<SideFace> many(9);
    many[0].alive = many[3].alive = false;
    const auto crowd = pick_side_faces(many);
    CHECK(crowd.shown.size() == 5);
    CHECK(std::ranges::all_of(crowd.shown, &SideFace::alive));
    CHECK(crowd.more == 2);
    CHECK(pick_side_faces({}).shown.empty());
}
