#include "map_cache.hpp"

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

} // namespace

MapCache::MapCache(fs::path root, bool fetch, std::size_t limit, bool draftDuels)
    : root_(std::move(root)), fetch_(fetch), limit_(limit), draftDuels_(draftDuels) {}

std::unique_ptr<net::RoomSimulation> MapCache::create(std::string_view map, std::string_view mode)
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
        const auto& [movement, setups] = loaded->second;
        if (mode == "pvp" || mode == "duel") {
            return net::make_movement_simulation(movement, rules_);
        }
        if (mode != "duels" && !mode.starts_with("duels-")) return nullptr;
        if (setups->empty()) return nullptr;
        try {
            if (!duelRules_) duelRules_ = std::make_shared<net::DuelRules>("data/rulesets");
            const auto weapon = mode == "duels" ? std::string_view("vandal") : mode.substr(6);
            return net::make_duel_simulation(movement, rules_, duelRules_, setups,
                                             std::random_device{}(), weapon);
        } catch (const std::exception& error) {
            std::cerr << "Duel room load failed: " << error.what() << '\n';
            return nullptr;
        }
    }
    if (loading_.valid()) throw net::MapLoading{};

    Loaded previous;
    if (maps_.size() == limit_) {
        const auto idle = std::ranges::find_if(maps_, [](const auto& entry) {
            return entry.second.movement.use_count() == 1;
        });
        if (idle == maps_.end()) return nullptr;
        previous = std::move(idle->second);
        maps_.erase(idle);
    }
    loadingName_ = map;
    loading_ = std::async(std::launch::async, [this, assets, previous = std::move(previous),
                                            name = loadingName_]() mutable {
        previous = {};
        const auto start = Clock::now();
        std::vector<net::DuelSetup> setups;
        try {
            setups = net::load_duel_setups("data/duels", name, draftDuels_);
        } catch (const std::exception& error) {
            std::cerr << "Duel setup load failed for " << name << ": " << error.what() << '\n';
        }
        if (fetch_) {
            for (const auto& asset : assets->terrain) ensure_asset(root_, asset);
            for (const auto& asset : assets->spawns) ensure_asset(root_, asset);
        }
        auto loaded = net::load_movement_map(root_, *assets, !setups.empty());
        net::find_duel_peeks(setups, loaded, rules_);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - start);
        std::cout << "Loaded collision for " << name << " in " << elapsed.count() << " ms ("
                  << loaded.collision.triangle_count() << " triangles)" << std::endl;
        return Loaded{std::make_shared<const net::MovementMap>(std::move(loaded)),
                      std::make_shared<const std::vector<net::DuelSetup>>(std::move(setups))};
    });
    throw net::MapLoading{};
}

} // namespace av::server
