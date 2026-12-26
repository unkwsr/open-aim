#include "sources.hpp"
#include "map_ao.hpp"

#include "av/assets/map_visual.hpp"
#include <cstring>
#include <string_view>
#include "av/core/json.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/sight.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace av::import {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using assets::ImageUsage;

fs::path environment(const char* narrow, const wchar_t* wide)
{
#ifdef _WIN32
    (void)narrow;
    wchar_t* data{};
    std::size_t size{};
    if (_wdupenv_s(&data, &size, wide) != 0) {
        return {};
    }
    const std::unique_ptr<wchar_t, decltype(&std::free)> owned(data, &std::free);
    return owned ? fs::path(owned.get()) : fs::path{};
#else
    (void)wide;
    const auto* value = std::getenv(narrow);
    return value ? fs::path(value) : fs::path{};
#endif
}

bool is_image(const std::string& name)
{
    return name.ends_with(".png") || name.ends_with(".webp") || name.ends_with(".avif") ||
           name.ends_with(".jpg") || name.ends_with(".jpeg") || name.ends_with(".ktx2");
}

ImageUsage usage_for(const std::string& name)
{
    const auto stem = fs::path(name).stem().string();
    if (stem.ends_with("normal")) {
        return ImageUsage::normal;
    }
    if (stem.ends_with("-ao") || stem.ends_with("-roughness") || stem.ends_with("-metallic")) {
        return ImageUsage::red;
    }
    if (stem.ends_with("-orm") || stem.ends_with("-mask")) {
        return ImageUsage::linear;
    }
    return ImageUsage::color;
}

void find_references(const json& data, std::set<std::string>& refs)
{
    if (data.is_string()) {
        const auto& name = data.get_ref<const std::string&>();
        if (is_image(name) || name.ends_with(".bin")) {
            refs.insert(name);
        }
    } else if (data.is_structured()) {
        for (const auto& value : data) {
            find_references(value, refs);
        }
    }
}

void append(Inputs& inputs, assets::SourceFile source, std::string name = {},
            std::optional<ImageUsage> usage = {}, std::uint32_t width = 0,
            std::uint32_t height = 0)
{
    if (name.empty()) {
        name = source.name;
    }
    if (std::ranges::none_of(inputs.files, [&](const ImportFile& file) {
            return file.name == name;
        })) {
        inputs.files.push_back({std::move(source), std::move(name), usage, width, height});
    }
}

std::string visual_image(const json& entry, const char* key)
{
    const auto name = assets::visual_image_name(entry, key);
    if (!is_image(name)) {
        throw std::runtime_error("Invalid map visual image name " + name);
    }
    return "aim-maps/" + name;
}

const json& visual_entries(const json& visual, const char* key)
{
    static const json empty = json::array();
    if (!visual.is_object()) {
        throw std::runtime_error("Map visual sidecar must be an object");
    }
    if (!visual.contains(key)) {
        return empty;
    }
    const auto& entries = visual.at(key);
    if (!entries.is_array() || !std::ranges::all_of(entries, &json::is_object)) {
        throw std::runtime_error(std::string("Map visual entries must be objects in ") + key);
    }
    return entries;
}

ImageUsage visual_usage(assets::TextureSlot assets::Material::* slot)
{
    if (slot == &assets::Material::normal_texture) {
        return ImageUsage::normal;
    }
    return slot == &assets::Material::metallic_roughness_texture ? ImageUsage::linear :
                                                                 ImageUsage::color;
}

void merge_visual(assets::Scene& scene, const json& sidecar,
                  const std::map<std::pair<std::string, ImageUsage>, std::uint32_t>& textures)
{
    std::set<std::string> names;
    for (auto visual : visual_entries(sidecar, "materials")) {
        const auto name = visual.at("name").get<std::string>();
        if (name.empty() || !names.insert(name).second) {
            throw std::runtime_error("Invalid or duplicate map visual material " + name);
        }
        bool matched = false;
        visual.erase("name");
        for (const auto& [key, slot] : assets::visual_slots) {
            if (visual.contains(key)) {
                visual[key] = textures.at({visual_image(visual, key), visual_usage(slot)});
            }
        }
        std::set<std::string> panned;
        for (const auto& pan : visual_entries(visual, "panner")) {
            const auto channel = pan.at("map").get<std::string>();
            if (std::ranges::find(assets::visual_channels, channel) ==
                    assets::visual_channels.end() || !panned.insert(channel).second) {
                throw std::runtime_error("Invalid or duplicate map panner channel " + channel);
            }
            (void)assets::visual_number(pan, "u", 0, -100, 100);
            (void)assets::visual_number(pan, "v", 0, -100, 100);
        }
        (void)assets::visual_number(visual, "emissiveGain", 1, 0, 1000);
        for (auto& material : scene.materials) {
            if (material.name != name) {
                continue;
            }
            (void)assets::visual_material(material, visual);
            auto extras = json::parse(material.extras, nullptr, false);
            if (!extras.is_object()) {
                extras = json::object();
            }
            extras["aimvalVisual"] = visual;
            material.extras = extras.dump();
            matched = true;
        }
        if (!matched) {
            throw std::runtime_error("Unknown map visual material " + name);
        }
    }
}

