#pragma once

#include "av/net/map_assets.hpp"
#include "av/net/duels.hpp"

#include <future>
#include <map>

namespace av::server {

class MapCache {
public:
    MapCache(std::filesystem::path root, bool fetch, std::size_t limit, bool draftDuels);
    [[nodiscard]] std::unique_ptr<net::RoomSimulation> create(std::string_view map,
                                                               std::string_view mode);

private:
    std::filesystem::path root_;
    bool fetch_;
    std::size_t limit_;
    bool draftDuels_;
    sim::MovementRules rules_ = net::network_movement_rules();
    struct Loaded {
        std::shared_ptr<const net::MovementMap> movement;
        std::shared_ptr<const std::vector<net::DuelSetup>> setups;
    };
    std::map<std::string, Loaded, std::less<>> maps_;
    std::shared_ptr<const net::DuelRules> duelRules_;
    std::string loadingName_;
    std::future<Loaded> loading_;
};

} // namespace av::server
