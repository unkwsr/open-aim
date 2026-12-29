#include "av/core/custom_skins.hpp"
#include "av/core/skin_levels.hpp"
#include "av/core/stock_guns.hpp"
#include "av/core/path_text.hpp"
#include "av/audio/bank.hpp"
#include "av/audio/ability_cues.hpp"
#include "av/core/json.hpp"
#include "av/core/kill_stage.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <exception>
#include <glm/geometric.hpp>
#include <numbers>
#include <set>
#include <unordered_map>
#include <sstream>

namespace av::audio {
namespace {

struct Skin {
    std::string_view weapon, id, directory, fire, kill_extension;
    float fire_gain, kill_gain;
    unsigned variants = 1;
    std::string_view kill_directory = {};
    std::string_view fire_extension = ".wav";
};

// Upstream app/local-customization.js:31-73,91-157 @ f74986c.
constexpr Skin skins[] = {
    {"vandal", "rgx-vandal-", "rgx-vandal-yellow", "fire", ".wav", .46f, .46f},
    {"vandal", "gaia-vandal-", "gaia-vandal-orange", "fire", ".mp3", .55f, .65f},
    {"vandal", "champions-vandal", "champions-vandal", "fire", ".mp3", .75f, .65f},
    {"vandal", "primordium-vandal", "primordium-vandal", "fire", ".mp3", .65f, .65f},
    {"vandal", "kuronami-vandal-", "kuronami-vandal-white", "fire", ".mp3", .8f, .65f, 5},
    {"vandal", "prime-vandal", "prime-vandal", "fire", ".wav", .75f, .65f, 5},
    {"vandal", "singularity-vandal", "singularity-vandal", "fire", ".wav", .75f, .65f, 5},
    {"vandal", "rogue-vandal", "rogue-vandal", "fire", ".mp3", .75f, .52f, 5, "rogue-operator"},
    {"vandal", "evori-vandal-pink", "evori-vandal", "fire", ".wav", .75f, .65f, 5},
    {"vandal", "solarstride-vandal", "solarstride-vandal", "fire", ".wav", .75f, .65f, 5},
    {"vandal", "prelude-vandal", "prelude-vandal", "fire", ".mp3", .75f, .65f, 5},
    {"vandal", "vct-2025-vandal", "vct-2025-vandal", "fire", ".mp3", .75f, .65f, 5},
    // PR 44 (fan-audio.js __aimVandalAudio.fire, local-customization.js playSkinKill): both Holo
    // Meridian levels fire fire1..5 (+ tail); only Level 2 has its own kill set.
    {"vandal", "holo-meridian-level-2", "holo-meridian", "fire", ".wav", .76f, .65f, 5},
    {"vandal", "holo-meridian", "holo-meridian", "fire", "", .76f, .65f, 5},
    // pr52-legion-v1 (open-aim PR 52 local-customization.js): Aemondir Vandal and its colors fire
    // fire1..5 at .73 and kill with kill1..5 at .65.
    {"vandal", "legion-vandal", "legion-vandal", "fire", ".wav", .73f, .65f, 5},
    {"phantom", "blastx-phantom", "blastx-phantom", "fire", ".mp3", 1, .65f},
    {"phantom", "recon-phantom", "recon-phantom", "", ".mp3", 1, .65f},
    {"phantom", "recon-phantom-red", "recon-phantom", "", ".mp3", 1, .65f},
    {"phantom", "helix-phantom-purple", "helix-phantom-purple", "fire", ".mp3", 1, .65f},
    {"phantom", "oni-phantom", "oni-phantom", "", ".wav", 1, .65f},
    {"phantom", "ayakashi-phantom", "ayakashi-phantom", "fire", ".wav", 1, .65f, 5}, // ayakashi-phantom-v1 (PR 43)
    {"phantom", "mystbloom-phantom", "mystbloom-phantom", "fire", ".mp3", 1, .65f, 5},
    {"ghost", "phaseguard-ghost", "phaseguard-ghost", "fire", "", .8f, .65f, 5},
    {"sheriff", "arcane-sheriff", "arcane-sheriff-kills", "", ".mp3", 1, .65f},
    {"sheriff", "singularity-sheriff", "singularity-sheriff", "fire", ".mp3", 1, .65f},
    {"sheriff", "kuronami-sheriff-", "kuronami-sheriff", "fire", ".mp3", .8f, .65f, 5, "kuronami-vandal-white"},
    {"operator", "rogue-operator", "rogue-operator", "fire", ".mp3", 1.15f, .52f},
    {"guardian", "prime-guardian", "prime-guardian", "fire", ".mp3", 4, .65f},
    {"tourdeforce", "", "tour-de-force", "fire-", "", .85f, 0, 5},
    {"bucky", "", "bucky-alt", "fire-", "", .5f, 0, 3},
};

constexpr Skin default_kills{"", "", "default-kills", "", ".mp3", 0, .65f};

// Upstream app/site/next/js/Dc2Dm9E6.js:2 @ f74986c (Ge, zl and cb).
constexpr std::array base_fire{
    "media/ares.BTWE41Th.ogg", "media/bucky.BwpOH9ii.ogg", "media/bulldog.DYyeePj8.ogg",
    "media/classic.C0xdLy3g.ogg", "media/frenzy.CPCCotj4.ogg", "media/ghost.bDsVUSsi.ogg",
    "media/guardian.B4hqXqQM.ogg", "media/judge.mTlsZNvz.ogg", "media/marshal.B5UVoP4O.ogg",
    "media/odin.DWFsc191.ogg", "media/operator.BQcYlBwz.ogg", "media/outlaw.CVtJL3l5.ogg",
    "media/phantom.DuBbxa-f.ogg", "media/sheriff.d3cDEaxR.ogg", "media/shorty.CN_gaLGI.ogg",
    "media/spectre.CC369F-w.ogg", "media/stinger.9Uplg-EB.ogg", "media/vandal.rgT5EY0P.ogg"
};
constexpr auto vandal_fallback = "aim-audio/default-weapons/vandal.ogg";
constexpr auto guardian_reload = "media/prime-guardian/reload.wav";
constexpr auto headhunter_equip = "media/headhunter/equip.wav";
// Upstream app/fan-audio.js:4-5,41-49 @ f74986c.
constexpr std::array headhunter_fire{
    "media/headhunter/fire-1.wav", "media/headhunter/fire-2.wav",
    "media/headhunter/fire-3.wav", "media/headhunter/fire-4.wav"
};
// Upstream app/site/media/{warden,bandit}/fire-*.wav and Dc2Dm9E6.js @ 91eb5be.
constexpr std::array warden_fire{
    "media/warden/fire-1.wav", "media/warden/fire-2.wav",
    "media/warden/fire-3.wav", "media/warden/fire-4.wav", "media/warden/fire-5.wav"
};
constexpr std::array bandit_fire{
    "media/bandit/fire-1.wav", "media/bandit/fire-2.wav",
    "media/bandit/fire-3.wav", "media/bandit/fire-4.wav", "media/bandit/fire-5.wav"
};
// Upstream app/site/next/js/OkAdunfX.js:33 @ f74986c (Bl, Ap, Sp, Gl).
constexpr std::array footsteps{
    "media/step-01.BOutsWVR.ogg", "media/step-02.BnEdArmS.ogg", "media/step-03.BPvFd04g.ogg",
    "media/step-04.CrtjhW-m.ogg", "media/step-05.DMRjDcrI.ogg", "media/step-06.BfaGeNG6.ogg",
    "media/step-07.BtAXwPeT.ogg"
};
constexpr auto landing = "media/land-01.Bwh2_heJ.ogg";
// Upstream app/site/aim-audio/grid-targets.mjs:1-27 @ f74986c.
constexpr auto grid_hit = "aim-audio/grid-targets/01-saya-spawn.ogg";

// port: app/fan-audio.js:14-18,22,55-60 @91eb5be
constexpr float melee_ext_gain = .8f;
// port: app/fan-audio.js:20-28 @91eb5be. Every skin maps to one of these folders; the clip
// names are read from each folder's actions.json instead of a hard-coded list (app/fan-audio.js:33-35).
constexpr std::array melee_packs{
    "melee-tactical",        "melee-prime-axe",   "melee-soulstrife",  "melee-kuronami",
    "melee-prime-kunai",     "melee-xenohunter",  "melee-champions-2024",
    "melee-champions-2021",  "melee-vct-2025",    "melee-vct-2026",    "melee-naru-kami",
    // PR 43/44 (app/fan-audio.js extPack)
    "melee-kogitsune", "melee-prime-karambit", "melee-prime-karambit-lv1",
    "melee-reaver-karambit", "melee-reaver-karambit-lv1", "melee-holoflare",
    "melee-phaseguard-splitter",
};

constexpr std::array rifle_folders{
    "default-vandal", "champions-vandal", "rgx-vandal-yellow", "gaia-vandal-orange",
    "primordium-vandal", "kuronami-vandal-white", "prime-vandal", "rogue-vandal",
    "evori-vandal", "solarstride-vandal", "vct-2025-vandal", "singularity-vandal",
    "prelude-vandal", "default-phantom", "blastx-phantom", "oni-phantom",
    "helix-phantom-purple", "recon-phantom", "default-operator", "rogue-operator",
    "kuronami-sheriff", "ayakashi-phantom", "legion-vandal"
};

bool matches(std::string_view weapon, std::string_view id, std::string_view skin_weapon,
             std::string_view skin_id)
{
    if (weapon != skin_weapon || skin_id.empty()) {
        return false;
    }
    if (id == skin_id) {
        return true;
    }
    if (!id.starts_with(skin_id)) {
        return false;
    }
    return skin_id.ends_with('-') || id[skin_id.size()] == '-';
}

std::optional<Skin> find_skin(const std::vector<LocalSkin>& local, std::string_view weapon,
                              std::string_view id)
{
    for (const auto& skin : skins) {
        if (matches(weapon, id, skin.weapon, skin.id)) {
            return skin;
        }
    }
    for (const auto& skin : local) {
        if (matches(weapon, id, skin.weapon, skin.id)) {
            return Skin{skin.weapon, skin.id, skin.directory, skin.fire, skin.kill_extension,
                        skin.fire_gain, skin.kill_gain, skin.variants, {}, skin.fire_extension};
        }
    }
    return std::nullopt;
}

std::optional<Skin> find_look(const LocalSkin& skin)
{
    return Skin{skin.weapon, skin.id, skin.directory, skin.fire, skin.kill_extension,
                skin.fire_gain, skin.kill_gain, skin.variants, {}, skin.fire_extension};
}

std::string media(const Skin& skin, const std::string& name)
{
    return "media/" + std::string(skin.directory) + "/" + name;
}

std::string media(const LocalSkin& skin, const std::string& name)
{
    return "media/" + skin.directory + "/" + name;
}

const LocalSkin* find_local(const std::vector<LocalSkin>& local, std::string_view weapon,
                            std::string_view id)
{
    for (const auto& skin : local) {
        if (matches(weapon, id, skin.weapon, skin.id)) {
            return &skin;
        }
    }
    return nullptr;
}

std::string fire_path(const Skin& skin, unsigned variant)
{
    auto name = std::string(skin.fire);
    if (skin.variants > 1) {
        name += std::to_string(variant + 1);
    }
    return media(skin, name + std::string(skin.fire_extension));
}

std::string kill_path(const Skin& skin, unsigned variant)
{
    const auto dir = skin.kill_directory.empty() ? skin.directory : skin.kill_directory;
    return "media/" + std::string(dir) + "/kill" + std::to_string(variant + 1) +
           std::string(skin.kill_extension);
}

std::string hit_path(bool head, unsigned variant)
{
    return std::string("aim-audio/hit-feedback/") + (head ? "head" : "body") +
           std::to_string(variant + 1) + ".wav";
}

std::string ambient_key(std::string value)
{
    if (value.starts_with("Play_")) value.erase(0, 5);
    if (const auto suffix = value.find(" (SFX)"); suffix != std::string::npos) {
        value.erase(suffix);
    }
    if (const auto first = value.find_first_not_of("0123456789_"); first != std::string::npos) {
        value.erase(0, first);
    }
    std::string key;
    for (const unsigned char c : value) {
        if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
    }
    return key;
}

std::set<std::string> ambient_tokens(std::string value, std::string_view map)
{
    if (value.starts_with("Play_")) value.erase(0, 5);
    if (const auto suffix = value.find(" (SFX)"); suffix != std::string::npos) {
        value.erase(suffix);
    }
    if (const auto first = value.find_first_not_of("0123456789_"); first != std::string::npos) {
        value.erase(0, first);
    }
    std::string lower;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto c = static_cast<unsigned char>(value[i]);
        const auto previous = i ? static_cast<unsigned char>(value[i - 1]) : 0;
        const auto next = i + 1 < value.size() ? static_cast<unsigned char>(value[i + 1]) : 0;
        if (i && std::isupper(c) && (std::islower(previous) || std::isdigit(previous) ||
            (std::isupper(previous) && std::islower(next)))) {
            lower.push_back(' ');
        }
        lower.push_back(std::isalnum(c) ? static_cast<char>(std::tolower(c)) : ' ');
    }
    std::set<std::string> result;
    std::istringstream words(lower);
    for (std::string word; words >> word;) {
        if (word != "play" && word != "bg" && word != "bgfx" && word != "amb" && word != "emitter" &&
            word != map) result.insert(std::move(word));
    }
    // Duality's portal bed is extracted under its Wwise event name, Ether Arc.
    if (result.contains("portal")) result.insert("ether");
    if (result.contains("ether")) result.insert("portal");
    return result;
}

glm::vec3 ambient_position(const nlohmann::json& value)
{
    const auto x = value.at("x").get<float>();
    const auto y = value.at("y").get<float>();
    const auto z = value.at("z").get<float>();
    // AimVal map lights use {UE Y, UE Z, -UE X} in meters, with Y up.
    return {y * .01f, z * .01f, -x * .01f};
}

bool ambient_loop_hint(std::string_view event, std::string_view file)
{
    const auto has_loop = [](std::string_view value) {
        std::string lower(value);
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return lower.find("_loop") != std::string::npos || lower.ends_with("loop") ||
            lower.find("_bed") != std::string::npos || lower.find("_drone") != std::string::npos ||
            lower.find("_hum") != std::string::npos || lower.find("_lp") != std::string::npos;
    };
    return has_loop(event) || has_loop(file);
}

std::optional<unsigned> cue_index(std::string_view name)
{
    for (unsigned i = 0; i < cue_names.size(); ++i) {
        if (cue_names[i] == name) return i;
    }
    return std::nullopt;
}

}