// map-texture-fix-v1: some map materials lost their textures in the export because they
// inherit them from a parent material instance. An entry with "from" copies the texture slots
// of a named material that uses the same game textures (keepColor keeps the entry's own tint).
// map-hd-textures-v1: an entry with "baseColor" swaps in a larger copy of the same game
// texture (tools/map/hd-map-textures.mjs) and keeps the slot's UV set and transform;
// "normal" adds the game's normal map on the colour texture's UVs.
void fix_material_textures(assets::Scene& scene, const json& sidecar,
                           const std::map<std::pair<std::string, ImageUsage>, std::uint32_t>& textures)
{
    for (const auto& fix : visual_entries(sidecar, "textureFixes")) {
        const auto name = fix.at("name").get<std::string>();
        std::optional<assets::Material> donor;
        std::uint32_t image = assets::no_index;
        std::uint32_t normal = assets::no_index;
        if (fix.contains("baseColor") || fix.contains("normal")) {
            if (fix.contains("baseColor")) {
                image = textures.at({visual_image(fix, "baseColor"), ImageUsage::color});
            }
            if (fix.contains("normal")) {
                normal = textures.at({visual_image(fix, "normal"), ImageUsage::normal});
            }
        } else {
            const auto from = fix.at("from").get<std::string>();
            const auto source = std::ranges::find(scene.materials, from, &assets::Material::name);
            if (source == scene.materials.end() ||
                source->base_color_texture.texture == assets::no_index) {
                throw std::runtime_error("Map texture fix source has no base texture: " + from);
            }
            donor = *source;
        }
        const bool keep_color = fix.value("keepColor", false);
        bool matched = false;
        for (auto& material : scene.materials) {
            if (material.name != name) {
                continue;
            }
            matched = true;
            if (!donor) {
                if (material.base_color_texture.texture == assets::no_index) {
                    throw std::runtime_error("Map HD texture target has no base texture: " + name);
                }
                if (image != assets::no_index) {
                    material.base_color_texture.texture = image;
                }
                // map-hd-tint-v1: the old textures had the game's DiffuseColor multiplier
                // baked in; the raw game texture needs it back as a colour factor.
                if (fix.contains("tint")) {
                    const auto tint = fix.at("tint").get<std::array<float, 3>>();
                    for (std::size_t c = 0; c < 3; ++c) {
                        material.base_color[c] *= tint[c];
                    }
                }
                if (normal != assets::no_index) {
                    // UE samples the normal map with the same UVs as the colour texture.
                    material.normal_texture = material.base_color_texture;
                    material.normal_texture.texture = normal;
                    // map-hd-normal-strength-v1: "hdNormalStrength" in the sidecar (or
                    // "normalStrength" per entry) tones down the game's surface relief.
                    material.normal_scale = std::clamp(fix.value("normalStrength",
                        sidecar.value("hdNormalStrength", 1.0f)), 0.0f, 2.0f);
                }
                continue;
            }
            material.base_color_texture = donor->base_color_texture;
            material.normal_texture = donor->normal_texture;
            material.metallic_roughness_texture = donor->metallic_roughness_texture;
            material.occlusion_texture = donor->occlusion_texture;
            if (!keep_color) {
                material.base_color = donor->base_color;
            }
            material.metallic = donor->metallic;
            material.roughness = donor->roughness;
        }
        if (!matched) {
            throw std::runtime_error("Unknown map texture fix material " + name);
        }
    }
}

// map-layout-fix-v1: some shipped maps draw pieces from an older game build in place of the
// current level's own pieces, which are kept in the file but left out of the scene. showNodes
// puts a parentless node back in the scene; hideNodes takes every node of that name out.
void fix_scene_nodes(assets::Scene& scene, const json& sidecar)
{
    if (!sidecar.contains("nodeFixes")) {
        return;
    }
    const auto& fixes = sidecar.at("nodeFixes");
    const auto names = [&](const char* key) {
        return fixes.contains(key) ? fixes.at(key).get<std::vector<std::string>>()
                                   : std::vector<std::string>{};
    };
    for (const auto& name : names("hideNodes")) {
        bool matched = false;
        for (std::uint32_t i = 0; i < scene.nodes.size(); ++i) {
            if (scene.nodes[i].name != name) {
                continue;
            }
            matched = true;
            std::erase(scene.roots, i);
            scene.nodes[i].mesh = assets::no_index;
        }
        if (!matched) {
            throw std::runtime_error("Unknown map node to hide " + name);
        }
    }
    for (const auto& name : names("showNodes")) {
        const auto node = std::ranges::find(scene.nodes, name, &assets::Node::name);
        if (node == scene.nodes.end() || node->parent != assets::no_index ||
            node->mesh == assets::no_index) {
            throw std::runtime_error("Map node to show must be a parentless mesh node: " + name);
        }
        const auto index = static_cast<std::uint32_t>(node - scene.nodes.begin());
        if (std::ranges::find(scene.roots, index) == scene.roots.end()) {
            scene.roots.push_back(index);
        }
    }
}

