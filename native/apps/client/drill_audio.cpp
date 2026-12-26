#include "drill_audio.hpp"

#include "av/core/path_text.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/reload_timing.hpp"

#include <random>
#include "av/audio/ability_cues.hpp"
#include "av/core/log.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <glm/geometric.hpp>
#include <filesystem>
#include <map>
#include <vector>

namespace aimval {
namespace {

glm::vec3 position(av::sim::Vec3 value)
{
    return {float(value.x), float(value.y), float(value.z)};
}

}

DrillAudio::DrillAudio(const std::filesystem::path& root, bool playback, std::string skin)
    : mixer(playback), bank_(root), banner_looks_(kill_banner_looks::load(root)), skin_(std::move(skin))
{
    const auto* enabled = std::getenv("AIMVAL_AUDIO_TRACE");
    trace_enabled_ = enabled && std::string_view(enabled) == "1";
}

void DrillAudio::trace(std::string message) const
{
    static const auto started = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    av::log(av::LogLevel::debug, std::format("audio +{} ms {}", ms, message));
}

void DrillAudio::play(av::audio::Cue cue, std::string_view weapon, std::string_view skin,
                      unsigned stage, std::optional<glm::vec3> source, av::audio::SpatialMix mix,
                      av::audio::StockCueContext stock, std::vector<std::uint64_t>* remote_action_voices)
{
    const auto index = static_cast<unsigned>(cue);
    ++requested[index];
    if (source) ++remote_requested[index];
    if (!source && skin_program_ && skin_sound_override(cue)) {
        ++played[index];
        return;
    }
    if (cue == av::audio::Cue::kill) stage = av::kill_look_sound(banner_looks_.look(skin, stage));
    const bool marshal_reload = !source && cue == av::audio::Cue::reload && weapon == "marshal";
    const auto previous_voice = marshal_reload ? mixer.last_voice() : 0;
    bool used_stock = false;
    const bool started = bank_.play(mixer, cue, weapon, skin, stage, source, mix, false, true,
                                    stock, &used_stock, remote_action_voices);
    if (!source && cue == av::audio::Cue::equip) stock_equip_ = used_stock;
    else if (!source && (cue == av::audio::Cue::reload || cue == av::audio::Cue::inspect))
        stock_equip_ = false;
    if (!source && cue == av::audio::Cue::reload) stock_reload_ = used_stock;
    if (marshal_reload && used_stock && mixer.last_voice() > previous_voice) {
        marshal_foley_first_ = previous_voice + 1;
        marshal_foley_last_ = mixer.last_voice();
    }
    played[index] += started;
    if (trace_enabled_) {
        const auto p = source.value_or(listener_);
        trace(std::format("{} {} weapon={} position=({:.3f},{:.3f},{:.3f}) "
            "listener=({:.3f},{:.3f},{:.3f}) gain={:.3f} played={}",
            source ? "remote" : "local", av::audio::cue_names[index], weapon,
            p.x, p.y, p.z, listener_.x, listener_.y, listener_.z, mix.gain, started));
    }
}

void DrillAudio::cancel_marshal_reload_foley()
{
    if (!marshal_foley_first_) return;
    for (auto id = marshal_foley_first_; id <= marshal_foley_last_; ++id) mixer.stop_voice(id);
    marshal_foley_first_ = marshal_foley_last_ = 0;
}

void DrillAudio::gun_inspect(std::string_view weapon)
{
    // Restarting the pose must leave an active custom inspect voice playing.
    const auto it = skins_.find(weapon);
    const auto* entry = av::custom_skins::find(it == skins_.end() ? skin_ : it->second);
    const bool single = entry && entry->audio && !entry->has('l') && entry->weapon == weapon;
    if (single && gun_inspecting_ && mixer.voice_active(folder_inspect_voice_)) return;
    const auto before = mixer.last_voice();
    emit(av::audio::Cue::inspect, weapon);
    folder_inspect_voice_ = single && mixer.last_voice() != before ? mixer.last_voice() : 0;

}

void DrillAudio::emit(av::audio::Cue cue, std::string_view weapon, unsigned stage,
                      av::audio::StockCueContext stock)
{
    if (cue == av::audio::Cue::inspect || cue == av::audio::Cue::equip || cue == av::audio::Cue::reload)
        cancel_marshal_reload_foley();
    if (cue == av::audio::Cue::inspect) gun_inspecting_ = true;
    if (cue == av::audio::Cue::equip || cue == av::audio::Cue::reload) {
        folder_inspect_voice_ = 0;
        gun_inspecting_ = false;
    }
    const auto skin = skins_.find(weapon);
    const auto& id = skin != skins_.end() ? skin->second : skin_;
    play(cue, weapon, weapon == "melee" ? av::melee::form_id(id, melee_form_) : id, stage, {}, {}, stock);
}

void DrillAudio::positioned(av::audio::Cue cue, std::string_view weapon,
                            av::sim::Vec3 source, bool occluded,
                            std::vector<std::uint64_t>* remote_action_voices)
{
    const auto point = position(source);
    play(cue, weapon, {}, 1, point, bank_.spatial_mix(cue, listener_, point, occluded, weapon),
         {}, remote_action_voices);
}

void DrillAudio::enemy_fire(std::string_view weapon, av::sim::Vec3 source,
                            av::sim::Vec3 direction, bool occluded, bool drill)
{
    const auto point = position(source);
    const auto shot = position(direction);
    const auto mix = bank_.spatial_mix(av::audio::Cue::enemy, listener_, point, occluded,
                                       weapon, drill, shot);
    if (trace_enabled_) {
        const auto aspect = bank_.gunfire_aspect(listener_, point, shot);
        trace(std::format("enemy-fire weapon={} aspect={} gain={:.3f} pitch={:.3f}",
                          weapon, av::audio::gunfire_aspect_names[static_cast<unsigned>(aspect)],
                          mix.gain, mix.pitch));
    }
    play(av::audio::Cue::enemy, weapon, {}, 1, point, mix,
         {.aspect = bank_.gunfire_aspect(listener_, point, shot)});
}

void DrillAudio::preload(std::string_view weapon, std::string skin)
{
    bank_.preload(mixer, weapon, skin);
    if (const auto other = av::melee::form_id(skin, av::melee::NaruForm::kunai); weapon == "melee" && other != skin) {
        bank_.preload(mixer, weapon, other); // knife-forms-v1
    }
    skins_.insert_or_assign(std::string(weapon), std::move(skin));
}

void DrillAudio::set_volume(float master, float effects)
{
    if (master == master_volume_ && effects == effects_volume_) return;
    master_volume_ = master;
    effects_volume_ = effects;
    mixer.volume(master);
    mixer.channel_gains(effects_volume_, announcer_volume_);
    if (trace_enabled_) {
        trace(std::format("volume master={:.3f} effects={:.3f}", master, effects));
    }
}

void DrillAudio::set_announcer_volume(float volume)
{
    const auto value = std::clamp(volume, 0.f, 1.f);
    if (value == announcer_volume_) return;
    announcer_volume_ = value;
    mixer.channel_gains(effects_volume_, announcer_volume_);
    if (trace_enabled_) {
        trace(std::format("announcer volume={:.3f}", announcer_volume_));
    }
}

bool DrillAudio::announcer(std::string_view event)
{
    const bool started = bank_.play_announcer(mixer, event, 1.f);
    if (trace_enabled_) {
        trace(std::format("announcer event={} volume={:.3f} played={}", event,
                          announcer_volume_, started));
    }
    return started;
}

void DrillAudio::set_feedback_sounds(bool hit_sound, bool kill_sound)
{
    hit_sound_ = hit_sound;
    kill_sound_ = kill_sound;
}

void DrillAudio::confirm_hit(std::string_view weapon, bool headshot)
{
    if (!hit_sound_) return;
    emit(headshot ? av::audio::Cue::head : av::audio::Cue::body, weapon);
}

namespace {
// hit-kit-v1: Dc2Dm9E6.js ca{} / de(): oscillator with an exponential pitch sweep from..to over
// decay, gain 0.0001 -> gain in 4 ms -> 0.0001 at decay, stopped 20 ms after.
struct KitTone { int type; double from, to, gain, decay, offset; }; // 0 sine, 1 triangle, 2 saw

std::vector<KitTone> hit_kit_tones(std::string_view kit)
{
    if (kit == "thud") return {{0, 200, 80, .3, .14, 0}};
    if (kit == "double") return {{1, 1250, 1050, .12, .035, 0}, {1, 1250, 1050, .12, .035, .05}};
    if (kit == "chirp") return {{2, 520, 1600, .12, .07, 0}};
    return {{1, 1400, 820, .16, .07, 0}, {0, 260, 180, .1, .05, 0}}; // ding (default)
}

std::vector<float> render_hit_kit(std::string_view kit)
{
    constexpr double rate = av::audio::Mixer::sample_rate;
    const auto tones = hit_kit_tones(kit);
    double length = 0;
    for (const auto& t : tones) length = std::max(length, t.offset + t.decay + .02);
    const auto frames = static_cast<std::size_t>(length * rate) + 1;
    std::vector<float> mono(frames, 0.f);
    for (const auto& t : tones) {
        double phase = 0;
        const auto start = static_cast<std::size_t>(t.offset * rate);
        const auto stop = std::min(frames, static_cast<std::size_t>((t.offset + t.decay + .02) * rate));
        for (auto i = start; i < stop; ++i) {
            const double at = (i - start) / rate;
            const double freq = at < t.decay ? t.from * std::pow(t.to / t.from, at / t.decay) : t.to;
            double gain;
            if (at < .004) gain = 1e-4 * std::pow(t.gain / 1e-4, at / .004);
            else if (at < t.decay) gain = t.gain * std::pow(1e-4 / t.gain, (at - .004) / (t.decay - .004));
            else gain = 1e-4;
            const double wave = t.type == 0 ? std::sin(phase * 2 * 3.141592653589793)
                : t.type == 1 ? 1 - 4 * std::abs(phase - .5)
                : 2 * phase - 1;
            mono[i] += static_cast<float>(wave * gain);
            phase = std::fmod(phase + freq / rate, 1.0);
        }
    }
    std::vector<float> out(frames * av::audio::Mixer::channels);
    for (std::size_t i = 0; i < frames; ++i)
        for (unsigned c = 0; c < av::audio::Mixer::channels; ++c) out[i * av::audio::Mixer::channels + c] = mono[i];
    return out;
}
} // namespace

void DrillAudio::finisher(std::span<const std::string> files, glm::vec3 source)
{
    for (const auto& file : files) {
        if (const auto path = bank_.resolve("aim-audio/finishers/" + file)) {
            mixer.play(*path, .9f, 1, source, av::audio::VoiceGroup::finisher);
        }
    }
}

void DrillAudio::track_blip()
{
    static std::optional<std::filesystem::path> file;
    static bool looked = false;
    if (!looked) {
        looked = true;
        std::vector<std::filesystem::path> starts;
        if (const auto upstream = av::env_path("AIMVAL_UPSTREAM"); !upstream.empty()) {
            const auto p = std::filesystem::path(upstream) / "app" / "site" / "aim-audio" / "track-blip" / "blip.wav";
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) file = p;
            // installed-layout-v1: an installed game has resources/site, not app/site.
            const auto q = std::filesystem::path(upstream) / "site" / "aim-audio" / "track-blip" / "blip.wav";
            if (!file && std::filesystem::is_regular_file(q, ec)) file = q;
        }
        std::error_code ec;
        for (auto dir = std::filesystem::current_path(ec); !file && !dir.empty(); dir = dir.parent_path()) {
            const auto p = dir / "original" / "app" / "site" / "aim-audio" / "track-blip" / "blip.wav";
            if (std::filesystem::is_regular_file(p, ec)) file = p;
            if (dir == dir.root_path()) break;
        }
        if (!file) av::log(av::LogLevel::warning, "BOT TRACKING blip.wav not found");
    }
    if (file) mixer.play(*file, .45f, 1, std::nullopt, av::audio::VoiceGroup::feedback);
}