float FalloffCurve::sample(float distance) const
{
    if (points.empty() || distance < 0) return 0;
    if (distance <= points.front().at_m) return points.front().gain;
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (distance <= points[i].at_m) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            const auto span = b.at_m - a.at_m;
            const auto t = span > 0 ? (distance - a.at_m) / span : 1.f;
            return a.gain + (b.gain - a.gain) * t;
        }
    }
    return 0;
}

Bank::Bank(const std::filesystem::path& root)
{
    // Load optional cue profiles once, before the first voice is requested.
    for (const auto& [id, entry] : av::custom_skins::catalog) {
        if (!entry.audio || !entry.has('l')) continue;
        try {
            const auto cfg = av::read_json(entry.asset("audio/profile.json"));
            const auto& shot = cfg.at("fire");
            const auto& inspect = cfg.at("inspect");
            LayeredAudio profile{
                shot.at("variants").get<unsigned>(), inspect.at("introMs").get<unsigned>(),
                inspect.at("loopMs").get<unsigned>(), inspect.at("stopMs").get<unsigned>(),
                shot.at("tailGain").get<float>(), shot.at("shotGain").get<float>(),
                inspect.at("gain").get<float>(), cfg.at("killGain").get<float>()};
            if (cfg.at("version") == 1 && profile.variants && profile.variants <= 5 &&
                profile.intro_ms <= profile.loop_ms && profile.loop_ms < profile.stop_ms &&
                profile.stop_ms <= 300000)
                layered_audio_.emplace(id, profile);
        } catch (const std::exception&) {
            // Keep ordinary single-file playback if the optional profile disappears.
        }
    }
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        layers_.push_back(FileLayers::from_content(dir));
        layers_.emplace_back(std::vector{pack_root(dir) / "audio",
                                         dir / "assets-local" / "content" / "audio"});
        if (dir == dir.root_path()) {
            break;
        }
    }
    if (const auto file = resolve("stock-s0/manifest.json")) {
        try {
            add_stock_audio(read_json(*file));
        } catch (const std::exception&) {
            // The local asset layer is optional; the ordinary bank remains usable.
            stock_audio_.clear();
        }
    }
    // loudness-trims-v1: gun shots and kill sequences at one loudness (tools: measured 13 Dec 2026).
    if (const auto file = root / "data/audio/loudness-trims.json"; std::filesystem::is_regular_file(file)) {
        try {
            const auto table = read_json(file);
            const auto fire = table.value("fire", nlohmann::json::object()); // items() only refers to it
            for (const auto& [key, value] : fire.items())
                if (value.is_number()) fire_trims_.emplace(key, value.get<float>());
            const auto kill = table.value("kill", nlohmann::json::object()); // items() only refers to it
            for (const auto& [key, value] : kill.items())
                if (value.is_number()) kill_trims_.emplace(key, value.get<float>());
        } catch (...) {
            fire_trims_.clear();
            kill_trims_.clear();
        }
    }
    const auto cues_file = root / "data/audio/duel-cues.json";
    if (std::filesystem::is_regular_file(cues_file)) {
        const auto cues = read_json(cues_file);
        const auto& spatial = cues.at("spatial");
        const auto& ranges = spatial.at("range_m");
        const auto powers = spatial.value("falloff_power", nlohmann::json::object());
        for (const auto& [weapon, range] : spatial.at("suppressed_fire_range_m").items()) {
            suppressed_fire_ranges_.emplace(weapon, range.get<float>());
        }
        elevation_ = spatial.at("elevation_m").get<float>();
        above_pitch_ = spatial.at("above_pitch").get<float>();
        below_pitch_ = spatial.at("below_pitch").get<float>();
        occluded_gain_ = spatial.at("occluded_gain").get<float>();
        occlusion_enabled_ = spatial.at("occlusion_enabled").get<bool>();
        enemy_equip_enabled_ = spatial.at("enemy_equip_enabled").get<bool>();
        drill_gunfire_linear_falloff_ = spatial.value("drill_gunfire_linear_falloff", false);
        reference_falloff_ = spatial.value("reference_falloff", false);
        directional_gunfire_ = spatial.value("directional_gunfire", false);
        direction_angle_deg_ = spatial.value("direction_angle_deg", 45.f);
        if (const auto gains = spatial.find("direction_gain"); gains != spatial.end()) {
            for (unsigned i = 0; i < static_cast<unsigned>(GunfireAspect::count); ++i) {
                direction_gains_[i] = gains->value(std::string(gunfire_aspect_names[i]),
                                                   direction_gains_[i]);
            }
        }
        const auto& fallback = cues.at("fallback");
        stock_actions_enabled_ = fallback.at("stock_actions_enabled").get<bool>();
        const auto& rounds = cues.at("round_clips");
        for (unsigned i = 0; i < cue_names.size(); ++i) {
            const auto name = cue_names[i];
            if (const auto range = ranges.find(name); range != ranges.end()) {
                ranges_[i] = range->get<float>();
            }
            if (const auto power = powers.find(name); power != powers.end() && power->is_number()) {
                falloff_powers_[i] = power->get<float>();
            }
            if (const auto clip = fallback.find(name); clip != fallback.end()) {
                extra_clips_[i] = {clip->at("path").get<std::string>(), clip->at("gain").get<float>()};
            }
            if (const auto clip = rounds.find(name); clip != rounds.end()) {
                extra_clips_[i].path = clip->get<std::string>();
            }
        }
    }
    const auto reference_file = root / "data/audio/spatial-reference.json";
    if (std::filesystem::is_regular_file(reference_file)) {
        const auto reference = read_json(reference_file);
        for (const auto& [name, entry] : reference.at("curves").items()) {
            FalloffCurve curve;
            curve.range_m = entry.at("range_m").get<float>();
            for (const auto& point : entry.at("points")) {
                if (!point.is_array() || point.size() != 2) continue;
                curve.points.push_back({point[0].get<float>(), point[1].get<float>()});
            }
            falloff_curves_.emplace(name, std::move(curve));
        }
        for (const auto& [cue, name] : reference.at("cues").items()) {
            const auto index = cue_index(cue);
            const auto curve = falloff_curves_.find(name.get<std::string>());
            if (index && curve != falloff_curves_.end()) cue_curves_[*index] = &curve->second;
        }
    }
    const auto announcer_file = root / "data/audio/announcer.json";
    if (std::filesystem::is_regular_file(announcer_file)) {
        const auto announcer = read_json(announcer_file);
        announcer_gain_ = announcer.value("volume", 1.f);
        for (const auto& [event, entry] : announcer.at("events").items()) {
            AnnouncerLine line;
            line.event = event;
            line.source = entry.value("source", std::string{});
            line.media = entry.value("media", std::string{});
            if (const auto name = entry.value("line", std::string{}); !name.empty()) {
                line.clip = "media/announcer/" + event + ".wav";
            }
            announcer_.push_back(std::move(line));
        }
    }
    const auto ambience_file = root / "data" / "map-ambience.json";
    std::error_code ambience_error;
    if (std::filesystem::is_regular_file(ambience_file, ambience_error)) {
        const auto manifest = read_json(ambience_file);
        std::unordered_map<std::string, std::optional<std::filesystem::path>> resolved_clips;
        for (const auto& [map, entry] : manifest.at("maps").items()) {
            if (map.empty() || map.size() > 64 ||
                map.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
                continue;
            }
            std::set<std::string> global_events;
            std::set<std::string> spatial_emitters;
            for (const auto& emitter : entry.at("emitters")) {
                const auto event = emitter.at("event").get<std::string>();
                const bool spatial = emitter.value("mode", std::string{}) == "3d";
                if (!spatial && !global_events.insert(event).second) continue;
                std::string file;
                std::optional<std::filesystem::path> resolved;
                const auto event_key = ambient_key(event);
                const auto event_tokens = ambient_tokens(event, map);
                unsigned best_score{};
                for (const auto& clip : entry.at("clips")) {
                    const auto candidate = clip.at("path").get<std::string>();
                    const auto filename = std::filesystem::path(candidate).filename().string();
                    const auto key = ambient_key(filename);
                    const auto tokens = ambient_tokens(filename, map);
                    unsigned score = 0;
                    if (key.find(event_key) != std::string::npos ||
                        event_key.find(key) != std::string::npos) {
                        score = 1000;
                    } else {
                        for (const auto& token : event_tokens) score += tokens.contains(token);
                    }
                    if (score > best_score) {
                        // ambience-resolve-cache-v1 (18 Dec 2026): each clip is looked up on disk once, not once per
                        // emitter (~12k pairs; this loop took 40 s of engine start on an installed game).
                        auto cached = resolved_clips.find(candidate);
                        if (cached == resolved_clips.end()) {
                            auto found = resolve(candidate);
                            if (!found && candidate.ends_with(".wav")) {
                                found = resolve(candidate.substr(0, candidate.size() - 4) + ".ogg");
                            }
                            cached = resolved_clips.emplace(candidate, std::move(found)).first;
                        }
                        auto path = cached->second;
                        if (!path) continue;
                        best_score = score;
                        resolved = std::move(path);
                        file = std::filesystem::path(candidate).filename().string();
                    }
                }
                if (!resolved || !best_score) continue;
                const auto position = spatial ? ambient_position(emitter.at("position")) : glm::vec3{};
                if (spatial && !spatial_emitters.insert(event + emitter.at("position").dump()).second) {
                    continue;
                }
                const bool declared_loop = emitter.contains("loop") &&
                    emitter.at("loop").is_boolean() && emitter.at("loop").get<bool>();
                const bool looping = declared_loop ||
                    (emitter.value("kind", std::string{}) == "unknown" &&
                     ambient_loop_hint(event, file));
                ambience_[map].push_back({*resolved, spatial, looping, position});
            }
        }
    }
    // Skins that declare their sounds in data/skins/registry.json: the nearest registry wins.
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        const auto registry = dir / "data" / "skins" / "registry.json";
        std::error_code error;
        if (std::filesystem::is_regular_file(registry, error)) {
            add_local_skins(read_json(registry), local_skins_);
            // level-looks-v1: sounds of the lower levels that have a look of their own.
            if (const auto looks = dir / "data/skins/looks.json"; std::filesystem::is_regular_file(looks, error))
                add_local_skins(read_json(looks), looks_);
            break;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    // Upstream app/site/aim-audio/arcane-sheriff.mjs:1-35 @ f74986c.
    if (const auto path = resolve("aim-audio/arcane/manifest.json")) {
        const auto manifest = read_json(*path);
        const auto clip = [&](const auto& row, float gain, double seconds) {
            const auto& file = manifest.at("files").at(row.at("slot").template get<std::string>());
            return Clip{"aim-audio/arcane/" + file.template get<std::string>(), gain,
                        static_cast<unsigned>(std::lround(seconds * 1000))};
        };
        for (const auto& row : manifest.at("fire")) {
            arcane_fire_.push_back(clip(row, row.at("gain").get<float>(), 0));
        }
        for (auto [name, output] :
             {std::pair{"equip", &arcane_equip_}, std::pair{"reload", &arcane_reload_},
              std::pair{"inspect", &arcane_inspect_}}) {
            for (const auto& row : manifest.at("actions").at(name)) {
                output->push_back(clip(row, .4f, row.at("time").get<double>()));
            }
        }
    }
    // Upstream app/site/local/primordium-audio.mjs:6-29 @ f74986c.
    if (const auto path = resolve("aim-audio/primordium-vandal/timelines.json")) {
        const auto timelines = read_json(*path);
        for (auto [name, output] : {std::pair{"reload", &primordium_reload_},
                                    std::pair{"inspect", &primordium_inspect_}}) {
        for (const auto& row : timelines.at(name)) {
            auto& variants = output->emplace_back();
            const auto delay = static_cast<unsigned>(std::lround(row.at("at").get<double>() * 1000));
            for (const auto& file : row.at("files")) {
                variants.push_back({"aim-audio/primordium-vandal/" + file.get<std::string>(),
                                    1, delay});
            }
        }
        }
    }
}