void add_visual_floors(assets::Scene& scene, const json& sidecar)
{
    constexpr std::array<float, 16> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (const auto& floor : visual_entries(sidecar, "floors")) {
        const auto low = floor.at("min").get<std::array<float, 2>>();
        const auto high = floor.at("max").get<std::array<float, 2>>();
        const float height = floor.at("height");
        const auto name = floor.at("material").get<std::string>();
        const auto material = std::ranges::find(scene.materials, name, &assets::Material::name);
        if (!std::isfinite(height) || !std::ranges::all_of(low, [](float x) { return std::isfinite(x); }) ||
            !std::ranges::all_of(high, [](float x) { return std::isfinite(x); }) ||
            low[0] >= high[0] || low[1] >= high[1] || material == scene.materials.end()) {
            throw std::runtime_error("Invalid map visual floor using " + name);
        }
        assets::Primitive primitive;
        primitive.material = static_cast<std::uint32_t>(material - scene.materials.begin());
        primitive.indices = {0, 1, 2, 0, 2, 3};
        for (const auto& [x, z] : {low, std::array{low[0], high[1]}, high, std::array{high[0], low[1]}}) {
            primitive.vertices.push_back({{x, height, z}, {0, 1, 0}, {1, 0, 0, -1}, {x, z}});
        }
        const auto mesh = static_cast<std::uint32_t>(scene.meshes.size());
        const auto node = static_cast<std::uint32_t>(scene.nodes.size());
        auto id = "AimValFloor" + std::to_string(node);
        if (floor.contains("lightmapInstance")) {
            // Reuse a single baked sample from the adjoining floor for this unbaked patch.
            id += '#' + std::to_string(floor.at("lightmapInstance").get<unsigned>());
            for (auto& vertex : primitive.vertices) vertex.uv1 = {.5f, .5f};
        }
        scene.meshes.push_back({id, {std::move(primitive)}});
        scene.nodes.push_back({id, mesh, assets::no_index, identity, identity, {}});
        scene.roots.push_back(node);
    }
}

}

std::uint64_t Inputs::key() const
{
    std::vector<assets::SourceFile> sources;
    if (glb) {
        sources.push_back(*glb);
    }
    for (const auto& file : files) {
        sources.push_back(file.source);
    }
    if (map_visual) {
        sources.push_back(*map_visual);
    }
    for (const auto& file : map_visual_textures) {
        sources.push_back(file.source);
    }
    sources.insert(sources.end(), dependencies.begin(), dependencies.end());
    auto hash = assets::hash_sources(sources);
    if (map_ao) {
        hash ^= 0x9e3779b97f4a7c15ULL * static_cast<std::uint64_t>(map_ao_version);
    }
    return hash;
}

assets::SceneCounts Inputs::expected_scene_counts() const
{
    auto counts = assets::read_glb_counts(glb->path);
    if (map_visual) {
        const auto sidecar = read_json(map_visual->path);
        const auto floors = visual_entries(sidecar, "floors").size();
        counts.nodes += floors;
        counts.meshes += floors;
        counts.primitives += floors;
    }
    return counts;
}

