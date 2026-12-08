#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace av::sight {

// Collection sights, ported from openVaim 1.5.0 at 91eb5be.
//
// The Collection screen has no sights tab: a sight is the per skin optical device that folds up
// from the gun's rail when a weapon aims down sights. Upstream loads one device manifest per gun
// and skin family:
//   app/site/aim-ads/reflex/gaia-runtime.mjs:13   loadSkinReflex (which skin gets which sight)
//   app/site/aim-ads/reflex/device-runtime.mjs:7  loadReflex (the shared red dot and its stems)
//   app/site/aim-ads/reflex/device-runtime.mjs:4  device pose (open, open idle, close sampling)
//   app/site/next/js/DXHU7cEs.js:32,35,182        socket, mount offset, visibility and the dot
//
// The device is parented to a gun bone (the manifests carry socket "Reflex"), except the
// headhunter and every unsighted gun, which upstream leaves to the first person graph overlay.
enum class Device {
    none,
    red_dot,
    gaia,
    prime,
    kuronami,
    primordium,
    rogue,
    evori,
    oni,
    champions,
};

// The skin rigs carry a `<flag>Reflex: true` marker and are always mounted; the shared red dot is
// only drawn on an unsinned gun that has a first person graph.
[[nodiscard]] inline bool skin_device(Device device) noexcept
{
    switch (device) {
    case Device::gaia:
    case Device::prime:
    case Device::kuronami:
    case Device::primordium:
    case Device::rogue:
    case Device::evori:
    case Device::oni:
    case Device::champions:
        return true;
    default:
        return false;
    }
}

struct Route {
    Device device{Device::none};
    std::string variant;           // key in the manifest's variants table, empty when single
    std::string manifest;          // layer path of the device JSON without its extension
    std::string binary;            // layer path of the device binary
    std::string body_texture;      // colour map; empty when the manifest embeds one
    std::string normal_texture;
    std::string emissive_texture;  // skin emissive map, empty when the device has none
    std::string orm_texture;
    std::string reticle_texture;   // Kuronami's own lens reticle mask
    bool mesh_visible{};           // upstream DXHU7cEs.js:182 device mesh rule
    bool reticle{};                // upstream DXHU7cEs.js:33 red dot fallback rule
    float mount_z{};               // upstream DXHU7cEs.js:35 rail offset in centimetres
};

// app/site/aim-ads/reflex/prime-runtime.mjs:6
[[nodiscard]] inline std::string prime_variant(std::string_view skin)
{
    if (skin == "prime-vandal") {
        return "standard";
    }
    if (skin == "prime-vandal-orange") {
        return "orange";
    }
    if (skin == "prime-vandal-blue") {
        return "blue";
    }
    if (skin == "prime-vandal-yellow") {
        return "yellow";
    }
    return {};
}

// app/site/aim-ads/reflex/rogue-runtime.mjs:9
[[nodiscard]] inline std::string rogue_variant(std::string_view skin)
{
    if (skin == "rogue-vandal") {
        return "standard";
    }
    return skin == "rogue-vandal-white" ? "white" : std::string{};
}

// app/site/aim-ads/reflex/evori-runtime.mjs:7
[[nodiscard]] inline std::string evori_variant(std::string_view skin)
{
    return skin == "evori-vandal-pink" ? "pink" : std::string{};
}

// app/site/aim-ads/reflex/gaia-runtime.mjs:22
[[nodiscard]] inline std::string gaia_variant(std::string_view skin)
{
    constexpr std::string_view prefix = "gaia-vandal-";
    if (!skin.starts_with(prefix)) {
        return {};
    }
    const auto variant = skin.substr(prefix.size());
    if (variant == "orange" || variant == "white" || variant == "blue") {
        return std::string(variant);
    }
    return {};
}

// app/site/aim-ads/reflex/kuronami-runtime.mjs:17
[[nodiscard]] inline bool kuronami_skinned(std::string_view skin) noexcept
{
    return skin == "kuronami-vandal-standard" || skin == "kuronami-vandal-black-red";
}