std::size_t Bank::play_ambience(Mixer& mixer, std::string_view map)
{
    mixer.stop(VoiceGroup::ambience);
    const auto entry = ambience_.find(map);
    if (entry == ambience_.end()) return 0;
    std::size_t played = 0;
    for (const auto& emitter : entry->second) {
        played += mixer.play(emitter.path, emitter.spatial ? .18f : .12f, 1,
                             emitter.spatial ? std::optional{emitter.position} : std::nullopt,
                             VoiceGroup::ambience, 0, emitter.looping);
    }
    return played;
}

void Bank::add_stock_audio(const nlohmann::json& manifest)
{
    if (!manifest.is_object() || manifest.value("version", 0) != 1 ||
        !manifest.contains("weapons") || !manifest["weapons"].is_object()) return;
    // The cooker emits one flat, content-addressed WAV directory. Index it in the same
    // root order as resolve(), and only once per directory (pack_root often repeats).
    // If enumeration is incomplete, retain ordinary exact resolution for every path.
    constexpr std::string_view clip_prefix = "stock-s0/clips/";
    std::set<std::filesystem::path> visited;
    std::map<std::string, std::filesystem::path, std::less<>> flat;
    std::set<std::string, std::less<>> ambiguous;
    bool complete = true;
    for (const auto& layer : layers_) {
        for (const auto& directory : layer.candidates("stock-s0/clips")) {
            if (!visited.insert(directory.lexically_normal()).second) continue;
            std::error_code ec;
            std::filesystem::directory_iterator it(directory, ec), end;
            if (ec == std::errc::no_such_file_or_directory || ec == std::errc::not_a_directory) continue;
            if (ec) { complete = false; continue; }
            for (; it != end; it.increment(ec)) {
                if (ec) break;
                std::error_code status;
                if (!it->is_regular_file(status)) {
                    if (status) complete = false;
                    continue;
                }
                const auto name = av::path_text(it->path().filename());
                auto lower = name;
#ifdef _WIN32
                // Windows lookup may be case-insensitive; do not guess precedence when an
                // unexpected uppercase spelling exists in an overlay or in a case-sensitive dir.
                for (auto& ch : lower) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                if (lower != name) ambiguous.insert(lower);
#endif
                flat.try_emplace(name, it->path());
            }
            if (ec) complete = false;
        }
    }
    const auto find_clip = [&](const std::string& path) -> std::optional<std::filesystem::path> {
        const auto name = std::string_view(path).substr(clip_prefix.size());
        if (complete && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == name.npos &&
            !ambiguous.contains(name)) {
            if (const auto it = flat.find(name); it != flat.end()) return it->second;
        }
        // Missing files, non-cooker paths and ambiguous names use the exact legacy lookup.
        return resolve(path);
    };
    for (const auto& [weapon, entry] : manifest.at("weapons").items()) {
        if (std::ranges::find(av::stock_guns, weapon) == std::end(av::stock_guns) &&
            weapon != "headhunter" && weapon != "tourdeforce") continue;
        if (!entry.is_object()) continue;
        StockWeapon stock;
        const auto duration = [&](const char* key) {
            const auto v = entry.find(key);
            return v != entry.end() && v->is_number_unsigned() && v->get<double>() <= 120000
                ? v->get<unsigned>() : 0u;
        };
        stock.reload_ms = duration("reload_ms");
        stock.reload_empty_ms = duration("reload_empty_ms");
        const auto add = [&](std::string key, const nlohmann::json& data) {
            if (!data.is_array() || data.empty() || data.size() > 32) return;
            Timeline timeline;
            for (const auto& row : data) {
                if (!row.is_array() || row.empty() || row.size() > 32) return;
                std::vector<Clip> variants;
                for (const auto& item : row) {
                    if (!item.is_object() || !item.contains("path") || !item["path"].is_string()) return;
                    const auto path = item["path"].get<std::string>();
                    if (!path.starts_with(clip_prefix) ||
                        path.find("..") != std::string::npos ||
                        path.find_first_of("\\\\:") != std::string::npos || !path.ends_with(".wav")) return;
                    if ((item.contains("gain") && !item["gain"].is_number()) ||
                        (item.contains("delay_ms") && !item["delay_ms"].is_number())) return;
                    const auto gain = item.value("gain", 1.0);
                    const auto delay = item.value("delay_ms", 0.0);
                    if (!std::isfinite(gain) || gain <= 0 || gain > 2.0 ||
                        !std::isfinite(delay) || delay < 0 || delay > 120000 ||
                        std::floor(delay) != delay) return;
                    if (!variants.empty() && variants.front().delay_ms != delay) return;
                    const auto [file, inserted] = resolved_.try_emplace(path);
                    if (inserted) file->second = find_clip(path);
                    if (file->second) variants.push_back({path, static_cast<float>(gain), static_cast<unsigned>(delay)});
                }
                // Do not play half of a multi-event action and then also fall back.
                if (variants.empty()) return;
                timeline.push_back(std::move(variants));
            }
            stock.cues.emplace(std::move(key), std::move(timeline));
        };
        for (const auto name : {"fire", "alternate", "fire_last", "equip", "reload", "reload_empty",
                               "inspect", "equip_initial", "enemy_equip", "enemy_reload", "enemy_inspect",
                               "reload_1", "reload_2", "reload_3", "reload_4", "reload_5"}) {
            if (const auto data = entry.find(name); data != entry.end()) add(name, *data);
        }
        if (const auto remote = entry.find("enemy"); remote != entry.end() && remote->is_object()) {
            for (const auto name : gunfire_aspect_names) {
                if (const auto data = remote->find(name); data != remote->end())
                    add("enemy_" + std::string(name), *data);
            }
        }
        if (!stock.cues.empty()) stock_audio_.emplace(weapon, std::move(stock));
    }
}

