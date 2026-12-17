#pragma once

#include "head_capsule.hpp"

#include "av/assets/pack.hpp"

#include <glm/gtc/quaternion.hpp>

#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <span>

namespace av::agents {

[[nodiscard]] std::filesystem::path find_packs(const std::filesystem::path& root);

constexpr unsigned max_bones = 128;

struct Vertex {
    glm::vec3 position, normal;
    glm::vec2 uv;
    std::array<std::uint8_t, 4> joints;
    glm::vec4 weights;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    std::vector<glm::mat4> inverse_bind;
    assets::Texture albedo, orm, mask;
    // Skin decals use a masked texture and can face either way.
    float alpha_cutoff{};
    bool double_sided{};
    std::optional<glm::mat4> head_effect;
};

// The barrel tip of a third-person weapon in weapon bone space: the centre of the vertices at the
// end of the longest axis that lies farthest from the grip origin. Empty for a weapon without a
// barrel, such as the melee knife.
[[nodiscard]] std::optional<glm::vec3> weapon_muzzle(std::span<const Mesh> parts);

struct Joint {
    glm::vec3 translation{};
    glm::quat rotation{1, 0, 0, 0};
};

struct Pose {
    std::array<Joint, max_bones> joints{};
    float ground{};
};

class Rig {
public:
    explicit Rig(const std::filesystem::path& file);
    [[nodiscard]] Mesh mesh(const std::filesystem::path& file) const;
    [[nodiscard]] std::vector<Mesh> weapon(const std::filesystem::path& file) const;
    [[nodiscard]] std::string clip(std::string_view motion, bool armed, bool ads) const;
    [[nodiscard]] Pose pose(std::string_view clip, double seconds, float crouch) const;
    [[nodiscard]] bool has_clip(std::string_view name) const { return clips_.contains(name); }
    [[nodiscard]] double duration(std::string_view name) const
    {
        const auto found = clips_.find(name);
        return found != clips_.end() ? found->second.duration : 0.0;
    }
    // Adds a bot clip in the web's runtime format ({base:{t,q}, moving, t, q, frames, duration}).
    void add_clip(const std::string& name, const nlohmann::json& clip, float ground);
    [[nodiscard]] Pose blend(const Pose& from, Pose to, float amount) const;
    // raze-bot-anim-v1: the bind pose with the given bones' local joints replaced.
    [[nodiscard]] Pose with_joints(std::span<const unsigned> bones, std::span<const glm::vec3> t,
                                   std::span<const glm::quat> q, float ground) const;
    void matrices(const Pose& pose, std::span<glm::mat4> out) const;
    void apply_pitch(std::span<glm::mat4> joints, float pitch) const;
    void align_head(const glm::mat4& model, std::span<glm::mat4> joints,
                    std::span<const HeadCapsule> volumes) const;
    [[nodiscard]] unsigned head() const { return head_; }
    // bot-tracking-outline-v2 (__aimTrOlSplit): bit i set when bone i is the Head bone or under it.
    [[nodiscard]] std::array<std::uint32_t, 4> head_mask() const
    {
        std::array<std::uint32_t, 4> mask{};
        for (std::size_t i = 0; i < parents_.size() && i < 128; ++i) {
            for (int b = static_cast<int>(i); b >= 0 && b < static_cast<int>(parents_.size()); b = parents_[b]) {
                if (static_cast<unsigned>(b) == head_) { mask[i >> 5] |= 1u << (i & 31); break; }
            }
        }
        return mask;
    }
    [[nodiscard]] unsigned weapon_bone() const { return weapon_bone_; }
    // bot-locomotion-v1: slot -> bone (the bones clips animate, in clip order).
    [[nodiscard]] std::span<const unsigned> animated() const { return animated_; }
    [[nodiscard]] std::span<const int> parents() const { return parents_; }

private:
    struct Track {
        std::vector<unsigned> moving;
        std::vector<Joint> frames;
    };
    struct Clip {
        unsigned frames;
        double duration;
        float ground;
        const std::vector<Joint>* base;
        const Track* track;
    };

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    [[nodiscard]] Pose sample(const Clip&, double seconds) const;