void DrillAudio::play_hit_kit()
{
    static std::map<std::string, std::filesystem::path, std::less<>> files;
    auto found = files.find(hit_kit_);
    if (found == files.end()) {
        std::error_code ec;
        const auto dir = std::filesystem::temp_directory_path(ec) / "aimval-hit-kits";
        std::filesystem::create_directories(dir, ec);
        const std::string_view name = hit_kit_ == "thud" || hit_kit_ == "double" ||
            hit_kit_ == "chirp" ? std::string_view(hit_kit_) : "ding";
        const auto path = dir / std::format("{}.wav", name);
        if (!std::filesystem::exists(path, ec)) {
            // odd-pcs-v1: no usable temp folder = no hit sound, not the end of the round.
            try { av::audio::write_wave(path, render_hit_kit(hit_kit_)); }
            catch (const std::exception& error) {
                av::log(av::LogLevel::warning, std::string("Hit sound not written: ") + error.what());
            }
        }
        found = files.emplace(hit_kit_, path).first;
    }
    mixer.play(found->second, 1, 1, std::nullopt, av::audio::VoiceGroup::feedback);
}

void DrillAudio::set_skin_state(std::shared_ptr<const av::skin_state::Program> program,
                                const av::skin_state::Inputs& inputs)
{
    if (program && !program->has(av::skin_state::Kind::sound)) program.reset();
    skin_program_ = std::move(program);
    skin_inputs_ = inputs;
}

bool DrillAudio::play_skin_sound(const std::string& file, float gain)
{
    const auto path = bank_.resolve(file);
    if (!path) {
        av::log(av::LogLevel::warning, "Skin sound not found: " + file);
        return false;
    }
    return mixer.play(*path, gain, 1, std::nullopt, av::audio::VoiceGroup::kill);
}

bool DrillAudio::skin_sound_override(av::audio::Cue cue)
{
    using av::audio::Cue;
    if (cue != Cue::fire && cue != Cue::kill && cue != Cue::equip && cue != Cue::reload &&
        cue != Cue::inspect) return false;
    // The round's kill count as this DrillAudio has heard it, so a kill sound rule sees the kill
    // it is playing for (the frame's inputs lag one frame behind).
    auto inputs = skin_inputs_;
    inputs.round_kills = std::max<std::uint64_t>(inputs.round_kills, kills_);
    const auto pick = av::skin_state::pick_sound(*skin_program_, inputs,
                                                 av::audio::cue_names[static_cast<unsigned>(cue)]);
    if (!pick) return false;
    const auto path = bank_.resolve(std::string(pick->file));
    if (!path) return false; // missing file: the stock sound plays
    const auto group = cue == Cue::fire ? av::audio::VoiceGroup::local_player
        : cue == Cue::kill ? av::audio::VoiceGroup::kill : av::audio::VoiceGroup::action;
    if (group == av::audio::VoiceGroup::action) mixer.cut(group);
    return mixer.play(*path, pick->gain, 1, std::nullopt, group);
}

void DrillAudio::confirm_kill(std::string_view weapon, std::string_view skin, unsigned stage)
{
    if (!kill_sound_) return;
    play(av::audio::Cue::kill, weapon, skin, stage);
}

std::size_t DrillAudio::start_ambience(std::string_view map)
{
    const auto started = bank_.play_ambience(mixer, map);
    if (trace_enabled_) trace(std::format("ambience map={} voices={}", map, started));
    return started;
}

void DrillAudio::stop_ambience()
{
    mixer.stop(av::audio::VoiceGroup::ambience);
}

