#include "sources.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <stdexcept>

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
    sources.insert(sources.end(), dependencies.begin(), dependencies.end());
    return assets::hash_sources(sources);
}

assets::Pack Inputs::build(std::uint64_t source_key) const
{
    assets::Pack pack;
    pack.source_key = source_key;
    pack.blobs = generated;
    if (glb) {
        pack.scene = assets::load_glb(glb->path);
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
    for (const auto* suffix : {".collision.json", ".lightmaps.json", ".lights.json", ".pvs.json"}) {
        append(inputs, require(prefix + suffix));
    }
    for (const auto* suffix : {".json", ".surfaces.json", ".ropes.json", ".minimap.json"}) {
        if (auto file = resolve(prefix + suffix)) {
            append(inputs, std::move(*file));
        }
    }

    const auto metadata = read_json(require(prefix + ".lightmaps.json").path);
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

    for (const auto& name : names("aim-maps")) {
        if (name.starts_with(id + ".") && is_image(name) &&
            name.find(".lightmap.") == std::string::npos) {
            append(inputs, require(dir + name), {}, usage_for(name));
        }
    }
    return inputs;
}

Inputs Sources::viewmodel(const std::string& id) const
{
    const std::string dir = "aim-viewmodel/";
    Inputs inputs;
    append(inputs, require(dir + id + ".json"));
    append(inputs, require(dir + id + ".bin"));
    for (const auto& name : names("aim-viewmodel")) {
        if (name.starts_with(id + ".") && (name.ends_with(".json") || name.ends_with(".bin"))) {
            append(inputs, require(dir + name));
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

}