assets::Pack Inputs::build(std::uint64_t source_key) const
{
    assets::Pack pack;
    pack.source_key = source_key;
    pack.blobs = generated;
    if (glb) {
        pack.scene = assets::load_glb(glb->path);
    }
    if (map_visual) {
        std::map<std::pair<std::string, ImageUsage>, std::uint32_t> textures;
        for (const auto& file : map_visual_textures) {
            auto bytes = assets::read_asset_bytes(file.source.path);
            textures.emplace(std::pair{file.name, *file.usage},
                             static_cast<std::uint32_t>(pack.scene.textures.size()));
            pack.scene.textures.push_back(file.name.ends_with(".ktx2")
                ? assets::decode_ktx2(bytes, *file.usage)
                : assets::decode_image(bytes, file.name, *file.usage));
        }
        const auto sidecar = read_json(map_visual->path);
        merge_visual(pack.scene, sidecar, textures);
        fix_material_textures(pack.scene, sidecar, textures);
        fix_scene_nodes(pack.scene, sidecar);
        add_visual_floors(pack.scene, sidecar);
        for (const auto& emitter : assets::read_map_emitters(sidecar)) {
            if (!emitter.mesh.empty() &&
                std::ranges::count(pack.scene.meshes, emitter.mesh, &assets::Mesh::name) != 1) {
                throw std::runtime_error("Map VFX mesh must be unique: " + emitter.mesh);
            }
            for (const auto& layer : emitter.layers) {
                if (!layer.texture.empty() && std::ranges::none_of(files, [&](const auto& file) {
                        return file.name == "aim-maps/" + layer.texture && file.usage.has_value();
                    })) {
                    throw std::runtime_error("Missing map VFX image " + layer.texture);
                }
            }
        }
        pack.blobs.push_back({map_visual->name, assets::read_asset_bytes(map_visual->path)});
    }
    for (const auto& file : files) {
        auto bytes = assets::read_asset_bytes(file.source.path);
        if (!file.usage) {
            pack.blobs.push_back({file.name, std::move(bytes)});
            continue;
        }
        auto texture = file.source.name.ends_with(".ktx2")
            ? assets::decode_ktx2(bytes, *file.usage)
            : assets::decode_image(bytes, file.source.name, *file.usage);
        const auto& base = texture.mips.front();
        if (file.width && (base.width != file.width || base.height != file.height)) {
            throw std::runtime_error(file.source.name + ": atlas dimensions differ from metadata");
        }
        pack.images.push_back({file.name, std::move(texture)});
    }
    if (map_ao) {
        bake_map_ao(pack);
    }
    return pack;
}

Sources::Sources(const fs::path& repo) : layers_(FileLayers::from_content(repo))
{
    auto upstream = environment("AIMVAL_UPSTREAM", L"AIMVAL_UPSTREAM");
    if (upstream.empty()) {
        upstream = repo / ".upstream" / "open-aim";
    }
    roots_ = {repo / "data" / "overrides", environment("AIMVAL_ASSETS", L"AIMVAL_ASSETS"),
              upstream / "app" / "site", upstream / "base"};
}

std::set<std::string> Sources::names(const std::string& folder) const
{
    // Discovery needs the union of names. FileLayers still selects the actual bytes.
    std::set<std::string> entries;
    for (const auto& root : roots_) {
        if (!root.empty() && fs::is_directory(root / folder)) {
            for (const auto& entry : fs::directory_iterator(root / folder)) {
                if (entry.is_regular_file()) {
                    entries.insert(entry.path().filename().string());
                }
            }
        }
    }
    return entries;
}

std::optional<assets::SourceFile> Sources::resolve(const std::string& name) const
{
    auto path = layers_.resolve(fs::path(name));
    if (path) {
        return assets::SourceFile{name, std::move(*path)};
    }
    return std::nullopt;
}

assets::SourceFile Sources::require(const std::string& name) const
{
    if (auto file = resolve(name)) {
        return std::move(*file);
    }
    throw std::runtime_error("missing source " + name);
}

