#pragma once

#include "head_capsule.hpp"

#include "av/assets/pack.hpp"

#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <glm/vec2.hpp>

namespace av::agents {

[[nodiscard]] std::filesystem::path find_packs(const std::filesystem::path& root);

constexpr unsigned max_bones = 256;
using HeadMask = std::array<std::uint32_t, max_bones / 32>;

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
    assets::Texture albedo, orm, mask, normal;
    unsigned blended_indices{};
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
    template<class Pack> Mesh mesh_impl(Pack& pack) const;
public:
    explicit Rig(const std::filesystem::path& file);
    explicit Rig(const assets::Pack& pack);
    [[nodiscard]] Mesh mesh(const assets::Pack& pack) const;
    [[nodiscard]] Mesh mesh(assets::Pack&& pack) const;
    void map_from(const Rig& shared);
    [[nodiscard]] bool same_skeleton(const Rig& other) const
    {
        return names_ == other.names_ && parents_ == other.parents_;
    }
    [[nodiscard]] Pose remap(const Pose& shared, bool weapon_pose = false) const;
    enum class Layer { full, upper, lower, locomotion, face, reaction, weapon_fire };
    void face(Pose& pose, std::string_view action, double time, bool loop) const;
    void overlay(Pose& pose, std::string_view name, double time, Layer layer, bool loop = false) const;
    // ActorX stores absolute transforms, even for an authored UE local-space additive.
    void local_additive(Pose& pose, std::string_view clip, std::string_view reference,
                        double time, Layer layer, float weight) const;
    // Samples the authored absolute ActorX navigation pose, on the shared stride clock.
    void melee_navigation(Pose& pose, std::string_view clip, double phase) const;
    // Resolve the same authored grip for the base pose and navigation layer, even
    // when the export calls its static stance `idle` rather than `Idle`.
    [[nodiscard]] std::string melee_body_clip(std::string_view style, std::string_view suffix) const;
    [[nodiscard]] double melee_action_span(std::string_view suffix, std::string_view clip) const;
    [[nodiscard]] std::string melee_navigation_clip(std::string_view style, std::string_view suffix,
                                                    bool crouched) const;
    [[nodiscard]] bool upper_joint(unsigned i) const { return i < equipment_start_ && accepts(Layer::upper, i); }
    [[nodiscard]] Mesh mesh(const std::filesystem::path& file) const;
    [[nodiscard]] std::vector<std::uint16_t> self_body_indices(const Mesh&, bool waist_profile = false) const;
    [[nodiscard]] std::vector<Mesh> weapon(const std::filesystem::path& file) const;
    [[nodiscard]] std::vector<Mesh> weapon(const assets::Pack& pack, const std::string& stem) const;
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
    // Optional authored local scales apply to visual equipment only, never actor poses.
    void equipment_matrices(const Pose& pose, std::span<glm::mat4> out,
                            std::string_view clip, double phase, float weight = 1.f) const;
    void plant_feet(std::span<glm::mat4> joints, float yaw_lag) const;
    void apply_pitch(std::span<glm::mat4> joints, float pitch) const;
    void align_head(const glm::mat4& model, std::span<glm::mat4> joints,
                    std::span<const HeadCapsule> volumes) const;
    [[nodiscard]] unsigned head() const { return head_; }
    // bot-tracking-outline-v2 (__aimTrOlSplit): bit i set when bone i is the Head bone or under it.
    [[nodiscard]] HeadMask head_mask() const
    {
        HeadMask mask{};
        for (std::size_t i = 0; i < parents_.size(); ++i) {
            for (int b = static_cast<int>(i); b >= 0 && b < static_cast<int>(parents_.size()); b = parents_[b]) {
                if (static_cast<unsigned>(b) == head_) { mask[i >> 5] |= 1u << (i & 31); break; }
            }
        }
        return mask;
    }
    [[nodiscard]] unsigned weapon_bone() const { return weapon_bone_; }
    [[nodiscard]] bool equipment_for(const Rig& body, std::string_view id) const;
    [[nodiscard]] std::string_view equipment_id() const { return equipment_id_; }
    [[nodiscard]] unsigned equipment_start() const { return equipment_start_; }
    [[nodiscard]] int muzzle() const { return muzzle_; }
    [[nodiscard]] double reload_time() const { return reload_time_; }
    [[nodiscard]] int hidden_magazine(double phase) const
    {
        return phase >= magazine_window_[0] && phase < magazine_window_[1] ? magazine_ : -1;
    }
    [[nodiscard]] Pose rest() const { return bind_; }
    // bot-locomotion-v1: slot -> bone (the bones clips animate, in clip order).
    [[nodiscard]] std::span<const unsigned> animated() const { return animated_; }
    [[nodiscard]] std::span<const int> parents() const { return parents_; }
    [[nodiscard]] std::span<const std::string> names() const { return names_; }

private:
    struct Track {
        std::vector<unsigned> moving;
        std::vector<Joint> frames;
        std::vector<glm::vec3> scales{};
    };
    struct Clip {
        unsigned frames;
        double duration;
        float ground;
        const std::vector<Joint>* base;
        const Track* track;
    };

