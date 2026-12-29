#include "stock_clips.hpp"

#include "av/assets/pack.hpp"
#include "av/core/log.hpp"
#include "av/core/path_text.hpp"

#include <map>
#include <mutex>

namespace av::vm {
using nlohmann::json;
namespace {

// Same rule as the skin importer: attachments sit where the skin's own model has them, and the
// base axis is never animated.
bool keeps_own_pose(std::string_view bone)
{
    return bone == "Gun_Buddy" || bone == "Reflex" || bone == "Ejection" || bone == "Barrel" ||
        bone == "Skeleton";
}

json by_name(const json& list, const Rig& from, bool arms, bool keep_root)
{
    json names = json::array();
    for (const auto& bone : list) {
        auto name = bone.is_string() ? bone.get<std::string>()
                                     : from.names.at(bone.get<std::size_t>());
        if (!arms && (keeps_own_pose(name) || (keep_root && name == "Root"))) name.clear();
        names.push_back(std::move(name)); // an unknown name is skipped when the clip plays
    }
    return names;
}

json retarget(const json& spec, const Rig& from, bool arms, bool keep_root)
{
    auto result = spec;
    for (const char* key : {"bones", "hold", "scaleBones"}) {
        if (const auto it = spec.find(key); it != spec.end())
            result[key] = by_name(*it, from, arms, keep_root);
    }
    return result;
}

// A clip recorded around another origin would throw the whole gun out of the hands.
template <class Sampled>
bool root_is_far(const Sampled& sample, const Rig& target)
{
    const int root = target.index("Root");
    if (root < 0) return false;
    auto pose = target.bind;
    sample(pose);
    const auto at = static_cast<std::size_t>(root);
    return glm::length(pose[at].position - target.bind[at].position) > 25.f;
}

// Some models have a handle, muzzle or button somewhere else than the plain gun. Those parts keep
// their place and make the plain gun's movement from there. Small differences stay as authored.
void keep_places(const std::vector<int>& bones, std::vector<float>& values, std::size_t stride,
                 const Rig& from, const Rig& target)
{
    for (std::size_t i = 0; i < bones.size(); ++i) {
        if (bones[i] < 0) continue;
        const auto to = static_cast<std::size_t>(bones[i]);
        const int plain = from.index(target.names[to]);
        if (plain < 0) continue;
        const auto shift =
            target.bind[to].position - from.bind[static_cast<std::size_t>(plain)].position;
        if (glm::length(shift) < 3.f) continue;
        for (std::size_t at = i * stride; at + 2 < values.size(); at += bones.size() * stride)
            for (int axis = 0; axis < 3; ++axis) values[at + axis] += shift[axis];
    }
}

const std::vector<std::byte>* find_blob(const assets::Pack& pack, const std::string& name)
{
    for (const auto& blob : pack.blobs)
        if (blob.name == name) return &blob.bytes;
    return nullptr;
}

}

bool StockGun::has(const std::string& key) const
{
    const auto& anims = manifest.at("anims");
    const auto it = anims.find(key);
    return it != anims.end() && !it->at("bones").empty();
}

std::string StockGun::source(const std::string& key) const
{
    return has(key) ? manifest.at("anims").at(key).value("source", std::string{}) : std::string{};
}

json without_places(const json& spec, const Rig& target)
{
    return retarget(spec, target, false, false);
}

Clip borrow_clip(const StockGun& stock, const std::string& key, const Rig& target, bool arms)
{
    const auto& spec = stock.manifest.at("anims").at(key);
    const auto data = section(stock.manifest, stock.bytes, spec.value("block", key + ".anim"));
    const auto& from = arms ? stock.arms : stock.gun;
    auto clip = read_clip(retarget(spec, from, arms, false), data, target);
    if (!arms && root_is_far([&](Pose& pose) { clip.sample(0, false, pose); }, target))
        clip = read_clip(retarget(spec, from, arms, true), data, target);
    if (!arms) keep_places(clip.bones, clip.values, clip.stride, from, target);
    return clip;
}

PackedClip borrow_equip(const StockGun& stock, const std::string& key, const Rig& target)
{
    const bool arms = key == "arms";
    const auto& spec = stock.equip.at(key);
    const auto& from = arms ? stock.arms : stock.gun;
    auto clip = read_packed_clip(stock.equip, stock.equip_bytes, key,
                                 retarget(spec, from, arms, false), target, false);
    if (!arms && root_is_far([&](Pose& pose) { clip.sample(0, pose); }, target))
        clip = read_packed_clip(stock.equip, stock.equip_bytes, key,
                                retarget(spec, from, arms, true), target, false);
    if (!arms) {
        keep_places(clip.tracks.bones, clip.tracks.values, clip.tracks.stride, from, target);
        keep_places(clip.held_bones, clip.held, 7, from, target);
    }
    return clip;
}

std::shared_ptr<const StockGun> stock_gun(const std::filesystem::path& file)
{
    static std::mutex lock;
    static std::map<std::filesystem::path, std::shared_ptr<const StockGun>> cache;
    const std::scoped_lock guard(lock); // two guns that load at once share one read
    if (const auto it = cache.find(file); it != cache.end()) return it->second;
    auto& slot = cache[file];
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) return slot;
    try {
        const auto pack = assets::read_skin_pack(file); // the skins that lend an inspect are compressed
        const auto stem = "aim-viewmodel/" + path_text(file.stem());
        const auto* manifest = find_blob(pack, stem + ".json");
        const auto* bytes = find_blob(pack, stem + ".bin");
        if (!manifest || !bytes) throw std::runtime_error("no viewmodel inside");
        auto gun = std::make_shared<StockGun>();
        const auto parse = [](const std::vector<std::byte>& text) {
            const auto* begin = reinterpret_cast<const char*>(text.data());
            return json::parse(begin, begin + text.size());
        };
        gun->manifest = parse(*manifest);
        gun->bytes = *bytes;
        const auto* equip = find_blob(pack, stem + ".equip.json");
        const auto* equip_bytes = find_blob(pack, stem + ".equip.bin");
        if (equip && equip_bytes) {
            gun->equip = parse(*equip);
            gun->equip_bytes = *equip_bytes;
        }
        gun->arms = read_rig(gun->manifest.at("arms").at("skeleton"));
        gun->gun = read_rig(gun->manifest.at("gun").at("skeleton"));
        slot = std::move(gun);
    } catch (const std::exception& problem) {
        log(LogLevel::warning, "Plain gun clips not available from " + path_text(file) + ": " +
                                   problem.what());
    }
    return slot;
}

}
