#include "sources.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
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
        return parse_table(source, start + 4);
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

template<class T>
void append_bytes(std::vector<std::byte>& out, const T& value)
{
    const auto offset = out.size();
    out.resize(offset + sizeof(T));
    std::memcpy(out.data() + offset, &value, sizeof(T));
}

template<class T>
T read_value(std::span<const std::byte> data, std::size_t offset)
{
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

std::int16_t pack_i16(float value)
{
    return static_cast<std::int16_t>(std::clamp<long>(std::lround(value), -32767L, 32767L));
}

std::uint16_t pack_u16(float value)
{
    return static_cast<std::uint16_t>(std::clamp<long>(std::lround(value), 0L, 65535L));
}

// Upstream 91eb5be base/aim-weapons/ghost.json and aim-viewmodel/ghost.json place the
// Trigger at the shared attachment offset; use that convention for missing 3P meshes.
std::set<std::string> build_weapon_from_viewmodel(
    const std::string& weapon_id, const json& vm, std::span<const std::byte> vm_bytes,
    json& mesh_json, std::vector<std::byte>& mesh_bin)
{
    constexpr float pos_scale = 10.f;
    constexpr float uv_max = 2.f;
    std::array<double, 3> attach_t{0.0, 0.0, 0.0};
    if (vm.contains("gun") && vm.at("gun").contains("skeleton")) {
        const auto& skel = vm.at("gun").at("skeleton");
        const auto& names = skel.at("names");
        const auto& t = skel.at("t");
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names.at(i) == "Trigger" && i * 3 + 2 < t.size()) {
                attach_t = {-t.at(i * 3).get<double>(),
                            t.at(i * 3 + 1).get<double>() - 4.376,
                            8.862 - t.at(i * 3 + 2).get<double>()};
                break;
            }
        }
    }
    const auto gun_texture = vm.at("gun").contains("texture") && vm.at("gun").at("texture").is_string()
        ? vm.at("gun").at("texture").get<std::string>()
        : std::string{};
    const auto& offsets = vm.at("offsets");
    json parts = json::array();
    std::set<std::string> textures;
    for (const char* part_name : {"gun", "magazine", "scope", "silencer"}) {
        if (!vm.contains(part_name) || !vm.at(part_name).is_object()) {
            continue;
        }
        const std::string mesh_key = std::string(part_name) + ".mesh";
        if (!offsets.contains(mesh_key)) {
            continue;
        }
        const auto& spec = vm.at(part_name);
        const auto count = spec.at("verts").get<std::uint32_t>();
        const auto tris = spec.at("tris").get<std::uint32_t>();
        const auto offset = offsets.at(mesh_key).at(0).get<std::size_t>();
        const auto size = offsets.at(mesh_key).at(1).get<std::size_t>();
        if (offset > vm_bytes.size() || size > vm_bytes.size() - offset ||
            size < std::size_t(count) * 40 + std::size_t(tris) * 6) {
            throw std::runtime_error("Invalid viewmodel mesh range for 3P weapon " + weapon_id);
        }
        const std::span<const std::byte> section = vm_bytes.subspan(offset, size);
        const auto pos_off = static_cast<std::uint32_t>(mesh_bin.size());
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto p = read_value<std::array<float, 3>>(section, std::size_t(i) * 12);
            append_bytes(mesh_bin, std::array<std::int16_t, 3>{
                pack_i16(p[0] * pos_scale), pack_i16(-p[1] * pos_scale), pack_i16(p[2] * pos_scale)});
        }
        const auto nrm_off = static_cast<std::uint32_t>(mesh_bin.size());
        const auto nrm_src = std::size_t(count) * 12;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto n = read_value<std::array<float, 3>>(section, nrm_src + std::size_t(i) * 12);
            append_bytes(mesh_bin, std::array<std::int16_t, 3>{
                pack_i16(n[0] * 32767.f), pack_i16(-n[1] * 32767.f), pack_i16(n[2] * 32767.f)});
        }
        const auto uv_off = static_cast<std::uint32_t>(mesh_bin.size());
        const auto uv_src = std::size_t(count) * 24;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto uv = read_value<std::array<float, 2>>(section, uv_src + std::size_t(i) * 8);
            const float u = std::clamp(uv[0], 0.f, uv_max) / uv_max;
            const float v = std::clamp(uv[1], 0.f, uv_max) / uv_max;
            append_bytes(mesh_bin, std::array<std::uint16_t, 2>{
                pack_u16(u * 65535.f), pack_u16(v * 65535.f)});
        }
        const auto idx_off = static_cast<std::uint32_t>(mesh_bin.size());
        const auto idx_src = std::size_t(count) * 40;
        const auto idx_bytes = std::size_t(tris) * 6;
        mesh_bin.insert(mesh_bin.end(), section.begin() + idx_src, section.begin() + idx_src + idx_bytes);
        const auto tex = spec.contains("texture") && spec.at("texture").is_string()
            ? spec.at("texture").get<std::string>()
            : gun_texture;
        if (!tex.empty()) {
            textures.insert(tex);
        }
        parts.push_back({
            {"name", part_name},
            {"texture", tex.empty() ? json(nullptr) : json(tex)},
            {"verts", count},
            {"tris", tris},
            {"pos", pos_off},
            {"nrm", nrm_off},
            {"uv", uv_off},
            {"idx", idx_off},
        });
    }
    mesh_json = {
        {"source", weapon_id},
        {"attach", {{"t", attach_t}, {"q", {0.5, -0.5, 0.5, 0.5}}}},
        {"posScale", pos_scale},
        {"uvMax", uv_max},
        {"parts", std::move(parts)},
    };
    return textures;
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
    for (const auto* weapon : {"warden", "bandit"}) {
        const std::string stem = std::string("aim-viewmodel/") + weapon;
        if (resolve(stem + ".json") && resolve(stem + ".bin")) {
            ids.insert(std::string("weapon-") + weapon);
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
        const auto weapon_id = id.substr(7);
        const auto stem = "aim-weapons/" + weapon_id;
        std::set<std::string> textures;
        if (auto manifest = resolve(stem + ".json")) {
            const auto weapon = read_json(manifest->path);
            inputs.files.push_back({std::move(*manifest), "mesh.json"});
            inputs.files.push_back({require(stem + ".bin"), "mesh.bin"});
            for (const auto& part : weapon.at("parts")) {
                if (part.contains("texture") && part.at("texture").is_string()) {
                    textures.insert(part.at("texture").get<std::string>());
                }
            }
        } else {
            auto vm_manifest = require("aim-viewmodel/" + weapon_id + ".json");
            auto vm_bin = require("aim-viewmodel/" + weapon_id + ".bin");
            const auto vm = read_json(vm_manifest.path);
            const auto vm_bytes = assets::read_asset_bytes(vm_bin.path);
            inputs.dependencies.push_back(std::move(vm_manifest));
            inputs.dependencies.push_back(std::move(vm_bin));
            json mesh_json;
            std::vector<std::byte> mesh_bin;
            textures = build_weapon_from_viewmodel(weapon_id, vm, vm_bytes, mesh_json, mesh_bin);
            inputs.generated.push_back(packed_json("mesh.json", mesh_json));
            inputs.generated.push_back({"mesh.bin", std::move(mesh_bin)});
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