void DrillAudio::reset_equip() noexcept
{
    cancel_marshal_reload_foley();
    equipped_ = false;
    hands_taken_ = false;
    stock_equip_ = false;
    stock_reload_ = false;
    step_time_ = 0;
    reload_ = 0;
    melee_tick_ = -1;
    mixer.stop(av::audio::VoiceGroup::action);
    mixer.stop(av::audio::VoiceGroup::remote_action);
    actor_foley_.clear();
    mixer.stop(av::audio::VoiceGroup::ability_loop);
    mixer.stop(av::audio::VoiceGroup::ability_slide);
    mixer.stop(av::audio::VoiceGroup::ability_air);
    mixer.stop(av::audio::VoiceGroup::remote_ability_loop);
    mixer.stop(av::audio::VoiceGroup::remote_ability_slide);
    mixer.stop(av::audio::VoiceGroup::remote_ability_air);
    for (auto group : {av::audio::VoiceGroup::cloud_flight, av::audio::VoiceGroup::cloud_zone0,
                       av::audio::VoiceGroup::cloud_zone1, av::audio::VoiceGroup::cloud_zone2}) {
        mixer.stop(group);
    }
    local_ability_ = {};
    remote_abilities_.clear();
}

void DrillAudio::play_ability(unsigned group, float gain, unsigned variant,
                              av::audio::VoiceGroup voice, bool loop,
                              const AbilitySpatial* spatial, av::audio::Cue spatial_cue,
                              double offset_seconds)
{
    const auto path = av::audio::ability_clip(av::audio::ability_cues[group], variant);
    ++ability_requested[path];
    if (spatial && !spatial->cloudLocal) ++remote_ability_requested[path];
    av::audio::SpatialMix mix{1.f, 1.f};
    if (spatial && spatial->cloudLocal) {
        mix.gain = 1.f / (1.f + glm::length(spatial->source - listener_) / 12.f);
    } else if (spatial) {
        mix = bank_.spatial_mix(spatial_cue, listener_, spatial->source, spatial->occluded);
        if (mix.gain <= 0) return;
    }
    if (const auto resolved = bank_.resolve(path)) {
        const auto origin = spatial ? std::optional(spatial->source) : std::nullopt;
        if (mixer.play(*resolved, gain * mix.gain, mix.pitch, origin, voice, 0, loop,
                       offset_seconds)) {
            ++ability_played[path];
            if (spatial && !spatial->cloudLocal) ++remote_ability_played[path];
        }
    }
}