Inputs Sources::map(const std::string& id) const
{
    const std::string dir = "aim-maps/";
    const std::string prefix = dir + id;
    Inputs inputs;
    inputs.glb = require(prefix + ".glb");
    inputs.map_visual = resolve(prefix + ".visual.json");
    inputs.map_ao = true;
    std::set<std::pair<std::string, ImageUsage>> visual_textures;
    if (inputs.map_visual) {
        const auto sidecar = read_json(inputs.map_visual->path);
        for (const auto& material : visual_entries(sidecar, "materials")) {
            for (const auto& [key, slot] : assets::visual_slots) {
                if (material.contains(key)) {
                    visual_textures.emplace(visual_image(material, key), visual_usage(slot));
                }
            }
        }
        for (const auto& fix : visual_entries(sidecar, "textureFixes")) {
            if (fix.contains("baseColor")) {
                visual_textures.emplace(visual_image(fix, "baseColor"), ImageUsage::color);
            }
            if (fix.contains("normal")) {
                visual_textures.emplace(visual_image(fix, "normal"), ImageUsage::normal);
            }
        }
        for (const auto& [name, usage] : visual_textures) {
            inputs.map_visual_textures.push_back({require(name), name, usage});
        }
        for (const auto& emitter : assets::read_map_emitters(sidecar)) {
            for (const auto& layer : emitter.layers) {
                if (!layer.texture.empty()) {
                    const auto name = dir + layer.texture;
                    if (!is_image(name)) {
                        throw std::runtime_error("Unsupported map VFX image " + name);
                    }
                    append(inputs, require(name), {}, ImageUsage::linear);
                }
            }
        }
    }
    for (const auto* suffix : {".collision.json", ".lightmaps.json", ".lights.json", ".pvs.json"}) {
        auto file = require(prefix + suffix);
        // map-lightmap-flat-v1: pieces whose baked lightmap is a few texels stretched over
        // metres (black blobs) get their entry replaced, e.g. pointed at one typical texel.
        if (std::string_view(suffix) == ".lightmaps.json" && inputs.map_visual) {
            const auto sidecar = read_json(inputs.map_visual->path);
            if (sidecar.contains("lightmapOverrides")) {
                auto metadata = read_json(file.path);
                for (const auto& [id, entry] : sidecar.at("lightmapOverrides").items()) {
                    metadata.at("inst").at(id).update(entry);
                }
                const auto text = metadata.dump();
                assets::PackedBlob blob{file.name, {}};
                blob.bytes.resize(text.size());
                std::memcpy(blob.bytes.data(), text.data(), text.size());
                inputs.generated.push_back(std::move(blob));
                inputs.dependencies.push_back(std::move(file));
                continue;
            }
        }
        append(inputs, std::move(file));
    }
    for (const auto* suffix : {".json", ".surfaces.json", ".ropes.json", ".minimap.json"}) {
        if (auto file = resolve(prefix + suffix)) {
            append(inputs, std::move(*file));
        }
    }

    const auto metadata = read_json(require(prefix + ".lightmaps.json").path);
    if (!metadata.is_null() && metadata.contains("atlases")) {
        const auto usage = metadata.value("encoding", "") == "packed-exponent-alpha-v1"
                         ? ImageUsage::packed_lightmap : ImageUsage::linear;
        for (const auto& atlas : metadata.at("atlases")) {
            for (const auto* band : {"irr", "sh"}) {
                const auto canonical = dir + atlas.at(band).get<std::string>();
                auto source = resolve(canonical);
                // Abyss metadata at f74986c names PNGs with alternate AVIF files.
                if (!source && atlas.contains("avif") && atlas["avif"].contains(band)) {
                    source = resolve(dir + atlas["avif"].at(band).get<std::string>());
                }
                if (!source) {
                    throw std::runtime_error("cannot resolve atlas " + canonical);
                }
                append(inputs, std::move(*source), canonical, usage,
                       atlas.at("w").get<std::uint32_t>(), atlas.at("h").get<std::uint32_t>());
            }
        }
    }

    for (const auto& name : names("aim-maps")) {
        if (name.starts_with(id + ".") && is_image(name) &&
            name.find(".lightmap.") == std::string::npos &&
            std::ranges::none_of(visual_textures, [&](const auto& entry) {
                return entry.first == dir + name;
            })) {
            append(inputs, require(dir + name), {}, usage_for(name));
        }
    }
    return inputs;
}

