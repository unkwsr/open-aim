#include "agent_data.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/stock_guns.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <type_traits>

namespace av::agents {

std::filesystem::path find_packs(const std::filesystem::path& root)
{
    namespace fs = std::filesystem;
    const auto with_rig = [](const fs::path& folder) {
        return fs::is_regular_file(folder / "rig.pack") ? folder : fs::path{};
    };
    if (const auto configured = _wgetenv(L"AIMVAL_CONTENT")) {
        if (auto folder = with_rig(fs::path(configured) / "agents"); !folder.empty()) {
            return folder;
        }
    }
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        if (auto folder = with_rig(pack_root(dir) / "agents"); !folder.empty()) {
            return folder;
        }
        if (auto folder = with_rig(dir / "content/agents"); !folder.empty()) {
            return folder;
        }
        // Same asset layer map skins use: AIMVAL_ASSETS, else the repo's assets-local.
        if (const auto rig = FileLayers::from_content(dir).resolve("content/agents/rig.pack")) {
            return rig->parent_path();
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    return {};
}

namespace {

using nlohmann::json;
using Bytes = std::span<const std::byte>;

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const assets::PackedBlob& blob(const assets::Pack& pack, std::string_view name)
{
    const auto entry = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    require(entry != pack.blobs.end(), "Missing agent pack blob");
    return *entry;
}

json parse(Bytes bytes)
{
    const auto* start = reinterpret_cast<const char*>(bytes.data());
    return json::parse(start, start + bytes.size());
}

Bytes range(Bytes bytes, std::size_t offset, std::size_t length)
{
    require(offset <= bytes.size() && length <= bytes.size() - offset, "Invalid agent byte range");
    return bytes.subspan(offset, length);
}

template<class T>
T read(Bytes bytes, std::size_t index)
{
    T value;
    const auto source = range(bytes, index * sizeof(T), sizeof(T));
    std::memcpy(&value, source.data(), sizeof(T));
    return value;
}

Bytes part(Bytes data, const json& desc)
{
    return range(data, desc.at(0).get<unsigned>(), desc.at(1).get<unsigned>());
}

// port: app/site/next/js/CnrSARj_.js (beautified 3707-3725, 4529-4537) @f74986c
std::vector<std::byte> base64(const std::string& encoded)
{
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::byte> bytes;
    unsigned value = 0, available = 0;
    for (const char c : encoded) {
        if (c == '=') {
            break;
        }
        const auto digit = alphabet.find(c);
        require(digit != alphabet.npos, "Invalid agent base64");
        value = value * 64 + static_cast<unsigned>(digit);
        available += 6;
        if (available >= 8) {
            available -= 8;
            bytes.push_back(std::byte((value >> available) & 0xff));
        }
    }
    return bytes;
}

template<class T, unsigned N>
glm::vec<N, float> vector(Bytes bytes, unsigned index, float divisor)
{
    glm::vec<N, float> result;
    for (unsigned i = 0; i < N; ++i) {
        result[i] = read<T>(bytes, index * N + i) / divisor;
    }
    return result;
}

std::vector<Joint> joints(Bytes pos, Bytes rot)
{
    require(pos.size() % 6 == 0 && rot.size() % 8 == 0 && pos.size() / 6 == rot.size() / 8,
            "Invalid agent joint arrays");
    std::vector<Joint> result;
    for (unsigned i = 0; i < pos.size() / 6; ++i) {
        const auto q = vector<std::int16_t, 4>(rot, i, 32767);
        result.push_back({vector<std::int16_t, 3>(pos, i, 1), {q.w, q.x, q.y, q.z}});
    }
    return result;
}

glm::quat nlerp(glm::quat a, glm::quat b, float t)
{
    return glm::normalize(a + ((glm::dot(a, b) < 0 ? -b : b) - a) * t);
}

template<class Pack>
assets::Texture image(Pack& pack, std::string_view name,
                      std::array<unsigned, 3> fallback, bool srgb)
{
    const auto entry = std::ranges::find(pack.images, name, &assets::PackedImage::name);
    if (entry != pack.images.end()) {
        if constexpr (std::is_const_v<Pack>) return entry->texture;
        else return std::move(entry->texture);
    }
    return {assets::TextureFormat::rgba8, srgb, {{1, 1, {
        std::uint8_t(fallback[0]), std::uint8_t(fallback[1]), std::uint8_t(fallback[2]), 255}}}};
}

}

// port: app/site/next/js/CnrSARj_.js (beautified 4529-4549, 5463-5487) @f74986c
Rig::Rig(const std::filesystem::path& file)
    : Rig(assets::read_pack(file)) {}

Rig::Rig(const assets::Pack& pack)
{
    const auto description = parse(blob(pack, "rig.json").bytes);
    model_bytes_ = blob(pack, "models.bin").bytes;
    const auto& bind = description.at("bind");
    parents_ = bind.at("parents").get<std::vector<int>>();
    animated_ = description.at("animated").get<std::vector<unsigned>>();
    names_ = description.at("names").get<std::vector<std::string>>();
    const auto& names = names_;
    if (description.contains("corrections")) {
        for (const auto& [key, spec] : description.at("corrections").items()) {
            const auto found = std::ranges::find(names, key);
            require(found != names.end(), "Unknown retarget bone");
            const auto offset = spec.at("offset").get<std::array<float, 3>>();
            const auto basis = spec.at("basis").get<std::array<float, 9>>();
            Joint delta{glm::make_vec3(offset.data()), glm::normalize(glm::quat_cast(glm::make_mat3(basis.data())))};
            require(std::isfinite(glm::length(delta.translation)) && std::isfinite(glm::length(delta.rotation)),
                    "Invalid retarget correction");
            corrections_.emplace_back(static_cast<unsigned>(found - names.begin()), delta);
        }
    }
    const auto defaults = joints(base64(bind.at("t")), base64(bind.at("q")));
    const auto head = std::ranges::find(names, "Head");
    const auto weapon = std::ranges::find(names, "R_WeaponPoint");
    require(parents_.size() == defaults.size() && parents_.size() == names.size() &&
            head != names.end() && weapon != names.end() && parents_.size() <= max_bones,
            "Invalid agent skeleton");
    head_ = static_cast<unsigned>(head - names.begin());
    weapon_bone_ = static_cast<unsigned>(weapon - names.begin());
    for (std::size_t i = 0; i < parents_.size(); ++i) {
        require(parents_[i] >= -1 && parents_[i] < static_cast<int>(i), "Invalid agent parent");
    }
    for (const auto bone : animated_) {
        require(bone < parents_.size(), "Invalid animated agent bone");
    }
    const auto neck = parents_[head_];
    require(neck >= 0 && parents_[neck] >= 0, "Invalid agent neck hierarchy");
    const auto chest = parents_[neck];
    for (unsigned i = 0; i < parents_.size(); ++i) {
        lower_body_[i] = names[i] == "Pelvis" || names[i] == "L_Hip" || names[i] == "R_Hip" ||
            (parents_[i] >= 0 && lower_body_[parents_[i]] && names[i] != "Spine1");
        head_correction_[i] = i == head_ ? 1.f : int(i) == neck ? 2.f / 3 : int(i) == chest
            ? 1.f / 3 : parents_[i] >= 0 ? head_correction_[parents_[i]] : 0;
    }
    // port: app/site/next/js/CnrSARj_.js AIM_PITCH_BONES (the same list as the hitboxes'
    // rig.pitchBones): each bone turns by its own share, so the head gets the full pitch and
    // the clavicles carry the arms and gun with the chest.
    constexpr std::pair<std::string_view, float> pitch_chain[] = {
        {"Spine1", .12f}, {"Spine2", .14f}, {"Spine3", .17f}, {"Spine4", .17f},
        {"Neck", .2f}, {"Head", .2f}, {"L_Clavicle", .4f}, {"R_Clavicle", .4f}
    };
    float weight_sum = 0;
    for (const auto& [bone_name, weight] : pitch_chain) {
        const auto found = std::ranges::find(names, bone_name);
        if (found == names.end()) {
            continue;
        }
        const auto root_idx = static_cast<unsigned>(found - names.begin());
        PitchBone pb{root_idx, weight, {root_idx}};
        for (unsigned j = root_idx + 1; j < parents_.size(); ++j) {
            for (int p = parents_[j]; p >= static_cast<int>(root_idx); p = parents_[p]) {
                if (p == static_cast<int>(root_idx)) {
                    pb.descendants.push_back(j);
                    break;
                }
            }
        }
        weight_sum += weight;
        pitch_bones_.push_back(std::move(pb));
    }
    if (weight_sum > 0) {
        std::ranges::sort(pitch_bones_, {}, &PitchBone::index);
    }
    std::ranges::copy(defaults, bind_.joints.begin());
    if (bind.contains("localT")) {
        const auto t = bind.at("localT").get<std::vector<float>>();
        const auto q = bind.at("localQ").get<std::vector<float>>();
        require(t.size() == names.size() * 3 && q.size() == names.size() * 4, "Invalid local bind");
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto v = glm::make_vec3(t.data() + 3*i);
            const glm::quat r{q[4*i+3], q[4*i], q[4*i+1], q[4*i+2]};
            require(std::isfinite(glm::length(v)) && std::abs(glm::length(r)-1.f) < .001f, "Invalid local joint");
            bind_.joints[i] = {v, glm::normalize(r)};
        }
    }
    inverse_bind_.resize(parents_.size());
    matrices(bind_, inverse_bind_);
    for (auto& matrix : inverse_bind_) {
        matrix = glm::inverse(matrix);
    }
    for (const auto& [name, base] : description.at("bases").items()) {
        // openVaim 1.5.0 stores base poses as [offset, length] parts of models.bin like tracks.
        std::vector<std::byte> decoded_t, decoded_q;
        const auto field = [&](const char* key, std::vector<std::byte>& decoded) -> Bytes {
            const auto& value = base.at(key);
            if (value.is_array()) return part(model_bytes_, value);
            decoded = base64(value.get<std::string>());
            return decoded;
        };
        auto pose = joints(field("t", decoded_t), field("q", decoded_q));
        require(pose.size() == animated_.size(), "Invalid agent base pose size");
        bases_.emplace(name, std::move(pose));
    }
    for (const auto& [name, track] : description.at("tracks").items()) {
        auto moving = track.at("moving").get<std::vector<unsigned>>();
        for (const auto bone : moving) {
            require(bone < animated_.size(), "Invalid agent track bone");
        }
        auto samples = joints(part(model_bytes_, track.at("t")), part(model_bytes_, track.at("q")));
        const auto scale = track.value("tScale", 1.f);
        require(scale > 0 && std::isfinite(scale), "Invalid agent translation scale");
        if (scale != 1.f) for (auto& sample : samples) sample.translation /= scale;
        std::vector<glm::vec3> scales;
        if (track.contains("scale")) {
            require(description.contains("equipment") && name.starts_with("GN_"),
                    "Local scales are restricted to equipment tracks");
            const auto start = description.at("equipment").at("start").get<unsigned>();
            require(start > 0 && start < names_.size() && !moving.empty(), "Invalid equipment scale rig");
            for (const auto slot : moving) {
                const auto bone = animated_[slot];
                require(bone >= start && names_[bone].starts_with("gun/"),
                        "Equipment scale targets an actor joint");
            }
            const auto bytes = part(model_bytes_, track.at("scale"));
            require(bytes.size() == samples.size() * 3 * sizeof(float), "Invalid equipment scale size");
            scales.reserve(samples.size());
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const glm::vec3 v(read<float>(bytes, i * 3), read<float>(bytes, i * 3 + 1),
                                  read<float>(bytes, i * 3 + 2));
                require(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
                        v.x >= 0.f && v.y >= 0.f && v.z >= 0.f &&
                        v.x <= 16.f && v.y <= 16.f && v.z <= 16.f, "Invalid equipment local scale");
                scales.push_back(v);
            }
        }
        tracks_.emplace(name, Track{std::move(moving), std::move(samples), std::move(scales)});
    }
    for (const auto& [name, clip] : description.at("clips").items()) {
        const auto track_name = clip.value("track", std::string{});
        const auto* track = track_name.empty() ? nullptr : &tracks_.at(track_name);
        const auto frames = clip.at("frames").get<unsigned>();
        require(!track || track->frames.size() == std::size_t(frames) * track->moving.size(),
                "Invalid agent track size");
        clips_.emplace(name, Clip{frames, clip.at("duration"), clip.at("ground"),
                                  &bases_.at(clip.at("base").get<std::string>()), track});
        if (name.starts_with("TP_") && (name.find("Face") != name.npos || name.find("Idle_Fire") != name.npos)) {
            const auto has = [&](std::string_view token) { return name.find(token) != name.npos; };
            const bool ads = has("ADS") || has("Aim");
            const auto action = has("Death") ? "death" : has("Hit") || has("React") ? "react" :
                has("Melee") ? "melee" : has("Fir") ? (ads ? "adsFire" : "fire") : ads ? "ads" : "idle";
            faces_.try_emplace(action, name);
        }
    }
    fallback_ = {{"phoenix", description.at("phoenix")}, {"bot", description.at("bot")}};
    if (description.contains("equipment")) {
        const auto& spec = description.at("equipment");
        equipment_id_ = spec.at("id").get<std::string>();
        fire_mode_ = spec.value("fireMode", std::string{});
        equipment_start_ = spec.at("start").get<unsigned>();
        muzzle_ = spec.at("muzzle").get<int>();
        reload_time_ = spec.at("reload").get<double>();
        magazine_window_ = spec.at("magazineWindow").get<std::array<double, 2>>();
        const auto mag = std::ranges::find(names, "gun/Magazine_Main");
        if (mag != names.end()) magazine_ = static_cast<int>(mag - names.begin());
        require(equipment_start_ > 0 && equipment_start_ < names.size() &&
                magazine_window_[0] >= 0 && magazine_window_[0] <= magazine_window_[1] &&
                magazine_window_[1] <= 1 &&
                std::isfinite(reload_time_) && reload_time_ >= 0 &&
                (muzzle_ == -1 || (muzzle_ >= int(equipment_start_) && muzzle_ < int(names.size()))),
                "Invalid equipment layout");
        for (unsigned i = equipment_start_; i < names.size(); ++i) {
            require(names[i].starts_with("gun/") && (parents_[i] < 0 || parents_[i] >= int(equipment_start_)),
                    "Invalid equipment parent");
        }
        for (const auto& [key, clip] : clips_) {
            require(clip.track && clip.frames && clip.duration > 0 && std::isfinite(clip.duration),
                    "Invalid equipment clip");
            for (const auto slot : clip.track->moving)
                require((animated_[slot] >= equipment_start_) == key.starts_with("GN_"),
                        "Equipment clip crosses skeletons");
        }
    }
}

