#include "../client/online_launch.hpp"

#include <doctest/doctest.h>

TEST_CASE("online_launch")
{
    aimval::OnlineLaunch args;
    CHECK(args.solo.bot == "iron");
    CHECK_FALSE(args.accepts(L"--join"));
    CHECK_THROWS(args.set(L"--solo-duel", L"--lobby"));
    CHECK_THROWS(args.set(L"--bot-rank", L"9"));
    CHECK_THROWS(args.set(L"--bot-rank", L"-1"));
    args.set(L"--weapon", L"phantom");
    CHECK_THROWS(args.validate());

    const auto* cli = L"http://127.0.0.1:7410/aimval/lobby";
    const auto* env = L"https://example.org/lobby";
    CHECK(aimval::lobby_url(args.lobby, nullptr) == L"https://bambooz.dev/aimval/lobby");
    CHECK(aimval::lobby_url(args.lobby, env) == env);
    args.set(L"--lobby", cli);
    args.set(L"--solo-duel", L"ascent");
    args.set(L"--bot-rank", L"7");
    CHECK_NOTHROW(args.validate());
    CHECK(args.solo.code.empty());
    CHECK(args.solo.map == "ascent");
    CHECK(args.solo.mode == "duels");
    CHECK(args.solo.bot == "immortal");
    CHECK(args.solo.weapon == "phantom");
    CHECK(aimval::lobby_url(args.lobby, env) == cli);

    aimval::OnlineLaunch smoke;
    CHECK_THROWS(smoke.set(L"--duel-smoke", L"other"));
    smoke.set(L"--duel-smoke", L"guest");
    CHECK_THROWS(smoke.validate());
    smoke.set(L"--lobby", env);
    CHECK_THROWS(smoke.validate());
    smoke.set(L"--lobby", cli);
    CHECK_NOTHROW(smoke.validate());
}
