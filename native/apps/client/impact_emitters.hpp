// Upstream app/site/next/js/OkAdunfX.js valHeadshotRenderer, openVaim 1.5.0.
#pragma once

#include "av/render/static_map.hpp"
#include "av/sim/collision.hpp"
#include "av/sim/hitscan.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace aimval {

using Vec3 = av::sim::Vec3;

inline constexpr double impact_tick_rate = 128.0;

[[nodiscard]] inline constexpr double seconds_to_impact_tick(double seconds) noexcept
{
    return seconds * impact_tick_rate;
}

// Where the parts of a hit actor are this frame. Blood spawned on a part follows its origin and
// turns with the actor's yaw for its whole lifetime.
struct BloodAnchorPose {
    std::uint32_t actor{};
    double yaw{};
    std::array<Vec3, 3> zone{}; // Mean centre of the head, body and legs shapes (HitZone order).
};

[[nodiscard]] BloodAnchorPose blood_anchor_pose(std::uint32_t actor, double yaw,
                                                std::span<const av::sim::HitShape> shapes);

// Zero means the blood is not attached to anything.
[[nodiscard]] inline std::uint64_t blood_anchor_key(std::uint32_t actor, av::sim::HitZone zone) noexcept
{
    return actor ? (std::uint64_t(actor) << 2 | std::uint64_t(zone)) + 1 : 0;
}

struct EmitterCurve {
    bool present = false;
    bool has_c = false;
    bool has_r = false;
    bool has_k = false;
    bool has_k_hi = false;
    std::vector<float> c;
    std::vector<float> r_lo;
    std::vector<float> r_hi;
    std::vector<std::vector<float>> k;
    std::vector<std::vector<float>> k_hi;
};

[[nodiscard]] EmitterCurve parse_emitter_curve(const nlohmann::json& j);
[[nodiscard]] std::optional<std::vector<float>> pick(const EmitterCurve& v, double r);
[[nodiscard]] const std::vector<float>* curve(
    const EmitterCurve& v, double t, double r, std::vector<float>& out);

struct EmitterVertex {
    float c[3];
    float ax[3];
    float ay[3];
    float p[4];
    float g[4];
    float k[4];
    float t[4];
    float x[2];
};

class ImpactEmitters {
public:
    static constexpr std::size_t MAXP = 160;
    static constexpr int NT = 8;

    explicit ImpactEmitters(const nlohmann::json& data, unsigned seed = 0);

    bool spawn(Vec3 point, double tick, std::optional<Vec3> dir, Vec3 camera,
               std::uint64_t anchor = 0);
    // Moves the live particles of an anchor with their actor: translates from one origin to the
    // next and turns them about the new origin by the yaw change.
    void follow(std::uint64_t anchor, Vec3 from, Vec3 to, double yaw_change);
    void update(double tick, const av::MapCamera& camera);

    [[nodiscard]] const std::vector<EmitterVertex>& vertices() const;
    [[nodiscard]] const std::vector<std::string>& textures() const;
    [[nodiscard]] std::size_t live() const;
    void clear();

private:
    enum class FlipMode {
        none,
        random_u,
        random_uv_independent,
    };

    enum class AlignMode {
        rectangle,
        square,
        velocity,
    };

    enum class SubInterp {
        linear,
        random,
        linear_blend,
    };

    struct EmitterSphere {
        bool surface = false;
        double r = 0.0;
        bool vel = false;
        double vel_scale = 0.0;
    };

    struct EmitterDef {
        int tex = 0;
        int count = 1;
        EmitterCurve life;
        EmitterCurve loc;
        EmitterCurve vel;
        EmitterCurve accel;
        EmitterCurve size;
        EmitterCurve rot;
        EmitterCurve size_life;
        EmitterCurve color;
        EmitterCurve alpha;
        EmitterCurve sub_index;
        std::array<float, 2> sub{1.0f, 1.0f};
        std::array<float, 2> pivot{0.0f, 0.0f};
        std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
        FlipMode flip = FlipMode::none;
        AlignMode align = AlignMode::rectangle;
        SubInterp sub_interp = SubInterp::linear;
        float mode = 0.0f;
        double drag = 0.0;
        double cam_off = 0.0;
        std::optional<EmitterSphere> sphere;
    };

    struct Particle {
        std::size_t emitter = 0;
        double t0 = 0.0;
        double life = 0.3;
        std::vector<float> size;
        double r_col = 0.0;
        double r_size = 0.0;
        double rot = 0.0;
        int frame0 = 0;
        double scale = 1.0;
        float fx = 1.0f;
        float fy = 1.0f;
        Vec3 pos{0.0, 0.0, 0.0};
        Vec3 vel{0.0, 0.0, 0.0};
        Vec3 acc{0.0, 0.0, 0.0};
        float mode = 0.0f;
        std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
        std::uint64_t anchor = 0;
    };

    double rnd();

    std::mt19937 rng_;
    std::uniform_real_distribution<double> dist_{0.0, 1.0};

    std::array<std::array<double, 2>, 2> scale_dist_{{{0.0, 1.0}, {10000.0, 1.0}}};
    double size_scale_ = 1.0;
    double speed_ = 1.0;
    std::vector<std::string> textures_;
    std::vector<EmitterDef> emitters_;

    std::vector<Particle> live_;
    std::vector<Particle> spare_;
    std::vector<EmitterVertex> vertices_;
    std::optional<double> last_tick_;
    std::uint64_t spawn_anchor_ = 0;

    // Scratch vectors matching upstream F, R, U, tmp, D and curve outputs.
    Vec3 F_{0.0, 0.0, 0.0};
    Vec3 R_{0.0, 0.0, 0.0};
    Vec3 U_{0.0, 0.0, 0.0};
    Vec3 tmp_{0.0, 0.0, 0.0};
    Vec3 D_{0.0, 0.0, 0.0};
    std::vector<float> cs_;
    std::vector<float> cc_;
    std::vector<float> ca_;
    std::vector<float> ci_;
};

} // namespace aimval