Inputs Sources::viewmodel(const std::string& id) const
{
    const std::string dir = "aim-viewmodel/";
    Inputs inputs;
    // port: app/site/next/js/DXHU7cEs.js:22 (Naru Kami chromas share naru-kami.bin and .equip) @91eb5be
    const bool is_kuronami_vandal =
        id == "kuronami-vandal-standard" || id == "kuronami-vandal-purple" ||
        id == "kuronami-vandal-white" || id == "kuronami-vandal-black-red";
    const bool is_sigil_2026 = id.starts_with("vct-2026-sigil-");
    const bool is_sigil_2025 = id.starts_with("vct-2025-karambit-");
    const bool is_splitter = id.starts_with("phaseguard-splitter");
    const bool is_prime_kunai = id.starts_with("prime-kunai");
    const bool is_mystbloom = id.starts_with("mystbloom-phantom");
    // port: aim-viewmodel/vct-sigil-materials.mjs sigilFamily + DXHU7cEs.js bin pick (PR 43/44):
    // Reaver Karambit, Kogitsune and Ayakashi Phantom chromas share the family pack;
    // Holo Meridian Level 2 has its own equip on the Level 1 mesh.
    const bool is_reaver = id.starts_with("reaver-karambit");
    const bool is_kogitsune = id.starts_with("kogitsune");
    const bool is_ayakashi = id.starts_with("ayakashi-phantom");
    const bool is_champions_karambit_mvp = id == "champions-2021-karambit-mvp";
    const auto vm_json_path = is_champions_karambit_mvp
        ? require(dir + "champions-2021-karambit.json")
        : require(dir + id + ".json");
    append(inputs, vm_json_path, dir + id + ".json");
    auto bin = resolve(dir + id + ".bin");
    if (!bin && av::melee::is_naru_kami(id)) {
        bin = resolve(dir + "naru-kami.bin");
    }
    if (!bin && id == "gaia-vandal-blue") {
        bin = resolve(dir + "gaia-vandal-white.bin");
    }
    if (!bin && is_kuronami_vandal) {
        bin = resolve(dir + "kuronami-vandal-white.bin");
    }
    if (!bin && is_sigil_2026) {
        bin = resolve(dir + "vct-2026-sigil.bin");
    }
    if (!bin && is_sigil_2025) {
        bin = resolve(dir + "vct-2025-karambit.bin");
    }
    if (!bin && is_splitter) {
        bin = resolve(dir + "phaseguard-splitter.bin");
    }
    if (!bin && is_prime_kunai) {
        bin = resolve(dir + "prime-kunai.bin");
    }
    if (!bin && is_mystbloom) {
        bin = resolve(dir + "mystbloom-phantom.bin");
    }
    if (!bin && is_reaver) {
        bin = resolve(dir + "reaver-karambit.bin");
    }
    if (!bin && is_kogitsune) {
        bin = resolve(dir + "kogitsune.bin");
    }
    if (!bin && is_ayakashi) {
        bin = resolve(dir + "ayakashi-phantom.bin");
    }
    // pr52-legion-v1: Aemondir Vandal (open-aim PR 52) colors share the Standard mesh.
    if (!bin && id.starts_with("legion-vandal-v")) {
        bin = resolve(dir + "legion-vandal.bin");
    }
    if (!bin && id == "holo-meridian-level-2") {
        bin = resolve(dir + "holo-meridian.bin");
    }
    if (!bin && id == "champions-vandal-mvp") {
        bin = resolve(dir + "champions-vandal.bin");
    }
    if (!bin && is_champions_karambit_mvp) {
        bin = resolve(dir + "champions-2021-karambit.bin");
    }
    append(inputs, bin ? std::move(*bin) : require(dir + id + ".bin"), dir + id + ".bin");
    for (const auto& name : names("aim-viewmodel")) {
        if (name.starts_with(id + ".") && (name.ends_with(".json") || name.ends_with(".bin"))) {
            append(inputs, require(dir + name));
        }
    }
    if ((av::melee::is_naru_kami(id) && id != "naru-kami") ||
        (is_kuronami_vandal && id != "kuronami-vandal-white" && id != "kuronami-vandal-black-red") ||
        is_sigil_2026 || is_sigil_2025 ||
        (is_splitter && id != "phaseguard-splitter") ||
        (is_prime_kunai && id != "prime-kunai") ||
        (is_mystbloom && id != "mystbloom-phantom") ||
        (is_reaver && id != "reaver-karambit") ||
        (is_kogitsune && id != "kogitsune") ||
        (is_ayakashi && id != "ayakashi-phantom") ||
        id == "champions-vandal-mvp" || id.starts_with("legion-vandal-v") ||
        is_champions_karambit_mvp) {
        const std::string fallback_stem = is_kuronami_vandal ? "kuronami-vandal-white"
            : is_sigil_2026 ? "vct-2026-sigil"
            : is_sigil_2025 ? "vct-2025-karambit"
            : is_splitter ? "phaseguard-splitter"
            : is_prime_kunai ? "prime-kunai"
            : is_mystbloom ? "mystbloom-phantom"
            : is_reaver ? "reaver-karambit"
            : is_kogitsune ? "kogitsune"
            : is_ayakashi ? "ayakashi-phantom"
            : id == "champions-vandal-mvp" ? "champions-vandal"
            : is_champions_karambit_mvp ? "champions-2021-karambit"
            : id.starts_with("legion-vandal-v") ? "legion-vandal"
            : "naru-kami";
        for (const auto* extension : {".equip.json", ".equip.bin"}) {
            if (!resolve(dir + id + extension)) {
                if (auto source = resolve(dir + fallback_stem + extension)) {
                    append(inputs, std::move(*source), dir + id + extension);
                }
            }
        }
    }
    // port: app/site/next/js/DXHU7cEs.js:5 (Nt, melee motion pack) @91eb5be
    // The montage manifest is a separate file from the viewmodel manifest. Pack it beside the
    // viewmodel so the renderer can play the skin specific inspect without the upstream folder.
    if (const auto stem = av::melee::motion_stem(id); !stem.empty()) {
        for (const auto* extension : {".json", ".bin"}) {
            if (auto source = resolve(dir + stem + extension)) {
                append(inputs, std::move(*source));
            }
        }
    }
    {
        const auto vm_json = read_json(vm_json_path.path);
        if (av::melee::is_naru_kami(id) && vm_json.contains("naruKami") && vm_json["naruKami"].is_object()) {
            const auto fx_stem = vm_json["naruKami"].value("fx", std::string{});
            if (!fx_stem.empty()) {
                for (const auto* extension : {".json", ".bin"}) {
                    if (auto source = resolve(dir + fx_stem + extension)) {
                        append(inputs, std::move(*source));
                    }
                }
            }
        }
        if (vm_json.contains("rogueLaser") && vm_json["rogueLaser"].is_object()) {
            const auto fx_stem = vm_json["rogueLaser"].value("glowPack", std::string{});
            if (!fx_stem.empty()) {
                for (const auto* extension : {".json", ".bin"}) {
                    if (auto source = resolve(dir + fx_stem + extension)) {
                        append(inputs, std::move(*source));
                    }
                }
            }
        }
        if (vm_json.contains("solarstrideFx") && vm_json["solarstrideFx"].is_object()) {
            const auto fx_stem = vm_json["solarstrideFx"].value("pack", std::string{});
            if (!fx_stem.empty()) {
                for (const auto* extension : {".json", ".bin"}) {
                    if (auto source = resolve(dir + fx_stem + extension)) {
                        append(inputs, std::move(*source));
                    }
                }
            }
        }
        if (id == "evori-vandal-pink") {
            for (const auto* extension : {".json", ".bin"}) {
                if (auto source = resolve(dir + "evori-familiar" + extension)) {
                    append(inputs, std::move(*source));
                }
            }
            for (const auto* tex : {"evori-familiar-color.png", "evori-familiar-normal.png",
                                    "evori-familiar-orm.png", "evori-familiar-emissive.png"}) {
                if (auto source = resolve(dir + tex)) {
                    append(inputs, std::move(*source), {}, usage_for(tex));
                }
            }
        }
        if (id == "prelude-vandal" || id == "soulstrife" || id == "soulstrife-jettview") {
            if (auto source = resolve(dir + "solarstride-fx-t-noise-1-003.png")) {
                append(inputs, std::move(*source), {}, ImageUsage::color);
            }
        }
        if (vm_json.contains("primeKunai") && vm_json["primeKunai"].is_object()) {
            const auto fx_stem = vm_json["primeKunai"].value("fx", std::string{});
            if (!fx_stem.empty()) {
                for (const auto* extension : {".json", ".bin"}) {
                    if (auto source = resolve(dir + fx_stem + extension)) {
                        append(inputs, std::move(*source));
                    }
                }
            }
        }
    }

    std::set<std::string> refs;
    for (const auto& file : inputs.files) {
        if (file.name.ends_with(".json")) {
            find_references(read_json(file.source.path), refs);
        }
    }
    for (const auto& ref : refs) {
        const auto name = ref.starts_with('/') ? ref.substr(1) : dir + ref;
        const auto normalized = fs::path(name).lexically_normal().generic_string();
        append(inputs, require(normalized), {},
               is_image(ref) ? std::optional{usage_for(ref)} : std::nullopt);
    }
    const auto model = read_json(vm_json_path.path);
    const bool own_outline = model.contains("gun") && model["gun"].contains("sigilOutline"); // imported VCT knives
    if (((is_sigil_2026 || is_sigil_2025) && id.ends_with("-mvp")) || own_outline) {
        for (const auto* tex : {"vct-2026-sigil-outline-smoke.png", "vct-2026-sigil-outline-scroll.png"}) {
            if (auto src = resolve(dir + tex)) {
                append(inputs, std::move(*src), {}, ImageUsage::linear);
            }
        }
    }
    return inputs;
}