bool Rig::equipment_for(const Rig& body, std::string_view id) const
{
    return equipment_id_ == id && equipment_start_ == body.names_.size() && has_clip("TP_idle") &&
        std::ranges::equal(body.names_, std::span(names_).first(equipment_start_)) &&
        std::ranges::equal(body.parents_, std::span(parents_).first(equipment_start_));
}

// port: original/tools/patch-bot-ragdoll.cjs (register: MC[k]=c.base, go[k]={moving,t,q},
// TQ[k]={source,frames,duration,ground:-.02,track:k,base:k})
void Rig::add_clip(const std::string& name, const json& clip, float ground)
{
    if (clips_.contains(name)) {
        return;
    }
    const auto& base = clip.at("base");
    auto pose = joints(base64(base.at("t").get<std::string>()), base64(base.at("q").get<std::string>()));
    require(pose.size() == animated_.size(), "Invalid agent death base pose size");
    auto moving = clip.at("moving").get<std::vector<unsigned>>();
    for (const auto bone : moving) {
        require(bone < animated_.size(), "Invalid agent death track bone");
    }
    auto samples = joints(base64(clip.at("t").get<std::string>()), base64(clip.at("q").get<std::string>()));
    const auto frames = clip.at("frames").get<unsigned>();
    require(samples.size() == std::size_t(frames) * moving.size(), "Invalid agent death track size");
    const auto& stored_base = bases_.insert_or_assign(name, std::move(pose)).first->second;
    const auto& track = tracks_.insert_or_assign(name, Track{std::move(moving), std::move(samples)}).first->second;
    clips_.emplace(name, Clip{frames, clip.at("duration").get<double>(), ground, &stored_base, &track});
}

// port: app/site/next/js/CnrSARj_.js (beautified 4514-4528, 5210-5228, 5036-5050) @f74986c
Mesh Rig::mesh(const std::filesystem::path& file) const
{
    return mesh(assets::read_pack(file));
}

Mesh Rig::mesh(const assets::Pack& pack) const { return mesh_impl(pack); }
Mesh Rig::mesh(assets::Pack&& pack) const { return mesh_impl(pack); }

template<class Pack>
Mesh Rig::mesh_impl(Pack& pack) const
{
    const auto agent = parse(blob(pack, "mesh.json").bytes);
    Mesh result;
    Bytes pos, nrm, uv, joints, weights, indices;
    bool phoenix = false;
    if (agent.contains("layout")) {
        const auto data = Bytes(blob(pack, "mesh.bin").bytes);
        const auto at = agent.at("layout").get<std::array<unsigned, 7>>();
        const auto count = agent.at("verts").get<unsigned>();
        const auto tris = agent.at("tris").get<unsigned>();
        require(count <= 65536 && tris <= data.size() / 6 &&
                data.size() == at[6] + inverse_bind_.size() * 64, "Invalid agent mesh size");
        pos = range(data, at[0], count * 6);
        nrm = range(data, at[1], count * 3);
        uv = range(data, at[2], count * 4);
        joints = range(data, at[3], count * 4);
        weights = range(data, at[4], count * 4);
        indices = range(data, at[5], tris * 6);
        for (unsigned i = 0; i < inverse_bind_.size(); ++i) {
            result.inverse_bind.push_back(read<glm::mat4>(data.subspan(at[6]), i));
        }
    } else {
        const auto id = agent.at("mesh").get<std::string>();
        phoenix = id == "phoenix";
        const auto& desc = fallback_.at(id);
        pos = part(model_bytes_, desc.at("pos"));
        nrm = part(model_bytes_, desc.at("nrm"));
        uv = part(model_bytes_, desc.at("uv"));
        joints = part(model_bytes_, desc.at("skinIndex"));
        weights = part(model_bytes_, desc.at("skinWeight"));
        indices = part(model_bytes_, desc.at("idx"));
        result.inverse_bind = inverse_bind_;
    }
    const auto count = pos.size() / 6;
    require(count > 0 && indices.size() % 6 == 0, "Invalid agent vertex or index count");
    result.vertices.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        const auto bones = read<std::array<std::uint8_t, 4>>(joints, i);
        for (const auto bone : bones) {
            require(bone < inverse_bind_.size(), "Invalid agent skin joint");
        }
        result.vertices.push_back({vector<std::int16_t, 3>(pos, i, phoenix ? 1.f : 10.f),
            phoenix ? vector<std::int16_t, 3>(nrm, i, 32767)
                    : vector<std::int8_t, 3>(nrm, i, 127),
            vector<std::uint16_t, 2>(uv, i, 65535), bones,
            vector<std::uint8_t, 4>(weights, i, 255)});
    }
    result.indices.reserve(indices.size() / 2);
    // port: app/site/next/js/CnrSARj_.js (beautified 5421-5427) @f74986c
    for (unsigned i = 0; i < indices.size() / 2; i += 3) {
        for (const unsigned corner : {0, 2, 1}) {
            const auto index = read<std::uint16_t>(indices, i + corner);
            require(index < count, "Invalid agent triangle index");
            result.indices.push_back(index);
        }
    }
    result.albedo = image(pack, "albedo", agent.value("mean", std::array{80u, 67u, 63u}), true);
    result.orm = image(pack, "orm", {255, 204, 0}, false);
    if (std::ranges::find(pack.images, "normal", &assets::PackedImage::name) != pack.images.end()) {
        result.normal = image(pack, "normal", {128,128,255}, false);
        result.blended_indices = agent.value("blendedIndices", 0u);
        require(result.blended_indices <= result.indices.size() && result.blended_indices % 3 == 0,
                "Invalid agent translucent range");
    }
    if (std::ranges::find(pack.images, "mask", &assets::PackedImage::name) != pack.images.end()) {
        result.mask = image(pack, "mask", {0, 0, 0}, false);
    }
    if (agent.contains("headEffect")) {
        const auto matrix = agent.at("headEffect").get<std::array<float, 16>>();
        require(std::ranges::all_of(matrix, [](float value) { return std::isfinite(value); }),
                "Invalid agent head effect transform");
        result.head_effect = glm::make_mat4(matrix.data());
    }
    return result;
}

