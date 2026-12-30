#include <tuple>
#include <doctest/doctest.h>
#include "../../game/services/training.hpp"

TEST_CASE("Training counts one landing despite repeated jump requests") {
    aimval::JumpStats s;
    s.step(8, false, false, true, false, 3, 5);
    s.step(9, false, true, true, false, 3, 5);
    s.step(10, true, false, true, true, 3, 5);
    CHECK(s.attempts == 1);
    CHECK(s.perfect == 1);
    CHECK(s.streak == 1);
    s.step(20, false, true, false, false, 3, 5);
    s.step(25, true, false, true, true, 3, 5);
    CHECK(s.attempts == 2);
    CHECK(s.success == 1);
    CHECK(s.last == 4);
    CHECK(s.streak == 0);
}

TEST_CASE("Training skips ordinary landings, counts early misses, clears interrupted attempts") {
    aimval::JumpStats s;
    s.step(3, false, true, false, false, 0, 4);
    s.step(50, true, true, false, false, 0, 4);
    CHECK(s.attempts == 0);
    s.step(60, false, true, true, false, 0, 4);
    s.step(100, true, true, false, false, 0, 4);
    CHECK(s.attempts == 1);
    CHECK(s.last == -1);
    CHECK(s.success == 0);
    s.step(110, false, true, true, false, 0, 4);
    s.interrupt();
    s.step(111, true, false, true, true, 0, 4);
    CHECK(s.attempts == 1);
}

TEST_CASE("Training profile selection respects locks and custom tolerance") {
    nlohmann::json doc = {{"enabled",true},{"auto",true},{"locked",false},{"dedicated",true},
        {"active","custom-a"},{"tolerance",0},{"profiles", nlohmann::json::array({
            {{"id","movement"},{"blocks",{"bhop","keyboard"}}},
            {{"id","custom-a"},{"blocks",{"fps"}}}
        })}};
    auto options = aimval::training_options(doc);
    CHECK(options.show("bhop"));
    CHECK_FALSE(options.show("fps"));
    CHECK(options.tolerance == 0);
    doc["dedicated"] = false;
    CHECK(aimval::training_options(doc, true).show("bhop"));
    doc["locked"] = true;
    CHECK(aimval::training_options(doc, true).show("fps"));
}