    std::vector<int> parents_;
    std::vector<unsigned> animated_;
    Pose bind_;
    std::vector<glm::mat4> inverse_bind_;
    std::map<std::string, std::vector<Joint>, std::less<>> bases_;
    std::map<std::string, Track, std::less<>> tracks_;
    std::map<std::string, Clip, std::less<>> clips_;
    nlohmann::json fallback_;
    std::vector<std::byte> model_bytes_;
    unsigned head_{};
    unsigned weapon_bone_{};
    std::array<float, max_bones> head_correction_{};
    struct PitchBone {
        unsigned index{};
        float weight{};
        std::vector<unsigned> descendants;
    };
    std::vector<PitchBone> pitch_bones_;
};

// bot-locomotion-v1: VALORANT's third-person locomotion blendspaces, built by
// original/tools/build-bot-locomotion-clips.cjs into data/agents/bot-locomotion.json.
// Legs: TP_Core_Nav_LB_Blendspace_2 / TP_Core_CrouchWalk_LB_Blendspace replace the lower body.
// Upper body (v4): see upper_body(); the sway clips come from TP_Core_NavAdd_UB_Blendspace_2 /
// TP_Core_CrouchWalkAdd_UB_Blendspace (local-space additive, delta * base). Samples sit at local velocities
// (cm/s, x right, y forward); each layer mixes its nearest samples, all on one normalized phase.
struct LocomotionWeight {
    unsigned clip{};
    float weight{}, rate{1};
};

class Locomotion {
public:
    enum class Layer { legs, upper };
    [[nodiscard]] static std::optional<Locomotion> load(const std::filesystem::path& file);
    // Weights for a local velocity in cm/s and a crouch amount (0 standing, 1 crouched).
    [[nodiscard]] std::vector<LocomotionWeight> weights(Layer layer, glm::vec2 local, float crouch) const;
    // Normalized cycles per second of a mix.
    [[nodiscard]] double cycle_rate(Layer layer, std::span<const LocomotionWeight> weights) const;
    // Legs: replaces the lower-body joints; upper: adds the sway. Faded in by amount.
    void apply(Layer layer, Pose& pose, std::span<const unsigned> animated,
               std::span<const LocomotionWeight> weights, double phase, float amount) const;
    // bot-locomotion-v4: VALORANT's moving upper body (TP_Core_AnimGraph_v2, Navigation > Movement): the
    // weapon's still UB pose held in component space from Spine1 up, the NavAdd sway on MasterWeaponAim
    // only, and both hands pulled onto the gun's hand targets by two-bone IK. Faded in by amount.
    [[nodiscard]] bool has_upper_body() const { return ub_.loaded; }
    void upper_body(Pose& pose, std::span<const int> parents, std::span<const unsigned> animated,
                    std::span<const LocomotionWeight> sway, double phase, float crouch, float amount,
                    bool hand_ik = true) const;
    [[nodiscard]] std::size_t clip_count(Layer layer) const { return part(layer).clips.size(); }