// Keep the full vertex/palette data. Only the local camera draws this second index range.
std::vector<std::uint16_t> Rig::self_body_indices(const Mesh& mesh, bool waist_profile) const
{
    std::array<bool, max_bones> hidden{};
    for (unsigned i = 0; i < names_.size(); ++i) {
        const std::string_view n = names_[i];
        hidden[i] = (parents_[i] >= 0 && hidden[parents_[i]]) ||
            n == "Neck" || n == "Head" || n == "Collar" || n == "RocketLauncher" ||
            n.ends_with("_Clavicle") || n.ends_with("_Shoulder") || n.ends_with("_Armpit") ||
            n.ends_with("_UpperArm") || n.ends_with("_Forearm") || n.ends_with("_Hand") ||
            n.find("Shoulder_Twst") != n.npos || n.ends_with("_ShoulderPad");
    }
    const auto visible = [&](const Vertex& v) {
        // Trim the upper collar in bind space, above Spine3. Keep blended waist seams.
        if (v.position.z > 163.f) return false;
        float excluded = 0;
        for (int i = 0; i < 4; ++i)
            if (hidden[v.joints[i]]) excluded += v.weights[i];
        // The Three.js camera mesh discards a vertex at 100 cumulative hidden byte weights.
        // Keep the taller collar and long-edge guards for local coats and accessories.
        return waist_profile ? std::lround(255.f * excluded) < 100 : excluded <= .15f;
    };
    std::vector<std::uint16_t> indices;
    indices.reserve(mesh.indices.size());
    const auto edge = [](glm::vec3 a, glm::vec3 b) { return glm::dot(a-b, a-b) <= 625.f; };
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const auto* tri = mesh.indices.data() + i;
        const auto& a = mesh.vertices[tri[0]];
        const auto& b = mesh.vertices[tri[1]];
        const auto& c = mesh.vertices[tri[2]];
        if (visible(a) && visible(b) && visible(c) && edge(a.position, b.position) &&
            edge(b.position, c.position) && edge(c.position, a.position))
            indices.insert(indices.end(), tri, tri + 3);
    }
    return indices;
}

// port: app/site/next/js/CnrSARj_.js (beautified 5272-5350, 5848-5881) @f74986c
std::vector<Mesh> Rig::weapon(const std::filesystem::path& file) const
{
    return weapon(assets::read_pack(file), "mesh");
}

std::vector<Mesh> Rig::weapon(const assets::Pack& pack, const std::string& stem) const
{
    const auto description = parse(blob(pack, stem + ".json").bytes);
    const auto& attach = description.at("attach");
    const auto q = attach.at("q").get<std::array<float, 4>>();
    const auto t = attach.at("t").get<std::array<float, 3>>();
    const glm::quat rotation{q[3], q[0], q[1], q[2]};
    const glm::vec3 translation{t[0], t[1], t[2]};
    const bool bundled = !description.contains("parts");
    const auto parts = bundled ? json::array({description}) : description.at("parts");
    const Bytes bytes = bundled ? Bytes(model_bytes_) : Bytes(blob(pack, stem + ".bin").bytes);
    const auto pos_scale = description.value("posScale", 10.f);
    const auto uv_max = description.value("uvMax", 1.f);
    std::vector<Mesh> meshes;
    for (const auto& desc : parts) {
        const auto count = desc.at("verts").get<unsigned>();
        const auto tris = desc.at("tris").get<unsigned>();
        require(count <= 65536 && tris <= bytes.size() / 6 && count && tris,
                "Invalid agent weapon mesh size");
        const auto field = [&](const char* name, unsigned length) {
            return bundled ? part(bytes, desc.at(name))
                           : range(bytes, desc.at(name).get<unsigned>(), length);
        };
        const auto pos = field("pos", count * 6), nrm = field("nrm", count * 6);
        const auto uv = field("uv", count * 4), idx = field("idx", tris * 6);
        auto& mesh = meshes.emplace_back();
        for (unsigned i = 0; i < count; ++i) {
            const auto p = rotation * vector<std::int16_t, 3>(pos, i, pos_scale) + translation;
            const auto n = rotation * vector<std::int16_t, 3>(nrm, i, 32767);
            mesh.vertices.push_back({p, n, vector<std::uint16_t, 2>(uv, i, 65535) * uv_max,
                                     {std::uint8_t(weapon_bone_), 0, 0, 0}, {1, 0, 0, 0}});
        }
        for (unsigned i = 0; i < tris * 3; i += 3) {
            for (const unsigned corner : {0, 2, 1}) {
                const auto index = read<std::uint16_t>(idx, i + corner);
                require(index < count, "Invalid agent weapon index");
                mesh.indices.push_back(index);
            }
        }
        const auto name = bundled ? "albedo" :
            desc.at("texture").is_string() ? desc.at("texture").get<std::string>() : "";
        mesh.albedo = image(pack, name, name.empty() ? std::array{11u, 16u, 22u}
                                                     : std::array{30u, 30u, 30u}, true);
        mesh.orm = image(pack, stem == "mesh" ? "orm" : stem + "-orm", {255, 255, 0}, false);
        mesh.alpha_cutoff = desc.value("alphaCutoff", 0.f);
        mesh.double_sided = desc.value("doubleSided", false);
        mesh.mask = image(pack, "mask", {0, 0, 0}, false);
    }
    return meshes;
}

// port: app/site/next/js/CnrSARj_.js (beautified 5272-5350, 5848-5881) @f74986c
std::optional<glm::vec3> weapon_muzzle(std::span<const Mesh> parts)
{
    glm::vec3 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
    for (const auto& part : parts) {
        for (const auto& vertex : part.vertices) {
            low = glm::min(low, vertex.position);
            high = glm::max(high, vertex.position);
        }
    }
    const auto size = high - low;
    if (!(size.x >= 0) || std::max({size.x, size.y, size.z}) <= 0) {
        return std::nullopt;
    }
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const bool far_high = std::abs(high[axis]) >= std::abs(low[axis]);
    const float tip = far_high ? high[axis] : low[axis];
    const float slab = size[axis] * .04f;
    glm::vec3 sum{};
    unsigned count = 0;
    for (const auto& part : parts) {
        for (const auto& vertex : part.vertices) {
            if (std::abs(vertex.position[axis] - tip) <= slab) {
                sum += vertex.position;
                ++count;
            }
        }
    }
    if (!count) {
        return std::nullopt;
    }
    auto muzzle = sum / float(count);
    muzzle[axis] = tip;
    return muzzle;
}

// port: app/site/next/js/CnrSARj_.js (beautified 4539-4579) @f74986c
Pose Rig::sample(const Clip& clip, double seconds) const
{
    auto pose = bind_;
    pose.ground = clip.ground;
    for (unsigned i = 0; i < animated_.size(); ++i) {
        pose.joints[animated_[i]] = (*clip.base)[i];
    }
    if (clip.track && clip.frames > 1 && clip.duration > 0) {
        const double frame = (seconds / clip.duration - std::floor(seconds / clip.duration))
                             * clip.frames;
        const auto index = static_cast<unsigned>(frame) % clip.frames;
        const auto next = (index + 1) % clip.frames;
        const auto fraction = static_cast<float>(frame - std::floor(frame));
        const auto& moving = clip.track->moving;
        const auto& samples = clip.track->frames;
        for (unsigned i = 0; i < moving.size(); ++i) {
            const auto& a = samples[index * moving.size() + i];
            const auto& b = samples[next * moving.size() + i];
            pose.joints[animated_[moving[i]]] = {glm::mix(a.translation, b.translation, fraction),
                                                nlerp(a.rotation, b.rotation, fraction)};
        }
    }
    return pose;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 7372-7380) @f74986c
std::string Rig::clip(std::string_view base, bool armed, bool ads) const
{
    std::string name(base);
    if (!clips_.contains(name)) {
        name = "stand";
    }
    if (armed && ads && clips_.contains(name + ":vandal:ads")) {
        return name + ":vandal:ads";
    }
    if (armed && clips_.contains(name + ":vandal")) {
        return name + ":vandal";
    }
    return name;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 48529-48543) @f74986c
// port: app/site/next/js/CnrSARj_.js (beautified 9683-9716) @f74986c
Pose Rig::pose(std::string_view name, double seconds, float crouch) const
{
    const auto found = clips_.find(name);
    require(found != clips_.end(), "Unknown agent clip");
    const auto& standing = found->second;
    if (crouch <= 0) {
        return sample(standing, seconds);
    }
    const auto end = name.find(':');
    const auto motion = name.substr(0, end);
    std::string crouching;
    if (motion == "jump" || motion == "crouchJump") {
        crouching = "crouchJump";
    } else if (motion == "fall" || motion == "crouchFall") {
        crouching = "crouchFall";
    } else if (motion == "land") {
        crouching = "land";
    } else if (motion == "stand" || motion == "crouch") {
        crouching = "crouch";
    } else {
        crouching = "crouchWalk";
        if (motion.ends_with('E') || motion.ends_with('W') || motion.ends_with('S')) {
            crouching += motion.back();
        }
    }
    const auto key = clip(crouching, end != name.npos, name.ends_with(":ads"));
    auto low = sample(clips_.at(key), seconds);
    return crouch >= 1 ? low : blend(sample(standing, seconds), low, crouch);
}

Pose Rig::with_joints(std::span<const unsigned> bones, std::span<const glm::vec3> t,
                      std::span<const glm::quat> q, float ground) const
{
    auto pose = bind_;
    pose.ground = ground;
    for (std::size_t i = 0; i < bones.size() && i < t.size() && i < q.size(); ++i) {
        if (bones[i] < parents_.size()) pose.joints[bones[i]] = {t[i], q[i]};
    }
    return pose;
}

Pose Rig::blend(const Pose& from, Pose to, float amount) const
{
    for (const auto bone : animated_) {
        const auto& a = from.joints[bone];
        auto& b = to.joints[bone];
        b = {glm::mix(a.translation, b.translation, amount), nlerp(a.rotation, b.rotation, amount)};
    }
    to.ground = std::lerp(from.ground, to.ground, amount);
    return to;
}