// app/site/aim-ads/reflex/primordium-runtime.mjs:22 (variants "base" and "cobalt")
[[nodiscard]] inline std::string primordium_variant(std::string_view skin)
{
    if (skin == "primordium-vandal") {
        return "base";
    }
    return skin == "primordium-vandal-cobalt" ? "cobalt" : std::string{};
}

[[nodiscard]] inline bool champions_skinned(std::string_view skin) noexcept
{
    return skin == "champions-vandal" || skin == "champions-vandal-mvp";
}

// app/site/aim-ads/reflex/device-runtime.mjs:7
[[nodiscard]] inline bool shared_red_dot_stem(std::string_view stem) noexcept
{
    return stem == "viewmodel" || stem == "vandal" || stem == "phantom" ||
        stem == "guardian" || stem == "odin" || stem == "ares" || stem == "spectre" ||
        stem == "stinger" || stem == "bulldog";
}

// app/site/next/js/DXHU7cEs.js:32 (__aimReflexVisible)
[[nodiscard]] inline bool native_red_dot_texture(std::string_view texture, std::string_view skin) noexcept
{
    return skin.empty() &&
        (texture == "ares.gun.png" || texture == "odin.gun.png" ||
         texture == "spectre.gun.png" || texture == "stinger.gun.png" ||
         texture == "bulldog.gun.png");
}

// app/site/next/js/DXHU7cEs.js:35 (reflexMount.position.z)
[[nodiscard]] inline float rail_mount_z(std::string_view skin, std::string_view gun_texture) noexcept
{
    struct Entry {
        std::string_view key;
        float z;
    };
    // The table is keyed on the skin id when the model has one, else on its gun texture.
    const auto key = !skin.empty() ? skin : gun_texture;
    constexpr Entry entries[] = {
        {"sakura-ares", -2.574f}, {"ares.gun.png", -2.574f},
        {"blackmarket-bulldog", -3.471f}, {"bulldog.gun.png", 0.f},
        {"prime-spectre", -2.304f}, {"spectre.gun.png", -3.004f},
        {"stinger.gun.png", 0.f},
        {"blastx-odin", -1.776f}, {"odin.gun.png", -3.976f},
    };
    const auto found = std::ranges::find(entries, key, &Entry::key);
    return found == std::end(entries) ? 0.f : found->z;
}

