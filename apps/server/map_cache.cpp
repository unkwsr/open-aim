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
#include <cctype>
#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

namespace av::server {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

bool run_curl(const std::vector<std::string>& args)
{
#ifdef _WIN32
    std::vector<std::wstring> wide;
    wide.reserve(args.size());
    for (const auto& arg : args) wide.emplace_back(arg.begin(), arg.end());
    std::vector<const wchar_t*> argv;
    argv.reserve(wide.size() + 2);
    argv.push_back(L"curl.exe");
    for (const auto& arg : wide) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    return _wspawnvp(_P_WAIT, argv[0], argv.data()) == 0;
#else
    std::vector<const char*> argv;
    argv.reserve(args.size() + 2);
    argv.push_back("curl");
    for (const auto& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    pid_t child;
    if (posix_spawnp(&child, argv[0], nullptr, nullptr, const_cast<char**>(argv.data()), environ) != 0) {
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

bool download(const std::string& url, const fs::path& output, std::uintmax_t size,
              const fs::path* headersOut = nullptr, std::string_view ifNoneMatch = {})
{
    constexpr auto timeout = "40";
    const auto bytes = std::to_string(size);
    std::vector<std::string> args{
        "-q", "--fail", "--silent", "--show-error", "--proto", "=https",
        "--max-time", timeout, "--max-filesize", bytes
    };
    if (headersOut) {
        args.push_back("--dump-header");
#ifdef _WIN32
        args.push_back("\"" + headersOut->string() + "\"");
#else
        args.push_back(headersOut->string());
#endif
    }
    std::string etagHeader;
    if (!ifNoneMatch.empty()) {
        etagHeader = "If-None-Match: " + std::string(ifNoneMatch);
        args.push_back("-H");
#ifdef _WIN32
        std::string quoted = "\"";
        for (char c : etagHeader) quoted += c == '"' ? "\\\"" : std::string(1, c);
        quoted += '"';
        args.push_back(std::move(quoted));
#else
        args.push_back(etagHeader);
#endif
    }
    args.push_back("--output");
#ifdef _WIN32
    args.push_back("\"" + output.string() + "\"");
#else
    args.push_back(output.string());
#endif
    args.push_back(url);
    return run_curl(args);
}

std::string read_small_text(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    return line;
}

struct HttpResponse {
    int status = 0;
    std::string etag;
};

HttpResponse parse_headers(const fs::path& path)
{
    HttpResponse result;
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.starts_with("HTTP/")) {
            const auto space = line.find(' ');
            if (space != std::string::npos && space + 4 <= line.size()) {
                result.status = std::atoi(line.substr(space + 1, 3).c_str());
                result.etag.clear();
            }
        } else if (line.size() > 5) {
            std::string lower(line.substr(0, 5));
            for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lower == "etag:") {
                auto value = std::string_view(line).substr(5);
                while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                    value.remove_prefix(1);
                if (value.size() <= 256 && value.find_first_of("\r\n") == std::string_view::npos)
                    result.etag = value;
            }
        }
    }
    return result;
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

fs::path cached_scenes(const fs::path& dir, std::string_view map)
{
    return dir / (std::string(map) + ".cache.json");
}

fs::path cached_etag(const fs::path& dir, std::string_view map)
{
    return dir / (std::string(map) + ".etag");
}

std::shared_ptr<const net::DuelSceneList> fetch_scenes(const std::string& base,
    const fs::path& scenesDir, std::string_view map, const net::MovementMap& movement,
    const sim::MovementRules& rules, std::uint64_t current, const SceneDownload& downloader)
{
    if (base.empty()) return {};
    constexpr auto maxSceneFile = 2 * 1024 * 1024;
    const auto cache = cached_scenes(scenesDir, map);
    const auto etagFile = cached_etag(scenesDir, map);
    const auto stamp = std::to_string(Clock::now().time_since_epoch().count());
    auto staging = cache;
    staging += "." + stamp + ".part";
    auto headers = cache;
    headers += "." + stamp + ".hdr";
    std::shared_ptr<const net::DuelSceneList> next;
    try {
        fs::create_directories(cache.parent_path());
        const auto etag = fs::exists(cache) && fs::exists(etagFile)
            ? read_small_text(etagFile) : std::string{};
        const auto url = base + "/" + std::string(map) + ".json";
        const bool ok = downloader
            ? downloader(url, staging, maxSceneFile, &headers, etag)
            : download(url, staging, maxSceneFile, &headers, etag);
        if (ok) {
            const auto response = parse_headers(headers);
            if (response.status != 304) {
                const auto doc = read_json(staging);
                const auto& revision = doc.at("revision");
                if (!revision.is_number_unsigned()) throw std::runtime_error("Invalid scene revision");
                if (revision > current) {
                    auto list = scene_list(doc, map, movement, rules);
                    if (!list.scenes.empty()) {
                        next = std::make_shared<const net::DuelSceneList>(std::move(list));
                        fs::rename(staging, cache);
                        if (!response.etag.empty()) {
                            auto etagPart = etagFile;
                            etagPart += "." + stamp + ".part";
                            std::ofstream out(etagPart, std::ios::binary | std::ios::trunc);
                            out << response.etag << '\n';
                            out.close();
                            if (out) fs::rename(etagPart, etagFile);
                        }
                    }
                }
            }
        }
    } catch (const net::RulesetMissing&) {
        throw;
    } catch (const std::exception& error) {
        std::cerr << "Duel scene refresh failed for " << map << ": " << error.what() << '\n';
    }
    std::error_code ignored;
    fs::remove(staging, ignored);
    fs::remove(headers, ignored);
    return next;
}

} // namespace

std::shared_ptr<const net::DuelSceneList> fetch_duel_scenes(
    const std::string& base, const fs::path& scenesDir, std::string_view map,
    const net::MovementMap& movement, const sim::MovementRules& rules, std::uint64_t current,
    const SceneDownload& downloader)
{
    return fetch_scenes(base, scenesDir, map, movement, rules, current, downloader);
}

MapCache::MapCache(fs::path root, bool fetch, std::size_t limit, bool draftDuels,
                   std::string sceneUrl, fs::path scenesDir, fs::path rulesetsDir)
    : root_(std::move(root)), fetch_(fetch), limit_(limit), draftDuels_(draftDuels),
      sceneUrl_(std::move(sceneUrl)), scenesDir_(std::move(scenesDir)),
      rulesetsDir_(std::move(rulesetsDir)) {}

std::unique_ptr<net::RoomSimulation> MapCache::create(std::string_view map, std::string_view mode)
{
    const auto loaded = load(map);
    if (!loaded) return nullptr;
    if (mode == "pvp" || mode == "duel") {
        if (!duelRules_) duelRules_ = std::make_shared<net::DuelRules>(rulesetsDir_);
        return net::make_pvp_simulation(loaded->movement, rules_, duelRules_);
    }
    if (mode != "duels" && !mode.starts_with("duels-")) return nullptr;
    try {
        if (!duelRules_) duelRules_ = std::make_shared<net::DuelRules>(rulesetsDir_);
        std::string_view weapon = "vandal";
        std::uint16_t sceneLimit = duelRules_->sceneLimit;
        if (mode != "duels") {
            const auto tail = mode.substr(6);
            const auto dash = tail.find('-', tail.starts_with("random-") ? 7 : 0);
            weapon = tail.substr(0, dash);
            if (dash != std::string_view::npos) {
                unsigned parsed = 0;
                const auto count = tail.substr(dash + 1);
                const auto result = std::from_chars(count.data(), count.data() + count.size(), parsed);
                if (result.ec != std::errc{} || result.ptr != count.data() + count.size()
                    || (parsed != 50 && parsed != 100 && parsed != 200)) {
                    return nullptr;
                }
                sceneLimit = static_cast<std::uint16_t>(parsed);
            }
        }
        if (!loaded->lists->latest() || loaded->lists->latest()->scenes.empty()) {
            throw net::NoPlayableScenes{};
        }
        refresh_scenes(map);
        return net::make_duel_simulation({loaded->movement, loaded->lists}, rules_, duelRules_,
            std::random_device{}(), weapon, map, [this](std::string_view next) {
                return duel_map(next);
            }, sceneLimit);
    } catch (const net::RulesetMissing&) {
        throw;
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
            } catch (const net::RulesetMissing&) {
        throw;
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
        } else if (!staging) {
            throw net::MapBusy{};
        } else if (maps_.size() > limit_) {
            return nullptr;
        }
    }
    loadingName_ = map;
    loading_ = std::async(std::launch::async, [this, assets, previous = std::move(previous),
                                            name = loadingName_]() mutable {
        previous = {};
        const auto start = Clock::now();
        const auto local = scenesDir_ / (name + ".json");
        const auto draft = scenesDir_ / (name + ".draft.json");
        const auto cache = cached_scenes(scenesDir_, name);
        const bool hasScenes = !sceneUrl_.empty() || fs::exists(cache) || fs::exists(local)
            || (draftDuels_ && fs::exists(draft));
        if (fetch_) {
            for (const auto& asset : assets->terrain) ensure_asset(root_, asset);
            for (const auto& asset : assets->spawns) ensure_asset(root_, asset);
        }
        auto loaded = net::load_movement_map(root_, *assets, hasScenes);
        auto lists = net::load_duel_scene_lists(scenesDir_, name, draftDuels_, loaded, rules_,
            [&](std::string_view id, std::string_view error) {
                std::cerr << "Skipped Duel scene " << name << '/' << id << ": " << error << '\n';
            },
            [&](std::string_view error) {
                std::cerr << "Duel scene load failed for " << name << ": " << error << '\n';
            });
        const auto& current = lists->latest();
        lists->publish(fetch_scenes(sceneUrl_, scenesDir_, name, loaded, rules_,
            current ? current->revision : 0, {}));
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - start);
        std::cout << "Loaded collision for " << name << " in " << elapsed.count() << " ms ("
                  << loaded.collision.triangle_count() << " triangles)" << std::endl;
        return Loaded{std::make_shared<const net::MovementMap>(std::move(loaded)),
                      std::move(lists), Clock::now() + std::chrono::seconds(60)};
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
        } catch (const net::RulesetMissing&) {
        throw;
    } catch (const std::exception& error) {
            std::cerr << "Duel scene refresh failed: " << error.what() << '\n';
        }
    }
    const auto found = std::ranges::min_element(maps_, {}, [](const auto& entry) {
        return entry.second.refreshAt;
    });
    if (found == maps_.end() || found->second.refreshAt > Clock::now()) return;
    refreshingName_ = found->first;
    found->second.refreshAt = Clock::now() + 60s;
    const auto& current = found->second.lists->latest();
    const auto revision = current ? current->revision : 0;
    refreshing_ = std::async(std::launch::async, [this, name = found->first, revision,
                                                 movement = found->second.movement] {
        return fetch_scenes(sceneUrl_, scenesDir_, name, *movement, rules_, revision, {});
    });
}

} // namespace av::server