void Rig::map_from(const Rig& shared)
{
    shared_bones_.clear();
    for (unsigned i = 0; i < names_.size(); ++i) {
        const auto it = std::ranges::find(shared.names_, names_[i]);
        if (it != shared.names_.end()) {
            const auto src = static_cast<unsigned>(it - shared.names_.begin());
            const auto a = parents_[i], b = shared.parents_[src];
            // Same-named accessories can live under different parents on different agents.
            if ((a < 0 && b < 0) || (a >= 0 && b >= 0 && names_[a] == shared.names_[b]))
                shared_bones_.emplace_back(i, src);
        }
    }
}

Pose Rig::remap(const Pose& shared, bool weapon_pose) const
{
    Pose result = bind_;
    result.ground = shared.ground;
    // Both rigs use the UE 3P frame. Keep the local bind for all unmapped attachments.
    for (const auto& [dst, src] : shared_bones_) result.joints[dst] = shared.joints[src];
    for (const auto& [i, delta] : corrections_) {
        if (weapon_pose) {
            // TP clips already position the socket in the animated palm. Applying the
            // character's rest offset here a second time slides the grip out of the hand.
            if (names_[i] == "R_WeaponPoint" || names_[i] == "L_WeaponPoint") continue;
            if (names_[i] == "R_Shoulder" || names_[i] == "L_Shoulder") {
                const auto hand = std::ranges::find(names_, names_[i][0] == 'R' ? "R_Hand" : "L_Hand");
                if (hand != names_.end()) {
                    const auto h = static_cast<unsigned>(hand - names_.begin());
                    const int elbow = parents_[h];
                    if (elbow >= 0 && parents_[elbow] == int(i)) {
                        // Keep the wider shoulder, taper its displacement to zero at the wrist.
                        // The offset is in clavicle space, so convert each half to its parent frame.
                        auto& joints = result.joints;
                        const auto half = glm::inverse(joints[i].rotation) * (.5f * delta.translation);
                        joints[i].translation += delta.translation;
                        joints[elbow].translation -= half;
                        joints[h].translation -= glm::inverse(joints[elbow].rotation) * half;
                        continue;
                    }
                }
            }
        }
        result.joints[i].translation += delta.translation;
        result.joints[i].rotation = delta.rotation * result.joints[i].rotation;
    }
    return result;
}

void Rig::face(Pose& pose, std::string_view action, double time, bool loop) const
{
    auto it = faces_.find(action);
    if (it == faces_.end()) it = faces_.find("idle");
    if (it != faces_.end()) overlay(pose, it->second, time, Layer::face, loop);
}

bool Rig::accepts(Layer layer, unsigned i) const
{
    // Splitter parents both Pelvis and Spine1. Only locomotion may move that shared anchor;
    // a lower/upper ability or additive upper pose must not move the other branch.
    if (layer == Layer::locomotion) return lower_body_[i] || names_[i] == "Splitter";
    if (layer == Layer::lower) return lower_body_[i];
    if (layer == Layer::upper) return !lower_body_[i] && names_[i] != "Root" &&
        names_[i] != "Skeleton" && names_[i] != "Splitter";
    return true;
}

void Rig::local_additive(Pose& pose, std::string_view name, std::string_view reference,
                         double time, Layer layer, float weight) const
{
    const auto it = clips_.find(name), ref = clips_.find(reference);
    if (it == clips_.end() || ref == clips_.end() || !it->second.track || !ref->second.track ||
        !std::isfinite(time) || time < 0 || !std::isfinite(weight) || weight <= 0 ||
        time > it->second.duration) return;
    weight = std::min(weight, 1.f);
    auto base = bind_, sample = bind_;
    overlay(base, reference, 0., layer);
    // Missing channels are neutral, not a request to return to the bind pose.
    sample = base;
    overlay(sample, name, time, layer);
    for (auto k : it->second.track->moving) {
        const auto i = animated_[k];
        if (!accepts(layer, i)) continue;
        const auto& a = base.joints[i];
        const auto& b = sample.joints[i];
        auto& dst = pose.joints[i];
        dst.translation += weight * (b.translation - a.translation);
        const auto delta = b.rotation * glm::inverse(a.rotation);
        dst.rotation = glm::normalize(nlerp(glm::quat(1, 0, 0, 0), delta, weight) * dst.rotation);
    }
}

void Rig::melee_navigation(Pose& pose, std::string_view name, double phase) const
{
    const auto it = clips_.find(name);
    if (it == clips_.end() || !std::isfinite(phase)) return;
    // The exported frames already contain the authored grip. For example, stock
    // RunN/WalkN reference Tactical_IdlePose, not the ordinary TP_Idle beneath
    // this layer. Subtracting that reference and adding the ordinary idle flips
    // the weapon. Use the actual target; the renderer still smooths transitions.
    overlay(pose, name, std::clamp(phase, 0., 1.) * it->second.duration, Layer::upper);
}

std::string Rig::melee_body_clip(std::string_view style, std::string_view suffix) const
{
    const auto stock = "TP_" + std::string(suffix);
    if (style.empty()) return stock;
    const auto prefix = "TP_" + std::string(style) + "_";
    const auto idle = has_clip(prefix + "Idle") ? prefix + "Idle" : prefix + "idle";
    if (!has_clip(idle)) return stock; // Unknown/unavailable grip: consistent stock fallback.
    if (suffix == "Idle" || suffix == "idle") return idle;
    if (suffix == "CrouchIdle" || suffix == "crouch") {
        if (has_clip(prefix + "CrouchIdle")) return prefix + "CrouchIdle";
        if (has_clip(prefix + "crouch")) return prefix + "crouch";
        return idle;
    }
    const auto exact = prefix + std::string(suffix);
    if (has_clip(exact)) return exact;
    if (suffix == "EquipFast" && has_clip(prefix + "equip")) return prefix + "equip";
    if (suffix.starts_with("Attack") && has_clip(prefix + "Attack01")) return prefix + "Attack01";
    // The exported staff family has two attacks, but no authored alternate.
    // Keep its grip instead of momentarily borrowing the ordinary knife's heavy pose.
    if (style == "Aggressive_Staff" && suffix == "Alt_Attack" && has_clip(prefix + "Attack02"))
        return prefix + "Attack02";
    return stock;
}

double Rig::melee_action_span(std::string_view suffix, std::string_view clip) const
{
    // The staff's Attack02 is a visual proxy for its absent alternate, not a new
    // gameplay action. Keep the former representation span and sample it normalized.
    if (suffix == "Alt_Attack" && clip == "TP_Aggressive_Staff_Attack02" && has_clip("TP_Alt_Attack"))
        return duration("TP_Alt_Attack");
    return duration(clip);
}

std::string Rig::melee_navigation_clip(std::string_view style, std::string_view suffix, bool crouched) const
{
    const auto stock = "TP_" + std::string(suffix);
    if (style.empty()) return stock;
    const auto prefix = "TP_" + std::string(style) + "_";
    const auto exact = prefix + std::string(suffix);
    if (has_clip(exact)) return exact;
    // Aggressive's backward run has an authored sprint sample but no RunS.
    // Its stride is normalized by the caller, so keep the same grip family.
    if (suffix.starts_with("Run")) {
        const auto sprint = prefix + "Sprint" + std::string(suffix.substr(3));
        if (has_clip(sprint)) return sprint;
    }
    // Do not replace an explicitly available foreign idle grip using stock
    // absolute movement. The legs may still move while this upper pose is held.
    // Stock standing navigation is authored on the Tactical_IdlePose reference.
    // Other named grips without a matching clip retain their own resolved stance.
    if (style == "Tactical" && !crouched) return stock;
    if (has_clip(prefix + "Idle") || has_clip(prefix + "idle")) return {};
    return stock;
}

void Rig::overlay(Pose& pose, std::string_view name, double time, Layer layer, bool loop) const
{
    const auto found = clips_.find(name);
    if (found == clips_.end() || !(time >= 0) || !std::isfinite(time)) return;
    const auto& clip = found->second;
    if (!clip.track || !clip.frames || (!loop && time > clip.duration)) return;
    if (layer == Layer::weapon_fire) {
        if (fire_mode_.empty()) return overlay(pose, name, time, Layer::upper);
        // ActorX exports absolute samples even for UE additive sequences. Reconstruct the
        // delta against RefPoseSeq so firing never swaps out the current crouch or ADS grip.
        auto reference = pose, fired = pose;
        overlay(reference, has_clip("TP_reference") ? "TP_reference" : "TP_idle", 0., Layer::upper);
        overlay(fired, name, time, Layer::upper);
        const bool mesh = fire_mode_ == "AAT_RotationOffsetMeshSpace";
        const glm::quat identity(1, 0, 0, 0);
        std::array<glm::quat, max_bones> current, result;
        for (unsigned i = 0; i < equipment_start_; ++i) {
            const int parent = mesh ? parents_[i] : -1;
            auto& base = reference.joints[i];
            auto& shot = fired.joints[i];
            auto& joint = pose.joints[i];
            if (parent >= 0) {
                base.rotation = reference.joints[parent].rotation * base.rotation;
                shot.rotation = fired.joints[parent].rotation * shot.rotation;
            }
            current[i] = (parent >= 0 ? current[parent] : identity) * joint.rotation;
            result[i] = glm::normalize(shot.rotation * glm::inverse(base.rotation) * current[i]);
            joint.rotation = parent >= 0 ? glm::inverse(result[parent]) * result[i] : result[i];
            joint.translation += shot.translation - base.translation;
        }
        return;
    }
    if (layer == Layer::reaction) {
        const bool leg = name.starts_with("TP_Core_HitReact_Leg_");
        const bool head = name.starts_with("TP_Core_HitReact_Head_");
        const auto reference = leg ? "TP_Core_IdlePose" : "TP_Core_IdlePose_UB";
        if (!has_clip(reference)) return;
        auto base = bind_;
        overlay(base, reference, 0., Layer::full);
        auto react = base;
        overlay(react, name, time, Layer::full);
        // Apply mesh-space rotation, local-space translation. Preserve joints outside
        // the region in local space, including IK, hands, props and cloth descendants.
        std::array<glm::quat, max_bones> rest, sampled, before, after;
        const glm::quat identity(1, 0, 0, 0);
        for (std::size_t i = 0; i < parents_.size(); ++i) {
            const auto p = parents_[i];
            const auto& n = names_[i];
            auto& dst = pose.joints[i];
            rest[i] = (p < 0 ? identity : rest[p]) * base.joints[i].rotation;
            sampled[i] = (p < 0 ? identity : sampled[p]) * react.joints[i].rotation;
            before[i] = (p < 0 ? identity : before[p]) * dst.rotation;
            const auto parent = p < 0 ? identity : after[p];
            const bool deform_leg = lower_body_[i] && (n == "Pelvis" || n.ends_with("_Hip") ||
                n.ends_with("_Knee") || n.ends_with("_Foot") || n.ends_with("_Toe"));
            if ((leg && deform_leg) || (!leg && (n.starts_with("Spine") || (head && (n == "Neck" || n == "Head"))))) {
                after[i] = glm::normalize(sampled[i] * glm::inverse(rest[i]) * before[i]);
                dst.rotation = glm::normalize(glm::inverse(parent) * after[i]);
                dst.translation += react.joints[i].translation - base.joints[i].translation;
            } else after[i] = parent * dst.rotation;
        }
        return;
    }
    const auto& track = *clip.track;
    const double t = clip.duration > 0 ? time / clip.duration : 0.;
    const double frame = (loop ? t - std::floor(t) : std::min(t, 1.)) * (clip.frames - 1);
    const auto a = static_cast<unsigned>(frame);
    const auto b = std::min(a + 1, clip.frames - 1);
    const auto u = static_cast<float>(frame - a);
    for (std::size_t k = 0; k < track.moving.size(); ++k) {
        const auto i = animated_[track.moving[k]];
        if (!accepts(layer, i)) continue;
        if (layer == Layer::face) {
            int p = parents_[i];
            while (p >= 0 && static_cast<unsigned>(p) != head_) p = parents_[p];
            if (p < 0 || names_[i].find("Hair") != std::string::npos) continue;
        }
        const auto& x = track.frames[a * track.moving.size() + k];
        const auto& y = track.frames[b * track.moving.size() + k];
        pose.joints[i] = {glm::mix(x.translation, y.translation, u), nlerp(x.rotation, y.rotation, u)};
    }
}