// Upstream jett.mjs:59-72 and neon.mjs:63-76 @ 91eb5be.
void DrillAudio::step_abilities(AbilityTracker& tracker, const av::sim::AbilityState& state,
                                const av::sim::AbilityView& view,
                                std::span<const av::sim::AbilityEvent> events,
                                std::uint64_t tick, bool shot, bool alternate, unsigned pellets,
                                const AbilitySpatial* spatial)
{
    using namespace av::sim;
    using av::audio::Cue;
    using av::audio::VoiceGroup;
    static_assert(std::tuple_size_v<decltype(ability_variants_)> == av::audio::ability_cues.size());
    const auto oneshot_group = spatial ? VoiceGroup::remote_action : VoiceGroup::general;
    const auto loop_group = spatial ? VoiceGroup::remote_ability_loop : VoiceGroup::ability_loop;
    const auto slide_group = spatial ? VoiceGroup::remote_ability_slide : VoiceGroup::ability_slide;
    const auto air_group = spatial ? VoiceGroup::remote_ability_air : VoiceGroup::ability_air;
    if (tracker.ability_tick == tick) return;
    if (tracker.ability_tick != UINT64_MAX && tick < tracker.ability_tick) {
        if (!spatial) {
            reset_equip();
        } else {
            mixer.stop(loop_group);
            mixer.stop(slide_group);
            mixer.stop(air_group);
            tracker = {};
        }
    }
    tracker.ability_tick = tick;
    if (!spatial && (!state.enabled || state.agent != AgentId::jett)) {
        for (auto group : {VoiceGroup::cloud_flight, VoiceGroup::cloud_zone0,
                           VoiceGroup::cloud_zone1, VoiceGroup::cloud_zone2}) mixer.stop(group);
        tracker.cloud_phase = 0;
        tracker.cloud_block = 0;
        tracker.cloud_zones.fill(-1);
    }
    if (state.enabled && state.agent == AgentId::jett) {
        for (const auto& event : events) {
            if (event.type == AbilityEventType::accepted && event.slot == AbilitySlot::e)
                play_ability(0, .4f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::start && event.reason == "dash")
                play_ability(1, .4f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::accepted && event.slot == AbilitySlot::q)
                play_ability(2, .4f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::accepted && event.slot == AbilitySlot::c)
                play_ability(47, .4f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::swap && event.slot == AbilitySlot::x &&
                event.reason == "equip") {
                play_ability(tracker.first_blade_equip ? 3 : 4, .4f, 0, oneshot_group, false,
                             spatial, Cue::step);
                tracker.first_blade_equip = false;
            }
        }
        if (state.bladestormActive && tracker.previous_tailwind == 3 && state.tailwindPhase != 3)
            play_ability(5, .4f, 0, oneshot_group, false, spatial, Cue::step);
        if (!spatial) {
            // upstream-pick-a89394b / 40c9e62: Jett Cloudburst audio (cues 46..50).
            const auto& cloud = state.cloudburst;
            if (state.bladestormActive && tracker.cloud_block > static_cast<std::int64_t>(tick) - 1
                && cloud.blockUntil <= static_cast<std::int64_t>(tick)) {
                play_ability(46, .4f);
            }
            const AbilitySpatial flight{position(cloud.position), false, true};
            if (cloud.phase == 2 && tracker.cloud_phase != 2) {
                play_ability(48, .18f, 0, VoiceGroup::cloud_flight, true, &flight, Cue::step,
                             (static_cast<std::int64_t>(tick) - cloud.since) * tick_seconds);
            } else if (cloud.phase != 2 && tracker.cloud_phase == 2) {
                mixer.stop(VoiceGroup::cloud_flight);
            }
            if (cloud.phase == 2) mixer.move(VoiceGroup::cloud_flight, flight.source,
                .18f / (1.f + glm::length(flight.source - listener_) / 12.f));
            constexpr std::array zoneGroups{VoiceGroup::cloud_zone0, VoiceGroup::cloud_zone1,
                                             VoiceGroup::cloud_zone2};
            for (std::size_t i = 0; i < cloud.zones.size(); ++i) {
                const auto& zone = cloud.zones[i];
                if (zone.bornTick != tracker.cloud_zones[i]) {
                    mixer.stop(zoneGroups[i]);
                    if (zone.bornTick >= 0) {
                        const AbilitySpatial location{position(zone.position), false, true};
                        if (zone.bornTick == static_cast<std::int64_t>(tick))
                            play_ability(49, .32f, 0, oneshot_group, false, &location, Cue::step);
                        play_ability(50, .18f, 0, zoneGroups[i], true, &location, Cue::step,
                                     (static_cast<std::int64_t>(tick) - zone.bornTick) * tick_seconds);
                    }
                    tracker.cloud_zones[i] = zone.bornTick;
                }
                if (zone.bornTick >= 0) {
                    const auto location = position(zone.position);
                    mixer.move(zoneGroups[i], location,
                               .18f / (1.f + glm::length(location - listener_) / 12.f));
                }
            }
            tracker.cloud_phase = cloud.phase;
            tracker.cloud_block = cloud.blockUntil;
        }
        if (state.bladestormActive && shot) {
            play_ability(6, alternate ? .22f : .4f, 0, oneshot_group, false, spatial, Cue::enemy);
            if (alternate) {
                play_ability(7, .25f, std::clamp(pellets, 1u, 5u) - 1, oneshot_group, false,
                             spatial, Cue::enemy);
                play_ability(8, .22f, 0, oneshot_group, false, spatial, Cue::enemy);
            }
        }
        tracker.previous_tailwind = state.tailwindPhase;
    } else if (state.enabled && state.agent == AgentId::neon) {
        for (const auto& event : events) {
            if (event.type == AbilityEventType::start && event.reason == "high-gear")
                play_ability(9, .38f, 0, oneshot_group, false, spatial, Cue::step);
        }
        if (view.sprinting && !tracker.sprinting) {
            play_ability(10, .16f, 0, loop_group, true, spatial, Cue::step);
            play_ability(10, .07f, 1, loop_group, true, spatial, Cue::step);
        } else if (!view.sprinting && tracker.sprinting) {
            mixer.fade(loop_group, 250);
        }
        if (view.sliding && !tracker.sliding) {
            const unsigned variant = ability_variants_[11]++;
            play_ability(11, .3f, variant, slide_group, false, spatial, Cue::step);
            play_ability(12, .26f, variant, slide_group, false, spatial, Cue::step);
            play_ability(13, .24f, variant, slide_group, false, spatial, Cue::step);
            play_ability(14, .14f, variant, slide_group, false, spatial, Cue::step);
        } else if (!view.sliding && tracker.sliding) {
            mixer.fade(slide_group, 200);
        }
        tracker.sprinting = view.sprinting;
        tracker.sliding = view.sliding;
    } else if (state.enabled && state.agent == AgentId::reyna) {
        // agent-kits-v1: aim-audio/reyna.mjs
        for (const auto& event : events) {
            if (event.type == AbilityEventType::start && event.reason == "devour")
                play_ability(20, .42f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end &&
                (event.reason == "devour" || event.reason == "lineOfSight")) {
                if (tracker.reyna_devour_loop) {
                    mixer.stop(loop_group);
                    tracker.reyna_devour_loop = false;
                }
                play_ability(22, .42f, 0, oneshot_group, false, spatial, Cue::step);
            }
            if (event.type == AbilityEventType::start && event.reason == "dismiss")
                play_ability(23, .42f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end &&
                (event.reason == "dismiss" || event.reason == "early")) {
                if (tracker.reyna_dismiss_loop) {
                    mixer.stop(loop_group);
                    tracker.reyna_dismiss_loop = false;
                }
                play_ability(25, .42f, 0, oneshot_group, false, spatial, Cue::step);
            }
        }
        if (view.reynaDevouring && !tracker.reyna_devour_loop) {
            play_ability(21, .18f, 0, loop_group, true, spatial, Cue::step);
            tracker.reyna_devour_loop = true;
        } else if (!view.reynaDevouring && tracker.reyna_devour_loop) {
            mixer.stop(loop_group);
            tracker.reyna_devour_loop = false;
        }
        if (view.reynaDismissing && !tracker.reyna_dismiss_loop) {
            play_ability(24, .18f, 0, loop_group, true, spatial, Cue::step);
            tracker.reyna_dismiss_loop = true;
        } else if (!view.reynaDismissing && tracker.reyna_dismiss_loop) {
            mixer.stop(loop_group);
            tracker.reyna_dismiss_loop = false;
        }
    } else if (state.enabled && state.agent == AgentId::iso) {
        // agent-kits-v1: aim-audio/iso.mjs
        for (const auto& event : events) {
            if (event.type == AbilityEventType::start && event.reason == "isoFocusStart")
                play_ability(26, .38f, 0, oneshot_group, false, spatial, Cue::step);
            if ((event.type == AbilityEventType::start || event.type == AbilityEventType::refill) &&
                event.reason == "isoShieldForm") {
                play_ability(27, .40f, 0, oneshot_group, false, spatial, Cue::step);
                play_ability(28, .28f, 0, oneshot_group, false, spatial, Cue::step);
            }
            if (event.type == AbilityEventType::refill && event.reason == "isoShieldRefresh") {
                play_ability(29, .40f, 0, oneshot_group, false, spatial, Cue::step);
                play_ability(30, .28f, 0, oneshot_group, false, spatial, Cue::step);
            }
            if (event.type == AbilityEventType::refill &&
                (event.reason == "isoShieldForm" || event.reason == "isoShieldRefresh"))
                play_ability(33, .45f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::start && event.reason == "isoOrbSpawn")
                play_ability(32, .40f, ability_variants_[32]++, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end && event.reason == "isoOrbTimeout")
                play_ability(34, .32f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end && event.reason == "isoShieldBreak") {
                play_ability(35, .50f, 0, oneshot_group, false, spatial, Cue::step);
                play_ability(36, .35f, 0, oneshot_group, false, spatial, Cue::step);
            }
            if (event.type == AbilityEventType::end && event.reason == "isoShieldTimeout")
                play_ability(37, .34f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end && event.reason == "isoFocusEnd")
                play_ability(38, .34f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::charge && event.reason == "isoRecharge")
                play_ability(39, .30f, 0, oneshot_group, false, spatial, Cue::step);
        }
        if (view.isoFocusSeconds > 0.f && !tracker.iso_aura_loop) {
            play_ability(31, .16f, 0, loop_group, true, spatial, Cue::step);
            tracker.iso_aura_loop = true;
        } else if (view.isoFocusSeconds <= 0.f && tracker.iso_aura_loop) {
            mixer.fade(loop_group, 300);
            tracker.iso_aura_loop = false;
        }
    } else if (state.enabled && state.agent == AgentId::raze) {
        // agent-kits-v1: aim-audio/raze-kit.mjs
        for (const auto& event : events) {
            if (event.type == AbilityEventType::start && event.reason == "razeUltEquip") {
                play_ability(40, .35f, 0, oneshot_group, false, spatial, Cue::step);
                play_ability(41, .35f, 0, oneshot_group, false, spatial, Cue::step);
            }
            if (event.type == AbilityEventType::start && event.reason == "razeSatchelThrow")
                play_ability(42, .50f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end && event.reason == "razeSatchelBoom")
                play_ability(43, .50f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::shot && event.reason == "razeRocketFire")
                play_ability(44, .50f, 0, oneshot_group, false, spatial, Cue::step);
            if (event.type == AbilityEventType::end && event.reason == "razeRocketBoom")
                play_ability(45, .65f, 0, oneshot_group, false, spatial, Cue::step);
        }
    } else if (state.enabled && state.agent == AgentId::cypher) {
        for (const auto& event : events) {
            if (event.reason == "trapwire_equip")
                play_ability(52, .40f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "trapwire")
                play_ability(53, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "trapwire_trigger")
                play_ability(54, .55f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "trapwire_zap")
                play_ability(55, .55f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "cage")
                play_ability(56, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "cage_activate")
                play_ability(57, .50f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "camera_equip")
                play_ability(58, .40f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "camera")
                play_ability(59, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "camera_possess")
                play_ability(60, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "camera_unpossess")
                play_ability(61, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "dart")
                play_ability(62, .45f, 0, oneshot_group, false, spatial, Cue::step);
            else if (event.reason == "dart_hit") {
                play_ability(62, .45f, 0, oneshot_group, false, spatial, Cue::step);
                play_ability(63, .55f, 0, oneshot_group, false, spatial, Cue::step);
            } else if (event.reason == "trapwire_pickup" || event.reason == "camera_pickup") {
                play_ability(53, .35f, 0, oneshot_group, false, spatial, Cue::step);
            }
        }
    } else if (state.enabled && state.agent == AgentId::hush) {
        // hush-kit-v1: her own sounds when they were extracted on this PC (aim-audio/hush/<file>.wav),
        // until then the nearest sound of another agent, so no cast is silent.
        struct HushCue {
            std::string_view reason, file;
            unsigned stand_in; // av::audio::ability_cues
            float gain;
        };
        static constexpr HushCue hush_cues[]{
            {"flow", "flow-windup", 0, .35f},       {"flowDash", "flow-dash", 1, .40f},
            {"diceEquip", "dice-equip", 56, .28f},  {"diceThrow", "dice-throw", 42, .40f},
            {"diceHold", "dice-hold", 59, .30f},    {"diceRedirect", "dice-redirect", 62, .40f},
            {"flashWindup", "flash-windup", 58, .35f}, {"flashPop", "flash-pop", 63, .55f},
            {"pullWindup", "pull-windup", 54, .40f},   {"pullPop", "pull-pop", 57, .55f},
            {"concussed", "concussed", 55, .45f},
            {"suspensionEquip", "suspension-equip", 40, .35f}, {"suspensionFire", "suspension-fire", 44, .40f},
            {"suspensionPop", "suspension-pop", 57, .60f},
        };
        for (const auto& event : events) {
            if (event.type == AbilityEventType::rejected || event.type == AbilityEventType::end) continue;
            const auto cue = std::ranges::find(hush_cues, event.reason, &HushCue::reason);
            if (cue == std::end(hush_cues)) continue;
            // Her dice sound different: <file>-q.wav and <file>-e.wav.
            const std::string stem = "aim-audio/hush/" + std::string(cue->file);
            auto own = bank_.resolve(stem + (event.slot == AbilitySlot::e ? "-e.wav" : "-q.wav"));
            if (!own) own = bank_.resolve(stem + ".wav");
            constexpr float own_gain = .42f; // the files keep the game's balance among themselves
            if (own && !spatial) (void)mixer.play(*own, own_gain, 1.f, std::nullopt, oneshot_group);
            else play_ability(cue->stand_in, cue->gain, 0, oneshot_group, false, spatial, Cue::step);
        }
    } else if (tracker.sprinting || tracker.sliding || tracker.reyna_devour_loop
               || tracker.reyna_dismiss_loop || tracker.iso_aura_loop) {
        mixer.stop(loop_group);
        mixer.stop(slide_group);
        tracker.sprinting = tracker.sliding = false;
        tracker.reyna_devour_loop = tracker.reyna_dismiss_loop = tracker.iso_aura_loop = false;
    }
}

