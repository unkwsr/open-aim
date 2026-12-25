#pragma once

// 1:1 port of web ADS reflex sight + holographic reticle (DXHU7cEs.js, device-runtime.mjs,
// glow-runtime.mjs, gaia-runtime.mjs, prime-runtime.mjs, rogue-runtime.mjs, evori-runtime.mjs,
// oni-runtime.mjs, champions-runtime.mjs, kuronami-runtime.mjs, primordium-runtime.mjs).

#include "av/render/static_map.hpp"

#include <d3d11.h>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <filesystem>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace av {

class ReflexSight {
public:
    ReflexSight(ID3D11Device* device, const std::filesystem::path& root,
                std::string_view id, std::string_view weapon_stem,
                const std::filesystem::path& housing = {});
    ~ReflexSight();
    ReflexSight(const ReflexSight&) = delete;
    ReflexSight& operator=(const ReflexSight&) = delete;

    [[nodiscard]] bool ready() const;
    [[nodiscard]] bool has_scope_target() const;
    [[nodiscard]] bool has_folder_overlay() const;
    void calibrate_folder_overlay(const glm::mat4& aligned_target);
    [[nodiscard]] float open_sample_time() const;
    [[nodiscard]] std::string_view socket_bone() const;

    // reflex-housing-lit-v1: the housing body (device-runtime.mjs createReflex: a standard material
    // wrapped like the gun's) is drawn by the viewmodel with its own lit shader. Layout matches the
    // device vertex buffer; `bone` indexes housing_palette.
    struct HousingVertex {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
        std::uint32_t bone;
    };
    struct HousingGroup {
        std::uint32_t start{};
        std::uint32_t count{};
        ID3D11ShaderResourceView* color{};
        ID3D11ShaderResourceView* normal{};  // null: no normal map
        ID3D11ShaderResourceView* orm{};     // white when the material has no ORM
        ID3D11ShaderResourceView* emissive{}; // null: no emission
        float roughness{};
        float metalness{};
        float env_intensity{1.f};
        glm::vec3 emissive_color{0.f};
    };
    [[nodiscard]] bool housing_visible() const;
    [[nodiscard]] std::span<const HousingVertex> housing_vertices() const;
    [[nodiscard]] ID3D11Buffer* housing_indices() const;
    [[nodiscard]] const std::vector<HousingGroup>& housing_body_groups() const;
    // Fills out[i] = socket_world * mount * bone world * inverse bind; returns the bone count.
    std::size_t housing_palette(const glm::mat4& socket_world, std::span<glm::mat4> out) const;

    // Updates the folding reflex rig animation and reticle fade/clock for the current ADS state.
    void pose(bool open, float open_at, float close_at, float time, bool enabled = true);

    // ScopeTarget position in the socket bone's local (centimeter) space, including mount offset.
    [[nodiscard]] glm::vec3 scope_target_in_socket() const;
    // ScopeTarget transform in the socket bone's local (centimeter) space, including mount offset.
    [[nodiscard]] glm::mat4 scope_target_matrix_in_socket() const;

    // Whether draw() can put anything on the frame.
    [[nodiscard]] bool draws(bool body_drawn_by_caller) const;
    // Draws the reflex housing (when visible for this skin/weapon) and holographic reticle/rays.
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const glm::mat4& projection, const glm::mat4& socket_world,
              const ViewmodelLighting& lighting, float time, bool left_handed,
              bool body_drawn_by_caller = false, float ads = 1.f) const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace av
