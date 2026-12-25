#pragma once

#include "av/audio/mixer.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/melee_motion.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <chrono>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace av::audio {

enum class Cue {
    fire, alternate, enemy, equip, reload, body, head, kill, step, land, grid,
    inspect, jump, countdown, fight, win, loss, count
};

inline constexpr std::array<std::string_view, static_cast<unsigned>(Cue::count)> cue_names{
    "fire", "alternate", "enemy", "equip", "reload", "body", "head", "kill", "step", "land", "grid",
    "inspect", "jump", "countdown", "fight", "win", "loss"
};

struct SpatialMix {
    float gain = 1;
    float pitch = 1;
};

struct Clip {
    std::string path;
    float gain = 1;
    unsigned delay_ms = 0;
};

enum class GunfireAspect : unsigned { toward, beside, away, count };
inline constexpr std::array<std::string_view, static_cast<unsigned>(GunfireAspect::count)>
    gunfire_aspect_names{"toward", "beside", "away"};

// A local announcer line. The manifest names the Wwise event and media only for the staging
// tool; the audio file itself is resolved through the local asset layer and is never shipped.
struct AnnouncerLine {
    std::string event;
    std::string source;
    std::string media;
    std::string clip;
    [[nodiscard]] bool mapped() const noexcept { return !clip.empty(); }
};

struct StockCueContext {
    GunfireAspect aspect = GunfireAspect::beside;
    unsigned reload_rounds = 0;
    bool reload_empty = false;
    bool last_shot = false;
    bool equip_initial = false;
    unsigned reload_ms = 0;
};

struct FalloffPoint {
    float at_m = 0;
    float gain = 1;
};

struct FalloffCurve {
    float range_m = 0;
    std::vector<FalloffPoint> points;
    [[nodiscard]] float sample(float distance) const;
};

// A skin that declares its own sounds in data/skins/registry.json ("audio" object) instead of a row
// in the built in table. Local skins ship their files only on machines that have the assets layer,
// so the bank adds one only when every file it names resolves through the content layers.
struct LocalSkin {
    std::string weapon;
    std::string id;           // variant ids start with this prefix, or one color's full id
    std::string directory;    // media/<directory>/
    std::string fire;         // fire file stem, numbered 1..variants when variants > 1
    std::string fire_extension = ".wav"; // the mixer also reads .flac, .mp3 and .ogg
    std::string kill_extension;
    float fire_gain = 1;
    float kill_gain = .65f;
    unsigned variants = 1;
    // Optional "actions" metadata. Equip clips are picked in rotation. Reload rows keep their
    // offset in Clip::delay_ms and play one of their variants per reload, like the Primordium
    // timeline (upstream app/site/local/primordium-audio.mjs:11-16 @ f74986c).
    std::vector<Clip> equip;
    std::vector<std::vector<Clip>> reload;
    std::vector<std::vector<Clip>> inspect;
    // level-actions-v1: the rows of a level whose equip, reload or inspect clip is not the top
    // level's. The game plays that level's own clip (often the plain gun's) with its own sounds.
    // They replace the row lists of levels.json. Key: level number from 1.
    std::map<int, std::vector<std::vector<Clip>>> equip_levels, reload_levels;
    std::map<int, std::vector<std::vector<Clip>>> inspect_levels;
    // Melee skins: one row list per light attack, then the heavy attack. They have no shots or kills.
    std::vector<std::vector<std::vector<Clip>>> attacks;
    std::vector<std::vector<Clip>> heavy;
};