void Rig::matrices(const Pose& pose, std::span<glm::mat4> out) const
{
    require(out.size() >= parents_.size(), "Agent matrix palette too small");
    for (unsigned i = 0; i < parents_.size(); ++i) {
        const auto& joint = pose.joints[i];
        const auto transform = glm::translate(glm::mat4(1), joint.translation) *
                               glm::mat4_cast(joint.rotation);
        out[i] = parents_[i] >= 0 ? out[parents_[i]] * transform : transform;
    }
}

void Rig::equipment_matrices(const Pose& pose, std::span<glm::mat4> out,
                             std::string_view key, double phase, float weight) const
{
    // Keep the existing path exactly for old packs and all unit weight tracks.
    matrices(pose, out);
    if (!key.starts_with("GN_") || equipment_id_.empty() || !std::isfinite(phase) ||
        !std::isfinite(weight) || weight <= 0.f) return;
    const auto found = clips_.find(key);
    if (found == clips_.end() || !found->second.track || !found->second.frames ||
        found->second.track->scales.empty()) return;
    const auto& clip = found->second;
    const auto& track = *clip.track;
    const double frame = std::clamp(phase, 0., 1.) * (clip.frames - 1);
    const auto a = static_cast<unsigned>(frame);
    const auto b = std::min(a + 1, clip.frames - 1);
    const auto u = static_cast<float>(frame - a);
    std::array<glm::vec3, max_bones> scale;
    scale.fill(glm::vec3(1.f));
    for (std::size_t k = 0; k < track.moving.size(); ++k) {
        const auto i = animated_[track.moving[k]];
        const auto sample = glm::mix(track.scales[a * track.moving.size() + k],
                                     track.scales[b * track.moving.size() + k], u);
        scale[i] = glm::mix(glm::vec3(1.f), sample, std::min(weight, 1.f));
    }
    // Only the gun palette is rebuilt: local scale is composed before parent
    // transforms, so child fins inherit their authored motion and scaling.
    for (unsigned i = equipment_start_; i < parents_.size(); ++i) {
        const auto& joint = pose.joints[i];
        const auto transform = glm::translate(glm::mat4(1), joint.translation) *
                               glm::mat4_cast(joint.rotation) * glm::scale(glm::mat4(1), scale[i]);
        out[i] = parents_[i] >= 0 ? out[parents_[i]] * transform : transform;
    }
}

void Rig::plant_feet(std::span<glm::mat4> joints, float yaw_lag) const
{
    if (std::abs(yaw_lag) < 1e-4f || joints.size() < names_.size()) return;
    // stage() reflects Y, so positive local Z rotation subtracts world yaw.
    // Carry the upper body with the waist without rotating the aim or weapon socket.
    const auto spine = std::ranges::find(names_, "Spine1");
    if (spine == names_.end()) return;
    const auto rotate = glm::rotate(glm::mat4(1), yaw_lag, glm::vec3(0, 0, 1));
    const auto pivot = joints[spine - names_.begin()][3];
    const auto shift = rotate * pivot - pivot;
    for (std::size_t j = 0; j < names_.size(); ++j) {
        if (lower_body_[j]) joints[j] = rotate * joints[j];
        else joints[j][3] += shift;
    }
}

void Rig::apply_pitch(std::span<glm::mat4> joints, float pitch) const
{
    const float clamped = std::clamp(pitch, -1.35f, 1.35f);
    if (std::abs(clamped) < 1e-4f || pitch_bones_.empty()) {
        return;
    }
    for (const auto& pb : pitch_bones_) {
        if (pb.index >= joints.size()) {
            continue;
        }
        const glm::vec3 pivot(joints[pb.index][3]);
        const glm::mat4 rot = glm::rotate(glm::mat4(1), -clamped * pb.weight, glm::vec3(0, 1, 0));
        const glm::mat4 delta = glm::translate(glm::mat4(1), pivot) * rot *
                                glm::translate(glm::mat4(1), -pivot);
        for (const auto j : pb.descendants) {
            if (j < joints.size()) {
                joints[j] = delta * joints[j];
            }
        }
    }
}

void Rig::align_head(const glm::mat4& model, std::span<glm::mat4> joints,
                     std::span<const HeadCapsule> volumes) const
{
    const auto head = glm::vec3(model * joints[head_][3]);
    float nearest = std::numeric_limits<float>::infinity();
    glm::vec3 correction{};
    for (const auto& shape : volumes) {
        if (shape.radius <= 0) {
            continue;
        }
        const auto axial = std::clamp(glm::dot(head - shape.center, shape.axis),
                                      -shape.half_length, shape.half_length);
        const auto offset = head - (shape.center + axial * shape.axis);
        const auto distance = glm::length(offset);
        if (distance <= shape.radius) {
            return;
        }
        const float separation = distance - shape.radius;
        if (separation < nearest) {
            nearest = separation;
            correction = offset * (-separation / distance);
        }
    }
    if (std::isfinite(nearest) && glm::determinant(glm::mat3(model)) != 0) {
        // The sim's upper-body collision pose is stationary. Keep the authored
        // gait unless the head leaves its hit volumes, then move the upper chain.
        const glm::vec4 offset(glm::inverse(glm::mat3(model)) * correction, 0);
        for (unsigned i = 0; i < parents_.size(); ++i) {
            joints[i][3] += offset * head_correction_[i];
        }
    }
}

// port: app/site/next/js/CnrSARj_.js (beautified 5456-5460, 5817-5825, 6601-6636) @f74986c
glm::mat4 stage(glm::vec3 position, float yaw, float scale, float ground, float roll)
{
    constexpr float half_pi = std::numbers::pi_v<float> / 2;
    const float lift = .3f * scale * std::sin(std::abs(roll));
    const auto origin =
        glm::translate(glm::mat4(1), position + glm::vec3(0, -ground * scale + lift, 0));
    auto rotate = glm::rotate(origin, yaw - half_pi, {0, 1, 0});
    if (roll != 0) rotate = glm::rotate(rotate, roll, {1, 0, 0});
    return glm::scale(glm::rotate(rotate, -half_pi, {1, 0, 0}), scale * glm::vec3(.01, -.01, .01));
}

// bot-locomotion-v1
std::optional<Locomotion> Locomotion::load(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    return from_json(nlohmann::json::parse(in));
}

