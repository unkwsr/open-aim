#pragma once

#include "kill_banner_looks.hpp"

#include "av/audio/bank.hpp"
#include "av/core/skin_state.hpp"
#include "av/sim/drill_round.hpp"

#include <memory>

namespace aimval {

class DrillAudio {
public:
    DrillAudio(const std::filesystem::path& root, bool playback, std::string skin = {});
    void step(const av::sim::DrillRound& round, bool alternate, bool tourdeforce_initial_equip = false);
    // replay-controls-v1: after a Watch skip, take the round's counters as heard so the skipped shots,
    // kills, switches and bot foley do not all play at once.
    void skip_to(const av::sim::DrillRound& round);
    void ability_step(const av::sim::AbilityState&, const av::sim::AbilityView&,
                      std::span<const av::sim::AbilityEvent>, std::uint64_t tick,
                      bool shot, bool alternate, unsigned pellets);
    void neon_foley(const av::sim::AbilityState&, const av::sim::AbilityView&,
                    const av::sim::PlayerState&, std::uint64_t tick);
    void remote_ability_step(std::uint64_t actor_id, const av::sim::AbilityState&,
                             const av::sim::AbilityView&, std::span<const av::sim::AbilityEvent>,
                             std::uint64_t tick, const av::sim::PlayerState&,
                             bool shot, bool alternate, unsigned pellets, bool occluded = false);
    void step(const av::sim::PlayerState&, const av::sim::MovementPose&,
              const av::sim::WeaponDefinition&, const av::sim::WeaponState&,
              std::uint64_t shots, bool alternate = false, std::uint32_t swaps = 0,
              bool silent_movement = false, bool ability_weapon = false,
              bool suppress_land = false, bool tourdeforce_initial_equip = false);
    void preload(std::string_view weapon, std::string skin);
    // Loads a skin's sounds without switching the weapon to them yet.
    void warm(std::string_view weapon, const std::string& skin) { bank_.preload(mixer, weapon, skin); }
    void set_volume(float master, float effects);
    void set_feedback_sounds(bool hit_sound, bool kill_sound);
    void set_kill_volume(float kill) noexcept { bank_.set_kill_volume(kill); }
    void set_hit_kit(std::string_view kit) { hit_kit_ = kit; }
    // hit-kit-v1: the web hit kit sound for a target that is neither a dot nor a humanoid bot.
    void play_hit_kit();
    // bot-tracking-blip-v2: BOT TRACKING on-target tick (app/site/aim-audio/track-blip/blip.wav, gain .45).
    void track_blip();
    // skin-finishers-v1: files of content/audio/aim-audio/finishers at the victim.
    void finisher(std::span<const std::string> files, glm::vec3 source);
    void stop_finisher() { mixer.stop(av::audio::VoiceGroup::finisher); }
    void set_announcer_volume(float volume);
    bool announcer(std::string_view event);
    void listen(const av::sim::MovementPose&);
    void positioned(av::audio::Cue, std::string_view weapon, av::sim::Vec3 source, bool occluded = false,
                    std::vector<std::uint64_t>* remote_action_voices = nullptr);
    void enemy_fire(std::string_view weapon, av::sim::Vec3 source, av::sim::Vec3 direction,
                    bool occluded = false, bool drill = false);
    void round_cue(av::audio::Cue cue) { emit(cue, {}); }
    void melee_inspect(av::melee::NaruForm form);
    // melee-hits-v1: knife on a surface (hit-feedback.mjs "knife" = Play_Wp_Melee_Knife_Hit).
    void melee_wall();
    void gun_inspect(std::string_view weapon);
    void confirm_hit(std::string_view weapon, bool headshot);
    void confirm_kill(std::string_view weapon, std::string_view skin, unsigned stage);
    // Skin state (av/core/skin_state.hpp): the held skin's rules and the latest frame's inputs.
    // Sound rules swap the local player's fire, kill, equip, reload and inspect sounds.
    void set_skin_state(std::shared_ptr<const av::skin_state::Program> program,
                        const av::skin_state::Inputs& inputs);
    // A skin file (kill finisher), resolved like registry audio. False when it did not play.
    bool play_skin_sound(const std::string& file, float gain);
    std::size_t start_ambience(std::string_view map);
    void stop_ambience();
    void pause_round()
    {
        if (reload_) mixer.pause_reload();
        else { cancel_marshal_reload_foley(); mixer.stop(); }
    }
    // A new online scene restarts the draw and footstep cadence.
    void reset_equip() noexcept;
    [[nodiscard]] const av::audio::Bank& bank() const noexcept { return bank_; }
    av::audio::Mixer mixer;
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> played{};
    // Cue requests also count when the sound bank has no clip.
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> requested{};
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> remote_requested{};
    std::map<std::string, unsigned, std::less<>> ability_requested;
    std::map<std::string, unsigned, std::less<>> ability_played;
    std::map<std::string, unsigned, std::less<>> remote_ability_requested;
    std::map<std::string, unsigned, std::less<>> remote_ability_played;
    std::map<std::string, unsigned, std::less<>> melee_requested;
    std::map<std::string, unsigned, std::less<>> melee_played;
    // Equip cue requests, one per successful slot switch. The bank may have no clip for a weapon.
    std::uint64_t equip_cues{};
    bool hit_sound_{true};
    bool kill_sound_{true};
    std::string hit_kit_{"ding"};

private:
    struct AbilityTracker {
        std::uint64_t ability_tick = UINT64_MAX;
        std::uint64_t foley_tick = UINT64_MAX;
        bool first_blade_equip = true, sprinting = false, sliding = false;
        bool reyna_devour_loop = false, reyna_dismiss_loop = false, iso_aura_loop = false;
        int previous_tailwind = 0;
        double neon_step_time = 0;
        bool neon_airborne = false;
        int cloud_phase = 0;
        std::int64_t cloud_block = 0;
        std::array<std::int64_t, 3> cloud_zones{-1, -1, -1};
    };
    struct AbilitySpatial {
        glm::vec3 source;
        bool occluded;
        bool cloudLocal = false;
    };
    void play_ability(unsigned group, float gain, unsigned variant = 0,
                      av::audio::VoiceGroup voice = av::audio::VoiceGroup::general, bool loop = false,
                      const AbilitySpatial* spatial = nullptr,
                      av::audio::Cue spatial_cue = av::audio::Cue::step,
                      double offset_seconds = 0);
    void step_abilities(AbilityTracker& tracker, const av::sim::AbilityState&,
                        const av::sim::AbilityView&, std::span<const av::sim::AbilityEvent>,
                        std::uint64_t tick, bool shot, bool alternate, unsigned pellets,
                        const AbilitySpatial* spatial);
    void step_neon_foley(AbilityTracker& tracker, const av::sim::AbilityState&,
                         const av::sim::AbilityView&, const av::sim::PlayerState&,
                         std::uint64_t tick, const AbilitySpatial* spatial);
    void emit(av::audio::Cue, std::string_view weapon, unsigned stage = 1,
              av::audio::StockCueContext stock = {});
    void play(av::audio::Cue, std::string_view weapon, std::string_view skin, unsigned stage,
              std::optional<glm::vec3> source = {}, av::audio::SpatialMix mix = {},
              av::audio::StockCueContext stock = {}, std::vector<std::uint64_t>* remote_action_voices = nullptr);
    void trace(std::string message) const;
    av::audio::Bank bank_;
    kill_banner_looks::Table banner_looks_; // kill sounds count like the skin's banner
    std::string skin_;
    std::shared_ptr<const av::skin_state::Program> skin_program_;
    av::skin_state::Inputs skin_inputs_;
    bool skin_sound_override(av::audio::Cue cue);
    std::map<std::string, std::string, std::less<>> skins_;
    struct ActorFoley {
        std::uint64_t tick{}, born{};
        double step_time{};
        bool airborne{}, reloading{};
        std::vector<std::uint64_t> action_voices;
    };
    std::map<std::uint32_t, ActorFoley> actor_foley_;
    struct BotShieldSeen {
        std::uint64_t born{};
        bool shield{};
    };
    std::map<decltype(av::sim::DrillBot::id), BotShieldSeen> bot_shields_;
    // flash-audio-v1: which Phoenix flash sounds already played, per throw (bot id, thrownAt).
    struct FlashSoundSeen {
        bool pre{}, post{}, broken{};
    };
    std::map<std::pair<std::uint32_t, double>, FlashSoundSeen> flash_sounds_;
    std::uint64_t flash_tick_{};
    std::size_t flash_pops_{}; // agent-flash-v1: flashes() already given a pop sound
    void flash_step(const av::sim::DrillRound& round);
    void agent_flash_step(const av::sim::DrillRound& round, double now);
    // flash-audio-follow-v1: positioned flash voices follow the flash (web Kp frame: panner
    // position and min(1.5, 10 / distance) gain updated every frame).
    struct FlashVoice {
        std::uint64_t id{};
        av::sim::DrillFlashThrow shot;
        bool orb{};
        float volume{1};
    };
    std::vector<FlashVoice> flash_voices_;
    void track_flash_voice(const av::sim::DrillFlashThrow& shot, bool orb, float volume);
    void follow_flash_voices(const av::sim::DrillRound& round, double now);
    std::uint64_t shots_{}, kills_{};
    std::int64_t reload_{};
    bool short_reload_{}, stock_reload_{};
    // Own stock Marshal's scheduled reload outro may outlive the gameplay reload.
    std::uint64_t marshal_foley_first_{}, marshal_foley_last_{};
    void cancel_marshal_reload_foley();
    std::int64_t melee_tick_{-1};
    av::melee::NaruForm melee_form_{av::melee::NaruForm::katana};
    std::uint64_t folder_inspect_voice_{};
    bool equipped_{}, gun_inspecting_{}, stock_equip_{}, hands_taken_{};
    std::uint32_t equip_count_{};
    bool airborne_{};
    double airborne_height_{}, step_time_{};
    glm::vec3 listener_{};
    std::optional<float> master_volume_;
    float effects_volume_{1};
    float announcer_volume_{1};
    bool trace_enabled_{};
    int previous_knife_wall_ = -1;
    AbilityTracker local_ability_{};
    std::map<std::uint64_t, AbilityTracker> remote_abilities_;
    std::array<unsigned, 64> ability_variants_{};
};

}
