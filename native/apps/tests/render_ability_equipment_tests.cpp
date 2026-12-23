#include "agents/ability_equipment.hpp"
#include <ostream>
#include <doctest/doctest.h>

TEST_CASE("Tour de Force presents its own equipment; a missing or invalid model falls back to a sniper")
{
    using namespace av::agents;
    std::set<std::string,std::less<>> available{"classic","vandal","operator"};
    auto picks=tour_de_force_models(available);
    CHECK(picks[0].empty());
    CHECK(picks[1]=="operator");
    CHECK(tour_de_force_pose(available)=="operator");
    available.insert("tourdeforce");
    picks=tour_de_force_models(available);
    CHECK(picks[0]=="tourdeforce");
    CHECK(picks[1]=="operator");
    CHECK(tour_de_force_pose(available)=="tourdeforce");
    available.erase("operator"); available.erase("tourdeforce");
    CHECK(tour_de_force_models(available)[1].empty());
    CHECK(tour_de_force_pose(available).empty());
}
