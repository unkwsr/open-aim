#pragma once

#include "av/sim/hitscan.hpp"
#include "av/sim/raze_anim.hpp"
#include "av/sim/scene_doc.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

class DrillBodies {
public:
    [[nodiscard]] static DrillBodies load(const std::filesystem::path& file);

    // Position is the centre of a sphere or the feet of a humanoid.
    struct Pose {
        Vec3 position{};
        double yaw = 0;
        double scale = 1;
        double crouch = 0;
        double pitch = 0;
        double walkTime = 0;
        bool moving = false;
        bool running = false;
        Vec3 velocity{};
        bool hasVelocity = false;
        std::string_view moveDir = "forward";
        int airPhase = 0;
        double airTime = 0;
        // copycat-hitbox-v1: copycat movement state (DrillBot ccMs/ccMst). The web's
        // aimWalkDescriptor plays the same copycat clip for the hitboxes as for the body.
        int ccMs = 0;
        double ccMst = 0;
        // raze-bot-anim-v1: COUNTER RAZE ULT bot's layered Raze clips (null = the usual clips).
        std::shared_ptr<const RazeAnim> raze;
    };

    static constexpr std::size_t shapeCount = 22;
    // The skull shapes sit on the Head bone. The Neck shape is also a head zone but is not part
    // of the skull, so the rendered head aligns to the skull only.
    [[nodiscard]] bool is_skull(std::size_t shape) const { return skull_[shape]; }
    using Shapes = std::array<HitShape, shapeCount>;

    [[nodiscard]] std::span<const HitShape> place(const ActorBody& body, const Pose& pose,
                                                  Shapes& output) const;

private:
    struct Joint {
        Vec3 translation{};
        glm::dquat orientation{1, 0, 0, 0};
    };
    struct Track {
        bool loopSeam = false;
        std::vector<std::uint16_t> moving;
        std::vector<Joint> frames;
    };
    struct Clip {
        unsigned frames = 1;
        double duration = 0;
        double ground = 0;
        const std::vector<Joint>* base = nullptr;
        const Track* track = nullptr;
    };
    struct Attachment {
        std::uint16_t bone = 0;
        glm::dmat4 frame{1.0};
    };
    struct PitchBone {
        std::uint16_t bone = 0;
        double weight = 0;
    };

    Shapes shapes_{};
    std::array<Attachment, shapeCount> attachments_{};
    std::array<bool, shapeCount> skull_{};
    std::vector<int> parents_;
    std::vector<std::uint16_t> animated_;
    std::vector<Joint> bind_;
    std::map<std::string, std::vector<Joint>, std::less<>> bases_;
    std::map<std::string, Track, std::less<>> tracks_;
    std::map<std::string, Clip, std::less<>> clips_;
    std::vector<PitchBone> pitchBones_;
    double sphereRadius_ = 0;
    // copycat-hitbox-v1: clip lengths of app/site/local/copycat-anims/body-clips.mjs.
    std::map<std::string, double, std::less<>> ccLength_;
    void load_copycat_clips(const std::filesystem::path& rules);
    std::shared_ptr<const RazeClips> raze_;

public:
    // raze-bot-anim-v1: anim-clips.mjs for the Raze bot (null when the web files are not there).
    [[nodiscard]] const RazeClips* raze_clips() const { return raze_.get(); }

private:
    [[nodiscard]] std::string copycat_motion(const Pose& pose, std::string_view suffix,
                                             double& seconds) const;
};

}
