#include "av/net/map_assets.hpp"
#include "av/core/json.hpp"
#include "av/sim/scene_doc.hpp"
#include "map_data.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace av::net {
namespace {

const nlohmann::json& catalog()
{
    static const auto data = nlohmann::json::parse(mapCatalogJson);
    return data;
}

AssetDigest digest_from(const nlohmann::json& record)
{
    return {record.at("size").get<std::uintmax_t>(), record.at("sha256").get<std::string>()};
}

MapAsset describe(const nlohmann::json& record)
{
    MapAsset asset{record.at("path").get<std::string>(), digest_from(record), std::nullopt};
    if (record.contains("windowsCheckout")) {
        asset.windowsCheckout = digest_from(record.at("windowsCheckout"));
    }
    return asset;
}

void require_verified_asset(const std::filesystem::path& root, const MapAsset& asset)
{
    const auto path = root / asset.path;
    if (!verified_asset(path, asset.blob)
        && !(asset.windowsCheckout && verified_asset(path, *asset.windowsCheckout))) {
        throw std::runtime_error("Missing or unverified map asset " + asset.path.string());
    }
}

} // namespace

std::string_view map_asset_commit()
{
    return catalog().at("commit").get_ref<const std::string&>();
}

std::vector<std::string_view> duel_map_ids()
{
    std::vector<std::string_view> ids;
    const auto& maps = catalog().at("maps");
    for (const auto id : sim::upstream_map_ids()) {
        if (maps.contains(id)) ids.push_back(id);
    }
    return ids;
}

bool is_duel_map(std::string_view map)
{
    const auto ids = duel_map_ids();
    return std::ranges::find(ids, map) != ids.end();
}

std::optional<MapAssets> map_assets(std::string_view map)
{
    const auto& maps = catalog().at("maps");
    const auto found = maps.find(map);
    if (found == maps.end()) return std::nullopt;

    MapAssets assets;
    for (const auto& record : found->at("terrain")) {
        assets.terrain.push_back(describe(record));
    }
    for (std::size_t i = 0; i < assets.spawns.size(); ++i) {
        assets.spawns[i] = describe(found->at("spawns").at(i));
    }
    return assets;
}

bool verified_asset(const std::filesystem::path& path, const AssetDigest& asset)
{
    std::error_code error;
    if (std::filesystem::file_size(path, error) != asset.size || error) return false;
    std::ifstream file(path, std::ios::binary);
    const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> digest(
        EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!digest || EVP_DigestInit_ex(digest.get(), EVP_sha256(), nullptr) != 1) return false;
    std::array<char, 64 * 1024> buffer;
    while (file.read(buffer.data(), buffer.size()) || file.gcount() > 0) {
        if (EVP_DigestUpdate(digest.get(), buffer.data(), file.gcount()) != 1) return false;
    }
    if (!file.eof() || file.bad()) return false;
    std::array<unsigned char, 32> hash;
    if (EVP_DigestFinal_ex(digest.get(), hash.data(), nullptr) != 1) return false;
    constexpr std::string_view hex = "0123456789abcdef";
    std::string actual;
    for (const auto byte : hash) {
        actual += hex[byte >> 4];
        actual += hex[byte & 15];
    }
    return actual == asset.sha256;
}

MovementMap load_movement_map(const std::filesystem::path& root, const MapAssets& assets,
                              bool duel)
{
    for (const auto& asset : assets.terrain) {
        require_verified_asset(root, asset);
    }
    std::array<sim::PlayerState, roomCapacity> spawns;
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        const auto& asset = assets.spawns[i];
        require_verified_asset(root, asset);
        const auto doc = read_json(root / asset.path);
        const auto& spawn = doc.at("scene").at("doc").at("playerSpawn");
        const auto& p = spawn.at("position");
        spawns[i].position = {p.at("x").get<double>(), p.at("y").get<double>(),
                              p.at("z").get<double>()};
        spawns[i].view.yaw = spawn.at("yaw").get<double>();
    }
    const auto path = root / assets.terrain.front().path;
    return {sim::CollisionWorld::load_map(path), spawns,
            duel ? sim::ProjectileWorld::load_map(path) : sim::ProjectileWorld{}};
}

sim::MovementRules network_movement_rules()
{
    // The server and every client compile the same calibration in, so the room
    // can never split its movement math. Online Duels use the VALORANT overlay.
    auto doc = nlohmann::json::parse(movementRulesJson);
    doc.update(nlohmann::json::parse(movementOverridesJson), true);
    return sim::MovementRules::from_json(doc);
}

} // namespace av::net