    [[nodiscard]] bool accepts(Layer layer, unsigned bone) const;
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    [[nodiscard]] Pose sample(const Clip&, double seconds) const;

    std::vector<int> parents_;
    std::vector<std::string> names_;
    std::vector<std::pair<unsigned, unsigned>> shared_bones_;
    std::vector<std::pair<unsigned, Joint>> corrections_;
    std::vector<unsigned> animated_;
    Pose bind_;
    std::vector<glm::mat4> inverse_bind_;
    std::map<std::string, std::vector<Joint>, std::less<>> bases_;
    std::map<std::string, Track, std::less<>> tracks_;
    std::map<std::string, Clip, std::less<>> clips_;
    std::map<std::string, std::string, std::less<>> faces_;
    nlohmann::json fallback_;
    std::vector<std::byte> model_bytes_;
    std::array<bool, max_bones> lower_body_{};
    unsigned head_{};
    unsigned weapon_bone_{};
    std::string equipment_id_;
    std::string fire_mode_;
    unsigned equipment_start_{};
    int muzzle_{-1};
    double reload_time_{};
    int magazine_{-1};
    std::array<double, 2> magazine_window_{};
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

// Compact per-frame root-space feature vector for lightweight Motion / Pose Matching.
struct MotionFeature {
    glm::vec2 foot_l{};      // Left foot XY (actor horizontal plane, cm)
    glm::vec2 foot_r{};      // Right foot XY (actor horizontal plane, cm)
    glm::vec2 foot_l_vel{};  // Left foot velocity (cm/s)
    glm::vec2 foot_r_vel{};  // Right foot velocity (cm/s)
    glm::vec2 pelvis_vel{};  // Root / pelvis horizontal velocity (cm/s)
    glm::vec2 traj_02{};     // Predicted displacement +0.2 s (cm, actor local)
    glm::vec2 traj_04{};     // Predicted displacement +0.4 s (cm, actor local)
    float crouch{};          // 0 = stand, 1 = crouch
    unsigned clip{};
    float phase{};           // [0, 1)
};

class Locomotion {
public:
    enum class Layer { legs, upper };
    [[nodiscard]] static std::optional<Locomotion> load(const std::filesystem::path& file);
    [[nodiscard]] static Locomotion from_json(const nlohmann::json& doc);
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
    [[nodiscard]] std::vector<MotionFeature> build_motion_features(const Rig& rig) const;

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
    void set_weights(Layer layer, bool crouched, glm::vec2 local, std::vector<LocomotionWeight>& out) const;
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
             std::array<glm::vec3, max_bones>& t, std::array<glm::quat, max_bones>& q) const;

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
    std::vector<LocomotionWeight> current_, scratch_;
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
