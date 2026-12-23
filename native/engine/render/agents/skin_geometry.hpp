#pragma once

#include "agent_data.hpp"
#include "skin_catalog.hpp"
#include <bit>
#include <cstring>

namespace av::agents::cosmetic {
struct Geometry { std::vector<Vertex> vertices; std::vector<std::uint16_t> indices; };

inline bool matches_equipment(const Skin& skin, std::string_view requested,
                              std::string_view equipment, unsigned start,
                              std::span<const std::string> names)
{
    // An unavailable S0 pack can resolve to another stock weapon. Many such
    // rigs share gun/Root at the same slot, so names alone cannot identify it.
    if (skin.weapon != requested || equipment != requested) return false;
    for (const auto& [i, name] : skin.joints)
        if (i < start || i >= names.size() || names[i] != name) return false;
    return true;
}

// Little endian, independent of glm alignment: 8 floats, 4 u8 bone IDs, 4 u8 weights.
inline Geometry unpack_geometry(std::span<const std::byte> bytes, const Skin& skin)
{
    static_assert(std::endian::native == std::endian::little);
    check(bytes.size() >= 16 && std::memcmp(bytes.data(),"AIM3PSK1",8) == 0);
    std::uint32_t nv{}, ni{};
    std::memcpy(&nv,bytes.data()+8,4); std::memcpy(&ni,bytes.data()+12,4);
    check(nv && nv <= 65536 && ni && ni <= 1500000 && ni % 3 == 0 &&
          bytes.size() == 16ull + nv*40ull + ni*2ull);
    Geometry out; out.vertices.resize(nv); out.indices.resize(ni);
    const auto* cur = bytes.data()+16;
    for (auto& v : out.vertices) {
        std::array<float,8> f; std::array<std::uint8_t,4> weights;
        std::memcpy(f.data(),cur,32); std::memcpy(v.joints.data(),cur+32,4);
        std::memcpy(weights.data(),cur+36,4); cur+=40;
        for (auto x : f) check(std::isfinite(x));
        v.position={f[0],f[1],f[2]}; v.normal={f[3],f[4],f[5]}; v.uv={f[6],f[7]};
        unsigned sum=0;
        for (int j=0;j<4;++j) {
            sum+=weights[j]; v.weights[j]=weights[j]/255.f;
            check(!weights[j] || skin.joints.contains(v.joints[j]));
        }
        check(sum == 255);
    }
    std::memcpy(out.indices.data(),cur,ni*2ull);
    for (auto i : out.indices) check(i < nv);
    std::size_t next = 0;
    for (const auto& p : skin.parts) {
        check(p.first == next && p.count <= ni-next); next+=p.count;
    }
    check(next == ni); return out;
}
} // namespace av::agents::cosmetic
