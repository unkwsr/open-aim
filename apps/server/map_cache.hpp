#pragma once

#include "av/net/map_assets.hpp"
#include "av/net/duels.hpp"

#include <functional>
#include <future>
#include <map>

namespace av::server {

using SceneDownload = std::function<bool(const std::string& url, const std::filesystem::path& output,
                                         std::uintmax_t size, const std::filesystem::path* headersOut,
                                         std::string_view ifNoneMatch)>;

[[nodiscard]] std::shared_ptr<const net::DuelSceneList> fetch_duel_scenes(
    const std::string& base, const std::filesystem::path& scenesDir, std::string_view map,
    const net::MovementMap& movement, const sim::MovementRules& rules, std::uint64_t current,
    const SceneDownload& downloader = {});

class MapCache {
public:
    MapCache(std::filesystem::path root, bool fetch, std::size_t limit, bool draftDuels,
             std::string sceneUrl, std::filesystem::path scenesDir = "data/duels",
             std::filesystem::path rulesetsDir = "data/rulesets");
    [[nodiscard]] std::unique_ptr<net::RoomSimulation> create(std::string_view map,
                                                               std::string_view mode);
    void poll_scenes();
    bool refresh_scenes(std::string_view map);

private:
    std::filesystem::path root_;
    bool fetch_;
    std::size_t limit_;
    bool draftDuels_;
    std::string sceneUrl_;
    std::filesystem::path scenesDir_;
    std::filesystem::path rulesetsDir_;
    sim::MovementRules rules_ = net::network_movement_rules();
    struct Loaded {
        std::shared_ptr<const net::MovementMap> movement;
        std::shared_ptr<net::DuelSceneLists> lists;
        std::chrono::steady_clock::time_point refreshAt;
    };
    Loaded* load(std::string_view map, bool staging = false);
    std::optional<net::DuelMap> duel_map(std::string_view map);
    std::map<std::string, Loaded, std::less<>> maps_;
    std::shared_ptr<const net::DuelRules> duelRules_;
    std::string loadingName_;
    std::future<Loaded> loading_;
    std::future<std::shared_ptr<const net::DuelSceneList>> refreshing_;
    std::string refreshingName_;
};

} // namespace av::server