// Upstream aim-audio/neon.mjs:10-14,73-84 @ 91eb5be.
void DrillAudio::step_neon_foley(AbilityTracker& tracker, const av::sim::AbilityState& state,
                                 const av::sim::AbilityView& view,
                                 const av::sim::PlayerState& player, std::uint64_t tick,
                                 const AbilitySpatial* spatial)
{
    using av::audio::Cue;
    using av::audio::VoiceGroup;
    const auto oneshot_group = spatial ? VoiceGroup::remote_action : VoiceGroup::general;
    const auto air_group = spatial ? VoiceGroup::remote_ability_air : VoiceGroup::ability_air;
    if (!state.enabled || state.agent != av::sim::AgentId::neon || !state.highGear) {
        if (tracker.foley_tick != UINT64_MAX) mixer.fade(air_group, 100);
        tracker.foley_tick = UINT64_MAX;
        tracker.neon_step_time = 0;
        tracker.neon_airborne = false;
        return;
    }
    if (tracker.foley_tick == tick) return;
    const bool first = tracker.foley_tick == UINT64_MAX || tick < tracker.foley_tick;
    if (tracker.foley_tick != UINT64_MAX && tick < tracker.foley_tick) tracker.neon_step_time = 0;
    const double dt = (first ? 1 : tick - tracker.foley_tick) * av::sim::tick_seconds;
    const bool airborne = !player.grounded;
    if (!first && airborne != tracker.neon_airborne) {
        if (airborne && !view.sliding) {
            play_ability(15, .24f, ability_variants_[15]++, oneshot_group, false, spatial,
                         Cue::jump);
            play_ability(19, .26f, ability_variants_[19]++, air_group, false, spatial, Cue::jump);
        } else if (!airborne) {
            play_ability(16, .3f, ability_variants_[16]++, oneshot_group, false, spatial,
                         Cue::land);
            mixer.fade(air_group, 100);
        }
    }
    const auto speed = std::hypot(player.velocity.x, player.velocity.z);
    if (!airborne && !view.sliding && player.crouchAmount <= .5 && speed >= .6 * 5.4) {
        tracker.neon_step_time += dt;
        if (tracker.neon_step_time >= .29) {
            tracker.neon_step_time -= .29;
            const unsigned group = view.sprinting ? 18 : 17;
            play_ability(group, view.sprinting ? .2f : .16f, ability_variants_[group]++,
                         oneshot_group, false, spatial, Cue::step);
        }
    } else {
        tracker.neon_step_time = std::max(0.0, tracker.neon_step_time - dt);
    }
    tracker.foley_tick = tick;
    tracker.neon_airborne = airborne;
}

void DrillAudio::ability_step(const av::sim::AbilityState& state, const av::sim::AbilityView& view,
                              std::span<const av::sim::AbilityEvent> events, std::uint64_t tick,
                              bool shot, bool alternate, unsigned pellets)
{
    step_abilities(local_ability_, state, view, events, tick, shot, alternate, pellets, nullptr);
}

void DrillAudio::neon_foley(const av::sim::AbilityState& state, const av::sim::AbilityView& view,
                            const av::sim::PlayerState& player, std::uint64_t tick)
{
    step_neon_foley(local_ability_, state, view, player, tick, nullptr);
}

void DrillAudio::remote_ability_step(std::uint64_t actor_id, const av::sim::AbilityState& state,
                                     const av::sim::AbilityView& view,
                                     std::span<const av::sim::AbilityEvent> events,
                                     std::uint64_t tick, const av::sim::PlayerState& player,
                                     bool shot, bool alternate, unsigned pellets, bool occluded)
{
    auto& tracker = remote_abilities_[actor_id];
    const AbilitySpatial spatial{position(player.position), occluded};
    step_abilities(tracker, state, view, events, tick, shot, alternate, pellets, &spatial);
    step_neon_foley(tracker, state, view, player, tick, &spatial);
}

void DrillAudio::listen(const av::sim::MovementPose& pose)
{
    const auto [yaw, pitch] = pose.view;
    const auto horizontal = std::cos(pitch);
    listener_ = position(pose.eye);
    mixer.listener(listener_, {float(-std::sin(yaw) * horizontal),
                   float(std::sin(pitch)), float(-std::cos(yaw) * horizontal)});
}

