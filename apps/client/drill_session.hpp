#pragma once

#include "client.hpp"
#include "drill_audio.hpp"
#include "av/input/raw_input.hpp"
#include "av/sim/drill_history.hpp"
#include "crosshair.hpp"
#include "viewmodel/procedural.hpp"

namespace aimval {

struct DrillSkin {
    std::filesystem::path pack;
    std::string id;
};

[[nodiscard]] DrillSkin select_drill_skin(const std::filesystem::path& root,
    const std::wstring& weapon, const std::wstring& selected);

struct DrillTracer {
    av::sim::Vec3 start, end;
    double seconds;
};

struct DrillDecal {
    av::sim::WallImpact impact;
    double seconds;
};

class DrillShotEffects {
public:
    static constexpr double tracer_lifetime = .10;
    static constexpr double impact_flash_lifetime = .075;
    static constexpr std::size_t max_decals = 64;

    void expire(double seconds);
    void add(std::span<const av::sim::PelletResult>, av::sim::ViewAngles, double seconds);
    [[nodiscard]] std::span<const DrillTracer> tracers() const { return tracers_; }
    [[nodiscard]] std::span<const DrillDecal> decals() const { return decals_; }

private:
    std::vector<DrillTracer> tracers_;
    std::vector<DrillDecal> decals_;
};

class DrillSession {
public:
    DrillSession(const std::filesystem::path& root, const Drill& drill, int rank);

    void apply_input(const av::InputSample&, const PlayerSettings&, const Settings&);
    void advance(double elapsed, DrillAudio* audio);
    void resume();
    [[nodiscard]] double alpha() const;
    [[nodiscard]] av::MapCamera camera(double fov) const;
    [[nodiscard]] av::MapCamera camera(double fov, double alpha) const;
    [[nodiscard]] av::ViewmodelInput weapon_view() const;
    [[nodiscard]] av::ViewmodelInput weapon_view(double alpha) const;
    [[nodiscard]] av::CrosshairInput crosshair(unsigned height) const;
    [[nodiscard]] bool fired() const { return result().shots != previous_shots_; }
    [[nodiscard]] bool hit_feedback() const { return hit_feedback_ > 0; }
    [[nodiscard]] const av::sim::DrillResult& result() const { return round_.result(); }
    [[nodiscard]] const av::sim::WeaponDefinition& weapon() const { return round_.weapon(); }
    [[nodiscard]] const av::sim::DrillBodies& bodies() const { return bodies_; }
    [[nodiscard]] std::span<const av::sim::DrillBot> bots() const { return round_.bots(); }
    [[nodiscard]] std::span<const av::sim::DrillFlashThrow> flash_throws() const
    {
        return round_.flash_throws();
    }
    [[nodiscard]] const av::sim::DrillBlind& blind() const { return round_.blind(); }
    [[nodiscard]] const av::sim::FlashRules& flash_rules() const { return round_.flash_rules(); }
    [[nodiscard]] std::span<const av::sim::Triangle> blocks() const { return blocks_; }
    [[nodiscard]] const DrillShotEffects& shot_effects() const { return shot_effects_; }
    [[nodiscard]] av::InputSample scripted_input(const PlayerSettings&, const Settings&);
    [[nodiscard]] bool script_seeing_target() const { return script_target_since_.has_value(); }

private:
    std::filesystem::path rules_;
    av::sim::DrillFile drill_;
    av::sim::DrillBodies bodies_;
    av::sim::MovementRules movement_;
    av::sim::WeaponRules weapons_;
    std::filesystem::path collision_path_;
    std::vector<av::sim::Triangle> blocks_, projectile_blocks_;
    av::sim::CollisionWorld collision_;
    av::sim::ProjectileWorld projectiles_, ground_;
    av::sim::DrillRound round_;
    DrillShotEffects shot_effects_;
    av::ViewAngles view_;
    av::sim::DrillInput intent_;
    std::bitset<257> held_;
    double tick_budget_{}, hit_feedback_{}, previous_time_{};
    av::sim::PlayerState previous_;
    av::sim::WeaponState previous_weapon_;
    av::vm::AimLagSpring aim_spring_;
    av::vm::LandingCameraShake land_shake_;
    std::optional<double> last_spring_yaw_, last_spring_pitch_;
    bool jump_{}, reload_{}, alternate_{}, click_{}, release_fire_{}, ads_held_{};
    std::uint64_t previous_shots_{};
    bool script_fire_{}, script_walk_{};
    std::optional<double> script_target_since_;
};

DrillResult save_drill_result(const Drill&, const av::sim::DrillResult&,
                              const std::filesystem::path& history_dir);

}
