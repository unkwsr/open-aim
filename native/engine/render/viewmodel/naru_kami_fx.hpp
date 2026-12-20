#pragma once

#include "av/assets/pack.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace av {

struct NaruKamiFrame {
    glm::mat4 projection{1};
    glm::mat4 mount{1};
    glm::mat4 gun_mount{1};
    std::span<const std::string> gun_bones;
    std::span<const glm::mat4> gun_world;
    std::span<const std::string> arms_bones;
    std::span<const glm::mat4> arms_world;
    float seconds{};
    float equip_seconds{-1.f};
    float inspect_seconds{-1.f};
    float fire_seconds{-1.f};
    std::int64_t fire_tick{-1};
    bool visual_kunai{};
    bool melee_kunai{};
    bool melee_transform{};
    bool melee_from_kunai{};
    bool visible{true};
};

struct NaruKamiPartState {
    std::string set;
    std::string system;
    std::string emitter;
    std::string mesh;
    float opacity{};
    float uv_offset_y{};
    bool water{};
};

struct NaruKamiSnapshot {
    float water_reveal{1.f};
    std::string active_idle_set;
    std::string active_inspect_set;
    bool sweep_active{};
    std::size_t sweep_samples{};
    std::vector<NaruKamiPartState> parts;
};

// Kuronami Naru-Kami idle, swipe, inspect and transform VFX.
// port: app/site/aim-viewmodel/naru-kami-fx.mjs:1-260 @91eb5be
class NaruKamiFx {
public:
    NaruKamiFx(ID3D11Device* device, const assets::Pack& pack,
               std::string_view stem, std::string_view skin_id);
    ~NaruKamiFx();
    NaruKamiFx(const NaruKamiFx&) = delete;
    NaruKamiFx& operator=(const NaruKamiFx&) = delete;

    void evaluate(const NaruKamiFrame& frame);
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              const NaruKamiFrame& frame);

    [[nodiscard]] const NaruKamiSnapshot& last_snapshot() const noexcept { return snapshot_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    NaruKamiSnapshot snapshot_;
};

}