// Upstream app/site/next/js/OkAdunfX.js:841 @ f74986c (shot dispatch).
void DrillAudio::step(const av::sim::PlayerState& player, const av::sim::MovementPose& pose,
                      const av::sim::WeaponDefinition& definition,
                      const av::sim::WeaponState& gun, std::uint64_t shots, bool alternate,
                      std::uint32_t swaps, bool silent_movement, bool ability_weapon,
                      bool suppress_land, bool tourdeforce_initial_equip)
{
    using av::audio::Cue;
    listen(pose);
    const auto& weapon = definition.id;
    melee_form_ = gun.naru.form;
    const bool first_equip = !std::exchange(equipped_, true);
    const bool swapped = swaps != equip_count_;
    if (first_equip || swapped) {
        cancel_marshal_reload_foley();
        // Bladestorm has separate ability sounds and bypasses Bank::play(equip),
        // which ordinarily cancels the previous local action's delayed Foley.
        if (stock_equip_ || ability_weapon) mixer.cut(av::audio::VoiceGroup::action);
        if (ability_weapon) gun_inspecting_ = false;
        stock_equip_ = false;
        if (!ability_weapon) emit(Cue::equip, weapon, 1,
                                  {.equip_initial = weapon == "tourdeforce" && tourdeforce_initial_equip});
    }
    if (first_equip) {
        airborne_ = !player.grounded;
        airborne_height_ = pose.feet.y;
    }
    // Upstream weapon state publishes equipAt from equipTick, so one cue per slot switch.
    // Source: app/site/next/js/OkAdunfX.js:433 @ f74986c.
    if (swapped) {
        ++equip_cues;
        equip_count_ = swaps;
    }
    // Upstream app/site/next/js/OkAdunfX.js:33,841 @ f74986c (t1 and Jp).
    const bool airborne = !player.grounded;
    if (airborne) {
        airborne_height_ = airborne_ ? std::max(airborne_height_, pose.feet.y) : pose.feet.y;
    } else {
        const bool landed = !suppress_land && airborne_ && airborne_height_ - pose.feet.y >= 1.05;
        if (landed) {
            emit(Cue::land, weapon);
        }
        const auto speed = std::hypot(player.velocity.x, player.velocity.z);
        const auto run = definition.runSpeed;
        // Walk maxSpeed is 0.6 in the upstream movement rules.
        const auto walk = .6 * run;
        constexpr auto dt = av::sim::tick_seconds;
        if (silent_movement) {
            step_time_ = 0;
        } else if (speed >= walk && player.crouchAmount <= .5) {
            step_time_ += dt;
        } else {
            step_time_ = std::max(0.0, step_time_ - (speed < .5 * walk ? dt : 2 * dt));
        }
        if (step_time_ >= .29) {
            step_time_ -= .29;
            if (!landed && speed >= (walk + run) * .5) {
                emit(Cue::step, weapon);
            }
        }
    }
    airborne_ = airborne;
    if ((gun_inspecting_ || stock_equip_) && (gun.adsAmount > 0 || gun.zoomLevel > 0)) {
        mixer.cut(av::audio::VoiceGroup::action);
        gun_inspecting_ = false;
        stock_equip_ = false;
    }
    const auto reload = gun.reloadEndTick;
    if (!reload && (gun.adsAmount > 0 || gun.zoomLevel > 0)) cancel_marshal_reload_foley();
    if (reload && reload != reload_) {
        const auto duration = gun.reloadDurationSeconds;
        emit(Cue::reload, weapon, 1, {
            .reload_rounds = gun.reloadPerRound && duration > 0
                ? static_cast<unsigned>(std::lround(duration / av::reload::shell_interval)) : 0u,
            .reload_empty = gun.reloadEmpty,
            .reload_ms = duration > 0 ? static_cast<unsigned>(std::lround(duration * 1000)) : 0u,
        });
        // Completion clears the sim duration before audio observes it.
        // An exact S0 timeline can finish its closing Foley naturally. The legacy fixed
        // full-mag clip still needs the old short-reload cut; early cancellation always stops both.
        short_reload_ = !stock_reload_ && gun.reloadDurationSeconds > 0 &&
                        gun.reloadDurationSeconds < definition.reloadSeconds;
    } else if (!reload && reload_ && !swapped && (gun.tick < reload_ || short_reload_)) {
        mixer.cut(av::audio::VoiceGroup::action);
        cancel_marshal_reload_foley();
    }
    reload_ = reload;
    if (first_equip || swapped) {
        melee_tick_ = -1;
    }
    if ((weapon == "melee" || weapon == "knife") && !ability_weapon) {
        if (gun.melee.tick < 0 || gun.melee.tick < melee_tick_) {
            melee_tick_ = -1;
        }
        if (gun.melee.tick >= 0 && gun.melee.tick <= gun.tick && gun.melee.tick > melee_tick_) {
            melee_tick_ = gun.melee.tick;
            const double elapsed =
                static_cast<double>(gun.tick - gun.melee.tick) * av::sim::tick_seconds;
            // port: app/fan-audio.js:54-60 @91eb5be
            if (elapsed < .15) {
                const auto it = skins_.find(weapon);
                const auto skin = av::melee::form_id(it != skins_.end()
                    ? std::string_view{it->second} : std::string_view{skin_}, gun.melee.form);
                std::string clip;
                const bool started = bank_.play_melee(
                    mixer, skin, gun.melee.transform, gun.melee.inspect,
                    gun.melee.heavy, gun.melee.combo, gun.melee.form, false, &clip);
                if (!clip.empty()) {
                    ++melee_requested[clip];
                    if (started) {
                        ++melee_played[clip];
                    }
                }
            }
        }
    }
    while (shots_ < shots) {
        cancel_marshal_reload_foley();
        if (gun_inspecting_ || stock_equip_) mixer.cut(av::audio::VoiceGroup::action);
        gun_inspecting_ = false;
        stock_equip_ = false;
        if (!ability_weapon) emit(alternate ? Cue::alternate : Cue::fire, weapon, 1,
                                  {.last_shot = shots_ + 1 == shots && gun.magazine == 0});
        ++shots_;
    }
}

// melee-hits-v1: port of hit-feedback.mjs knife (8 variants, no immediate repeat, gain .4).
void DrillAudio::melee_wall()
{
    static std::mt19937 random{std::random_device{}()};
    int index = std::uniform_int_distribution(0, previous_knife_wall_ >= 0 ? 6 : 7)(random);
    if (previous_knife_wall_ >= 0 && index >= previous_knife_wall_) ++index;
    previous_knife_wall_ = index;
    if (const auto file = bank_.resolve("aim-audio/hit-feedback/knife" + std::to_string(index + 1) + ".wav")) {
        mixer.play(*file, .4f, 1, std::nullopt, av::audio::VoiceGroup::general);
    }
}

void DrillAudio::melee_inspect(av::melee::NaruForm form)
{
    const auto it = skins_.find("melee");
    const std::string_view skin = it != skins_.end() ? std::string_view{it->second} : std::string_view{skin_};
    std::string clip;
    const bool started = bank_.play_melee(mixer, skin, false, true, false, 0, form, false, &clip);
    if (!clip.empty()) {
        ++melee_requested[clip];
        if (started) ++melee_played[clip];
    }
}

// Upstream app/site/aim-audio/hit-feedback.mjs:83-101 @ f74986c (per actor).
// flash-audio-v1: app/site/next/js/OkAdunfX.js Kp (flash audio) and Pa.phoenix:
// phx-pre plays from the flying ball so it ends at the pop, phx-post plays at the pop
// (not positioned, volume .3, always). Positioned gain is min(1.5, 10 / distance).
void DrillAudio::flash_step(const av::sim::DrillRound& round)
{
    constexpr double pre_seconds = .43; // length of media/phx-pre.pvldPD3r.ogg
    const auto tick = static_cast<std::uint64_t>(round.tick());
    if (tick < flash_tick_) flash_sounds_.clear();
    flash_tick_ = tick;
    const double now = static_cast<double>(tick) * av::sim::tick_seconds;
    const auto& rules = round.flash_rules();
    if (tick < flash_tick_ || round.flashes().size() < flash_pops_) flash_pops_ = 0;
    agent_flash_step(round, now);
    for (const auto& flash : round.flash_throws()) {
        if (!flash.agent.empty() && flash.agent != "phoenix") continue;
        const auto key = std::pair{flash.id, flash.thrownAt};
        const bool fresh = !flash_sounds_.contains(key);
        auto& seen = flash_sounds_[key];
        if (fresh && now >= flash.detonateAt) seen.pre = true; // web: only scheduled before the pop
        const double start = flash.detonateAt - pre_seconds;
        if (!seen.pre && now >= start && now < flash.detonateAt) {
            seen.pre = true;
            // flash-audio-follow-v1: web $p, the ball now (clamped to the pop), then followed.
            const double t = std::clamp(now - flash.thrownAt, 0.0, rules.pop);
            const auto ball = av::sim::flash_arc_point(rules, flash.origin, flash.yaw, flash.right,
                                                       flash.scale, t);
            const auto p = position(ball);
            const float gain = std::min(1.5f, 10.f / std::max(.01f, glm::length(p - listener_)));
            if (const auto file = bank_.resolve("media/phx-pre.pvldPD3r.ogg")) {
                if (mixer.play(*file, gain, 1, p, av::audio::VoiceGroup::general, 0, false,
                               std::max(0.0, now - start)))
                    track_flash_voice(flash, true, 1);
            }
        }
        if (!seen.post && now >= flash.detonateAt) {
            seen.post = true;
            if (const auto file = bank_.resolve("media/phx-post.D1ldfGxT.ogg")) {
                mixer.play(*file, .3f, 1, std::nullopt, av::audio::VoiceGroup::general);
            }
        }
    }
    std::erase_if(flash_sounds_, [now](const auto& entry) { return entry.first.second < now - 5; });
    follow_flash_voices(round, now);
}

void DrillAudio::track_flash_voice(const av::sim::DrillFlashThrow& shot, bool orb, float volume)
{
    flash_voices_.push_back({mixer.last_voice(), shot, orb, volume});
}