void Bank::add_local_skins(const nlohmann::json& registry, std::vector<LocalSkin>& into)
{
    const bool looks = &into == &looks_;
    // color-sounds-v1: colors whose sounds differ from the skin's ("colorSounds": ids, media, audio)
    // come before their skin, each under its full id.
    std::vector<nlohmann::json> entries;
    for (const auto& entry : registry.value("skins", nlohmann::json::array())) {
        for (const auto& color : entry.value("colorSounds", nlohmann::json::array()))
            for (const auto& id : color.at("ids"))
                entries.push_back({{"weapon", entry.at("weapon")}, {"family", id}, {"color", true},
                                   {"media", color.at("media")}, {"audio", color.at("audio")}});
        if (entry.contains("audio")) entries.push_back(entry);
    }
    for (const auto& entry : entries) {
        const auto& audio = entry.at("audio");
        LocalSkin skin;
        skin.weapon = entry.at("weapon").get<std::string>();
        skin.id = entry.at("family").get<std::string>() + (looks || entry.value("color", false) ? "" : "-");
        skin.directory = entry.value("media", entry.at("family").get<std::string>());
        skin.fire = audio.value("fire", std::string("fire"));
        skin.fire_extension = audio.value("fireExtension", std::string(".wav"));
        skin.kill_extension = audio.value("killExtension", std::string(".mp3"));
        skin.fire_gain = audio.value("fireGain", 1.f);
        skin.kill_gain = audio.value("killGain", .65f);
        skin.variants = std::max(1u, audio.value("fireVariants", 1u));
        const Skin view{skin.weapon, skin.id, skin.directory, skin.fire, skin.kill_extension,
                        skin.fire_gain, skin.kill_gain, skin.variants, {}, skin.fire_extension};
        bool complete = true;
        const bool melee = skin.weapon == "melee";
        for (unsigned i = 0; !melee && i < view.variants; ++i) {
            complete &= resolve(fire_path(view, i)).has_value();
        }
        // The kill sounds of a look are its skin's.
        for (unsigned i = 0; !melee && !looks && i < 5; ++i) {
            complete &= resolve(kill_path(view, i)).has_value();
        }
        if (melee) {
            skin.fire.clear();
            skin.kill_extension.clear();
        }
        // Optional weapon action metadata. Every declared equip clip and reload clip has to resolve
        // like the fire and kill files, so a machine without the assets layer leaves the skin out.
        if (const auto actions = audio.value("actions", nlohmann::json::object());
            actions.is_object()) {
            if (const auto equip = actions.value("equip", nlohmann::json::object());
                equip.is_object()) {
                const auto gain = equip.value("gain", .55f);
                for (const auto& file : equip.value("clips", nlohmann::json::array())) {
                    const auto path = media(skin, file.get<std::string>());
                    complete &= resolve(path).has_value();
                    skin.equip.push_back({path, gain, 0});
                }
            }
            if (const auto rows = actions.value("reload", nlohmann::json::array());
                rows.is_array()) {
                for (const auto& row : rows) {
                    if (!row.is_object()) {
                        continue;
                    }
                    auto& variants = skin.reload.emplace_back();
                    const auto gain = row.value("gain", .55f);
                    const auto at = row.value("at", 0u);
                    for (const auto& file : row.value("clips", nlohmann::json::array())) {
                        const auto path = media(skin, file.get<std::string>());
                        complete &= resolve(path).has_value();
                        variants.push_back({path, gain, at});
                    }
                }
            }
            if (const auto rows = actions.value("inspect", nlohmann::json::array()); rows.is_array()) {
                for (const auto& row : rows) {
                    if (!row.is_object()) continue;
                    auto& variants = skin.inspect.emplace_back();
                    for (const auto& file : row.value("clips", nlohmann::json::array())) {
                        const auto path = media(skin, file.get<std::string>());
                        complete &= resolve(path).has_value();
                        variants.push_back({path, row.value("gain", .55f), row.value("at", 0u)});
                    }
                }
            }
            const auto read_rows = [&](const nlohmann::json& source) {
                std::vector<std::vector<Clip>> result;
                for (const auto& row : source) {
                    if (!row.is_object()) continue;
                    auto& variants = result.emplace_back();
                    for (const auto& file : row.value("clips", nlohmann::json::array())) {
                        const auto path = media(skin, file.get<std::string>());
                        complete &= resolve(path).has_value();
                        variants.push_back({path, row.value("gain", .55f), row.value("at", 0u)});
                    }
                }
                return result;
            };
            const auto read_levels = [&](const char* name, auto& target) {
                const auto levels = actions.value(name, nlohmann::json::object()); // items() only refers to it
                for (const auto& [level, rows] : levels.items())
                    if (rows.is_array()) target[std::stoi(level)] = read_rows(rows);
            };
            read_levels("equipLevels", skin.equip_levels);
            read_levels("reloadLevels", skin.reload_levels);
            read_levels("inspectLevels", skin.inspect_levels);
            if (melee) {
                for (const auto& attack : actions.value("attacks", nlohmann::json::array())) {
                    skin.attacks.push_back(read_rows(attack));
                }
                skin.heavy = read_rows(actions.value("heavy", nlohmann::json::array()));
            }
        }
        if (complete) {
            into.push_back(std::move(skin));
        }
    }
}

float Bank::trim(const std::map<std::string, float, std::less<>>& table, std::string_view path)
{
    if (table.empty()) return 1;
    if (const auto it = table.find(path); it != table.end()) return it->second;
    if (const auto slash = path.rfind('/'); slash != std::string_view::npos) {
        if (const auto it = table.find(path.substr(0, slash + 1)); it != table.end()) return it->second;
    }
    return 1;
}

std::optional<std::filesystem::path> Bank::resolve(const std::string& path) const
{
    if (path.starts_with("custom-audio/")) {
        const auto start = std::string_view("custom-audio/").size();
        const auto slash = path.find('/', start);
        if (slash == path.npos) return std::nullopt;
        const auto* entry = av::custom_skins::find(path.substr(start, slash-start));
        const auto name = path.substr(slash+1);
        if (entry && entry->audio && name.ends_with(".wav") &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.") == name.npos) {
            const auto file = entry->asset(std::filesystem::path("audio") / name);
            if (std::filesystem::is_regular_file(file)) return file;
        }
        return std::nullopt;
    }
    for (const auto& layer : layers_) {
        if (auto found = layer.resolve(path)) {
            return found;
        }
    }
    return std::nullopt;
}

