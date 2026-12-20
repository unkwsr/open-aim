#include <doctest/doctest.h>

#include "av/sim/playlist.hpp"

TEST_CASE("Playlist countdown arc progress and plural labels")
{
    CHECK(av::sim::playlist_countdown_progress(6.0) == 1.0);
    CHECK(av::sim::playlist_countdown_progress(5.0) == 1.0);
    CHECK(av::sim::playlist_countdown_progress(2.5) == 0.5);
    CHECK(av::sim::playlist_countdown_progress(1.0) == 0.2);
    CHECK(av::sim::playlist_countdown_progress(0.0) == 0.0);
    CHECK(av::sim::playlist_countdown_progress(-1.0) == 0.0);

    CHECK(av::sim::playlist_plural(0, "round") == "0 rounds");
    CHECK(av::sim::playlist_plural(1, "round") == "1 round");
    CHECK(av::sim::playlist_plural(2, "round") == "2 rounds");
    CHECK(av::sim::playlist_plural(1, "drill") == "1 drill");
    CHECK(av::sim::playlist_plural(2, "drill") == "2 drills");
}

#include <filesystem>
#include <fstream>
#include <random>

TEST_CASE("Playlist storage, share codes and queue")
{
    const auto dir = std::filesystem::path(AV_TEST_SCRATCH) / "playlists";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    av::sim::Playlist playlist{"one", "Practice", {{"abcd", 2}, {"efgh", 1}}, true, false};
    const auto file = dir / "es-playlists-v1.json";
    av::sim::save_playlists(file, {playlist});
    CHECK(av::sim::load_playlists(file) == std::vector{playlist});
    av::sim::save_playlists(file, {playlist, playlist});
    CHECK(av::sim::load_playlists(file).size() == 2);
    av::sim::save_playlists(file, {playlist});
    CHECK(av::sim::load_playlists(file) == std::vector{playlist});
    const auto shared = av::sim::decode_playlist_share_code(av::sim::playlist_share_code(playlist));
    REQUIRE(shared.has_value());
    CHECK(shared->name == playlist.name);
    CHECK(shared->items == playlist.items);
    CHECK_FALSE(av::sim::decode_playlist_share_code("PL1.invalid!").has_value());
    const auto upstream = av::sim::decode_playlist_share_code(
        "PL1.eyJuIjoiVGVzdCIsImQiOltbImFiY2QiLDJdLFsiZWZnaCIsMTBdXX0=");
    REQUIRE(upstream.has_value());
    CHECK(upstream->name == "Test");
    CHECK((upstream->items == std::vector<av::sim::PlaylistItem>{{"abcd", 2}, {"efgh", 9}}));
    CHECK(av::sim::playlist_minutes(playlist) == 4);
    std::mt19937 random(12);
    CHECK(av::sim::playlist_queue(playlist, random) == playlist.items);
    playlist.shuffle = true;
    auto queue = av::sim::playlist_queue(playlist, random);
    CHECK(queue.size() == 2);
    CHECK((queue[0] == playlist.items[0] || queue[0] == playlist.items[1]));
    CHECK(queue[0] != queue[1]);
    std::size_t index = 0;
    int round = 0;
    CHECK(av::sim::playlist_advance(playlist.items, index, round));
    CHECK(index == 0);
    CHECK(round == 1);
    CHECK(av::sim::playlist_advance(playlist.items, index, round));
    CHECK(index == 1);
    CHECK(round == 0);
    CHECK_FALSE(av::sim::playlist_advance(playlist.items, index, round));

    av::sim::DrillHistory history(dir);
    av::sim::DrillResult run;
    run.complete = true;
    run.rank = "gold";
    run.score = 300;
    run.time = 12;
    run.endReason = "cleared";
    history.append("abcd", run);
    run.score = 400;
    run.time = 5;
    run.endReason = "died";
    history.append("abcd", run);
    const auto runs = history.all_runs();
    CHECK(av::sim::playlist_best(runs, {"abcd"}, false) == 400);
    CHECK(av::sim::playlist_best(runs, {"abcd"}, true) == 12);
    CHECK_FALSE(av::sim::playlist_best(runs, {"other"}, false).has_value());
    const auto broken = dir / "broken.json";
    std::ofstream(broken) << "not json";
    CHECK_THROWS((void)av::sim::load_playlists(broken));
}

TEST_CASE("Playlist capture fixture")
{
    const auto root = std::filesystem::path(AV_TEST_SCRATCH) / "playlist-capture" / "AimVal";
    av::sim::save_playlists(root / "es-playlists-v1.json", {
        {"fixture1", "Warmup", {{"36afa3da2e3134c5", 2}, {"becafa3cd2560b03", 1}}, true, false},
        {"fixture2", "Practice", {{"bcc026278b45c206", 3}}, false, true},
    });
    CHECK(av::sim::load_playlists(root / "es-playlists-v1.json").size() == 2);
}