// port: OkAdunfX.js Kp frame (panner follows `where`, gain Kl(distance) * volume) and $p.
void DrillAudio::follow_flash_voices(const av::sim::DrillRound& round, double now)
{
    const auto& rules = round.flash_rules();
    std::erase_if(flash_voices_, [&](const FlashVoice& v) {
        const auto& s = v.shot;
        av::sim::Vec3 at = s.boom;
        if (v.orb) {
            const double n = std::max(0.0, now - s.thrownAt);
            if (s.agent.empty() || s.agent == "phoenix")
                at = av::sim::flash_arc_point(rules, s.origin, s.yaw, s.right, s.scale, std::min(n, rules.pop));
            else
                at = av::sim::flash_agent_point(s, s.agent == "skye" ? std::min(n, s.teleAt - s.thrownAt) : n);
        }
        const auto p = position(at);
        const float gain = std::min(1.5f, 10.f / std::max(.01f, glm::length(p - listener_))) * v.volume;
        return !mixer.move_voice(v.id, p, gain);
    });
}

// agent-flash-v1: app/site/next/js/OkAdunfX.js Kp with La / Pa for Kayo, Reyna, Breach, Skye
// and Yoru. beforePop lanes start so they end at the pop (from the flash "orb" or the "boom"),
// pop lanes play on the flash event: "hit" when it counts as a blind (Z5), else "dodge".
// Reyna pops at detonateAt: hit while the player is nearsighted. Positioned gain is
// min(1.5, 10 / distance) times the lane volume. The mixer cannot move a playing voice, so a
// positioned sound stays where it starts (as the Phoenix pre sound here).
namespace {
struct FlashLane {
    const char* clip;
    double seconds; // clip length
    bool orb;       // spatial "orb" (else "boom" or none)
    bool spatial;
    int when;       // 0 always, 1 hit, 2 dodge
    float volume;
};
struct FlashLanes {
    std::string_view agent;
    std::array<FlashLane, 3> lanes;
    int count;
};
constexpr FlashLane lane_none{nullptr, 0, false, false, 0, 1};
constexpr std::array<FlashLanes, 5> flash_lanes{{
    {"kayo", {{{"media/kyo-pop.DJAcj8Rm.ogg", .908, false, true, 1, 1}, {"media/kyo-pop.DJAcj8Rm.ogg", .908, false, true, 2, 1}, lane_none}}, 2},
    {"reyna", {{{"media/rey-pre.B0Dm6k8u.ogg", .54, true, true, 0, 1}, {"media/rey-post.B3i8rquq.ogg", 3.56, false, false, 1, 1}, {"media/rey-eye.BVuQbuR5.ogg", 2.63, false, true, 2, 1}}}, 3},
    {"breach", {{{"media/brc-pre.CZdcg1u_.ogg", .61, false, true, 0, 1}, {"media/brc-post.BOn6I2PF.ogg", 2.58, false, false, 1, 1}, lane_none}}, 2},
    {"skye", {{{"media/sky-pre.BhvXmRmr.ogg", .49, true, true, 0, 1}, {"media/sky-post.ChrjcCJ6.ogg", 1.96, false, false, 1, 1}, {"media/sky-pop.BOyIyLmV.ogg", 2.4, false, true, 2, 1}}}, 3},
    {"yoru", {{{"media/yru-pre.BECko5qA.ogg", 1.45, true, true, 0, 1}, {"media/yru-post.Bgf_dYrt.ogg", 1.17, false, false, 0, .3f}, lane_none}}, 2},
}};
const FlashLanes* lanes_of(std::string_view agent)
{
    for (const auto& l : flash_lanes)
        if (l.agent == agent) return &l;
    return nullptr;
}
bool is_pre(const FlashLane& lane) { return lane.when == 0 && lane.spatial && std::string_view(lane.clip).find("-pre.") != std::string_view::npos; }
} // namespace

void DrillAudio::agent_flash_step(const av::sim::DrillRound& round, double now)
{
    constexpr double Gp = .12; // schedule look-ahead
    // reyna-eye-shot-v1: Reyna sounds share one group so a broken eye can cut them (web h():
    // 0.08 s fade).
    const auto play = [&](const FlashLane& lane, std::optional<glm::vec3> where, double offset, double delay,
                          av::audio::VoiceGroup group = av::audio::VoiceGroup::general,
                          const av::sim::DrillFlashThrow* follow = nullptr) {
        if (offset >= lane.seconds) return;
        float gain = lane.volume;
        if (where) gain = std::min(1.5f, 10.f / std::max(.01f, glm::length(*where - listener_))) * lane.volume;
        if (const auto file = bank_.resolve(lane.clip)) {
            if (mixer.play(*file, gain, 1, where, group,
                           static_cast<unsigned>(std::max(0.0, delay) * 1000), false, std::max(0.0, offset))
                && where && follow)
                track_flash_voice(*follow, lane.orb, lane.volume);
        }
    };
    for (const auto& flash : round.flash_throws()) {
        const auto* lanes = lanes_of(flash.agent);
        if (!lanes) continue;
        const auto key = std::pair{flash.id, flash.thrownAt};
        const bool fresh = !flash_sounds_.contains(key);
        auto& seen = flash_sounds_[key];
        if (fresh && (flash.fizzle || now >= flash.detonateAt)) seen.pre = true;
        if (!seen.pre) {
            for (int i = 0; i < lanes->count; ++i) {
                const auto& lane = lanes->lanes[std::size_t(i)];
                if (!is_pre(lane)) continue;
                const double g = flash.detonateAt - lane.seconds;
                if (now < g - Gp) continue;
                seen.pre = true;
                // web: the panner starts at where(now).
                av::sim::Vec3 p = flash.boom;
                if (lane.orb) {
                    const double t = std::max(0.0, now - flash.thrownAt);
                    p = av::sim::flash_agent_point(flash, flash.agent == "skye" ? std::min(t, flash.teleAt - flash.thrownAt) : t);
                }
                play(lane, position(p), now - g, g - now,
                     flash.agent == "reyna" ? av::audio::VoiceGroup::reyna_eye : av::audio::VoiceGroup::general,
                     &flash);
            }
        }
        // Reyna: the pop is decided by nearsight when the eye opens.
        if (flash.agent == "reyna" && !seen.post && now >= flash.detonateAt && flash.brokenAt < 0) {
            seen.post = true;
            const bool hit = round.nearsight();
            for (int i = 0; i < lanes->count; ++i) {
                const auto& lane = lanes->lanes[std::size_t(i)];
                if (is_pre(lane) || (lane.when == 1 && !hit) || (lane.when == 2 && hit)) continue;
                play(lane, lane.spatial ? std::optional(position(flash.boom)) : std::nullopt, now - flash.detonateAt, 0,
                     av::audio::VoiceGroup::reyna_eye, &flash);
            }
        }
        if (flash.agent == "reyna" && flash.brokenAt >= 0 && !seen.broken) {
            seen.broken = true;
            mixer.fade(av::audio::VoiceGroup::reyna_eye, 80);
        }
    }
    // popped: one pop per flash event (not Reyna, not a destroyed one).
    const auto flashes = round.flashes();
    for (; flash_pops_ < flashes.size(); ++flash_pops_) {
        const auto& f = flashes[flash_pops_];
        if (f.agent == "reyna" || f.agent == "phoenix" || f.blocked == "destroyed") continue;
        const auto* lanes = lanes_of(f.agent);
        if (!lanes) continue;
        const bool hit = av::sim::flash_counts_as_blind(round.flash_rules(), f);
        av::sim::DrillFlashThrow at{};
        at.boom = f.source; // a pop stays at the source; its gain follows the listener
        for (int i = 0; i < lanes->count; ++i) {
            const auto& lane = lanes->lanes[std::size_t(i)];
            if (is_pre(lane) || (lane.when == 1 && !hit) || (lane.when == 2 && hit)) continue;
            play(lane, lane.spatial ? std::optional(position(f.source)) : std::nullopt, 0, 0,
                 av::audio::VoiceGroup::general, &at);
        }
    }
}

void DrillAudio::skip_to(const av::sim::DrillRound& round)
{
    cancel_marshal_reload_foley();
    shots_ = round.result().shots;
    kills_ = round.result().kills;
    equip_count_ = round.equip_count();
    for (auto& [id, foley] : actor_foley_)
        for (const auto voice : foley.action_voices) mixer.stop_voice(voice);
    actor_foley_.clear();
    for (const auto& bot : round.bots())
        actor_foley_[bot.id] = {round.tick(), bot.bornTick, 0, bot.airborne, bot.reloading};
    for (const auto& bot : round.bots()) bot_shields_[bot.id] = {bot.bornTick, bot.isoShield};
}

