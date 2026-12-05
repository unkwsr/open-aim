#include "sources.hpp"

#include "av/core/json.hpp"

#include <cctype>
#include <stdexcept>
#include <string_view>

namespace av::import {
namespace {

using nlohmann::json;
using assets::ImageUsage;
constexpr char bundle[] = "next/js/CnrSARj_.js";
constexpr char models[] = "next/js/CnrSARj_.models.bin";

std::string_view as_text(std::span<const std::byte> bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// Parse a JS object/array literal starting at position i. Handles quoted strings,
// __aimB(...) calls (converted to arrays), bare identifiers as keys, and leading dots.
json parse_table(std::string_view source, std::size_t i);

// Read just the pinned data literal. The rest of the bundle is never evaluated.
json table(std::string_view source, std::string_view marker)
{
    const auto start = source.find(marker);
    if (start == source.npos || source.find(marker, start + marker.size()) != source.npos) {
        throw std::runtime_error("Cannot locate agent table " + std::string(marker));
    }
    return parse_table(source, start + marker.size());
}

// The ,go= marker is ambiguous in v1.5.0 (a local variable shadows the tracks table), so try
// the stable key first and fall back to the bare marker for older bundles.
json tracks(std::string_view source)
{
    if (const auto start = source.find(",go={\"jump\""); start != source.npos &&
        source.find(",go={\"jump\"", start + 12) == source.npos) {
        return parse_table(source, start + 5);
    }
    return table(source, ",go=");
}

json parse_table(std::string_view source, std::size_t i)
{
    std::string literal;
    int depth = 0;
    for (; i < source.size(); ++i) {
        const auto c = source[i];
        if (c == '"') {
            auto end = i + 1;
            while (end < source.size() && source[end] != '"') {
                end += source[end] == '\\' ? 2 : 1;
            }
            if (end >= source.size()) {
                break;
            }
            literal.append(source.substr(i, end - i + 1));
            i = end;
            continue;
        }
        if (source.substr(i).starts_with("__aimB(")) {
            const auto end = source.find(')', i);
            if (end == source.npos) {
                break;
            }
            literal += '[';
            literal.append(source.substr(i + 7, end - i - 7));
            literal += ']';
            i = end;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            auto end = i + 1;
            while (end < source.size() &&
                   (std::isalnum(static_cast<unsigned char>(source[end])) || source[end] == '_')) {
                ++end;
            }
            const auto key = end < source.size() && source[end] == ':';
            if (key) {
                literal += '"';
            }
            literal.append(source.substr(i, end - i));
            if (key) {
                literal += '"';
            }
            i = end - 1;
            continue;
        }
        if (c == '.' && i > 0 && !std::isdigit(static_cast<unsigned char>(source[i - 1]))) {
            literal += '0';
        }
        literal += c;
        depth += (c == '{' || c == '[') - (c == '}' || c == ']');
        if (depth == 0) {
            return json::parse(literal);
        }
    }
    throw std::runtime_error("Unterminated agent table");
}

assets::PackedBlob packed_json(std::string name, const json& data)
{
    const auto bytes = data.dump();
    const auto view = std::as_bytes(std::span(bytes));
    return {std::move(name), {view.begin(), view.end()}};
}

// port: app/site/next/js/CnrSARj_.js (beautified 4580-5035, 5051-5100, 5162-5210) @f74986c
json catalog(std::string_view source)
{
    auto result = table(source, ",fD=");
    result["default"] = {{"mesh", "phoenix"}, {"albedo", "img/phoenix.CEGH5otU.jpg"},
                         {"orm", "img/phoenix-orm.wei3MwBl.jpg"}};
    result["bot"] = {{"mesh", "bot"}, {"albedo", "img/bot-s0.BPbMfJpR.jpg"},
                     {"orm", "img/bot-orm.pP6PTVb1.jpg"}, {"mean", {42, 41, 41}}};
    result["bot-red"] = result["bot"];
    result["bot-red"]["albedo"] = "img/bot-s2.HE7WIqUC.jpg";
    result["bot-red"]["mean"] = {43, 22, 17};
    result["bot-purple"] = result["bot"];
    result["bot-purple"]["albedo"] = "img/bot-s3.dOprzjDO.jpg";
    result["bot-purple"]["mean"] = {27, 21, 33};
    return result;
}

}

std::set<std::string> Sources::agents() const
{
    const auto script = resolve(bundle);
    if (!script) {
        return {};
    }
    std::set<std::string> ids{"rig", "weapon-vandal"};
    const auto source = assets::read_asset_bytes(script->path);
    const auto entries = catalog(as_text(source));
    for (const auto& [id, data] : entries.items()) {
        ids.insert(id);
    }
    for (const auto& name : names("aim-weapons")) {
        if (name.ends_with(".bin")) {
            ids.insert("weapon-" + std::filesystem::path(name).stem().string());
        }
    }
    return ids;
}

// port: app/site/next/js/CnrSARj_.js (beautified 3726-4510, 5202-5228) @f74986c
Inputs Sources::agent(const std::string& id) const
{
    auto script = require(bundle);
    const auto bytes = assets::read_asset_bytes(script.path);
    const auto source = as_text(bytes);
    Inputs inputs;
    script.name.insert(0, "agents-v1/");
    inputs.dependencies.push_back(std::move(script));
    if (id == "rig") {
        const json rig = {{"animated", table(source, ",PD=")}, {"tracks", tracks(source)},
                          {"bases", table(source, ",MC=")}, {"clips", table(source, ",TQ=")},
                          {"bind", table(source, ",vw=")}, {"names", table(source, ",Zw=")},
                          {"phoenix", table(source, ",Lg=")}, {"bot", table(source, ",Ng=")}};
        inputs.files.push_back({require(models), "models.bin"});
        inputs.generated.push_back(packed_json("rig.json", rig));
        return inputs;
    }
    // port: app/site/next/js/CnrSARj_.js (beautified 5251-5381, 5406-5416) @f74986c
    if (id == "weapon-vandal") {
        inputs.generated.push_back(packed_json("mesh.json", table(source, ",Uo=").at("vandal")));
        inputs.files.push_back({require("img/vandal.DijYaig_.jpg"), "albedo", ImageUsage::color});
        return inputs;
    }
    if (id.starts_with("weapon-")) {
        const auto stem = "aim-weapons/" + id.substr(7);
        const auto manifest = require(stem + ".json");
        const auto weapon = read_json(manifest.path);
        inputs.files.push_back({manifest, "mesh.json"});
        inputs.files.push_back({require(stem + ".bin"), "mesh.bin"});
        std::set<std::string> textures;
        for (const auto& part : weapon.at("parts")) {
            if (part.contains("texture") && part.at("texture").is_string()) {
                textures.insert(part.at("texture").get<std::string>());
            }
        }
        for (const auto& name : textures) {
            if (auto texture = resolve("aim-viewmodel/" + name)) {
                if (std::filesystem::file_size(texture->path)) {
                    inputs.files.push_back({std::move(*texture), name, ImageUsage::color});
                } else {
                    inputs.dependencies.push_back(std::move(*texture));
                }
            }
        }
        return inputs;
    }

    const auto agent = catalog(source).at(id);
    const auto external = agent.contains("bin");
    const std::string folder = external ? "aim-agents/" : "";
    inputs.generated.push_back(packed_json("mesh.json", agent));
    if (external) {
        inputs.files.push_back({require(folder + agent.at("bin").get<std::string>()), "mesh.bin"});
    }
    for (const auto& [name, usage] : {std::pair{"albedo", ImageUsage::color},
                                     std::pair{"orm", ImageUsage::linear}}) {
        if (agent.contains(name)) {
            auto image = require(folder + agent.at(name).get<std::string>());
            // Upstream Hg keeps its one-pixel mean when a texture fetch fails to decode.
            if (std::filesystem::file_size(image.path) == 0 && agent.contains("mean")) {
                inputs.dependencies.push_back(std::move(image));
            } else {
                inputs.files.push_back({std::move(image), name, usage});
            }
        }
    }
    return inputs;
}

}