// One route for a first person gun. `stem` is the upstream weapon stem (viewmodel for the Vandal,
// phantom, guardian, ...), `skin` is the pack's skin id or empty, `gun_texture` is the gun diffuse
// map name and `has_ads_graph` says whether the first person graph loaded.
[[nodiscard]] inline Route route(std::string_view stem, std::string_view skin,
                                 std::string_view gun_texture, bool has_ads_graph)
{
    Route out;
    const auto gaia = gaia_variant(skin);
    const auto prime = stem == "viewmodel" ? prime_variant(skin) : std::string{};
    const auto rogue = stem == "viewmodel" ? rogue_variant(skin) : std::string{};
    const auto evori = stem == "viewmodel" ? evori_variant(skin) : std::string{};
    const auto primordium = stem == "viewmodel" ? primordium_variant(skin) : std::string{};
    const bool vandal_stem = stem == "viewmodel" || stem == "vandal";
    // app/site/aim-ads/reflex/gaia-runtime.mjs:13-22, in upstream's order.
    if (vandal_stem && champions_skinned(skin)) {
        out.device = Device::champions;
    } else if (stem == "phantom" && skin == "oni-phantom") {
        out.device = Device::oni;
    } else if (vandal_stem && kuronami_skinned(skin)) {
        out.device = Device::kuronami;
        out.variant = skin.substr(std::string_view{"kuronami-vandal-"}.size());
    } else if (primordium == "base" || primordium == "cobalt") {
        out.device = Device::primordium;
        out.variant = primordium;
    } else if (prime == "standard" || prime == "orange" || prime == "blue" || prime == "yellow") {
        out.device = Device::prime;
        out.variant = prime;
    } else if (rogue == "standard" || rogue == "white") {
        out.device = Device::rogue;
        out.variant = rogue;
    } else if (evori == "pink") {
        out.device = Device::evori;
        out.variant = evori;
    } else if (!gaia.empty()) {
        out.device = Device::gaia;
        out.variant = gaia;
    } else if (shared_red_dot_stem(stem)) {
        out.device = Device::red_dot;
    }
    if (out.device == Device::none) {
        return out;
    }
    const auto family = [&] {
        switch (out.device) {
        case Device::red_dot: return std::string{"reddot"};
        case Device::gaia: return std::string{"gaia-reflex"};
        case Device::prime: return std::string{"prime-reflex"};
        case Device::kuronami: return std::string{"kuronami-reflex"};
        case Device::primordium: return std::string{"primordium-reflex"};
        case Device::rogue: return std::string{"rogue-reflex"};
        case Device::evori: return std::string{"evori-reflex"};
        case Device::oni: return std::string{"oni-reflex"};
        case Device::champions: return std::string{"champions-2021-reflex"};
        default: return std::string{};
        }
    }();
    if (out.device == Device::red_dot) {
        out.manifest = "aim-ads/reflex/" + family;
        out.binary = out.manifest + ".bin";
    } else if (out.device == Device::champions) {
        // app/site/aim-ads/reflex/champions-runtime.mjs:6-11: Champions reuses the shared red dot
        // geometry and binary and only swaps in its own manifest and maps.
        out.manifest = "aim-viewmodel/" + family;
        out.binary = "aim-ads/reflex/reddot.bin";
    } else {
        out.manifest = "aim-viewmodel/" + family;
        out.binary = out.manifest + ".mesh.bin";
    }
    if (out.device != Device::red_dot) {
        const std::string suffix = out.variant.empty() ? "" : "-" + out.variant;
        out.body_texture = out.manifest + suffix + "-color.png";
        out.normal_texture = out.manifest + suffix + "-normal.png";
        out.orm_texture = out.manifest + suffix + "-orm.png";
    }
    if (out.device == Device::prime || out.device == Device::rogue ||
        out.device == Device::evori || out.device == Device::primordium) {
        const std::string suffix = out.variant.empty() ? "" : "-" + out.variant;
        out.emissive_texture = out.manifest + suffix + "-emissive.png";
    }
    if (out.device == Device::kuronami) {
        out.reticle_texture = out.manifest + "-reticle.png";
    }
    // app/site/next/js/DXHU7cEs.js:182 and :33.
    out.mesh_visible = skin_device(out.device) ? true
        : has_ads_graph ? skin.empty()
                        : false;
    out.reticle = !has_ads_graph && !native_red_dot_texture(gun_texture, skin);
    // app/site/next/js/DXHU7cEs.js:35: the rail table only applies without a first person graph.
    out.mount_z = skin == "blastx-phantom" ? 3.f
        : has_ads_graph ? 0.f
                        : rail_mount_z(skin, gun_texture);
    return out;
}

// app/site/next/js/DXHU7cEs.js:182 (nativeOpen = adsBlend > 0.01)
[[nodiscard]] inline bool ads_open(float ads) noexcept
{
    return ads > .01f;
}

// Tracks when the device last folded open and shut, so the open and close clips get a start time.
struct OpenState {
    bool open{};
    float open_at{-1.f};
    float close_at{-1.f};

    void update(float ads, float seconds) noexcept
    {
        const bool now_open = ads_open(ads);
        if (now_open && !open) {
            open_at = seconds;
        } else if (!now_open && open) {
            close_at = seconds;
            open_at = -1.f;
        }
        open = now_open;
    }
};

// app/site/aim-ads/reflex/device-runtime.mjs:4 (device pose)
struct Fold {
    enum class Clip { bind, open, idle, close } clip{Clip::bind};
    float time{};
};