void DrillAudio::step(const av::sim::DrillRound& round, bool alternate, bool tourdeforce_initial_equip)
{
    using av::audio::Cue;
    using av::sim::BodyShape;
    using av::sim::HitZone;
    const auto& result = round.result();
    const auto& weapon = round.weapon();
    // A host round reuses this DrillAudio, but its result counters start again at zero. Drop the
    // previous round's counts so the first shots and kills of the new round are heard.
    if (result.shots < shots_ || result.kills < kills_) {
        shots_ = 0;
        kills_ = 0;
    }
    ability_step(round.ability_state(), round.abilities(), round.ability_events(), round.tick(),
                 result.shots > shots_, alternate, static_cast<unsigned>(round.pellets().size()));
    neon_foley(round.ability_state(), round.abilities(), round.player(), round.tick());
    flash_step(round);
    // bot-shield-break-audio-v1: copycat-audio.mjs:57, iso/shield-break at the bot (+1 m) when its shield goes
    // 1 -> 0 while it lives (level .5). Covers the Kill Contract duel bot and Iso copycats.
    for (const auto& bot : round.bots()) {
        auto& seen = bot_shields_[bot.id];
        if (seen.born != bot.bornTick) seen = {bot.bornTick, bot.isoShield};
        if (seen.shield && !bot.isoShield && bot.alive) {
            const auto p = bot.position + bot.offset;
            const AbilitySpatial spatial{glm::vec3(float(p.x), float(p.y) + 1.f, float(p.z)), false};
            play_ability(35, .5f, 0, av::audio::VoiceGroup::remote_action, false, &spatial,
                         av::audio::Cue::enemy);
        }
        seen.shield = bot.isoShield;
    }
    // cancelled-moves-v1: an ability that takes the hands puts the gun or knife away in the middle of its move.
    const auto& kit = round.abilities();
    const bool taken = kit.holstered || kit.reynaHandsBusy || kit.cypherHandsBusy || kit.isoHandsBusy ||
        kit.razeHandsBusy || kit.razeLauncher || kit.hushHandsBusy;
    if (taken && !hands_taken_) mixer.cut(av::audio::VoiceGroup::action);
    hands_taken_ = taken;
    const bool neon_foley_active = round.ability_state().enabled &&
        round.ability_state().agent == av::sim::AgentId::neon &&
        round.ability_state().highGear;
    step(round.player(), round.pose(), weapon, round.weapon_state(),
         result.shots, alternate, round.equip_count(), neon_foley_active,
         round.ability_state().bladestormActive, neon_foley_active, tourdeforce_initial_equip);
    const auto bot_for = [&](auto id) {
        return std::ranges::find(round.bots(), id, &av::sim::DrillBot::id);
    };
    std::map<std::uint32_t, bool> hit_parts;
    bool grid = false;
    bool shape_hit = false;
    for (const auto& hit : round.hits()) {
        const auto bot = bot_for(hit.id);
        if (bot == round.bots().end()) {
            continue;
        }
        if (bot->body->shape == BodyShape::sphere) {
            grid = true;
        } else if (bot->body->shape != BodyShape::humanoid) {
            // OkAdunfX.js: a kill plays the kill sound instead of the hit sound.
            shape_hit = shape_hit || bot->alive;
        } else {
            hit_parts[hit.id] |= hit.zone == HitZone::head;
        }
    }
    if (grid && hit_sound_) {
        emit(Cue::grid, weapon.id);
    }
    if (shape_hit && hit_sound_) play_hit_kit();
    if (hit_sound_) {
        for (const auto [id, head] : hit_parts) {
            if (!head || bot_for(id)->alive) {
                emit(head ? Cue::head : Cue::body, weapon.id);
            }
        }
    }
    while (kills_ < result.kills) {
        ++kills_;
        if (kill_sound_) {
            emit(Cue::kill, weapon.id, static_cast<unsigned>(kills_));
        }
    }
    for (const auto& bot : round.bots()) {
        if (!bot.alive || !bot.armed || bot.body->shape != BodyShape::humanoid) continue;
        const auto source = bot.position + bot.offset;
        const std::string_view equipped = bot.body->weapon ? *bot.body->weapon : "vandal";
        auto [entry, inserted] = actor_foley_.try_emplace(bot.id);
        auto& foley = entry->second;
        if (inserted || foley.born != bot.bornTick) {
            for (const auto voice : foley.action_voices) mixer.stop_voice(voice);
            foley = {round.tick(), bot.bornTick, 0, bot.airborne, bot.reloading};
            positioned(Cue::equip, equipped, source, false, &foley.action_voices);
        }
        if (foley.airborne != bot.airborne) {
            positioned(bot.airborne ? Cue::jump : Cue::land, equipped, source);
        }
        if (bot.reloading && !foley.reloading)
            positioned(Cue::reload, equipped, source, false, &foley.action_voices);
        foley.tick = round.tick();
        foley.airborne = bot.airborne;
        foley.reloading = bot.reloading;
        foley.step_time = bot.running ? foley.step_time + av::sim::tick_seconds : 0;
        if (foley.step_time >= .29) {
            foley.step_time -= .29;
            positioned(Cue::step, equipped, source);
        }
    }
    std::erase_if(actor_foley_, [&](const auto& entry) {
        if (entry.second.tick == round.tick()) return false;
        for (const auto voice : entry.second.action_voices) mixer.stop_voice(voice);
        return true;
    });
    // bot-sounds-native-v1 (copycat-audio.mjs playCopycatSounds, aim-audio/raze-intercept.mjs): copycat
    // and COUNTER RAZE ULT bot ability sounds at the bot, enemy falloff. "x-N" picks variant N of "x".
    static std::mt19937 bot_random{std::random_device{}()};
    for (const auto& sound : round.bot_sounds()) {
        const auto& cues = av::audio::ability_cues;
        unsigned group = static_cast<unsigned>(cues.size());
        unsigned variant = 0;
        for (unsigned g = 0; g < cues.size(); ++g) {
            if (cues[g].path == sound.cue) {
                group = g;
                const int n = std::max(1, std::min<int>(sound.variants, static_cast<int>(cues[g].variants)));
                variant = static_cast<unsigned>(std::uniform_int_distribution(0, n - 1)(bot_random));
                break;
            }
        }
        if (group == cues.size()) {
            const auto dash = sound.cue.rfind('-');
            if (dash == std::string_view::npos) continue;
            const auto stem = sound.cue.substr(0, dash);
            const int n = std::atoi(std::string(sound.cue.substr(dash + 1)).c_str());
            for (unsigned g = 0; g < cues.size() && n > 0; ++g) {
                if (cues[g].path == stem && static_cast<unsigned>(n) <= cues[g].variants) {
                    group = g;
                    variant = static_cast<unsigned>(n - 1);
                    break;
                }
            }
            if (group == cues.size()) continue;
        }
        const AbilitySpatial spatial{glm::vec3(float(sound.position.x), float(sound.position.y) + 1.f,
                                               float(sound.position.z)), false};
        play_ability(group, static_cast<float>(sound.level), variant, av::audio::VoiceGroup::remote_action,
                     false, sound.spatial ? &spatial : nullptr, av::audio::Cue::enemy);
    }
    for (const auto& shot : round.enemy_shots()) {
        const auto bot = bot_for(shot.id);
        if (bot != round.bots().end()) {
            const auto& equipped = bot->body->weapon;
            const auto weapon = equipped ? std::string_view(*equipped) : "vandal";
            if (const auto foley = actor_foley_.find(bot->id); foley != actor_foley_.end()) {
                for (const auto voice : foley->second.action_voices) mixer.stop_voice(voice);
                foley->second.action_voices.clear();
            }
            enemy_fire(weapon, shot.origin, shot.direction, false, true);
        }
    }
}

}