std::vector<std::string> Bank::references() const
{
    std::set<std::string> refs(base_fire.begin(), base_fire.end());
    for (const auto& path : ability_references()) refs.insert(path);
    refs.insert({vandal_fallback, guardian_reload, headhunter_equip, landing, grid_hit});
    for (const auto& clip : extra_clips_) {
        if (!clip.path.empty()) refs.insert(clip.path);
    }
    for (const auto& line : announcer_) {
        if (!line.clip.empty() && resolve(line.clip)) refs.insert(line.clip);
    }
    refs.insert(headhunter_fire.begin(), headhunter_fire.end());
    refs.insert(warden_fire.begin(), warden_fire.end());
    refs.insert(bandit_fire.begin(), bandit_fire.end());
    refs.insert(footsteps.begin(), footsteps.end());
    for (int i = 1; i <= 5; ++i) refs.insert("media/default-vandal/fire" + std::to_string(i) + ".wav");
    for (int i = 1; i <= 4; ++i) refs.insert("media/default-vandal/enemy" + std::to_string(i) + ".wav");
    for (const std::string_view folder : rifle_folders) {
        for (const auto* action : {"equip", "reload"}) {
            refs.insert("media/" + std::string(folder) + "/" + action + ".wav");
        }
    }
    refs.insert("media/kuronami-sheriff/inspect.wav");
    refs.insert("media/ayakashi-phantom/inspect.wav");
    refs.insert("media/legion-vandal/inspect.wav"); // pr52-legion-v1
    for (const auto* name : {"equip", "inspect", "attack1", "attack1-recovery", "attack2-rightclick"})
        refs.insert(std::string("media/blackmarket-butterfly/") + name + ".wav");
    for (const auto* name : {"equip", "attack1", "attack2", "attack3"})
        refs.insert(std::string("media/prime-axe/") + name + ".wav");
    for (const std::string_view pack : melee_packs) {
        for (const auto& name : melee_clip_names(pack)) {
            refs.insert("media/" + std::string(pack) + "/" + name + ".wav");
        }
    }
    std::vector<Skin> all(std::begin(skins), std::end(skins));
    for (const auto& skin : local_skins_) {
        all.push_back({skin.weapon, skin.id, skin.directory, skin.fire, skin.kill_extension,
                       skin.fire_gain, skin.kill_gain, skin.variants, {}, skin.fire_extension});
    }
    for (const auto& skin : all) {
        if (!skin.fire.empty()) {
            for (unsigned i = 0; i < skin.variants; ++i) {
                refs.insert(fire_path(skin, i));
            }
        }
        if (!skin.kill_extension.empty()) {
            for (unsigned i = 0; i < 5; ++i) {
                refs.insert(kill_path(skin, i));
            }
        }
    }
    for (const auto& skin : local_skins_) {
        for (const auto& clip : skin.equip) {
            refs.insert(clip.path);
        }
        for (const auto& variants : skin.reload) {
            for (const auto& clip : variants) {
                refs.insert(clip.path);
            }
        }
        for (const auto& variants : skin.inspect) for (const auto& clip : variants) refs.insert(clip.path);
        for (const auto* levels : {&skin.equip_levels, &skin.reload_levels, &skin.inspect_levels})
            for (const auto& [level, rows] : *levels)
                for (const auto& variants : rows) for (const auto& clip : variants) refs.insert(clip.path);
        for (const auto& attack : skin.attacks)
            for (const auto& variants : attack) for (const auto& clip : variants) refs.insert(clip.path);
        for (const auto& variants : skin.heavy) for (const auto& clip : variants) refs.insert(clip.path);
    }
    for (unsigned i = 0; i < 5; ++i) {
        refs.insert(kill_path(default_kills, i));
        if (i < 4) {
            refs.insert(hit_path(false, i));
        }
        if (i < 3) {
            refs.insert(hit_path(true, i));
        }
    }
    refs.insert({"media/champions-vandal/inspect.wav", "media/champions-vandal/inspect-music.wav"});
    for (const auto* clips : {&arcane_fire_, &arcane_equip_, &arcane_reload_, &arcane_inspect_}) {
        for (const auto& clip : *clips) {
            refs.insert(clip.path);
        }
    }
    for (const auto& clips : primordium_reload_) {
        for (const auto& clip : clips) {
            refs.insert(clip.path);
        }
    }
    for (const auto& clips : primordium_inspect_) for (const auto& clip : clips) refs.insert(clip.path);
    for (const auto& [weapon, stock] : stock_audio_)
        for (const auto& [cue, timeline] : stock.cues)
            for (const auto& row : timeline)
                for (const auto& clip : row) refs.insert(clip.path);
    return {refs.begin(), refs.end()};
}

void Bank::preload(Mixer& mixer, std::string_view weapon, std::string_view skin)
{
    const auto rotation = rotation_;
    const auto random = random_;
    if (const auto stock = stock_audio_.find(weapon); stock != stock_audio_.end()) {
        std::set<std::string> paths;
        for (const auto& [cue, timeline] : stock->second.cues) {
            if (cue.starts_with("enemy_")) continue; // remote PCM is loaded on demand
            for (const auto& row : timeline) for (const auto& clip : row) paths.insert(clip.path);
        }
        for (const auto& relative : paths) {
            const auto [it, first] = resolved_.try_emplace(relative);
            if (first) it->second = resolve(relative);
            if (it->second) (void)mixer.preload(*it->second);
        }
    }
    // Cover every fire variant, kill tier and rotating action without emitting a voice.
    std::size_t variants = 5;
    const auto* own = find_local(looks_, weapon, skin);
    if (const auto* local = own ? own : find_local(local_skins_, weapon, skin)) {
        variants = std::max({variants, std::size_t(local->variants), local->equip.size()});
        for (const auto& row : local->reload) variants = std::max(variants, row.size());
    }
    for (const auto cue : {Cue::fire, Cue::alternate, Cue::equip, Cue::reload, Cue::inspect, Cue::kill}) {
        for (std::size_t i = 0; i < variants; ++i) {
            rotation_ = static_cast<unsigned>(i);
            (void)play(mixer, cue, weapon, skin, static_cast<unsigned>(i + 1), {}, {}, true, true);
        }
    }
    if (weapon == "melee" || weapon == "knife") {
        if (const auto* entry = av::custom_skins::find(skin); entry && entry->audio) {
            const std::string dir = "custom-audio/" + std::string(skin) + "/";
            const auto prime = [&](std::string key) {
                const auto [it, first] = resolved_.try_emplace(dir + key + ".wav");
                if (first) it->second = resolve(it->first);
                if (it->second) (void)mixer.preload(*it->second);
            };
            for (unsigned i=1; i<=7; ++i) prime("attack"+std::to_string(i));
            for (auto key : {"heavy","inspectintro","inspectloop","inspectend"}) prime(key);
        }
        // A lower look swings with its own sounds.
        if (const auto* local = own ? own : find_local(local_skins_, "melee", skin)) {
            const auto prime = [&](const std::vector<std::vector<Clip>>& rows) {
                for (const auto& variants : rows)
                    for (const auto& clip : variants)
                        if (const auto path = resolve(clip.path)) (void)mixer.preload(*path);
            };
            for (const auto& attack : local->attacks) prime(attack);
            prime(local->heavy);
        }
        if (const auto pack = melee_pack(skin); !pack.empty()) {
            for (const auto& name : melee_clip_names(pack)) {
                if (const auto path = resolve("media/" + pack + "/" + name + ".wav")) {
                    (void)mixer.preload(*path);
                }
            }
        }
    }
    rotation_ = rotation;
    random_ = random;
}

std::string Bank::melee_pack(std::string_view skin)
{
    // port: app/fan-audio.js:19-30 @91eb5be
    if (skin.empty() || skin == "default" || skin == "melee") {
        return "melee-tactical";
    }
    if (skin == "blackmarket-butterfly" || skin == "orange-butterfly") return "blackmarket-butterfly";
    if (skin == "half-life-crowbar") return "prime-axe";
    if (skin == "prime-axe" || skin == "soulstrife" || skin == "kuronami") {
        return "melee-" + std::string(skin);
    }
    if (av::melee::is_naru_kami(skin)) {
        return "melee-naru-kami";
    }
    if (skin.starts_with("prime-kunai")) {
        return "melee-prime-kunai";
    }
    // kogitsune-v7 / prime-karambit-v1 / reaver-karambit-v3 / holoflare (app/fan-audio.js extPack)
    if (skin.starts_with("kogitsune")) return "melee-kogitsune";
    if (skin.starts_with("prime-karambit"))
        return skin == "prime-karambit-lv1" ? "melee-prime-karambit-lv1" : "melee-prime-karambit";
    if (skin.starts_with("reaver-karambit"))
        return skin == "reaver-karambit-lv1" ? "melee-reaver-karambit-lv1" : "melee-reaver-karambit";
    if (skin == "holoflare") return "melee-holoflare";
    if (skin.starts_with("phaseguard-splitter")) return "melee-phaseguard-splitter";
    if (skin == "xenohunter-knife") {
        return "melee-xenohunter";
    }
    if (skin == "champions-2024-blade" || skin == "champions-2024-jade-sword") {
        return "melee-champions-2024";
    }
    if (skin == "damascus-karambit" || skin == "champions-2021-karambit-mvp") {
        return "melee-champions-2021";
    }
    if (skin.starts_with("vct-2025-karambit-")) {
        return "melee-vct-2025";
    }
    if (skin.starts_with("vct-2026-sigil-")) {
        return "melee-vct-2026";
    }
    return {};
}

std::string Bank::rifle_folder(std::string_view weapon, std::string_view skin)
{
    if (weapon == "phantom") {
        if (skin == "blastx-phantom" || skin == "oni-phantom" || skin == "helix-phantom-purple")
            return std::string(skin);
        if (skin.starts_with("ayakashi-phantom")) return "ayakashi-phantom"; // ayakashi-phantom-v1
        return skin.starts_with("recon-phantom") ? "recon-phantom" : "default-phantom";
    }
    if (weapon == "operator") return skin == "rogue-operator" ? "rogue-operator" : "default-operator";
    // kuronami-sheriff-actions-v1: app/local-customization.js updateKuronamiSheriff plays
    // media/kuronami-sheriff/{equip,reload,inspect}.wav at .8 for every kuronami-sheriff- skin.
    if (weapon == "sheriff") return skin.starts_with("kuronami-sheriff-") ? "kuronami-sheriff" : "";
    if (weapon != "vandal") return {};
    if (skin == "holo-meridian-level-2") return "holo-meridian"; // PR 44 rifleFolder
    if (skin.starts_with("legion-vandal")) return "legion-vandal"; // pr52-legion-v1
    if (skin == "champions-vandal" || skin == "champions-vandal-mvp") return "champions-vandal";
    for (const auto& [prefix, folder] : std::array{
             std::pair{"rgx-vandal-", "rgx-vandal-yellow"}, std::pair{"gaia-vandal-", "gaia-vandal-orange"},
             std::pair{"primordium-vandal", "primordium-vandal"}, std::pair{"kuronami-vandal-", "kuronami-vandal-white"},
             std::pair{"prime-vandal", "prime-vandal"}, std::pair{"rogue-vandal", "rogue-vandal"},
             std::pair{"evori-vandal", "evori-vandal"}, std::pair{"solarstride-vandal-", "solarstride-vandal"}})
        if (skin.starts_with(prefix)) return folder;
    if (skin == "vct-2025-vandal" || skin == "singularity-vandal" || skin == "prelude-vandal")
        return std::string(skin);
    return "default-vandal";
}

// PR 44: rifle folders with media/<folder>/actions.json name their own files (reload-synced.wav).
std::string Bank::action_file(std::string_view folder, std::string_view action) const
{
    const auto fallback = std::string(action) + ".wav";
    const auto path = resolve("media/" + std::string(folder) + "/actions.json");
    if (!path) return fallback;
    try {
        const auto json = read_json(*path);
        const auto& entry = json.at("actions").at(std::string(action));
        return entry.value("file", fallback);
    } catch (const std::exception&) {
        return fallback;
    }
}