    // bot-blend-in-v6: VALORANT's blend timings, exported by the builder.
    // Blendspace input smoothing per axis (UE FFIRFilterTimeBased; type 0 linear, 1 average, 2 cubic) and the
    // per-sample weight speed (TargetWeightInterpolationSpeedPerSec, 0 = instant).
    struct Smoothing {
        std::array<float, 2> time{};
        std::array<int, 2> type{};
        float weight_speed{};
    };
    // TP_Core_AnimGraph_v2 Navigation: Idle -> Movement and Movement -> Idle crossfades (HermiteCubic).
    struct Blend {
        float enter{.2f}, exit{.075f};
        bool reset_on_enter{true};
    };
    [[nodiscard]] const Blend& blend() const { return blend_; }
    [[nodiscard]] const Smoothing& smoothing(Layer layer, bool crouched) const
    {
        return crouched ? part(layer).crouch_smooth : part(layer).stand_smooth;
    }
    // Normalized weights of one blendspace (stand or crouch) for a local velocity in cm/s.
    [[nodiscard]] std::vector<LocomotionWeight> set_weights(Layer layer, bool crouched, glm::vec2 local) const;

private:
    struct Clip {
        unsigned frames{}; // 0: no motion (an empty additive)
        double length{};
        std::vector<Joint> keys; // frame-major, slots.size() per frame
    };
    struct Sample {
        unsigned clip{};
        float angle{}, rate{1};
    };
    struct Ring {
        float radius{};
        std::vector<Sample> samples; // sorted by angle
    };
    using Set = std::vector<Ring>; // sorted by radius
    struct Part {
        bool additive{};
        std::vector<unsigned> slots;
        std::vector<Clip> clips;
        Set stand, crouch;
        Smoothing stand_smooth, crouch_smooth;
    };
    [[nodiscard]] const Part& part(Layer layer) const { return layer == Layer::legs ? legs_ : upper_; }
    static void add(const Set& set, glm::vec2 local, float scale, std::vector<LocomotionWeight>& out);
    // The weighted mix of a part's clips at a phase, per slot; false when nothing is weighted.
    bool mix(const Part& p, std::span<const LocomotionWeight> weights, double phase,
             std::vector<glm::vec3>& t, std::vector<glm::quat>& q) const;

    struct UpperBody {
        bool loaded{};
        std::vector<Joint> stand, crouch; // still weapon poses, one joint per rig slot
        unsigned spine1{}, aim{}, weapon{};
        struct Arm { unsigned shoulder{}, elbow{}, hand{}, target{}, pole{}; } right, left;
    };
    Part legs_, upper_;
    UpperBody ub_;
    Blend blend_;
};

// bot-blend-in-v6: UE's blendspace input filter (FFIRFilterTimeBased): a time-windowed weighted average of the
// recent inputs, weight 1 (average), age step (linear) or step^3 (cubic), step = 1 - age / time.
class BlendFilter {
public:
    glm::vec2 update(double now, glm::vec2 raw, const Locomotion::Smoothing& smoothing);
    void reset() { samples_.clear(); }

private:
    std::vector<std::pair<double, glm::vec2>> samples_;
};

// bot-blend-in-v6: UE's TargetWeightInterpolationSpeedPerSec: each sample's weight moves toward its target by at
// most speed * dt (new samples start at 0), then the weights are normalized.
class SampleWeights {
public:
    std::span<const LocomotionWeight> update(std::span<const LocomotionWeight> target, float speed, double dt);
    void reset() { current_.clear(); }

private:
    std::vector<LocomotionWeight> current_;
};

struct GaitState {
    glm::vec3 position{};
    glm::vec2 velocity{}; // bot-locomotion-v1: last ground velocity (m/s, world x/z)
    std::uint64_t born{};
    double at{-1}, clock{}, rate{1}, land_until{-1};
    float last_vertical_velocity{};
    std::string_view move_direction{"forward"};
    bool moving{}, running{}, was_grounded{true};
};

// In actor space, +Z is forward and -X is right.
[[nodiscard]] glm::mat4 stage(glm::vec3 position, float yaw, float scale, float ground, float roll = 0);
[[nodiscard]] std::string_view motion(std::string_view base, bool moving, bool running,
                                      std::string_view direction);
[[nodiscard]] std::string_view direction(glm::vec2 velocity, float yaw, std::string_view prior);
[[nodiscard]] std::string advance_gait(GaitState& state, glm::vec3 position,
    glm::vec3 velocity, bool has_velocity, bool grounded, float yaw, float crouch,
    std::string_view base_motion, std::string_view weapon, bool ads,
    bool snapshot_gait, std::uint64_t born, unsigned actor_id, double seconds,
    const Rig& rig);
[[nodiscard]] std::string_view resolve_weapon_pack(
    const std::set<std::string, std::less<>>& available,
    std::string_view weapon, std::string_view stock_weapon = {});
// A remote player's equipped skin is used only when its own 3P pack is present and matches
// the slot's base weapon. Otherwise the stock weapon is used without logging.
[[nodiscard]] std::string_view resolve_skin_pack(
    const std::set<std::string, std::less<>>& available,
    std::string_view skin, std::string_view weapon, std::string_view stock_weapon = {});

}