// A folding device plays its open clip once, holds openIdle at frame zero, then plays close when the
// aim released. Without clips (Kuronami) the caller swaps the open and bind poses instead.
[[nodiscard]] inline Fold fold(float seconds, bool open, float open_at, float close_at,
                               float open_duration, float close_duration) noexcept
{
    if (open && open_at >= 0.f) {
        const float age = seconds - open_at;
        if (open_duration > 0.f && age < open_duration) {
            return {Fold::Clip::open, std::max(0.f, age)};
        }
        return {Fold::Clip::idle, 0.f};
    }
    if (close_at >= 0.f) {
        const float age = seconds - close_at;
        if (close_duration > 0.f && age >= 0.f && age < close_duration) {
            return {Fold::Clip::close, age};
        }
    }
    return {};
}

// app/site/aim-ads/reflex/gaia-runtime.mjs:103: the crystal sight and projector fade in over .25 s.
[[nodiscard]] inline float gaia_fade(float open_at, float seconds) noexcept
{
    if (open_at < 0.f) {
        return 0.f;
    }
    return std::min(1.f, std::max(0.f, seconds - open_at) / .25f);
}

// The device pack carries every file a routed sight needs beside the viewmodel packs, so a
// release build shows the device without the upstream folder (content/sights/<id>.pack).
struct DevicePack {
    std::string id;
    std::vector<std::string> files;
};

[[nodiscard]] inline std::string pack_id(const Route& route)
{
    auto name = route.manifest;
    if (const auto slash = name.find_last_of('/'); slash != std::string::npos) {
        name.erase(0, slash + 1);
    }
    return route.variant.empty() ? name : name + "-" + route.variant;
}

[[nodiscard]] inline std::vector<std::string> pack_files(const Route& route)
{
    std::vector<std::string> files;
    if (route.manifest.empty()) {
        return files;
    }
    files.push_back(route.manifest + ".json");
    files.push_back(route.binary);
    for (const auto* texture : {&route.body_texture, &route.normal_texture,
                                &route.orm_texture, &route.emissive_texture,
                                &route.reticle_texture}) {
        if (!texture->empty()) {
            files.push_back(*texture);
        }
    }
    return files;
}

// Every device a skin can route to, in the order gaia-runtime.mjs loadSkinReflex checks them.
// Duplicate packs (the shared red dot serves several guns) are kept once.
[[nodiscard]] inline std::vector<DevicePack> device_packs()
{
    struct Skin {
        std::string_view stem;
        std::string_view skin;
    };
    constexpr Skin skins[] = {
        {"ares", ""}, {"odin", ""}, {"spectre", ""}, {"stinger", ""}, {"bulldog", ""},
        {"viewmodel", "gaia-vandal-orange"},
        {"viewmodel", "gaia-vandal-white"},
        {"viewmodel", "gaia-vandal-blue"},
        {"viewmodel", "prime-vandal"},
        {"viewmodel", "prime-vandal-orange"},
        {"viewmodel", "prime-vandal-blue"},
        {"viewmodel", "prime-vandal-yellow"},
        {"viewmodel", "kuronami-vandal-standard"},
        {"viewmodel", "kuronami-vandal-black-red"},
        {"viewmodel", "primordium-vandal"},
        {"viewmodel", "primordium-vandal-cobalt"},
        {"viewmodel", "rogue-vandal"},
        {"viewmodel", "rogue-vandal-white"},
        {"viewmodel", "evori-vandal-pink"},
        {"phantom", "oni-phantom"},
        {"viewmodel", "champions-vandal"},
        {"viewmodel", "champions-vandal-mvp"},
    };
    std::vector<DevicePack> packs;
    for (const auto& entry : skins) {
        const auto device_route = route(entry.stem, entry.skin, "", true);
        if (device_route.device == Device::none) {
            continue;
        }
        DevicePack pack{pack_id(device_route), pack_files(device_route)};
        if (pack.id.empty() || pack.files.empty()) {
            continue;
        }
        if (std::ranges::none_of(packs, [&](const DevicePack& known) {
                return known.id == pack.id;
            })) {
            packs.push_back(std::move(pack));
        }
    }
    return packs;
}

} // namespace av::sight