class Bank {
public:
    explicit Bank(const std::filesystem::path& root);
    [[nodiscard]] std::vector<std::string> references() const;
    [[nodiscard]] std::optional<std::filesystem::path> resolve(const std::string& path) const;
    // Registry skins whose declared sounds were found when the bank was built.
    [[nodiscard]] const std::vector<LocalSkin>& local_skins() const noexcept { return local_skins_; }
    void preload(Mixer& mixer, std::string_view weapon, std::string_view skin);
    bool play(Mixer& mixer, Cue cue, std::string_view weapon, std::string_view skin = {},
              unsigned stage = 1, std::optional<glm::vec3> position = {}, SpatialMix mix = {},
              bool preload = false, bool stock_actions = false, StockCueContext stock = {}, bool* used_stock = nullptr,
              std::vector<std::uint64_t>* remote_action_voices = nullptr);
    // port: app/fan-audio.js:19-30,56-60 @91eb5be
    [[nodiscard]] static std::string melee_pack(std::string_view skin);
    [[nodiscard]] static std::string rifle_folder(std::string_view weapon, std::string_view skin);
    // Clip names for a melee pack, read from media/<pack>/actions.json (app/fan-audio.js:33-35).
    [[nodiscard]] std::vector<std::string> melee_clip_names(std::string_view pack) const;
    [[nodiscard]] std::string action_file(std::string_view folder, std::string_view action) const;
    // The actions.json manifest paths the audio importer must copy beside each pack's clips.
    [[nodiscard]] static std::vector<std::string> melee_manifests();
    [[nodiscard]] unsigned melee_attack_count(std::string_view pack) const;
    [[nodiscard]] static std::string melee_action_name(std::string_view pack, bool transform,
                                                       bool inspect, bool heavy, unsigned combo,
                                                       av::melee::NaruForm form,
                                                       unsigned attack_count = 1);
    bool play_melee(Mixer& mixer, std::string_view skin, bool transform, bool inspect,
                    bool heavy, unsigned combo, av::melee::NaruForm form,
                    bool preload = false, std::string* selected_clip = nullptr);
    [[nodiscard]] bool occlusion_enabled() const { return occlusion_enabled_; }
    [[nodiscard]] SpatialMix spatial_mix(Cue cue, glm::vec3 listener, glm::vec3 source,
                                         bool occluded, std::string_view weapon = {},
                                         bool drill_fire = false,
                                         std::optional<glm::vec3> shot_direction = {}) const;
    [[nodiscard]] GunfireAspect gunfire_aspect(glm::vec3 listener, glm::vec3 source,
                                               glm::vec3 direction) const;
    [[nodiscard]] float gunfire_gain(GunfireAspect aspect) const;
    // Local announcer lines mapped in data/audio/announcer.json. Missing clips stay silent.
    [[nodiscard]] const std::vector<AnnouncerLine>& announcer_lines() const noexcept
    {
        return announcer_;
    }
    [[nodiscard]] const AnnouncerLine* announcer_line(std::string_view event) const;
    bool play_announcer(Mixer& mixer, std::string_view event, float volume = 1);
    std::size_t play_ambience(Mixer& mixer, std::string_view map);
    // Training feedback only. World sound level is shared by all sources in Mixer.
    void set_kill_volume(float kill) noexcept { kill_volume_ = std::clamp(kill, 0.f, 1.f); }

private:
    // loudness-trims-v1 (data/audio/loudness-trims.json): per file or per folder ("media/x/")
    // multiplier that puts every gun shot / kill sequence at the same loudness.
    [[nodiscard]] static float trim(const std::map<std::string, float, std::less<>>& table,
                                    std::string_view path);
    std::map<std::string, float, std::less<>> fire_trims_, kill_trims_;
    float kill_volume_{1};
    using Timeline = std::vector<std::vector<Clip>>;
    struct StockWeapon {
        std::map<std::string, Timeline, std::less<>> cues;
        unsigned reload_ms{}, reload_empty_ms{};
    };
    void add_stock_audio(const nlohmann::json& manifest);
    std::map<std::string, StockWeapon, std::less<>> stock_audio_;
    void add_local_skins(const nlohmann::json& registry, std::vector<LocalSkin>& into);
    std::vector<FileLayers> layers_;
    std::map<std::string, std::optional<std::filesystem::path>, std::less<>> resolved_;
    std::optional<std::chrono::steady_clock::time_point> holo_last_shot_;
    std::vector<LocalSkin> local_skins_;
    std::vector<LocalSkin> looks_; // level-looks-v1: lower levels with their own sounds, by pack id
    struct AmbientEmitter {
        std::filesystem::path path;
        bool spatial{};
        bool looping{};
        glm::vec3 position{};
    };
    std::map<std::string, std::vector<AmbientEmitter>, std::less<>> ambience_;
    std::vector<Clip> arcane_fire_, arcane_equip_, arcane_reload_, arcane_inspect_;
    std::vector<std::vector<Clip>> primordium_reload_, primordium_inspect_;
    std::array<Clip, cue_names.size()> extra_clips_;
    std::array<float, cue_names.size()> ranges_{};
    // step-falloff-v1: gain = (1 - distance / range) ^ power, so far footsteps fade out.
    std::array<float, cue_names.size()> falloff_powers_{};
    std::map<std::string, float, std::less<>> suppressed_fire_ranges_;
    std::map<std::string, FalloffCurve, std::less<>> falloff_curves_;
    std::array<const FalloffCurve*, cue_names.size()> cue_curves_{};
    std::vector<AnnouncerLine> announcer_;
    float announcer_gain_{1};
    float elevation_{}, above_pitch_{1}, below_pitch_{1}, occluded_gain_{1};
    float direction_angle_deg_{45}, direction_gains_[static_cast<unsigned>(GunfireAspect::count)]{
        1, .8f, .62f};
    bool occlusion_enabled_{}, enemy_equip_enabled_{}, stock_actions_enabled_{};
    bool drill_gunfire_linear_falloff_{}, reference_falloff_{}, directional_gunfire_{};
    std::mt19937 random_{1};
    struct LayeredAudio {
        unsigned variants, intro_ms, loop_ms, stop_ms;
        float tail_gain, shot_gain, inspect_gain, kill_gain;
    };
    std::map<std::string, LayeredAudio, std::less<>> layered_audio_;
    unsigned rotation_{};
    // inspect-press-again-v1: the local player's inspect voices, by clip.
    using Voices = std::map<std::string, std::uint64_t, std::less<>>;
    Voices inspect_voices_;
    // cancelled-moves-v1: a new move ends the sounds of the one it takes over from. Returns the music that goes on.
    Voices take_over(Mixer& mixer, VoiceGroup group, bool own_inspect);
    int previous_body_{-1}, previous_head_{-1}, previous_step_{-1};
};

}