std::vector<std::string> Bank::melee_clip_names(std::string_view pack) const
{
    std::vector<std::string> names;
    if (pack == "blackmarket-butterfly") return {"equip", "inspect", "attack1", "attack1-recovery", "attack2-rightclick"};
    if (pack == "prime-axe") return {"equip", "attack1", "attack2", "attack3"};
    if (pack.empty()) {
        return names;
    }
    const auto manifest = "media/" + std::string(pack) + "/actions.json";
    const auto path = resolve(manifest);
    if (!path) {
        return names;
    }
    try {
        // port: app/fan-audio.js:33-35 @91eb5be (Object.keys((await r.json()).actions)).
        const auto json = read_json(*path);
        for (const auto& [name, unused] : json.at("actions").items()) {
            names.push_back(name);
        }
    } catch (const std::exception&) {
        names.clear();
    }
    return names;
}

unsigned Bank::melee_attack_count(std::string_view pack) const
{
    unsigned count = 0;
    for (const auto& name : melee_clip_names(pack)) {
        if (name.starts_with("attack") && name.size() > 6 &&
            std::all_of(name.begin() + 6, name.end(),
                        [](unsigned char c) { return std::isdigit(c); })) {
            ++count;
        }
    }
    return count;
}

std::vector<std::string> Bank::melee_manifests()
{
    std::vector<std::string> manifests;
    for (const std::string_view pack : melee_packs) {
        manifests.emplace_back("media/" + std::string(pack) + "/actions.json");
    }
    return manifests;
}

std::string Bank::melee_action_name(std::string_view pack, bool transform, bool inspect,
                                    bool heavy, unsigned combo, av::melee::NaruForm form,
                                    unsigned attack_count)
{
    // port: app/fan-audio.js:56-60 @91eb5be
    const bool kunai = pack == "melee-naru-kami" && form == av::melee::NaruForm::kunai;
    if (pack == "blackmarket-butterfly") return inspect ? "inspect" : heavy ? "attack2-rightclick" : "attack1";
    if (pack == "prime-axe") return inspect ? "inspect" : heavy ? "attack2" : "attack" + std::to_string(combo % 3 + 1);
    if (transform) {
        return form == av::melee::NaruForm::kunai ? "toKunai" : "toKatana";
    }
    if (inspect) {
        return kunai ? "kunaiInspect" : "inspect";
    }
    if (heavy) {
        return kunai ? "kunaiHeavy" : "heavy";
    }
    if (kunai) {
        return "kunaiAttack" + std::to_string(combo % 3 + 1);
    }
    const unsigned n = std::max(1u, attack_count);
    return "attack" + std::to_string(combo % n + 1);
}

Bank::Voices Bank::take_over(Mixer& mixer, VoiceGroup group, bool own_inspect)
{
    // inspect-press-again-v1: inspect pressed again right after it began restarts the pose and its short
    // sounds. The music goes on: cut and started over, its first beats are heard twice.
    Voices music;
    std::vector<std::uint64_t> keep;
    if (own_inspect) {
        for (const auto& [path, voice] : inspect_voices_) {
            const auto time = mixer.voice_time(voice);
            if (time.length < 3.f || time.played >= 1.f) continue;
            music.emplace(path, voice);
            keep.push_back(voice);
        }
        inspect_voices_.clear();
    }
    mixer.cut(group, keep);
    return music;
}

bool Bank::play_melee(Mixer& mixer, std::string_view skin, bool transform, bool inspect,
                      bool heavy, unsigned combo, av::melee::NaruForm form,
                      bool preload, std::string* selected_clip)
{
    const auto music = preload ? Voices{} : take_over(mixer, VoiceGroup::action, inspect && !transform);
    if (const auto* folder = av::custom_skins::find(skin);
        folder && folder->weapon == "melee" && !transform) {
        const std::string dir = "custom-audio/" + std::string(skin) + "/";
        const auto play_file = [&](const std::string& cue, unsigned delay = 0) {
            if (!folder->audio) return false;
            const auto relative = dir + cue + ".wav";
            const auto [it, first] = resolved_.try_emplace(relative);
            if (first) it->second = resolve(relative);
            if (!it->second) return false;
            const bool ok = preload ? mixer.preload(*it->second) :
                 mixer.play(*it->second, melee_ext_gain, 1.f, {}, VoiceGroup::action, delay);
            if (ok && selected_clip && selected_clip->empty()) *selected_clip = relative;
            return ok;
        };
        if (selected_clip) selected_clip->clear();
        if (inspect) {
            if (play_file("inspect")) return true;
            const auto loop = folder->playback->loop_ms.load();
            const auto end = folder->playback->end_ms.load();
            bool played = play_file("inspectintro");
            if (end > loop || !played) played = play_file("inspectloop", loop) || played;
            if (end) played = play_file("inspectend", end) || played;
            if (played) return true;
        } else {
            const unsigned count = folder->playback->attacks.load();
            const unsigned index = combo % (count ? count : 7u);
            if (heavy ? play_file("heavy") : play_file("attack"+std::to_string(index+1))) return true;
            if (play_file("fire")) return true;
            if (!heavy && index && play_file("attack1")) return true;
        }
        // No usable custom cue. Reuse the normal generic melee path.
        skin = "melee";
    }
    // level-looks-v1: a look plays its own sounds, or its skin's when it brings none.
    const auto* look = find_local(looks_, "melee", skin);
    if (!look) skin = av::skin_levels::owner(skin);
    if (const auto* local = look ? look : find_local(local_skins_, "melee", skin); local && !transform) {
        const std::vector<std::vector<Clip>> none;
        const auto& rows = inspect ? local->inspect : heavy ? local->heavy
            : local->attacks.empty() ? none : local->attacks[combo % local->attacks.size()];
        if (selected_clip) selected_clip->clear();
        bool played = false;
        for (const auto& variants : rows) {
            if (variants.empty()) continue;
            const auto& clip = variants[rotation_++ % variants.size()];
            if (const auto going = music.find(clip.path); going != music.end()) {
                inspect_voices_.insert_or_assign(clip.path, going->second);
                if (selected_clip && selected_clip->empty()) *selected_clip = clip.path;
                played = true;
                continue;
            }
            const auto [entry, first] = resolved_.try_emplace(clip.path);
            if (first) entry->second = resolve(clip.path);
            if (!entry->second) continue;
            const bool ok = preload ? mixer.preload(*entry->second)
                : mixer.play(*entry->second, clip.gain, 1.f, {}, VoiceGroup::action, clip.delay_ms);
            if (ok && inspect && !preload) inspect_voices_.insert_or_assign(clip.path, mixer.last_voice());
            if (ok && selected_clip && selected_clip->empty()) *selected_clip = clip.path;
            played |= ok;
        }
        return played;
    }
    const auto pack = melee_pack(skin);
    if (pack.empty()) {
        return false;
    }
    const auto action = melee_action_name(
        pack, transform, inspect, heavy, combo, form, melee_attack_count(pack));
    const auto relative = "media/" + pack + "/" + action + ".wav";
    if (selected_clip) {
        *selected_clip = relative;
    }
    const auto [entry, inserted] = resolved_.try_emplace(relative);
    if (inserted) {
        entry->second = resolve(relative);
    }
    if (!entry->second) {
        return false;
    }
    if (preload) {
        return mixer.preload(*entry->second);
    }
    const bool played = mixer.play(*entry->second, melee_ext_gain, 1.f, {}, VoiceGroup::action);
    if (pack == "blackmarket-butterfly" && action == "attack1") {
        if (const auto recovery = resolve("media/blackmarket-butterfly/attack1-recovery.wav"))
            mixer.play(*recovery, melee_ext_gain, 1.f, {}, VoiceGroup::action, 580);
    }
    return played;
}

SpatialMix Bank::spatial_mix(Cue cue, glm::vec3 listener, glm::vec3 source, bool occluded,
                             std::string_view weapon, bool drill_fire,
                             std::optional<glm::vec3> shot_direction) const
{
    const auto delta = source - listener;
    const auto distance = glm::length(delta);
    const auto stock = stock_audio_.find(weapon);
    const bool real_equip = stock != stock_audio_.end() && stock->second.cues.contains("enemy_equip");
    const bool real_reload = stock != stock_audio_.end() && stock->second.cues.contains("enemy_reload");
    const bool real_enemy = stock != stock_audio_.end() &&
        (stock->second.cues.contains("enemy_toward") || stock->second.cues.contains("enemy_beside") ||
         stock->second.cues.contains("enemy_away"));
    if (cue == Cue::equip && !enemy_equip_enabled_ && !real_equip) {
        return {0, 1};
    }
    // With real TP foley available, use the measured equip/reload curves; preserve existing
    // step/land and legacy fallback settings elsewhere. No measured gunfire curve is available.
    const auto* curve = (reference_falloff_ || (cue == Cue::equip && real_equip) ||
                         (cue == Cue::reload && real_reload))
        ? cue_curves_[static_cast<unsigned>(cue)] : nullptr;
    float gain = 0;
    if (cue == Cue::enemy && drill_fire && !drill_gunfire_linear_falloff_ && !curve) {
        gain = 1.f / (1.f + distance / 14.f);
    } else if (curve) {
        gain = curve->sample(distance);
        if (gain <= 0) return {0, 1};
    } else {
        auto range = ranges_[static_cast<unsigned>(cue)];
        if (cue == Cue::enemy) {
            const auto suppressed = suppressed_fire_ranges_.find(weapon);
            if (suppressed != suppressed_fire_ranges_.end()) range = suppressed->second;
        }
        if (!(distance < range)) return {0, 1};
        gain = 1 - distance / range;
        if (const auto power = falloff_powers_[static_cast<unsigned>(cue)]; power > 0) {
            gain = std::pow(gain, power);
        }
    }
    if (cue == Cue::enemy && (directional_gunfire_ || real_enemy) && shot_direction) {
        const auto aspect = gunfire_aspect(listener, source, *shot_direction);
        gain *= direction_gains_[static_cast<unsigned>(aspect)];
        // A silenced shot carries less to the side and away than toward the listener.
        if (aspect != GunfireAspect::toward && suppressed_fire_ranges_.contains(weapon)) {
            gain *= .8f;
        }
    }
    const auto pitch = delta.y > elevation_ ? above_pitch_ :
                       delta.y < -elevation_ ? below_pitch_ : 1.f;
    return {gain * (occluded && occlusion_enabled_ ? occluded_gain_ : 1.f), pitch};
}

