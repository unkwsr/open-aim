#pragma once

#include "descriptor.hpp"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;
struct ID3D11ShaderResourceView;

namespace av::render::game_shader { struct Frame; }

namespace av::vfx {

// Returns a texture view by pack name. `color` selects sRGB sampling. The view stays owned by the
// caller (the viewmodel keeps its texture cache).
using TextureLookup = std::function<ID3D11ShaderResourceView*(const std::string& name, bool color)>;

// Returns a file of the pack: the compiled shaders of effects with a `gameShader`.
using BytesLookup = std::function<std::span<const std::byte>(const std::string& name)>;

struct Frame {
    glm::mat4 projection;
    glm::mat4 mount;                       // gun attachment, centimeters to view meters
    std::span<const std::string> bones;    // gun skeleton names
    std::span<const glm::mat4> bone_world; // gun skeleton world matrices (no inverse bind)
    float seconds{};
    float fire_seconds{-1};
    float equip_seconds{-1};
    float reload_seconds{-1};
    float inspect_seconds{-1};
    float ads{};
    glm::mat4 arms_mount{1};
    std::span<const std::string> arms_bones{};
    std::span<const glm::mat4> arms_bone_world{};
    bool fire_heavy{};
    glm::vec3 muzzle_tip{0}; // from the Muzzle bone to the end of a fitted silencer, in bone space
    unsigned states{};     // state:: bits that are true now; zero when the caller does not know
    float ads_seconds{-1}; // since the sight started to open; negative while it is closed
    float finisher_seconds{-1}; // since the skin's kill finisher started; negative when none
    float kill_seconds{-1};     // since the player's last kill this round; negative before the first
    unsigned swing{};      // light attack of a melee combo, from zero
    // The skin meter right before and right after the last shot (av/core/skin_state.hpp); zero without one.
    float meter_before{};
    float meter_after{};
    // World effects (engine/render/finisher): which way is up in view space, how many particles one
    // frame may draw (0: a held gun's budget), a fade over everything, and where a bone was at a
    // time of the event, for particles that stay where they were born.
    glm::vec3 up{0, 1, 0};
    unsigned particle_budget{};
    float opacity{1};
    // Fades particles wider than this share of the screen height (gone at twice that); 0: no limit.
    float widest{};
    std::function<glm::mat4(std::size_t bone, float seconds)> bone_at{};
    // One entry per bone, nonzero skips its effects this frame. The names must not change for that:
    // System looks them up once per list.
    std::span<const std::uint8_t> bone_hidden{};
    // Seconds since something else cut a knife's swing off (av::melee::swing_cut); below 0: nothing did. Its effects
    // stop at that moment and fade.
    float fire_cut{-1};
    // What the game's own shaders read of the place; without it effects that have one are not drawn.
    const av::render::game_shader::Frame* game{};
};

// One effect's resolved placement in view space, for the dev diagnostic and tests. `center` is the
// effect origin and `long_axis` the direction of an axis locked sprite or beam; both empty when the
// effect's bone is missing from the rig.
struct Placement {
    std::string effect;
    std::string bone;      // resolved bone name (Muzzle falls back to MuzzlePoint)
    glm::vec3 center{0};
    glm::vec3 long_axis{0};
    glm::vec2 extent{1};   // sprite width, length in cm; beam width, length
    float pivot{};
    bool sprite{};
    bool axis_locked{};
    bool active{};
    float life{1};         // remaining lifetime fraction
};

class System {
public:
    // `meshes` is the skin's vfx.json (mesh table and offsets), `mesh_bytes` its binary.
    System(ID3D11Device* device, Descriptor descriptor, const nlohmann::json& meshes,
           std::span<const std::byte> mesh_bytes, TextureLookup textures, BytesLookup files = {});
    ~System();
    System(const System&) = delete;
    System& operator=(const System&) = delete;
    void prepare(ID3D11RenderTargetView* target);

    // Prepares the HDR effect layer and copies `target` as the linear composite background so
    // the caller can draw gun emissives into the HDR target before `draw` adds VFX and composites.
    ID3D11RenderTargetView* begin_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                      ID3D11DepthStencilView* depth);

    // The same in two steps, for a frame that may have nothing to show: defer_hdr remembers the
    // frame, open_hdr makes and binds the layer (once per frame). `draw` opens it for its first
    // effect. A frame that never opens it skips the bloom and composite and stays as it is.
    void defer_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                   ID3D11DepthStencilView* depth);
    ID3D11RenderTargetView* open_hdr(ID3D11DeviceContext* context);

    // Draws every active effect with translucent blending against the current target and depth. The
    // caller has bound the render target, depth view and viewport (or called `begin_hdr` first).
    void draw(ID3D11DeviceContext* context, const Frame& frame);

    // Effects drawn by the last call, for tests and the dev overlay.
    [[nodiscard]] const std::vector<std::string>& drawn() const noexcept { return drawn_; }

    // Resolves every descriptor effect against the frame without drawing (AIMVAL_VFX_DIAG).
    [[nodiscard]] std::vector<Placement> placements(const Frame& frame) const;

    // Bones whose idle motion must survive other clips (Descriptor::idle_bones).
    [[nodiscard]] const std::vector<std::string>& idle_bones() const noexcept { return idle_bones_; }

    // Scales the descriptor's bloom strength (Settings > Weapon glow); 0 turns the bloom off.
    void set_bloom_scale(float scale) noexcept;
    // Replaces the descriptor's bloom {threshold, strength, knee, size} (weapon glow of a skin
    // whose manifest has "glow"); nullopt goes back to the descriptor.
    void set_bloom_look(std::optional<glm::vec4> bloom) noexcept;
    [[nodiscard]] glm::vec4 descriptor_bloom() const noexcept;
    // Whether the effect layer goes through the exposure and the film curve.
    [[nodiscard]] bool film() const noexcept;

    void update_materials(float seconds, bool idle, float inspect_progress,
                          float post_equip_seconds = -1.f);
    [[nodiscard]] float material_strength(const std::string& group) const;

    // Skin state (av/core/skin_state.hpp): alpha gain per effect, by effect name. 1 draws the
    // effect as authored, 0 hides it. Kept until the next call.
    void set_effect_gains(const std::function<float(std::string_view effect)>& gain);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::vector<std::string> drawn_;
    std::vector<std::string> idle_bones_;
};

}