Inputs Sources::skin3p(const std::string& id) const
{
    const std::string dir = "aim-skin3p/";
    Inputs inputs;
    append(inputs, require(dir + id + ".json"), "mesh.json");
    append(inputs, require(dir + id + ".bin"), "mesh.bin");

    std::set<std::string> refs;
    find_references(read_json(require(dir + id + ".json").path), refs);
    for (const auto& ref : refs) {
        if (ref.ends_with(".bin")) {
            continue;
        }
        auto source = resolve(dir + ref);
        if (!source) {
            source = resolve("aim-viewmodel/" + ref);
        }
        if (!source) {
            throw std::runtime_error("missing skin 3P texture " + ref + " for " + id);
        }
        append(inputs, std::move(*source), ref, usage_for(ref));
    }
    return inputs;
}

std::set<std::string> Sources::finishers() const
{
    std::set<std::string> result;
    for (const auto& name : names("aim-finishers")) {
        if (name.ends_with(".json")) result.insert(name.substr(0, name.size() - 5));
    }
    return result;
}

Inputs Sources::finisher(const std::string& id) const
{
    const std::string dir = "aim-finishers/";
    Inputs inputs;
    append(inputs, require(dir + id + ".json"), "finisher.json");
    append(inputs, require(dir + id + ".bin"), "finisher.bin");
    std::set<std::string> refs;
    find_references(read_json(require(dir + id + ".json").path), refs);
    for (const auto& ref : refs) {
        if (!ref.ends_with(".bin")) append(inputs, require(dir + ref), ref, usage_for(ref));
    }
    return inputs;
}

bool Sources::has_skin3p(const std::string& id) const
{
    const std::string dir = "aim-skin3p/";
    return layers_.resolve(dir + id + ".json").has_value() &&
           layers_.resolve(dir + id + ".bin").has_value();
}