Locomotion Locomotion::from_json(const nlohmann::json& doc)
{
    const auto build = [](const nlohmann::json& j) {
        Part part;
        part.additive = j.value("additive", false);
        part.slots = j.at("slots").get<std::vector<unsigned>>();
        const float t_scale = j.value("tScale", 1.f);
        std::map<std::string, unsigned, std::less<>> index;
        for (const auto& [name, clip] : j.at("clips").items()) {
            Clip c;
            c.frames = clip.at("frames").get<unsigned>();
            c.length = clip.at("length").get<double>();
            if (c.frames > 0) {
                const auto t = base64(clip.at("t").get<std::string>());
                const auto q = base64(clip.at("q").get<std::string>());
                c.keys = joints(t, q);
                for (auto& key : c.keys) key.translation /= t_scale;
                require(c.frames >= 2 && c.length > 0 && c.keys.size() == std::size_t(c.frames) * part.slots.size(),
                        "Invalid bot locomotion clip");
            }
            index.emplace(name, static_cast<unsigned>(part.clips.size()));
            part.clips.push_back(std::move(c));
        }
        const auto rings = [&](const nlohmann::json& set) {
            Set out;
            std::vector<std::pair<float, Sample>> samples;
            for (const auto& s : set.at("samples")) {
                const glm::vec2 at{s.at("x").get<float>(), s.at("y").get<float>()};
                samples.push_back({glm::length(at), Sample{index.at(s.at("clip").get<std::string>()),
                                                           std::atan2(at.x, at.y), s.value("rate", 1.f)}});
            }
            std::ranges::sort(samples, {}, &std::pair<float, Sample>::first);
            // Samples within 12 % of a ring's first radius belong to it (cardinals and diagonals of one speed).
            for (const auto& [radius, sample] : samples) {
                if (out.empty() || radius > out.back().radius * 1.12f + 1.f) out.push_back({radius, {}});
                out.back().samples.push_back(sample);
            }
            for (auto& ring : out) {
                float sum = 0;
                unsigned n = 0;
                for (const auto& entry : samples) {
                    if (entry.first >= ring.radius && entry.first <= ring.radius * 1.12f + 1.f) { sum += entry.first; ++n; }
                }
                if (n) ring.radius = sum / float(n);
                std::ranges::sort(ring.samples, {}, &Sample::angle);
            }
            return out;
        };
        part.stand = rings(j.at("sets").at("stand"));
        part.crouch = rings(j.at("sets").at("crouch"));
        const auto smooth = [](const nlohmann::json& set) {
            Smoothing out;
            out.weight_speed = set.value("weightSpeed", 0.f);
            if (set.contains("smoothing")) {
                for (std::size_t a = 0; a < 2 && a < set.at("smoothing").size(); ++a) {
                    const auto& axis = set.at("smoothing")[a];
                    out.time[a] = axis.value("time", 0.f);
                    const auto type = axis.value("type", std::string("BSIT_Linear"));
                    out.type[a] = type == "BSIT_Average" ? 1 : type == "BSIT_Cubic" ? 2 : 0;
                }
            }
            return out;
        };
        part.stand_smooth = smooth(j.at("sets").at("stand"));
        part.crouch_smooth = smooth(j.at("sets").at("crouch"));
        require(!part.stand.empty() && !part.crouch.empty(), "Empty bot locomotion blendspace");
        return part;
    };
    Locomotion result;
    result.legs_ = build(doc.at("legs"));
    if (doc.contains("upper")) result.upper_ = build(doc.at("upper"));
    if (doc.contains("blend")) {
        const auto& b = doc.at("blend");
        result.blend_.enter = b.at("enter").value("time", .2f);
        result.blend_.exit = b.at("exit").value("time", .075f);
        result.blend_.reset_on_enter = b.value("resetOnEnter", true);
    }
    if (doc.contains("ub")) {
        // bot-locomotion-v4: still weapon poses (every rig slot) and the bones the upper body uses.
        const auto& ub = doc.at("ub");
        const float t_scale = ub.value("tScale", 1.f);
        const auto still = [&](const nlohmann::json& j) {
            auto keys = joints(base64(j.at("t").get<std::string>()), base64(j.at("q").get<std::string>()));
            for (auto& key : keys) key.translation /= t_scale;
            return keys;
        };
        auto& u = result.ub_;
        u.stand = still(ub.at("poses").at("stand"));
        u.crouch = still(ub.at("poses").at("crouch"));
        require(u.stand.size() == u.crouch.size() && !u.stand.empty(), "Invalid bot upper-body poses");
        const auto& b = ub.at("bones");
        const auto slot = [&](const char* name) {
            const auto v = b.at(name).get<unsigned>();
            require(v < u.stand.size(), "Invalid bot upper-body bone");
            return v;
        };
        u.spine1 = slot("Spine1");
        u.aim = slot("MasterWeaponAim");
        u.weapon = slot("MasterWeapon");
        u.right = {slot("R_Shoulder"), slot("R_Elbow"), slot("R_Hand"), slot("R_Weapon_HandTarget"), slot("R_Hand_IKpv_IUE")};
        u.left = {slot("L_Shoulder"), slot("L_Elbow"), slot("L_Hand"), slot("L_Weapon_HandOffset"), slot("L_Hand_IKpv_IUE")};
        u.loaded = true;
    }
    return result;
}

void Locomotion::add(const Set& set, glm::vec2 local, float scale, std::vector<LocomotionWeight>& out)
{
    if (scale <= 0 || set.empty()) return;
    const float radius = glm::length(local);
    const float angle = std::atan2(local.x, local.y);
    const auto ring_weights = [&](const Ring& ring, float w) {
        if (w <= 0) return;
        const auto& s = ring.samples;
        if (s.size() == 1 || ring.radius < 1.f) {
            for (const auto& sample : s) out.push_back({sample.clip, w / float(s.size()), sample.rate});
            return;
        }
        constexpr float two_pi = 6.28318530718f;
        // Neighbours on either side of the angle, wrapping around.
        std::size_t hi = 0;
        while (hi < s.size() && s[hi].angle < angle) ++hi;
        const auto& b = s[hi % s.size()];
        const auto& a = s[(hi + s.size() - 1) % s.size()];
        float span = b.angle - a.angle;
        if (span <= 0) span += two_pi;
        float from = angle - a.angle;
        if (from < 0) from += two_pi;
        const float t = span > 1e-4f ? std::clamp(from / span, 0.f, 1.f) : 0.f;
        out.push_back({a.clip, w * (1 - t), a.rate});
        out.push_back({b.clip, w * t, b.rate});
    };
    std::size_t upper = 0;
    while (upper < set.size() && set[upper].radius < radius) ++upper;
    if (upper == 0) {
        ring_weights(set.front(), scale);
    } else if (upper == set.size()) {
        ring_weights(set.back(), scale);
    } else {
        const auto& lo = set[upper - 1];
        const auto& hi = set[upper];
        const float t = std::clamp((radius - lo.radius) / std::max(1.f, hi.radius - lo.radius), 0.f, 1.f);
        ring_weights(lo, scale * (1 - t));
        ring_weights(hi, scale * t);
    }
}

std::vector<LocomotionWeight> Locomotion::weights(Layer layer, glm::vec2 local, float crouch) const
{
    const auto& p = part(layer);
    std::vector<LocomotionWeight> out;
    const float c = std::clamp(crouch, 0.f, 1.f);
    add(p.stand, local, 1 - c, out);
    add(p.crouch, local, c, out);
    std::erase_if(out, [](const LocomotionWeight& w) { return w.weight <= 1e-4f; });
    return out;
}

std::vector<LocomotionWeight> Locomotion::set_weights(Layer layer, bool crouched, glm::vec2 local) const
{
    std::vector<LocomotionWeight> out;
    set_weights(layer, crouched, local, out);
    return out;
}

void Locomotion::set_weights(Layer layer, bool crouched, glm::vec2 local, std::vector<LocomotionWeight>& out) const
{
    const auto& p = part(layer);
    out.clear();
    add(crouched ? p.crouch : p.stand, local, 1, out);
    std::erase_if(out, [](const LocomotionWeight& w) { return w.weight <= 1e-4f; });
}

glm::vec2 BlendFilter::update(double now, glm::vec2 raw, const Locomotion::Smoothing& smoothing)
{
    const float window = std::max(smoothing.time[0], smoothing.time[1]);
    if (window <= 0) {
        samples_.clear();
        return raw;
    }
    samples_.push_back({now, raw});
    std::erase_if(samples_, [&](const auto& s) { return now - s.first >= window || s.first > now; });
    if (samples_.size() > 256) samples_.erase(samples_.begin(), samples_.end() - 256);
    glm::vec2 out = raw;
    for (int a = 0; a < 2; ++a) {
        const float time = smoothing.time[a];
        if (time <= 0) continue;
        float sum = 0, total = 0;
        for (const auto& [at, value] : samples_) {
            const float step = 1 - float(now - at) / time;
            if (step <= 0) continue;
            const float c = smoothing.type[a] == 1 ? 1.f : smoothing.type[a] == 2 ? step * step * step : step;
            sum += c * value[a];
            total += c;
        }
        if (total > 0) out[a] = sum / total;
    }
    return out;
}

std::span<const LocomotionWeight> SampleWeights::update(std::span<const LocomotionWeight> target, float speed, double dt)
{
    if (speed <= 0 || current_.empty()) {
        // Instant, or the first update after a reset (hidden under the Idle -> Movement crossfade).
        current_.assign(target.begin(), target.end());
        return current_;
    }
    const float step = speed > 0 ? speed * static_cast<float>(dt) : 1e9f;
    auto& next = scratch_;
    next.clear();
    for (const auto& t : target) {
        const auto old = std::ranges::find(current_, t.clip, &LocomotionWeight::clip);
        const float from = old != current_.end() ? old->weight : 0.f;
        next.push_back({t.clip, from + std::clamp(t.weight - from, -step, step), t.rate});
    }
    for (const auto& c : current_) {
        if (std::ranges::find(target, c.clip, &LocomotionWeight::clip) != target.end()) continue;
        if (c.weight - step > 1e-4f) next.push_back({c.clip, c.weight - step, c.rate});
    }
    float total = 0;
    for (const auto& w : next) total += w.weight;
    current_.swap(next);
    if (total > 1e-6f) for (auto& w : current_) w.weight /= total;
    return current_;
}

double Locomotion::cycle_rate(Layer layer, std::span<const LocomotionWeight> weights) const
{
    const auto& p = part(layer);
    double rate = 0, total = 0;
    for (const auto& w : weights) {
        // A loop repeats its first key at the end. A two-key idle pose
        // contributes to the blend, but has no stride to advance.
        if (p.clips[w.clip].frames <= 2) continue;
        rate += w.weight * w.rate / p.clips[w.clip].length;
        total += w.weight;
    }
    return total > 0 ? rate / total : 0;
}

