#include "collection_catalog.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/json.hpp"

#include <algorithm>
#include <format>
#include <string>

namespace aimval {
namespace fs = std::filesystem;
namespace {

bool has_viewmodel_pack(const fs::path& data_root, std::string_view skin_id)
{
    if (skin_id.empty()) {
        return false;
    }
    const fs::path file = fs::path("viewmodels") / (std::string(skin_id) + ".pack");
    for (auto dir = data_root; !dir.empty(); dir = dir.parent_path()) {
        std::error_code ec;
        if (fs::is_regular_file(av::pack_root(dir) / file, ec)) {
            return true;
        }
        if (av::FileLayers::from_content(dir).resolve(fs::path("content") / file)) {
            return true;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    return false;
}

}

// Port: open-aim app/collection.js:12-77 and app/agent-picker.js:10-18 @f74986c.
CollectionCatalog CollectionCatalog::load(const fs::path& data_root)
{
    CollectionCatalog catalog;
    const auto local = av::FileLayers::upward(data_root);
    const auto add_skin = [&](WeaponCollection& weapon, SkinItem item) {
        const auto asset = "aim-ui/collection/" + weapon.id + "--" + item.id;
        for (auto dir = data_root; !dir.empty(); dir = dir.parent_path()) {
            const auto layers = av::FileLayers::from_content(dir);
            if (layers.resolve(asset + ".webp")) {
                item.image_asset = "/" + asset + ".webp";
                break;
            }
            if (layers.resolve(asset + ".png")) {
                item.image_asset = "/" + asset + ".png";
                break;
            }
            if (dir == dir.root_path()) {
                break;
            }
        }
        const auto id = item.id == "default"
            ? (weapon.id == "melee" ? std::string("knife") : weapon.id) : item.id;
        item.has_pack = has_viewmodel_pack(data_root, id) ||
            (item.id == weapon.fallback_skin && local.resolve("content/aim-viewmodel/" + id + ".pack").has_value());
        weapon.skins.push_back(std::move(item));
    };

    const auto make_weapon = [&](std::string id, std::string label, std::string fallback,
                                 std::initializer_list<SkinItem> items) {
        WeaponCollection wc{std::move(id), std::move(label), std::move(fallback), {}};
        for (const auto& item : items) {
            add_skin(wc, item);
        }
        catalog.weapons.push_back(std::move(wc));
    };

    make_weapon("vandal", "Vandal", "default-vandal", {
        {"default-vandal", "Vandal", "", "", ""},
        {"champions-vandal", "Champions 2021 Vandal", "champions-vandal", "Normal", ""},
        {"champions-vandal-mvp", "Champions 2021 Vandal", "champions-vandal", "MVP", ""},
        {"vct-2025-vandal", "VCT 2025 Vandal", "", "", ""},
        {"rgx-vandal-yellow", "RGX 11z Pro Vandal", "rgx", "Yellow", "#f2c200"},
        {"rgx-vandal-blue", "RGX 11z Pro Vandal", "rgx", "Blue", "#2f7bff"},
        {"gaia-vandal-orange", "Gaia's Vengeance Vandal", "gaia", "Orange", "#e2551d"},
        {"gaia-vandal-white", "Gaia's Vengeance Vandal", "gaia", "White", "#e9ecf2"},
        {"gaia-vandal-blue", "Gaia's Vengeance Vandal", "gaia", "Blue", "#36bde9"},
        {"primordium-vandal", "Primordium Vandal", "primordium", "Base", "#c9a45a"},
        {"primordium-vandal-cobalt", "Primordium Vandal", "primordium", "Cobalt", "#3e64d8"},
        {"kuronami-vandal-standard", "Kuronami Vandal", "kuronami-vandal", "Standard", "#306a93"},
        {"kuronami-vandal-black-red", "Kuronami Vandal", "kuronami-vandal", "Black", "#8f343b"},
        {"prime-vandal", "Prime Vandal", "prime-vandal", "Standard", "#4f5dff"},
        {"prime-vandal-orange", "Prime Vandal", "prime-vandal", "Orange", "#e86a33"},
        {"prime-vandal-blue", "Prime Vandal", "prime-vandal", "Blue", "#3fff99"},
        {"prime-vandal-yellow", "Prime Vandal", "prime-vandal", "Yellow", "#f4d654"},
        {"singularity-vandal", "Singularity Vandal", "", "", ""},
        {"rogue-vandal-white", "Rogue Vandal", "rogue-vandal", "White", "#e9eef2"},
        {"rogue-vandal", "Rogue Vandal", "rogue-vandal", "Standard", "#26282c"},
        {"evori-vandal-pink", "Evori Dreamwings Vandal", "evori-vandal", "Pink", "#f0a6d8"},
        {"solarstride-vandal-blue", "Solarstride Vandal", "solarstride-vandal", "Blue", "#4b55c8"},
        {"solarstride-vandal-purple", "Solarstride Vandal", "solarstride-vandal", "Purple", "#d8338f"},
        {"prelude-vandal", "Prelude to Chaos Vandal", "prelude-vandal", "Purple", "#b502ff"},
    });
    make_weapon("phantom", "Phantom", "default", {
        {"default", "Phantom", "", "", ""},
        {"blastx-phantom", "BlastX Phantom", "", "", ""},
        {"oni-phantom", "Oni Phantom", "", "", ""},
        {"mystbloom-phantom", "Mystbloom Phantom", "mystbloom-phantom", "Pink", "#e86fb4"},
        {"mystbloom-phantom-blue", "Mystbloom Phantom", "mystbloom-phantom", "Blue", "#4f8ff7"},
        {"mystbloom-phantom-orange", "Mystbloom Phantom", "mystbloom-phantom", "Orange", "#f08a3c"},
        {"mystbloom-phantom-purple", "Mystbloom Phantom", "mystbloom-phantom", "Purple", "#9d62e8"},
        {"recon-phantom", "Recon Phantom", "recon", "Base", "#d9cfb4"},
        {"recon-phantom-red", "Recon Phantom", "recon", "Red Camo", "#b8303a"},
        {"helix-phantom-purple", "Helix Phantom", "", "", ""},
    });
    make_weapon("sheriff", "Sheriff", "default", {
        {"default", "Sheriff", "", "", ""},
        {"singularity-sheriff", "Singularity Sheriff", "", "", ""},
        {"arcane-sheriff", "Arcane Sheriff", "", "", ""},
        {"kuronami-sheriff-white", "Kuronami Sheriff", "kuronami-sheriff", "White", "#e8edf0"},
        {"kuronami-sheriff-black-red", "Kuronami Sheriff", "kuronami-sheriff", "Black/Red", "#54272d"},
    });
    make_weapon("guardian", "Guardian", "default", {
        {"default", "Guardian", "", "", ""},
        {"prime-guardian", "Prime Guardian", "", "", ""},
    });
    make_weapon("operator", "Operator", "default", {
        {"default", "Operator", "", "", ""},
        {"rogue-operator", "Rogue Operator", "", "", ""},
    });
    make_weapon("ghost", "Ghost", "default", {
        {"default", "Ghost", "", "", ""},
        {"smite-ghost", "Smite Ghost", "", "", ""},
        {"phaseguard-ghost", "Phaseguard Ghost", "", "", ""},
    });

    WeaponCollection melee{"melee", "Melee", "default", {}};
    for (const auto& item : {
             SkinItem{"default", "Tactical Knife", "", "", ""},
             SkinItem{"blackmarket-butterfly", "Black Market Butterfly Knife", "", "", ""},
             SkinItem{"prime-axe", "Prime Axe", "", "", ""},
             SkinItem{"soulstrife", "Soulstrife Scythe", "", "", ""},
             SkinItem{"kuronami", "Kuronami no Yaiba", "", "", ""},
             SkinItem{"xenohunter-knife", "Xenohunter Knife", "", "", ""},
             SkinItem{"champions-2024-blade", "Champions 2024 Blade", "", "", ""},
             SkinItem{"half-life-crowbar", "Half Life Crowbar", "", "", ""},
             SkinItem{"damascus-karambit", "Champions 2021 Karambit", "champions-2021-karambit", "Normal", ""},
             SkinItem{"champions-2021-karambit-mvp", "Champions 2021 Karambit", "champions-2021-karambit", "MVP", ""},
         }) {
        add_skin(melee, item);
    }
    const std::array<std::array<const char*, 3>, 5> sigils{{
        {"standard", "Standard", "#ebd2a2"},
        {"purple-red", "CN", "#a72c64"},
        {"pacific", "Pacific", "#1ebca8"},
        {"americas", "Americas", "#dd542b"},
        {"green", "EMEA", "#87b623"},
    }};
    for (const auto& [color, label, swatch] : sigils) {
        const std::string base_id = std::string("vct-2026-sigil-") + color;
        add_skin(melee, {base_id, "VCT 2026 Sigil", "vct-2026-sigil", label, swatch});
        add_skin(melee, {base_id + "-mvp", "VCT 2026 Sigil", "vct-2026-sigil",
                         std::string(label) + " MVP", ""});
    }
    const std::array<std::array<const char*, 3>, 5> karambits2025{{
        {"standard", "Standard", "#d7c295"},
        {"cn", "CN", "#a72c64"},
        {"pacific", "Pacific", "#1ea7b8"},
        {"americas", "Americas", "#c2402a"},
        {"emea", "EMEA", "#87a06a"},
    }};
    for (const auto& [color, label, swatch] : karambits2025) {
        const std::string base_id = std::string("vct-2025-karambit-") + color;
        add_skin(melee, {base_id, "VCT 2025 Karambit", "vct-2025-karambit", label, swatch});
        add_skin(melee, {base_id + "-mvp", "VCT 2025 Karambit", "vct-2025-karambit",
                         std::string(label) + " MVP", ""});
    }
    for (const auto& item : {
             SkinItem{"prime-kunai", "Prime Kunai", "prime-kunai", "Blue", "#4f63ff"},
             SkinItem{"prime-kunai-orange", "Prime Kunai", "prime-kunai", "Orange", "#ff6a1f"},
             SkinItem{"prime-kunai-cyan", "Prime Kunai", "prime-kunai", "Cyan", "#17e3b0"},
             SkinItem{"prime-kunai-yellow", "Prime Kunai", "prime-kunai", "Yellow", "#ffc21a"},
         }) {
        add_skin(melee, item);
    }
    for (const auto& item : {
             SkinItem{"phaseguard-splitter", "Phaseguard Splitter", "phaseguard-splitter", "Orange", "#ff6817"},
             SkinItem{"phaseguard-splitter-blue", "Phaseguard Splitter", "phaseguard-splitter", "Blue", "#2160ff"},
             SkinItem{"phaseguard-splitter-black", "Phaseguard Splitter", "phaseguard-splitter", "Black", "#44bf2f"},
             SkinItem{"phaseguard-splitter-gold", "Phaseguard Splitter", "phaseguard-splitter", "Gold", "#d99414"},
         }) {
        add_skin(melee, item);
    }
    // port: open-aim app/collection.js:100-103 (naru-kami-v1) @91eb5be
    for (const auto& item : {
             SkinItem{"naru-kami", "Kuronami Naru-Kami", "naru-kami", "Standard", "#2d6cff"},
             SkinItem{"naru-kami-purple", "Kuronami Naru-Kami", "naru-kami", "Purple", "#5b4bd6"},
             SkinItem{"naru-kami-white", "Kuronami Naru-Kami", "naru-kami", "White", "#d9e2f2"},
             SkinItem{"naru-kami-black", "Kuronami Naru-Kami", "naru-kami", "Black", "#20232b"},
         }) {
        add_skin(melee, item);
    }
    catalog.weapons.push_back(std::move(melee));

    // Merge local / VFX registry skins from data/skins/registry.json (e.g. Prelude to Chaos Vandal).
    std::error_code ec;
    const auto registry_path = data_root / "skins" / "registry.json";
    if (fs::is_regular_file(registry_path, ec)) {
        try {
            const auto doc = av::read_json(registry_path);
            if (doc.contains("skins") && doc["skins"].is_array()) {
                for (const auto& entry : doc["skins"]) {
                    const std::string weapon_id = entry.value("weapon", "");
                    const std::string family = entry.value("family", "");
                    const std::string name = entry.value("name", "");
                    if (weapon_id.empty() || name.empty() || !entry.contains("variants") ||
                        !entry["variants"].is_array()) {
                        continue;
                    }
                    auto it = std::ranges::find(catalog.weapons, weapon_id, &WeaponCollection::id);
                    if (it == catalog.weapons.end()) {
                        continue;
                    }
                    for (const auto& variant : entry["variants"]) {
                        const std::string id = variant.value("id", "");
                        if (id.empty()) {
                            continue;
                        }
                        if (std::ranges::any_of(it->skins, [&](const SkinItem& s) { return s.id == id; })) {
                            continue;
                        }
                        if (!has_viewmodel_pack(data_root, id)) {
                            continue;
                        }
                        SkinItem item;
                        item.id = id;
                        item.name = name;
                        item.family = family;
                        item.variant = variant.value("label", "");
                        item.swatch = variant.value("swatch", "");
                        item.local_vfx = true;
                        add_skin(*it, std::move(item));
                    }
                }
            }
        } catch (const std::exception&) {
            // Leave the base catalog intact if registry.json is invalid.
        }
    }

    // The desktop has already validated these folder entries.
    for (const auto& [id, skin] : av::custom_skins::catalog) {
        auto wc = std::ranges::find(catalog.weapons, skin.weapon, &WeaponCollection::id);
        if (wc == catalog.weapons.end() ||
            std::ranges::find(wc->skins, id, &SkinItem::id) != wc->skins.end()) continue;
        try {
            const auto doc = av::read_json(skin.folder / "manifest.json");
            SkinItem item;
            item.id = id;
            item.name = doc.at("name").get<std::string>();
            item.has_pack = fs::is_regular_file(skin.folder / "viewmodel" / (skin.base_id + ".pack"));
            item.local_vfx = skin.vfx;
            if (!skin.overlay.empty()) {
                const auto variant = av::read_json(skin.overlay / "variant.json");
                item.family = "custom:" + skin.base_id;
                item.variant = variant.value("name", "");
                item.swatch = variant.value("swatch", "");
            } else if (fs::is_directory(skin.folder / "variants")) {
                item.family = "custom:" + skin.base_id;
                item.variant = "Standard";
                item.swatch = doc.value("swatch", "");
            }
            if (item.has_pack) wc->skins.push_back(std::move(item));
        } catch (const std::exception&) {
            // A deleted or unreadable optional folder cannot disable the stock catalog.
        }
    }
    catalog.agents = {
        {"jett", "Jett", "Duelist", "/local/loading/faces/jett.png", {
            {"ability3", "Tailwind"}, {"ability2", "Updraft"},
            {"ability1", "Cloudburst"}, {"ultimate", "Blade Storm"},
        }},
        {"neon", "Neon", "Duelist", "/local/loading/faces/neon.png", {
            {"ability3", "High Gear"}, {"ads", "Slide"},
        }},
        {"chamber", "Chamber", "Sentinel", "/local/loading/faces/chamber.png", {
            {"ability2", "Headhunter"}, {"ultimate", "Tour de Force"},
        }},
        {"cypher", "Cypher", "Sentinel", "/local/loading/faces/cypher.png", {
            {"ability1", "Trapwire"}, {"ability2", "Cyber Cage"}, {"ability3", "Spycam"},
        }},
    };
    return catalog;
}

const WeaponCollection* CollectionCatalog::find_weapon(std::string_view id) const
{
    for (const auto& weapon : weapons) {
        if (weapon.id == id) {
            return &weapon;
        }
    }
    return nullptr;
}

const AgentInfo* CollectionCatalog::find_agent(std::string_view id) const
{
    for (const auto& agent : agents) {
        if (agent.id == id) {
            return &agent;
        }
    }
    return nullptr;
}

}