std::set<std::string> Sources::sights() const
{
    std::set<std::string> result;
    for (const auto& pack : av::sight::device_packs()) {
        if (std::ranges::all_of(pack.files, [&](const std::string& name) {
                return layers_.resolve(name).has_value();
            })) {
            result.insert(pack.id);
        }
    }
    return result;
}

Inputs Sources::sight(const std::string& id) const
{
    for (const auto& pack : av::sight::device_packs()) {
        if (pack.id != id) {
            continue;
        }
        Inputs inputs;
        for (const auto& name : pack.files) {
            append(inputs, require(name), name,
                   is_image(name) ? std::optional{usage_for(name)} : std::nullopt);
        }
        return inputs;
    }
    throw std::runtime_error("unknown sight pack " + id);
}

std::set<std::string> Sources::buddies() const
{
    std::set<std::string> result;
    const auto list = resolve("aim-viewmodel/gun-buddies.json");
    if (!list) {
        return result;
    }
    const auto entries = read_json(list->path);
    if (!entries.is_array()) {
        return result;
    }
    for (const auto& entry : entries) {
        const auto id = entry.is_object() ? entry.value("id", std::string{}) : std::string{};
        if (!id.empty() && id != "none" && resolve("aim-viewmodel/gun-buddy-" + id + ".json") &&
            resolve("aim-viewmodel/gun-buddy-" + id + ".bin")) {
            result.insert(id);
        }
    }
    return result;
}

Inputs Sources::buddy(const std::string& id) const
{
    const std::string dir = "aim-viewmodel/";
    const auto stem = dir + "gun-buddy-" + id;
    Inputs inputs;
    const auto manifest = require(stem + ".json");
    append(inputs, manifest);
    append(inputs, require(stem + ".bin"));
    const auto data = read_json(manifest.path);
    for (const auto& slot : data.value("materials", json::array())) {
        for (const auto* key : {"color", "normal", "orm", "emissive"}) {
            const auto name = slot.is_object() ? slot.value(key, std::string{}) : std::string{};
            if (!name.empty()) {
                append(inputs, require(dir + name), {}, usage_for(name));
            }
        }
    }
    return inputs;
}

std::set<std::string> Sources::viewmodels() const
{
    const auto entries = names("aim-viewmodel");
    std::set<std::string> result;
    for (const auto& name : entries) {
        if (!name.ends_with(".bin")) {
            continue;
        }
        const auto id = fs::path(name).stem().string();
        if (id.find('.') == std::string::npos) {
            (void)require("aim-viewmodel/" + id + ".json");
            result.insert(id);
        }
    }
    if (result.empty()) {
        throw std::runtime_error("missing viewmodels in aim-viewmodel; check AIMVAL_UPSTREAM");
    }
    return result;
}

Inputs Sources::staged_agent(const fs::path& folder) const
{
    Inputs inputs;
    for (const auto* name : {"mesh.json", "mesh.bin"}) {
        const auto file = folder / name;
        if (!fs::is_regular_file(file)) {
            throw std::runtime_error("missing extracted agent mesh file " + file.string() +
                                     "; run node tools/agents/import-kayo-rig.cjs");
        }
        append(inputs, {name, file}, name);
    }
    // mesh.json names this agent's textures. The team mask is optional.
    const auto description = read_json(folder / "mesh.json");
    for (const auto& [logical, usage] : {std::pair{"albedo", ImageUsage::color},
                                        std::pair{"orm", ImageUsage::linear},
                                        std::pair{"mask", ImageUsage::linear}}) {
        if (!description.contains(logical) && std::string_view(logical) == "mask") {
            continue;
        }
        const auto name = description.at(logical).get<std::string>();
        const auto file = folder / name;
        if (fs::path(name).filename() != name || !fs::is_regular_file(file)) {
            throw std::runtime_error("missing extracted agent texture " + file.string());
        }
        append(inputs, {name, file}, logical, usage);
    }
    return inputs;
}

Inputs Sources::effects(const fs::path& folder, const std::string& id,
                        const std::set<std::string>& known) const
{
    Inputs inputs;
    std::set<std::string> refs;
    for (const auto* extension : {".vfx.json", ".vfx.bin"}) {
        const auto name = "aim-viewmodel/" + id + extension;
        append(inputs, {name, folder / (id + extension)}, name);
    }
    find_references(read_json(folder / (id + ".vfx.json")), refs);
    for (const auto& ref : refs) {
        if (known.contains("aim-viewmodel/" + ref) && !fs::is_regular_file(folder / ref)) continue;
        if (!is_image(ref) || fs::path(ref).filename() != ref || !fs::is_regular_file(folder / ref)) {
            throw std::runtime_error("missing effect picture " + ref);
        }
        append(inputs, {"aim-viewmodel/" + ref, folder / ref}, "aim-viewmodel/" + ref, usage_for(ref));
    }
    return inputs;
}

}