bool Locomotion::mix(const Part& p, std::span<const LocomotionWeight> weights, double phase,
                     std::array<glm::vec3, max_bones>& t, std::array<glm::quat, max_bones>& q) const
{
    if (weights.empty() || p.slots.empty()) return false;
    const double u = phase - std::floor(phase);
    const auto n = p.slots.size();
    if (n > max_bones || !std::isfinite(u)) return false;
    std::fill_n(t.begin(), n, glm::vec3(0));
    std::fill_n(q.begin(), n, glm::quat(0, 0, 0, 0));
    std::array<glm::quat, max_bones> ref;
    std::fill_n(ref.begin(), n, glm::quat(1, 0, 0, 0));
    float total = 0;
    bool first = true;
    for (const auto& w : weights) {
        if (w.clip >= p.clips.size() || !std::isfinite(w.weight)) return false;
        const auto& clip = p.clips[w.clip];
        total += w.weight;
        if (clip.frames == 0) {
            // Empty additive: no translation, identity rotation.
            for (std::size_t s = 0; s < n; ++s) q[s] += w.weight * (glm::dot(ref[s], glm::quat(1, 0, 0, 0)) < 0
                ? -glm::quat(1, 0, 0, 0) : glm::quat(1, 0, 0, 0));
            continue;
        }
        // The last key repeats the first: frames - 1 intervals over one cycle.
        const double frame = u * double(clip.frames - 1);
        const auto i0 = std::min(static_cast<unsigned>(frame), clip.frames - 2);
        const auto f = static_cast<float>(frame - i0);
        for (std::size_t s = 0; s < n; ++s) {
            const auto& a = clip.keys[i0 * n + s];
            const auto& b = clip.keys[(i0 + 1) * n + s];
            const auto rot = nlerp(a.rotation, b.rotation, f);
            if (first && !p.additive) ref[s] = rot;
            t[s] += w.weight * glm::mix(a.translation, b.translation, f);
            q[s] += w.weight * (glm::dot(ref[s], rot) < 0 ? -rot : rot);
        }
        first = false;
    }
    if (total <= 0) return false;
    for (std::size_t s = 0; s < n; ++s) {
        t[s] /= total;
        q[s] = glm::length(q[s]) > 1e-6f ? glm::normalize(q[s]) : glm::quat(1, 0, 0, 0);
    }
    return true;
}

void Locomotion::apply(Layer layer, Pose& pose, std::span<const unsigned> animated,
                       std::span<const LocomotionWeight> weights, double phase, float amount) const
{
    const auto& p = part(layer);
    if (amount <= 0) return;
    std::array<glm::vec3, max_bones> t;
    std::array<glm::quat, max_bones> q;
    if (!mix(p, weights, phase, t, q)) return;
    const float k = std::clamp(amount, 0.f, 1.f);
    for (std::size_t s = 0; s < p.slots.size(); ++s) {
        if (p.slots[s] >= animated.size()) continue;
        auto& joint = pose.joints[animated[p.slots[s]]];
        if (p.additive) {
            // UE local-space additive: rotation delta * base, translation base + delta; faded from identity.
            const auto delta = nlerp(glm::quat(1, 0, 0, 0), q[s], k);
            joint = {joint.translation + t[s] * k, glm::normalize(delta * joint.rotation)};
        } else {
            joint = {glm::mix(joint.translation, t[s], k), nlerp(joint.rotation, q[s], k)};
        }
    }
}

namespace {

// A component-space bone transform (the agent rigs carry no scale).
struct Space {
    glm::vec3 p{};
    glm::quat r{1, 0, 0, 0};
};

Space compose(const Space& parent, const Joint& local)
{
    return {parent.p + parent.r * local.translation, glm::normalize(parent.r * local.rotation)};
}

// Shortest rotation taking unit vector a onto unit vector b.
glm::quat between(glm::vec3 a, glm::vec3 b)
{
    const float d = glm::dot(a, b);
    if (d < -.999999f) {
        auto axis = glm::cross(glm::vec3(1, 0, 0), a);
        if (glm::dot(axis, axis) < 1e-8f) axis = glm::cross(glm::vec3(0, 1, 0), a);
        return glm::angleAxis(3.14159265f, glm::normalize(axis));
    }
    const auto c = glm::cross(a, b);
    return glm::normalize(glm::quat(1 + d, c.x, c.y, c.z));
}

} // namespace

std::vector<MotionFeature> Locomotion::build_motion_features(const Rig& rig) const
{
    std::vector<MotionFeature> features;
    const auto names = rig.names();
    const auto animated = rig.animated();
    const auto parents = rig.parents();
    if (legs_.clips.empty() || legs_.slots.empty() || names.empty()) return {};
    const auto find_bone = [&](std::string_view target) -> int {
        const auto it = std::ranges::find(names, target);
        return it != names.end() ? static_cast<int>(it - names.begin()) : -1;
    };
    const int foot_l = find_bone("L_Foot");
    const int foot_r = find_bone("R_Foot");
    if (foot_l < 0 || foot_r < 0) return {};

    const auto sample_feet = [&](const Clip& clip, unsigned frame_idx, glm::vec2& fl, glm::vec2& fr) {
        Pose pose = rig.rest();
        const auto n = legs_.slots.size();
        for (std::size_t s = 0; s < n; ++s) {
            if (legs_.slots[s] < animated.size()) {
                pose.joints[animated[legs_.slots[s]]] = clip.keys[frame_idx * n + s];
            }
        }
        std::array<Space, max_bones> cs{};
        for (std::size_t i = 0; i < parents.size() && i < max_bones; ++i) {
            cs[i] = compose(parents[i] >= 0 ? cs[parents[i]] : Space{}, pose.joints[i]);
        }
        // Actor horizontal plane in UE 3P space is XY (cm); forward is +X, right is -Y.
        fl = {cs[foot_l].p.x, cs[foot_l].p.y};
        fr = {cs[foot_r].p.x, cs[foot_r].p.y};
    };

    const auto add_set = [&](const Set& set, float crouch) {
        for (const auto& ring : set) {
            for (const auto& s : ring.samples) {
                if (s.clip >= legs_.clips.size()) continue;
                const auto& clip = legs_.clips[s.clip];
                if (clip.frames < 2 || !(clip.length > 0.0) || !(s.rate > 0.f) || !std::isfinite(s.rate)) continue;
                const glm::vec2 local_vel{ring.radius * std::sin(s.angle), ring.radius * std::cos(s.angle)};
                const float dt_frame = static_cast<float>(clip.length / (double(clip.frames - 1) * s.rate));
                const unsigned step = std::max(1u, clip.frames / 12u);
                for (unsigned f = 0; f < clip.frames - 1; f += step) {
                    glm::vec2 fl{}, fr{}, fl_prev{}, fr_prev{};
                    sample_feet(clip, f, fl, fr);
                    const unsigned fp = f > 0 ? f - 1 : clip.frames - 2;
                    sample_feet(clip, fp, fl_prev, fr_prev);
                    MotionFeature feat{};
                    feat.foot_l = fl;
                    feat.foot_r = fr;
                    feat.foot_l_vel = dt_frame > 1e-4f ? (fl - fl_prev) / dt_frame : glm::vec2{};
                    feat.foot_r_vel = dt_frame > 1e-4f ? (fr - fr_prev) / dt_frame : glm::vec2{};
                    feat.pelvis_vel = local_vel;
                    feat.traj_02 = local_vel * 0.2f;
                    feat.traj_04 = local_vel * 0.4f;
                    feat.crouch = crouch;
                    feat.clip = s.clip;
                    feat.phase = float(f) / float(clip.frames - 1);
                    features.push_back(feat);
                }
            }
        }
    };
    add_set(legs_.stand, 0.f);
    add_set(legs_.crouch, 1.f);
    return features;
}