GunfireAspect Bank::gunfire_aspect(glm::vec3 listener, glm::vec3 source,
                                   glm::vec3 direction) const
{
    const auto to_listener = listener - source;
    if (glm::length(direction) < 1e-6f || glm::length(to_listener) < 1e-6f) {
        return GunfireAspect::beside;
    }
    const auto dot = glm::dot(glm::normalize(direction), glm::normalize(to_listener));
    const auto threshold = std::cos(direction_angle_deg_ * std::numbers::pi / 180.f);
    if (dot >= threshold) return GunfireAspect::toward;
    if (dot <= -threshold) return GunfireAspect::away;
    return GunfireAspect::beside;
}

float Bank::gunfire_gain(GunfireAspect aspect) const
{
    return direction_gains_[static_cast<unsigned>(aspect)];
}

const AnnouncerLine* Bank::announcer_line(std::string_view event) const
{
    for (const auto& line : announcer_) {
        if (line.event == event) return &line;
    }
    return nullptr;
}

bool Bank::play_announcer(Mixer& mixer, std::string_view event, float volume)
{
    const auto* line = announcer_line(event);
    if (!line || line->clip.empty()) return false;
    const auto path = resolve(line->clip);
    if (!path) return false;
    return mixer.play(*path, announcer_gain_ * std::clamp(volume, 0.f, 1.f), 1, {},
                      VoiceGroup::announcer);
}

