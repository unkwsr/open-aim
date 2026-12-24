#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <cmath>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace av::agents::cosmetic {
struct Surface {
    unsigned first{}, count{};
    std::string albedo, normal, orm;
    std::array<float, 4> color{1,1,1,1};
    float normal_y{1}, cutoff{};
    bool two_sided{}, blend{};
};
struct Skin {
    std::string id, weapon, grip, asset, source_type, source_stem;
    std::uint64_t source_key{};
    bool preview{}; // Selected by the file being loaded, not by descriptor fields.
    bool crouch_idle_when_moving{}; // Verified preview sword clearance constraint.
    std::map<unsigned,std::string> joints;
    std::vector<Surface> parts;
};
using Catalog = std::map<std::string,Skin,std::less<>>;
inline bool id_ok(std::string_view s)
{
    return !s.empty() && s.size() <= 96 &&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == s.npos;
}
inline void check(bool valid) { if (!valid) throw std::runtime_error("Invalid 3P skin descriptor"); }
inline bool texture_key(std::string_view v)
{
    return v.size() <= 300 && v.find_first_of("\\:") == v.npos && v.find("..") == v.npos &&
           (v.empty() || (v.front() != '/' && v.back() != '/'));
}
inline Catalog parse_catalog(const nlohmann::json& j, bool preview = false)
{
    Catalog result;
    check(j.at("version") == 1);
    const auto& entries = j.at("entries");
    check(entries.is_array() && entries.size() <= 1024);
    std::set<std::string,std::less<>> seen;
    for (const auto& e : entries) {
        if (!e.is_object() || !e.contains("id") || !e.at("id").is_string()) continue;
        const auto key = e.at("id").get<std::string>();
        if (!id_ok(key)) continue;
        if (!seen.insert(key).second) { result.erase(key); continue; }
        try {
            Skin s;
            s.preview = preview;
            s.id = e.at("id").get<std::string>(); s.weapon = e.at("weapon").get<std::string>();
            s.grip = e.value("grip", std::string{}); s.asset = e.at("asset").get<std::string>();
            const auto& src = e.at("source");
            s.source_type = src.at("type").get<std::string>(); s.source_stem = src.at("stem").get<std::string>();
            s.source_key = e.at("sourceKey").get<std::uint64_t>();
            check(id_ok(s.id) && id_ok(s.weapon) && id_ok(s.source_stem) && e.at("sourceKey").is_number_unsigned() &&
                  (s.source_type == "viewmodels" || s.source_type == "custom" || s.source_type == "customOverride") &&
                  s.source_key != 0 &&
                  s.asset.ends_with(".mesh") && id_ok(std::string_view(s.asset).substr(0,s.asset.size()-5)));
            if (s.source_type == "customOverride") {
                const auto sep = s.id.rfind("--");
                check(sep != s.id.npos && sep > 0 && sep + 2 < s.id.size() &&
                      s.id.substr(0, sep) == s.source_stem);
            }
            static const std::set<std::string,std::less<>> grips{"","Aggressive","Aggressive_Staff","Fury","Macaron","Tactical"};
            check(grips.contains(s.grip) && (s.weapon == "melee" || s.grip.empty()));
            if (e.contains("crouchIdleWhenMoving")) {
                check(e.at("crouchIdleWhenMoving").is_boolean());
                s.crouch_idle_when_moving = e.at("crouchIdleWhenMoving").get<bool>();
                check(!s.crouch_idle_when_moving || (preview && s.weapon == "melee" && s.grip == "Aggressive"));
            }
            const auto& names = e.at("joints");
            check(names.is_object() && !names.empty() && names.size() <= 256);
            for (auto it = names.begin(); it != names.end(); ++it) {
                const auto& key = it.key();
                check(!key.empty() && key.size() <= 3 && key.find_first_not_of("0123456789") == key.npos);
                const auto i = std::stoul(key); const auto name = it->get<std::string>();
                check(i < 256 && name.starts_with("gun/") && name.size() <= 128 &&
                      s.joints.emplace(static_cast<unsigned>(i), name).second);
            }
            const auto& parts = e.at("parts"); check(parts.is_array() && !parts.empty() && parts.size() <= 32);
            for (const auto& p : parts) {
                Surface a;
                a.first = p.at("first").get<unsigned>(); a.count = p.at("count").get<unsigned>();
                check(a.count && a.count % 3 == 0 && p.at("socket") == "right");
                const auto& m = p.at("map"); check(m.is_object());
                a.albedo = m.value("albedo", std::string{}); a.normal = m.value("normal", std::string{});
                a.orm = m.value("orm", std::string{});
                check(texture_key(a.albedo) && texture_key(a.normal) && texture_key(a.orm));
                if (p.contains("color")) a.color = p.at("color").get<std::array<float,4>>();
                check(!a.albedo.empty() || p.contains("color"));
                for (float v : a.color) check(std::isfinite(v) && v >= 0 && v <= 1);
                a.normal_y = p.value("normalScaleY",1.f); a.cutoff = p.value("alphaCutoff",0.f);
                a.two_sided = p.value("doubleSided",false);
                a.blend = p.value("blend",false);
                check((a.normal_y == 1 || a.normal_y == -1) && std::isfinite(a.cutoff) && a.cutoff >= 0 && a.cutoff <= 1);
                s.parts.push_back(std::move(a));
            }
            result.emplace(key,std::move(s));
        } catch (const nlohmann::json::exception&) {
            // Optional broken entry, not a reason to lose unrelated skins.
        } catch (const std::runtime_error&) {
        }
    }
    return result;
}
inline void append_preview(Catalog& active, const nlohmann::json& j)
{
    auto extra = parse_catalog(j, true); // Reject a bad file before touching the known-good catalog.
    active.merge(extra); // An exact-presentation entry always wins over a preview of the same ID.
}
} // namespace av::agents::cosmetic
