#pragma once

// raze-bot-anim-v1 (port: app/site/local/raze-intercept/anim.mjs): the COUNTER RAZE ULT bot's body
// in VALORANT's own third-person Raze clips, layered like the game's montage slots (LowerBody run /
// jump, UpperBody throw / equip / launcher, FullBody jump fire). The same pose drives the drawn body
// and the hitboxes (web pose-sampler.mjs), so they always agree.

#include "av/sim/collision.hpp"

#include <glm/gtc/quaternion.hpp>

#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

// One tick's layered state (web actor.razeAnim {l, u, f, p}).
struct RazeAnim {
    struct Layer {
        std::string clip;
        double time = 0;
        double weight = 0;
    };
    std::vector<Layer> lower;           // l: lower body mix
    Layer from{"u.rest"}, to{"u.rest"}; // u: upper body from -> to
    double upperWeight = 0;             // u[2]: weight of `to`
    bool fullFire = false;              // f: FullBody jump fire
    double fireTime = 0, fireWeight = 0;
    double pitch = 0;                   // p: aim pitch (rad, up +)
};

class RazeClips {
public:
    static constexpr std::size_t slots = 88;

    // Looks for app/site/local/raze-intercept/anim-clips.mjs (AIMVAL_UPSTREAM, then an original/
    // folder beside any parent of `near`). Null when it is not there.
    [[nodiscard]] static std::shared_ptr<const RazeClips> find(const std::filesystem::path& near);
    [[nodiscard]] static std::shared_ptr<const RazeClips> parse(std::string_view text);

    [[nodiscard]] double duration(std::string_view clip) const;
    // The 88 animated slots' local joints (rig units, like the rig bases), clip times shifted by dt.
    void local_pose(const RazeAnim& state, double dt, std::span<Vec3> t,
                    std::span<glm::dquat> q) const;
    // Skeleton bone of each slot (anim-clips.mjs SLOT_BONE).
    [[nodiscard]] std::span<const int> slot_bones() const { return slotBone_; }

private:
    struct Clip {
        char layer = 'F';
        bool loop = false;
        unsigned frames = 1;
        double duration = 0;
        std::vector<std::uint16_t> moving;
        std::vector<Vec3> t, bt;
        std::vector<glm::dquat> q, bq;
    };
    const Clip* clip(std::string_view key) const;
    std::span<const int> layer_slots(const Clip& c) const;
    void sample(const Clip& c, double time, std::span<Vec3> T, std::span<glm::dquat> Q) const;

    std::vector<int> lb_, ub_, all_, slotBone_;
    std::vector<Vec3> bindT_;
    std::vector<glm::dquat> bindQ_;
    std::map<std::string, Clip, std::less<>> clips_;
};

} // namespace av::sim