bool Bank::play(Mixer& mixer, Cue cue, std::string_view weapon, std::string_view skin,
                unsigned stage, std::optional<glm::vec3> position, SpatialMix mix, bool preload,
                bool stock_actions, StockCueContext stock, bool* used_stock,
                std::vector<std::uint64_t>* remote_action_voices)
{
    if (used_stock) *used_stock = false;
    const bool feedback = cue == Cue::head || cue == Cue::body;
    const bool action = cue == Cue::equip || cue == Cue::reload || cue == Cue::inspect;
    const auto group = feedback ? VoiceGroup::feedback : cue == Cue::kill ? VoiceGroup::kill :
        action ? (position ? VoiceGroup::remote_action : VoiceGroup::action) :
        !position && (cue == Cue::fire || cue == Cue::alternate || cue == Cue::step ||
                      cue == Cue::land || cue == Cue::jump) ? VoiceGroup::local_player :
        VoiceGroup::general;
    // Loudness trims keep legacy skin clips consistent; the world slider is applied in Mixer.
    const bool own_fire = !position && (cue == Cue::fire || cue == Cue::alternate);
    const bool own_inspect = cue == Cue::inspect && !position && !preload;
    const auto music = action && !preload && mix.gain > 0 && !(position && remote_action_voices) ? take_over(mixer, group, own_inspect) : Voices{};
    const auto emit = [&](const Clip& clip, float pitch = 1, unsigned loop_until_ms = 0) {
        if (clip.path.empty() || mix.gain <= 0) return false;
        if (const auto going = music.find(clip.path); going != music.end()) {
            inspect_voices_.insert_or_assign(clip.path, going->second);
            return true;
        }
        const float level = cue == Cue::kill ? kill_volume_ * trim(kill_trims_, clip.path)
                          : own_fire ? trim(fire_trims_, clip.path) : 1.f;
        if (level <= 0 && !preload) return false;
        const auto [entry, inserted] = resolved_.try_emplace(clip.path);
        if (inserted) entry->second = resolve(clip.path);
        const auto& path = entry->second;
        const bool ok = path && (preload ? mixer.preload(*path) :
            mixer.play(*path, clip.gain * mix.gain * level, pitch * mix.pitch, position, group, clip.delay_ms,
                       loop_until_ms != 0, 0, loop_until_ms));
        if (ok && own_inspect) inspect_voices_.insert_or_assign(clip.path, mixer.last_voice());
        if (ok && !preload && action && position && remote_action_voices)
            remote_action_voices->push_back(mixer.last_voice());
        return ok;
    };
    const auto emit_stock = [&] {
        const auto item = stock_audio_.find(weapon);
        if (item == stock_audio_.end()) return false;
        const auto& profile = item->second;
        const auto lookup = [&](std::string_view key) -> const Timeline* {
            const auto found = profile.cues.find(key);
            return found == profile.cues.end() ? nullptr : &found->second;
        };
        const Timeline* timeline = nullptr;
        unsigned reference_ms = 0;
        if (cue == Cue::enemy) {
            const auto aspect = std::min(static_cast<unsigned>(stock.aspect),
                                          static_cast<unsigned>(GunfireAspect::away));
            timeline = lookup("enemy_" + std::string(gunfire_aspect_names[aspect]));
            if (!timeline) timeline = lookup("enemy_beside");
        } else if (position && action) {
            timeline = lookup("enemy_" + std::string(cue_names[static_cast<unsigned>(cue)]));
        } else if (!position && (cue == Cue::fire || cue == Cue::alternate)) {
            if (cue == Cue::alternate) timeline = lookup("alternate");
            else if (stock.last_shot) timeline = lookup("fire_last");
            // ADS also uses the alternate input, but most weapons still fire the ordinary shot.
            // Keep the existing Bucky's distinct alternate fallback when that profile is absent.
            if (!timeline && !(cue == Cue::alternate && weapon == "bucky")) timeline = lookup("fire");
        } else if (!position && action) {
            if (cue == Cue::equip && stock.equip_initial) timeline = lookup("equip_initial");
            if (cue == Cue::reload) {
                if (stock.reload_rounds) timeline = lookup("reload_" + std::to_string(stock.reload_rounds));
                if (!timeline && stock.reload_empty) {
                    timeline = lookup("reload_empty");
                    if (timeline) reference_ms = profile.reload_empty_ms;
                }
                if (!timeline && stock.reload_rounds) return false; // no safe shell-loop timeline
                if (!timeline) reference_ms = profile.reload_ms;
            }
            if (!timeline) timeline = lookup(cue_names[static_cast<unsigned>(cue)]);
        }
        if (!timeline) return false;
        bool played = false;
        for (const auto& row : *timeline) {
            const auto n = row.size();
            if (!n) continue;
            auto clip = row[rotation_++ % n];
            // The cooked FP shots are -14.6 dBFS RMS100 before the local -6 dB bus.
            // Measured Foley had become louder than shots. Keep a small fixed correction,
            // not separate player/enemy user controls. TP reload layers can actually exceed
            // full scale at close side positions, hence their larger headroom correction.
            if (!position && (cue == Cue::fire || cue == Cue::alternate)) clip.gain *= 1.4f;
            else if (!position && action) clip.gain *= .75f;
            // Measured three to twenty overlapping TP bursts clipped with unity gain.
            // Retain the previous stock enemy level (.35), now against real TP samples.
            else if (cue == Cue::enemy || (position && cue == Cue::reload)) clip.gain *= .35f;
            if (reference_ms && stock.reload_ms) {
                clip.delay_ms = static_cast<unsigned>(std::lround(
                    double(clip.delay_ms) * stock.reload_ms / reference_ms));
                if (clip.delay_ms >= stock.reload_ms) continue;
            }
            played |= emit(clip);
        }
        if (played && used_stock) *used_stock = true;
        return played;
    };
    const auto& fallback = extra_clips_[static_cast<unsigned>(cue)];
    if (cue >= Cue::jump) return emit(fallback);
    if (cue == Cue::step) {
        const auto count = static_cast<int>(footsteps.size());
        auto index = std::uniform_int_distribution(0, count - 1)(random_);
        if (index == previous_step_) {
            index = (index + 1) % count;
        }
        previous_step_ = index;
        return emit({footsteps[index], .5f},
                    std::uniform_real_distribution(.97f, 1.03f)(random_));
    }
    if (cue == Cue::land) {
        return emit({landing, .85f}, std::uniform_real_distribution(.98f, 1.02f)(random_));
    }
    if (cue == Cue::grid) {
        return emit({grid_hit});
    }
    // take_over() above ended the local action; a remote actor ends only its own.
    // The delayed rows of a single reload must still play together.
    if (!preload && action && position && remote_action_voices) {
        for (const auto id : *remote_action_voices) mixer.stop_voice(id);
        remote_action_voices->clear();
    }
    if (const auto* entry = av::custom_skins::find(skin);
        entry && entry->audio && entry->weapon == weapon) {
        const std::string dir = "custom-audio/" + std::string(skin) + "/";
        if (cue == Cue::alternate && emit({dir+"alternate.wav", .78f})) return true;
        const auto profile = layered_audio_.find(skin);
        if (profile != layered_audio_.end()) {
            const auto& p = profile->second;
            if (cue == Cue::fire || cue == Cue::alternate) {
                const auto suffix = std::to_string(1 + rotation_++ % p.variants) + ".wav";
                const bool tail = emit({dir + "Tail" + suffix, p.tail_gain});
                if (emit({dir + "Trn" + suffix, p.shot_gain}) || tail) return true;
            } else if (cue == Cue::inspect && !position) {
                const bool intro = emit({dir+"intro.wav", p.inspect_gain, p.intro_ms});
                return emit({dir+"inspect.wav", p.inspect_gain, p.loop_ms}, 1.f, p.stop_ms) || intro;
            }
        }
        if ((cue == Cue::fire || cue == Cue::alternate) && emit({dir+"fire.wav", .78f})) return true;
        if (cue == Cue::kill && emit({dir+"kill"+std::to_string(av::kill_stage(stage))+".wav",
            profile == layered_audio_.end() ? .69f : profile->second.kill_gain})) return true;
        if (!position && action) {
            const char* file = cue == Cue::equip ? "equip.wav" : cue == Cue::reload ? "reload.wav" : "inspect.wav";
            if (emit({dir+file, .8f})) return true;
            if (cue == Cue::inspect) {
                const auto loop = entry->playback->loop_ms.load();
                const auto end = entry->playback->end_ms.load();
                bool played = emit({dir+"inspectintro.wav", .8f});
                if (end > loop || !played) played = emit({dir+"inspectloop.wav", .8f, loop}) || played;
                if (end) played = emit({dir+"inspectend.wav", .8f, end}) || played;
                if (played) return true;
            }
        }
    }
    // level-looks-v1: a look plays its own sounds, or its skin's when it brings none.
    const LocalSkin* look = nullptr;
    const auto played_skin = skin;
    if (const auto owner = av::skin_levels::owner(skin); owner != skin) {
        if (cue != Cue::kill) look = find_local(looks_, weapon, skin);
        if (!look) skin = owner;
    }
    // skin-levels-v1: a sound the skin's level does not have yet is the plain gun's.
    const auto part = cue == Cue::equip ? av::skin_levels::Part::equip_sound :
                      cue == Cue::reload ? av::skin_levels::Part::reload_sound :
                      cue == Cue::inspect ? av::skin_levels::Part::inspect_sound :
                      cue == Cue::kill ? av::skin_levels::Part::banner :
                                         av::skin_levels::Part::fire_sound;
    const auto* level_rows = av::skin_levels::rows(skin, part);
    // level-actions-v1: a level with an equip, reload or inspect clip of its own plays that clip's rows.
    const std::vector<std::vector<Clip>>* own_rows = nullptr;
    if (cue == Cue::equip || cue == Cue::reload || cue == Cue::inspect) {
        const auto* own = find_local(local_skins_, weapon, av::skin_levels::owner(played_skin));
        if (look && !own) own = look;
        if (own) {
            const auto& levels = cue == Cue::equip ? own->equip_levels :
                                 cue == Cue::reload ? own->reload_levels : own->inspect_levels;
            const auto it = levels.find(av::skin_levels::level(played_skin));
            if (it != levels.end()) own_rows = &it->second;
        }
    }
    if (av::skin_levels::locked(skin, part)) {
        skin = {};
        look = nullptr;
    }
    const auto level_has = [&](std::size_t row) {
        return !level_rows || std::ranges::find(*level_rows, row) != level_rows->end();
    };
    auto selected = look ? find_look(*look) : find_skin(local_skins_, weapon, skin);
    const auto* local = look ? look : find_local(local_skins_, weapon, skin);
    if (look) skin = {}; // none of the cases by skin name below belong to a look
    if (feedback) {
        // Upstream app/site/aim-audio/hit-feedback.mjs:2-6,47-55 @ f74986c.
        const bool head = cue == Cue::head;
        const int count = head ? 3 : 4;
        auto& previous = head ? previous_head_ : previous_body_;
        auto index = std::uniform_int_distribution(0, count - (previous >= 0 ? 2 : 1))(random_);
        if (previous >= 0 && index >= previous) {
            ++index;
        }
        previous = index;
        return emit({hit_path(head, index), head ? .35f : .4f});
    }
    if (cue == Cue::kill) {
        // default-kills-v1 + PR 43: Reaver Karambit and Kogitsune play the default kill sequence.
        if (weapon.empty() || ((weapon == "melee" || weapon == "knife") &&
                               !skin.starts_with("reaver-karambit") && !skin.starts_with("kogitsune"))) {
            return false;
        }
        // Tour de Force ships no kill set of its own, so it uses the default kill sequence like the web.
        const auto& bank = selected && !selected->kill_extension.empty() ? *selected : default_kills;
        return emit({kill_path(bank, av::kill_stage(stage) - 1), bank.kill_gain});
    }
    if (position && emit_stock()) return true;
    if (own_rows) {
        bool played = false;
        for (const auto& variants : *own_rows)
            if (!variants.empty()) played |= emit(variants[rotation_++ % variants.size()]);
        if (played) return true;
    }
    const bool default_skin = skin.empty() || skin == weapon || skin == "default" ||
                              skin == "default-" + std::string(weapon);
    if (default_skin && emit_stock()) return true;
    if (selected && selected->id == "arcane-sheriff") {
        const auto& clips = cue == Cue::equip ? arcane_equip_ :
                            cue == Cue::reload ? arcane_reload_ :
                            cue == Cue::inspect ? arcane_inspect_ : arcane_fire_;
        bool played = false;
        for (const auto& clip : clips) {
            played |= emit(clip);
        }
        if (played) {
            return true;
        }
    }
    if (cue == Cue::inspect) {
        bool played = false;
        if (local) for (std::size_t row = 0; row < local->inspect.size(); ++row) {
            const auto& variants = local->inspect[row];
            if (!variants.empty() && level_has(row))
                played |= emit(variants[rotation_++ % variants.size()]);
        }
        if (selected && selected->id == "primordium-vandal")
            for (const auto& variants : primordium_inspect_)
                if (!variants.empty()) played |= emit(variants[rotation_++ % variants.size()]);
        if (weapon == "sheriff" && skin.starts_with("kuronami-sheriff-"))
            played |= emit({"media/kuronami-sheriff/inspect.wav", .8f});
        if (weapon == "vandal" && skin == "holo-meridian-level-2")
            played |= emit({"media/holo-meridian/" + action_file("holo-meridian", "inspect"), .8f});
        if (weapon == "phantom" && skin.starts_with("ayakashi-phantom"))
            played |= emit({"media/ayakashi-phantom/inspect.wav", .8f});
        if (weapon == "vandal" && skin.starts_with("legion-vandal")) // pr52-legion-v1
            played |= emit({"media/legion-vandal/inspect.wav", .8f});
        if (weapon == "vandal" && (skin == "champions-vandal" || skin == "champions-vandal-mvp")) {
            played |= emit({"media/champions-vandal/inspect.wav", .75f});
            played |= emit({"media/champions-vandal/inspect-music.wav", .32f});
        }
        return played || emit_stock();
    }
    if (cue == Cue::equip) {
        // A registry skin that ships action sounds plays them before the built in weapon cases.
        if (local && !local->equip.empty()) {
            if (emit(local->equip[rotation_++ % local->equip.size()])) {
                return true;
            }
        }
        if (weapon == "melee" || weapon == "knife") {
            if (const auto pack = melee_pack(skin); !pack.empty() &&
                emit({"media/" + pack + "/equip.wav", melee_ext_gain})) {
                return true;
            }
        }
        if (const auto folder = rifle_folder(weapon, skin); !position && !folder.empty()) {
            if (folder.starts_with("default-") && emit_stock()) return true;
            return emit({"media/" + folder + "/equip.wav", .8f}) || emit_stock();
        }
        if (emit_stock()) return true;
        // no-jett-equip-v1: the stock equip clip is Jett's equip-weapon sound, so the player's own
        // guns without an equip clip stay silent (web parity); only remote actors use it.
        return (weapon == "headhunter" && emit({headhunter_equip})) ||
            (position && stock_actions && stock_actions_enabled_ && emit(fallback));
    }
    if (cue == Cue::reload) {
        if (local && !local->reload.empty()) {
            bool played = false;
            for (std::size_t row = 0; row < local->reload.size(); ++row) {
                const auto& variants = local->reload[row];
                if (!variants.empty() && level_has(row)) {
                    played |= emit(variants[rotation_++ % variants.size()]);
                }
            }
            if (played) {
                return true;
            }
        }
        if (selected && selected->id == "prime-guardian") {
            return emit({guardian_reload, 1.5f}) || emit_stock();
        }
        bool played = false;
        if (selected && selected->id == "primordium-vandal") {
            for (const auto& variants : primordium_reload_) {
                if (!variants.empty()) {
                    played |= emit(variants[rotation_++ % variants.size()]);
                }
            }
        }
        if (!position && !played && !(selected && selected->id == "primordium-vandal")) {
            if (const auto folder = rifle_folder(weapon, skin); !folder.empty()) {
                if (folder.starts_with("default-") && emit_stock()) return true;
                return emit({"media/" + folder + "/" + action_file(folder, "reload"), .8f}) || emit_stock();
            }
        }
        return played || emit_stock() || ((position || (weapon != "sheriff" && weapon != "guardian" && weapon != "ghost")) && stock_actions && stock_actions_enabled_ && emit(fallback));
    }
    if (cue == Cue::alternate && weapon == "bucky") {
        selected = skins[std::size(skins) - 1];
    } else if (weapon == "tourdeforce") {
        selected = skins[std::size(skins) - 2];
    }
    if (selected && selected->directory == "holo-meridian" && cue == Cue::fire) {
        // PR 44 __aimVandalAudio.fire: shot + matching tail, quieter inside a burst (<.18 s).
        const auto now = std::chrono::steady_clock::now();
        const bool burst = holo_last_shot_ && now - *holo_last_shot_ < std::chrono::milliseconds(180);
        holo_last_shot_ = now;
        const unsigned index = rotation_++ % 5 + 1;
        const bool shot = emit({"media/holo-meridian/fire" + std::to_string(index) + ".wav", burst ? .61f : .76f});
        (void)emit({"media/holo-meridian/tail" + std::to_string(index) + ".wav", burst ? .34f : .55f});
        if (shot) return true;
    }
    if (selected && !selected->fire.empty() &&
        emit({fire_path(*selected, rotation_++ % selected->variants), selected->fire_gain})) {
        return true;
    }
    if (emit_stock()) return true;
    // Upstream app/site/next/js/OkAdunfX.js:33 @ f74986c (playEnemyFire).
    const float gain = .5f * (cue == Cue::enemy ? .7f : 1);
    const float pitch = std::uniform_real_distribution(.97f, 1.03f)(random_);
    const auto emit_variants = [&](const auto& variants, bool pitch_player) {
        return cue == Cue::enemy ? emit({variants.front(), gain}, pitch) :
            emit({variants[rotation_++ % variants.size()], .5f}, pitch_player ? pitch : 1.f);
    };
    if (weapon == "headhunter") {
        return emit_variants(headhunter_fire, false);
    }
    if (weapon == "warden") {
        return emit_variants(warden_fire, true);
    }
    if (weapon == "bandit") {
        return emit_variants(bandit_fire, true);
    }
    // default-vandal-fire-v1 (17 Dec 2026): the base Vandal plays VALORANT's own Play_Wp_Gun_AK47_Fire
    // layers (original/tools/build-default-vandal-audio.py): your shots = first-person mix fire1..5,
    // bots = third-person close-up enemy1..4 at the old stock-shot level.
    if (weapon == "vandal") {
        if (cue == Cue::enemy) {
            if (emit({"media/default-vandal/enemy" + std::to_string(rotation_++ % 4 + 1) + ".wav", gain}, pitch))
                return true;
        } else if (emit({"media/default-vandal/fire" + std::to_string(rotation_++ % 5 + 1) + ".wav", .75f})) {
            return true;
        }
    }
    for (std::string_view path : base_fire) {
        if (path.substr(6, path.find('.') - 6) == weapon && emit({std::string(path), gain}, pitch)) {
            return true;
        }
    }
    return weapon == "vandal" && emit({vandal_fallback, gain}, pitch);
}

}