void Locomotion::upper_body(Pose& pose, std::span<const int> parents, std::span<const unsigned> animated,
                            std::span<const LocomotionWeight> sway, double phase, float crouch, float amount,
                            bool hand_ik) const
{
    const auto& u = ub_;
    const float k = std::clamp(amount, 0.f, 1.f);
    const auto n = std::min<std::size_t>(parents.size(), max_bones);
    if (!u.loaded || k <= 0 || animated.size() < u.stand.size()) return;
    const auto bone = [&](unsigned slot) { return animated[slot]; };

    // IdlePoseUB / CrouchPoseUB (TwoWayBlend_4 by crouch), local space.
    Pose still = pose;
    const float c = std::clamp(crouch, 0.f, 1.f);
    for (std::size_t s = 0; s < u.stand.size(); ++s) {
        const auto& a = u.stand[s];
        const auto& b = u.crouch[s];
        still.joints[animated[s]] = c <= 0 ? a : c >= 1 ? b
            : Joint{glm::mix(a.translation, b.translation, c), nlerp(a.rotation, b.rotation, c)};
    }
    // ApplyAdditive_6: still pose + NavAdd sway (only Splitter and MasterWeaponAim survive the graph).
    Pose added = still;
    std::array<glm::vec3, max_bones> dt;
    std::array<glm::quat, max_bones> dq;
    if (mix(upper_, sway, phase, dt, dq)) {
        for (std::size_t s = 0; s < upper_.slots.size(); ++s) {
            if (upper_.slots[s] >= animated.size()) continue;
            auto& j = added.joints[animated[upper_.slots[s]]];
            j = {j.translation + dt[s], glm::normalize(dq[s] * j.rotation)};
        }
    }

    // 1: still pose (Spine1 and MasterWeapon subtrees), 2: swaying MasterWeaponAim.
    const auto spine1 = bone(u.spine1), aim = bone(u.aim), weapon = bone(u.weapon);
    std::array<std::uint8_t, max_bones> kind{};
    for (std::size_t i = 0; i < n; ++i) {
        if (i == aim) { kind[i] = 2; continue; }
        for (int b = static_cast<int>(i); b >= 0; b = parents[b]) {
            if (static_cast<unsigned>(b) == spine1 || static_cast<unsigned>(b) == weapon) { kind[i] = 1; break; }
        }
    }
    // LayeredBoneBlend_8/9/10 with mesh-space rotation: those bones keep the source pose's component-space
    // rotation under the legs' Splitter, with the source's local translation.
    std::array<Space, max_bones> cs_still, cs_added, cs{};
    Pose out = pose;
    for (std::size_t i = 0; i < n; ++i) {
        const int parent = parents[i];
        const Space base{};
        cs_still[i] = compose(parent >= 0 ? cs_still[parent] : base, still.joints[i]);
        cs_added[i] = compose(parent >= 0 ? cs_added[parent] : base, added.joints[i]);
        const Space& up = parent >= 0 ? cs[parent] : base;
        if (kind[i] == 1) {
            out.joints[i] = {still.joints[i].translation, glm::normalize(glm::inverse(up.r) * cs_still[i].r)};
        } else if (kind[i] == 2) {
            out.joints[i] = {added.joints[i].translation, glm::normalize(glm::inverse(up.r) * cs_added[i].r)};
        }
        cs[i] = compose(up, out.joints[i]);
    }

    // TwoBoneIK_3 / _2: stretch from 98 % up to 110 %, joint toward the IKpv bone, hand rotation from the target.
    // The game moves L_Weapon_HandOffset at runtime from the gun's grip data (13 cm and 76 degrees off the hand in
    // the still pose), so each hand's target is where it sits on MasterWeapon in the still pose (bot-hold-v5).
    const auto arm = [&](const UpperBody::Arm& a) {
        const auto sh = bone(a.shoulder), el = bone(a.elbow), hand = bone(a.hand);
        const auto pole = bone(a.pole);
        const auto inv_still = glm::inverse(cs_still[weapon].r);
        const Space grip{inv_still * (cs_still[hand].p - cs_still[weapon].p), glm::normalize(inv_still * cs_still[hand].r)};
        const Space goal{cs[weapon].p + cs[weapon].r * grip.p, glm::normalize(cs[weapon].r * grip.r)};
        if (parents[el] != static_cast<int>(sh) || parents[hand] != static_cast<int>(el)) return;
        const auto root = cs[sh].p;
        const auto joint = cs[el].p;
        const auto end = cs[hand].p;
        float upper = glm::length(joint - root), lower = glm::length(end - joint);
        float max_len = upper + lower;
        const auto to = goal.p - root;
        const float desired = glm::length(to);
        if (desired < 1e-4f || max_len < 1e-4f) return;
        const auto dir = to / desired;
        constexpr float start = .98f, max_scale = 1.1f;
        const float stretch = (max_scale - 1) * std::clamp((desired / max_len - start) / (max_scale - start), 0.f, 1.f);
        upper *= 1 + stretch;
        lower *= 1 + stretch;
        max_len *= 1 + stretch;
        glm::vec3 new_joint, new_end;
        if (desired >= max_len) {
            new_joint = root + upper * dir;
            new_end = root + max_len * dir;
        } else {
            auto bend = cs[pole].p - root;
            bend -= glm::dot(bend, dir) * dir;
            if (glm::dot(bend, bend) < 1e-8f) {
                bend = (joint - root) - glm::dot(joint - root, dir) * dir;
            }
            if (glm::dot(bend, bend) < 1e-8f) return;
            bend = glm::normalize(bend);
            const float cos_angle = (upper * upper + desired * desired - lower * lower) / (2 * upper * desired);
            const float angle = std::acos(std::clamp(cos_angle, -1.f, 1.f));
            const float line = upper * std::sin(angle);
            const float along = std::sqrt(std::max(0.f, upper * upper - line * line)) * (cos_angle < 0 ? -1.f : 1.f);
            new_joint = root + along * dir + line * bend;
            new_end = goal.p;
        }
        const Space shoulder{root, glm::normalize(between(glm::normalize(joint - root), glm::normalize(new_joint - root)) * cs[sh].r)};
        const auto rotated_elbow = glm::normalize(between(glm::normalize(joint - root), glm::normalize(new_joint - root)) * cs[el].r);
        const auto old_lower = glm::normalize(between(glm::normalize(joint - root), glm::normalize(new_joint - root)) * (end - joint));
        const Space elbow{new_joint, glm::normalize(between(old_lower, glm::normalize(new_end - new_joint)) * rotated_elbow)};
        const Space wrist{new_end, goal.r};
        const int above = parents[sh];
        const Space& up = above >= 0 ? cs[above] : Space{};
        const auto local = [](const Space& parent, const Space& child) {
            const auto inv = glm::inverse(parent.r);
            return Joint{inv * (child.p - parent.p), glm::normalize(inv * child.r)};
        };
        out.joints[sh] = local(up, shoulder);
        out.joints[el] = local(shoulder, elbow);
        out.joints[hand] = local(elbow, wrist);
    };
    if (hand_ik) {
        arm(u.right);
        arm(u.left);
    }

    for (std::size_t i = 0; i < n; ++i) {
        auto& j = pose.joints[i];
        j = {glm::mix(j.translation, out.joints[i].translation, k), nlerp(j.rotation, out.joints[i].rotation, k)};
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8172-8195) @f74986c
std::string_view motion(std::string_view base, bool moving, bool running, std::string_view dir)
{
    constexpr std::string_view gaits[3][4] = {
        {"walk", "walkE", "walkW", "walkS"},
        {"run", "runE", "runW", "runS"},
        {"crouchWalk", "crouchWalkE", "crouchWalkW", "crouchWalkS"},
    };
    if (moving) {
        if (base == "stand") {
            base = running ? "run" : "walk";
        } else if (base == "crouch") {
            base = "crouchWalk";
        }
        const unsigned index = dir == "right" ? 1 : dir == "left" ? 2 : dir == "back" ? 3 : 0;
        for (const auto& gait : gaits) {
            if (base == gait[0]) {
                return gait[index];
            }
        }
    }
    return base;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 7033-7046) @f74986c
std::string_view direction(glm::vec2 velocity, float yaw, std::string_view prior)
{
    const auto unit = glm::normalize(velocity);
    const float fwd = glm::dot(unit, glm::vec2(std::sin(yaw), std::cos(yaw)));
    const float right = glm::dot(unit, glm::vec2(-std::cos(yaw), std::sin(yaw)));
    const std::pair<std::string_view, float> components[] = {
        {"forward", fwd}, {"right", right}, {"left", -right}, {"back", -fwd}};
    auto closest = components[0];
    for (const auto& value : components) {
        if (value.first == prior && value.second > .573576436351046f) {
            return prior;
        }
        if (value.second > closest.second) {
            closest = value;
        }
    }
    return closest.first;
}

std::string advance_gait(GaitState& state, glm::vec3 position, glm::vec3 velocity,
    bool has_velocity, bool grounded, float yaw, float crouch,
    std::string_view base_motion, std::string_view weapon, bool ads,
    bool snapshot_gait, std::uint64_t born, unsigned actor_id, double seconds,
    const Rig& rig)
{
    const double dt = seconds - state.at;
    const bool use_snapshot = snapshot_gait && has_velocity;
    float speed = 0;
    if (state.born != born || dt < 0 || dt > .25) {
        state = GaitState{};
        state.born = born;
        state.clock = seconds + actor_id * .37;
        state.was_grounded = grounded;
        if (use_snapshot) {
            const glm::vec2 horiz_vel(velocity.x, velocity.z);
            speed = glm::length(horiz_vel);
            if (speed < 20.f) state.velocity = horiz_vel;
            if (speed < 20.f) {
                state.moving = speed > .2f;
                state.running = speed >= 4.4f;
                state.move_direction = state.moving
                    ? direction(horiz_vel, yaw, state.move_direction) : "forward";
            }
            state.last_vertical_velocity = velocity.y;
        }
    } else if (dt > 0) {
        glm::vec2 horiz_vel{};
        float vertical_vel = 0;
        if (use_snapshot) {
            horiz_vel = {velocity.x, velocity.z};
            vertical_vel = velocity.y;
        } else {
            const auto delta = position - state.position;
            horiz_vel = glm::vec2(delta.x, delta.z) / float(dt);
            vertical_vel = delta.y / float(dt);
        }
        speed = glm::length(horiz_vel);
        if (speed < 20.f) state.velocity = horiz_vel;
        if (speed < 20.f) {
            state.moving = speed > .2f;
            state.running = speed >= (state.running ? 3.8f : 4.4f);
            state.move_direction = state.moving
                ? direction(horiz_vel, yaw, state.move_direction) : "forward";
        }
        if (use_snapshot) {
            if (!grounded) {
                state.land_until = -1;
            } else if (!state.was_grounded && state.last_vertical_velocity < -1.5f) {
                state.land_until = seconds + .18;
            }
            state.was_grounded = grounded;
            state.last_vertical_velocity = vertical_vel;
        }
        const auto gait = motion(base_motion, state.moving, state.running, state.move_direction);
        double natural_speed = 0;
        if (!use_snapshot || grounded) {
            if (crouch >= .5f && state.moving) {
                natural_speed = 1.62;
            } else {
                natural_speed = gait.starts_with("crouchWalk") ? 1.62
                    : gait.starts_with("walk") ? 2.97 : gait.starts_with("run") ? 5.4 : 0;
            }
        }
        const double want = natural_speed > 0 && speed < 20.f
            ? std::clamp(speed / natural_speed, .1, 1.5) : 1;
        state.rate += (want - state.rate) * std::min(1., dt * 60);
        state.clock += dt * state.rate;
    }
    state.position = position;
    state.at = seconds;
    std::string_view base;
    if (use_snapshot && !grounded) {
        base = velocity.y > .25f
            ? (crouch >= .5f ? "crouchJump" : "jump")
            : (crouch >= .5f ? "crouchFall" : "fall");
    } else if (use_snapshot && seconds < state.land_until && speed < 3.5f) {
        base = "land";
    } else {
        base = motion(base_motion, state.moving, state.running, state.move_direction);
    }
    return rig.clip(base, !weapon.empty() && weapon != "melee", ads);
}

namespace {

std::string_view base_weapon(std::string_view id)
{
    for (const auto weapon : stock_guns) {
        if (!id.empty() && id.find(weapon) != id.npos) {
            return weapon;
        }
    }
    return {};
}

} // namespace

std::string_view resolve_weapon_pack(const std::set<std::string, std::less<>>& available,
                                     std::string_view weapon,
                                     std::string_view stock_weapon)
{
    if (available.empty()) {
        return {};
    }
    if (weapon.empty() && stock_weapon.empty()) {
        return {};
    }
    if (!weapon.empty() && available.contains(weapon)) {
        return weapon;
    }
    if (!stock_weapon.empty() && available.contains(stock_weapon)) {
        return stock_weapon;
    }
    if (const auto base = base_weapon(weapon); !base.empty() && available.contains(base)) {
        return base;
    }
    if (available.contains("vandal")) {
        return "vandal";
    }
    if (available.contains("classic")) {
        return "classic";
    }
    return *available.begin();
}

std::string_view resolve_skin_pack(const std::set<std::string, std::less<>>& available,
                                   std::string_view skin, std::string_view weapon,
                                   std::string_view stock_weapon)
{
    if (!skin.empty() && available.contains(skin)) {
        const auto skin_base = base_weapon(skin);
        const auto slot = !stock_weapon.empty() ? stock_weapon : weapon;
        const auto slot_base = base_weapon(slot);
        if ((!skin_base.empty() && skin_base == slot_base) || (slot == "melee" && skin == weapon)) {
            return skin;
        }
    }
    return resolve_weapon_pack(available, weapon, stock_weapon);
}

}
