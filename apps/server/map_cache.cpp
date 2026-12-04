#include "map_cache.hpp"
#include "av/core/json.hpp"

#ifdef _WIN32
#include <process.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>

namespace av::server {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

bool download(const std::string& url, const fs::path& output, std::uintmax_t size)
{
    constexpr auto timeout = "40";
    const auto bytes = std::to_string(size);
#ifdef _WIN32
    const std::wstring target = L"\"" + output.wstring() + L"\"";
    const std::wstring source(url.begin(), url.end());
    const std::wstring maxSize(bytes.begin(), bytes.end());
    const std::wstring maxTime(timeout, timeout + std::char_traits<char>::length(timeout));
    const wchar_t* const argv[]{L"curl.exe", L"-q", L"--fail", L"--silent", L"--show-error",
        L"--proto", L"=https", L"--max-time", maxTime.c_str(), L"--max-filesize", maxSize.c_str(),
        L"--output", target.c_str(), source.c_str(), nullptr};
    return _wspawnvp(_P_WAIT, argv[0], argv) == 0;
#else
    const char* argv[]{"curl", "-q", "--fail", "--silent", "--show-error", "--proto", "=https",
        "--max-time", timeout, "--max-filesize", bytes.c_str(), "--output", output.c_str(),
        url.c_str(), nullptr};
    pid_t child;
    if (posix_spawnp(&child, argv[0], nullptr, nullptr, const_cast<char**>(argv), environ) != 0) {
        return false;
    }
    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    return waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

void ensure_asset(const fs::path& root, const net::MapAsset& asset)
{
    const auto target = root / asset.path;
    if (net::verified_asset(target, asset.blob)) return;
    fs::create_directories(target.parent_path());
    auto staging = target;
    staging += "." + std::to_string(Clock::now().time_since_epoch().count()) + ".part";
    const auto url = "https://raw.githubusercontent.com/unkwsr/open-aim/"
        + std::string(net::map_asset_commit()) + "/" + asset.path.generic_string();
    try {
        if (!download(url, staging, asset.blob.size) || !net::verified_asset(staging, asset.blob)) {
            throw std::runtime_error("Could not download or verify " + asset.path.generic_string());
        }
        fs::rename(staging, target);
    } catch (...) {
        std::error_code ignored;
        fs::remove(staging, ignored);
        throw;
    }
}

net::DuelSceneList scene_list(const nlohmann::json& doc, std::string_view map,
    const net::MovementMap& movement, const sim::MovementRules& rules)
{
    return net::validate_duel_list(doc, map, movement, rules,
        [&](std::string_view id, std::string_view error) {
            std::cerr << "Skipped Duel scene " << map << '/' << id << ": " << error << '\n';
        });
}

fs::path cached_scenes(std::string_view map)
{
    return fs::path("data/duels") / (std::string(map) + ".cache.json");
}

std::shared_ptr<const net::DuelSceneList> fetch_scenes(const std::string& base, std::string_view map,
    const net::MovementMap& movement, const sim::MovementRules& rules, std::uint64_t current)
{
    if (base.empty()) return {};
    constexpr auto maxSceneFile = 2 * 1024 * 1024;
    const auto cache = cached_scenes(map);
    auto staging = cache;
    staging += "." + std::to_string(Clock::now().time_since_epoch().count()) + ".part";
    std::shared_ptr<const net::DuelSceneList> next;
    try {
        fs::create_directories(cache.parent_path());
        if (download(base + "/" + std::string(map) + ".json", staging, maxSceneFile)) {
            const auto doc = read_json(staging);
            const auto& revision = doc.at("revision");
            if (!revision.is_number_unsigned()) throw std::runtime_error("Invalid scene revision");
            if (revision > current) {
                auto list = scene_list(doc, map, movement, rules);
                if (!list.scenes.empty()) {
                    next = std::make_shared<const net::DuelSceneList>(std::move(list));
                    fs::rename(staging, cache);
                }
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Duel scene refresh failed for " << map << ": " << error.what() << '\n';
    }
    std::error_code ignored;
    fs::remove(staging, ignored);
    return next;
}

} // namespace

MapCache::MapCache(fs::path root, bool fetch, std::size_t limit, bool draftDuels,
                   std::string sceneUrl)
    : root_(std::move(root)), fetch_(fetch), limit_(limit), draftDuels_(draftDuels),
      sceneUrl_(std::move(sceneUrl)) {}

std::unique_ptr<net::RoomSimulation> MapCache::create(std::string_view map, std::string_view mode)
{
    const auto loaded = load(map);
    if (!loaded) return nullptr;
    if (mode == "pvp" || mode == "duel") {
        return net::make_movement_simulation(loaded->movement, rules_);
    }
    if ((mode != "duels" && !mode.starts_with("duels-")) || !loaded->lists->latest())
        return nullptr;
    try {
        if (!duelRules_) duelRules_ = std::make_shared<net::DuelRules>("data/rulesets");
        const auto weapon = mode == "duels" ? std::string_view("vandal") : mode.substr(6);
        refresh_scenes(map);
        return net::make_duel_simulation({loaded->movement, loaded->lists}, rules_, duelRules_,
            std::random_device{}(), weapon, map, [this](std::string_view next) {
                return duel_map(next);
            });
    } catch (const std::exception& error) {
        std::cerr << "Duel room load failed: " << error.what() << '\n';
        return nullptr;
    }
}

std::optional<net::DuelMap> MapCache::duel_map(std::string_view map)
{
    const auto loaded = load(map, true);
    if (!loaded || !loaded->lists->latest()) return std::nullopt;
    return net::DuelMap{loaded->movement, loaded->lists};
}

MapCache::Loaded* MapCache::load(std::string_view map, bool staging)
{
    using namespace std::chrono_literals;
    const auto assets = net::map_assets(map);
    if (!assets) return nullptr;
    if (loading_.valid()) {
        if (loading_.wait_for(0s) == std::future_status::ready) {
            try {
                maps_.emplace(loadingName_, loading_.get());
            } catch (const std::exception& error) {
                std::cerr << "Map load failed for " << loadingName_ << ": " << error.what() << '\n';
                if (map == loadingName_) return nullptr;
            }
        }
    }
    if (const auto loaded = maps_.find(map); loaded != maps_.end()) {
        return &loaded->second;
    }
    if (loading_.valid()) throw net::MapLoading{};

    Loaded previous;
    if (maps_.size() >= limit_) {
        const auto idle = std::ranges::find_if(maps_, [](const auto& entry) {
            return entry.second.movement.use_count() == 1;
        });
        if (idle != maps_.end()) {
            previous = std::move(idle->second);
            maps_.erase(idle);
        } else if (!staging || maps_.size() > limit_) {
            return nullptr;
        }
    }
    loadingName_ = map;
    loading_ = std::async(std::launch::async, [this, assets, previous = std::move(previous),
                                            name = loadingName_]() mutable {
        previous = {};
        const auto start = Clock::now();
        const auto local = fs::path("data/duels") / (name + ".json");
        const auto draft = fs::path("data/duels") / (name + ".draft.json");
        const auto cache = cached_scenes(name);
        const bool hasScenes = !sceneUrl_.empty() || fs::exists(cache) || fs::exists(local)
            || (draftDuels_ && fs::exists(draft));
        if (fetch_) {
            for (const auto& asset : assets->terrain) ensure_asset(root_, asset);
            for (const auto& asset : assets->spawns) ensure_asset(root_, asset);
        }
        auto loaded = net::load_movement_map(root_, *assets, hasScenes);
        auto lists = std::make_shared<net::DuelSceneLists>();
        for (const auto& file : {fs::exists(local) || !draftDuels_ ? local : draft, cache}) {
            try {
                if (fs::exists(file))
                    lists->publish(std::make_shared<net::DuelSceneList>(
                        scene_list(read_json(file), name, loaded, rules_)));
            } catch (const std::exception& error) {
                std::cerr << "Duel scene load failed for " << name << ": " << error.what() << '\n';
            }
        }
        const auto& current = lists->latest();
        lists->publish(fetch_scenes(sceneUrl_, name, loaded, rules_, current ? current->revision : 0));
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - start);
        std::cout << "Loaded collision for " << name << " in " << elapsed.count() << " ms ("
                  << loaded.collision.triangle_count() << " triangles)" << std::endl;
        return Loaded{std::make_shared<const net::MovementMap>(std::move(loaded)),
                      std::move(lists), Clock::now() + std::chrono::seconds(5)};
    });
    throw net::MapLoading{};
}

bool MapCache::refresh_scenes(std::string_view map)
{
    const auto found = maps_.find(map);
    if (sceneUrl_.empty() || found == maps_.end()) return false;
    found->second.refreshAt = Clock::now();
    return true;
}

void MapCache::poll_scenes()
{
    using namespace std::chrono_literals;
    if (sceneUrl_.empty()) return;
    if (refreshing_.valid()) {
        if (refreshing_.wait_for(0s) != std::future_status::ready) return;
        try {
            auto next = refreshing_.get();
            if (const auto found = maps_.find(refreshingName_); found != maps_.end()) {
                found->second.lists->publish(std::move(next));
            }
        } catch (const std::exception& error) {
            std::cerr << "Duel scene refresh failed: " << error.what() << '\n';
        }
    }
    const auto found = std::ranges::min_element(maps_, {}, [](const auto& entry) {
        return entry.second.refreshAt;
    });
    if (found == maps_.end() || found->second.refreshAt > Clock::now()) return;
    refreshingName_ = found->first;
    found->second.refreshAt = Clock::now() + 5s;
    const auto& current = found->second.lists->latest();
    const auto revision = current ? current->revision : 0;
    refreshing_ = std::async(std::launch::async, [this, name = found->first, revision,
                                                 movement = found->second.movement] {
        return fetch_scenes(sceneUrl_, name, *movement, rules_, revision);
    });
}

} // namespace av::server
