#include "av/core/reload_timing.hpp"
#include "av/core/asset_flight.hpp"
#include <xxhash.h>
#include "stock_shader_cache.hpp"
#include <deque>
#include <tuple>
#include "av/core/custom_skins.hpp"
#include "av/core/skin_levels.hpp"
#include "skin_controller.hpp"
#include "viewmodel.hpp"
#include "agents/kayo_tints.hpp"
#include "finisher/finisher.hpp"
#include "av/render/scene_target.hpp"
#include "fpgraph.hpp"
#include "game_shader.hpp"
#include "glow.hpp"
#include "headhunter_sight.hpp"
#include "muzzle.hpp"
#include "procedural.hpp"
#include "reflex_sight.hpp"
#include "rig.hpp"
#include "buddy_swing.hpp"
#include "part_moves.hpp"
#include "part_spin.hpp"
#include "shot_turn.hpp"
#include "stock_clips.hpp"
#include "tangents.hpp"
#include "bandit_reload.hpp"
#include "vandal_fx.hpp"
#include "kogitsune_sim.hpp"
#include "reaver_fx.hpp"
#include "vfx/system.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include <unordered_set>
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/sight.hpp"
#include "av/render/d3d11_renderer.hpp"

#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <sstream>
#include <thread>
#include <unordered_map>

namespace av {
namespace {
using namespace vm;
namespace game_shader = av::render::game_shader;

// ads-recoil-v1: port of graph-runtime.mjs advance (adsMeshQ, adsKickCm) and its helpers lt, mn,
// Gt, et, F0 and u. Quaternions are [x, y, z, w] like the web arrays.
using WebQuat = std::array<double, 4>;

double web_wrap_deg(double v) // et
{
    double x = std::fmod(v, 360.0);
    if (x < 0) x += 360.0;
    if (x > 180) x -= 360.0;
    return x;
}

WebQuat web_rotator_quat(double pitch, double yaw, double roll) // lt (UE FRotator, degrees)
{
    const double k = std::numbers::pi / 360.0;
    const double sp = std::sin(pitch * k), cp = std::cos(pitch * k);
    const double sy = std::sin(yaw * k), cy = std::cos(yaw * k);
    const double sr = std::sin(roll * k), cr = std::cos(roll * k);
    return {cr * sp * sy - sr * cp * cy, -cr * sp * cy - sr * cp * sy,
            cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy};
}

WebQuat web_quat_mul(const WebQuat& a, const WebQuat& b) // Gt
{
    const auto [x, y, z, w] = a;
    const auto [bx, by, bz, bw] = b;
    return {w * bx + x * bw + y * bz - z * by, w * by - x * bz + y * bw + z * bx,
            w * bz + x * by - y * bx + z * bw, w * bw - x * bx - y * by - z * bz};
}

struct WebRotator {
    double pitch, yaw, roll;
};

WebRotator web_quat_rotator(const WebQuat& q) // mn
{
    const auto [x, y, z, w] = q;
    const double s = z * x - w * y, yn = 2 * (w * z + x * y), yd = 1 - 2 * (y * y + z * z);
    const double deg = 180.0 / std::numbers::pi, edge = 0.4999995;
    if (s < -edge) {
        const double yaw = std::atan2(yn, yd) * deg;
        return {-90, yaw, web_wrap_deg(-yaw - 2 * std::atan2(x, w) * deg)};
    }
    if (s > edge) {
        const double yaw = std::atan2(yn, yd) * deg;
        return {90, yaw, web_wrap_deg(yaw - 2 * std::atan2(x, w) * deg)};
    }
    return {std::asin(2 * s) * deg, std::atan2(yn, yd) * deg,
            std::atan2(-2 * (w * x + y * z), 1 - 2 * (x * x + y * y)) * deg};
}

// graph-runtime.mjs Sn.adsRecoveryCurve, sampled with u(): [time, value, mode, arrive, leave].
float ads_recovery_curve(float t)
{
    struct Key { float time, value; bool cubic; float arrive, leave; };
    static constexpr std::array<Key, 4> keys{{
        {0.f, 0.f, false, 5.261274f, 0.f},
        {0.05f, 1.f, false, 0.0017878638f, -0.07294351f},
        {0.06f, 1.f, true, -0.71645916f, -2.7234092f},
        {1.f, 0.f, true, -0.09716769f, -0.09716817f},
    }};
    if (t <= keys.front().time) return keys.front().value;
    if (t >= keys.back().time) return keys.back().value;
    std::size_t i = 0;
    while (keys[i + 1].time <= t) ++i;
    const auto& a = keys[i];
    const auto& b = keys[i + 1];
    const float c = b.time - a.time;
    const float l = c > 0 ? (t - a.time) / c : 0.f;
    if (!a.cubic) return a.value + (b.value - a.value) * l;
    const float f = a.value + a.leave * c / 3, d = b.value - b.arrive * c / 3, h = 1 - l;
    return h * h * h * a.value + 3 * h * h * l * f + 3 * h * l * l * d + l * l * l * b.value;
}

struct AdsRecoilFrame {
    glm::quat mesh{1, 0, 0, 0};    // adsMeshQ, three.js view space
    glm::quat reticle{1, 0, 0, 0}; // adsReticleQ (zoomedAlpha instead of the world zoom)
    float kick_cm{};               // adsKickCm
};

AdsRecoilFrame ads_recoil_frame(const ViewmodelInput& in, const GunMotionTuning& tuning)
{
    // gun.cam.followPitch/followYaw: 0.5 for every fpGraph gun in upstream-weapons.json.
    constexpr double follow = 0.5;
    const double pitch = in.view_pitch, yaw = 0;
    const double ao = in.cam_recoil_pitch - in.recoil_pitch * follow;
    const double ap = in.cam_recoil_yaw - in.recoil_yaw * follow;
    const auto ar = web_quat_rotator(web_quat_mul(web_rotator_quat(pitch, yaw, 0),
                                                  web_rotator_quat(in.recoil_pitch, in.recoil_yaw, 0)));
    const double as = ar.pitch + tuning.ads_pop_pitch * ao;
    const double at = ar.yaw + tuning.ads_pop_yaw * ap;
    const double av = pitch + in.cam_recoil_pitch, aw = yaw + in.cam_recoil_yaw;
    const double ax = web_wrap_deg(as - av), ay = web_wrap_deg(at - aw), az = web_wrap_deg(ar.roll);
    const double fa = in.world_fov_ratio;
    const auto base = web_rotator_quat(av, aw, 0);
    const WebQuat inv{-base[0], -base[1], -base[2], base[3]};
    const auto ue = web_quat_mul(inv, web_rotator_quat(av + ax * fa, aw + ay * fa, az * fa));
    AdsRecoilFrame out;
    // F0: UE (x, y, z, w) -> three (-y, -z, x, w).
    const auto three = [](const WebQuat& q) {
        return glm::normalize(glm::quat{float(q[3]), float(-q[1]), float(-q[2]), float(q[0])});
    };
    out.mesh = three(ue);
    const double za = std::clamp<double>(in.ads, 0.0, 1.0);
    out.reticle = three(web_quat_mul(inv, web_rotator_quat(av + ax * za, aw + ay * za, az * za)));
    if (in.fire_seconds >= 0 && tuning.ads_kick_back_cm != 0) {
        const float span = in.fire_interval_seconds + in.fire_recovery_seconds;
        const float a9 = span > 0 ? std::clamp(in.fire_seconds / span, 0.f, 1.f) : 1.f;
        out.kick_cm = tuning.ads_kick_back_cm * ads_recovery_curve(a9);
    }
    return out;
}
using Microsoft::WRL::ComPtr;
using nlohmann::json;
using namespace vm;

constexpr const char shader[] =
#include "shader.inc"
;

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    std::array<std::uint8_t, 4> joints;
    std::array<std::uint8_t, 4> weights;
    glm::vec4 tangent{0};
};

struct Material {
    std::string name;
    unsigned skin_layer{};
    std::array<ID3D11ShaderResourceView*, 6> textures{};
    std::array<ID3D11ShaderResourceView*, 6> valorant_textures{};
    ID3D11ShaderResourceView* arm_mask{nullptr};
    ID3D11ShaderResourceView* valorant_arm_mask{nullptr};
    glm::vec4 arm_mask_info{0};
    glm::vec4 tint{1};
    glm::vec4 values{1, 1, .85f, 0};
    glm::vec4 emissive{0};
    // x = emissive mask source: 0 glow.rgb, 1 AEM green, 2 albedo alpha (Kuronami decals).
    glm::vec4 glow_mask{0};
    // x = Kuronami material mode: 1 standard steel, 2 black steel, 3 standard water, 4 black water.
    glm::vec4 kuronami{0};
    glm::vec4 surface{1, 0, 0, 0};
    // Iridescent body (1P_Iridescence3): diffuse offset, mask contrast, mask intensity. Zero
    // intensity is off.
    glm::vec4 iridescence{0};
    bool transparent{};
    bool additive{};
    bool back_cull{};
    bool champions_outline{};
    bool champions_source{};
    bool untoned{};
    glm::vec4 outline_params{0};
    glm::vec4 champs_logo{0};
    glm::vec4 champs_params{0};
    glm::vec4 champs_emit_col{0};
    glm::vec4 champs_logo_emit{0};
    glm::vec4 champs_glow_col{0};
    glm::vec4 champs_ref{0};
    struct MidasKey { float time, value; };
    glm::vec4 midas_mode{0};
    glm::vec4 midas_params{0};
    glm::vec4 midas_noise_p{0};
    std::vector<MidasKey> midas_scroll_curve;
    std::vector<MidasKey> midas_opacity_curve;
    glm::vec4 recon_camo{0};
    glm::vec4 recon_offset{0};
    // Animated glow, liquid and glass surfaces ("liveSurface"), see live_surface in shader.inc.
    glm::vec4 live_mode{0}, live_a{0}, live_b{0};
    float logo_flash{0}; // seconds a kill brightens a "logo" live surface
    // "fresnelGlow": {color, intensity, exponent}; fresnel_params.y = 1 when present
    glm::vec4 fresnel_color{0}, fresnel_params{0};
    // "gunLight": VALORANT's own weapon lighting, see gun_light in shader.inc. gun_light.x = 1 when present.
    glm::vec4 gun_levels{0}, gun_light{0};
    float gun_turn{0.f}; // how far rainbow paint moves when the player turns
    // "gunSurface": VALORANT's special weapon materials, see gun_surface in shader.inc.
    float gun_kind{0.f};
    std::array<glm::vec4, 8> gun_data{};
    std::array<ID3D11ShaderResourceView*, 5> gun_textures{};
    // "gameShader": the material's own compiled shader (game_shader.hpp); empty draws the look above.
    std::shared_ptr<game_shader::Material> game;
    // "gameShaderAway" with "awayBone": worn instead while that part is on its way home (part_moves.hpp).
    std::shared_ptr<game_shader::Material> game_away;
    std::string away_bone;
    struct Drive { std::vector<std::array<float, 2>> equip, inspect, reload, meter; } gun_drive;
    // "emissivePulse" / "emissivePan" (glow_math.hpp); constant emission without them.
    glow::EmissiveMotion emissive_motion;
    // "clipGlow" of an agent kit: how strongly the part shines over the seconds of each ability clip, and
    // the tint its own colour takes on at full glow. Dark in every other clip.
    bool has_clip_glow{};
    glm::vec4 clip_glow_tint{1};
    std::unordered_map<std::string, std::vector<std::array<float, 2>>> clip_glow;
    std::string sigil_env_name;
    float sigil_env_rot{0.f};
    ID3D11ShaderResourceView* sigil_env{nullptr};
};

// Whether ps_emissive can give this material any light with this frame's emission. Modes with light
// of their own (Champions source, live surfaces, Legion edge, Gaia, Soulstrife, fresnel) always can.
bool lights_up(const Material& material, const glm::vec4& emission)
{
    return emission.x > 0.f || emission.y > 0.f || emission.z > 0.f || material.champions_source ||
        material.live_mode.x > .5f || material.kuronami.x > 8.5f || material.glow_mask.y > .5f ||
        material.fresnel_params.y > .5f || material.gun_kind > .5f;
}

// With a glow layer the parts' own light is drawn into it (draw_emissive_meshes), not in the main pass. See-through
// parts are not in that layer, so they keep their light in the main pass; without this, glass lost it.
bool glows_apart(const Material& material)
{
    return !material.transparent || material.additive;
}

// Icon comparisons: AIMVAL_STUDIO_NO_VFX=1 leaves the effects out of studio pictures (game icons have none), and with
// them the glow layer.
bool studio_no_vfx()
{
    static const bool off = [] { const auto* v = std::getenv("AIMVAL_STUDIO_NO_VFX"); return v && *v == 0x31; }();
    return off;
}

// A light strip without a surface of its own (black, no color picture).
bool pure_light(const Material& material)
{
    return !material.transparent && lights_up(material, material.emissive) &&
        material.tint.r <= 0.f && material.tint.g <= 0.f && material.tint.b <= 0.f;
}

// A value over time ("drive" of a gunSurface): between the keys linear, before the first and after the last held.
float sample_keys(const std::vector<std::array<float, 2>>& keys, float t)
{
    if (keys.empty()) return 0.f;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (t > keys[i][0]) continue;
        if (!i) return keys[0][1];
        const float span = keys[i][0] - keys[i - 1][0];
        return glm::mix(keys[i - 1][1], keys[i][1], span > 1e-5f ? (t - keys[i - 1][0]) / span : 1.f);
    }
    return keys.back()[1];
}

struct Group {
    unsigned first{};
    unsigned count{};
    Material material;
    unsigned bone{}; // of its first vertex: the one a plain mesh is fixed to
};

// The order in which a mesh's groups are drawn. The glow layer lies over the glass, so strips behind dark glass shine
// through it as in the game; a picture without that layer (a studio still) draws them after the glass instead.
std::vector<std::size_t> draw_order(const std::vector<Group>& groups, bool glow_layer)
{
    std::vector<std::size_t> order(groups.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    const bool glass = std::ranges::any_of(groups, [](const Group& g) { return g.material.live_mode.x > 2.5f; });
    if (glass && !glow_layer)
        (void)std::ranges::stable_partition(order, [&](std::size_t i) { return !pure_light(groups[i].material); });
    return order;
}

struct Mesh {
    ComPtr<ID3D11Buffer> vertices;
    ComPtr<ID3D11Buffer> indices;
    ComPtr<ID3D11Buffer> more; // game_shader::MoreVertex, only with a material that asks for it
    std::shared_ptr<game_shader::PlainMesh> plain; // the same in buffers
    std::vector<Group> groups;
    bool arms{};
    std::string part; // manifest part ("gun", "magazine", "magazineSpare", ...)
};

struct LocalLightConstants {
    glm::vec4 position_radius{0};
    glm::vec4 color{0};
    glm::vec4 direction_outer{0, 0, 0, -1};
    glm::vec4 inner{1, 0, 0, 0};
};

// The bones have their own buffer (b10), so a material change uploads its own values only.
inline constexpr std::size_t max_bones = 256;

struct Constants {
    glm::mat4 projection;
    glm::vec4 tint;
    glm::vec4 material;
    glm::vec4 emissive;
    glm::vec4 glow_mask;
    glm::vec4 kuronami;
    glm::vec4 view_time;
    glm::vec4 surface;
    glm::vec4 iridescence;
    glm::vec4 lighting_flags{0};
    glm::vec4 sun_direction{0.514496f, 0.857493f, 0.0f, 0.0f};
    glm::vec4 sun_color{1.6f, 1.42f, 1.19f, 0.0f};
    glm::vec4 sky_light{0.55f, 0.62f, 0.72f, 0.0f};
    glm::vec4 sky_up{0, 1, 0, 0};
    std::array<float, 16> view_to_world{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    std::array<LocalLightConstants, 4> locals{};
    glm::vec4 arm_tint{0};
    glm::vec4 arm_mask_info{0};
    glm::vec4 champs_logo{0};
    glm::vec4 champs_params{0};
    glm::vec4 champs_emit_col{0};
    glm::vec4 champs_logo_emit{0};
    glm::vec4 champs_glow_col{0};
    glm::vec4 champs_ref{0};
    glm::vec4 champs_state{0};
    glm::vec4 midas_mode{0};
    glm::vec4 midas_params{0};
    glm::vec4 midas_noise_p{0};
    glm::vec4 midas_scroll{0};
    glm::vec4 recon_camo{0};
    glm::vec4 recon_offset{0};
    glm::vec4 skin_state{0};  // layer, inspect clock, ray count, envelope
    glm::vec4 skin_action{0};
    glm::vec4 skin_times{0}, skin_event{0};
    glm::vec4 skin_shots{-1.f};
    glm::vec4 live_mode{0}, live_a{0}, live_b{0};
    glm::vec4 emit_pan{0}; // emitPan: glow mask UV offset xy, w = 1 when panning plus .4 x reveal rest, z = 1 + reveal (0 = off)
    glm::vec4 fresnel_color{0}, fresnel_params{0}; // fresnelColor / fresnelParams in shader.inc
    glm::vec4 gun_probe{0}, gun_levels{0}, gun_light{0}, gun_cube{0}; // gunProbe ... gunCube in shader.inc
    glm::vec4 gun_kind{0};
    std::array<glm::vec4, 8> gun_data{};
    glm::vec4 sweep_along{0}, sweep_now{0}; // sweepAlong / sweepNow in shader.inc
};

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

// The cube picture "gunLight" materials reflect. File "AVCB1": uint32 size, uint32 mips, then per mip (large to
// small) the faces +X -X +Y -Y +Z -Z as linear RGBA float16, in the game's axes (z up).
struct AmbientCube {
    ComPtr<ID3D11ShaderResourceView> view;
    unsigned mips{};
    float gain{1.f};
};

AmbientCube make_ambient_cube(ID3D11Device* gpu, unsigned size, unsigned mips, DXGI_FORMAT format,
                              unsigned pixel_bytes, const std::uint8_t* pixels)
{
    std::vector<D3D11_SUBRESOURCE_DATA> data(std::size_t{6} * mips);
    for (unsigned mip = 0; mip < mips; ++mip) {
        const unsigned side = std::max(1u, size >> mip);
        for (unsigned face = 0; face < 6; ++face) {
            data[face * mips + mip] = {pixels, side * pixel_bytes, 0};
            pixels += std::size_t{side} * side * pixel_bytes;
        }
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = size;
    desc.MipLevels = mips;
    desc.ArraySize = 6;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    ComPtr<ID3D11Texture2D> texture;
    AmbientCube cube;
    if (SUCCEEDED(gpu->CreateTexture2D(&desc, data.data(), &texture)) &&
        SUCCEEDED(gpu->CreateShaderResourceView(texture.Get(), nullptr, &cube.view))) {
        cube.mips = mips;
    }
    return cube;
}

std::size_t ambient_cube_pixels(unsigned size, unsigned mips)
{
    std::size_t total = 0;
    for (unsigned mip = 0; mip < mips; ++mip) {
        const std::size_t side = std::max(1u, size >> mip);
        total += side * side * 6;
    }
    return total;
}

AmbientCube load_ambient_cube(ID3D11Device* gpu, const std::optional<std::filesystem::path>& file)
{
    if (file) {
        const auto bytes = assets::read_asset_bytes(*file);
        const auto* raw = reinterpret_cast<const std::uint8_t*>(bytes.data());
        if (bytes.size() > 13 && std::memcmp(raw, "AVCB1", 5) == 0) {
            std::uint32_t size = 0, mips = 0;
            std::memcpy(&size, raw + 5, 4);
            std::memcpy(&mips, raw + 9, 4);
            if (size >= 1 && size <= 1024 && mips >= 1 && mips <= std::bit_width(size) &&
                bytes.size() == 13 + ambient_cube_pixels(size, mips) * 8) {
                if (auto cube = make_ambient_cube(gpu, size, mips, DXGI_FORMAT_R16G16B16A16_FLOAT, 8, raw + 13);
                    cube.view) {
                    // The weapon master multiplies the cube by the x of its one loose float4 (mobile reflection
                    // parameters: x = 1 / AverageBrightness of the weapon capture, 0.784 on the Range).
                    cube.gain = 1.f / .784f;
                    return cube;
                }
            }
        }
    }
    std::fputs("viewmodel: no aim-viewmodel/ares-ambient.cube, guns reflect the built-in room\n", stderr);
    // Without the file: a soft room of our own, a bright ceiling, a darker floor and two lights. Each mip is as
    // blurred as the roughness that reads it (the inverse of the mip rule in gun_light).
    constexpr unsigned size = 64, mips = 7;
    std::vector<float> pixels;
    pixels.reserve(ambient_cube_pixels(size, mips) * 4);
    for (unsigned mip = 0; mip < mips; ++mip) {
        const unsigned side = size >> mip;
        const float blur = std::min(1.f, std::exp2((static_cast<float>(mip) - static_cast<float>(mips - 2)) / 1.2f));
        const auto lamp = [&](const glm::vec3& d, const glm::vec3& at, float width, float gain) {
            const float wide = width + blur * .6f;
            const float angle = std::acos(std::clamp(glm::dot(d, glm::normalize(at)), -1.f, 1.f));
            return gain * (width * width) / (wide * wide) * std::exp(-angle * angle / (wide * wide));
        };
        for (unsigned face = 0; face < 6; ++face) {
            for (unsigned y = 0; y < side; ++y) {
                for (unsigned x = 0; x < side; ++x) {
                    const float u = (static_cast<float>(x) + .5f) / static_cast<float>(side) * 2 - 1;
                    const float v = (static_cast<float>(y) + .5f) / static_cast<float>(side) * 2 - 1;
                    const glm::vec3 d = glm::normalize(face == 0 ? glm::vec3{1, -v, -u}
                        : face == 1 ? glm::vec3{-1, -v, u} : face == 2 ? glm::vec3{u, 1, v}
                        : face == 3 ? glm::vec3{u, -1, -v} : face == 4 ? glm::vec3{u, -v, 1}
                        : glm::vec3{-u, -v, -1});
                    const float up = glm::smoothstep(-.35f - blur, .35f + blur, d.z);
                    // As bright on average (about 1.3) and as dark below as the game's own weapon capture.
                    const float level = .1f + 2.1f * up + lamp(d, {.7f, -.5f, .55f}, .12f, 20.f) +
                        lamp(d, {-.8f, .5f, .3f}, .4f, 1.2f);
                    pixels.insert(pixels.end(), {level, level, level, 1.f});
                }
            }
        }
    }
    return make_ambient_cube(gpu, size, mips, DXGI_FORMAT_R32G32B32A32_FLOAT, 16,
                             reinterpret_cast<const std::uint8_t*>(pixels.data()));
}

struct LoadTimes {
    double pack{}, mips{}, upload{};
};
thread_local LoadTimes load_times; // AIMVAL_LOAD_TIMES: where a viewmodel load on this thread spends its time
struct LoadTimer {
    double& into;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~LoadTimer() { into += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); }
};

ComPtr<ID3DBlob> compile_source(const char* src, std::size_t len, const char* entry, const char* profile,
                                const D3D_SHADER_MACRO* defines = nullptr)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> error;
    asset_trace::Span timer{"shader.compile"};
    if (FAILED(av::render::cached_compile(src, len, "viewmodel", defines, nullptr, entry,
                          profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error))) {
        throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer())
                                       : "Could not compile viewmodel shader");
    }
    return code;
}

#include "folder_mesh.inc"

struct ShaderSet {
    ComPtr<ID3DBlob> vertex;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps, opaque, emissive;
};

// skin-shader-cache-v1 (24 Dec 2026): a custom skin's own surface makes its pixel shader a 10 s compile. The cache
// key is a hash of the whole expanded source (no includes or defines), so it is as safe for these as for stock guns.
// Whoever needs a shader that is being compiled waits for that one instead of compiling it again.
ComPtr<ID3DBlob> cached_shader(std::string_view source, const char* entry, const char* target)
{
    const auto path = vm::stock_cache::path(source, entry, target);
    static auto& guard = *new std::mutex;
    static auto& busy = *new std::map<std::filesystem::path, std::weak_ptr<std::mutex>>;
    std::shared_ptr<std::mutex> turn;
    {
        std::lock_guard lock(guard);
        turn = busy[path].lock();
        if (!turn) busy[path] = turn = std::make_shared<std::mutex>();
    }
    std::lock_guard lock(*turn);
    if (auto code = vm::stock_cache::read(path)) return code;
    auto code = compile_source(source.data(), source.size(), entry, target);
    vm::stock_cache::write(path, code.Get());
    return code;
}

// The pixel shader of the parts without an alpha test.
std::string opaque_source(std::string_view source)
{
    return "#define OPAQUE_SURFACE 1\n" + std::string(source);
}

// Compiles the other colours of a custom skin once, on up to three low-priority threads (one on a small CPU), so
// changing the colour in a paused round does not wait for them.
void warm_skin_family(const custom_skins::Skin& skin, const char* base)
{
    const auto family = skin.has('D') ? skin.base_id : skin.folder.filename().string();
    static auto& guard = *new std::mutex;
    static auto& warmed = *new std::set<std::string>;
    {
        std::lock_guard lock(guard);
        if (!warmed.insert(family).second) return;
    }
    auto todo = std::make_shared<std::vector<std::string>>();
    for (const auto& [id, other] : custom_skins::catalog)
        if (other.base_id == family && other.has('s')) todo->push_back(id);
    const auto next = std::make_shared<std::atomic<std::size_t>>(0);
    const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 4, 1u, 3u);
    try {
        for (unsigned n = 0; n < std::min<std::size_t>(workers, todo->size()); ++n)
            std::thread([todo, next, base] {
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
                for (std::size_t i; (i = (*next)++) < todo->size();) {
                    const auto& id = (*todo)[i];
                    try {
                        custom_skins::Controller controller;
                        controller.load(*custom_skins::find(id), base);
                        cached_shader(controller.program, "ps_main", "ps_5_0");
                        cached_shader(opaque_source(controller.program), "ps_main", "ps_5_0");
                        cached_shader(controller.program, "ps_emissive", "ps_5_0");
                        cached_shader(controller.program, "vs_main", "vs_5_0");
                    } catch (const std::exception& error) {
                        av::log(LogLevel::warning, "Skin shader " + id + ": " + error.what());
                    }
                }
            }).detach();
    } catch (const std::exception&) { /* Only a head start. */ }
}

std::shared_ptr<ShaderSet> make_shaders(ID3D11Device* gpu, std::string_view source, bool stock)
{
    auto set = std::make_shared<ShaderSet>();
    const auto stage = [&](std::string_view source, const char* entry, const char* target, auto create) {
        const auto path = stock ? vm::stock_cache::path(source, entry, target) : std::filesystem::path{};
        auto code = vm::stock_cache::read(path);
        const auto upload = [&](ID3DBlob* bytes) {
            asset_trace::Span timer{"shader.create-cpu"};
            return create(bytes->GetBufferPointer(), bytes->GetBufferSize());
        };
        if (code && SUCCEEDED(upload(code.Get()))) return code;
        code = stock ? compile_source(source.data(), source.size(), entry, target) : cached_shader(source, entry, target);
        require(upload(code.Get()), "Create viewmodel shader");
        if (stock) vm::stock_cache::write(path, code.Get());
        return code;
    };
    set->vertex = stage(source, "vs_main", "vs_5_0", [&](const void* p, SIZE_T n) {
        return gpu->CreateVertexShader(p, n, nullptr, set->vs.ReleaseAndGetAddressOf()); });
    stage(source, "ps_main", "ps_5_0", [&](const void* p, SIZE_T n) {
        return gpu->CreatePixelShader(p, n, nullptr, set->ps.ReleaseAndGetAddressOf()); });
    stage(opaque_source(source), "ps_main", "ps_5_0", [&](const void* p, SIZE_T n) {
        return gpu->CreatePixelShader(p, n, nullptr, set->opaque.ReleaseAndGetAddressOf()); });
    stage(source, "ps_emissive", "ps_5_0", [&](const void* p, SIZE_T n) {
        return gpu->CreatePixelShader(p, n, nullptr, set->emissive.ReleaseAndGetAddressOf()); });
    return set;
}

ComPtr<ID3D11Buffer> buffer(ID3D11Device* device, unsigned bytes, unsigned binding,
                             const void* contents = nullptr)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = binding;
    desc.Usage = contents ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA initial{contents, 0, 0};
    ComPtr<ID3D11Buffer> result;
    require(device->CreateBuffer(&desc, contents ? &initial : nullptr, &result),
            "Create viewmodel buffer");
    return result;
}

struct ViewTexture {
    ComPtr<ID3D11ShaderResourceView> legacy;
    ComPtr<ID3D11ShaderResourceView> mipped;

    std::shared_ptr<const ViewTexture> owner;

    ID3D11ShaderResourceView* enhanced() const
    {
        return mipped ? mipped.Get() : legacy.Get();
    }
};

ViewTexture create_texture(ID3D11Device* device, const assets::Texture& texture,
                   bool color, bool flip)
{
    // skin-bc7-v1: imported skins carry BC7 pictures with their mips (a quarter of the memory).
    const bool bc7 = texture.format == assets::TextureFormat::bc7;
    if ((!bc7 && texture.format != assets::TextureFormat::rgba8) || texture.mips.empty() || (bc7 && flip)) {
        throw std::runtime_error("Expected RGBA8 or BC7 viewmodel texture");
    }
    const auto mips_start = asset_trace::now();
    std::deque<assets::TextureMip> generated; // references survive emplace_back
    std::vector<const assets::TextureMip*> levels;
    for (const auto& mip : texture.mips) {
        if (!mip.width || !mip.height || mip.width > 16384 || mip.height > 16384 ||
            mip.bytes.size() != (bc7 ? std::size_t((mip.width + 3) / 4) * ((mip.height + 3) / 4) * 16
                                     : std::size_t(mip.width) * mip.height * 4))
            throw std::runtime_error("Invalid viewmodel mip");
        if (!flip) { levels.push_back(&mip); continue; }
        auto& dst = generated.emplace_back(assets::TextureMip{mip.width, mip.height, {}});
        dst.bytes.resize(mip.bytes.size());
        const auto pitch = std::size_t(mip.width) * 4;
        for (unsigned y = 0; y < mip.height; ++y)
            std::copy_n(mip.bytes.data() + (mip.height - 1 - y) * pitch, pitch, dst.bytes.data() + y * pitch);
        levels.push_back(&dst);
    }
    const bool build_mips = !bc7 && levels.size() == 1 && (levels[0]->width > 1 || levels[0]->height > 1);
    if (build_mips) {
        const LoadTimer timer{load_times.mips};
        for (auto& mip : assets::smaller_mips(*levels.front(), color)) levels.push_back(&generated.emplace_back(std::move(mip)));
    }
    D3D11_TEXTURE2D_DESC desc{};
    asset_trace::elapsed("texture.cpu-mips-flip", mips_start);
    desc.Width = levels.front()->width;
    desc.Height = levels.front()->height;
    desc.MipLevels = static_cast<UINT>(levels.size());
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = bc7 ? (color ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM)
                      : (color ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM);
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    data.reserve(levels.size());
    for (const auto* mip : levels) {
        data.push_back({mip->bytes.data(), bc7 ? (mip->width + 3) / 4 * 16 : mip->width * 4, 0});
    }
    ComPtr<ID3D11Texture2D> gpu;
    {
        const LoadTimer timer{load_times.upload};
        const auto upload_start = asset_trace::now();
        require(device->CreateTexture2D(&desc, data.data(), &gpu), "Upload viewmodel texture");
        asset_trace::elapsed("texture.create-cpu", upload_start);
    }
    ViewTexture result;
    require(device->CreateShaderResourceView(gpu.Get(), nullptr, &result.mipped),
            "View viewmodel texture");
    if (build_mips || (bc7 && texture.mips.size() > 1)) {
        D3D11_SHADER_RESOURCE_VIEW_DESC legacy_desc{};
        result.mipped->GetDesc(&legacy_desc);
        legacy_desc.Texture2D.MipLevels = 1;
        require(device->CreateShaderResourceView(gpu.Get(), &legacy_desc, &result.legacy),
                "Create legacy viewmodel texture view");
    } else {
        result.legacy = result.mipped;
        result.mipped.Reset();
    }
    return result;
}

ViewTexture upload(ID3D11Device* device, const assets::Texture& texture, bool color, bool flip)
{
    using Key = std::tuple<ID3D11Device*, assets::TextureFormat, bool, bool, bool,
        std::vector<std::tuple<unsigned, unsigned, std::uint64_t, std::uint64_t>>>;
    static AssetFlight<Key, ViewTexture> cache;
    Key key{device, texture.format, texture.srgb, color, flip, {}};
    auto& levels = std::get<5>(key);
    levels.reserve(texture.mips.size());
    for (const auto& mip : texture.mips) {
        const auto digest = XXH3_128bits(mip.bytes.data(), mip.bytes.size());
        levels.emplace_back(mip.width, mip.height, digest.low64, digest.high64);
    }
    auto shared = cache.get(key, [&] {
        return std::make_shared<ViewTexture>(create_texture(device, texture, color, flip));
    }, "texture");
    return {shared->legacy, shared->mipped, shared};
}

glm::vec4 vector4(const json& spec)
{
    const auto values = spec.get<std::array<float, 4>>();
    return {values[0], values[1], values[2], values[3]};
}

bool has_blob(const assets::Pack& pack, std::string_view name)
{
    return std::ranges::find(pack.blobs, name, &assets::PackedBlob::name) != pack.blobs.end();
}

const assets::PackedBlob& blob(const assets::Pack& pack, std::string_view name)
{
    const auto found = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    if (found == pack.blobs.end()) {
        throw std::runtime_error("Missing packed viewmodel data: " + std::string(name));
    }
    return *found;
}

json parse(const assets::PackedBlob& source)
{
    const auto* first = reinterpret_cast<const char*>(source.bytes.data());
    return json::parse(first, first + source.bytes.size());
}

struct AnimationPack {
    json manifest;
    std::vector<std::byte> bytes;
};

std::optional<AnimationPack> animation_pack(const assets::Pack& pack, const FileLayers& layers,
                                             const std::string& path)
{
    if (path.empty()) {
        return std::nullopt;
    }
    const auto from_pack = std::ranges::find(pack.blobs, path + ".json",
                                             &assets::PackedBlob::name);
    if (from_pack != pack.blobs.end()) {
        return AnimationPack{parse(*from_pack), blob(pack, path + ".bin").bytes};
    }
    const auto manifest = layers.resolve(path + ".json");
    const auto payload = layers.resolve(path + ".bin");
    if (manifest && payload) {
        return AnimationPack{read_json(*manifest), assets::read_asset_bytes(*payload)};
    }
    return std::nullopt;
}

std::string graph_stem(std::string_view id)
{
    // Holo Meridian is a Vandal whose id has no "vandal": without this it got no fpgraph /
    // locomotion and the gun stood still while moving.
    if (id.starts_with("holo-meridian")) {
        return "viewmodel";
    }
    for (const std::string_view gun : {"vandal", "phantom", "guardian", "operator", "sheriff",
                                      "ghost", "warden"}) {
        if (id.find(gun) != std::string_view::npos) {
            return gun == "vandal" ? "viewmodel" : std::string(gun);
        }
    }
    return std::string(id);
}

std::string vector_text(glm::vec3 value)
{
    std::ostringstream text;
    text << '[' << std::fixed << std::setprecision(3) << value.x << ',' << value.y << ','
         << value.z << ']';
    return text.str();
}

float angle_degrees(glm::vec3 a, glm::vec3 b)
{
    if (glm::length(a) < 1e-6f || glm::length(b) < 1e-6f) {
        return 0;
    }
    const float cosine = std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.f, 1.f);
    return glm::degrees(std::acos(cosine));
}

// Prints the animated bone frame and effect placements for AIMVAL_VFX_DIAG. View space is meters,
// the camera at the origin looking down -Z, so more negative Z is further down the barrel.
void write_placement_diag(const char* path, const Rig& gun, const std::vector<glm::mat4>& world,
                          const glm::mat4& mount, const glm::mat4& projection, unsigned width,
                          unsigned height, const std::vector<vfx::Placement>& placements)
{
    if (gun.names.size() != world.size()) {
        return;
    }
    std::ofstream out(path, std::ios::app);
    if (!out) {
        return;
    }
    // View space meters to pixels, the same projection the sprite shader uses.
    const auto project = [&](glm::vec3 point) {
        const auto clip = projection * glm::vec4{point, 1};
        const auto safe = std::abs(clip.w) > 1e-6f ? clip.w : 1e-6f;
        out << '[' << std::fixed << std::setprecision(0) << (clip.x / safe * .5f + .5f) * width
            << ',' << (.5f - clip.y / safe * .5f) * height << ']';
    };
    const auto bone_frame = [&](std::string_view name, glm::mat4& frame) {
        const auto index = gun.index(name);
        if (index < 0) {
            return false;
        }
        frame = mount * world[static_cast<std::size_t>(index)];
        return true;
    };
    glm::mat4 muzzle{1};
    glm::mat4 root{1};
    const bool has_muzzle = bone_frame("Muzzle", muzzle) || bone_frame("MuzzlePoint", muzzle);
    const bool has_root = bone_frame("Root", root);
    const auto muzzle_origin = glm::vec3{muzzle[3]};
    const auto barrel = has_root && has_muzzle
        ? muzzle_origin - glm::vec3{root[3]} : glm::vec3{0};
    out << "diag muzzle_origin=" << vector_text(muzzle_origin) << " root_origin="
        << vector_text(glm::vec3{root[3]}) << " barrel_axis=" << vector_text(barrel) << '\n';
    const std::array<std::string_view, 3> names{"x", "y", "z"};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto axis = glm::normalize(glm::vec3{muzzle[i]});
        out << "diag muzzle_axis_" << names[i] << '=' << vector_text(axis)
            << " barrel_angle=" << std::fixed << std::setprecision(1)
            << angle_degrees(axis, barrel) << '\n';
    }
    for (const auto& placement : placements) {
        const auto delta = placement.center - muzzle_origin;
        out << "diag effect=" << placement.effect << " bone=" << placement.bone
            << " active=" << (placement.active ? 1 : 0) << " life=" << std::fixed
            << std::setprecision(2) << placement.life << " center="
            << vector_text(placement.center) << " long_axis=" << vector_text(placement.long_axis)
            << " delta_from_muzzle=" << vector_text(delta) << " long_axis_barrel_angle="
            << std::setprecision(1) << angle_degrees(placement.long_axis, barrel) << '\n';
        if (!placement.effect.starts_with("muzzle")) {
            continue;
        }
        // Reproduce the shader's billboard so the quad can be compared with the rendered flame.
        // A sprite projects an axis locked long axis into the camera facing plane; a beam does not.
        const auto eye = glm::normalize(placement.center);
        glm::vec3 along{0, 1, 0};
        glm::vec3 across{1, 0, 0};
        if (placement.axis_locked) {
            along = placement.long_axis;
            if (placement.sprite) {
                along = along - eye * glm::dot(along, eye);
                if (glm::length(along) < 1e-3f) {
                    along = glm::cross(glm::vec3{1, 0, 0}, eye);
                }
                along = glm::normalize(along);
            }
            across = glm::normalize(glm::cross(along, eye));
        }
        const auto length = placement.extent.y * .01f;
        const auto width_cm = placement.extent.x * .01f;
        out << "diag quad along=" << vector_text(along) << " across=" << vector_text(across)
            << " corners=";
        if (placement.sprite) {
            // uv (0,0), (1,0), (0,1), (1,1) through the sprite branch of vs_main.
            for (const auto [u, v] : {std::pair{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}, {1.f, 1.f}}) {
                project(placement.center + across * (u - .5f) * width_cm +
                        along * (.5f - v + placement.pivot) * length);
                out << ' ';
            }
        } else {
            for (const auto [t, side] : {std::pair{0.f, -.5f}, {1.f, -.5f}, {0.f, .5f},
                                         {1.f, .5f}}) {
                project(placement.center + along * (t - placement.pivot) * length +
                        across * side * width_cm);
                out << ' ';
            }
        }
        out << '\n';
    }
    out.flush();
}

// port: app/site/next/js/DXHU7cEs.js:17 (ve) @f74986c
Mesh mesh(ID3D11Device* device, const json& manifest, std::span<const std::byte> payload,
          const std::string& name, const Rig& rig, bool is_arms,
          const std::vector<Material>& materials, std::span<const std::byte> uv_sets = {})
{
    const auto& spec = manifest.at(name);
    const auto count = spec.at("verts").get<std::size_t>();
    const auto triangles = spec.at("tris").get<std::size_t>();
    if (!count || count > 65536 || triangles > UINT_MAX / (3 * sizeof(std::uint16_t))) {
        throw std::runtime_error("Invalid viewmodel mesh dimensions");
    }
    const auto& offsets = manifest.at("offsets");
    const auto mesh_key = offsets.contains(name + ".mesh") ? name + ".mesh" : name;
    auto data = section(manifest, payload, mesh_key);
    const auto positions = take<glm::vec3>(data, count);
    const auto normals = take<glm::vec3>(data, count);
    const auto uv = take<glm::vec2>(data, count);
    const auto joints = take<std::array<std::uint8_t, 4>>(data, count);
    const auto weights = take<std::array<std::uint8_t, 4>>(data, count);
    const auto indices = take<std::uint16_t>(data, triangles * 3);
    std::vector<glm::vec4> tangents;
    if (spec.contains("tangentOffset")) {
        const auto offset = spec.at("tangentOffset").get<std::size_t>();
        if (offset > payload.size()) {
            throw std::runtime_error("Invalid viewmodel tangent offset");
        }
        auto tangent_data = payload.subspan(offset);
        tangents = take<glm::vec4>(tangent_data, count);
    }
    std::vector<Vertex> vertices;
    vertices.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto& vertex = vertices.emplace_back(positions[i], normals[i], uv[i],
                                             joints[i], weights[i]);
        if (!tangents.empty()) {
            vertex.tangent = tangents[i];
        }
        for (std::size_t j = 0; j < 4; ++j) {
            if (vertex.weights[j] == 0) {
                vertex.joints[j] = 0;
            } else if (vertex.joints[j] >= rig.bind.size()) {
                throw std::runtime_error("Viewmodel mesh bone outside rig: mesh " + name +
                    " vertex " + std::to_string(i) + " uses bone " +
                    std::to_string(vertex.joints[j]) + " with a " +
                    std::to_string(rig.bind.size()) + " bone skeleton");
            }
        }
    }
    if (!materials.empty() && materials.front().skin_layer && !is_arms &&
        manifest.contains("sheetProfile") && manifest.at("sheetProfile").contains("vertexTags") &&
        manifest.at("sheetProfile").at("vertexTags").contains(name)) {
        const auto& ids = manifest.at("sheetProfile").at("vertexTags").at(name);
        for (std::size_t i=0; i+1<ids.size(); i+=2)
            vertices.at(ids[i].get<std::size_t>()).tangent.w = ids[i+1].get<float>();
    }
    if (indices.empty() || std::ranges::any_of(indices, [count](auto i) { return i >= count; })) {
        throw std::runtime_error("Invalid viewmodel mesh indices");
    }
    // Imported skins carry no tangents. Two surfaces keep other numbers in their place: growth and the liquid core.
    const auto wants_tangents = [](const Material& m) { return m.game || (m.gun_light.x > .5f && (m.gun_kind < 8.5f || m.gun_kind > 10.5f)); };
    if (!is_arms && std::ranges::any_of(materials, wants_tangents)) {
        av::render::tangents::Builder frame(positions, normals, uv);
        std::vector<bool> own(count);
        const auto add = [&](std::size_t first, std::size_t length, std::size_t material) {
            if (material >= materials.size() || first > indices.size() || length > indices.size() - first) return;
            const std::span part(indices.data() + first, length);
            if (wants_tangents(materials[material])) frame.add(part);
            else for (const auto i : part) own[i] = true;
        };
        if (!spec.contains("groups")) {
            add(0, indices.size(), 0);
        } else {
            for (const auto& group : spec.at("groups"))
                add(group.at("start").get<std::size_t>(), group.at("count").get<std::size_t>(),
                    group.at("materialIndex").get<std::size_t>());
        }
        for (std::size_t i = 0; i < count; ++i)
            if (!own[i] && vertices[i].tangent == glm::vec4{0}) vertices[i].tangent = frame.at(i);
    }
    // Evori's crystal runs its colour from one end of the mesh to the other, so it needs the ends.
    float from = std::numeric_limits<float>::max(), to = std::numeric_limits<float>::lowest();
    for (const auto& p : positions) {
        from = std::min(from, p.x);
        to = std::max(to, p.x);
    }
    const auto placed = [&](Material material) {
        if (material.gun_kind == 4.f) {
            material.gun_data[4] = {from, 1.f / std::max(to - from, 1e-4f), 0.f, 0.f};
        }
        return material;
    };
    Mesh result;
    result.arms = is_arms;
    result.vertices = buffer(device, static_cast<unsigned>(vertices.size() * sizeof(Vertex)),
                             D3D11_BIND_VERTEX_BUFFER, vertices.data());
    result.indices = buffer(device, static_cast<unsigned>(indices.size() * sizeof(std::uint16_t)),
                            D3D11_BIND_INDEX_BUFFER, indices.data());
    if (!is_arms && std::ranges::any_of(materials, [](const Material& m) {
            return (m.game && m.game->own_vertices()) || (m.game_away && m.game_away->own_vertices()); })) {
        std::vector<game_shader::MoreVertex> more(count);
        std::vector<std::array<glm::vec2, 4>> sets;
        std::vector<std::array<std::uint8_t, 4>> colors; // after the texture coordinates, where the file has them
        if (!uv_sets.empty()) sets = take<std::array<glm::vec2, 4>>(uv_sets, count);
        if (uv_sets.size() >= count * 4) colors = take<std::array<std::uint8_t, 4>>(uv_sets, count);
        for (std::size_t i = 0; i < count; ++i)
            more[i] = {{normals[i].x, -normals[i].y, normals[i].z, vertices[i].tangent.w < 0 ? -1.f : 1.f},
                       sets.empty() ? std::array{uv[i], uv[i], uv[i], uv[i]} : sets[i],
                       colors.empty() ? std::array<std::uint8_t, 4>{255, 255, 255, 255} : colors[i],
                       vertices[i].position * glm::vec3{1, -1, 1}, vertices[i].tangent * glm::vec4{1, -1, 1, 1}};
        result.more = buffer(device, static_cast<unsigned>(more.size() * sizeof(more[0])), D3D11_BIND_VERTEX_BUFFER, more.data());
        if (std::ranges::any_of(materials, [](const Material& m) { return m.game && m.game->plain(); })) {
            std::vector<glm::vec4> tangents;
            for (const auto& v : more) tangents.push_back(v.tangent);
            result.plain = std::make_shared<game_shader::PlainMesh>(device, more, tangents);
        }
    }
    if (!spec.contains("groups")) {
        result.groups.push_back({0, static_cast<unsigned>(indices.size()), placed(materials.front())});
    } else {
        for (const auto& group : spec.at("groups")) {
            const auto first = group.at("start").get<unsigned>();
            const auto length = group.at("count").get<unsigned>();
            const auto material = group.at("materialIndex").get<std::size_t>();
            if (first > indices.size() || length > indices.size() - first ||
                material >= materials.size()) {
                throw std::runtime_error(
                    "Invalid viewmodel material group in " + name + ": start=" +
                    std::to_string(first) + " count=" + std::to_string(length) +
                    " indices=" + std::to_string(indices.size()) + " mat=" +
                    std::to_string(material) + " mats=" + std::to_string(materials.size()));
            }
            result.groups.push_back({first, length, placed(materials[material]),
                                     length ? static_cast<unsigned>(vertices[indices[first]].joints[0]) : 0u});
        }
    }
    return result;
}

glm::vec3 compute_silencer_muzzle_offset(const json& manifest, std::span<const std::byte> payload,
                                         const Rig& arms, const Rig& gun, int gun_bone,
                                         int muzzle_bone, const glm::mat4& camera,
                                         const glm::mat4& attachment)
{
    if (muzzle_bone < 0 || gun_bone < 0 || !manifest.contains("silencer") ||
        !manifest.at("silencer").is_object() ||
        !manifest.at("offsets").contains("silencer.mesh")) {
        return {0.f, 0.f, 0.f};
    }
    const auto& spec = manifest.at("silencer");
    const auto count = spec.at("verts").get<std::size_t>();
    if (!count || count > 65536) {
        return {0.f, 0.f, 0.f};
    }
    auto data = section(manifest, payload, "silencer.mesh");
    const auto positions = take<glm::vec3>(data, count);
    (void)take<glm::vec3>(data, count); // normals
    (void)take<glm::vec2>(data, count); // uv
    const auto joints = take<std::array<std::uint8_t, 4>>(data, count);
    const auto weights = take<std::array<std::uint8_t, 4>>(data, count);

    const auto aw_bind = arms.world(arms.bind);
    const auto gw_bind = gun.world(gun.bind);
    const auto gun_mount_bind = camera * aw_bind[static_cast<std::size_t>(gun_bone)] * attachment;

    std::vector<glm::vec3> view_points;
    view_points.reserve(count);
    float min_z = std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        glm::vec4 skinned{0.f};
        float total_w = 0.f;
        for (std::size_t j = 0; j < 4; ++j) {
            const float w = static_cast<float>(weights[i][j]) / 255.f;
            if (w > 0.f && joints[i][j] < gw_bind.size()) {
                skinned += w * (gw_bind[joints[i][j]] * gun.inverse[joints[i][j]] *
                                glm::vec4(positions[i], 1.f));
                total_w += w;
            }
        }
        if (total_w > 0.f) {
            skinned /= total_w;
        } else {
            skinned = gw_bind[static_cast<std::size_t>(muzzle_bone)] * glm::vec4(positions[i], 1.f);
        }
        const auto view_pos = glm::vec3(gun_mount_bind * skinned);
        min_z = std::min(min_z, view_pos.z);
        view_points.push_back(view_pos);
    }
    if (!std::isfinite(min_z)) {
        return {0.f, 0.f, 0.f};
    }
    glm::vec3 sum{0.f};
    std::size_t hits = 0;
    for (const auto& p : view_points) {
        if (p.z <= min_z + 0.001f) {
            sum += p;
            ++hits;
        }
    }
    if (!hits) {
        return {0.f, 0.f, 0.f};
    }
    const glm::vec3 tip_view = sum / static_cast<float>(hits);
    const auto muzzle_world = gun_mount_bind * gw_bind[static_cast<std::size_t>(muzzle_bone)];
    return glm::vec3(glm::inverse(muzzle_world) * glm::vec4(tip_view, 1.f));
}

using ViewTextures = std::unordered_map<std::string, ViewTexture>;

const ViewTexture& texture_from(ID3D11Device* gpu, ViewTextures& textures,
                                const assets::Pack& source_pack, std::string name, bool color,
                                std::array<std::uint8_t, 4> fallback)
{
    const bool has_name = !name.empty();
    if (name.starts_with('/')) {
        name.erase(0, 1);
    } else if (has_name) {
        name.insert(0, "aim-viewmodel/");
        // Holoflare (PR 44) points at ../aim-ui/collection/; the importer packs the normalized path.
        if (name.find("../") != std::string::npos) {
            name = std::filesystem::path(name).lexically_normal().generic_string();
        }
    }
    const auto key = has_name ? name + (color ? ":color" : ":linear")
        : std::format("#solid:{}:{}:{}:{}:{}", fallback[0], fallback[1], fallback[2], fallback[3], color);
    if (const auto it = textures.find(key); it != textures.end()) {
        return it->second;
    }
    const auto found = std::ranges::find(source_pack.images, name, &assets::PackedImage::name);
    if (has_name && found == source_pack.images.end()) {
        throw std::runtime_error("Missing packed viewmodel texture: " + name);
    }
    const assets::Texture solid{assets::TextureFormat::rgba8, color,
        {{1, 1, {fallback.begin(), fallback.end()}}}};
    const bool flip = name.starts_with("aim-viewmodel/gaia-vandal-white-") ||
                      name.starts_with("aim-viewmodel/damascus-karambit-");
    return textures.emplace(key, upload(gpu, has_name ? found->texture : solid, color, flip))
        .first->second;
}

std::vector<Material> materials_from(ID3D11Device* gpu, ViewTextures& textures,
                                     const assets::Pack& source_pack, const json& spec,
                                     const json& overrides, bool is_arms = false)
{
    // port: app/site/next/js/DXHU7cEs.js:17 (Re, Be, Ge) @f74986c
    const auto optional_value = []<typename T>(const json& obj, std::string_view key,
                                               T fallback) -> T {
        if (!obj.is_object()) {
            return fallback;
        }
        const auto it = obj.find(key);
        if (it == obj.end() || it->is_null()) {
            return fallback;
        }
        return it->get<T>();
    };
    const auto optional_string = [&](const json& obj, std::string_view key,
                                     std::string fallback = {}) -> std::string {
        return optional_value(obj, key, std::move(fallback));
    };
    const auto optional_bool = [&](const json& obj, std::string_view key, bool fallback) -> bool {
        return optional_value(obj, key, fallback);
    };
    const auto optional_float = [&](const json& obj, std::string_view key, float fallback) -> float {
        return optional_value(obj, key, fallback);
    };
    std::vector<Material> result;
    for (const auto& settings : overrides) {
        Material& mat = result.emplace_back();
        mat.name = optional_string(settings, "name");
        mat.additive = optional_bool(settings, "additive", false);
        mat.transparent = mat.additive || optional_string(settings, "alphaMode") == "BLEND";
        const auto emit = [&]() -> std::array<float, 3> {
            if (const auto it = settings.find("emissiveFromBase");
                it != settings.end() && it->is_array()) {
                return it->get<std::array<float, 3>>();
            }
            if (const auto it = settings.find("emissiveFactor");
                it != settings.end() && it->is_array()) {
                return it->get<std::array<float, 3>>();
            }
            if (const auto it = spec.find("emissiveFactor");
                it != spec.end() && it->is_array()) {
                return it->get<std::array<float, 3>>();
            }
            return {0.f, 0.f, 0.f};
        }();
        mat.emissive = {emit[0], emit[1], emit[2], optional_float(settings, "alphaCutoff", 0.f)};
        mat.emissive_motion = glow::parse_emissive_motion(settings);
        if (const auto base_it = settings.find("baseColorFactor");
            base_it != settings.end() && !base_it->is_null()) {
            mat.tint = vector4(*base_it);
        }
        if (const auto unlit_it = settings.find("unlitColor");
            unlit_it != settings.end() && unlit_it->is_array()) {
            const auto u = unlit_it->get<std::array<float, 3>>();
            if (const auto co_it = settings.find("championsOutline");
                co_it != settings.end() && co_it->is_object()) {
                mat.champions_outline = true;
                mat.back_cull = true;
                mat.transparent = true;
                mat.additive = true;
                const float opacity = optional_float(*co_it, "opacity", 1.f);
                mat.tint = {0.f, 0.f, 0.f, opacity};
                mat.emissive = {u[0], u[1], u[2], 0.f};
                mat.outline_params = {optional_float(*co_it, "near", 0.f),
                                      optional_float(*co_it, "far", 0.f),
                                      optional_float(*co_it, "distance", 80.f), 1.f};
            } else {
                mat.tint = {0.f, 0.f, 0.f, 1.f};
                mat.emissive = {u[0], u[1], u[2], mat.emissive.w};
            }
        }
        mat.values.x = optional_float(settings, "normalScale",
            optional_float(spec, "normalScale", 1.f));
        mat.values.y = optional_float(settings, "normalScaleY",
            optional_float(spec, "normalScaleY", mat.values.x));
        mat.values.z = optional_float(settings, "roughness",
            optional_float(spec, "roughness", is_arms ? .85f : .52f));
        mat.values.w = optional_float(settings, "metalness",
            optional_float(spec, "metalness", is_arms ? 0.f : .15f));
        if (!is_arms) {
            mat.surface.x = optional_float(settings, "albedoLift", settings.empty() ? .45f : 1.f);
            mat.surface.y = optional_float(settings, "envMapIntensity", .45f);
            mat.glow_mask.w = optional_float(settings, "albedoFloor", 0.f);
        }
        const auto maps_it = settings.find("materialMaps");
        const json maps = (maps_it != settings.end() && maps_it->is_object())
            ? *maps_it
            : json::object();
        const auto sigil = settings.find("sigilSurface");
        const bool has_sigil = sigil != settings.end() && sigil->is_object();
        if (has_sigil) {
            mat.surface.w = 1.f;
            const auto gain = sigil->at("emission").get<float>();
            mat.emissive = {gain, gain, gain, mat.emissive.w};
            mat.surface.y = optional_float(settings, "envMapIntensity", .45f);
            if (sigil->contains("environment") && (*sigil)["environment"].is_string()) {
                mat.sigil_env_name = (*sigil)["environment"].get<std::string>();
            }
            mat.sigil_env_rot = sigil->value("rotation", 0.f) * 2.f * std::numbers::pi_v<float>;
        }
        if (const auto live = settings.find("liveSurface");
            live != settings.end() && live->is_object()) {
            const auto kind = live->value("mode", std::string{});
            const auto color3 = [&](const char* key) {
                const auto c = live->value(key, std::array<float, 3>{0.f, 0.f, 0.f});
                return glm::vec4{c[0], c[1], c[2], 0.f};
            };
            const float gain = live->value("gain", 1.f);
            if (kind == "facing") {
                mat.live_mode = {1.f, std::max(.01f, live->value("power", 1.f)), gain, 0.f};
                mat.live_a = color3("side");
                mat.live_b = color3("front");
            } else if (kind == "liquid") {
                const auto tile = live->value("tile", std::array<float, 2>{1.f, 1.f});
                const auto speed = live->value("speed", std::array<float, 2>{0.f, 0.f});
                mat.live_mode = {2.f, live->value("steps", 0.f), gain, 0.f};
                mat.live_a = {tile[0], tile[1], speed[0], speed[1]};
            } else if (kind == "glass") {
                mat.live_mode = {3.f, live->value("rim", .5f), gain, 0.f};
                // "env": the game's own glass picture (a lat-long HDRI in "glassEnv") seen in the reflected view
                // direction, times "envTint"; the glass colour then comes from it, off without "env".
                if (const auto t = glow::parse_glass_env(*live)) mat.live_b = {(*t)[0], (*t)[1], (*t)[2], 1.f};
            } else if (const auto logo = kind == "logo" ? glow::parse_logo_glass(*live) : std::nullopt) {
                mat.live_mode = {4.f, 0.f, gain, 0.f};
                mat.live_a = {logo->near_color[0], logo->near_color[1], logo->near_color[2], logo->shards};
                mat.live_b = {logo->far_color[0], logo->far_color[1], logo->far_color[2],
                              logo->reflection && maps.contains("glassEnv") ? 1.f : 0.f};
                for (std::size_t i = 0; i < logo->data.size(); ++i)
                    mat.gun_data[i] = {logo->data[i][0], logo->data[i][1], logo->data[i][2], logo->data[i][3]};
                mat.logo_flash = logo->flash;
            }
        }
        if (const auto fg = glow::parse_fresnel_glow(settings); fg.on) {
            mat.fresnel_color = {fg.rgb[0], fg.rgb[1], fg.rgb[2], 0.f};
            mat.fresnel_params = {fg.exponent, 1.f, fg.ramp && maps.contains("fresnelRamp") ? 1.f : 0.f, 0.f};
        }
        if (const auto light = settings.find("gunLight"); light != settings.end() && light->is_object()) {
            const auto pair = [&](const char* key, std::array<float, 2> value) {
                return light->value(key, value);
            };
            // the defaults of the game's weapon master
            const auto brightness = pair("brightness", {.35f, 1.05f});
            const auto specular = pair("specular", {.1f, .85f});
            const auto probe = pair("probe", {.4f, 4.f});
            mat.gun_levels = {brightness[0], brightness[1], specular[0], specular[1]};
            mat.gun_turn = light->value("turn", 0.f);
            // The game allows a saturation below 0 (Blackthorn -0.3: the probe hue turned around), so -1 .. 1.
            mat.gun_light = {1.f, probe[0], probe[1], std::clamp(light->value("saturation", .6f), -1.f, 1.f)};
        }
        if (const auto it = settings.find("gunSurface"); it != settings.end() && it->is_object()) {
            constexpr std::array<std::string_view, 11> kinds{
                "crystal", "coat", "pearl", "gradientCrystal", "jelly", "lava", "plastic", "frostGlass", "growth", "liquidCore", "glint"};
            const auto kind = std::ranges::find(kinds, std::string_view{it->value("kind", std::string{})});
            if (kind != kinds.end()) {
                mat.gun_kind = static_cast<float>(kind - kinds.begin() + 1);
                const auto data = it->value("data", std::vector<std::array<float, 4>>{});
                for (std::size_t i = 0; i < std::min(data.size(), mat.gun_data.size()); ++i) {
                    mat.gun_data[i] = {data[i][0], data[i][1], data[i][2], data[i][3]};
                }
                if (const auto drive = it->find("drive"); drive != it->end() && drive->is_object()) {
                    const auto keys = [&](const char* key) {
                        return drive->value(key, std::vector<std::array<float, 2>>{});
                    };
                    mat.gun_drive = {keys("equip"), keys("inspect"), keys("reload"), keys("meter")};
                }
            }
        }
        if (optional_bool(settings, "goldFinish", false)) {
            mat.recon_camo = {3.f, 0.f, 0.f, 0.f};
        }
        if (const auto rc_it = settings.find("reconProjectedCamo");
            rc_it != settings.end() && rc_it->is_object()) {
            const auto& rc = *rc_it;
            const auto mode = rc.value("mode", std::string{});
            if (mode == "darkUpper") {
                mat.recon_camo = {1.f, rc.value("lowerCm", 0.f), rc.value("upperCm", 0.f), 0.f};
            } else {
                mat.recon_camo = {2.f, 0.f, 0.f, 0.f};
            }
            if (rc.contains("offset") && rc["offset"].is_array() && rc["offset"].size() >= 3) {
                mat.recon_offset = {rc["offset"][0].get<float>(), rc["offset"][1].get<float>(),
                                    rc["offset"][2].get<float>(), 0.f};
            }
        }
        const auto color = optional_string(maps, "map",
            optional_string(settings, "colorMap",
                optional_bool(settings, "baseColorTexture", true)
                    ? optional_string(spec, "texture") : ""));
        const auto normal = optional_string(maps, "normalMap",
            optional_string(settings, "normalMap",
                optional_bool(settings, "normalTexture", true)
                    ? optional_string(spec, "normalTexture") : ""));
        const auto orm = optional_string(maps, "roughnessMap",
            optional_string(settings, "ormMap",
                optional_bool(settings, "ormTexture", true)
                    ? optional_string(spec, "ormTexture") : ""));
        const auto explicit_emissive = settings.contains("emissiveFromBase")
            ? color
            : optional_string(maps, "emissiveMap",
                optional_string(settings, "emissiveMap",
                    optional_bool(settings, "emissiveTexture", true)
                        ? optional_string(spec, "emissiveTexture") : ""));
        const auto aem = optional_string(maps, "aoMap");
        const auto kuronami = optional_string(settings, "kuronamiMaps");
        mat.kuronami.x = kuronami == "standard-steel" ? 1.f
            : kuronami == "black-steel" ? 2.f
            : kuronami == "standard-water" ? 3.f
            : kuronami == "black-water" ? 4.f
            : kuronami == "sheriff-white-steel" ? 5.f
            : kuronami == "sheriff-white-water" ? 6.f
            : kuronami == "sheriff-black-water" ? 7.f
            : kuronami == "packed" ? 8.f
            : kuronami == "legion-edge" ? 9.f : 0.f;
        const auto gaia_blue = optional_string(settings, "gaiaBlueFinish");
        mat.glow_mask.y = gaia_blue == "bark" ? 1.f : (gaia_blue == "crystal" ? 2.f : 0.f);
        mat.glow_mask.z = optional_float(settings, "displayBrightness", 0.f);
        const bool decal_mask = kuronami == "decal";
        const bool aem_mask = !has_sigil && explicit_emissive.empty() && !decal_mask &&
            !aem.empty() && !kuronami.empty();
        const auto champs_it = settings.find("championsSourceSurface");
        const bool has_champs_source = champs_it != settings.end() && champs_it->is_object();
        const bool is_midas_trim = optional_bool(settings, "midasTrim", false);
        const auto midas_env_name = optional_string(settings, "midasEnvironment");
        const bool is_midas_env = !midas_env_name.empty();
        const bool is_midas_line = optional_bool(settings, "midasGoldenLine", false);
        const bool is_midas_glow = optional_bool(settings, "midasGlow", false);
        const auto midas_anim_it = settings.find("midasAnimation");
        const bool has_midas_anim = midas_anim_it != settings.end() && midas_anim_it->is_object();
        if (has_champs_source) {
            mat.champions_source = true;
            const auto& cs = *champs_it;
            const auto& sc = cs.at("scalars");
            const auto& cl = cs.at("colors");
            const float scale = sc.at("Color Texture Scale").get<float>();
            const float ratio = sc.at("Ratio Divisor").get<float>();
            const float off_u = sc.at("Texture Offset U").get<float>();
            const float off_v = sc.at("Texture Offset V").get<float>();
            mat.champs_logo = {scale, ratio, off_u, off_v};
            mat.champs_params = {
                sc.at("Logo Metallic").get<float>(),
                sc.at("Logo Rough").get<float>(),
                cs.value("logo", true) ? 1.f : 0.f,
                1.f};
            const auto ec = cl.at("Emissive Color").get<std::array<float, 3>>();
            const auto lc = cl.at("Logo Emissive Color").get<std::array<float, 3>>();
            const auto gc = cl.at("Glow Color").get<std::array<float, 3>>();
            mat.champs_emit_col = {ec[0], ec[1], ec[2], sc.at("Emissive Intensity").get<float>()};
            mat.champs_logo_emit = {lc[0], lc[1], lc[2], sc.at("Logo Emissive Intensity").get<float>()};
            mat.champs_glow_col = {gc[0], gc[1], gc[2], cs.value("mvpLogoIntensity", 0.f)};
            const auto& rf = cs.value("referenceFinish", json::object());
            mat.champs_ref = {
                rf.value("goldMinRoughness", 0.f),
                rf.value("goldFill", 0.f),
                rf.value("mvpGoldFill", 0.f),
                0.f};
        }
        if (is_midas_trim || is_midas_line || is_midas_glow) {
            mat.transparent = true;
            mat.additive = true;
            mat.untoned = true;
            if (is_midas_line) {
                mat.tint = {1.f, 0.72f, 0.38f, mat.tint.w};
            }
            if (is_midas_trim) {
                mat.tint.w = 0.65f;
                mat.midas_mode = {2.f, 0.f, 0.f, 1.f};
            } else if (has_midas_anim) {
                const auto& ma = *midas_anim_it;
                const bool is_red = ma.value("kind", std::string{}) == "red";
                const auto sp = ma.value("speed", std::array<float, 2>{0.f, 0.f});
                const auto tl = ma.value("tile", std::array<float, 2>{1.f, 1.f});
                const auto nsp = ma.value("noiseSpeed", std::array<float, 2>{0.f, 0.f});
                const auto ntl = ma.value("noiseTile", std::array<float, 2>{1.f, 1.f});
                mat.midas_mode = {is_red ? 3.f : 4.f, ma.value("mainPower", 1.f),
                                  std::abs(ma.value("noiseStrength", 0.f)), 1.f};
                mat.midas_params = {sp[0], sp[1], tl[0], tl[1]};
                mat.midas_noise_p = {nsp[0], nsp[1], ntl[0], ntl[1]};
                if (ma.contains("curves") && ma["curves"].is_object()) {
                    const auto read_curve = [&](const char* key, std::vector<Material::MidasKey>& out) {
                        if (ma["curves"].contains(key) && ma["curves"][key].is_array()) {
                            for (const auto& k : ma["curves"][key]) {
                                out.push_back({k.at("Time").get<float>(), k.at("Value").get<float>()});
                            }
                        }
                    };
                    read_curve("Line Scroll", mat.midas_scroll_curve);
                    read_curve("Opacity", mat.midas_opacity_curve);
                }
            }
        } else if (is_midas_env) {
            mat.sigil_env_name = midas_env_name;
            mat.surface.y = optional_float(settings, "envMapIntensity", .5f);
            if (!explicit_emissive.empty()) {
                mat.midas_mode = {1.f, 0.f, 0.f, 1.f};
            }
        }
        const auto glow = has_sigil ? aem
            : has_champs_source ? aem
            : !explicit_emissive.empty() ? explicit_emissive
            : aem_mask ? aem : "";
        const auto alpha_map = optional_string(maps, "alphaMap");
        const auto iri_mask = optional_string(maps, "iridescenceMask");
        const auto champs_logo_map = optional_string(maps, "championsLogo");
        const auto midas_main_map = optional_string(maps, "midasMain");
        const auto midas_noise_map = optional_string(maps, "midasNoise");
        if (!alpha_map.empty() && iri_mask.empty()) {
            mat.glow_mask.x = 3.f;
        } else if (decal_mask) {
            mat.glow_mask.x = 2.f;
        } else if (aem_mask) {
            mat.glow_mask.x = 1.f;
        }
        if (const auto it = settings.find("clipGlow"); it != settings.end() && it->is_object()) {
            mat.has_clip_glow = true;
            mat.glow_mask.x = 1.f; // shines where its own picture is bright
            const auto dark = it->value("tint", std::array<float, 3>{1.f, 1.f, 1.f});
            mat.clip_glow_tint = {dark[0], dark[1], dark[2], 1.f};
            mat.clip_glow = it->value("clips", decltype(mat.clip_glow){});
        }
        const auto team_mask = optional_string(maps, "teamMask",
            optional_string(settings, "teamMask", optional_string(spec, "teamMask")));
        if (!team_mask.empty()) {
            const auto& mask_tex = texture_from(gpu, textures, source_pack, team_mask, false, {0, 0, 0, 255});
            mat.arm_mask = mask_tex.legacy.Get();
            mat.valorant_arm_mask = mask_tex.enhanced();
            const int channel = optional_value(settings, "teamMaskChannel",
                optional_value(spec, "teamMaskChannel", 0));
            mat.arm_mask_info = {static_cast<float>(channel), 1.f, 0.f, 0.f};
        }
        if (const auto iri_it = settings.find("iridescence");
            iri_it != settings.end() && iri_it->is_object()) {
            const auto& iridescence = *iri_it;
            if (optional_value(iridescence, "mode", 1) == 2) {
                mat.iridescence = {optional_float(iridescence, "minU", .77f),
                                   optional_float(iridescence, "maxU", .83f),
                                   optional_float(iridescence, "sheen", .03f), 2.f};
            } else {
                const float intensity = optional_float(iridescence, "intensity", 0.f);
                mat.iridescence = {optional_float(iridescence, "diffuseOffset", 0.f),
                                   optional_float(iridescence, "contrast", 1.f),
                                   intensity, intensity > 0 ? 1.f : 0.f};
            }
        }
        const bool linear_glow = has_sigil || has_champs_source || aem_mask ||
            glow.find("-orm.") != std::string::npos ||
            glow.find("-aem.") != std::string::npos || glow.find("_AEM.") != std::string::npos;
        const std::string slot4 = !champs_logo_map.empty() ? champs_logo_map
            : !midas_main_map.empty() ? midas_main_map
            : maps.contains("liveNoise") ? optional_string(maps, "liveNoise")
            : maps.contains("liveLogo") ? optional_string(maps, "liveLogo")
            : (!alpha_map.empty() && iri_mask.empty() ? alpha_map : iri_mask);
        const std::string slot5 = has_champs_source ? explicit_emissive
            : !midas_noise_map.empty() ? midas_noise_map
            : maps.contains("liveRamp") ? optional_string(maps, "liveRamp")
            : maps.contains("glassEnv") ? optional_string(maps, "glassEnv")
            : maps.contains("fresnelRamp") ? optional_string(maps, "fresnelRamp")
            : optional_string(maps, "iridescenceGradient");
        const std::array<const ViewTexture*, 6> bound{
            &texture_from(gpu, textures, source_pack, color, true, {255, 255, 255, 255}),
            &texture_from(gpu, textures, source_pack, normal, false, {128, 128, 255, 255}),
            &texture_from(gpu, textures, source_pack, orm, false, {255, 255, 255, 255}),
            &texture_from(gpu, textures, source_pack, glow, !linear_glow, {255, 255, 255, 255}),
            &texture_from(gpu, textures, source_pack, slot4, false, {0, 0, 0, 255}),
            &texture_from(gpu, textures, source_pack, slot5, true, {255, 255, 255, 255})};
        for (std::size_t slot = 0; slot < bound.size(); ++slot) {
            mat.textures[slot] = bound[slot]->legacy.Get();
            mat.valorant_textures[slot] = bound[slot]->enhanced();
        }
        // AIMVAL_GAME_SHADER=0 draws the look of the other values, to compare.
        static const bool game_shaders = [] { const auto* v = std::getenv("AIMVAL_GAME_SHADER"); return !v || *v != '0'; }();
        for (const auto& [key, made] : {std::pair{"gameShader", &mat.game}, {"gameShaderAway", &mat.game_away}}) {
            const auto it = settings.find(key);
            if (!game_shaders || it == settings.end() || !it->is_object()) continue;
            try {
                *made = game_shader::Material::load(gpu, *it,
                    [&](const std::string& name) -> std::span<const std::byte> {
                        return blob(source_pack, "aim-viewmodel/" + name).bytes;
                    },
                    [&](const std::string& name, bool srgb) {
                        return texture_from(gpu, textures, source_pack, name, srgb, {255, 255, 255, 255}).enhanced();
                    }, {offsetof(Vertex, position), offsetof(Vertex, tangent), offsetof(Vertex, joints), offsetof(Vertex, weights)});
            } catch (const std::exception& e) {
                av::log(LogLevel::warning, "Game shader of " + mat.name + " not used: " + e.what());
            }
        }
        mat.away_bone = settings.value("awayBone", std::string{});
        if (mat.gun_kind > .5f) {
            constexpr std::array<const char*, 5> keys{
                "surfaceMask", "surfaceInner", "surfaceGradient", "surfaceReflection", "surfaceFlow"};
            for (std::size_t slot = 0; slot < keys.size(); ++slot) {
                const auto name = optional_string(maps, keys[slot]);
                const bool linear = name.find("-mask.") != std::string::npos;
                // Without a picture: black, but a still pattern where pearl paint expects a moving one.
                const std::array<std::uint8_t, 4> none = mat.gun_kind == 3.f && slot == 1
                    ? std::array<std::uint8_t, 4>{255, 255, 255, 255} : std::array<std::uint8_t, 4>{0, 0, 0, 255};
                mat.gun_textures[slot] = texture_from(gpu, textures, source_pack, name, !linear, none).enhanced();
            }
        }
    }
    return result;
}

// Collection sights: the folding optical device upstream mounts on the gun's Reflex bone.
// port: app/site/aim-ads/reflex/device-runtime.mjs:4 (ah, inline device tracks) @91eb5be
struct SightTrack {
    std::size_t count{};
    float duration{};
    std::vector<int> bones;
    std::vector<float> values;

    [[nodiscard]] bool empty() const
    {
        return bones.empty() || count == 0;
    }

    void sample(float time, Pose& pose) const
    {
        if (empty()) {
            return;
        }
        const auto [a, b, alpha] = frames(time, duration, count, false);
        for (std::size_t i = 0; i < bones.size(); ++i) {
            if (bones[i] < 0) {
                continue;
            }
            const auto* x = values.data() + (a * bones.size() + i) * 7;
            const auto* y = values.data() + (b * bones.size() + i) * 7;
            auto& out = pose[static_cast<std::size_t>(bones[i])];
            out.position = glm::mix(glm::vec3{x[0], x[1], x[2]},
                                   glm::vec3{y[0], y[1], y[2]}, alpha);
            auto from = glm::quat{x[6], x[3], x[4], x[5]};
            auto to = glm::quat{y[6], y[3], y[4], y[5]};
            // three.js slerpQuaternions walks the short arc; flip the target when the dot is
            // negative so a sign-flipped export does not spin the wing the long way.
            if (glm::dot(from, to) < 0.f) {
                to = -to;
            }
            out.rotation = glm::normalize(glm::slerp(from, to, alpha));
        }
    }
};

std::optional<SightTrack> read_sight_track(const json& anim, const Rig& rig)
{
    if (!anim.is_object() || !anim.contains("tracks")) {
        return std::nullopt;
    }
    const auto count = anim.at("frames").get<std::size_t>();
    if (!count) {
        return std::nullopt;
    }
    SightTrack track;
    track.count = count;
    track.duration = anim.value("duration", 0.f);
    const auto& tracks = anim.at("tracks");
    track.bones.assign(rig.bind.size(), -1);
    std::vector<int> slots(rig.bind.size(), -1);
    for (std::size_t i = 0; i < rig.bind.size(); ++i) {
        if (tracks.contains(rig.names[i])) {
            track.bones[i] = static_cast<int>(i);
            slots[i] = static_cast<int>(i);
        }
    }
    track.values.assign(count * track.bones.size() * 7, 0.f);
    for (std::size_t i = 0; i < rig.bind.size(); ++i) {
        if (slots[i] < 0) {
            continue;
        }
        const auto& frames_json = tracks.at(rig.names[i]);
        // Each track is one flat array of `frames` seven-float samples.
        if (frames_json.size() != count * 7) {
            throw std::runtime_error("Sight animation frame count mismatch");
        }
        for (std::size_t f = 0; f < count; ++f) {
            auto* out = track.values.data() + (f * track.bones.size() + i) * 7;
            for (std::size_t c = 0; c < 7; ++c) {
                out[c] = frames_json.at(f * 7 + c).get<float>();
            }
        }
    }
    return track;
}

struct SightData {
    av::sight::Route route;
    Rig rig;
    std::string socket_name;
    int socket{-1};
    unsigned vertices{};
    glm::vec3 bind_min{};
    glm::vec3 bind_max{};
    glm::vec3 glow_center{};
    float montage_open{};
    float montage_close{};
    std::optional<SightTrack> open;
    std::optional<SightTrack> idle;
    std::optional<SightTrack> close;
    std::optional<Pose> open_pose;
    glm::vec3 tritium{1.f};
    glm::vec3 reticle_color{1.f};
    std::vector<ViewTexture> views;
    Mesh body;
    Mesh glow;
    Mesh reticle;
};

ViewTexture sight_view(ID3D11Device* gpu, const assets::Pack* source, const std::string& name,
                       bool color)
{
    if (name.empty()) {
        assets::Texture solid;
        solid.format = assets::TextureFormat::rgba8;
        solid.srgb = color;
        solid.mips.push_back({1, 1, {255, 255, 255, 255}});
        return upload(gpu, solid, color, false);
    }
    if (source) {
        const auto found = std::ranges::find(source->images, name, &assets::PackedImage::name);
        if (found != source->images.end()) {
            return upload(gpu, found->texture, color, false);
        }
    }
    throw std::runtime_error("Missing packed sight texture " + name);
}

// Builds the device mesh from the manifest's own vertex layout (one bone per vertex, float
// attributes), which differs from the viewmodel `<part>.mesh` layout.
Mesh sight_mesh(ID3D11Device* gpu, const json& device, std::span<const std::byte> bin,
                const std::vector<Group>& groups)
{
    const auto count = device.at("vertices").get<std::size_t>();
    const auto indices_count = device.at("indices").get<std::size_t>();
    if (!count || count > 65536 || !indices_count ||
        indices_count > UINT_MAX / sizeof(std::uint16_t)) {
        throw std::runtime_error("Invalid sight mesh dimensions");
    }
    const auto& offsets = device.at("offsets");
    const auto section = [&](const char* key, std::size_t bytes) {
        const auto start = offsets.at(key).get<std::size_t>();
        if (start > bin.size() || bytes > bin.size() - start) {
            throw std::runtime_error(std::string("Invalid sight mesh range ") + key);
        }
        return bin.subspan(start, bytes);
    };
    auto positions = section("pos", count * sizeof(glm::vec3));
    auto normals = section("nrm", count * sizeof(glm::vec3));
    auto uvs = section("uv", count * sizeof(glm::vec2));
    auto bones = section("bone", count);
    auto indices = section("idx", indices_count * sizeof(std::uint16_t));
    const auto pos = take<glm::vec3>(positions, count);
    const auto nrm = take<glm::vec3>(normals, count);
    const auto uv = take<glm::vec2>(uvs, count);
    const auto joint = take<std::uint8_t>(bones, count);
    auto index = take<std::uint16_t>(indices, indices_count);
    std::vector<Vertex> vertices;
    vertices.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto& vertex = vertices.emplace_back(pos[i], nrm[i], uv[i],
            std::array<std::uint8_t, 4>{joint[i], 0, 0, 0},
            std::array<std::uint8_t, 4>{255, 0, 0, 0});
        (void)vertex;
    }
    if (std::ranges::any_of(index, [count](auto i) { return i >= count; })) {
        throw std::runtime_error("Invalid sight mesh indices");
    }
    Mesh result;
    result.vertices = buffer(gpu, static_cast<unsigned>(vertices.size() * sizeof(Vertex)),
                             D3D11_BIND_VERTEX_BUFFER, vertices.data());
    result.indices = buffer(gpu, static_cast<unsigned>(index.size() * sizeof(std::uint16_t)),
                            D3D11_BIND_INDEX_BUFFER, index.data());
    result.groups = groups;
    return result;
}

// Kuronami's lens reticle is a plane on the Lens bone (app/site/aim-ads/reflex/kuronami-runtime.mjs:74).
Mesh sight_reticle(ID3D11Device* gpu, const json& data, int lens, const Material& material)
{
    const auto width = data.at("reticle").at("width").get<float>();
    const auto height = data.at("reticle").at("height").get<float>();
    const auto offset_y = data.at("reticle").value("offsetY", 0.f);
    const std::array<glm::vec3, 4> pos{
        glm::vec3{-width * .5f, offset_y - height * .5f, 0.f},
        glm::vec3{width * .5f, offset_y - height * .5f, 0.f},
        glm::vec3{width * .5f, offset_y + height * .5f, 0.f},
        glm::vec3{-width * .5f, offset_y + height * .5f, 0.f}};
    // The three.js plane's v axis is flipped by the material's repeat.y = -1, offset.y = 1.
    const std::array<glm::vec2, 4> uv{glm::vec2{0.f, 1.f}, glm::vec2{1.f, 1.f},
                                      glm::vec2{1.f, 0.f}, glm::vec2{0.f, 0.f}};
    std::vector<Vertex> vertices;
    vertices.reserve(4);
    for (std::size_t i = 0; i < 4; ++i) {
        vertices.emplace_back(pos[i], glm::vec3{0.f, 0.f, 1.f}, uv[i],
            std::array<std::uint8_t, 4>{static_cast<std::uint8_t>(std::max(lens, 0)), 0, 0, 0},
            std::array<std::uint8_t, 4>{255, 0, 0, 0});
    }
    const std::array<std::uint16_t, 6> index{0, 1, 2, 0, 2, 3};
    Mesh mesh;
    mesh.vertices = buffer(gpu, static_cast<unsigned>(vertices.size() * sizeof(Vertex)),
                           D3D11_BIND_VERTEX_BUFFER, vertices.data());
    mesh.indices = buffer(gpu, static_cast<unsigned>(index.size() * sizeof(std::uint16_t)),
                          D3D11_BIND_INDEX_BUFFER, index.data());
    mesh.groups.push_back({0, static_cast<unsigned>(index.size()), material});
    return mesh;
}

// Loads a routed sight device from its packed device files (content/sights/<id>.pack).
std::optional<SightData> load_sight(ID3D11Device* gpu, const assets::Pack& pack,
                                    const assets::Pack* sight_pack, av::sight::Route route)
{
    std::vector<std::byte> json_bytes;
    std::vector<std::byte> bin_bytes;
    const auto read = [&](const std::string& name, std::vector<std::byte>& out) {
        if (sight_pack) {
            const auto packed = std::ranges::find(sight_pack->blobs, name, &assets::PackedBlob::name);
            if (packed != sight_pack->blobs.end()) {
                out = packed->bytes;
                return true;
            }
        }
        const auto local = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
        if (local != pack.blobs.end()) {
            out = local->bytes;
            return true;
        }
        return false;
    };
    if (!read(route.manifest + ".json", json_bytes) || !read(route.binary, bin_bytes)) {
        return std::nullopt;
    }
    const auto* first = reinterpret_cast<const char*>(json_bytes.data());
    const auto data = json::parse(first, first + json_bytes.size());
    const auto& device = data.at("device");
    SightData sight;
    sight.route = std::move(route);
    sight.rig = read_rig(device.at("bones"));
    sight.socket_name = data.value("socket", std::string{});
    if (sight.socket_name.empty()) {
        throw std::runtime_error("Sight manifest has no socket bone");
    }
    sight.vertices = static_cast<unsigned>(device.at("vertices").get<std::size_t>());
    {
        const auto start = device.at("offsets").at("pos").get<std::size_t>();
        const auto bytes = static_cast<std::size_t>(sight.vertices) * sizeof(glm::vec3);
        if (start > bin_bytes.size() || bytes > bin_bytes.size() - start) {
            throw std::runtime_error("Invalid sight position range");
        }
        sight.bind_min = glm::vec3{std::numeric_limits<float>::max()};
        sight.bind_max = glm::vec3{std::numeric_limits<float>::lowest()};
        std::vector<glm::vec3> positions(sight.vertices);
        for (unsigned i = 0; i < sight.vertices; ++i) {
            glm::vec3 p{};
            std::memcpy(&p, bin_bytes.data() + start + static_cast<std::size_t>(i) * sizeof(glm::vec3),
                        sizeof(glm::vec3));
            positions[i] = p;
            sight.bind_min = glm::min(sight.bind_min, p);
            sight.bind_max = glm::max(sight.bind_max, p);
        }
        sight.glow_center = (sight.bind_min + sight.bind_max) * .5f;
        const auto index_offset = device.at("offsets").at("idx").get<std::size_t>();
        const auto index_count = device.at("indices").get<std::size_t>();
        if (index_offset <= bin_bytes.size() && index_count <= bin_bytes.size() - index_offset &&
            index_count % sizeof(std::uint16_t) == 0) {
            std::vector<std::uint16_t> indices(index_count / sizeof(std::uint16_t));
            std::memcpy(indices.data(), bin_bytes.data() + index_offset, index_count);
            for (const auto& group : device.at("groups")) {
                const auto role = group.value("role", group.value("material", std::string{"body"}));
                if (role != "tritium" && role != "emissive") {
                    continue;
                }
                const auto first = group.at("start").get<std::size_t>();
                const auto count = group.at("count").get<std::size_t>();
                glm::vec3 sum{};
                std::size_t used = 0;
                for (std::size_t k = first; k < first + count && k < indices.size(); ++k) {
                    if (indices[k] < positions.size()) {
                        sum += positions[indices[k]];
                        ++used;
                    }
                }
                if (used) {
                    sight.glow_center = sum / static_cast<float>(used);
                }
                break;
            }
        }
    }
    const auto montages = data.value("montages", json::object());
    sight.montage_open = montages.value("open", json::object()).value("duration", 0.f);
    sight.montage_close = montages.value("close", json::object()).value("duration", 0.f);
    const auto anims = data.value("anims", json::object());
    sight.open = read_sight_track(anims.value("open", json::object()), sight.rig);
    sight.idle = read_sight_track(anims.value("openIdle", json::object()), sight.rig);
    sight.close = read_sight_track(anims.value("close", json::object()), sight.rig);
    if (data.contains("openPose") && data.at("openPose").is_array()) {
        Pose pose = sight.rig.bind;
        const auto& rows = data.at("openPose");
        if (rows.size() == pose.size()) {
            for (std::size_t i = 0; i < pose.size(); ++i) {
                const auto row = rows.at(i).get<std::array<float, 7>>();
                pose[i].position = {row[0], row[1], row[2]};
                pose[i].rotation = glm::normalize(glm::quat{row[6], row[3], row[4], row[5]});
            }
        }
        sight.open_pose = std::move(pose);
    }
    if (data.contains("tritium")) {
        const auto& tritium = data.at("tritium");
        const auto b = tritium.at("colorB").get<std::array<float, 3>>();
        sight.tritium = {b[0], b[1], b[2]};
    }
    const auto variant = data.value("variants", json::object());
    if (variant.contains(sight.route.variant)) {
        const auto& entry = variant.at(sight.route.variant);
        if (entry.contains("reticleColor")) {
            const auto c = entry.at("reticleColor").get<std::array<float, 3>>();
            sight.reticle_color = {c[0], c[1], c[2]};
        }
    }
    // Materials. The shared red dot embeds its body map in the device binary; skin rigs carry
    // per variant maps beside the manifest.
    sight.views.reserve(8);
    const auto white = sight_view(gpu, sight_pack, {}, false);
    sight.views.push_back(white);
    auto color_view = white;
    auto normal_view = white;
    auto orm_view = white;
    auto emissive_view = white;
    if (!sight.route.body_texture.empty()) {
        color_view = sight_view(gpu, sight_pack, sight.route.body_texture, true);
        sight.views.push_back(color_view);
    } else if (device.contains("texture")) {
        const auto& spec = device.at("texture");
        const auto offset = spec.at("offset").get<std::size_t>();
        const auto length = spec.at("byteLength").get<std::size_t>();
        if (offset > bin_bytes.size() || length > bin_bytes.size() - offset) {
            throw std::runtime_error("Invalid sight texture range");
        }
        const auto bytes = std::span<const std::byte>(bin_bytes).subspan(offset, length);
        assets::Texture embedded = assets::decode_image(bytes,
            spec.value("mime", std::string{"image/png"}), assets::ImageUsage::color);
        ViewTexture view = upload(gpu, embedded, true, false);
        sight.views.push_back(std::move(view));
        color_view = sight.views.back();
    }
    if (!sight.route.orm_texture.empty()) {
        orm_view = sight_view(gpu, sight_pack, sight.route.orm_texture, false);
        sight.views.push_back(orm_view);
    }
    if (!sight.route.normal_texture.empty()) {
        normal_view = sight_view(gpu, sight_pack, sight.route.normal_texture, false);
        sight.views.push_back(normal_view);
    }
    if (!sight.route.emissive_texture.empty()) {
        emissive_view = sight_view(gpu, sight_pack, sight.route.emissive_texture, true);
        sight.views.push_back(emissive_view);
    }
    const auto bind_views = [&](Material& material, const ViewTexture& color,
                                const ViewTexture& normal, const ViewTexture& orm,
                                const ViewTexture& glow) {
        const std::array<const ViewTexture*, 6> bound{
            &color, &normal, &orm, &glow, &white, &white};
        for (std::size_t slot = 0; slot < bound.size(); ++slot) {
            material.textures[slot] = bound[slot]->legacy.Get();
            material.valorant_textures[slot] = bound[slot]->enhanced();
        }
    };
    float roughness = .52f;
    float metalness = .15f;
    switch (sight.route.device) {
    case av::sight::Device::gaia: roughness = .35f; metalness = .2f; break;
    case av::sight::Device::prime:
    case av::sight::Device::rogue:
    case av::sight::Device::champions: roughness = 1.f; metalness = 1.f; break;
    case av::sight::Device::evori: roughness = 1.f; metalness = .25f; break;
    case av::sight::Device::oni: roughness = .8f; metalness = .3f; break;
    case av::sight::Device::kuronami: roughness = 1.f; metalness = 1.f; break;
    default: break;
    }
    Material body;
    body.values = {1.f, 1.f, roughness, metalness};
    body.surface = {1.f, 0.f, 0.f, 0.f};
    bind_views(body, color_view, normal_view, orm_view, white);
    Material glass = body;
    glass.transparent = true;
    glass.tint = {0.f, 0.f, 0.f, .35f};
    glass.values = {1.f, 1.f, .08f, .1f};
    Material glow;
    glow.surface = {1.f, 0.f, 0.f, 0.f};
    glow.emissive = {sight.tritium.x, sight.tritium.y, sight.tritium.z, 0.f};
    bind_views(glow, white, white, white, emissive_view);
    std::vector<Group> body_groups;
    std::vector<Group> glow_groups;
    for (const auto& group : device.at("groups")) {
        const auto role = group.value("role", group.value("material", std::string{"body"}));
        const Group entry{group.at("start").get<unsigned>(),
                          group.at("count").get<unsigned>(), {}};
        if (role == "tritium" || role == "emissive") {
            auto material = glow;
            glow_groups.push_back({entry.first, entry.count, material});
        } else if (role == "glass") {
            body_groups.push_back({entry.first, entry.count, glass});
        } else if (role == "lens") {
            auto lens = glass;
            if (variant.contains(sight.route.variant) &&
                variant.at(sight.route.variant).contains("lensColor")) {
                const auto c = variant.at(sight.route.variant)
                    .at("lensColor").get<std::array<float, 3>>();
                lens.tint = {c[0], c[1], c[2], .35f};
            }
            body_groups.push_back({entry.first, entry.count, lens});
        } else {
            body_groups.push_back({entry.first, entry.count, body});
        }
    }
    if (!body_groups.empty()) {
        sight.body = sight_mesh(gpu, device, bin_bytes, body_groups);
    }
    if (!glow_groups.empty()) {
        sight.glow = sight_mesh(gpu, device, bin_bytes, glow_groups);
    }
    if (!sight.route.reticle_texture.empty() && data.contains("reticle")) {
        ViewTexture reticle = sight_view(gpu, sight_pack, sight.route.reticle_texture, true);
        sight.views.push_back(reticle);
        Material material = glow;
        material.emissive = {sight.reticle_color.x, sight.reticle_color.y,
                             sight.reticle_color.z, 0.f};
        const std::array<const ViewTexture*, 6> bound{
            &sight.views.back(), &white, &white, &sight.views.back(), &white, &white};
        for (std::size_t slot = 0; slot < bound.size(); ++slot) {
            material.textures[slot] = bound[slot]->legacy.Get();
            material.valorant_textures[slot] = bound[slot]->enhanced();
        }
        const auto lens = sight.rig.index("Lens");
        if (lens >= 0) {
            sight.reticle = sight_reticle(gpu, data, lens, material);
        }
    }
    return sight;
}

// Dev aid: AIMVAL_SIGHT_DIAG=<path> records the loaded device, its bones and its projected
// bounds so a missing sight in a capture can be diagnosed from numbers instead of pixels.
void sight_diag(std::string_view line)
{
    const auto* path = std::getenv("AIMVAL_SIGHT_DIAG");
    if (!path || !*path) {
        return;
    }
    std::ofstream file(path, std::ios::app);
    file << line << '\n';
}

// collection-large-v1: the gun mount with its scale kept and its axes snapped to the nearest view
// axes, so a held pose that leans a few degrees becomes a square side view.
glm::mat4 studio_square(const glm::mat4& mount)
{
    const glm::mat3 basis{mount};
    const float scale = glm::length(basis[0]);
    glm::mat4 out{0};
    bool used[3]{};
    for (int c = 0; c < 3; ++c) {
        int best = 0;
        float size = -1;
        for (int r = 0; r < 3; ++r) {
            if (!used[r] && std::abs(basis[c][r]) > size) {
                size = std::abs(basis[c][r]);
                best = r;
            }
        }
        used[best] = true;
        out[c][best] = basis[c][best] < 0 ? -scale : scale;
    }
    out[3][3] = 1;
    return out;
}

const char* sight_device_name(av::sight::Device device)
{
    switch (device) {
    case av::sight::Device::red_dot: return "red-dot";
    case av::sight::Device::gaia: return "gaia";
    case av::sight::Device::prime: return "prime";
    case av::sight::Device::kuronami: return "kuronami";
    case av::sight::Device::primordium: return "primordium";
    case av::sight::Device::rogue: return "rogue";
    case av::sight::Device::evori: return "evori";
    case av::sight::Device::oni: return "oni";
    case av::sight::Device::champions: return "champions";
    default: return "none";
    }
}

}

struct Viewmodel::Impl {
    struct AgentKit {
        ComPtr<ID3D11Device> device;
        Rig rig;
        Mesh mesh;
        std::unordered_map<std::string, Clip> clips;
        ViewTextures textures;
        std::vector<int> bone_map;
        // raze-hands-v1: Raze's kit mesh is only the Showstopper launcher (no arm vertices).
        // The web keeps the player arms visible and copies the kit pose onto them by bone name
        // (DXHU7cEs.js __aimButterflyJettMap), drawing the launcher on top during clips.
        bool launcher_only{};
        std::vector<int> arms_from_kit;
    };

    struct EvaluatedPose {
        std::vector<glm::mat4> aw;
        std::vector<glm::mat4> kaw;
        std::vector<glm::mat4> gw;
        std::vector<glm::mat4> sw;
        std::vector<glm::mat4> kit_aw;
        std::shared_ptr<const AgentKit> active_kit;
        std::shared_ptr<const AgentKit> local_arms;
        std::vector<glm::mat4> local_aw;
        glm::mat4 mount{1};
        glm::mat4 gun_mount{1};
        float ads{};
        float inspect_progress{-1};
        float inspect_seconds{-1};
        float post_equip_seconds{-1};
        bool idle{};
        unsigned vfx_states{};
        bool sight_visible{};
        bool sight_open{};
        float hh_sight_fade{};
        bool visual_kunai{};
    };

    struct KayoArms {
        ComPtr<ID3D11Device> device;
        Rig rig;
        Mesh mesh;
        ViewTextures textures;
    };

    // port: app/site/next/js/DXHU7cEs.js:5 (bo, melee montage pack) @91eb5be
    struct MeleeMontage {
        Clip arms;
        std::optional<Clip> gun;
        float duration{};
        float blend_in{};
        float blend_out{};
        float loop_start{};
        bool looping{};
    };

    // port: app/site/aim-viewmodel/naru-kami.mjs:10-82 and DXHU7cEs.js:14,109,239 @91eb5be
    struct NaruKami {
        int kunai_bone{-1};
        int katana_bone{-1};
        int root_bone{-1};
        bool start_kunai{false};
        float swap_kunai{.55f};
        float swap_katana{1.22f};
        std::optional<glm::quat> katana_root_flip;
        Clip kunai_idle;
        std::optional<MeleeMontage> to_kunai;
        std::optional<MeleeMontage> to_katana;
        std::optional<MeleeMontage> kunai_inspect;
        std::vector<MeleeMontage> kunai_attacks;
        std::optional<MeleeMontage> kunai_heavy;
    };

    Impl(ID3D11Device* device, const std::filesystem::path& file,
         const std::filesystem::path& root, std::string_view id, bool optional,
         bool* tried_local = nullptr, bool allow_local = true);
    void prepare(const ViewmodelInput& input);
    void load_kayo_arms();
    void load_player_arms(const std::string& name);
    std::shared_ptr<const AgentKit> load_agent_kit(std::string_view kit_name);
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              unsigned width, unsigned height, const ViewmodelInput& input);
    void resize(unsigned width, unsigned height, unsigned samples);

    ComPtr<ID3D11Device> device;
    std::shared_ptr<ShaderSet> shaders;
    std::uint64_t cache_bytes = 256 * 1024;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11PixelShader> opaque_ps; // ps without the alpha test, so hidden pixels are never shaded
    ComPtr<ID3D11PixelShader> emissive_ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11Buffer> bone_buffer;
    std::array<glm::mat4, max_bones> palette;
    void upload_bones(ID3D11DeviceContext* context, std::size_t count);
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11SamplerState> clamped;
    ComPtr<ID3D11SamplerState> valorant_sampler;
    ComPtr<ID3D11SamplerState> valorant_clamped;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11RasterizerState> raster_cull_front;
    ComPtr<ID3D11RasterizerState> raster_cull_back;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11BlendState> additive_blend;
    ComPtr<ID3D11BlendState> light_blend; // one, one: additive parts in an HDR light layer
    ComPtr<ID3D11DepthStencilState> blend_depth;
    ComPtr<ID3D11DepthStencilView> depth;
    // Weapon glow pass (glow.hpp), made on first use; the manifest's "glow" object tunes it.
    std::unique_ptr<ViewmodelGlow> glow_pass;
    std::unique_ptr<game_shader::Layer> game_layer; // made with the first "gameShader" part
    bool glow_failed{};
    glow::Look glow_look;
    bool has_glow_look{}; // the manifest has its own "glow"
    unsigned width{};
    unsigned height{};
    unsigned samples{};
    unsigned anisotropy{};
    glm::mat4 camera;
    glm::mat4 attachment;
    float ads_x{};
    float hip_y{};
    float ads_y{};
    float ads_fire_additive{1.f}; // ads-fire-scale-v1: manifest adsFireAdditive
    float ads_pitch{};
    // headhunter-ads-v1: Headhunter ADS transition, flaps, and sight (DXHU7cEs.js __aimHH).
    struct AdsTransition {
        std::array<Pose, 2> start{};
        std::array<Pose, 2> end{};
        Pose last{};
        Pose from{};
        float previous{0.f};
        int direction{1};
        float changed{-1e9f};
        float last_time{-1e9f};
        bool ready{false};

        void init(const Clip& in_clip, const Clip& out_clip, const Pose& bind) {
            const std::array<const Clip*, 2> pair{&in_clip, &out_clip};
            for (int i = 0; i < 2; ++i) {
                start[i] = bind;
                pair[i]->sample(0.f, false, start[i]);
                end[i] = bind;
                pair[i]->sample(pair[i]->duration, false, end[i]);
            }
            last.assign(bind.size(), {});
            from.assign(bind.size(), {});
            ready = true;
        }

        void apply(float progress, float seconds, const Clip& in_clip, const Clip& out_clip,
                   Pose& bones) {
            if (!ready) return;
            const float value = std::clamp(progress, 0.f, 1.f);
            if (seconds < last_time) {
                previous = value;
                changed = -1e9f;
                for (auto& b : last) { b.position = {}; b.rotation = {1, 0, 0, 0}; }
            }
            last_time = seconds;
            const int next = value > previous + 1e-6f ? 1 : (value < previous - 1e-6f ? -1 : direction);
            if (next != direction) {
                from = last;
                direction = next;
                changed = seconds;
            }
            previous = value;
            if (value <= 0.f || value >= 1.f) {
                for (auto& b : last) { b.position = {}; b.rotation = {1, 0, 0, 0}; }
                return;
            }
            const int index = direction > 0 ? 0 : 1;
            const float u = direction > 0 ? value : 1.f - value;
            const Clip& clip = index ? out_clip : in_clip;
            const Pose saved = bones;
            clip.sample(u * clip.duration, false, bones);
            const float blend = std::clamp((seconds - changed) / .035f, 0.f, 1.f);
            const float smooth = blend * blend * (3.f - 2.f * blend);
            for (std::size_t i = 0; i < bones.size(); ++i) {
                const glm::vec3 base_p = glm::mix(start[index][i].position, end[index][i].position, u);
                const glm::quat base_q = glm::slerp(start[index][i].rotation, end[index][i].rotation, u);
                glm::vec3 dp = bones[i].position - base_p;
                glm::quat dq = glm::normalize(glm::conjugate(base_q) * bones[i].rotation);
                if (smooth < 1.f) {
                    dp = glm::mix(dp, from[i].position, 1.f - smooth);
                    dq = glm::slerp(dq, from[i].rotation, 1.f - smooth);
                }
                last[i].position = dp;
                last[i].rotation = dq;
                bones[i].position = saved[i].position + dp;
                bones[i].rotation = glm::normalize(saved[i].rotation * dq);
                bones[i].scale = saved[i].scale;
            }
        }
    };
    bool is_headhunter{false};
    int hh_r_flap{-1};
    int hh_l_flap{-1};
    AdsTransition chamber_arms_tr, chamber_gun_tr;
    bool chamber_motion{};
    bool tour_intro_ready{};
    std::unique_ptr<HeadhunterSight> hh_sight;
    std::unique_ptr<ReflexSight> reflex_sight;
    int reflex_bone{-1};
    bool reflex_open{false};
    bool reflex_initialized{false};
    float reflex_open_at{-1e9f};
    float reflex_close_at{-1e9f};
    // reflex-housing-lit-v1: housing body drawn with the gun's lit shader.
    ComPtr<ID3D11Buffer> reflex_housing_vb;
    ComPtr<ID3D11ShaderResourceView> reflex_white;
    ComPtr<ID3D11ShaderResourceView> reflex_black;
    bool sight_ready{false};
    glm::vec3 sight_local{0.f};
    // reflex-ads-align-v1: ScopeTarget in gun space (sight open) and the camera view rotation.
    glm::mat4 sight_matrix{1.f};
    glm::quat camera_view_q{1.f, 0.f, 0.f, 0.f};
    float ads_forward_offset_m{0.25f};
    // The skin's own sight, packed as gun bones: opens and closes with the ADS state.
    std::vector<int> own_sight_bones;
    // Figures that visit a skin for one move (manifest "guests"). The clips show and hide
    // them; a level without that move's effects never does.
    struct Guest { int bone{}; bool reload{}, inspect{}; };
    std::vector<Guest> guests;
    bool own_reticle{};
    void update_reflex_state(bool want_open, float seconds)
    {
        if (!reflex_initialized) {
            reflex_initialized = true;
            reflex_open = want_open;
            if (want_open) {
                reflex_open_at = seconds - 0.5f;
            }
        } else if (want_open != reflex_open) {
            if (want_open) {
                reflex_open_at = seconds;
                reflex_close_at = -1e9f;
            } else {
                reflex_close_at = seconds;
            }
            reflex_open = want_open;
        }
    }
    struct SigilOutline {
        struct Vertex { glm::vec3 p; glm::vec3 n; glm::vec2 uv; };
        struct Constants {
            glm::mat4 model_view;
            glm::mat4 projection;
            glm::vec4 color_opacity;
            glm::vec4 params;
        };
        ComPtr<ID3D11Buffer> vertices;
        ComPtr<ID3D11Buffer> indices;
        ComPtr<ID3D11Buffer> constants;
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11RasterizerState> cull_front;
        ComPtr<ID3D11RasterizerState> cull_back;
        ID3D11ShaderResourceView* smoke{};
        ID3D11ShaderResourceView* scroll{};
        unsigned index_count{};
        glm::vec3 color{1.f};
        float near_width{};
        float far_width{};
        float distance_m{.8f};
        float speed{.15f};
    };
    std::optional<SigilOutline> sigil_outline;
    int attach_bone{};
    int dual_left_root{-1};
    int dual_left_attach{-1};
    std::vector<std::uint8_t> dual_left_mask;
    // Imported melee skins can hold parts on other arm bones (gauntlets, gloves, offhand blades).
    // Each mount hangs one branch of the gun rig on an arm bone with the socket's own offset.
    struct MeleeMount {
        int root{-1};
        int bone{-1};
        glm::mat4 socket{1};
        std::vector<std::uint8_t> mask;
    };
    std::vector<MeleeMount> melee_mounts;
    glm::vec3 movement_pivot{};
    glm::vec3 punch_pivot{};
    bool scale_fire_to_interval{};
    bool stock_s0{}, stock_pistol{}, stock_pump{}, marshal_outro{}, bandit_recovery{};
    float per_round_end{-1.f}, per_round_draw{-1.f};
    std::int64_t last_reload_shot{-1};
    av::reload::Timing reload_timing{1, 1, 1};
    bool show_reload_round{};
    std::array<float, 2> magazine_window{};
    std::array<float, 2> spare_window{}, reload_round_window{};
    std::array<float, 2> arm_loop{}, gun_loop{};
    // odin-pins-v1: gun bones the fire clip must not move (DXHU7cEs.js gunIdlePins).
    std::vector<int> gun_idle_pins;
    int muzzle_bone_{-1};
    glm::vec3 muzzle_local_offset_{0.f};
    std::optional<EvaluatedPose> prepared_;
    // Independent clocks for four rotating cosmetic slots. Keep them per viewmodel,
    // so a cached model cannot inherit another skin's shot history.
    struct ShotClocks {
        std::int64_t tick{-1};
        unsigned next{};
        float last_time{-1.f};
        float last_start{-1.f};
        glm::vec4 ages{-1.f};

        void update(const ViewmodelInput& in)
        {
            const float t = in.fire_seconds;
            if (in.hidden || t < 0.f || (in.equip_seconds >= 0.f && in.equip_seconds < t) ||
                (in.reload_seconds >= 0.f && in.reload_seconds < t)) {
                *this = {};
                return;
            }
            if (in.seconds < last_time || (in.fire_tick >= 0 && in.fire_tick < tick)) *this = {};
            const float start = in.seconds - t;
            const bool changed = last_time < 0.f || (in.fire_tick >= 0
                ? in.fire_tick != tick : std::abs(start - last_start) > .002f);
            for (int i = 0; i < 4; ++i)
                if (ages[i] >= 0.f) ages[i] += in.seconds - last_time;
            if (changed) {
                tick = in.fire_tick;
                last_start = start;
                next = (next + 1u) % 4u;
            }
            ages[(next + 3u) % 4u] = t;
            last_time = in.seconds;
        }
    } shot_clocks;
    std::optional<std::array<float, 3>> muzzle_view_pos_;
    std::optional<std::array<float, 3>> ads_reticle_dir_; // ads-crosshair-follow-v1
    // jett-ult-v1: Blade Storm motion and Knife1..Knife5 markers (DXHU7cEs.js blade-storm-montage-motion).
    struct BladeThrowTiming {
        float arms_in{0.f}, arms_out{0.f}, arms_seconds{0.f};
        float knives_in{0.f}, knives_out{0.f}, knives_seconds{0.f};
    };
    struct BladeMotionSpec {
        std::array<BladeThrowTiming, 5> throws{};
        float burst_in{0.f}, burst_out{0.f}, burst_seconds{0.f};
    };
    bool is_bladestorm{false};
    std::optional<BladeMotionSpec> blade_motion;
    std::array<int, 5> knife_bones{-1, -1, -1, -1, -1};
    std::array<std::optional<std::array<float, 3>>, 5> knife_view_pos;
    struct BladeState {
        Pose last_arms, last_gun;
        Pose from_arms, from_gun;
        std::int64_t shot_tick{-1};
        float last_time{-1.f};
        bool transition{false};
    } blade_state;
    Rig arms;
    Rig gun;
    ArmIkRig ik;
    FpGraphState graph_state;
    InspectRestart inspect_restart;
    std::optional<AirCurve> air_jump, air_land;
    float air_enable{};
    GunMotionTuning tuning;
    MeleeAirborneState melee_airborne;
    float breath_blend{0.f};
    float last_seconds{-1.f};
    // equip-ads-cut-v1: DXHU7cEs.js (__aimEquipInterruptedAt/__aimEquipBlendAt/equipAdsWeight).
    float equip_ready_seconds{-1.f};
    float equip_cut_at{-1.f};
    float equip_blend_at{-1e9f};
    Pose equip_cut_arms, equip_cut_gun;
    bool game_lit{}; // a skin with the game's own light or shaders; the others move and glow as they always did
    bool folder_skin{}; // from CustomSkins
    // reload-tail-v1: the last pose of a draw, reload or inspect, which eases into whatever follows. Only when game_lit.
    float reload_last_at{-1e9f};
    Pose reload_last_arms, reload_last_gun;
    std::unordered_map<std::string, Clip> clips;
    std::optional<FpGraph> graph;
    std::optional<FpGraph> locomotion;
    std::optional<MeleeStride> melee_stride;
    std::optional<StockStride> stock_stride;
    StrideCycle stride;
    std::optional<SightData> sight;
    av::sight::OpenState sight_open;
    std::optional<MeleeMontage> melee_inspect;
    bool folder_melee_active{}, folder_actions{}, split_inspect{};
    float intro_seconds{}, loop_seconds{}, phases_seconds{};
    std::vector<MeleeMontage> melee_attacks;
    std::optional<MeleeMontage> melee_heavy;
    std::optional<NaruKami> naru;
    av::melee::Forms other_form; // manifest "otherForm"
    struct Holoflare {
        std::optional<PackedClip> arm_equip, gun_equip;
        std::array<std::optional<MeleeMontage>, 3> attacks;
        std::optional<MeleeMontage> heavy, inspect;
    };
    std::unique_ptr<Holoflare> holoflare;
    struct Champions2021State {
        bool mvp{};
        float inspect_duration{45.f};
        float envelope_rate{60.f};
        std::vector<float> envelope_values;
        float blocked_at{-1e9f};
        float last_time{-1e9f};
        float beat{};
    };
    std::optional<Champions2021State> champs2021;
    std::unique_ptr<NaruKamiFx> naru_fx;
    std::unique_ptr<VandalFx> vandal_fx;
    std::unique_ptr<KogitsuneSim> kogitsune_sim;
    std::unique_ptr<ReaverFx> reaver_fx;
    int gun_root_bone{-1};
    // port: app/site/aim-viewmodel/recon-grip.mjs (createReconGrip)
    struct ReconGrip {
        int clavicle{-1};
        int parent{-1};
        int gun_root{0};
        glm::mat4 reference{1};
        struct Entry {
            int bone{-1};
            Bone rest;
        };
        std::vector<Entry> branch;
        float weight{1.f};
        float last_time{-1.f};
    };
    std::optional<ReconGrip> recon_grip;
    struct EvoriFamiliar {
        Rig rig;
        Mesh mesh;
        std::optional<Clip> reload_clip;
        std::optional<Clip> inspect_clip;
        int mount_bone{0};
    };
    std::optional<EvoriFamiliar> evori_familiar;
    // port: app/site/aim-viewmodel/gun-buddy.mjs @ead0996 (unkwsr/open-aim PR 50)
    struct GunBuddy {
        Rig rig;
        Mesh mesh;
        ViewTextures textures;
        glm::mat4 offset{1};
    };
    struct GunBuddyMount {
        Rig rig;
        Mesh mesh;
        ViewTextures textures;
        glm::vec3 ring_offset{0.f, 0.f, -1.26f};
    };
    int buddy_socket{-1};
    glm::mat4 buddy_socket_local{1};
    std::string buddy_weapon;
    std::string buddy_skin_id;
    std::vector<glm::vec3> buddy_gun_positions;
    std::vector<std::uint16_t> buddy_gun_indices; // the opaque triangles: glass and glow shells hold nothing up
    BuddyClearance buddy_room;
    BuddySwing buddy_swing;
    std::vector<std::filesystem::path> buddy_pack_dirs;
    std::string buddy_id;
    // midnight-variants: -1 not Midnight Jade, 0 misumiiin, 1 original, 2 red, 3 purple, 4 purple aura
    int midnight_style{-1};
    std::vector<float> midnight_part_ids;
    glm::vec2 midnight_z_range{-5.4f, 0.1f};
    glm::vec3 midnight_heart_center{0.f, 0.f, -2.5f};
    std::optional<GunBuddy> buddy;
    std::optional<GunBuddyMount> buddy_mount;
    void load_buddy(const std::string& id);
    void load_buddy_mount();
    std::optional<PackedClip> arm_equip;
    std::optional<PackedClip> gun_equip;
    std::vector<Mesh> meshes;
    // vandal-runtime.mjs (PR 44): rifle reload clips stretched to the gameplay reload time,
    // and the standard AK reload's magazine handoff (createVandalMagazineReload).
    float reload_clip_seconds{-1};
    // DXHU7cEs.js rifleMotion inspectBlendIn/Out; > 0 only for vandalMotion / kuronamiVandalMotion.
    float inspect_blend_in{-1}, inspect_blend_out{-1};
    float inspect_limit{}, inspect_loop_start{}, inspect_cycle{};
    bool sample_inspect_objects{};
    std::vector<float> music_envelope;
    float music_rate{};
    av::custom_skins::Controller controller;
    std::vector<FolderMesh> folder_meshes;
    // vandal-runtime.mjs createVandalStrap: Holo Meridian strap bones (gun rig) and spring state.
    std::vector<int> strap_bones;
    struct Strap {
        bool primed{};
        float at{}, yaw{}, pitch{}, forward{}, right{}, vertical{};
        std::int64_t shot{-1};
        float swing{}, twist{}, swing_speed{}, twist_speed{};
    } strap;
    std::optional<ShotTurn> shot_turn;
    std::optional<PartSpin> part_spin;
    std::optional<PartMoves> part_moves;
    bool cosmetic_reload{};
    int mag_main{-1};
    int mag_spare{-1};
    float mag_fps{};
    bool hide_magazine{};
    bool hide_spare{};
    ViewTextures textures;
    std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> sigil_envs;
    AmbientCube ambient_cube; // the reflection of "gunLight" materials
    bool game_cube_missing{};  // said once
    std::unique_ptr<vfx::System> effects;
    bool own_muzzle{};
    std::optional<vfx::TracerColor> tracer_color;
    // Skin state rules and kill finisher (av/core/skin_state.hpp, docs/SKINS_VFX.md).
    std::shared_ptr<const skin_state::Program> state_program;
    skin_state::Outputs state_out;
    skin_state::MeterState meter_state;
    float meter{}; // this frame's value of the skin's meter
    float held_from{}; // when the gun came into the hand
    float sight_was{}, sight_since{-1.f}; // aiming, and when it or the way back began
    bool sight_in{};
    bool core_locked{}; // the chosen level has no kill effects: a liquid core stays as it is without kills
    std::optional<skin_state::Finisher> finisher;
    struct FinisherOverlay {
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        ComPtr<ID3D11Buffer> constants;
        ComPtr<ID3D11DepthStencilState> no_depth;
        ID3D11ShaderResourceView* texture{};
    };
    std::optional<FinisherOverlay> finisher_overlay;
    void load_skin_state(ID3D11Device* gpu, const assets::Pack& pack, std::string_view id,
                         const json& state, const json& finisher_spec);
    void draw_finisher_overlay(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                               unsigned w, unsigned h, const ViewmodelInput& input);
    // muzzle-port-v1: openVaim stock muzzle particles (aimval 43c1487 + 58e0800).
    std::unique_ptr<MuzzleFlash> muzzle;
    ComPtr<ID3D11DepthStencilState> muzzle_mask, muzzle_mask_alpha;
    std::optional<av::agents::KayoTintTable> tints;
    std::array<std::filesystem::path, 4> kayo_pack_candidates;
    bool kayo_load_attempted{};
    std::shared_ptr<const KayoArms> kayo_arms;
    std::vector<int> kayo_bone_map;
    std::filesystem::path asset_root;
    std::unordered_map<std::string, std::shared_ptr<const AgentKit>> agent_kits;
    std::unordered_set<std::string> agent_kit_attempted;
    std::shared_ptr<finisher::Library> ability_effects;
    std::optional<std::filesystem::path> jett_path;
    std::shared_ptr<const AgentKit> local_player_arms;
    // agent-arms-v1: agent arms share the weapon arm rig (web __aimUsePlayerArms), only the mesh changes.
    struct PlayerArms {
        ComPtr<ID3D11Device> device;
        Mesh mesh;
        ViewTextures textures;
    };
    bool agent_arms_allowed{true};
    std::string player_arms_name;
    bool drew_selected_arms{}; // main pass only, reset before each draw
    std::shared_ptr<const PlayerArms> player_arms;
    std::unordered_map<std::string, std::shared_ptr<const PlayerArms>> player_arms_loaded;
    std::unordered_set<std::string> player_arms_failed;
    [[nodiscard]] const Mesh& arms_mesh(const Mesh& m) const
    {
        return m.arms && player_arms ? player_arms->mesh : m;
    }
};

// agent-arms-v1: port of DXHU7cEs.js __aimLoadPlayerArms + __aimUsePlayerArms. The agent's
// <agent>-player-arms.json/.bin/.png come straight from the web game's aim-viewmodel folder.
void Viewmodel::Impl::load_player_arms(const std::string& name)
{
    player_arms_name = name;
    player_arms.reset();
    local_player_arms.reset();
    if (name.empty() || !agent_arms_allowed || player_arms_failed.contains(name) ||
        (chamber_motion && name == "chamber-player-arms")) {
        return;
    }
    if (name == "jett-player-arms" && jett_path) {
        if (is_bladestorm) return;
        const auto kit = load_agent_kit("jett-kit");
        if (jett_path) local_player_arms = kit;
    } else if (name.ends_with("-player-arms") && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz-") == name.npos) {
        local_player_arms = load_agent_kit(name);
    }
    if (local_player_arms) return;
    if (const auto it = player_arms_loaded.find(name); it != player_arms_loaded.end()) {
        player_arms = it->second;
        return;
    }
    std::vector<std::filesystem::path> dirs{
        asset_root / "aim-viewmodel",
        pack_root(asset_root) / "aim-viewmodel",
        asset_root.parent_path() / "aim-viewmodel",
        asset_root.parent_path() / "original" / "app" / "site" / "aim-viewmodel",
    };
    if (const auto* assets = _wgetenv(L"AIMVAL_ASSETS"); assets && *assets) {
        dirs.insert(dirs.begin(), std::filesystem::path(assets) / "aim-viewmodel");
    }
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.insert(dirs.begin(), std::filesystem::path(upstream) / "site" / "aim-viewmodel");
        dirs.insert(dirs.begin(), std::filesystem::path(upstream) / "app" / "site" / "aim-viewmodel");
    }
    std::error_code ec;
    for (const auto& dir : dirs) {
        const auto json_path = dir / (name + ".json");
        const auto bin_path = dir / (name + ".bin");
        if (!std::filesystem::is_regular_file(json_path, ec)
            || !std::filesystem::is_regular_file(bin_path, ec)) {
            continue;
        }
        try {
            auto manifest = parse(assets::PackedBlob{name + ".json", assets::read_asset_bytes(json_path)});
            const auto bin_bytes = assets::read_asset_bytes(bin_path);
            const auto& spec = manifest.at("arms");
            const auto source = read_rig(spec.at("skeleton"));
            // Web throws when the rigs differ; here we keep the weapon's own arms instead.
            if (source.names != arms.names || source.parents != arms.parents) {
                throw std::runtime_error("agent arm rig does not match the weapon arm rig");
            }
            manifest["offsets"] = json::object({{"arms.mesh", json::array({0, bin_bytes.size()})}});
            assets::Pack mem_pack;
            if (spec.contains("texture") && spec.at("texture").is_string()) {
                const auto tex_name = spec.at("texture").get<std::string>();
                const auto tex_path = dir / tex_name;
                if (std::filesystem::is_regular_file(tex_path, ec)) {
                    mem_pack.images.push_back({"aim-viewmodel/" + tex_name,
                        assets::decode_image(assets::read_asset_bytes(tex_path), tex_name,
                                             assets::ImageUsage::color)});
                }
            }
            auto loaded = std::make_shared<PlayerArms>();
            loaded->device = device;
            const auto mats = materials_from(device.Get(), loaded->textures, mem_pack, spec,
                                             json::array({json::object()}), true);
            loaded->mesh = mesh(device.Get(), manifest, bin_bytes, "arms", arms, true, mats);
            player_arms_loaded.emplace(name, loaded);
            player_arms = std::move(loaded);
            return;
        } catch (const std::exception& exception) {
            av::log(LogLevel::warning, "agent arms " + name + " unavailable: " + exception.what());
            break;
        }
    }
    player_arms_failed.insert(name);
}

std::shared_ptr<const Viewmodel::Impl::AgentKit> Viewmodel::Impl::load_agent_kit(std::string_view kit_name)
{
    const std::string key(kit_name);
    if (const auto it = agent_kits.find(key); it != agent_kits.end()) {
        return it->second;
    }
    if (agent_kit_attempted.contains(key)) {
        return nullptr;
    }
    agent_kit_attempted.insert(key);
    const bool body = key.ends_with("-player-arms");
    const auto local = body ? FileLayers::upward(asset_root).resolve("content/aim-viewmodel/" + key + ".pack")
                            : key == "jett-kit" ? jett_path : std::nullopt;
    if (local) {
        try {
            // Share the GPU buffers across buy slots. Bone indices depend on the weapon's rig.
            using Key = std::tuple<ID3D11Device*, std::filesystem::path, std::vector<std::string>>;
            static AssetFlight<Key, const AgentKit> cache;
            auto kit_resource = cache.get(Key{device.Get(), *local, arms.names}, [&] {
                const auto imported = assets::read_pack(*local);
                const std::string kit = "aim-viewmodel/" + key;
                const auto data = parse(blob(imported, kit + ".json"));
                const auto& spec = data.at("arms");
                auto loaded = std::make_shared<AgentKit>();
                loaded->device = device;
                loaded->rig = read_rig(spec.at("skeleton"));
                const auto mats = materials_from(device.Get(), loaded->textures, imported, spec,
                                                 spec.value("overrides", json::array({json::object()})), true);
                const auto& bytes = blob(imported, kit + ".bin").bytes;
                loaded->mesh = mesh(device.Get(), data, bytes, "arms", loaded->rig, true, mats);
                for (const auto& [name, clip] : data.at("anims").items()) {
                    loaded->clips.emplace(name, read_clip(clip, section(data, bytes, name + ".anim"), loaded->rig));
                }
                loaded->bone_map = map_arm_bones(loaded->rig, arms);
                return loaded;
            }, "arms");
            agent_kits.emplace(key, kit_resource);
            return kit_resource;
        } catch (const std::exception& e) {
            av::log(LogLevel::warning, "Local " + key + " unavailable: " + e.what());
            if (!body) jett_path.reset();
        }
    }
    if (body) return nullptr;
    std::vector<std::filesystem::path> dirs{
        asset_root / "aim-viewmodel",
        pack_root(asset_root) / "aim-viewmodel",
        asset_root.parent_path() / "aim-viewmodel",
        asset_root.parent_path() / "original" / "app" / "site" / "aim-viewmodel",
    };
    // jett-neon-hands-v1: kits live in the web game's folder (AIMVAL_UPSTREAM), like agent arms.
    if (const auto* assets = _wgetenv(L"AIMVAL_ASSETS"); assets && *assets) {
        dirs.insert(dirs.begin(), std::filesystem::path(assets) / "aim-viewmodel");
    }
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.insert(dirs.begin(), std::filesystem::path(upstream) / "site" / "aim-viewmodel");
        dirs.insert(dirs.begin(), std::filesystem::path(upstream) / "app" / "site" / "aim-viewmodel");
    }
    std::error_code ec;
    for (const auto& dir : dirs) {
        const auto json_path = dir / (key + ".json");
        const auto bin_path = dir / (key + ".bin");
        if (!std::filesystem::is_regular_file(json_path, ec)
            || !std::filesystem::is_regular_file(bin_path, ec)) {
            continue;
        }
        try {
            static std::mutex kit_mutex;
            static std::unordered_map<ID3D11Device*,
                std::unordered_map<std::filesystem::path, std::weak_ptr<const AgentKit>>> kit_cache;
            const auto canon = std::filesystem::weakly_canonical(json_path, ec);
            const auto& cache_key = ec ? json_path : canon;
            const std::lock_guard lock(kit_mutex);
            auto& cached = kit_cache[device.Get()][cache_key];
            if (auto existing = cached.lock()) {
                agent_kits.emplace(key, existing);
                return existing;
            }
            const auto manifest = parse(assets::PackedBlob{key + ".json", assets::read_asset_bytes(json_path)});
            const auto bin_bytes = assets::read_asset_bytes(bin_path);
            const auto& spec = manifest.at("arms");
            assets::Pack mem_pack;
            if (spec.contains("texture") && spec.at("texture").is_string()) {
                const auto tex_name = spec.at("texture").get<std::string>();
                auto tex_path = dir / tex_name;
                // jett-neon-hands-v1: jett-kit.json names jett.arms.png, which the web game does
                // not ship; its Jett arms texture is the one jett-player-arms.json uses.
                if (!std::filesystem::is_regular_file(tex_path, ec) && tex_name == "jett.arms.png") {
                    tex_path = dir / "blackmarket-butterfly-jett-arms.png";
                }
                if (std::filesystem::is_regular_file(tex_path, ec)) {
                    const auto img_bytes = assets::read_asset_bytes(tex_path);
                    mem_pack.images.push_back({
                        "aim-viewmodel/" + tex_name,
                        assets::decode_image(img_bytes, tex_name, assets::ImageUsage::color),
                    });
                }
            }
            auto loaded = std::make_shared<AgentKit>();
            loaded->device = device;
            loaded->rig = read_rig(spec.at("skeleton"));
            const auto parts = manifest.value("kind", std::string{}) == "hush" && spec.contains("materials")
                ? spec.at("materials") : json::array({json::object()});
            const auto mats = materials_from(device.Get(), loaded->textures, mem_pack, spec, parts, true);
            loaded->mesh = mesh(device.Get(), manifest, bin_bytes, "arms", loaded->rig, true, mats);
            if (manifest.contains("anims") && manifest.at("anims").is_object()) {
                for (const auto& [anim_name, anim_spec] : manifest.at("anims").items()) {
                    const auto anim_key = anim_name + ".anim";
                    if (manifest.at("offsets").contains(anim_key)) {
                        loaded->clips.emplace(anim_name,
                            read_clip(anim_spec, section(manifest, bin_bytes, anim_key), loaded->rig));
                    }
                }
            }
            loaded->bone_map = map_arm_bones(loaded->rig, arms);
            loaded->launcher_only = manifest.value("kind", std::string{}) == "raze";
            if (loaded->launcher_only) {
                loaded->arms_from_kit = map_arm_bones(arms, loaded->rig);
            }
            cached = loaded;
            agent_kits.emplace(key, loaded);
            return loaded;
        } catch (const std::exception& ex) {
            av::log(LogLevel::warning, std::string("Agent kit ") + key + " unavailable: " + ex.what());
        }
    }
    return nullptr;
}

// port: app/site/aim-viewmodel/gun-buddy.mjs (build, clearanceOffset, createGunBuddy) @ead0996
void Viewmodel::Impl::load_buddy(const std::string& id)
{
    buddy_id = id;
    midnight_style = id == "midnight" ? 0
        : id == "midnight-original" ? 1
        : id == "midnight-red" ? 2
        : id == "midnight-purple" ? 3
        : id == "midnight-purple-aura" ? 4 : -1;
    // Testing aid until the menu offers the variations.
    if (midnight_style == 0) {
        if (const char* env = std::getenv("AIMVAL_MIDNIGHT_STYLE")) {
            const std::string_view v(env);
            midnight_style = v == "original" ? 1 : v == "red" ? 2 : v == "purple" ? 3 : v == "purple-aura" ? 4 : 0;
        }
    }
    // All variations share the one Midnight Jade pack.
    const std::string asset_id = midnight_style >= 0 ? std::string("midnight") : id;
    midnight_part_ids.clear();
    midnight_z_range = {-5.4f, 0.1f};
    midnight_heart_center = {0.f, 0.f, -2.5f};
    buddy.reset();
    buddy_mount.reset();
    if (id.empty() || id == "none" || buddy_socket < 0) {
        return;
    }
    std::optional<assets::Pack> pack;
    std::error_code error;
    for (const auto& dir : buddy_pack_dirs) {
        const auto candidate = dir / (asset_id + ".pack");
        if (std::filesystem::is_regular_file(candidate, error)) {
            pack = assets::read_pack(candidate);
            break;
        }
    }
    if (!pack) {
        av::log(LogLevel::warning, "Gun buddy pack missing: " + id);
        return;
    }
    try {
        const auto stem = "aim-viewmodel/gun-buddy-" + asset_id;
        auto data = parse(blob(*pack, stem + ".json"));
        const auto& bin = blob(*pack, stem + ".bin").bytes;
        // The buddy export lists only the mesh start ("mesh": [0]); section() needs [start, size].
        if (auto& range = data.at("offsets").at("mesh"); range.size() == 1) {
            range.push_back(bin.size() - range.at(0).get<std::size_t>());
        }
        // Material slots: pbr body, additive glow ring, masked coin decal (gun-buddy.mjs build).
        json overrides = json::array();
        for (const auto& slot : data.at("materials")) {
            const auto type = slot.value("type", std::string{"pbr"});
            const auto tint = slot.contains("tint") ? slot.at("tint") : json::array({1, 1, 1});
            const json color = json::array({tint.at(0), tint.at(1), tint.at(2), 1});
            if (type == "glow") {
                overrides.push_back({{"name", "buddy:glow"}, {"unlitColor", tint}, {"additive", true}});
            } else if (type == "decal") {
                const auto map = slot.value("color", std::string{});
                overrides.push_back({{"name", "buddy:decal"}, {"colorMap", map},
                    {"materialMaps", {{"alphaMap", map}}}, {"alphaCutoff", .4f},
                    {"baseColorFactor", color}, {"roughness", .4f}, {"metalness", .6f}});
            } else {
                // midnight-locket-v2: honor per-slot roughness/metalness/emissive/alphaMode when authored.
                json mat = {{"name", slot.value("name", std::string{"buddy:body"})},
                    {"colorMap", slot.value("color", std::string{})},
                    {"normalMap", slot.value("normal", std::string{})},
                    {"ormMap", slot.value("orm", std::string{})},
                    {"baseColorFactor", color},
                    {"roughness", slot.value("roughness", .3f)},
                    {"metalness", slot.value("metalness", .3f)},
                    {"envMapIntensity", slot.value("envMapIntensity", 1.5f)}};
                if (const auto em = slot.value("emissive", std::string{}); !em.empty()) {
                    mat["emissiveMap"] = em; mat["materialMaps"] = {{"emissiveMap", em}};
                    mat["emissiveFactor"] = slot.value("emissiveFactor", json::array({1.f, 1.f, 1.f}));
                }
                if (slot.contains("alphaMode")) {
                    mat["alphaMode"] = slot.at("alphaMode");
                }
                if (slot.contains("alphaCutoff")) {
                    mat["alphaCutoff"] = slot.at("alphaCutoff");
                }
                overrides.push_back(std::move(mat));
                if (asset_id == "midnight") {
                    const auto part = slot.value("part", std::string{"clasp"});
                    float pid = 0.f;
                    if (part == "bezel") pid = 1.f;
                    else if (part == "crystal") pid = 2.f;
                    else if (part == "waves") pid = 3.f;
                    else if (part == "glass") pid = 4.f;
                    else if (part == "shards") pid = 5.f;
                    else if (part == "heart_bezel") pid = 6.f;
                    else if (part == "chevron") pid = 7.f;
                    midnight_part_ids.push_back(pid);
                }
            }
        }
        auto& b = buddy.emplace();
        b.rig = read_rig(data.at("skeleton"));
        const auto mats = materials_from(device.Get(), b.textures, *pack, json::object(), overrides);
        b.mesh = mesh(device.Get(), data, bin, "mesh", b.rig, false, mats);
        if (asset_id == "midnight" && data.contains("midnightMeta") && data.at("midnightMeta").is_object()) {
            const auto& mm = data.at("midnightMeta");
            midnight_z_range = {mm.value("crystalZMin", -5.4f), mm.value("crystalZMax", 0.1f)};
            if (mm.contains("heartCenter") && mm.at("heartCenter").is_array() && mm.at("heartCenter").size() >= 3) {
                midnight_heart_center = {mm.at("heartCenter").at(0).get<float>(),
                    mm.at("heartCenter").at(1).get<float>(), mm.at("heartCenter").at(2).get<float>()};
            }
        }

        // ATTACH: 90 degree twist around the socket's vertical axis so the coin faces the camera.
        const glm::quat attach_q = quaternion({0.f, 0.f, -0.70710678f, 0.70710678f});
        static const std::unordered_map<std::string_view, glm::vec3> weapon_offsets{
            {"classic", {1, 0, 0}}, {"bandit", {1, 0, 0}}, {"ghost", {0, 1, 0}},
            {"stinger", {0, .5f, 0}}, {"spectre", {0, .5f, 0}}, {"bucky", {0, 1, 0}},
            {"judge", {0, 1.5f, 0}}, {"bulldog", {0, 1, 0}}, {"guardian", {0, 1.5f, 0}},
            {"phantom", {0, .5f, 0}}, {"marshal", {0, 1, 0}}, {"outlaw", {0, 1.5f, 0}},
            {"ares", {0, .5f, 0}}, {"odin", {0, 1.5f, 0}}};
        const auto woff_it = weapon_offsets.find(buddy_weapon);
        const glm::vec3 woff = woff_it == weapon_offsets.end() ? glm::vec3{0} : woff_it->second;

        // clearanceOffset: push the charm out of skins whose body is wider than the base gun.
        glm::vec3 extra{0};
        auto buddy_data = section(data, bin, "mesh");
        const auto buddy_positions =
            take<glm::vec3>(buddy_data, data.at("mesh").at("verts").get<std::size_t>());
        if (!buddy_gun_positions.empty()) {
            const auto socket_world = gun.world(gun.bind)[static_cast<std::size_t>(buddy_socket)];
            const glm::vec3 sp{socket_world[3]};
            const glm::quat sq = glm::normalize(glm::quat_cast(glm::mat3(socket_world)));
            const glm::vec3 off_pos = sp + sq * woff;
            const glm::quat off_q = sq * attach_q;
            glm::vec3 bmn{std::numeric_limits<float>::max()}, bmx{-std::numeric_limits<float>::max()};
            for (const auto& v : buddy_positions) {
                const auto w = off_pos + off_q * v;
                bmn = glm::min(bmn, w);
                bmx = glm::max(bmx, w);
            }
            float lmin = std::numeric_limits<float>::max(), lmax = -lmin;
            for (const auto& g : buddy_gun_positions) {
                const float dx = g.x - sp.x, dz = g.z - sp.z;
                if (dx * dx + dz * dz > 36.f) continue;
                lmin = std::min(lmin, g.y);
                lmax = std::max(lmax, g.y);
            }
            const float sign = lmin <= lmax ? (sp.y >= (lmin + lmax) * .5f ? 1.f : -1.f) : 1.f;
            const float pad = .5f;
            float surf = sign > 0 ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
            bool found = false;
            for (const auto& g : buddy_gun_positions) {
                if (g.x < bmn.x - pad || g.x > bmx.x + pad || g.z < bmn.z - pad || g.z > bmx.z + pad) continue;
                if (sign > 0 ? g.y > surf : g.y < surf) surf = g.y;
                found = true;
            }
            if (found) {
                const float margin = .6f;
                const float inner = sign > 0 ? bmn.y : bmx.y;
                const float push = sign > 0 ? surf + margin - inner : inner - (surf - margin);
                if (push > .0001f) {
                    extra = glm::inverse(sq) * glm::vec3{0, sign, 0} * push;
                }
            }
        }
        b.offset = glm::translate(glm::mat4{1}, woff + extra) * glm::mat4_cast(attach_q);
        if (id == "immortal" || id == "radiant") {
            load_buddy_mount();
        }
        buddy_room = {};
        buddy_swing.reset();
        if (buddy_mount && !buddy_gun_indices.empty()) {
            const auto ring_world = buddy_mount->rig.world(buddy_mount->rig.bind);
            const int ring = buddy_mount->rig.index("Ring");
            const glm::mat4 hook = ring >= 0 ? ring_world[static_cast<std::size_t>(ring)]
                                             : glm::translate(glm::mat4{1}, buddy_mount->ring_offset);
            (void)take<std::array<std::byte, 20>>(buddy_data, buddy_positions.size()); // normals and uv
            const auto joints = take<std::array<std::uint8_t, 4>>(buddy_data, buddy_positions.size());
            std::vector<std::uint8_t> spins(joints.size());
            std::ranges::transform(joints, spins.begin(),
                [](const auto& j) { return static_cast<std::uint8_t>(j[0] == 2); });
            buddy_room = buddy_clearance({buddy_gun_positions, buddy_gun_indices},
                gun.world(gun.bind)[static_cast<std::size_t>(buddy_socket)], hook, buddy_positions, spins);
        }
    } catch (const std::exception& exception) {
        buddy.reset();
        buddy_mount.reset();
        av::log(LogLevel::warning, "Gun buddy " + id + " unavailable: " + exception.what());
    }
}

void Viewmodel::Impl::load_buddy_mount()
{
    try {
        const auto layers = FileLayers::from_content(asset_root);
        const auto cfg_path = layers.resolve("aim-viewmodel/buddy-mounts.json");
        if (!cfg_path) {
            return;
        }
        const auto cfg = read_json(*cfg_path);
        const json* entry = nullptr;
        if (const auto skins_it = cfg.find("skins");
            skins_it != cfg.end() && skins_it->is_object() && !buddy_skin_id.empty()) {
            if (const auto hit = skins_it->find(buddy_skin_id);
                hit != skins_it->end() && hit->is_object()) {
                entry = &*hit;
            }
        }
        if (!entry) {
            if (const auto def_it = cfg.find("default");
                def_it != cfg.end() && def_it->is_object()) {
                entry = &*def_it;
            }
        }
        if (!entry) {
            return;
        }
        const auto mesh_id = entry->value("mesh", std::string{});
        if (mesh_id.empty()) {
            return;
        }
        const auto stem = "aim-viewmodel/buddy-mounts/" + mesh_id;
        const auto json_path = layers.resolve(stem + ".json");
        const auto bin_path = layers.resolve(stem + ".bin");
        if (!json_path || !bin_path) {
            return;
        }
        const auto manifest = read_json(*json_path);
        const auto bin_bytes = assets::read_asset_bytes(*bin_path);
        assets::Pack mem_pack;
        const auto load_tex = [&](const std::string& rel, assets::ImageUsage usage) {
            if (rel.empty()) {
                return;
            }
            const auto key = "aim-viewmodel/" + rel;
            if (std::ranges::any_of(mem_pack.images, [&](const auto& img) { return img.name == key; })) {
                return;
            }
            if (const auto p = layers.resolve(key)) {
                mem_pack.images.push_back({key, assets::decode_image(
                    assets::read_asset_bytes(*p), p->filename().string(), usage)});
            }
        };
        const auto mat_overrides = entry->value("materials", json::array({json::object()}));
        for (const auto& mat : mat_overrides) {
            if (!mat.is_object()) {
                continue;
            }
            load_tex(mat.value("colorMap", std::string{}), assets::ImageUsage::color);
            load_tex(mat.value("emissiveMap", std::string{}), assets::ImageUsage::color);
            load_tex(mat.value("normalMap", std::string{}), assets::ImageUsage::linear);
            load_tex(mat.value("ormMap", std::string{}), assets::ImageUsage::linear);
            // buddy-mount-material-v1: VALORANT AEM/MRS ride in materialMaps (kuronamiMaps "packed").
            if (const auto maps = mat.find("materialMaps"); maps != mat.end() && maps->is_object()) {
                for (const auto& [key, value] : maps->items()) {
                    if (value.is_string()) {
                        load_tex(value.get<std::string>(), key == "map" || key == "emissiveMap"
                            ? assets::ImageUsage::color : assets::ImageUsage::linear);
                    }
                }
            }
        }
        auto& bm = buddy_mount.emplace();
        bm.rig = read_rig(manifest.at("skeleton"));
        if (const auto ro = manifest.find("ringOffsetCm"); ro != manifest.end() && ro->is_array() && ro->size() >= 3) {
            bm.ring_offset = {ro->at(0).get<float>(), ro->at(1).get<float>(), ro->at(2).get<float>()};
        }
        const auto mats = materials_from(device.Get(), bm.textures, mem_pack, json::object(), mat_overrides);
        bm.mesh = mesh(device.Get(), manifest, bin_bytes, "mesh", bm.rig, false, mats);
    } catch (const std::exception& exception) {
        buddy_mount.reset();
        av::log(LogLevel::warning, "Gun buddy mount unavailable: " + std::string(exception.what()));
    }
}

void Viewmodel::Impl::load_kayo_arms()
{
    kayo_load_attempted = true;
    std::error_code error;
    for (const auto& candidate : kayo_pack_candidates) {
        if (candidate.empty() || !std::filesystem::is_regular_file(candidate, error)) {
            continue;
        }
        const auto canonical = std::filesystem::weakly_canonical(candidate, error);
        const auto& path = error ? candidate : canonical;
        try {
            // Share uploads while a viewmodel owns them. Static storage must not keep a
            // D3D device alive past renderer and latency shutdown.
            static std::mutex cache_mutex;
            static std::unordered_map<ID3D11Device*, std::unordered_map<
                std::filesystem::path, std::weak_ptr<const KayoArms>>> cache;
            const std::lock_guard lock(cache_mutex);
            auto& cached = cache[device.Get()][path];
            kayo_arms = cached.lock();
            if (!kayo_arms) {
                auto loaded = std::make_shared<KayoArms>();
                loaded->device = device;
                const auto pack = assets::read_pack(path);
                const auto stem = "aim-viewmodel/" + candidate.stem().string();
                const auto manifest = parse(blob(pack, stem + ".json"));
                const auto& spec = manifest.at("arms");
                loaded->rig = read_rig(spec.at("skeleton"));
                const auto materials = materials_from(device.Get(), loaded->textures, pack, spec,
                                                      json::array({json::object()}), true);
                loaded->mesh = mesh(device.Get(), manifest, blob(pack, stem + ".bin").bytes,
                                    "arms", loaded->rig, true, materials);
                kayo_arms = std::move(loaded);
                cached = kayo_arms;
            }
            kayo_bone_map = map_arm_bones(kayo_arms->rig, arms);
            return;
        } catch (const std::exception& exception) {
            kayo_arms.reset();
            av::log(LogLevel::warning, std::string("KAY/O arms unavailable: ") + exception.what());
        }
    }
}

Viewmodel::Impl::Impl(ID3D11Device* gpu, const std::filesystem::path& file,
                      const std::filesystem::path& root, std::string_view id, bool optional,
                      bool* tried_local, bool allow_local)
    : device(gpu), asset_root(root)
{
    // agent-arms-v1: web keeps Damascus Karambit's own arms for every agent.
    agent_arms_allowed = id != "damascus-karambit";
    if (av::agents::find_kayo_tints_file(root)) {
        tints = av::agents::load_kayo_tints(root);
    }
    const auto* custom = av::custom_skins::find(id);
    const auto stem = "aim-viewmodel/" + (custom ? custom->base_id : std::string(id));
    const bool material_fx = optional && custom && custom->has('s');
    if (material_fx) controller.load(*custom, shader);
    const bool sheets_fx = material_fx && !controller.sheets.empty();
    if (allow_local) jett_path = FileLayers::upward(root).resolve("content/aim-viewmodel/jett-kit.pack");
    const bool local_blades = !custom && id == "bladestorm" && jett_path.has_value();
    if (tried_local) *tried_local = local_blades;
    // Plain packs pass through read_skin_pack, but only up to its size limit for compressed skins.
    const auto pack_start = std::chrono::steady_clock::now();
    auto pack = local_blades ? assets::read_pack(*jett_path) :
        !custom && std::filesystem::file_size(file) > 512u * 1024u * 1024u
        ? assets::read_pack(file) : assets::read_skin_pack(file);
    if (custom && custom->has('D') && custom->has('P')) {
        auto delta = assets::read_skin_pack(custom->overlay / "viewmodel/override.pack");
        // Keep the base namespace so inherited clips and texture references still resolve.
        const auto merge = [](auto& target, auto& changes) {
            std::map<std::string, std::size_t> slots;
            for (std::size_t i = 0; i < target.size(); ++i) slots.emplace(target[i].name, i);
            for (auto& item : changes) {
                auto [it, added] = slots.emplace(item.name, target.size());
                if (added) target.push_back(std::move(item));
                else target[it->second] = std::move(item);
            }
        };
        merge(pack.blobs, delta.blobs);
        merge(pack.images, delta.images);
    }
    load_times.pack += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pack_start).count();
    // Conservative weight: uploaded pixels plus mips, retained mesh/animation data and GPU buffers.
    // Shared textures can be counted in more than one viewmodel; prefer early eviction over overflow.
    for (const auto& im : pack.images)
        for (const auto& level : im.texture.mips)
            cache_bytes += level.bytes.size() * (im.texture.mips.size()==1 ? 4ULL : 3ULL) / 3;
    for (const auto& b : pack.blobs) cache_bytes += 2ULL * b.bytes.size();
    auto manifest = parse(blob(pack, stem + ".json"));
    if (custom && manifest.contains("inspectTimeline")) {
        const auto& timeline = manifest.at("inspectTimeline");
        inspect_limit = timeline.at("inspectDuration").get<float>();
        inspect_loop_start = timeline.at("inspectLoopStart").get<float>();
        inspect_cycle = timeline.at("inspectCycle").get<float>();
        if (!(inspect_cycle > inspect_loop_start && inspect_loop_start >= 0.f))
            throw std::runtime_error("Invalid folder inspect cycle");
        if (sheets_fx && timeline.contains("musicEnvelope")) {
            const auto& env = timeline.at("musicEnvelope");
            music_envelope = env.at("values").get<std::vector<float>>();
            music_rate = std::clamp(env.at("rate").get<float>(), 0.f, 10000.f);
        }
    }
    const auto& payload = blob(pack, stem + ".bin").bytes;
    if (payload.size() == 1205380 &&
        (id == "vct-2026-sigil-green" || id == "vct-2026-sigil-purple-red")) {
        // These f74986c binaries omit the gun tangent and aura blocks listed in the manifest.
        auto& offsets = manifest.at("offsets");
        const auto arms_start = offsets.at("arms.mesh").at(0).get<std::size_t>();
        const auto omitted = offsets.at("gun.tangents").at(1).get<std::size_t>() +
                             offsets.at("gunAura.mesh").at(1).get<std::size_t>();
        offsets.erase("gun.tangents");
        offsets.erase("gunAura.mesh");
        manifest.at("gun").erase("tangentOffset");
        for (auto& range : offsets) {
            const auto start = range.at(0).get<std::size_t>();
            if (start >= arms_start) {
                range.at(0) = start - omitted;
            }
        }
    }
    const auto& gun_spec = manifest.at("gun");
    arms = read_rig(manifest.at("arms").at("skeleton"));
    gun = read_rig(gun_spec.at("skeleton"));
    if(optional && custom && custom->has('g')){
        try {
            const auto list=read_json(custom->asset("effects/meshes.json"));
            const auto& names=list.at("meshes");
            if(list.at("version")==1 && names.is_array() && names.size()<=16){
                for(const auto& key:names){
                    try { folder_meshes.emplace_back(gpu,*custom,gun,key.get<std::string>()); }
                    catch(const std::exception& e){ log(LogLevel::warning,std::string("Skipping AVFX mesh: ")+e.what()); }
                }
            }
        } catch(const std::exception& e){ log(LogLevel::warning,std::string("Skipping AVFX list: ")+e.what()); }
    }
    ik = find_arm_ik_rig(arms);
    const auto& attach = manifest.at("attach");
    attach_bone = arms.index(attach.at("bone").get<std::string>());
    if (attach_bone < 0) {
        throw std::runtime_error("Missing viewmodel attachment bone");
    }
    if (const auto dual_it = manifest.find("dualMelee");
        dual_it != manifest.end() && dual_it->is_object()) {
        dual_left_root = gun.index(dual_it->at("leftRoot").get<std::string>());
        dual_left_attach = arms.index(dual_it->at("leftAttachBone").get<std::string>());
        if (dual_left_root >= 0 && dual_left_attach >= 0) {
            dual_left_mask.assign(gun.parents.size(), 0);
            dual_left_mask[static_cast<std::size_t>(dual_left_root)] = 1;
            for (std::size_t i = 0; i < gun.parents.size(); ++i) {
                const int parent = gun.parents[i];
                if (parent >= 0 && dual_left_mask[static_cast<std::size_t>(parent)]) {
                    dual_left_mask[i] = 1;
                }
            }
        }
    }
    if (const auto mounts = manifest.find("meleeMounts");
        mounts != manifest.end() && mounts->is_array()) {
        for (const auto& spec : *mounts) {
            MeleeMount mount;
            mount.root = gun.index(spec.at("root").get<std::string>());
            mount.bone = arms.index(spec.at("bone").get<std::string>());
            if (mount.root < 0 || mount.bone < 0) {
                throw std::runtime_error("Melee mount names a missing bone");
            }
            const auto offset = spec.value("t", std::array<float, 3>{});
            mount.socket = glm::translate(glm::mat4{1}, {offset[0], offset[1], offset[2]}) *
                glm::mat4_cast(quaternion(vector4(spec.at("q"))));
            mount.mask.assign(gun.parents.size(), 0);
            mount.mask[static_cast<std::size_t>(mount.root)] = 1;
            for (std::size_t i = 0; i < gun.parents.size(); ++i) {
                const int parent = gun.parents[i];
                if (parent >= 0 && mount.mask[static_cast<std::size_t>(parent)]) mount.mask[i] = 1;
            }
            melee_mounts.push_back(std::move(mount));
        }
    }
    muzzle_bone_ = gun.index("Muzzle");
    if (muzzle_bone_ < 0) {
        muzzle_bone_ = gun.index("MuzzlePoint");
    }
    is_headhunter = id == "headhunter";
    chamber_motion = (is_headhunter || id == "tourdeforce") && manifest.contains("inspectMotion");
    if (id == "tourdeforce" && manifest.contains("anims")) {
        const auto& anims = manifest.at("anims");
        // The stock pack already stores the original appearance pair under
        // its legacy Reload keys, and FastEquip in the usual equip pack.
        tour_intro_ready = anims.contains("armsReload") && anims.contains("gunReload") &&
            anims.at("armsReload").value("source", std::string{}) == "FP_Deadeye_S0_X_Ultimate_Equip" &&
            anims.at("gunReload").value("source", std::string{}) == "AB_Deadeye_S0_X_Ultimate_Equip";
    }
    if (chamber_motion) {
        // A shop Tour de Force may be held by any agent; only its owner uses
        // the embedded Deadeye hands. Keep Headhunter's existing mesh policy.
        agent_arms_allowed = id == "tourdeforce";
        if (clips.contains("armsAdsIn") && clips.contains("armsAdsOut")) {
            chamber_arms_tr.init(clips.at("armsAdsIn"), clips.at("armsAdsOut"), arms.bind);
        }
        if (clips.contains("gunAdsIn") && clips.contains("gunAdsOut")) {
            chamber_gun_tr.init(clips.at("gunAdsIn"), clips.at("gunAdsOut"), gun.bind);
        }
    }
    if (is_headhunter) {
        hh_r_flap = gun.index("R_flap");
        hh_l_flap = gun.index("L_flap");
        hh_sight = std::make_unique<HeadhunterSight>(device.Get(), root);
    }
    is_bladestorm = id == "bladestorm" || manifest.contains("bladeStormMotion");
    if (is_bladestorm) {
        for (std::size_t i = 0; i < 5; ++i) {
            knife_bones[i] = gun.index("Knife" + std::to_string(i + 1));
        }
        if (const auto bm = manifest.find("bladeStormMotion"); bm != manifest.end() && bm->is_object()) {
            BladeMotionSpec spec;
            if (const auto throws = bm->find("throws"); throws != bm->end() && throws->is_array()) {
                for (std::size_t i = 0; i < std::min<std::size_t>(5, throws->size()); ++i) {
                    const auto& item = throws->at(i);
                    auto& t = spec.throws[i];
                    if (const auto a = item.find("arms"); a != item.end() && a->is_object()) {
                        t.arms_in = a->value("in", 0.f);
                        t.arms_out = a->value("out", 0.f);
                        t.arms_seconds = a->value("seconds", 0.f);
                    }
                    if (const auto k = item.find("knives"); k != item.end() && k->is_object()) {
                        t.knives_in = k->value("in", 0.f);
                        t.knives_out = k->value("out", 0.f);
                        t.knives_seconds = k->value("seconds", 0.f);
                    }
                }
            }
            if (const auto burst = bm->find("burst"); burst != bm->end() && burst->is_object()) {
                spec.burst_in = burst->value("in", 0.f);
                spec.burst_out = burst->value("out", 0.f);
                spec.burst_seconds = burst->value("seconds", 0.f);
            }
            blade_motion = spec;
        }
    }
    // port: app/site/next/js/DXHU7cEs.js:17 (ro) @f74986c
    const auto point = manifest.at("camera").get<std::array<float, 3>>();
    camera_view_q = quaternion(vector4(manifest.at("toViewQuat")));
    camera = glm::mat4_cast(camera_view_q) *
        glm::scale(glm::mat4{1}, glm::vec3{.01f}) *
        glm::translate(glm::mat4{1}, -glm::vec3{point[0], point[1], point[2]});
    attachment = glm::mat4_cast(quaternion(vector4(attach.at("q"))));
    if (id.starts_with("vct-2026-sigil")) {
        // Flip the Sigil knife 180 degrees around Z so the handle stays seated in the hand
        // and the blade edge faces forward.
        attachment = glm::rotate(attachment, glm::pi<float>(), {0.f, 0.f, 1.f});
    }
    muzzle_local_offset_ = compute_silencer_muzzle_offset(
        manifest, payload, arms, gun, attach_bone, muzzle_bone_, camera, attachment);
    scale_fire_to_interval = manifest.value("scaleFireToInterval", false);
    stock_s0 = !custom && manifest.value("s0", false);
    gun_idle_pins.clear();
    if (const auto pins = manifest.find("gunIdlePins"); pins != manifest.end() && pins->is_array()) {
        for (const auto& name : *pins) {
            if (const int bone = gun.index(name.get<std::string>()); bone >= 0) {
                gun_idle_pins.push_back(bone);
            }
        }
    }
    for (const auto& [key, spec] : manifest.at("anims").items()) {
        if (spec.at("bones").empty()) {
            continue;
        }
        const auto skeleton = spec.value("rig", key.starts_with("arms") ? "arms" : "gun");
        // DXHU7cEs.js activeClip: fe(K, L(spec.block ?? name + '.anim')) - Holo Meridian Level 2
        // points armsReload / armsInspect / gunFire / gunReload at its own *Level2.anim blocks.
        clips.emplace(key, read_clip(spec,
            section(manifest, payload, spec.value("block", key + ".anim")),
            skeleton == "arms" ? arms : gun));
    }
    // port: vandal-runtime.mjs standardVandalClip + DXHU7cEs.js activeClip (PR 44): Vandal packs
    // without vandalMotion take the clean vandal-s0.motions export for every clip whose source
    // matches (armsWalk also replaces the old Burst walk add).
    if (!stock_s0 && (custom ? custom->weapon == "vandal" : graph_stem(id) == "viewmodel") && !manifest.contains("vandalMotion")) {
        try {
            if (const auto standard = animation_pack(pack, FileLayers::from_content(root),
                                                     "aim-viewmodel/vandal-s0.motions")) {
                const auto& own = manifest.at("anims");
                for (const auto& [key, spec] : standard->manifest.at("anims").items()) {
                    if (!own.contains(key) || own.at(key).at("bones").empty()) continue;
                    const auto own_source = own.at(key).value("source", std::string{});
                    const auto source = spec.value("source", std::string{});
                    if (source != own_source &&
                        !(key == "armsWalk" && own_source == "FP_Core_Burst_S0_WalkAdd")) continue;
                    const auto rig = own.at(key).value("rig", key.starts_with("arms") ? "arms" : "gun");
                    clips.insert_or_assign(key, read_clip(rig == "gun" ? without_places(spec, gun) : spec,
                        section(standard->manifest, standard->bytes, key + ".anim"),
                        rig == "arms" ? arms : gun));
                }
            }
        } catch (const std::exception& error) {
            av::log(LogLevel::warning, std::string("Vandal standard motion unavailable: ") + error.what());
        }
    }
    // skin-levels-v1: below the animation level the skin moves like the plain gun.
    namespace levels = av::skin_levels;
    using levels::Part;
    std::shared_ptr<const StockGun> plain_gun;
    const auto stock_pack = [&](const std::string& name) {
        auto found = stock_gun(file.parent_path() / (name + ".pack"));
        return found ? found : stock_gun(av::pack_root(root) / "viewmodels" / (name + ".pack"));
    };
    const std::string leveled_weapon(levels::weapon(id));
    if (!leveled_weapon.empty() &&
        (levels::locked(id, Part::equip_clip) || levels::locked(id, Part::reload_clip) ||
         levels::locked(id, Part::inspect_clip) || levels::locked(id, Part::fire_clip) ||
         levels::locked(id, Part::idle_clip))) {
        plain_gun = stock_pack(leveled_weapon == "vandal" ? "default-vandal" : leveled_weapon);
    }
    if (plain_gun) {
        auto& anims = manifest.at("anims");
        const auto take_clip = [&](const StockGun& from, const std::string& key) {
            const bool on_arms = key.starts_with("arms");
            if (!from.has(key)) {
                anims.erase(key);
                clips.erase(key);
                return;
            }
            clips.insert_or_assign(key, borrow_clip(from, key, on_arms ? arms : gun, on_arms));
            anims[key] = from.manifest.at("anims").at(key);
        };
        if (levels::locked(id, Part::reload_clip) && plain_gun->has("armsReload")) {
            take_clip(*plain_gun, "armsReload");
            take_clip(*plain_gun, "gunReload");
            for (const char* motion : {"vandalMotion", "kuronamiVandalMotion"}) {
                if (const auto it = manifest.find(motion); it != manifest.end() && it->is_object()) {
                    it->erase("reloadSeconds");
                    it->erase("cosmeticReload");
                }
            }
        }
        if (levels::locked(id, Part::inspect_clip)) {
            // Most plain guns have no inspect of their own installed; some skins carry it.
            auto from = plain_gun;
            for (const auto& name : levels::stock_inspect(leveled_weapon)) {
                if (from->has("armsInspect")) break;
                if (const auto other = stock_pack(name)) from = other;
            }
            if (from->has("armsInspect")) {
                take_clip(*from, "armsInspect");
                take_clip(*from, "gunInspect");
                for (const char* motion : {"vandalMotion", "kuronamiVandalMotion"}) {
                    if (const auto it = manifest.find(motion); it != manifest.end() && it->is_object())
                        it->erase("animateInspectObjects");
                }
            }
        }
        if (levels::locked(id, Part::fire_clip)) {
            take_clip(*plain_gun, "gunFire");
            // The plain recoil starts from the plain hold; a skin with its own hold keeps its own.
            const auto own = anims.find("armsIdle");
            if (own != anims.end() &&
                own->value("source", std::string{}) == plain_gun->source("armsIdle"))
                take_clip(*plain_gun, "armsFire");
        }
        // Only the moving parts of the gun: the hold belongs to the model, which stays.
        if (levels::locked(id, Part::idle_clip)) take_clip(*plain_gun, "gunIdle");
    }
    {
        // port: DXHU7cEs.js (PR 44) rifleMotion / standardReload / createVandalMagazineReload.
        const auto& anims = manifest.at("anims");
        const auto source = [&](const char* key) {
            return anims.contains(key) ? anims.at(key).value("source", std::string{}) : std::string{};
        };
        const auto gun_src = source("gunReload"), arm_src = source("armsReload");
        const bool standard_reload =
            (gun_src == "GN_Core_AK_S0_Reload" &&
             (arm_src == "FP_Core_AK_S0_Reload" || arm_src == "FP_Core_AK_Lny26_Reload")) ||
            (gun_src == "GN_Core_AK_Edge2_Reload" && arm_src == "FP_Core_AK_Edge2_Reload");
        const json* motion = nullptr;
        if (chamber_motion)
            motion = &manifest.at("inspectMotion");
        else if (manifest.contains("vandalMotion") && manifest.at("vandalMotion").is_object())
            motion = &manifest.at("vandalMotion");
        else if (manifest.contains("kuronamiVandalMotion") && manifest.at("kuronamiVandalMotion").is_object())
            motion = &manifest.at("kuronamiVandalMotion");
        if (motion && motion->contains("reloadSeconds"))
            reload_clip_seconds = motion->at("reloadSeconds").get<float>();
        else if (standard_reload || id == "prime-guardian")
            reload_clip_seconds = 2.5f;
        sample_inspect_objects = motion && motion->value("animateInspectObjects", false);
        if (stock_s0) {
            reload_clip_seconds = manifest.value("reloadSeconds", -1.f);
            reload_timing = av::reload::timing(id);
            bandit_recovery = id == "bandit" && arm_src == "FP_Core_Compact_S0_Reload" &&
                gun_src == "GN_Core_Compact_S0_Reload" && clips.contains("armsReload") &&
                clips.contains("gunReload") && clips.at("armsReload").count == 153 && clips.at("gunReload").count == 153;
            stock_pump = id == "bucky";
            stock_pistol = id == "classic" || id == "shorty" || id == "frenzy" ||
                id == "ghost" || id == "bandit" || id == "sheriff";
            magazine_window = manifest.value("magazineWindow", std::array<float, 2>{});
            spare_window = manifest.value("spareWindow", std::array<float, 2>{});
            reload_round_window = manifest.value("reloadRoundWindow", std::array<float, 2>{});
            if (const auto loops = manifest.find("reloadLoops"); loops != manifest.end() && loops->is_object()) {
                arm_loop = loops->value("body", std::array<float, 2>{});
                gun_loop = loops->value("gun", std::array<float, 2>{});
            }
            const auto valid_loop = [](const auto& range, float duration) {
                return range[0] > 0.f && range[0] < range[1] && range[1] < duration;
            };
            marshal_outro = id == "marshal" && arm_src == "FP_Core_Leversniper_S0_Reload" &&
                gun_src == "GN_Core_Leversniper_S0_Reload" && clips.contains("armsReload") &&
                clips.contains("gunReload") && valid_loop(arm_loop, clips.at("armsReload").duration) &&
                valid_loop(gun_loop, clips.at("gunReload").duration);
            inspect_blend_in = inspect_blend_out = .15f;
            sample_inspect_objects = clips.contains("gunInspect");
        }
        if (!stock_s0 && !manifest.contains("melee") && clips.contains("armsInspect") &&
            (!custom || custom->weapon != "melee")) {
            // Imported and folder guns supply inspect tracks without a rifle-specific block.
            if (!motion) inspect_blend_in = inspect_blend_out = .12f;
            if (!motion || !motion->contains("animateInspectObjects"))
                sample_inspect_objects = clips.contains("gunInspect");
        }
        if (manifest.contains("vandalMotion") && manifest.at("vandalMotion").contains("strap")) {
            for (const auto& name : manifest.at("vandalMotion").at("strap")) {
                const int bone = gun.index(name.get<std::string>());
                if (bone < 0) throw std::runtime_error("Holo Meridian strap bone is missing");
                strap_bones.push_back(bone);
            }
        }
        if (const auto turn = manifest.find("shotTurn"); turn != manifest.end()) {
            shot_turn = ShotTurn::read(*turn, gun);
            if (shot_turn->parts.empty()) shot_turn.reset();
        }
        if (const auto spin = manifest.find("partSpin"); spin != manifest.end()) {
            part_spin = PartSpin::read(*spin, gun);
            if (part_spin->parts.empty()) part_spin.reset();
        }
        if (const auto found = manifest.find("partMoves"); found != manifest.end()) {
            part_moves = PartMoves::read(*found, gun);
            if (part_moves->empty()) part_moves.reset();
        }
        if (motion && anims.contains("armsInspect")) {
            inspect_blend_in = std::max(1e-3f, motion->value("inspectBlendIn", .2f));
            inspect_blend_out = std::max(1e-3f, motion->value("inspectBlendOut", .2f));
        }
        cosmetic_reload = manifest.contains("vandalMotion") &&
            manifest.at("vandalMotion").value("cosmeticReload", false);
        const bool has_spare = manifest.contains("magazineSpare") && manifest.contains("magazine");
        if (has_spare && anims.contains("gunReload") &&
            anims.at("gunReload").value("frames", 0) == 177 &&
            (gun_src == "GN_Core_AK_S0_Reload" || gun_src == "GN_Core_AK_Edge2_Reload")) {
            const int main_bone = gun.index("Magazine_Main");
            const int spare_bone = gun.index("Magazine_Extra");
            const auto clip = clips.find("gunReload");
            if (main_bone >= 0 && spare_bone >= 0 && clip != clips.end() && clip->second.duration > 0 &&
                gun.parents[static_cast<std::size_t>(main_bone)] ==
                    gun.parents[static_cast<std::size_t>(spare_bone)]) {
                mag_main = main_bone;
                mag_spare = spare_bone;
                mag_fps = 176.f / clip->second.duration;
            }
        }
    }
    auto idle_arms = arms.bind;
    if (const auto clip = clips.find("armsIdle"); clip != clips.end()) {
        clip->second.sample(0, false, idle_arms);
    }
    const auto idle_world = arms.world(idle_arms);
    punch_pivot = glm::vec3(idle_world[attach_bone][3]);
    movement_pivot = ik.wgo >= 0 ? glm::vec3(idle_world[ik.wgo][3]) : punch_pivot;
    if (const auto clip = clips.find("armsAds"); clip != clips.end() && !is_headhunter) {
        auto pose = idle_arms;
        clip->second.sample(0, false, pose);
        ads_x = -(camera * arms.world(pose)[attach_bone])[3].x;
    }
    ads_fire_additive = std::clamp(manifest.value("adsFireAdditive", 1.f), 0.f, 1.f);
    if (const auto look = manifest.find("glow"); look != manifest.end()) {
        glow_look = glow::parse_look(*look);
        has_glow_look = look->is_object();
    }
    if (const auto offset = manifest.find("viewOffsetCm"); offset != manifest.end()) {
        hip_y = offset->value("hipY", 0.f) / 100;
        ads_y = offset->value("adsY", 0.f) / 100;
        ads_pitch = offset->value("adsPitch", 0.f);
    }
    const auto layers = FileLayers::from_content(root);
    const auto weapon = custom ? (custom->weapon == "vandal" ? std::string("viewmodel") : custom->weapon)
                               : graph_stem(id);
    tuning = gun_motion_tuning(weapon);
    const auto graph_paths = read_json(root / "data/render/viewmodel-graphs.json");
    const auto load_graph = [&](const char* key, const char* extension, bool loco) {
        auto path = graph_paths.at(key).value(weapon, "");
        if (path.empty()) {
            return std::optional<FpGraph>{};
        }
        const auto local = std::ranges::find_if(pack.blobs, [&](const auto& input) {
            return input.name.starts_with(stem + extension) && input.name.ends_with(".json");
        });
        if (local != pack.blobs.end()) {
            path = local->name.substr(0, local->name.size() - 5);
        }
        if (const auto source = animation_pack(pack, layers, path)) {
            return std::optional<FpGraph>(std::in_place, source->manifest, source->bytes,
                                          arms, loco);
        }
        return std::optional<FpGraph>{};
    };
    graph = load_graph("ads", ".fpgraph.", false);
    locomotion = load_graph("locomotion", ".loco.", true);
    // Only the stock models without their own airborne graph need the optional anchor curves.
    // No character or gun pack is replaced; removing core-air.pack restores legacy motion.
    if (allow_local && stock_s0 && !graph && id != "melee") {
        for (const auto& candidate : {file.parent_path() / "core-air.pack",
                                      file.parent_path().parent_path() / "aim-viewmodel/core-air.pack",
                                      pack_root(root) / "aim-viewmodel/core-air.pack",
                                      root / "content/aim-viewmodel/core-air.pack"}) {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(candidate, ec)) continue;
            try {
                const auto p = assets::read_pack(candidate);
                const auto doc = parse(blob(p, "core-air.json"));
                if (doc.at("version") == 1) {
                    const auto& curves = doc.at("curves");
                    AirCurve jump(curves.at(stock_pistol ? "jump" : "rifleJump"));
                    AirCurve land(curves.at(stock_pistol ? "land" : "rifleLand"));
                    air_jump = std::move(jump);
                    air_land = std::move(land);
                }
            } catch (const std::exception& e) {
                av::log(LogLevel::warning, std::string("Ignoring optional core-air.pack: ") + e.what());
            }
            break;
        }
    }
    // Collection sights: pick the device for the skin, then load its manifest, mesh and maps.
    // port: app/site/aim-ads/reflex/gaia-runtime.mjs:13 and DXHU7cEs.js:32 @91eb5be
    {
        const auto skin = manifest.contains("skin") && manifest.at("skin").is_object()
            ? manifest.at("skin").value("id", std::string{}) : std::string{};
        const auto sight_route = av::sight::route(weapon, skin,
            gun_spec.value("texture", std::string{}), graph.has_value());
        // merge-1210: native draws ADS sights with reflex_sight.cpp (user-checked); Collection sights stay off.
        constexpr bool collection_sights = false;
        if (collection_sights && sight_route.device != av::sight::Device::none) {
            try {
                // The device files live in their own pack beside the viewmodel packs
                // (content/sights/<device>.pack), like the KAY/O arms pack.
                const auto sight_pack_name = av::sight::pack_id(sight_route) + ".pack";
                std::optional<assets::Pack> sight_pack;
                for (const auto& candidate : {
                         file.parent_path().parent_path() / "sights" / sight_pack_name,
                         pack_root(root) / "sights" / sight_pack_name,
                         root / "content" / "sights" / sight_pack_name,
                         root / "content-src" / "packs" / "sights" / sight_pack_name,
                         root / "content-src" / "sights" / sight_pack_name}) {
                    std::error_code error;
                    if (std::filesystem::is_regular_file(candidate, error)) {
                        sight_pack = assets::read_pack(candidate);
                        break;
                    }
                }
                if (!sight_pack) {
                    av::log(LogLevel::warning, "Sight pack missing: " + sight_pack_name);
                }
                sight = load_sight(gpu, pack, sight_pack ? &*sight_pack : nullptr, sight_route);
                if (sight) {
                    sight->socket = gun.index(sight->socket_name);
                    if (sight->socket < 0) {
                        av::log(LogLevel::warning, "Sight socket " + sight->socket_name +
                            " missing on " + std::string(id));
                        sight.reset();
                    }
                }
            } catch (const std::exception& exception) {
                av::log(LogLevel::warning, std::string("Sight unavailable: ") + exception.what());
            }
            std::ostringstream diag;
            diag << "load id=" << id << " weapon=" << weapon << " skin=" << skin
                 << " device=" << sight_device_name(sight_route.device)
                 << " manifest=" << sight_route.manifest << " visible="
                 << sight_route.mesh_visible;
            if (sight) {
                diag << " socket=" << sight->socket_name << " socket_index=" << sight->socket
                     << " bones=" << sight->rig.bind.size() << " verts=" << sight->vertices
                     << " bind_min=" << sight->bind_min.x << ',' << sight->bind_min.y << ','
                     << sight->bind_min.z << " bind_max=" << sight->bind_max.x << ','
                     << sight->bind_max.y << ',' << sight->bind_max.z
                     << " body_groups=" << sight->body.groups.size()
                     << " glow_groups=" << sight->glow.groups.size()
                     << " open_pose=" << (sight->open_pose ? 1 : 0)
                     << " tracks=" << (sight->open ? static_cast<int>(sight->open->bones.size()) : -1)
                     << ',' << (sight->idle ? static_cast<int>(sight->idle->bones.size()) : -1)
                     << ',' << (sight->close ? static_cast<int>(sight->close->bones.size()) : -1)
                     << " montages=" << sight->montage_open << ',' << sight->montage_close;
            } else {
                diag << " sight=null";
            }
            sight_diag(diag.str());
        }
    }
    if (optional && custom && custom->has('h')) {
        try {
            auto body = std::make_unique<ReflexSight>(device.Get(), root, id, weapon, custom->folder / "sight");
            if (!body->ready() || gun.index(std::string(body->socket_bone())) < 0)
                throw std::runtime_error("unsupported sight or missing model socket");
            reflex_sight = std::move(body);
        } catch (const std::exception& e) {
            av::log(LogLevel::warning, std::string("Using standard sight: ") + e.what());
        }
    }
    // Nocturnum Phantom draws its own holographic ADS sight from its vfx.json; skip the fallback red dot.
    if (!reflex_sight && std::string_view{id}.find("nocturnum-phantom") == std::string_view::npos) {
        try {
            const std::string_view fallback = custom && !manifest.contains("redDot")
                ? (weapon == "viewmodel" ? std::string_view{"default-vandal"} : std::string_view{weapon})
                : std::string_view{id};
            reflex_sight = std::make_unique<ReflexSight>(device.Get(), root, fallback, weapon);
        } catch (const std::exception& e) {
            if (!custom) throw;
            av::log(LogLevel::warning, std::string("Optional sight disabled: ") + e.what());
        }
    }
    if (reflex_sight && reflex_sight->housing_visible() && !reflex_sight->housing_vertices().empty()) {
        std::vector<Vertex> housing;
        housing.reserve(reflex_sight->housing_vertices().size());
        for (const auto& v : reflex_sight->housing_vertices()) {
            Vertex out{};
            out.position = v.position;
            out.normal = v.normal;
            out.uv = v.uv;
            out.joints = {static_cast<std::uint8_t>(std::min<std::uint32_t>(v.bone, 15u)), 0, 0, 0};
            out.weights = {255, 0, 0, 0};
            housing.push_back(out);
        }
        D3D11_BUFFER_DESC desc{static_cast<UINT>(housing.size() * sizeof(Vertex)),
                               D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA data{housing.data(), 0, 0};
        require(gpu->CreateBuffer(&desc, &data, &reflex_housing_vb), "Create reflex housing vertices");
        const auto solid = [&](std::uint32_t rgba, ComPtr<ID3D11ShaderResourceView>& out) {
            D3D11_TEXTURE2D_DESC td{1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                                    D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
            D3D11_SUBRESOURCE_DATA tdata{&rgba, 4, 4};
            ComPtr<ID3D11Texture2D> tex;
            require(gpu->CreateTexture2D(&td, &tdata, &tex), "Create reflex housing texture");
            require(gpu->CreateShaderResourceView(tex.Get(), nullptr, &out), "Create reflex housing view");
        };
        solid(0xffffffffu, reflex_white);
        solid(0xff000000u, reflex_black);
    }
    if (reflex_sight && reflex_sight->ready()) {
        reflex_bone = gun.index(std::string(reflex_sight->socket_bone()));
        if (reflex_bone >= 0 && reflex_sight->has_scope_target()) {
            const auto idle_gw = gun.world(gun.bind);
            reflex_sight->pose(true, 0.f, -1e9f, reflex_sight->open_sample_time(), true);
            sight_local = glm::vec3(
                idle_gw[static_cast<std::size_t>(reflex_bone)] *
                glm::vec4(reflex_sight->scope_target_in_socket(), 1.f));
            sight_matrix = idle_gw[static_cast<std::size_t>(reflex_bone)] *
                reflex_sight->scope_target_matrix_in_socket();
            ads_forward_offset_m = (weapon == "guardian") ? 0.50f : 0.25f;
            if (reflex_sight->has_folder_overlay()) {
                const auto aligned_target = glm::mat4_cast(camera_view_q) *
                    glm::scale(glm::mat4{1}, glm::vec3{.01f}) *
                    glm::translate(glm::mat4{1}, {ads_forward_offset_m * 100.f, 0.f, 0.f});
                reflex_sight->calibrate_folder_overlay(aligned_target);
            }
            sight_ready = true;
            reflex_sight->pose(false, -1e9f, -1e9f, 0.f, true);
        }
    }
    for (const auto& entry : manifest.value("guests", json::array())) {
        const int bone = gun.index(entry.at("bone").get<std::string>());
        if (bone < 0) throw std::runtime_error("Viewmodel guest bone is missing");
        const auto comes = [&](const char* move, levels::Part effects) {
            const auto& moves = entry.at("moves");
            return std::ranges::find(moves, json(move)) != moves.end() && !levels::locked(id, effects);
        };
        guests.push_back({bone, comes("reload", levels::Part::reload_fx), comes("inspect", levels::Part::inspect_fx)});
    }
    if (const auto own = manifest.find("sight"); own != manifest.end() && own->is_object()) {
        for (const auto& name : own->at("bones")) {
            const int bone = gun.index(name.get<std::string>());
            if (bone < 0) {
                throw std::runtime_error("Viewmodel sight bone is missing");
            }
            own_sight_bones.push_back(bone);
        }
        own_reticle = own->value("ownReticle", false);
        // Aim along this sight's own target, in the pose it has when open.
        const int target = gun.index(own->value("target", std::string{}));
        if (sight_ready && target >= 0) {
            auto open_pose = gun.bind;
            if (const auto clip = clips.find("sightOpen"); clip != clips.end()) {
                clip->second.sample(clip->second.duration, false, open_pose);
                // Many sights share one opening clip, which holds the standard aim point. This sight's own
                // may be higher (Arcane Vandal), and no clip moves it.
                open_pose[static_cast<std::size_t>(target)] = gun.bind[static_cast<std::size_t>(target)];
            }
            sight_matrix = gun.world(open_pose)[static_cast<std::size_t>(target)];
            sight_local = glm::vec3(sight_matrix[3]);
        }
    }
    auto equip = animation_pack(pack, layers, stem + ".equip");
    if (!equip && av::melee::is_naru_kami(id)) {
        equip = animation_pack(pack, layers, "aim-viewmodel/naru-kami.equip");
    }
    if (!equip && weapon != id) {
        equip = animation_pack(pack, layers, "aim-viewmodel/" + weapon + ".equip");
    }
    if (equip) {
        if (equip->manifest.contains("arms")) {
            arm_equip = read_packed_clip(equip->manifest, equip->bytes, "arms",
                                         equip->manifest.at("arms"), arms, false);
        }
        if (equip->manifest.contains("gun")) {
            gun_equip = read_packed_clip(equip->manifest, equip->bytes, "gun",
                                         equip->manifest.at("gun"), gun, false);
        }
        equip_ready_seconds = equip->manifest.value("readySeconds", -1.f);
    }
    if (plain_gun && levels::locked(id, Part::equip_clip) && plain_gun->equip.is_object()) {
        const auto& own = plain_gun->equip;
        arm_equip.reset();
        gun_equip.reset();
        if (own.contains("arms")) arm_equip = borrow_equip(*plain_gun, "arms", arms);
        if (own.contains("gun")) gun_equip = borrow_equip(*plain_gun, "gun", gun);
        equip_ready_seconds = own.value("readySeconds", -1.f);
    }
    if (const auto form = manifest.find("otherForm"); form != manifest.end() && form->is_object()) {
        const auto swap = form->at("swap").get<std::array<double, 2>>();
        if (swap[0] > 0 && swap[1] > 0) other_form = {form->at("pack").get<std::string>(), swap};
    }
    if (id == "holoflare" && clips.contains("armsAlienIdle")) {
        holoflare = std::make_unique<Holoflare>();
        if (const auto alien = animation_pack(pack, layers, stem + ".equipalien")) {
            for (const auto* channel : {"arms", "gun"}) {
                if (!alien->manifest.contains(channel)) continue;
                const bool hand = std::string_view(channel) == "arms";
                (hand ? holoflare->arm_equip : holoflare->gun_equip) =
                    read_packed_clip(alien->manifest, alien->bytes, channel, alien->manifest.at(channel),
                                     hand ? arms : gun, false);
            }
        }
    }
    // port: app/site/aim-viewmodel/naru-kami.mjs:10-27 @91eb5be
    if (const auto spec_it = manifest.find("naruKami");
        spec_it != manifest.end() && spec_it->is_object()) {
        const auto& spec = *spec_it;
        const auto& bones_spec = spec.at("bones");
        const int kunai_bone = gun.index(bones_spec.at("kunai").get<std::string>());
        const int katana_bone = gun.index(bones_spec.at("katana").get<std::string>());
        if (kunai_bone >= 0 && katana_bone >= 0) {
            NaruKami loaded;
            loaded.kunai_bone = kunai_bone;
            loaded.katana_bone = katana_bone;
            loaded.root_bone = gun.index("Root");
            loaded.start_kunai = spec.value("start", std::string{"katana"}) == "kunai";
            if (const auto swap_it = spec.find("swap");
                swap_it != spec.end() && swap_it->is_object()) {
                loaded.swap_kunai = swap_it->value("kunai", .55f);
                loaded.swap_katana = swap_it->value("katana", 1.22f);
            }
            if (const auto flip_it = spec.find("katanaRootFlip");
                flip_it != spec.end() && flip_it->is_array()) {
                loaded.katana_root_flip = quaternion(vector4(*flip_it));
            }
            loaded.kunai_idle = read_clip(spec.at("kunaiIdle"),
                section(manifest, payload, "kunaiIdle.anim"), arms);
            naru = std::move(loaded);
            // port: app/site/aim-viewmodel/naru-kami.mjs:39 @91eb5be
            if (const auto fx_stem = spec.value("fx", std::string{}); !fx_stem.empty()) {
                const auto skin_id = manifest.contains("skin") && manifest["skin"].is_object()
                    ? manifest["skin"].value("id", std::string{id})
                    : std::string{id};
                const auto has_inline = std::ranges::any_of(pack.blobs, [&](const auto& b) {
                    return b.name == "aim-viewmodel/" + fx_stem + ".json";
                });
                if (has_inline) {
                    naru_fx = std::make_unique<NaruKamiFx>(gpu, pack, fx_stem, skin_id);
                } else {
                    const std::array<std::filesystem::path, 2> candidates{
                        file.parent_path() / (fx_stem + ".pack"),
                        pack_root(root) / "viewmodels" / (fx_stem + ".pack"),
                    };
                    std::error_code ec;
                    for (const auto& candidate : candidates) {
                        if (!candidate.empty() && std::filesystem::is_regular_file(candidate, ec)) {
                            const auto fx_pack = assets::read_pack(candidate);
                            naru_fx = std::make_unique<NaruKamiFx>(gpu, fx_pack, fx_stem, skin_id);
                            break;
                        }
                    }
                }
            }
        }
    }
    gun_root_bone = gun.index("Root");
    {
        const auto skin_id = manifest.contains("skin") && manifest["skin"].is_object()
            ? manifest["skin"].value("id", std::string{}) : std::string{};
        const auto idle_source = manifest.contains("anims") && manifest["anims"].is_object() &&
            manifest["anims"].contains("armsIdle") && manifest["anims"]["armsIdle"].is_object()
            ? manifest["anims"]["armsIdle"].value("source", std::string{}) : std::string{};
        if ((skin_id == "recon-phantom" || skin_id == "recon-phantom-red") &&
            idle_source == "FP_Core_Carbine_SpecOps_IdlePose_Foregrip02_Verticle") {
            if (const int clav = arms.index("L_Clavicle"); clav >= 0) {
                ReconGrip grip;
                grip.clavicle = clav;
                grip.parent = arms.parents[static_cast<std::size_t>(clav)];
                grip.gun_root = gun_root_bone >= 0 ? gun_root_bone : 0;
                Pose idle_gun = gun.bind;
                if (const auto it = clips.find("gunIdle"); it != clips.end()) {
                    it->second.sample(0, false, idle_gun);
                }
                const auto idle_gw = gun.world(idle_gun);
                const glm::mat4 gun_root_world = idle_world[static_cast<std::size_t>(attach_bone)] *
                    attachment * idle_gw[static_cast<std::size_t>(grip.gun_root)];
                grip.reference = glm::inverse(gun_root_world) *
                    idle_world[static_cast<std::size_t>(clav)];
                std::vector<std::uint8_t> in_branch(arms.bind.size(), 0);
                in_branch[static_cast<std::size_t>(clav)] = 1;
                for (std::size_t i = static_cast<std::size_t>(clav); i < arms.bind.size(); ++i) {
                    const int p = arms.parents[i];
                    if (i == static_cast<std::size_t>(clav) ||
                        (p >= 0 && in_branch[static_cast<std::size_t>(p)])) {
                        in_branch[i] = 1;
                        grip.branch.push_back({static_cast<int>(i), idle_arms[i]});
                    }
                }
                recon_grip = std::move(grip);
            }
        }
    }
    const glm::mat4 root_inv = gun_root_bone >= 0 && static_cast<std::size_t>(gun_root_bone) < gun.inverse.size()
        ? gun.inverse[static_cast<std::size_t>(gun_root_bone)]
        : glm::mat4{1};
    if (!levels::locked(id, Part::fire_fx))
        vandal_fx = VandalFx::create(gpu, pack, manifest, payload, root_inv);
    kogitsune_sim = KogitsuneSim::create(gpu, pack, manifest);
    if (!levels::locked(id, Part::fire_fx)) reaver_fx = ReaverFx::create(gpu, pack, manifest);
    // port: app/site/next/js/DXHU7cEs.js:5 (Nt and bo, melee montages) @91eb5be
    const bool folder_melee = custom && custom->weapon == "melee";
    folder_melee_active = folder_melee;
    const std::string folder_motion = custom ? custom->base_id + ".motions" : std::string{};
    const bool packed_motion = folder_melee && optional && has_blob(pack, stem + ".motions.json") &&
                               has_blob(pack, stem + ".motions.bin");
    if (const auto motion = custom ? (packed_motion ? folder_motion : std::string{})
                                   : av::melee::motion_stem(id); !motion.empty()) {
        if (const auto source = animation_pack(pack, layers, "aim-viewmodel/" + motion)) {
            const auto& montages = source->manifest.value("montages", json::object());
            if (const auto adds = source->manifest.find("additives"); adds != source->manifest.end() &&
                adds->contains("walkAdd") && adds->contains("runAdd")) {
                try {
                    melee_stride.emplace(source->manifest, source->bytes, arms);
                } catch (const std::exception& e) {
                    av::log(LogLevel::warning, std::string("Skipping optional melee stride: ") + e.what());
                }
            }
            const auto load_montage = [&](const char* name, std::optional<MeleeMontage>& target) {
                const auto found = montages.find(name);
                if (found == montages.end()) return;
                const auto& spec = *found;
                MeleeMontage loaded;
                loaded.duration = spec.value("length", spec.value("duration", 0.f));
                loaded.blend_in = spec.value("blendIn", 0.f);
                loaded.blend_out = spec.value("blendOut", 0.f);
                loaded.looping = spec.contains("loopStart");
                loaded.loop_start = spec.value("loopStart", 0.f);
                loaded.arms = read_montage_clip(source->manifest, source->bytes, name,
                                                spec, arms);
                if (spec.contains("gun")) {
                    loaded.gun = read_montage_clip(source->manifest, source->bytes,
                                                   std::string(name) + ".gun", spec.at("gun"), gun);
                }
                if (loaded.duration > 0.f) {
                    target = std::move(loaded);
                }
            };
            load_montage("inspect", melee_inspect);
            for (unsigned i = 1; i <= 7; ++i) {
                const auto name = "attack" + std::to_string(i);
                std::optional<MeleeMontage> attack;
                load_montage(name.c_str(), attack);
                if (!attack && folder_melee) break; // Never shift a later cue into a missing slot.
                if (attack) melee_attacks.push_back(std::move(*attack));
            }
            load_montage("heavy", melee_heavy);
            if (av::melee::is_imported(id)) {
                av::melee::imported_swings().set(id, static_cast<unsigned>(melee_attacks.size()));
            }
            if (holoflare) {
                for (std::size_t i = 0; i < holoflare->attacks.size(); ++i)
                    load_montage(("alienAttack" + std::to_string(i + 1)).c_str(), holoflare->attacks[i]);
                load_montage("alienHeavy", holoflare->heavy);
                load_montage("alienInspect", holoflare->inspect);
            }
            if (naru) {
                // port: app/site/next/js/DXHU7cEs.js:14,109 and naru-kami.mjs:28-37 @91eb5be
                load_montage("toKunai", naru->to_kunai);
                load_montage("toKatana", naru->to_katana);
                load_montage("kunaiInspect", naru->kunai_inspect);
                for (unsigned i = 1; i <= 7; ++i) {
                    const auto name = "kunaiAttack" + std::to_string(i);
                    std::optional<MeleeMontage> attack;
                    load_montage(name.c_str(), attack);
                    if (attack) naru->kunai_attacks.push_back(std::move(*attack));
                }
                load_montage("kunaiHeavy", naru->kunai_heavy);
            }
        }
    }

    if (custom) {
        // Legacy folder packs can carry the same channels directly in anims.
        const auto duration = [&](const std::string& action) {
            const auto it = clips.find("arms" + action);
            if (it == clips.end() || !(it->second.duration > 0.f && it->second.duration <= 300.f))
                return 0.f;
            return it->second.duration;
        };
        const float intro = duration("InspectIntro"), loop = duration("InspectLoop");
        folder_actions = true;
        intro_seconds = intro;
        loop_seconds = loop;
        phases_seconds = intro + loop + duration("InspectEnd");
        split_inspect = !clips.contains("armsInspect") && phases_seconds > 0.f;
        custom->playback->loop_ms = static_cast<unsigned>(intro * 1000.f + .5f);
        custom->playback->end_ms = static_cast<unsigned>((intro + loop) * 1000.f + .5f);
        if (folder_melee) {
            const auto channel = [&](std::string action) -> std::optional<MeleeMontage> {
                const float seconds = duration(action);
                if (!seconds) return std::nullopt;
                MeleeMontage out;
                out.duration = seconds;
                out.arms = clips.at("arms" + action);
                if (const auto found = clips.find("gun" + action); found != clips.end())
                    out.gun = found->second;
                return out;
            };
            for (unsigned i = static_cast<unsigned>(melee_attacks.size()) + 1; i <= 7; ++i) {
                auto next = channel("Attack" + std::to_string(i));
                if (!next) break;
                melee_attacks.push_back(std::move(*next));
            }
            if (!melee_heavy) melee_heavy = channel("Heavy");
            custom->playback->attacks = static_cast<unsigned>(melee_attacks.size());
        }
    }

    const auto texture = [&](std::string name, bool color,
                             std::array<std::uint8_t, 4> fallback) -> const ViewTexture& {
        return texture_from(gpu, textures, pack, std::move(name), color, fallback);
    };

    const auto materials = [&](const json& spec, const json& overrides, bool is_arms = false) {
        return materials_from(gpu, textures, pack, spec, overrides, is_arms);
    };
    const json default_material = json::array({json::object()});
    const auto& arm_spec = manifest.at("arms");
    const auto arm_materials = materials(arm_spec, chamber_motion ? arm_spec.value("overrides", default_material)
                                                               : default_material, true);
    auto gun_materials = materials(gun_spec, manifest.value("skinMaterials", default_material));
    if (material_fx && !sheets_fx) {
        for (unsigned i=0; i<gun_materials.size() && i<controller.layers; ++i)
            gun_materials[i].skin_layer = i+1;
    }
    if (sheets_fx) {
        // t4 holds the supplied LED sheet as linear data in both lighting paths.
        const bool present = std::ranges::find(pack.images, "aim-viewmodel/sheets.png",
                                                &assets::PackedImage::name) != pack.images.end();
        const auto& led = texture_from(gpu, textures, pack, present ? "sheets.png" : "",
                                       false, {0,0,0,255});
        const auto& profile = manifest.at("sheetProfile");
        for (unsigned i=0; i<controller.layers; ++i) {
            auto& mat = gun_materials.at(i);
            mat.skin_layer = i + 1;
            mat.textures[4] = led.legacy.Get();
            mat.valorant_textures[4] = led.enhanced();
            const auto& style = profile.at("layers").at(i);
            mat.transparent = style.value("transparent", mat.transparent);
            if (style.contains("outline")) {
                const float width = style.at("outline").get<float>();
                mat.outline_params = {width, width*1.45f, 80.f, 1.f};
            }
        }
    }
    // Web shows the gold hull outline only on MVP (champions2021.mvp); normal Champions has none.
    if (std::string_view{id} == "champions-vandal") {
        for (auto& m : gun_materials) {
            if (m.champions_outline) m.tint.w = 0.f;
        }
    }
    if (const auto c21_it = manifest.find("champions2021");
        c21_it != manifest.end() && c21_it->is_object()) {
        Champions2021State c21;
        c21.mvp = c21_it->value("mvp", false);
        c21.inspect_duration = c21_it->value("inspectDuration", 45.f);
        if (c21_it->contains("musicEnvelope") && (*c21_it)["musicEnvelope"].is_object()) {
            const auto& env = (*c21_it)["musicEnvelope"];
            c21.envelope_rate = env.value("rate", 60.f);
            if (env.contains("values") && env["values"].is_array()) {
                c21.envelope_values = env["values"].get<std::vector<float>>();
            }
        }
        champs2021 = std::move(c21);
    }
    const std::string_view id_sv{id};
    if (id_sv == "prelude-vandal" || id_sv.starts_with("solarstride-vandal-") ||
        id_sv.starts_with("mystbloom-phantom") || id_sv.starts_with("soulstrife")) {
        for (auto& m : gun_materials) {
            m.untoned = true;
        }
    }
    if (id_sv.starts_with("soulstrife")) {
        const auto& noise_tex = texture("solarstride-fx-t-noise-1-003.png", true, {255, 255, 255, 255});
        for (auto& m : gun_materials) {
            m.values.w = 0.2f;
            m.values.z = std::max(m.values.z * 0.9f, 0.35f);
            if (m.emissive.x > 0.f || m.emissive.y > 0.f || m.emissive.z > 0.f) {
                m.glow_mask.y = 3.f;
                m.textures[4] = noise_tex.legacy.Get();
                m.valorant_textures[4] = noise_tex.enhanced();
            }
        }
    }
    if (id_sv == "champions-2024-blade") {
        for (std::size_t i = 0; i < gun_materials.size() && i < 4; ++i) {
            if (i == 1) {
                gun_materials[i].tint *= glm::vec4{0.44f, 0.44f, 0.44f, 1.f};
                gun_materials[i].surface.y = 0.65f;
                gun_materials[i].glow_mask.y = 5.f;
            } else if (i == 2) {
                gun_materials[i].glow_mask.y = 4.f;
            } else {
                gun_materials[i].glow_mask.y = 6.f;
            }
        }
    }
    if (id_sv == "evori-vandal-pink" &&
        has_blob(pack, "aim-viewmodel/evori-familiar.json") &&
        has_blob(pack, "aim-viewmodel/evori-familiar.bin")) {
        const auto ef_json = parse(blob(pack, "aim-viewmodel/evori-familiar.json"));
        const auto& ef_bin = blob(pack, "aim-viewmodel/evori-familiar.bin").bytes;
        const auto& ef_mats_spec = ef_json.at("materials");
        const auto body_stem = ef_mats_spec.at("body").get<std::string>();
        const json ef_overrides = json::array({
            json{{"name", "mouth"}, {"unlitColor", ef_mats_spec.at("mouth")}, {"doubleSided", true}},
            json{{"name", "body"}, {"colorMap", body_stem + "-color.png"},
                 {"normalMap", body_stem + "-normal.png"}, {"ormMap", body_stem + "-orm.png"},
                 {"emissiveMap", body_stem + "-emissive.png"}, {"emissiveFactor", {1, 1, 1}},
                 {"roughness", 1.f}, {"metalness", 0.5f}, {"envMapIntensity", 1.3f}},
            json{{"name", "eye"}, {"colorMap", ef_mats_spec.at("eye")},
                 {"baseColorFactor", {0, 0, 0, 1}}, {"emissiveFromBase", {1, 1, 1}},
                 {"alphaCutoff", 0.4f}, {"doubleSided", true}},
        });
        auto ef_mats = materials(json::object(), ef_overrides);
        for (auto& m : ef_mats) m.untoned = true;
        EvoriFamiliar ef;
        ef.rig = read_rig(ef_json.at("skeleton"));
        ef.mesh = mesh(gpu, ef_json, ef_bin, "mesh", ef.rig, false, ef_mats);
        const auto& ef_clips = ef_json.at("clips");
        if (ef_clips.contains("reload")) {
            ef.reload_clip = read_clip(ef_clips.at("reload"),
                section(ef_json, ef_bin, "reload.anim"), ef.rig);
        }
        if (ef_clips.contains("inspect")) {
            ef.inspect_clip = read_clip(ef_clips.at("inspect"),
                section(ef_json, ef_bin, "inspect.anim"), ef.rig);
        }
        const int skel_bone = gun.index("Skeleton");
        ef.mount_bone = skel_bone >= 0 ? skel_bone : 0;
        evori_familiar = std::move(ef);
    }
    if (const int socket = gun.index("Gun_Buddy"); socket >= 0) {
        buddy_socket = socket;
        const auto& b = gun.bind[static_cast<std::size_t>(socket)];
        buddy_socket_local = glm::translate(glm::mat4{1}, b.position) * glm::mat4_cast(b.rotation) *
            glm::scale(glm::mat4{1}, b.scale);
        // gun-buddy.mjs weaponOf: family from the gun texture or the skin id.
        auto lower = [](std::string text) {
            std::ranges::transform(text, text.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        };
        const auto texture_name = lower(gun_spec.value("texture", std::string{}));
        const auto skin_name = lower(manifest.contains("skin") && manifest.at("skin").is_object()
            ? manifest.at("skin").value("id", std::string{}) : std::string{});
        buddy_skin_id = !skin_name.empty() ? skin_name : lower(std::string(id));
        for (const auto* family : {"classic", "ghost", "bandit", "warden", "stinger", "spectre",
                 "bucky", "judge", "bulldog", "guardian", "phantom", "marshal", "outlaw", "ares",
                 "odin", "vandal", "sheriff", "operator", "shorty"}) {
            if (texture_name.find(family) != std::string::npos ||
                skin_name.find(family) != std::string::npos) {
                buddy_weapon = family;
                break;
            }
        }
        try {
            const auto& offsets = manifest.at("offsets");
            auto gun_data = section(manifest, payload,
                offsets.contains("gun.mesh") ? "gun.mesh" : "gun");
            const auto verts = gun_spec.at("verts").get<std::size_t>();
            buddy_gun_positions = take<glm::vec3>(gun_data, verts);
            // normals, uv, joints and weights lie between the positions and the indices (mesh() above)
            (void)take<std::array<std::byte, 28>>(gun_data, verts);
            const auto indices = take<std::uint16_t>(gun_data, gun_spec.at("tris").get<std::size_t>() * 3);
            const auto keep = [&](std::size_t start, std::size_t count, std::size_t material) {
                if (material < gun_materials.size() && gun_materials[material].transparent) return;
                if (start > indices.size() || count > indices.size() - start) return;
                buddy_gun_indices.insert(buddy_gun_indices.end(), indices.begin() + std::ptrdiff_t(start),
                                         indices.begin() + std::ptrdiff_t(start + count));
            };
            if (gun_spec.contains("groups")) {
                for (const auto& group : gun_spec.at("groups")) {
                    keep(group.at("start").get<std::size_t>(), group.at("count").get<std::size_t>(),
                         group.at("materialIndex").get<std::size_t>());
                }
            } else {
                keep(0, indices.size(), 0);
            }
        } catch (const std::exception&) {
            buddy_gun_positions.clear();
            buddy_gun_indices.clear();
        }
        buddy_pack_dirs = {file.parent_path().parent_path() / "buddies",
            pack_root(root) / "buddies", root / "content" / "buddies",
            root / "content-src" / "packs" / "buddies"};
    }
    meshes.push_back(mesh(gpu, manifest, payload, "arms", arms, true, arm_materials));
    const auto kayo_name = graph_paths.value("kayo_arms", std::string{"kayo-player-arms"});
    if (!kayo_name.empty()) {
        const auto filename = kayo_name + ".pack";
        kayo_pack_candidates = {file.parent_path() / filename,
            pack_root(root) / "viewmodels" / filename,
            root / "content-src" / "packs" / "viewmodels" / filename,
            root / "content-src" / "viewmodels" / filename};
    }
    // Resolve env maps before the meshes below copy gun_materials into their groups.
    for (auto& m : gun_materials) {
        if (m.sigil_env_name.empty()) continue;
        const std::string hdr_name = m.sigil_env_name.ends_with(".hdr")
            ? "aim-viewmodel/" + m.sigil_env_name
            : "aim-viewmodel/vct-2026-sigil-" + m.sigil_env_name + ".hdr";
        auto it = sigil_envs.find(hdr_name);
        if (it == sigil_envs.end()) {
            ComPtr<ID3D11ShaderResourceView> srv;
            if (const auto hdr_path = layers.resolve(hdr_name)) {
                const auto bytes = assets::read_asset_bytes(*hdr_path);
                const std::string_view hdr_text(
                    reinterpret_cast<const char*>(bytes.data()),
                    std::min<std::size_t>(bytes.size(), 1024));
                const auto y_pos = hdr_text.find("\n-Y ");
                if (y_pos != std::string_view::npos &&
                    hdr_text.find("FORMAT=32-bit_rle_rgbe") != std::string_view::npos) {
                    const char* p = hdr_text.data() + y_pos + 4;
                    char* end_h = nullptr;
                    const unsigned h = static_cast<unsigned>(std::strtoul(p, &end_h, 10));
                    if (end_h && std::string_view(end_h, 4) == " +X ") {
                        char* end_w = nullptr;
                        const unsigned w = static_cast<unsigned>(std::strtoul(end_h + 4, &end_w, 10));
                        if (end_w && *end_w == '\n' && w > 0 && h > 0) {
                            std::size_t cur = static_cast<std::size_t>((end_w + 1) - hdr_text.data());
                            std::vector<float> pixels(std::size_t{w} * h * 4, 1.f);
                            std::vector<std::uint8_t> scan(std::size_t{w} * 4);
                            bool ok = true;
                            for (unsigned row = 0; row < h && ok; ++row) {
                                if (cur + 4 > bytes.size() ||
                                    static_cast<std::uint8_t>(bytes[cur]) != 2 ||
                                    static_cast<std::uint8_t>(bytes[cur + 1]) != 2 ||
                                    ((static_cast<unsigned>(static_cast<std::uint8_t>(bytes[cur + 2])) << 8) |
                                     static_cast<unsigned>(static_cast<std::uint8_t>(bytes[cur + 3]))) != w) {
                                    ok = false;
                                    break;
                                }
                                cur += 4;
                                for (unsigned ch = 0; ch < 4 && ok; ++ch) {
                                    unsigned written = 0;
                                    while (written < w) {
                                        if (cur >= bytes.size()) { ok = false; break; }
                                        const unsigned pkt = static_cast<std::uint8_t>(bytes[cur++]);
                                        const bool rep = pkt > 128;
                                        const unsigned cnt = rep ? pkt - 128 : pkt;
                                        if (!cnt || written + cnt > w ||
                                            cur + (rep ? 1 : cnt) > bytes.size()) {
                                            ok = false;
                                            break;
                                        }
                                        if (rep) {
                                            std::fill_n(scan.data() + ch * w + written, cnt,
                                                        static_cast<std::uint8_t>(bytes[cur++]));
                                        } else {
                                            std::memcpy(scan.data() + ch * w + written,
                                                        bytes.data() + cur, cnt);
                                            cur += cnt;
                                        }
                                        written += cnt;
                                    }
                                }
                                if (!ok) break;
                                for (unsigned col = 0; col < w; ++col) {
                                    const std::size_t out_i = (std::size_t{h - 1 - row} * w + col) * 4;
                                    const int exp = static_cast<int>(scan[w * 3 + col]);
                                    const float scale = exp ? std::ldexp(1.f, exp - 136) : 0.f;
                                    for (unsigned ch = 0; ch < 3; ++ch) {
                                        pixels[out_i + ch] = static_cast<float>(scan[ch * w + col]) * scale;
                                    }
                                    pixels[out_i + 3] = 1.f;
                                }
                            }
                            if (ok) {
                                D3D11_TEXTURE2D_DESC td{};
                                td.Width = w;
                                td.Height = h;
                                td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
                                td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                                td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                                td.Usage = D3D11_USAGE_IMMUTABLE;
                                D3D11_SUBRESOURCE_DATA init{pixels.data(), w * 16, 0};
                                ComPtr<ID3D11Texture2D> tex;
                                if (SUCCEEDED(gpu->CreateTexture2D(&td, &init, &tex))) {
                                    gpu->CreateShaderResourceView(tex.Get(), nullptr, &srv);
                                }
                            }
                        }
                    }
                }
            }
            it = sigil_envs.emplace(hdr_name, std::move(srv)).first;
        }
        m.sigil_env = it->second.Get();
    }
    folder_skin = custom != nullptr;
    game_lit = std::ranges::any_of(gun_materials, [](const Material& m) { return m.gun_light.x > .5f || m.game || m.game_away; });
    if (game_lit) {
        ambient_cube = load_ambient_cube(gpu, layers.resolve("aim-viewmodel/ares-ambient.cube"));
    }
    // studio-steel-v1: knives whose manifest asks for it reflect the neutral two-card studio map
    // instead of the map sky. port: app/site/next/js/DXHU7cEs.js __aimButterflyEnvironment
    // (128x64, linear). Rows run top-down here (shader v = acos(y) / pi); three.js runs bottom-up.
    if (manifest.contains("skin") && manifest.at("skin").is_object() &&
        manifest.at("skin").value("viewEnvironment", std::string{}) == "studio-steel-v1") {
        auto it = sigil_envs.find("studio-steel-v1");
        if (it == sigil_envs.end()) {
            constexpr unsigned w = 128, h = 64;
            constexpr float pi = std::numbers::pi_v<float>;
            std::vector<std::uint8_t> texels(w * h * 4);
            const auto delta = [](float a, float b) { return std::atan2(std::sin(a - b), std::cos(a - b)); };
            for (unsigned y = 0; y < h; ++y) {
                const float elevation = pi / 2 - (static_cast<float>(y) + .5f) / h * pi;
                for (unsigned x = 0; x < w; ++x) {
                    const float azimuth = (static_cast<float>(x) + .5f) / w * pi * 2 - pi;
                    const float card_a = std::exp(-std::pow(delta(azimuth, -.7f) / .45f, 2.f) -
                                                  std::pow((elevation - .35f) / .8f, 2.f));
                    const float card_b = std::exp(-std::pow(delta(azimuth, 2.3f) / .7f, 2.f) -
                                                  std::pow((elevation - .2f) / .6f, 2.f));
                    const float level = std::min(1.f, .18f + .25f * std::max(0.f, std::sin(elevation)) +
                                                          .7f * card_a + .55f * card_b);
                    const auto value = static_cast<std::uint8_t>(std::lround(level * 255.f));
                    const auto o = (y * w + x) * 4;
                    texels[o] = texels[o + 1] = texels[o + 2] = value;
                    texels[o + 3] = 255;
                }
            }
            D3D11_TEXTURE2D_DESC td{};
            td.Width = w;
            td.Height = h;
            td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            td.Usage = D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA init{texels.data(), w * 4, 0};
            ComPtr<ID3D11Texture2D> tex;
            ComPtr<ID3D11ShaderResourceView> srv;
            if (SUCCEEDED(gpu->CreateTexture2D(&td, &init, &tex))) {
                gpu->CreateShaderResourceView(tex.Get(), nullptr, &srv);
            }
            it = sigil_envs.emplace("studio-steel-v1", std::move(srv)).first;
        }
        for (auto& m : gun_materials) {
            if (!m.sigil_env) m.sigil_env = it->second.Get();
        }
    }
    for (const std::string part :
         {"gun", "magazine", "magazineSpare", "redDot", "scope", "silencer", "bullets",
          "scopeGlass", "growth", "attached", "reloadRound"}) {
        if (manifest.contains(part) && manifest.at(part).is_object() &&
            manifest.at("offsets").contains(part + ".mesh")) {
            const auto& spec = manifest.at(part);
            auto parts = gun_materials;
            if (part == "scopeGlass" && id != "rogue-operator") {
                // port: app/site/next/js/DXHU7cEs.js:17 (ro scopeGlass) @f74986c
                const auto linear = [](float channel) {
                    const auto srgb = channel / 255;
                    return srgb <= .04045f ? srgb / 12.92f
                                           : std::pow((srgb + .055f) / 1.055f, 2.4f);
                };
                const json glass{{"baseColorFactor", {linear(11), linear(16), linear(22), .55f}},
                                 {"roughness", .1f}, {"metalness", .6f}, {"alphaMode", "BLEND"}};
                parts = materials(json::object(), json::array({glass}));
            } else if (part != "gun" && spec.contains("texture")) {
                const auto max_group_material = [&]() -> std::size_t {
                    std::size_t max_idx = 0;
                    if (spec.contains("groups") && spec.at("groups").is_array()) {
                        for (const auto& g : spec.at("groups")) {
                            max_idx = std::max(max_idx, g.value("materialIndex", std::size_t{0}));
                        }
                    }
                    return max_idx;
                }();
                if (manifest.contains(part + "Materials") || max_group_material < default_material.size()) {
                    parts = materials(spec, manifest.value(part + "Materials", default_material));
                }
            }
            const auto sets = spec.value("uvSets", std::string{});
            meshes.push_back(mesh(gpu, manifest, payload, part, gun, false, parts,
                                  sets.empty() ? std::span<const std::byte>{} : blob(pack, "aim-viewmodel/" + sets).bytes));
            meshes.back().part = part;
        }
    }
    if (sheets_fx) {
        // Draw the opaque facets before the glass. Each sheet follows the gun root
        // through equip, inspect and reload. The magazines retain their own weights.
        const auto& fx = manifest.at("sheetProfile");
        const int joint = gun.index("Root");
        if (joint < 0 || joint > 255) throw std::runtime_error("Missing sheet root");
        for (auto& m : meshes) {
            if (m.arms) continue;
            std::stable_sort(m.groups.begin(), m.groups.end(), [](auto& a, auto& b) {
                return a.material.transparent < b.material.transparent;
            });
        }
        auto sheet = [&](const char* key, unsigned layer) {
            const auto& data = fx.at("meshes").at(key);
            const auto p = data.at("p").get<std::vector<float>>();
            const auto uv = data.value("uv", std::vector<float>{});
            const auto indices = data.at("idx").get<std::vector<std::uint16_t>>();
            if (p.empty() || p.size()%3 || p.size()/3 > 65536 || indices.empty() || indices.size()%3 ||
                *std::max_element(indices.begin(),indices.end()) >= p.size()/3)
                throw std::runtime_error("Invalid skin sheet");
            std::vector<Vertex> verts;
            for (std::size_t i=0; i<p.size()/3; ++i) {
                Vertex vert{};
                vert.position = {p[3*i],p[3*i+1],p[3*i+2]};
                vert.normal = {0, 1, 0};
                if (!uv.empty()) vert.uv = {uv.at(i*2),uv.at(i*2+1)};
                vert.joints[0] = static_cast<std::uint8_t>(joint);
                vert.weights[0] = 255;
                verts.push_back(vert);
            }
            Mesh m;
            m.part = key;
            m.vertices = buffer(gpu, static_cast<unsigned>(verts.size()*sizeof(Vertex)),
                                D3D11_BIND_VERTEX_BUFFER, verts.data());
            m.indices = buffer(gpu, static_cast<unsigned>(indices.size()*sizeof(std::uint16_t)),
                               D3D11_BIND_INDEX_BUFFER, indices.data());
            auto mat = gun_materials.at(fx.at("baseMaterial").get<unsigned>());
            mat.skin_layer = layer;
            mat.additive = !(controller.mask.at(layer) & controller.opaque);
            mat.transparent = mat.additive;
            m.groups.push_back({0,static_cast<unsigned>(indices.size()),mat});
            meshes.push_back(std::move(m));
        };
        for (const auto& [key,layer] : controller.sheets)
            sheet(key.c_str(),layer);
    }
    if (id_sv == "champions-2021-karambit-mvp" &&
        gun_spec.contains("aura") && gun_spec.at("aura").is_object() &&
        manifest.at("offsets").contains("gunAura.mesh")) {
        const auto& aura = gun_spec.at("aura");
        const auto vcount = aura.at("verts").get<std::size_t>();
        const auto icount = aura.at("indices").get<std::size_t>();
        auto data = section(manifest, payload, "gunAura.mesh");
        const auto pos = take<glm::vec3>(data, vcount);
        const auto nrm = take<glm::vec3>(data, vcount);
        const auto idx = take<std::uint16_t>(data, icount);
        std::vector<Vertex> verts;
        verts.reserve(vcount);
        for (std::size_t i = 0; i < vcount; ++i) {
            verts.push_back({pos[i], nrm[i], {0.f, 0.f}, {0, 0, 0, 0}, {255, 0, 0, 0}});
        }
        const auto col = aura.at("color").get<std::array<float, 3>>();
        const float near_w = aura.value("near", 0.09f);
        const float far_w = aura.value("far", 0.15f);
        const float dist = aura.value("distance", 80.f);
        Mesh aura_mesh;
        aura_mesh.part = "aura"; // skin state rules can hide it ("part": "aura")
        aura_mesh.vertices = buffer(gpu, static_cast<unsigned>(verts.size() * sizeof(Vertex)),
                                    D3D11_BIND_VERTEX_BUFFER, verts.data());
        aura_mesh.indices = buffer(gpu, static_cast<unsigned>(idx.size() * sizeof(std::uint16_t)),
                                   D3D11_BIND_INDEX_BUFFER, idx.data());
        for (const auto [w_scale, opacity] : {std::pair{3.6f, 0.12f}, {2.2f, 0.23f}, {1.f, 0.84f}}) {
            Material m;
            m.champions_outline = true;
            m.back_cull = true;
            m.transparent = true;
            m.additive = true;
            m.tint = {0.f, 0.f, 0.f, opacity};
            m.emissive = {col[0], col[1], col[2], 0.f};
            m.outline_params = {near_w * w_scale, far_w * w_scale, dist, 1.f};
            aura_mesh.groups.push_back({0, static_cast<unsigned>(idx.size()), std::move(m)});
        }
        meshes.push_back(std::move(aura_mesh));
    }
    if (gun_spec.contains("sigilOutline") && gun_spec.at("sigilOutline").is_object() &&
        manifest.at("offsets").contains("gunAura.mesh")) {
        const auto& spec = gun_spec.at("sigilOutline");
        const auto verts = spec.at("verts").get<std::size_t>();
        const auto idx_count = spec.at("indices").get<std::size_t>();
        auto data = section(manifest, payload, "gunAura.mesh");
        const auto pos = take<glm::vec3>(data, verts);
        const auto norm = take<glm::vec3>(data, verts);
        const auto uv = take<glm::vec2>(data, verts);
        const auto idx = take<std::uint16_t>(data, idx_count);
        std::vector<SigilOutline::Vertex> interleaved(verts);
        for (std::size_t i = 0; i < verts; ++i) {
            interleaved[i] = {pos[i], norm[i], uv[i]};
        }
        SigilOutline outline;
        outline.vertices = buffer(gpu, static_cast<unsigned>(verts * sizeof(SigilOutline::Vertex)),
                                  D3D11_BIND_VERTEX_BUFFER, interleaved.data());
        outline.indices = buffer(gpu, static_cast<unsigned>(idx_count * sizeof(std::uint16_t)),
                                 D3D11_BIND_INDEX_BUFFER, idx.data());
        outline.constants = buffer(gpu, sizeof(SigilOutline::Constants), D3D11_BIND_CONSTANT_BUFFER);
        outline.index_count = static_cast<unsigned>(idx_count);
        const auto col = spec.at("color");
        outline.color = {col.at(0).get<float>(), col.at(1).get<float>(), col.at(2).get<float>()};
        outline.near_width = spec.at("near").get<float>();
        outline.far_width = spec.at("far").get<float>();
        outline.distance_m = spec.at("distance").get<float>() / 100.f;
        outline.speed = spec.at("speed").get<float>();
        outline.smoke = texture("vct-2026-sigil-outline-smoke.png", false, {255, 255, 255, 255}).legacy.Get();
        outline.scroll = texture("vct-2026-sigil-outline-scroll.png", false, {255, 255, 255, 255}).legacy.Get();
        static constexpr char outline_hlsl[] = R"HLSL(
cbuffer Outline : register(b0) {
    float4x4 modelView;
    float4x4 projection;
    float4 colorOpacity;
    float4 params;
};
Texture2D smokeMap : register(t0);
Texture2D scrollMap : register(t1);
SamplerState wrapSampler : register(s0);
struct Vertex { float3 p : POSITION; float3 n : NORMAL; float2 uv : TEXCOORD; };
struct Pixel { float4 clip : SV_Position; float2 uv : TEXCOORD; };
float3 srgb(float3 c) {
    return lerp(12.92 * c, 1.055 * pow(max(c, 0), 1.0 / 2.4) - .055, step(.0031308, c));
}
Pixel vs_main(Vertex v) {
    float4 viewPos = mul(modelView, float4(v.p, 1));
    float dist = length(viewPos.xyz);
    float w = lerp(params.x, params.y, saturate(dist / max(params.z, 1e-4)));
    float3 displaced = v.p + v.n * w;
    Pixel o;
    o.clip = mul(projection, mul(modelView, float4(displaced, 1)));
    o.uv = v.uv;
    return o;
}
float4 ps_main(Pixel i) : SV_Target {
    float2 drift = float2(params.w, 0);
    float smoke = smokeMap.Sample(wrapSampler, i.uv + drift).r;
    float scroll = scrollMap.Sample(wrapSampler, i.uv - drift).r;
    float a = colorOpacity.a * lerp(.25, 1.0, max(smoke, scroll));
    return float4(colorOpacity.rgb, a);
}
)HLSL";
        const auto ovs = compile_source(outline_hlsl, sizeof(outline_hlsl) - 1, "vs_main", "vs_5_0");
        const auto ops = compile_source(outline_hlsl, sizeof(outline_hlsl) - 1, "ps_main", "ps_5_0");
        require(gpu->CreateVertexShader(ovs->GetBufferPointer(), ovs->GetBufferSize(), nullptr, &outline.vs), "Create sigil outline VS");
        require(gpu->CreatePixelShader(ops->GetBufferPointer(), ops->GetBufferSize(), nullptr, &outline.ps), "Create sigil outline PS");
        const std::array<D3D11_INPUT_ELEMENT_DESC, 3> oinputs{{
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(SigilOutline::Vertex, p), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(SigilOutline::Vertex, n), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SigilOutline::Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        }};
        require(gpu->CreateInputLayout(oinputs.data(), static_cast<unsigned>(oinputs.size()),
                                       ovs->GetBufferPointer(), ovs->GetBufferSize(), &outline.layout),
                "Create sigil outline input layout");
        D3D11_RASTERIZER_DESC ord{};
        ord.FillMode = D3D11_FILL_SOLID;
        ord.FrontCounterClockwise = TRUE;
        ord.DepthClipEnable = TRUE;
        ord.MultisampleEnable = TRUE;
        ord.CullMode = D3D11_CULL_FRONT;
        require(gpu->CreateRasterizerState(&ord, &outline.cull_front), "Create sigil outline front cull");
        ord.CullMode = D3D11_CULL_BACK;
        require(gpu->CreateRasterizerState(&ord, &outline.cull_back), "Create sigil outline back cull");
        sigil_outline = std::move(outline);
    }

    // Skin effects (docs/SKINS_VFX.md): skins listed in data/skins/registry.json bring a descriptor
    // and the meshes the importer packed next to the viewmodel.
    // muzzle-port-v1: the stock muzzle system is keyed by base weapon (skins use their family's weapon).
    std::string weapon_key(id);
    if (weapon_key == "viewmodel" || weapon_key == "default-vandal") {
        weapon_key = "vandal";
    } else if (weapon_key.starts_with("default-")) {
        weapon_key.erase(0, 8);
    }
    const auto registry_path = root / "data/skins/registry.json";
    std::optional<vfx::SkinEntry> entry;
    if (custom) {
        weapon_key = custom->weapon;
        if (optional && custom->vfx) entry = vfx::SkinEntry{"custom-" + std::string(id), "standard", "vfx.json"};
    } else if (std::filesystem::is_regular_file(registry_path)) {
        const auto registry = read_json(registry_path);
        entry = vfx::find_skin(registry, id);
        if (entry) {
            for (const auto& skin : registry.at("skins")) {
                if (skin.value("family", std::string{}) == entry->family &&
                    skin.contains("weapon") && skin.at("weapon").is_string()) {
                    weapon_key = skin.at("weapon").get<std::string>();
                    break;
                }
            }
        }
    }
    // Imported skins carry their descriptor in the pack, one per color. It comes before the registry's file:
    // that file names the pictures of another pack.
    json packed_descriptor;
    if (!custom && has_blob(pack, stem + ".vfx.json")) {
        auto packed = parse(blob(pack, stem + ".vfx.json"));
        if (packed.contains("descriptor")) {
            packed_descriptor = std::move(packed["descriptor"]);
            if (!entry) {
                entry = vfx::SkinEntry{std::string(id), "standard", {}};
            }
        }
    }
    if (levels::owner(id) != id) weapon_key = levels::weapon(id); // level-looks-v1: not in the registry
    json state_spec = entry ? entry->state : json();
    json finisher_spec = entry ? entry->finisher : json();
    if (entry && (!entry->vfx.empty() || !packed_descriptor.is_null())) {
        const auto descriptor_file = custom ? custom->asset(entry->vfx) : root / entry->vfx;
        if (!packed_descriptor.is_null() || std::filesystem::is_regular_file(descriptor_file)) {
            try {
                const json document = packed_descriptor.is_null() ? read_json(descriptor_file) : packed_descriptor;
                if (document.is_object() && document.contains("state")) state_spec = document.at("state");
                if (document.is_object() && document.contains("finisher")) finisher_spec = document.at("finisher");
                auto descriptor = vfx::parse_descriptor(document,
                    packed_descriptor.is_null() ? std::string_view(entry->chroma) : std::string_view("standard"));
                // muzzle-port-v1: the stock muzzle system draws the shot flash; skin fire-only
                // muzzle effects would double it.
                const auto at_muzzle = [](const vfx::Effect& effect) {
                    return effect.bone == "Muzzle" || effect.bone == "MuzzlePoint";
                };
                // A level without the fire effects shoots with the stock flash and tracer.
                const bool plain_fire = levels::locked(id, Part::fire_fx);
                own_muzzle = descriptor.own_muzzle && !plain_fire;
                if (!plain_fire) tracer_color = descriptor.tracer;
                if (!own_muzzle) std::erase_if(descriptor.effects, [&](const vfx::Effect& effect) {
                    return at_muzzle(effect) && effect.on_fire &&
                        !(effect.on_idle || effect.on_ads || effect.on_equip ||
                          effect.on_reload || effect.on_inspect || effect.on_kill || effect.on_finisher);
                });
                for (auto& effect : descriptor.effects | std::views::filter(at_muzzle)) {
                    if (!own_muzzle) effect.on_fire = false;
                }
                levels::gate_effects(id, descriptor.effects);
                std::optional<assets::Pack> vfx_pack_storage;
                const assets::Pack* vfx_pack = &pack;
                std::string vfx_stem = stem;
                if (!has_blob(pack, vfx_stem + ".vfx.json") && entry->family == "kuronami-vandal") {
                    const auto fallback = file.parent_path() / "kuronami-vandal-white.pack";
                    if (std::filesystem::is_regular_file(fallback)) {
                        vfx_pack_storage = assets::read_pack(fallback);
                        vfx_pack = &*vfx_pack_storage;
                        vfx_stem = "aim-viewmodel/kuronami-vandal-white";
                    }
                }
                if (has_blob(*vfx_pack, vfx_stem + ".vfx.json") && has_blob(*vfx_pack, vfx_stem + ".vfx.bin")) {
                    effects = std::make_unique<vfx::System>(gpu, std::move(descriptor),
                        parse(blob(*vfx_pack, vfx_stem + ".vfx.json")),
                        blob(*vfx_pack, vfx_stem + ".vfx.bin").bytes,
                        [&](const std::string& name, bool color) {
                            const auto& texture = texture_from(gpu, textures, *vfx_pack, name, color,
                                                               {255, 255, 255, 255});
                            // Thin sight lines need the smaller mips; without them they break into dots.
                            return packed_descriptor.is_null() ? texture.legacy.Get() : texture.enhanced();
                        },
                        [&](const std::string& name) -> std::span<const std::byte> { return blob(*vfx_pack, "aim-viewmodel/" + name).bytes; });
                }
            } catch (const std::exception& error) {
                // Bad effects never take the gun away; it then shoots with the stock flash.
                own_muzzle = false;
                effects.reset();
                av::log(LogLevel::warning, "Disabled optional VFX for " + std::string(id) + ": " + error.what());
            }
        }
    }
    // An imported knife names the rule of its own outline in its pack; registry and descriptor rules come first.
    if (state_spec.is_null() && gun_spec.contains("sigilOutline") && gun_spec.at("sigilOutline").contains("state")) {
        state_spec = gun_spec.at("sigilOutline").at("state");
    }
    load_skin_state(gpu, pack, id, state_spec, finisher_spec);
    if (muzzle_bone_ >= 0) {
        try {
            const auto layers = FileLayers::upward(root);
            muzzle = MuzzleFlash::load(gpu, root, optional && custom && custom->has('m') ? id : std::string_view(weapon_key),
                [&](const std::string& name, bool color) -> ID3D11ShaderResourceView* {
                    const auto key = "upstream:" + name + (color ? ":color" : ":linear");
                    if (const auto it = textures.find(key); it != textures.end()) {
                        return it->second.legacy.Get();
                    }
                    auto file = layers.resolve(std::filesystem::path("aim-viewmodel") / name);
                    if (custom && custom->has('m') && std::filesystem::is_regular_file(custom->asset(std::filesystem::path("viewmodel") / name)))
                        file = custom->asset(std::filesystem::path("viewmodel") / name);
                    if (!file) return nullptr;
                    const auto bytes = assets::read_asset_bytes(*file);
                    const auto decoded = assets::decode_image(bytes, name,
                        color ? assets::ImageUsage::color : assets::ImageUsage::linear);
                    return textures.emplace(key, upload(gpu, decoded, color, false))
                        .first->second.legacy.Get();
                });
        } catch (const std::exception& exception) {
            muzzle.reset();
            av::log(LogLevel::warning, std::string("Muzzle flash unavailable: ") + exception.what());
        }
    }

    if (stock_s0 && !is_headhunter && !locomotion) {
        const auto walk = clips.find("armsWalk"), run = clips.find("armsRun");
        if (walk != clips.end() && run != clips.end() &&
            walk->second.duration > 0.f && run->second.duration > 0.f) {
            stock_stride.emplace(walk->second, run->second, arms.bind);
        }
    }
    if (controller.program.empty()) {
        static AssetFlight<ID3D11Device*, ShaderSet> cache;
        shaders = cache.get(gpu, [&] {
            // AIMVAL_STUDIO_CHANNEL: draw one input of the lit pixel instead of the result, to find out why a skin looks wrong.
            // 1 base color, 2 metalness, 3 roughness, 4 occlusion, 5 normal, 6 glow, 7 reflected environment, 8 direct light,
            // 9 specular mask ("gunLight" materials).
            if (const auto* channel = std::getenv("AIMVAL_STUDIO_CHANNEL"); channel && *channel >= '1' && *channel <= '9')
                return make_shaders(gpu, std::string("#define AV_STUDIO_CHANNEL ") + *channel + "\n" + shader, true);
            return make_shaders(gpu, shader, true);
        }, "stock-shaders");
    } else {
        shaders = make_shaders(gpu, controller.program, false);
        if (const auto* own = custom_skins::find(id)) warm_skin_family(*own, shader); // skin-shader-cache-v1
    }
    vs = shaders->vs;
    ps = shaders->ps;
    opaque_ps = shaders->opaque;
    emissive_ps = shaders->emissive;
    const auto& vertex = shaders->vertex;
    constexpr D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv)},
        {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, offsetof(Vertex, joints)},
        {"BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Vertex, weights)},
        {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, tangent)},
    };
    require(gpu->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
        vertex->GetBufferPointer(), vertex->GetBufferSize(), &layout), "Create viewmodel layout");
    constants = buffer(gpu, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER);
    const D3D11_BUFFER_DESC bone_desc{static_cast<UINT>(sizeof(palette)), D3D11_USAGE_DYNAMIC,
                                      D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE};
    require(gpu->CreateBuffer(&bone_desc, nullptr, &bone_buffer), "Create viewmodel bones");
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(gpu->CreateSamplerState(&sampling, &sampler), "Create viewmodel sampler");
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    require(gpu->CreateSamplerState(&sampling, &clamped), "Create viewmodel clamp sampler");
    sampling.Filter = D3D11_FILTER_ANISOTROPIC;
    sampling.MaxAnisotropy = D3D11_REQ_MAXANISOTROPY;
    sampling.MipLODBias = -.5f;
    require(gpu->CreateSamplerState(&sampling, &valorant_clamped),
            "Create viewmodel detail clamp sampler");
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    require(gpu->CreateSamplerState(&sampling, &valorant_sampler),
            "Create viewmodel detail sampler");
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = true;
    rasterizer.MultisampleEnable = true;
    require(gpu->CreateRasterizerState(&rasterizer, &raster), "Create viewmodel rasterizer");
    rasterizer.FrontCounterClockwise = TRUE;
    rasterizer.CullMode = D3D11_CULL_FRONT;
    require(gpu->CreateRasterizerState(&rasterizer, &raster_cull_front), "Create viewmodel front cull");
    rasterizer.CullMode = D3D11_CULL_BACK;
    require(gpu->CreateRasterizerState(&rasterizer, &raster_cull_back), "Create viewmodel back cull");
    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.BlendEnable = true;
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(gpu->CreateBlendState(&blending, &blend), "Create viewmodel transparency");
    target.DestBlend = D3D11_BLEND_ONE;
    target.DestBlendAlpha = D3D11_BLEND_ONE;
    require(gpu->CreateBlendState(&blending, &additive_blend), "Create viewmodel additive");
    target.SrcBlend = D3D11_BLEND_ONE;
    require(gpu->CreateBlendState(&blending, &light_blend), "Create viewmodel light");
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    D3D11_DEPTH_STENCIL_DESC alpha_depth{};
    alpha_depth.DepthEnable = true;
    alpha_depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    alpha_depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(gpu->CreateDepthStencilState(&alpha_depth, &blend_depth), "Create viewmodel glass depth");
    if (muzzle) {
        // muzzle-port-v1: the held model writes stencil 1 so the flash can be masked against it.
        auto mask = alpha_depth;
        mask.StencilEnable = true;
        mask.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
        mask.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
        mask.FrontFace = mask.BackFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                                         D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};
        require(gpu->CreateDepthStencilState(&mask, &muzzle_mask_alpha), "Create muzzle glass mask");
        mask.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        mask.DepthFunc = D3D11_COMPARISON_LESS;
        require(gpu->CreateDepthStencilState(&mask, &muzzle_mask), "Create muzzle viewmodel mask");
    }
}

void Viewmodel::Impl::upload_bones(ID3D11DeviceContext* context, std::size_t count)
{
    D3D11_MAPPED_SUBRESOURCE mapping{};
    require(context->Map(bone_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping), "Map viewmodel bones");
    std::memcpy(mapping.pData, palette.data(), std::min(count, palette.size()) * sizeof(glm::mat4));
    context->Unmap(bone_buffer.Get(), 0);
}

void Viewmodel::Impl::resize(unsigned w, unsigned h, unsigned aa)
{
    if (depth && w == width && h == height && aa == samples) {
        return;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = desc.ArraySize = 1;
    desc.SampleDesc.Count = aa;
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> texture;
    require(device->CreateTexture2D(&desc, nullptr, &texture), "Create viewmodel depth texture");
    require(device->CreateDepthStencilView(texture.Get(), nullptr, depth.ReleaseAndGetAddressOf()),
            "Create viewmodel depth view");
    width = w;
    height = h;
    samples = aa;
}

void Viewmodel::Impl::prepare(const ViewmodelInput& input)
{
    Pose a = arms.bind;
    Pose g = gun.bind;
    const auto sample = [&](const char* key, float time, bool loop, Pose& out) {
        const auto it = clips.find(key);
        if (it != clips.end()) {
            it->second.sample(time, loop, out);
        }
    };

    bool visual_kunai = false;
    if (naru) {
        // port: app/site/aim-viewmodel/naru-kami.mjs:41-53 (formAt) @91eb5be
        if (input.melee_transform) {
            const float swap_delay = input.melee_from_kunai ? naru->swap_kunai : naru->swap_katana;
            visual_kunai = input.inspect_seconds >= swap_delay
                ? input.melee_kunai : input.melee_from_kunai;
        } else {
            visual_kunai = input.melee_kunai;
        }
        if (input.equip_seconds >= 0.f &&
            (input.inspect_seconds < 0.f || input.equip_seconds < input.inspect_seconds)) {
            visual_kunai = naru->start_kunai;
        }
    }
    // port: app/site/aim-viewmodel/naru-kami.mjs:24-27 (idle wrapper) @91eb5be
    if (naru && visual_kunai) {
        naru->kunai_idle.sample(0, false, a);
    } else if (holoflare && input.holoflare_alien) {
        sample("armsAlienIdle", 0, false, a);
    } else {
        sample("armsIdle", 0, false, a);
        if (holoflare && input.grounded && input.moving < 1.f && clips.contains("armsIdleMotion")) {
            Pose idle = a;
            sample("armsIdleMotion", input.seconds, true, idle);
            blend_pose(a, idle, 1.f - std::clamp(input.moving, 0.f, 1.f));
        }
    }
    const bool alien_draw = holoflare && input.holoflare_alien &&
                            holoflare->arm_equip && holoflare->gun_equip;
    const auto& draw_arms = alien_draw ? holoflare->arm_equip : arm_equip;
    const auto& draw_gun = alien_draw ? holoflare->gun_equip : gun_equip;
    // Idle loops for skins that ship an animated idle (orb and turbine); one frame clips stay still.
    sample("gunIdle", input.seconds, true, g);
    const auto gun_idle_at = [&](float time, Pose& out) { sample("gunIdle", time, true, out); };
    if (part_moves) {
        part_moves->advance(input.seconds, {input.fire_seconds, input.eliminations ? input.elimination_seconds : -1.f,
                                            input.equip_seconds, input.reload_seconds, input.inspect_seconds},
                            input.magazine_size, input.ads > .5f);
        part_moves->apply_idle(g, gun_idle_at);
    }
    const Pose idle_gun = g;
    // odin-pins-v1: DXHU7cEs.js samples gunIdle at 0 over the pinned bones after gunFire, so the
    // Odin's feed cover (Reflex), mag rotator and muzzle stay put while the bolt cycles.
    const auto pin_gun_idle = [&](Pose& out) {
        const bool pin_reflex = ads_fire_additive < 1.f && reflex_bone >= 0 &&
            static_cast<std::size_t>(reflex_bone) < out.size();
        if (gun_idle_pins.empty() && !pin_reflex) return;
        Pose rest = gun.bind;
        sample("gunIdle", 0, false, rest);
        for (const int bone : gun_idle_pins) out[static_cast<std::size_t>(bone)] = rest[static_cast<std::size_t>(bone)];
        if (pin_reflex) out[static_cast<std::size_t>(reflex_bone)] = rest[static_cast<std::size_t>(reflex_bone)];
    };
    // equip-ads-cut-v1: ADS cuts the draw clip (any time, ads-during-draw-v1); the frozen draw pose eases
    // out over 0.15 s and the ADS weight eases in on the same clock (DXHU7cEs.js equipAdsWeight).
    constexpr float equip_cut_blend = .15f;
    if (input.seconds < equip_blend_at) {
        equip_cut_at = -1.f;
        equip_blend_at = -1e9f;
    }
    const float equip_at = input.seconds - input.equip_seconds;
    const bool equip_cut = input.equip_seconds >= 0.f && equip_cut_at >= 0.f &&
        std::abs(equip_at - equip_cut_at) < 1e-3f;
    const float equip_cut_u = equip_cut
        ? std::clamp((input.seconds - equip_blend_at) / equip_cut_blend, 0.f, 1.f) : 1.f;
    const float equip_ads_weight = equip_cut_u * equip_cut_u * (3.f - 2.f * equip_cut_u);
    const auto ads = std::clamp(input.ads, 0.f, 1.f) * equip_ads_weight;
    Pose ads_pose;
    if (ads > 0 && clips.contains("armsAds")) {
        ads_pose = a;
        sample("armsAds", 0, false, ads_pose);
    }
    const auto equipping = [&](const auto& clip) {
        return clip && input.equip_seconds * clip->rate < clip->tracks.duration;
    };
    const auto playing = [&](const char* arms_key, const char* gun_key, float seconds) {
        const auto active = [&](const char* name) {
            const auto clip = clips.find(name);
            return clip != clips.end() && seconds < clip->second.duration;
        };
        return seconds >= 0 && (active(arms_key) || active(gun_key));
    };
    const bool is_melee = !stock_s0 && !is_bladestorm && !chamber_motion &&
        (input.is_melee || (!input.native_graph_frame && !graph && !locomotion));
    const bool shot_since_equip = input.fire_seconds >= 0 && input.fire_seconds <= input.equip_seconds;
    const bool inspect_since_equip = (is_melee || chamber_motion || (stock_s0 && clips.contains("armsInspect"))) && input.inspect_seconds >= 0 &&
        input.inspect_seconds <= input.equip_seconds;
    const bool quick = is_bladestorm && input.bladestorm_quick && clips.contains("armsQuickEquip");
    const bool tour_intro = tour_intro_ready && input.tourdeforce_initial_equip &&
                            clips.contains("armsReload") && clips.contains("gunReload");
    const bool equip = input.equip_seconds >= 0 && !shot_since_equip && !inspect_since_equip &&
        !equip_cut && (tour_intro ? playing("armsReload", "gunReload", input.equip_seconds)
                      : quick ? playing("armsQuickEquip", "gunQuickEquip", input.equip_seconds)
                             : equipping(draw_arms) || equipping(draw_gun));
    // Guns inspect only with a rifle motion block (DXHU7cEs.js kuronamiInspect = rifleMotion ? ...).
    const bool rifle_inspect = !is_melee && inspect_blend_in > 0.f;
    // A gun can inspect as soon as it may fire, before its draw clip ends. The sound starts then, so the clip must too:
    // waiting for the draw to end would jump into the middle of the inspect.
    const bool inspect_cuts = !is_melee && ((rifle_inspect && clips.contains("armsInspect")) || split_inspect) &&
        av::melee::inspect_cuts_draw(input.inspect_seconds, input.equip_seconds, input.fire_seconds);
    // ads-during-draw-v1: aiming cuts the draw clip at any time, not only after its ready time.
    const bool cut_now = equip && (input.ads > 0.f || inspect_cuts);
    const bool reload = input.reload_seconds >= 0 &&
        ((clips.contains("armsReload") && clips.contains("gunReload")) ||
         playing("armsReload", "gunReload", input.reload_seconds));
    const auto inspect_clip = clips.find("armsInspect");
    const float inspect_length = inspect_limit > 0.f ? inspect_limit :
        (inspect_clip == clips.end() ? 0.f : inspect_clip->second.duration);
    const bool clip_inspect = !equip && !reload && inspect_clip != clips.end() &&
        (is_melee || (rifle_inspect && input.ads <= 0.f)) &&
        input.inspect_seconds >= 0 && input.inspect_seconds < inspect_length &&
        !(input.fire_seconds >= 0 && input.fire_seconds <= input.inspect_seconds);
    // port: app/site/next/js/DXHU7cEs.js:5 (br, inspecting condition) and 109 (pick) @91eb5be
    const MeleeMontage* active_inspect = melee_inspect ? &*melee_inspect : nullptr;
    const std::vector<MeleeMontage>* active_attacks = &melee_attacks;
    const MeleeMontage* active_heavy = melee_heavy ? &*melee_heavy : nullptr;
    if (holoflare && input.holoflare_event_alien) {
        if (holoflare->inspect) active_inspect = &*holoflare->inspect;
        if (holoflare->heavy) active_heavy = &*holoflare->heavy;
    }
    if (naru) {
        if (input.melee_transform) {
            active_inspect = input.melee_kunai
                ? (naru->to_kunai ? &*naru->to_kunai : nullptr)
                : (naru->to_katana ? &*naru->to_katana : nullptr);
        } else if (input.melee_kunai) {
            active_inspect = naru->kunai_inspect ? &*naru->kunai_inspect : nullptr;
        }
        if (input.melee_kunai && !naru->kunai_attacks.empty()) {
            active_attacks = &naru->kunai_attacks;
        }
        if (input.melee_kunai) {
            active_heavy = naru->kunai_heavy ? &*naru->kunai_heavy : nullptr;
        }
    }
    const bool melee_inspecting = active_inspect &&
        av::melee::inspect_running(input.inspect_seconds, active_inspect->duration,
            input.fire_seconds, input.reload_seconds, input.equip_seconds, input.ads,
            active_inspect->looping);
    const bool phase_inspect = split_inspect && !melee_inspect && !equip && !reload &&
        av::melee::inspect_running(input.inspect_seconds, phases_seconds, input.fire_seconds,
                                   input.reload_seconds, input.equip_seconds, input.ads);
    const bool inspect = melee_inspecting || clip_inspect || phase_inspect;
    // DXHU7cEs.js:40,133-141 @91eb5be (bb, __aimFrame and __aimGunParent).
    const bool native_frame = input.native_graph_frame && graph && ik.wgo >= 0 &&
        !is_melee && !equip && !reload && !inspect;
    if (native_frame && !ads_pose.empty()) blend_pose(a, ads_pose, ads);
    const bool first_frame = last_seconds < 0.f || input.seconds < last_seconds;
    const bool new_equip = input.equip_seconds >= 0.f && equip_at > last_seconds + .001f;
    const float dt = graph_state.begin_frame(input.seconds, last_seconds, input.equip_seconds);
    last_seconds = input.seconds;
    const float raw_speed = std::hypot(input.forward_speed, input.right_speed);
    const float speed_mps = raw_speed > 1e-5f ? raw_speed : input.moving * input.run_speed;
    if (input.warmup_seconds > 0.f) {
        // Capture aid: settle the state tracks so the first drawn frame shows the target pose.
        for (float t = 0.f; t < input.warmup_seconds; t += 1.f / 60.f) {
            graph_state.update(1.f / 60.f, speed_mps, input.run_speed, input.grounded,
                               input.crouch_alpha);
        }
    }
    graph_state.update(dt, speed_mps, input.run_speed, input.grounded, input.crouch_alpha);
    const auto recoil = procedural_recoil_kick(input.fire_seconds, input.recoil_pitch,
                                               input.recoil_yaw, input.firing_error,
                                               input.fire_tick, input.left_handed,
                                               tuning.kick_distance);
    const float fallback_envelope = fallback_fire_envelope(input.fire_seconds, input.fire_burst_span,
        input.fire_burst_index > 0 ? input.fire_interval_seconds : 0.f);
    if (is_melee) {
        melee_airborne.update(dt, input.grounded, input.vertical_speed);
    } else {
        melee_airborne.reset();
    }

    const auto moving = std::clamp(input.moving, 0.f, 1.f);
    const float mirror = input.left_handed ? -1.f : 1.f;
    const glm::vec2 aim_primary{mirror * input.aim_yaw, input.aim_pitch};
    const glm::vec2 aim_secondary{mirror * input.aim_yaw2, input.aim_pitch2};
    // port: app/site/aim-ads/graph-runtime.mjs (_n.pose: locomotion weight
    // 1 - locoKickScale * kick, __aimAdsMovementGain, secondaryAlpha 1 - 0.8 zoomed) @f74986c
    const auto apply_layers = [&](const FpGraph& layer) {
        layer.apply(a, arms, input.seconds, moving, ads, aim_primary, &graph_state,
                    recoil.loco_scale * (1.f + 2.f * ads * moving), aim_secondary,
                    1.f - .8f * ads);
    };
    const bool animated = input.seconds > 0 || input.moving > 0 || input.aim_yaw ||
        input.aim_pitch || !input.grounded || input.crouch_alpha > 0 ||
        graph_state.land_blend > 0;
    const auto fire_time = [&](const char* key) {
        const auto clip = clips.find(key);
        return scale_fire_to_interval && input.fire_interval_seconds > 0.f && clip != clips.end()
            ? input.fire_seconds * clip->second.duration / input.fire_interval_seconds
            : input.fire_seconds;
    };
    const bool alt_fire = (stock_s0 || is_melee || folder_actions) && input.fire_heavy && clips.contains("armsFireAlt");
    const bool zoom_fire = stock_s0 && input.muzzle_zoomed.value_or(ads > .5f) &&
        clips.contains("armsFireZoomed");
    const char* arms_fire = alt_fire ? "armsFireAlt" : zoom_fire ? "armsFireZoomed" : "armsFire";
    const bool alt_gun = (alt_fire && !folder_actions && (!stock_s0 || clips.contains("gunFireAlt"))) ||
        (folder_actions && input.fire_heavy && clips.contains("gunFireAlt"));
    const char* gun_fire = alt_gun ? "gunFireAlt" :
        zoom_fire && clips.contains("gunFireZoomed") ? "gunFireZoomed" : "gunFire";
    const auto fire_clip = clips.find(gun_fire);
    const bool gun_firing = input.fire_seconds >= 0 && fire_clip != clips.end() &&
        input.fire_seconds < fire_clip->second.duration;
    const bool generic_swing = playing(arms_fire, gun_fire, input.fire_seconds);
    const auto* selected_melee = (input.melee_heavy || (folder_melee_active && input.fire_heavy)) ?
        active_heavy :
        (active_attacks->empty() ? nullptr :
            &(*active_attacks)[input.melee_combo % active_attacks->size()]);
    if (holoflare && input.holoflare_event_alien && !input.melee_heavy) {
        const auto& alien = holoflare->attacks[input.melee_combo % holoflare->attacks.size()];
        if (alien) selected_melee = &*alien;
    }
    const bool swing = generic_swing && !(folder_melee_active && selected_melee && !alt_fire);
    const bool melee_swinging = !reload && !equip && !alt_fire && !melee_inspecting && !phase_inspect &&
        is_melee && selected_melee && input.fire_seconds >= 0.f &&
        input.fire_seconds < selected_melee->duration;
    const bool inspect_visible = is_melee && inspect && !equip && !reload && !(alt_fire && swing) &&
        !input.hidden && input.ability_clip_weight <= 0.f;
    if (first_frame || new_equip) stride = {};
    if (melee_stride || stock_stride) {
        const bool ordinary = !native_frame && !equip && !reload && !inspect && !melee_swinging &&
            !swing && !gun_firing && !input.hidden && !input.melee_transform && ads <= 0.f &&
            input.ability_clip_weight <= 0.f;
        stride.advance(dt, std::min(moving, graph_state.move_blend), graph_state.run_blend,
            graph_state.crouch_blend, melee_stride ? melee_stride->seconds(false) : stock_stride->seconds(false),
            melee_stride ? melee_stride->seconds(true) : stock_stride->seconds(true), ordinary && input.grounded);
    }
    // A held Naru inspect starts an authored form transformation, not a second press.
    const bool restarting = inspect_restart.begin(inspect_visible ? input.melee_inspect_tick : -1,
        first_frame || new_equip || input.melee_transform);
    // An inspect can start at gameplay ready while the decorative draw is still moving.
    // Blend from that draw pose, not from idle; don't resurrect the draw after an attack.
    constexpr float knife_draw_blend = .12f;
    Pose inspect_draw_arms, inspect_draw_gun;
    if (!restarting && is_melee && inspect && input.inspect_seconds >= 0.f &&
        input.inspect_seconds < knife_draw_blend && !equip_cut &&
        !(input.fire_seconds >= input.inspect_seconds && shot_since_equip)) {
        const float at_draw = input.equip_seconds - input.inspect_seconds;
        const auto capture = [&](const auto& clip, const Pose& base, Pose& from) {
            if (clip && at_draw >= 0.f && at_draw * clip->rate < clip->tracks.duration) {
                from = base;
                apply_equip(from, *clip, at_draw);
            }
        };
        capture(draw_arms, a, inspect_draw_arms);
        capture(draw_gun, g, inspect_draw_gun);
    }
    // Default spare hidden unless an active magazine handoff or manifest spareWindow reveals it.
    show_reload_round = false;
    const auto round_visible = [&](float t, float duration) {
        // Compare seconds directly so an exact seat event doesn't round down a frame.
        return reload_round_window[1] <= reload_round_window[0] ||
            (t >= duration * reload_round_window[0] && t < duration * reload_round_window[1]);
    };
    hide_spare = stock_s0 || !reload || cosmetic_reload;
    hide_magazine = false;
    const bool per_round_outro = stock_pump || marshal_outro;
    // Marshal seats the last round before the simulated reload ends; Bucky seats it at the end.
    const float close_lead = marshal_outro ? float(av::reload::shell_interval - av::reload::shell_seat) : 0.f;
    if (per_round_outro && reload && input.reload_per_round && input.reload_duration_seconds > 0.f) {
        per_round_end = input.seconds + input.reload_duration_seconds - input.reload_seconds;
        per_round_draw = equip_at;
        last_reload_shot = input.fire_tick;
    }
    const float since_round_end = input.seconds - per_round_end;
    const float since_last_seat = std::max(0.f, since_round_end + close_lead);
    bool per_round_closing = false;
    float closing_loco_weight = 1.f;
    // A render hitch can skip the frame on which firing interrupted a Marshal
    // insert. A new shot ID still retires that old closing pose.
    const bool marshal_interrupted = marshal_outro && input.fire_tick > last_reload_shot;
    if (per_round_outro && !reload && (since_round_end < -.02f || std::abs(equip_at - per_round_draw) > .02f ||
        marshal_interrupted || equip || inspect || input.ads > 0.f || (input.fire_seconds >= 0.f && input.fire_seconds <= since_round_end + .02f)))
        per_round_end = -1.f;
    if (reload) {
        const bool empty = stock_s0 && input.empty_reload &&
            clips.contains("armsReloadEmpty") && clips.contains("gunReloadEmpty");
        const char* hands = empty ? "armsReloadEmpty" : "armsReload";
        const char* mechanism = empty ? "gunReloadEmpty" : "gunReload";
        float target_reload_s = stock_s0 && input.reload_duration_seconds > 0.f
            ? input.reload_duration_seconds : reload_clip_seconds;
        if (stock_s0 && clips.contains("gunReloadEmpty") && !empty &&
            input.reload_duration_seconds <= 0.f) {
            // Doublesniper partial reload (1 round left) is 2.3 s vs 3.8 s empty.
            target_reload_s = 2.3f;
        }
        const auto hand_clip = clips.find(hands);
        const auto mech = clips.find(mechanism);
        // Clip space and simulation share the active span. Keep notify windows
        // in source space so trimming idle tails never shifts magazine visibility.
        const auto timing = empty ? av::reload::timing("outlaw", true) : reload_timing;
        float phase = target_reload_s > 0.f
            ? std::clamp(input.reload_seconds / target_reload_s, 0.f, 1.f) *
                float(timing.active_end) / float(timing.last) : 0.f;
        if (bandit_recovery && !empty) phase = bandit_reload_phase(phase);
        const auto track_time = [&](float duration, const std::array<float, 2>& loop) {
            if (!(target_reload_s > 0.f)) return input.reload_seconds;
            const auto [lo, hi] = loop;
            if (!input.reload_per_round || !(lo > 0 && lo < hi && hi < duration))
                return phase * duration;
            constexpr float interval = float(av::reload::shell_interval);
            constexpr float seat_at = float(av::reload::shell_seat);
            const float seat = duration * float(timing.seat) / float(timing.last);
            const float elapsed = std::clamp(input.reload_seconds, 0.f, target_reload_s);
            if (stock_pump) {
                // Intro: frames 0..30 at native speed; each subsequent 14..42
                // loop lasts 0.5 s, and reaches frame 30 on every ammo commit.
                if (elapsed <= interval) return seat * (elapsed / interval);
                const float cycle = std::fmod(elapsed - interval, interval) / interval;
                const float pos = seat + cycle * (hi - lo);
                return pos < hi ? pos : lo + (pos - hi);
            }
            // Only the final Marshal insert enters the authored ending. The first
            // 0.1875 s already belong to this clip, not to a sped-up finish.
            if (marshal_outro && elapsed >= target_reload_s - close_lead)
                return seat + (elapsed - (target_reload_s - close_lead));
            const float start = interval * std::floor(elapsed / interval);
            if (start >= target_reload_s) return duration;
            const float age = elapsed - start;
            if (age < seat_at)
                return std::lerp(start > 0 ? lo : 0.f, seat, age / seat_at);
            const bool last = start + interval >= target_reload_s;
            return std::lerp(seat, last ? duration : hi, (age - seat_at) / (interval - seat_at));
        };
        const float reload_time = hand_clip != clips.end()
            ? track_time(hand_clip->second.duration, arm_loop) : input.reload_seconds;
        const float gun_time = stock_s0 && mech != clips.end()
            ? track_time(mech->second.duration, gun_loop) : reload_time;
        sample(hands, reload_time, false, a);
        sample(mechanism, gun_time, false, g);
        // Only a partial Outlaw uses Bullet3. The empty clip carries both
        // incoming rounds on its chamber bones. Marshal reuses Bullet per loop.
        show_reload_round = stock_s0 && !empty;
        if (mech != clips.end() && reload_round_window[1] > reload_round_window[0])
            show_reload_round = round_visible(gun_time, std::max(.001f, mech->second.duration));
        if (stock_s0 && target_reload_s > 0.f) {
            hide_magazine = magazine_window[1] > magazine_window[0] &&
                phase >= magazine_window[0] && phase < magazine_window[1];
            if (spare_window[1] > spare_window[0] && !cosmetic_reload)
                hide_spare = !(phase >= spare_window[0] && phase < spare_window[1]);
        }
        if (mag_main >= 0) {
            // The exported track parks the old magazine offscreen and teleports it back once the
            // new one seats. Hide the old magazine as soon as Show-Hide_1PMagazine_State_C starts
            // (frame 38.5 / 0.21839) so it never tilts out of the magwell beside the spare mag.
            const float frame = gun_time * mag_fps + 1e-6f;
            const bool seated = frame >= 81.f;
            const float hide_start = stock_s0 && magazine_window[0] > 0.f
                ? magazine_window[0] * 176.f : 56.f;
            hide_magazine = frame >= hide_start && !seated;
            hide_spare = !(frame >= 9.f && !seated);
            const auto& rest = gun.bind[static_cast<std::size_t>(mag_main)];
            auto& spare = g[static_cast<std::size_t>(mag_spare)];
            if (frame >= 76.f && !seated) {
                const float u = (frame - 76.f) / 5.f;
                const float w = u * u * (3.f - 2.f * u);
                spare.position = glm::mix(spare.position, rest.position, w);
                spare.rotation = glm::slerp(spare.rotation, rest.rotation, w);
            }
            if (seated && frame < 82.f) {
                g[static_cast<std::size_t>(mag_main)].position = rest.position;
                g[static_cast<std::size_t>(mag_main)].rotation = rest.rotation;
            }
        }
    } else if (per_round_outro && per_round_end >= 0.f && since_round_end >= -.02f &&
               clips.contains("armsReload") && clips.contains("gunReload") &&
               since_last_seat < clips.at("armsReload").duration * (1.f - float(reload_timing.seat) / reload_timing.last)) {
        // The last shell is seated: gameplay is ready now. Let only idle display
        // the authored closing motion at 1x; fire, inspect, swap and ADS preempt it.
        const float u = float(reload_timing.seat) / reload_timing.last;
        per_round_closing = true;
        const float arm_duration = clips.at("armsReload").duration;
        const float arm_time = u * arm_duration + since_last_seat;
        sample("armsReload", arm_time, false, a);
        const float gun_duration = clips.at("gunReload").duration;
        const float gun_time = u * gun_duration + since_last_seat;
        sample("gunReload", gun_time, false, g);
        // Marshal's visible round follows its animated socket through the return.
        show_reload_round = marshal_outro && round_visible(gun_time, gun_duration);
        // Ease walking back over the final nine settled frames, not on the ammo event.
        const float settle = std::clamp(1.f - (arm_duration - arm_time) / .15f, 0.f, 1.f);
        closing_loco_weight = settle * settle * (3.f - 2.f * settle);
    } else if (equip) {
        if (tour_intro) {
            sample("armsReload", input.equip_seconds, false, a);
            sample("gunReload", input.equip_seconds, false, g);
        } else if (quick) {
            sample("armsQuickEquip", input.equip_seconds, false, a);
            sample("gunQuickEquip", input.equip_seconds, false, g);
        } else if (draw_arms) {
            apply_equip(a, *draw_arms, input.equip_seconds);
        }
        if (!tour_intro && !quick && draw_gun) {
            apply_equip(g, *draw_gun, input.equip_seconds);
        }
        if (cut_now) {
            equip_cut_arms = a;
            equip_cut_gun = g;
            equip_cut_at = equip_at;
            equip_blend_at = input.seconds;
        }
    } else if (alt_fire && swing) {
        sample(arms_fire, fire_time(arms_fire), false, a);
        sample(gun_fire, fire_time(gun_fire), false, g);
    } else if (melee_inspecting || melee_swinging) {
        const auto& montage = melee_inspecting ? *active_inspect : *selected_melee;
        const float elapsed = melee_inspecting ? input.inspect_seconds : input.fire_seconds;
        const auto weight = av::melee::montage_weight(elapsed,
            montage.duration, melee_inspecting && restarting ? 0.f : montage.blend_in,
            montage.blend_out, montage.looping);
        if (weight > 0.f) {
            const float sample_time = melee_inspecting
                ? av::melee::montage_time(elapsed, montage.duration, montage.loop_start,
                                          montage.looping)
                : elapsed;
            auto arms_target = a;
            montage.arms.sample(sample_time, false, arms_target);
            blend_pose(a, arms_target, weight);
            if (montage.gun) {
                auto gun_target = g;
                montage.gun->sample(sample_time, false, gun_target);
                blend_pose(g, gun_target, weight);
            }
        }
    } else if (phase_inspect) {
        const float t = input.inspect_seconds;
        const bool opening = t < intro_seconds;
        const bool middle = !opening && t < intro_seconds + loop_seconds;
        const float local = opening ? t : middle ? t - intro_seconds : t - intro_seconds - loop_seconds;
        sample(opening ? "armsInspectIntro" : middle ? "armsInspectLoop" : "armsInspectEnd", local, false, a);
        sample(opening ? "gunInspectIntro" : middle ? "gunInspectLoop" : "gunInspectEnd", local, false, g);
    } else if (inspect && rifle_inspect) {
        // DXHU7cEs.js if(inspecting): sample over the arm base, then blend back by 1 - weight.
        const float t = input.inspect_seconds;
        const float weight = std::clamp(std::min(t / inspect_blend_in,
            (inspect_length - t) / inspect_blend_out), 0.f, 1.f);
        auto target = a;
        // A buffered inspect can start before the visual draw clip has reached
        // its idle tail. Crossfade from the drawn pose, not a frame of idle.
        const float at_draw = input.equip_seconds - t;
        if ((stock_s0 || tour_intro) && t < inspect_blend_in && at_draw >= 0.f) {
            if (tour_intro && playing("armsReload", "gunReload", at_draw)) {
                sample("armsReload", at_draw, false, a);
                sample("gunReload", at_draw, false, g);
            } else if (stock_s0) {
                if (arm_equip && at_draw * arm_equip->rate < arm_equip->tracks.duration)
                    apply_equip(a, *arm_equip, at_draw);
                if (gun_equip && at_draw * gun_equip->rate < gun_equip->tracks.duration)
                    apply_equip(g, *gun_equip, at_draw);
            }
        }
        // Blend only at the ends of the complete action. The intro plays once.
        const float sample_time = inspect_limit > 0.f && t > inspect_loop_start
            ? inspect_loop_start + std::fmod(t - inspect_loop_start, inspect_cycle - inspect_loop_start)
            : t;
        inspect_clip->second.sample(sample_time, false, target);
        if (chamber_motion || (stock_s0 && sample_inspect_objects)) {
            auto gun_target = g;
            sample("gunInspect", sample_time, false, gun_target);
            blend_pose(g, gun_target, weight);
        } else if (inspect_limit > 0.f || sample_inspect_objects) {
            sample("gunInspect", sample_time, false, g);
        }
        blend_pose(a, target, weight);
    } else if (inspect) {
        sample("armsInspect", input.inspect_seconds, false, a);
        sample("gunInspect", input.inspect_seconds, false, g);
    } else if (native_frame && graph->has_fire() && (animated || input.fire_seconds >= 0)) {
        // The graph's fire montage is additive and blends out, so bob and aim sway keep running
        // through a spray instead of switching off for every shot.
        if (input.fire_seconds >= 0) {
            // ads-fire-scale-v1: skins with their own (canted) ADS pose turn the stock arm kick off
            // while aimed; the ADS recoil below still moves the gun.
            const auto unkicked = ads_fire_additive < 1.f ? a : Pose{};
            graph->apply_fire(a, arms, input.fire_seconds, tuning.fire_blend_in,
                              tuning.fire_blend_out);
            const float drop = (1.f - ads_fire_additive) * std::clamp(input.ads, 0.f, 1.f);
            if (drop > 0.f) blend_pose(a, unkicked, drop);
        }
        apply_layers(*graph);
        if (gun_firing) {
            sample(gun_fire, input.fire_seconds, false, g);
            pin_gun_idle(g);
        }
    } else if (!is_bladestorm && swing) {
        sample(arms_fire, fire_time(arms_fire), false, a);
        sample(gun_fire, fire_time(gun_fire), false, g);
        pin_gun_idle(g);
    } else if (animated) {
        if (native_frame) {
            apply_layers(*graph);
        } else if (is_melee && melee_stride) {
            melee_stride->apply(a, arms, stride, graph_state.run_blend);
        } else if (stock_stride && ads <= 0.f && input.grounded && input.ability_clip_weight <= 0.f) {
            stock_stride->apply(a, stride, graph_state.run_blend);
        } else if (!locomotion && moving > 0) {
            // port: app/site/next/js/DXHU7cEs.js:17 (fe, additive walk) @f74986c
            const auto walk = clips.find(stock_s0 && moving > .75f && clips.contains("armsRun") ? "armsRun" : "armsWalk");
            if (walk != clips.end()) {
                auto start = a;
                auto current = a;
                walk->second.sample(0, true, start);
                walk->second.sample(input.seconds, true, current);
                for (std::size_t i = 0; i < a.size(); ++i) {
                    a[i].position += (current[i].position - start[i].position) * moving;
                    a[i].rotation *= glm::slerp(glm::quat{1, 0, 0, 0},
                        glm::conjugate(start[i].rotation) * current[i].rotation, moving);
                }
            }
        }
    }

    if (!inspect_draw_arms.empty() || !inspect_draw_gun.empty()) {
        const float u = input.inspect_seconds / knife_draw_blend;
        const float keep = 1.f - u * u * (3.f - 2.f * u);
        if (!inspect_draw_arms.empty()) blend_pose(a, inspect_draw_arms, keep);
        if (!inspect_draw_gun.empty()) blend_pose(g, inspect_draw_gun, keep);
    }
    inspect_restart.finish(a, g, input.inspect_seconds, melee_inspecting ? active_inspect->blend_in : 0.f);
    // Keep the authored two-hand grip through S0 magazine and handle contact.
    if (!native_frame && locomotion && !is_melee && !inspect && !(stock_s0 && reload) && closing_loco_weight > 0.f) {
        locomotion->apply(a, arms, input.seconds, moving, 0.f, {}, &graph_state,
                          (1.f - .6f * fallback_envelope) * closing_loco_weight);
    }
    if (equip_cut && equip_cut_u < 1.f && equip_cut_arms.size() == a.size() &&
        equip_cut_gun.size() == g.size()) {
        const float keep = 1.f - equip_ads_weight;
        blend_pose(a, equip_cut_arms, keep);
        blend_pose(g, equip_cut_gun, keep);
    }
    if (!game_lit) {
    } else if (reload || per_round_closing || (!is_melee && (equip || inspect) && !equip_cut)) {
        reload_last_at = input.seconds;
        reload_last_arms = a;
        reload_last_gun = g;
    } else if (const float since = input.seconds - reload_last_at; !equip && since >= 0.f && since < .3f &&
               reload_last_arms.size() == a.size() && reload_last_gun.size() == g.size()) {
        const float keep = vfx::state::pose_left(since, !gun_firing && !swing && ads <= 0.f);
        blend_pose(a, reload_last_arms, keep);
        blend_pose(g, reload_last_gun, keep);
    }
    // ads-fire-scale-v2: whatever fire path ran (graph additive or full armsFire swing), skins that turn the
    // arm kick off keep their own ADS pose while aimed; the ADS recoil on the mount still kicks the gun.
    if (ads_fire_additive < 1.f && !ads_pose.empty() && !equip && !reload && !inspect && ads > 0.f)
        blend_pose(a, ads_pose, (1.f - ads_fire_additive) * ads);
    const float slot_ads = equip || reload || (!native_frame && ads_pose.empty()) ? 0.f : ads;
    if (!is_headhunter && !native_frame && slot_ads > 0) blend_pose(a, ads_pose, slot_ads);
    if (is_headhunter && !reload && !equip && !inspect) {
        // headhunter-ads-v1: port DXHU7cEs.js __aimHH (armsAdsIdle/Fire, transition, flaps).
        const Pose hip_a = a;
        const Pose hip_g = g;
        if (ads > 0.f) {
            const auto fire_it = clips.find("armsAdsFire");
            if (input.fire_seconds >= 0.f && fire_it != clips.end() &&
                input.fire_seconds < fire_it->second.duration) {
                sample("armsAdsFire", input.fire_seconds, false, a);
                sample("gunAdsFire", input.fire_seconds, false, g);
            } else {
                sample("armsAdsIdle", 0.f, false, a);
                sample("gunAdsIdle", 0.f, false, g);
            }
            if (ads < 1.f) {
                Pose target_a = std::move(a);
                Pose target_g = std::move(g);
                a = hip_a;
                g = hip_g;
                blend_pose(a, target_a, ads);
                blend_pose(g, target_g, ads);
            }
        }
        if (!chamber_motion && ads > 0.f) {
            if (hh_r_flap >= 0) {
                g[static_cast<std::size_t>(hh_r_flap)].rotation =
                    glm::angleAxis(-0.45f * ads, glm::vec3{0.f, 0.f, 1.f}) *
                    g[static_cast<std::size_t>(hh_r_flap)].rotation;
            }
            if (hh_l_flap >= 0) {
                g[static_cast<std::size_t>(hh_l_flap)].rotation =
                    glm::angleAxis(0.45f * ads, glm::vec3{0.f, 0.f, 1.f}) *
                    g[static_cast<std::size_t>(hh_l_flap)].rotation;
            }
        }
    }
    if (chamber_motion && !reload && !equip && !inspect) {
        if (chamber_arms_tr.ready)
            chamber_arms_tr.apply(ads, input.seconds, clips.at("armsAdsIn"), clips.at("armsAdsOut"), a);
        if (chamber_gun_tr.ready)
            chamber_gun_tr.apply(ads, input.seconds, clips.at("gunAdsIn"), clips.at("gunAdsOut"), g);
    }
    if (blade_motion) {
        if (!equip && clips.contains("armsQuickEquip")) {
            sample("armsXIdle", input.seconds, true, a);
            sample("gunIdle", input.seconds, true, g);
            const auto layer = [&](const char* arm, const char* prop, float t, float mix, bool loop) {
                if (mix <= 0.f) return;
                auto body = a, blades = g;
                sample(arm, t, loop, body);
                sample(prop, t, loop, blades);
                blend_pose(a, body, mix);
                blend_pose(g, blades, mix);
            };
            layer("armsXWalk", "gunXWalk", input.seconds, graph_state.move_blend, true);
            layer("armsXRun", "gunXRun", input.seconds, graph_state.run_blend, true);
            layer("armsXJump", "gunXJump", graph_state.jump_time, graph_state.jump_blend, false);
            layer("armsXJumpland", "gunXJumpland", graph_state.land_time, graph_state.land_blend, false);
            if (input.bladestorm_return >= 0)
                layer("armsInstantEquip", "gunInstantEquip", input.bladestorm_return, 1.f, false);
        }
        // jett-ult-v1: port DXHU7cEs.js blade-storm-montage-motion (applyBladeThrow).
        if (equip || input.seconds < blade_state.last_time ||
            (blade_state.last_time >= 0.f && input.seconds - blade_state.last_time > .2f)) {
            blade_state.transition = false;
            blade_state.shot_tick = -1;
            blade_state.last_time = -1.f;
        }
        const float elapsed = input.fire_seconds;
        if (!equip && elapsed >= 0.f && input.fire_tick >= 0 &&
            (input.equip_seconds < 0.f || elapsed <= input.equip_seconds)) {
            const int index = std::clamp(input.bladestorm_throw_index - 1, 0, 4);
            const bool burst = input.bladestorm_burst;
            const auto& timing = blade_motion->throws[static_cast<std::size_t>(index)];
            if (blade_state.shot_tick != input.fire_tick) {
                blade_state.transition = blade_state.shot_tick >= 0 && blade_state.last_time >= 0.f;
                if (blade_state.transition) {
                    blade_state.from_arms = blade_state.last_arms;
                    blade_state.from_gun = blade_state.last_gun;
                }
                blade_state.shot_tick = input.fire_tick;
            }
            const auto overlay = [&](const std::string& clip_name, float in_s, float out_s,
                                     float seconds_s, Pose& bones) {
                if (elapsed >= seconds_s) {
                    return;
                }
                const auto it = clips.find(clip_name);
                if (it == clips.end()) {
                    return;
                }
                float weight = 1.f;
                if (in_s > 0.f) {
                    weight = std::min(weight, elapsed / in_s);
                }
                if (out_s > 0.f) {
                    weight = std::min(weight, (seconds_s - elapsed) / out_s);
                }
                if (weight <= 0.f) {
                    return;
                }
                const Pose base = bones;
                it->second.sample(elapsed, false, bones);
                if (weight < 1.f) {
                    Pose sampled = std::move(bones);
                    bones = base;
                    blend_pose(bones, sampled, weight);
                }
            };
            const std::string suffix = std::to_string(index + 1);
            if (burst) {
                overlay("armsBurst", blade_motion->burst_in, blade_motion->burst_out,
                        blade_motion->burst_seconds, a);
            } else {
                overlay("armsThrow" + suffix, timing.arms_in, timing.arms_out,
                        timing.arms_seconds, a);
                overlay("gunThrow" + suffix, timing.knives_in, timing.knives_out,
                        timing.knives_seconds, g);
            }
            if (blade_state.transition && elapsed < .08f) {
                const float weight = 1.f - elapsed / .08f;
                blend_pose(a, blade_state.from_arms, weight);
                blend_pose(g, blade_state.from_gun, weight);
            }
        }
        blade_state.last_arms = a;
        blade_state.last_gun = g;
        blade_state.last_time = input.seconds;
    }

    if (effects) {
        // Equip, reload and fire clips carry every gun bone, which would freeze the orb and the
        // turbine. Those bones keep the looping idle motion, like the game's additive idle layer.
        for (const auto& name : effects->idle_bones()) {
            if (const auto bone = gun.index(name); bone >= 0) {
                g[static_cast<std::size_t>(bone)] = idle_gun[static_cast<std::size_t>(bone)];
            }
        }
    }
    glm::mat4 rig_motion{1};
    if (native_frame) {
        const auto lean = procedural_lean(input.forward_speed, input.right_speed,
                                          input.left_handed, input.zoomable);
        const auto lower = procedural_lower(speed_mps, input.run_speed, input.zoomable, ads);
        apply_wgo_procedural(a, arms, ik, lean, lower, recoil, ads);
    } else if (!is_melee) {
        const auto lean = locomotion ? procedural_lean(input.forward_speed, input.right_speed,
            input.left_handed, input.zoomable) : ProceduralOffset{};
        // Ft and qt use the upstream movement table's unscaled run speed (DXHU7cEs.js:22 @91eb5be).
        const auto lower = locomotion ? procedural_lower(speed_mps, 6.75f, input.zoomable,
            0.f) : ProceduralOffset{};
        rig_motion = fallback_rig_motion(movement_pivot, punch_pivot, lean, lower, 1.f - ads,
                                         fallback_envelope, input.fire_burst_index);
    }
    const auto clip_seconds = [](const std::optional<PackedClip>& clip) {
        return clip && clip->rate > 0.f ? clip->tracks.duration / clip->rate : 0.f;
    };
    const float equip_duration = tour_intro
        ? std::max(clips.at("armsReload").duration, clips.at("gunReload").duration)
        : std::max(clip_seconds(draw_arms), clip_seconds(draw_gun));
    const bool active_gunfire = !is_melee && input.fire_seconds >= 0.f &&
        (recoil.kick_alpha > 0.f || fallback_envelope > 0.f);
    EvaluatedPose pose;
    pose.idle = !equip && !reload && !per_round_closing && !inspect && !swing && !(folder_melee_active && melee_swinging) && !gun_firing &&
        !melee_swinging && !active_gunfire;
    pose.vfx_states = equip ? vfx::state::while_drawing(effects && effects->film(), input.equip_seconds, equip_ready_seconds)
        : reload ? vfx::state::while_reloading(effects && effects->film(), input.reload_done)
        : inspect ? vfx::state::inspect : ads > .5f ? vfx::state::ads
        : gun_firing || active_gunfire || melee_swinging ? vfx::state::fire : vfx::state::idle;
    if (air_jump && air_land) {
        air_enable = !pose.idle ? 0.f : first_frame ? 1.f : std::min(1.f, air_enable + dt * 12.f);
        const float weight = air_enable * (1.f - ads);
        // Share one envelope during the air -> ground handover, not two full offsets.
        const float land = std::clamp(graph_state.land_blend, 0.f, 1.f);
        rig_motion = air_land->sample(graph_state.land_time, weight * land, movement_pivot) *
            air_jump->sample(graph_state.jump_time, weight * graph_state.jump_blend * (1.f - land), movement_pivot) *
            rig_motion;
    }
    if (pose.idle && equip_duration > 0.f && input.equip_seconds >= equip_duration &&
        !shot_since_equip) {
        pose.post_equip_seconds = input.equip_seconds - equip_duration;
    }
    const float breath_target = pose.idle
        ? std::clamp(1.f - moving, 0.f, 1.f) * std::clamp(1.f - ads, 0.f, 1.f)
        : 0.f;
    // Leaving idle drops the sway at once, so shots, equips and reloads keep the exact
    // upstream poses; only the return to idle fades in.
    if (first_frame || input.warmup_seconds > 0.f || !pose.idle) {
        breath_blend = breath_target;
    } else if (dt > 0.f) {
        const float tau = breath_target > breath_blend ? 0.25f : 0.08f;
        breath_blend += (breath_target - breath_blend) * (1.f - std::exp(-dt / tau));
    }
    pose.inspect_seconds = inspect || inspect_clip == clips.end() ? input.inspect_seconds : -1.f;
    if (phase_inspect) {
        pose.inspect_progress = input.inspect_seconds / phases_seconds;
    } else if (inspect && inspect_clip != clips.end()) {
        pose.inspect_progress = input.inspect_seconds / inspect_clip->second.duration;
    }
    const int gun_bone = native_frame ? ik.wgo : attach_bone;
    if (recon_grip) {
        auto& rg = *recon_grip;
        const bool switch_reset = rg.last_time < 0.f || input.seconds < rg.last_time ||
            (input.seconds - rg.last_time > .2f) ||
            (equip && input.equip_seconds >= 0.f && input.equip_seconds < .05f && rg.weight < 1.f);
        const float grip_dt = rg.last_time < 0.f || input.seconds < rg.last_time
            ? 0.f : std::min(.05f, input.seconds - rg.last_time);
        rg.last_time = input.seconds;
        const bool holding = !is_melee && !reload && !inspect;
        if (switch_reset && holding) {
            rg.weight = 1.f;
        } else if (holding) {
            rg.weight = std::min(1.f, rg.weight + grip_dt / .10f);
        } else {
            const float release_elapsed = reload ? input.reload_seconds : .08f;
            rg.weight = std::min(rg.weight, std::max(0.f, 1.f - release_elapsed / .08f));
        }
        if (rg.weight > 0.f) {
            const auto aw = arms.world(a);
            const auto gw = gun.world(g);
            const glm::mat4 gun_root_world = aw[static_cast<std::size_t>(gun_bone)] * attachment *
                gw[static_cast<std::size_t>(rg.gun_root)];
            const glm::mat4 parent_world = rg.parent >= 0
                ? aw[static_cast<std::size_t>(rg.parent)] : glm::mat4{1};
            const glm::mat4 local = glm::inverse(parent_world) * gun_root_world * rg.reference;
            const glm::vec3 p{local[3]};
            glm::vec3 s{
                glm::length(glm::vec3(local[0])),
                glm::length(glm::vec3(local[1])),
                glm::length(glm::vec3(local[2]))};
            if (glm::determinant(glm::mat3(local)) < 0.f) {
                s.x = -s.x;
            }
            const glm::mat3 rot{
                std::abs(s.x) > 1e-6f ? glm::vec3(local[0]) / s.x : glm::vec3{1, 0, 0},
                std::abs(s.y) > 1e-6f ? glm::vec3(local[1]) / s.y : glm::vec3{0, 1, 0},
                std::abs(s.z) > 1e-6f ? glm::vec3(local[2]) / s.z : glm::vec3{0, 0, 1}};
            const glm::quat q = glm::normalize(glm::quat_cast(rot));
            for (const auto& entry : rg.branch) {
                auto& dst = a[static_cast<std::size_t>(entry.bone)];
                const bool is_root = entry.bone == rg.clavicle;
                const glm::vec3 target_p = is_root ? p : entry.rest.position;
                const glm::quat target_q = is_root ? q : entry.rest.rotation;
                const glm::vec3 target_s = is_root ? s : entry.rest.scale;
                dst.position = glm::mix(dst.position, target_p, rg.weight);
                dst.rotation = glm::slerp(dst.rotation, target_q, rg.weight);
                dst.scale = glm::mix(dst.scale, target_s, rg.weight);
            }
        }
    }
    pose.aw = arms.world(a);
    if (!input.ability_kit.empty() && !input.ability_clip.empty()
        && input.ability_clip_weight > 0.f) {
        if (const auto kit = load_agent_kit(input.ability_kit)) {
            if (const auto clip_it = kit->clips.find(input.ability_clip);
                clip_it != kit->clips.end()) {
                auto kp = kit->rig.bind;
                clip_it->second.sample(input.ability_clip_time, input.ability_clip == "idle", kp);
                if (input.ability_clip_weight < 1.f) {
                    const auto base = remap_arm_pose(kit->rig, arms, a, kit->bone_map);
                    auto blended = base;
                    blend_pose(blended, kp, input.ability_clip_weight);
                    kp = std::move(blended);
                }
                pose.kit_aw = kit->rig.world(kp);
                pose.active_kit = kit;
                if (kit->launcher_only) {
                    // raze-hands-v1: player arms take the kit pose bone-for-bone.
                    const auto n = std::min(a.size(), kit->arms_from_kit.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const int src = kit->arms_from_kit[i];
                        if (src >= 0 && static_cast<std::size_t>(src) < kp.size()) {
                            a[i] = kp[static_cast<std::size_t>(src)];
                        }
                    }
                    const int gun_bone = native_frame ? ik.wgo : attach_bone;
    if (recon_grip) {
        auto& rg = *recon_grip;
        const bool switch_reset = rg.last_time < 0.f || input.seconds < rg.last_time ||
            (input.seconds - rg.last_time > .2f) ||
            (equip && input.equip_seconds >= 0.f && input.equip_seconds < .05f && rg.weight < 1.f);
        const float grip_dt = rg.last_time < 0.f || input.seconds < rg.last_time
            ? 0.f : std::min(.05f, input.seconds - rg.last_time);
        rg.last_time = input.seconds;
        const bool holding = !is_melee && !reload && !inspect;
        if (switch_reset && holding) {
            rg.weight = 1.f;
        } else if (holding) {
            rg.weight = std::min(1.f, rg.weight + grip_dt / .10f);
        } else {
            const float release_elapsed = reload ? input.reload_seconds : .08f;
            rg.weight = std::min(rg.weight, std::max(0.f, 1.f - release_elapsed / .08f));
        }
        if (rg.weight > 0.f) {
            const auto aw = arms.world(a);
            const auto gw = gun.world(g);
            const glm::mat4 gun_root_world = aw[static_cast<std::size_t>(gun_bone)] * attachment *
                gw[static_cast<std::size_t>(rg.gun_root)];
            const glm::mat4 parent_world = rg.parent >= 0
                ? aw[static_cast<std::size_t>(rg.parent)] : glm::mat4{1};
            const glm::mat4 local = glm::inverse(parent_world) * gun_root_world * rg.reference;
            const glm::vec3 p{local[3]};
            glm::vec3 s{
                glm::length(glm::vec3(local[0])),
                glm::length(glm::vec3(local[1])),
                glm::length(glm::vec3(local[2]))};
            if (glm::determinant(glm::mat3(local)) < 0.f) {
                s.x = -s.x;
            }
            const glm::mat3 rot{
                std::abs(s.x) > 1e-6f ? glm::vec3(local[0]) / s.x : glm::vec3{1, 0, 0},
                std::abs(s.y) > 1e-6f ? glm::vec3(local[1]) / s.y : glm::vec3{0, 1, 0},
                std::abs(s.z) > 1e-6f ? glm::vec3(local[2]) / s.z : glm::vec3{0, 0, 1}};
            const glm::quat q = glm::normalize(glm::quat_cast(rot));
            for (const auto& entry : rg.branch) {
                auto& dst = a[static_cast<std::size_t>(entry.bone)];
                const bool is_root = entry.bone == rg.clavicle;
                const glm::vec3 target_p = is_root ? p : entry.rest.position;
                const glm::quat target_q = is_root ? q : entry.rest.rotation;
                const glm::vec3 target_s = is_root ? s : entry.rest.scale;
                dst.position = glm::mix(dst.position, target_p, rg.weight);
                dst.rotation = glm::slerp(dst.rotation, target_q, rg.weight);
                dst.scale = glm::mix(dst.scale, target_s, rg.weight);
            }
        }
    }
    pose.aw = arms.world(a);
                }
            }
        }
    }
    if (input.player_arms != player_arms_name) {
        load_player_arms(input.player_arms);
    }
    if (local_player_arms && (!pose.active_kit || pose.active_kit->launcher_only) &&
        !(input.kayo_arms_enabled && input.team_tint >= 0) && !is_bladestorm) {
        const auto& kit = *local_player_arms;
        pose.local_arms = local_player_arms;
        pose.local_aw = kit.rig.world(remap_arm_pose(kit.rig, arms, a, kit.bone_map));
    }
    if (input.kayo_arms_enabled && input.team_tint >= 0) {
        if (!kayo_load_attempted) {
            load_kayo_arms();
        }
        if (kayo_arms) {
            const auto ka_pose = remap_arm_pose(kayo_arms->rig, arms, a, kayo_bone_map);
            pose.kaw = kayo_arms->rig.world(ka_pose);
        }
    }
    if (naru) {
        // port: app/site/aim-viewmodel/naru-kami.mjs:60-73 @91eb5be
        if (!visual_kunai && naru->katana_root_flip && naru->root_bone >= 0) {
            g[static_cast<std::size_t>(naru->root_bone)].rotation *= *naru->katana_root_flip;
        }
        g[static_cast<std::size_t>(naru->kunai_bone)].scale =
            glm::vec3{visual_kunai ? 1.f : 1e-4f};
        g[static_cast<std::size_t>(naru->katana_bone)].scale =
            glm::vec3{visual_kunai ? 1e-4f : 1.f};
    }
    if (!inspect && !reload && !equip && !(input.fire_seconds >= 0.f && input.fire_seconds < 0.25f)) {
        if (const auto evori_ads = clips.find("evoriAds"); evori_ads != clips.end()) {
            evori_ads->second.sample(
                std::clamp(input.ads, 0.f, 1.f) * evori_ads->second.duration, false, g);
        }
    }
    if (!strap_bones.empty()) {
        // port: vandal-runtime.mjs createVandalStrap (PR 44). Camera turns, local velocity
        // changes and shots drive a damped swing (pitch) / twist (roll) spring on the strap.
        auto& s = strap;
        const auto limit = [](float value, float bound) { return std::clamp(value, -bound, bound); };
        const float dt = s.primed ? input.seconds - s.at : 0.f;
        if (!s.primed || dt < 0.f || dt > .12f) {
            s.swing = s.twist = s.swing_speed = s.twist_speed = 0.f;
        } else if (dt > 0.f) {
            const int steps = std::max(1, static_cast<int>(std::ceil(dt * 120.f)));
            const float h = dt / static_cast<float>(steps);
            const float yaw_delta = std::atan2(std::sin(input.camera_yaw - s.yaw),
                                               std::cos(input.camera_yaw - s.yaw));
            const float target_swing = limit((s.pitch - input.camera_pitch) * .016f / dt +
                (s.forward - input.forward_speed) * .006f / dt +
                (s.vertical - input.vertical_speed) * .002f / dt, .095f);
            const float target_twist = limit(yaw_delta * .016f / dt +
                (s.right - input.right_speed) * .006f / dt, .12f);
            if (input.fire_tick != s.shot && input.fire_tick >= 0) s.swing_speed -= .64f;
            for (int i = 0; i < steps; ++i) {
                s.swing_speed += (140.f * (target_swing - s.swing) - 13.f * s.swing_speed) * h;
                s.twist_speed += (128.f * (target_twist - s.twist) - 12.f * s.twist_speed) * h;
                s.swing = limit(s.swing + s.swing_speed * h, .09f);
                s.twist = limit(s.twist + s.twist_speed * h, .12f);
            }
        }
        s.primed = true;
        s.at = input.seconds;
        s.yaw = input.camera_yaw;
        s.pitch = input.camera_pitch;
        s.forward = input.forward_speed;
        s.right = input.right_speed;
        s.vertical = input.vertical_speed;
        s.shot = input.fire_tick;
        for (std::size_t i = 0; i < strap_bones.size(); ++i) {
            const float weight = i == 0 ? 1.f : .16f;
            const auto q = glm::angleAxis(s.twist * weight, glm::vec3{0.f, 0.f, 1.f}) *
                glm::angleAxis(s.swing * weight, glm::vec3{1.f, 0.f, 0.f});
            auto& bone = g[static_cast<std::size_t>(strap_bones[i])];
            bone.rotation = q * bone.rotation;
        }
    }
    if (shot_turn) {
        // How far a shot turns depends on the skin's meter when it was fired. Drawing works the meter out again from
        // the same input, which gives the same value. Without a meter every shot turns the full way.
        if (state_program && state_program->meter)
            meter_state.update(*state_program->meter, input.seconds, input.equip_seconds, input.fire_seconds,
                               input.fire_tick, input.inspect_seconds);
        shot_turn->apply(g, gun, shot_turn->advance(input.seconds, input.fire_tick, input.fire_seconds,
                                                    meter_state.before(), input.ads > .5f));
    }
    if (part_spin) {
        part_spin->advance(input.seconds, input.fire_seconds, input.fire_interval_seconds);
        part_spin->apply(g, gun);
    }
    if (part_moves) {
        if (part_moves->idle_runs(equip, reload, inspect)) part_moves->apply_idle(g, gun_idle_at);
        part_moves->apply(g, gun);
    }
    for (const auto& guest : guests) {
        if ((reload && guest.reload) || (inspect && guest.inspect)) continue;
        g[static_cast<std::size_t>(guest.bone)].scale = glm::vec3{.001f};
    }
    if (!own_sight_bones.empty()) {
        update_reflex_state(ads > 0.01f && !reload && !equip && !inspect, input.seconds);
        // Closed is the first pose of the open clip. The close clip hands over to it when it ends.
        for (const int bone : own_sight_bones) {
            g[static_cast<std::size_t>(bone)] = gun.bind[static_cast<std::size_t>(bone)];
        }
        if (const auto folded = clips.find("sightOpen"); folded != clips.end()) {
            folded->second.sample(0.f, false, g);
        }
        const float at = input.seconds - (reflex_open ? reflex_open_at : reflex_close_at);
        const auto clip = clips.find(reflex_open ? "sightOpen" : "sightClose");
        if (clip != clips.end() && at >= 0.f && (reflex_open || at < clip->second.duration)) {
            clip->second.sample(std::min(at, clip->second.duration), false, g);
        }
    }
    pose.gw = gun.world(g);
    // Camera space is in metres here. Use the existing idle envelope so ADS,
    // fire, reload, inspect, equip and the crouched pose keep their authored origin.
    const float pistol_lift = stock_pistol ? .012f * breath_blend * (1.f - input.crouch_alpha) : 0.f;
    const auto offset = glm::translate(glm::mat4{1},
        {ads_x * slot_ads, glm::mix(hip_y, ads_y, slot_ads) + pistol_lift, 0}) *
        glm::rotate(glm::mat4{1}, ads_pitch * slot_ads, {1.f, 0.f, 0.f});
    const auto melee_xform = is_melee
        ? glm::translate(glm::mat4{1}, {0.f, melee_airborne.lift(), 0.f}) *
          glm::rotate(glm::mat4{1}, melee_airborne.pitch(), {1.f, 0.f, 0.f})
        : glm::mat4{1};
    const auto breath = procedural_idle_breathing(input.seconds, breath_blend);
    const auto gun_pivot = glm::vec3(offset * camera * glm::vec4(movement_pivot, 1.f));
    const glm::quat breath_q{glm::radians(
        glm::vec3{breath.pitch_deg, breath.yaw_deg, breath.roll_deg})};
    glm::mat4 breath_xform = glm::mat4_cast(breath_q);
    breath_xform[3] = glm::vec4(
        gun_pivot - breath_q * gun_pivot + breath.translation_rig, 1.f);
    glm::mat4 view_anchor = camera * rig_motion;
    const bool reflex_align = sight_ready && reflex_sight && !reload && !equip && !inspect &&
        slot_ads > 1e-5f && !is_bladestorm && attach_bone >= 0 && !ads_pose.empty();
    if (reflex_align) {
        // reflex-ads-align-v1: DXHU7cEs.js __aimReflexCameraPosition/Quaternion. With the arms in the
        // static ADS pose (aB), place the camera anchor so the sight's ScopeTarget faces the camera
        // adsForwardOffset ahead (compose(0, a5, .01) * translate(distance, 0, 0) * local^-1); ADS
        // blends the anchor toward it (a4 slerp/lerp by nativeAdsAlpha).
        const auto ads_aw = arms.world(ads_pose);
        const glm::mat4 local = ads_aw[static_cast<std::size_t>(attach_bone)] * attachment * sight_matrix;
        const glm::mat4 aligned = glm::mat4_cast(camera_view_q) * glm::scale(glm::mat4{1}, glm::vec3{.01f}) *
            glm::translate(glm::mat4{1}, {ads_forward_offset_m * 100.f, 0.f, 0.f}) * glm::inverse(local);
        const auto split = [](const glm::mat4& m, glm::quat& q, glm::vec3& t) {
            const glm::mat3 lin{m};
            const float s = glm::length(lin[0]);
            q = glm::normalize(glm::quat_cast(glm::mat3{lin[0] / s, lin[1] / s, lin[2] / s}));
            t = glm::vec3(m[3]);
        };
        glm::quat q_hip, q_ads;
        glm::vec3 t_hip, t_ads;
        split(view_anchor, q_hip, t_hip);
        split(aligned, q_ads, t_ads);
        view_anchor = glm::translate(glm::mat4{1}, glm::mix(t_hip, t_ads, slot_ads)) *
            glm::mat4_cast(glm::slerp(q_hip, q_ads, slot_ads)) * glm::scale(glm::mat4{1}, glm::vec3{.01f});
    }
    pose.mount = glm::scale(glm::mat4{1}, glm::vec3{input.left_handed ? -1.f : 1.f, 1, 1}) *
        melee_xform * breath_xform * offset * view_anchor;
    if (is_bladestorm) {
        // jett-ult-v1: DXHU7cEs.js jett:camera-socket under a3 (hand/offset), scale (.01, .01, -.01).
        pose.gun_mount = glm::scale(glm::mat4{1}, glm::vec3{input.left_handed ? -1.f : 1.f, 1, 1}) *
            offset * glm::scale(glm::mat4{1}, glm::vec3{.01f, .01f, -.01f}) * attachment;
    } else {
        pose.gun_mount = pose.mount * pose.aw[static_cast<std::size_t>(gun_bone)] * attachment;
    }
    if (reflex_sight && reflex_sight->ready()) {
        update_reflex_state(ads > 0.01f && !reload && !equip && !inspect, input.seconds);
        reflex_sight->pose(reflex_open, reflex_open_at, reflex_close_at,
                           input.seconds, !input.hidden);
    }
    if (sight_ready && !reload && !equip && !inspect && slot_ads > 1e-5f) {
        // ads-recoil-v1: DXHU7cEs.js __aimPlacement. The gun turns by adsMeshQ (weapon recoil
        // against camera recoil, adsPop, world zoom) about the camera anchor and kicks back
        // adsKickCm, both blended by the ADS alpha.
        const auto recoil_frame = ads_recoil_frame(input, tuning);
        const float alpha = slot_ads;
        glm::quat q = recoil_frame.mesh;
        const float sign = q.w >= 0.f ? 1.f : -1.f;
        const glm::quat blend = glm::normalize(glm::quat{q.w * alpha + (1.f - alpha) * sign,
                                                         q.x * alpha, q.y * alpha, q.z * alpha});
        const glm::vec3 pivot{pose.mount[3]};
        const glm::vec3 kick{0.f, 0.f, -recoil_frame.kick_cm / 100.f};
        const glm::vec3 moved = (q * (pivot + kick) - pivot) * alpha + pivot;
        const glm::mat4 placement = glm::translate(glm::mat4{1}, moved - blend * pivot) *
            glm::mat4_cast(blend);
        pose.mount = placement * pose.mount;
        pose.gun_mount = placement * pose.gun_mount;
        // The aligned anchor places the static ADS pose; this re-centres the sight on the
        // adsMeshQ direction (DXHU7cEs.js __aimAnchorDx/Dy/Dz), so recoil and motion move it only
        // as far as web does.
        const glm::vec3 sw = glm::vec3(pose.gun_mount * glm::vec4(sight_local, 1.f));
        const glm::vec3 dir = blend * glm::vec3{0.f, 0.f, -1.f};
        if (dir.z < -1e-6f && sw.z < -0.01f) {
            const float placement_z = placement[3].z;
            const float dz_shift = reflex_align
                ? (dir.z * ads_forward_offset_m + placement_z - sw.z) * alpha
                : (-ads_forward_offset_m - sw.z) * alpha;
            const float depth = -(sw.z + dz_shift);
            glm::vec2 target = glm::vec2(dir) / -dir.z;
            if (reflex_align && reflex_sight->has_folder_overlay() && input.ads_hud_projection > 0.f) {
                // Project the same live ray as the HUD into viewmodel space. Replace the
                // mesh offset so the two recoil rotations never stack on folder overlays.
                const glm::vec3 ray = recoil_frame.reticle * glm::vec3{0.f, 0.f, -1.f};
                if (ray.z < -1e-6f) {
                    const float fov = glm::radians(std::clamp(input.fov_horizontal, 10.f, 170.f));
                    const float tan_v = std::tan(fov * .5f) / (16.f / 9.f);
                    target = glm::vec2(ray) / -ray.z * (input.ads_hud_projection * tan_v);
                }
            }
            const float dx_shift = (target.x * depth - sw.x) * alpha;
            const float dy_shift = (target.y * depth - sw.y) * alpha;
            const glm::mat4 anchor = glm::translate(glm::mat4{1}, {dx_shift, dy_shift, dz_shift});
            pose.mount = anchor * pose.mount;
            pose.gun_mount = anchor * pose.gun_mount;
        }
    }
    if (dual_left_root >= 0 && dual_left_attach >= 0) {
        const glm::mat4 left_in_gun_mount =
            glm::inverse(pose.aw[static_cast<std::size_t>(gun_bone)] * attachment) *
            (pose.aw[static_cast<std::size_t>(dual_left_attach)] * attachment);
        for (std::size_t i = 0; i < pose.gw.size(); ++i) {
            if (!dual_left_mask[i]) {
                continue;
            }
            const glm::mat4 local = glm::translate(glm::mat4{1}, g[i].position) *
                glm::mat4_cast(g[i].rotation) * glm::scale(glm::mat4{1}, g[i].scale);
            if (static_cast<int>(i) == dual_left_root) {
                pose.gw[i] = left_in_gun_mount * local;
            } else {
                pose.gw[i] = pose.gw[static_cast<std::size_t>(gun.parents[i])] * local;
            }
        }
    }
    if (!melee_mounts.empty()) {
        const auto gun_space =
            glm::inverse(pose.aw[static_cast<std::size_t>(gun_bone)] * attachment);
        for (const auto& mount : melee_mounts) {
            const auto held = gun_space * pose.aw[static_cast<std::size_t>(mount.bone)] * mount.socket;
            for (std::size_t i = 0; i < pose.gw.size(); ++i) {
                if (!mount.mask[i]) continue;
                const glm::mat4 local = glm::translate(glm::mat4{1}, g[i].position) *
                    glm::mat4_cast(g[i].rotation) * glm::scale(glm::mat4{1}, g[i].scale);
                pose.gw[i] = (static_cast<int>(i) == mount.root
                    ? held : pose.gw[static_cast<std::size_t>(gun.parents[i])]) * local;
            }
        }
    }
    if (!is_melee && !is_bladestorm) {
        // ads-crosshair-follow-v1: ads-session.mjs offsets() projects adsReticleQ for the HUD
        // crosshair; this hands its view direction to the frame loop.
        const glm::vec3 d = ads_recoil_frame(input, tuning).reticle * glm::vec3{0.f, 0.f, -1.f};
        ads_reticle_dir_ = std::array<float, 3>{d.x, d.y, d.z};
    } else {
        ads_reticle_dir_.reset();
    }
    pose.ads = ads;
    if (sight) {
        sight_open.update(ads, input.seconds);
        auto device_pose = sight->rig.bind;
        if (sight->open_pose) {
            if (sight_open.open) {
                device_pose = *sight->open_pose;
            }
        } else if (!sight_open.open) {
            const auto fold = av::sight::fold(input.seconds, false, -1.f, sight_open.close_at,
                                              sight->montage_open, sight->montage_close);
            if (fold.clip == av::sight::Fold::Clip::close && sight->close) {
                sight->close->sample(fold.time, device_pose);
            }
        } else if (sight->open) {
            const auto fold = av::sight::fold(input.seconds, true, sight_open.open_at, -1.f,
                                              sight->montage_open, sight->montage_close);
            if (fold.clip == av::sight::Fold::Clip::open) {
                sight->open->sample(fold.time, device_pose);
            } else if (sight->idle) {
                sight->idle->sample(0.f, device_pose);
            }
        }
        pose.sw = sight->rig.world(device_pose);
        pose.sight_visible = sight->route.mesh_visible;
        pose.sight_open = sight_open.open;
    }
    pose.hh_sight_fade = (is_headhunter && !reload && !equip && !inspect && ads > 1e-4f) ? ads : 0.f;
    pose.visual_kunai = visual_kunai;
    if (part_moves) part_moves->fly(pose.gw, pose.gun_mount);
    if (muzzle_bone_ >= 0 && static_cast<std::size_t>(muzzle_bone_) < pose.gw.size()) {
        const auto p = glm::vec3(pose.gun_mount *
            pose.gw[static_cast<std::size_t>(muzzle_bone_)] *
            glm::vec4(muzzle_local_offset_, 1.f));
        muzzle_view_pos_ = {p.x, p.y, p.z};
    } else {
        muzzle_view_pos_.reset();
    }
    for (std::size_t i = 0; i < 5; ++i) {
        const int b = knife_bones[i];
        if (b >= 0 && static_cast<std::size_t>(b) < pose.gw.size()) {
            const auto p = glm::vec3(pose.gun_mount * pose.gw[static_cast<std::size_t>(b)][3]);
            knife_view_pos[i] = {p.x, p.y, p.z};
        } else {
            knife_view_pos[i].reset();
        }
    }
    prepared_ = std::move(pose);
}

namespace {
// Screen-space flash of a skin's kill finisher (skin_state::Overlay): one triangle over the frame.
constexpr char finisher_overlay_shader[] = R"(
cbuffer Overlay : register(b0) { float4 overlayColor; float4 overlayFlags; };
Texture2D overlayTexture : register(t0);
SamplerState overlaySampler : register(s0);
struct OverlayVertex { float4 position : SV_Position; float2 uv : TEXCOORD0; };
OverlayVertex vs_overlay(uint id : SV_VertexID)
{
    OverlayVertex o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.position = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
float4 ps_overlay(OverlayVertex i) : SV_Target
{
    float4 c = overlayColor;
    if (overlayFlags.x > 0.5) c *= overlayTexture.Sample(overlaySampler, i.uv);
    return c;
}
)";

struct FinisherOverlayConstants {
    glm::vec4 color{0};
    glm::vec4 flags{0};
};
}

// The app looks for this text in the engine file before it shows skins whose top player look needs state parts
// (app/skin-merge.js, skin-state-parts-v1). Keep it when changing this file.
extern "C" volatile const char aimval_feature_skin_state_parts[] = "aimval-feature:skin-state-parts-v1";

void Viewmodel::Impl::load_skin_state(ID3D11Device* gpu, const assets::Pack& pack, std::string_view id,
                                      const json& state, const json& finisher_spec)
{
    (void)aimval_feature_skin_state_parts[0];
    core_locked = av::skin_levels::locked(id, av::skin_levels::Part::kill_fx);
    // Skin data never stops the gun from loading: a bad rule list or finisher is logged and dropped.
    try {
        if (!state.is_null()) {
            auto program = std::make_shared<skin_state::Program>(skin_state::parse_program(state));
            // A rule of a part the chosen level does not have yet shows its plain look.
            for (auto& rule : program->rules) {
                if (rule.level_part.empty()) continue;
                const auto part = av::skin_levels::part(rule.level_part);
                if (!part) throw std::runtime_error("skin state: unknown levelPart " + rule.level_part);
                rule.locked = av::skin_levels::locked(id, *part);
            }
            if (!program->empty()) state_program = std::move(program);
        }
    } catch (const std::exception& error) {
        av::log(LogLevel::warning, "Skin state rules ignored for " + std::string(id) + ": " + error.what());
    }
    try {
        finisher = skin_state::parse_finisher(finisher_spec);
        if (finisher && av::skin_levels::locked(id, av::skin_levels::Part::finisher)) finisher.reset();
    } catch (const std::exception& error) {
        finisher.reset();
        av::log(LogLevel::warning, "Skin finisher ignored for " + std::string(id) + ": " + error.what());
    }
    if (!finisher || !finisher->overlay) return;
    try {
        FinisherOverlay overlay;
        const auto vertex = compile_source(finisher_overlay_shader, sizeof(finisher_overlay_shader) - 1,
                                           "vs_overlay", "vs_5_0");
        const auto pixel = compile_source(finisher_overlay_shader, sizeof(finisher_overlay_shader) - 1,
                                          "ps_overlay", "ps_5_0");
        require(gpu->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &overlay.vs),
                "Create finisher overlay vertex shader");
        require(gpu->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &overlay.ps),
                "Create finisher overlay pixel shader");
        overlay.constants = buffer(gpu, sizeof(FinisherOverlayConstants), D3D11_BIND_CONSTANT_BUFFER);
        D3D11_DEPTH_STENCIL_DESC off{};
        off.DepthEnable = false;
        off.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        off.DepthFunc = D3D11_COMPARISON_ALWAYS;
        require(gpu->CreateDepthStencilState(&off, &overlay.no_depth), "Create finisher overlay depth");
        if (!finisher->overlay->texture.empty()) {
            try {
                overlay.texture = texture_from(gpu, textures, pack, finisher->overlay->texture, true,
                                               {255, 255, 255, 255}).legacy.Get();
            } catch (const std::exception& error) {
                av::log(LogLevel::warning, "Finisher overlay texture missing for " + std::string(id) + ": " + error.what());
            }
        }
        finisher_overlay = std::move(overlay);
    } catch (const std::exception& error) {
        av::log(LogLevel::warning, "Finisher overlay disabled for " + std::string(id) + ": " + error.what());
    }
}

void Viewmodel::Impl::draw_finisher_overlay(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                            unsigned w, unsigned h, const ViewmodelInput& input)
{
    if (!finisher || !finisher->overlay || !finisher_overlay || input.eliminations < finisher->min_kills ||
        !finisher->active(input.finisher_seconds)) return;
    const float alpha = finisher->overlay->alpha(input.finisher_seconds);
    if (alpha <= 1e-3f) return;
    const auto& o = *finisher_overlay;
    const auto& c = finisher->overlay->color;
    const FinisherOverlayConstants constants_data{{c[0], c[1], c[2], alpha},
                                                  {o.texture ? 1.f : 0.f, 0.f, 0.f, 0.f}};
    context->UpdateSubresource(o.constants.Get(), 0, nullptr, &constants_data, 0, 0);
    context->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster.Get());
    context->OMSetBlendState(finisher->overlay->additive ? additive_blend.Get() : blend.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(o.no_depth.Get(), 0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(o.vs.Get(), nullptr, 0);
    context->PSSetShader(o.ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, o.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, o.constants.GetAddressOf());
    ID3D11ShaderResourceView* texture = o.texture;
    context->PSSetShaderResources(0, 1, &texture);
    ID3D11SamplerState* overlay_sampler = clamped.Get();
    context->PSSetSamplers(0, 1, &overlay_sampler);
    context->Draw(3, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
}

void Viewmodel::Impl::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                           unsigned w, unsigned h, const ViewmodelInput& input)
{
    resize(w, h, target_samples(target));
    if (anisotropy != input.anisotropy) {
        set_texture_filter(device.Get(), sampler, input.anisotropy);
        set_texture_filter(device.Get(), clamped, input.anisotropy);
        anisotropy = input.anisotropy;
    }
    if (!prepared_) {
        prepare(input);
    }
    const auto pose = std::move(*prepared_);
    prepared_.reset();
    if (input.hidden || (input.hidden_without_kit && !pose.active_kit)) {
        return;
    }
    const auto& aw = pose.aw;
    const auto& kaw = pose.kaw;
    const auto& gw = pose.gw;
    const auto& kit_aw = pose.kit_aw;
    // collection-large-v1: a studio still puts the gun square to an orthographic camera; the arms
    // frame moves with it so anything attached to the hands keeps its place against the gun.
    const bool studio_input = input.studio;
    const auto studio_mat = [](const std::array<float, 16>& v) {
        glm::mat4 m{1};
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) m[c][r] = v[static_cast<std::size_t>(c * 4 + r)];
        return m;
    };
    const glm::mat4 studio_gun = studio_input
        ? studio_mat(input.studio_view) * studio_square(pose.gun_mount) : pose.gun_mount;
    const glm::mat4 studio_arms = studio_gun * glm::inverse(pose.gun_mount) * pose.mount;
    const auto& active_kit = pose.active_kit;
    const auto& mount = studio_input ? studio_arms : pose.mount;
    if (effects) {
        effects->update_materials(input.seconds, pose.idle, pose.inspect_progress,
                                  pose.post_equip_seconds);
    }
    const auto strike = [&](std::size_t n) {
        const bool heavy = input.melee_heavy || (folder_melee_active && input.fire_heavy);
        const std::size_t row = std::max<std::size_t>(melee_attacks.size(), 1);
        return input.is_melee && (heavy ? n == 5 : n < 5 && n == input.melee_combo % row)
            ? input.fire_seconds : -1.f;
    };
    // Skin state rules (av/core/skin_state.hpp): evaluated once per frame from this frame's input.
    const bool skin_state_on = state_program != nullptr;
    if (skin_state_on) {
        auto state_in = skin_state_inputs(input);
        for (std::size_t n = 0; n < state_in.strikes.size(); ++n) state_in.strikes[n] = strike(n);
        if (state_program->meter) {
            meter = input.studio ? state_program->meter->rest()
                : meter_state.update(*state_program->meter, input.seconds, input.equip_seconds,
                                     input.fire_seconds, input.fire_tick, input.inspect_seconds);
            state_in.meter = meter;
            state_in.meter_before = meter_state.before();
            state_in.meter_after = meter_state.after();
        }
        skin_state::evaluate(*state_program, state_in, state_out);
        if (effects && state_program->has(skin_state::Kind::effect)) {
            effects->set_effect_gains([&](std::string_view name) { return state_out.gain(name); });
        }
    }
    const auto group_emission = [&](const Mesh& m, const Group& group) {
        glm::vec4 emission = group.material.emissive;
        if (effects && !m.arms) {
            const auto strength = effects->material_strength(group.material.name);
            emission = {glm::vec3(emission) * strength, emission.w};
        }
        if (group.material.emissive_motion.hz > 0.f) {
            emission = {glm::vec3(emission) *
                            glow::emissive_pulse(group.material.emissive_motion, input.seconds),
                        emission.w};
        }
        if (skin_state_on && !m.arms) {
            const auto rgb = state_out.emission(group.material.name, {emission.x, emission.y, emission.z});
            emission = {rgb[0], rgb[1], rgb[2], emission.w};
        }
        return emission;
    };
    const auto group_tint = [&](const Mesh& m, const Group& group) {
        const glm::vec4& tint = group.material.tint;
        if (!skin_state_on || m.arms) return tint;
        const auto rgba = state_out.tint(group.material.name, {tint.x, tint.y, tint.z, tint.w});
        return glm::vec4{rgba[0], rgba[1], rgba[2], rgba[3]};
    };
    // Part rules hide gun meshes by manifest part or by material name.
    const auto state_hidden = [&](const Mesh& m, const Group& group) {
        return skin_state_on && !m.arms && !state_out.visible(m.part, group.material.name);
    };
    const auto group_pan = [&](const Material& material) {
        glm::vec4 out{0.f};
        if (material.emissive_motion.pans()) {
            const auto offset = glow::emissive_pan(material.emissive_motion, input.seconds);
            out = {offset[0], offset[1], 0.f, 1.f};
        }
        // Arms are not named by a skin's rules, so a material name match is enough here.
        if (const float reveal = skin_state_on ? state_out.reveal(material.name) : -1.f; reveal >= 0.f) {
            out.z = 1.f + reveal;
            out.w += .4f * state_out.reveal_rest(material.name);
        }
        return out;
    };
    const auto& gun_mount = studio_gun;
    const float ads = pose.ads;
    // muzzle-port-v1: with a muzzle system the held model also marks stencil 1.
    const auto model_depth = [&](bool transparent) -> ID3D11DepthStencilState* {
        return muzzle ? (transparent ? muzzle_mask_alpha.Get() : muzzle_mask.Get())
                      : (transparent ? blend_depth.Get() : nullptr);
    };
    // Without an alpha test the depth test runs first, so parts hidden behind others cost nothing.
    const auto surface_shader = [&](const Material& material) {
        const bool alpha_test = material.transparent || material.emissive.w > 0.f;
        context->PSSetShader(alpha_test ? ps.Get() : opaque_ps.Get(), nullptr, 0);
    };
    constexpr float reference_aspect = 16.f / 9;
    const auto aspect = static_cast<float>(w) / static_cast<float>(h);
    const auto fov = glm::radians(std::clamp(input.fov_horizontal, 10.f, 170.f));
    const auto vertical = 2 * std::atan(std::tan(fov * .5f) / reference_aspect);
    Constants cb{};
    cb.projection = studio_input ? studio_mat(input.studio_projection)
                                 : glm::perspectiveRH_ZO(vertical, aspect, .01f, 20.f);
    if (input.valorant_lighting) {
        const auto& ml = input.map_lighting;
        cb.lighting_flags = {1.f, ml.valid ? static_cast<float>(ml.local_count) : 0.f, 0.f, 0.f};
        cb.sun_direction = {ml.sun_direction[0], ml.sun_direction[1], ml.sun_direction[2], 0.f};
        cb.sun_color = {ml.sun_color[0], ml.sun_color[1], ml.sun_color[2], 0.f};
        cb.sky_light = {ml.sky_color[0], ml.sky_color[1], ml.sky_color[2], 0.f};
        cb.sky_up = {ml.sky_up[0], ml.sky_up[1], ml.sky_up[2], 0.f};
        cb.view_to_world = ml.view_to_world;
        for (unsigned i = 0; i < ml.local_count && i < cb.locals.size(); ++i) {
            const auto& src = ml.locals[i];
            cb.locals[i].position_radius = {src.position[0], src.position[1], src.position[2],
                                            src.inv_radius2};
            cb.locals[i].color = {src.color[0], src.color[1], src.color[2], 0.f};
            cb.locals[i].direction_outer = {src.direction[0], src.direction[1], src.direction[2],
                                            src.outer_cos};
            cb.locals[i].inner = {src.inner_cos, 0.f, 0.f, 0.f};
        }
    }

    context->OMSetRenderTargets(1, &target, depth.Get());
    context->OMSetDepthStencilState(nullptr, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster.Get());
    context->IASetInputLayout(layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs.Get(), nullptr, 0);
    context->PSSetShader(ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
    context->VSSetConstantBuffers(10, 1, bone_buffer.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
    const std::array<ID3D11SamplerState*, 2> samplers{
        input.valorant_lighting ? valorant_sampler.Get() : sampler.Get(),
        input.valorant_lighting ? valorant_clamped.Get() : clamped.Get()};
    context->PSSetSamplers(0, 2, samplers.data());
    if (ambient_cube.view) {
        // The light at the gun. The game takes only the hue of the light probe (brightness 1 here) and, apart from it,
        // how bright the place is: 3 to 8 in the open on its maps, which is the bright end of the levels.
        const glm::vec3 grey{.2126f, .7152f, .0722f};
        glm::vec3 hue{1.f};
        float place = 3.5f;
        if (input.valorant_lighting && input.map_lighting.valid) {
            const glm::vec3 sky{cb.sky_light};
            hue = sky / std::max(glm::dot(sky, grey), 1e-4f);
        }
        if (const auto* v = std::getenv("AIMVAL_GUN_PROBE")) place = static_cast<float>(std::atof(v));
        if (const auto* v = std::getenv("AIMVAL_GUN_GAIN")) hue *= static_cast<float>(std::atof(v));
        cb.gun_probe = {hue, place};
        float exposure = 1.f; // of the skin's own light; AIMVAL_GUN_EXPOSURE=<number> tries another one
        if (const auto* v = std::getenv("AIMVAL_GUN_EXPOSURE")) exposure = static_cast<float>(std::atof(v));
        cb.gun_cube = {ambient_cube.gain, static_cast<float>(ambient_cube.mips), 0.f, exposure};
        context->PSSetShaderResources(9, 1, ambient_cube.view.GetAddressOf());
    }
    glm::vec4 champs_state_val{0.f, 0.f, 0.f, 0.f};
    if (champs2021) {
        auto& c21 = *champs2021;
        const float seconds = input.seconds;
        if (seconds < c21.last_time) c21.blocked_at = -1e9f;
        const bool equipping = input.equip_seconds >= 0.f && input.equip_seconds < 1.65f;
        const bool reloading = input.reload_seconds >= 0.f;
        const bool visible = !input.hidden;
        if (!visible || reloading || input.ads > 0.f || equipping) {
            c21.blocked_at = seconds;
        }
        const float elapsed = input.inspect_seconds;
        const float inspect_at = seconds - elapsed;
        const bool inspecting = visible && elapsed >= 0.f && elapsed < c21.inspect_duration &&
            inspect_at > c21.blocked_at &&
            (input.fire_seconds < 0.f || elapsed <= input.fire_seconds);
        const float inspect_val = inspecting
            ? std::min({1.f, elapsed / 0.25f, (c21.inspect_duration - elapsed) / 0.2f})
            : 0.f;
        float beat_target = 0.f;
        if (inspecting && !c21.envelope_values.empty()) {
            const auto idx = static_cast<std::size_t>(std::floor(elapsed * c21.envelope_rate)) %
                c21.envelope_values.size();
            beat_target = c21.envelope_values[idx];
        }
        const float dt = c21.last_time > -1e8f ? std::clamp(seconds - c21.last_time, 0.f, 0.1f) : 0.f;
        c21.beat = inspecting
            ? c21.beat + (beat_target - c21.beat) * (1.f - std::exp(-dt * (beat_target > c21.beat ? 512.f : 10.f)))
            : 0.f;
        c21.last_time = seconds;
        champs_state_val = {inspect_val, c21.mvp ? 1.f : 0.f, 0.f, c21.beat};
    }
    else {
        // aemondir-inspect-glow-v2 (16 Dec 2026, user): the legion-edge blade (shader kuronami 9) reads
        // champsState.x as its glow: on only while inspecting (4.167 s, in 0.25 s, out 0.5 s, firing ends it).
        constexpr float legion_inspect = 4.167f;
        const float t = input.inspect_seconds;
        const bool inspecting = !input.hidden && t >= 0.f && t < legion_inspect &&
            (input.fire_seconds < 0.f || t <= input.fire_seconds);
        champs_state_val.x = inspecting
            ? std::clamp(t / 0.25f, 0.f, 1.f) * std::clamp((legion_inspect - t) / 0.5f, 0.f, 1.f) : 0.f;
    }
    if (vandal_fx) {
        const VandalFxFrame vf{cb.projection, gun_mount, gun.names, gw,
                               input.seconds, input.equip_seconds, input.inspect_seconds,
                               input.fire_seconds, input.melee_heavy, input.ads, !input.hidden};
        champs_state_val.z = VandalFx::champions_blade_activity(vf);
    }
    const auto sample_midas = [](const std::vector<Material::MidasKey>& keys, float t) -> float {
        if (keys.empty()) return 0.f;
        if (t <= keys.front().time) return keys.front().value;
        for (std::size_t i = 1; i < keys.size(); ++i) {
            if (t <= keys[i].time) {
                const float span = keys[i].time - keys[i - 1].time;
                const float a = span > 1e-6f ? (t - keys[i - 1].time) / span : 0.f;
                return keys[i - 1].value + (keys[i].value - keys[i - 1].value) * a;
            }
        }
        return keys.back().value;
    };
    if (!controller.program.empty()) shot_clocks.update(input);
    const float folder_inspect = pose.inspect_seconds;
    const float emblem_beat = controller.sample(folder_inspect);
    float folder_beat = 0.f;
    if (!music_envelope.empty() && folder_inspect >= 0.f) {
        const float phase = folder_inspect <= inspect_loop_start ? folder_inspect : inspect_loop_start +
            std::fmod(folder_inspect - inspect_loop_start, inspect_cycle - inspect_loop_start);
        const auto frame = std::min(music_envelope.size()-1, static_cast<std::size_t>(phase*music_rate));
        for (std::size_t i = 0; i<=std::min(frame,std::size_t{8}); ++i)
            folder_beat = std::max(folder_beat,music_envelope[frame-i]*(1.f-static_cast<float>(i)*.11f));
    }
    // Layers a skin's own program shows only after a kill, only at rest or only while inspecting.
    const auto layer_hidden = [&](const Material& material) {
        const auto gate = controller.mask[material.skin_layer];
        return ((gate & controller.after) && !input.eliminations) ||
            ((gate & controller.idle) && folder_inspect >= 0.f) ||
            ((gate & controller.inspect) && folder_inspect < 0.f);
    };
    const auto apply_skin_shader_constants = [&](const Group& group) {
        const auto& m = group.material;
        cb.champs_logo = m.champs_logo;
        cb.champs_params = m.champs_params;
        cb.champs_emit_col = m.champs_emit_col;
        cb.champs_logo_emit = m.champs_logo_emit;
        cb.champs_glow_col = m.champs_glow_col;
        cb.champs_ref = m.champs_ref;
        if (m.untoned) cb.champs_ref.w = 1.f;
        cb.champs_state = champs_state_val;
        cb.midas_mode = m.midas_mode;
        cb.midas_params = m.midas_params;
        cb.midas_noise_p = m.midas_noise_p;
        if (m.midas_mode.x > 2.5f) {
            const float equip_age = input.equip_seconds >= 0.f ? input.equip_seconds : 1e9f;
            cb.midas_scroll = {sample_midas(m.midas_scroll_curve, equip_age), input.seconds,
                               m.sigil_env ? 1.f : 0.f, m.sigil_env_rot};
            cb.midas_mode.w = input.hidden ? 0.f : sample_midas(m.midas_opacity_curve, equip_age);
        } else {
            cb.midas_scroll = {0.f, input.seconds, m.sigil_env ? 1.f : 0.f, m.sigil_env_rot};
        }
        cb.recon_camo = m.recon_camo;
        cb.recon_offset = m.recon_offset;
        cb.live_mode = m.live_mode;
        cb.live_mode.w = input.seconds;
        if (m.logo_flash > 0.f && input.eliminations && input.elimination_seconds >= 0.f)
            cb.live_mode.y = std::max(0.f, 1.f - input.elimination_seconds / m.logo_flash);
        cb.live_a = m.live_a;
        cb.live_b = m.live_b;
        cb.fresnel_color = m.fresnel_color;
        cb.fresnel_params = m.fresnel_params;
        cb.gun_levels = m.gun_levels;
        cb.gun_light = m.gun_light;
        cb.gun_cube.z = m.gun_turn;
        cb.gun_kind = {m.gun_kind, 0.f, 0.f, 0.f};
        cb.gun_data = m.gun_data;
        if (m.gun_kind > .5f) {
            const auto& drive = m.gun_drive;
            const auto runs = [](const std::vector<std::array<float, 2>>& keys, float t) {
                return !keys.empty() && t >= 0.f && t < keys.back()[0];
            };
            const bool charged = !drive.meter.empty() && state_program && state_program->meter;
            cb.gun_kind.y = charged ? sample_keys(drive.meter, meter)
                : runs(drive.reload, input.reload_seconds) ? sample_keys(drive.reload, input.reload_seconds)
                : runs(drive.inspect, input.inspect_seconds) ? sample_keys(drive.inspect, input.inspect_seconds)
                : sample_keys(drive.equip, input.equip_seconds >= 0.f ? input.equip_seconds : 1e9f);
            if (m.gun_kind > 9.5f && m.gun_kind < 10.5f) { // the liquid core follows the kills, see liquid_core in shader.inc
                const auto core = glow::liquid_core(core_locked ? 0u : static_cast<unsigned>(input.eliminations),
                                                    input.elimination_seconds, input.seconds);
                cb.gun_kind = {m.gun_kind, core.steps, core.pulse, core.gold};
                cb.gun_data[3].z = core.strength;
                cb.gun_data[3].w = core.flow;
                cb.gun_data[4].x = std::clamp(input.ads, 0.f, 1.f);
            }
            context->PSSetShaderResources(10, 5, m.gun_textures.data());
        }
        cb.skin_state = {};
        cb.skin_action = {};
        if (m.skin_layer) {
            const float pulse = (controller.mask[m.skin_layer] & controller.beat) ? emblem_beat : folder_beat;
            cb.skin_state = {float(m.skin_layer), folder_inspect,
                float(std::min(controller.cap, input.eliminations/controller.step)), pulse};
            const auto decay = [](float t,float rate) { return t < 0.f ? 0.f : std::max(0.f,1.f-t*rate); };
            const bool milestone = input.eliminations && input.eliminations % controller.milestone == 0;
            const float age = input.eliminations ? input.elimination_seconds : -1.f;
            cb.skin_action = {milestone ? 1.f : 0.f,decay(age,controller.pulseDecay),age,
                             decay(input.fire_seconds,controller.fireDecay)};
            cb.skin_times = {input.equip_seconds,input.reload_seconds,input.fire_seconds,input.ads};
            cb.skin_shots = shot_clocks.ages;
            const auto& event = controller.event;
            const float t = event=="equip" ? input.equip_seconds : event=="reload" ? input.reload_seconds :
                event=="fire" ? input.fire_seconds : event=="kill" ? age :
                event=="milestone" ? (milestone ? age : -1.f) : folder_inspect;
            const float elapsed = t-controller.delay;
            cb.skin_event = {float(input.eliminations), emblem_beat,elapsed,
                elapsed>=0.f && elapsed<controller.duration ? 1.f-elapsed/controller.duration : 0.f};
        }
        ID3D11ShaderResourceView* senv = m.sigil_env;
        context->PSSetShaderResources(8, 1, &senv);
    };
    const auto apply_arm_tint_and_mask = [&](const Mesh& active_mesh, const Group& group) {
        cb.arm_tint = {0, 0, 0, 0};
        cb.arm_mask_info = active_mesh.arms ? group.material.arm_mask_info : glm::vec4{0};
        if (active_mesh.arms && input.tint_enabled && input.team_tint >= 0 && tints) {
            if (const auto* team = tints->find_team(input.team_tint)) {
                cb.arm_tint = {team->tint_1p[0], team->tint_1p[1], team->tint_1p[2], 1.f};
            }
        } else if (!active_mesh.arms && group.material.champions_outline) {
            cb.arm_tint = group.material.outline_params;
            cb.arm_mask_info.w = 1.f;
        }
        ID3D11ShaderResourceView* mask_srv =
            input.valorant_lighting ? group.material.valorant_arm_mask : group.material.arm_mask;
        context->PSSetShaderResources(7, 1, &mask_srv);
    };
    // A kit part that shines only while some ability clips play (Hush's beads). `apart`: its light is drawn
    // into the glow layer, not here.
    const auto apply_clip_glow = [&](const Material& material, bool apart) {
        if (!material.has_clip_glow) return;
        const auto keys = material.clip_glow.find(input.ability_clip);
        const float shine = keys == material.clip_glow.end() ? 0.f
            : std::clamp(sample_keys(keys->second, input.ability_clip_time), 0.f, 4.f) * input.ability_clip_weight;
        cb.tint *= glm::mix(glm::vec4{1}, material.clip_glow_tint, std::min(shine, 1.f));
        cb.emissive = {glm::vec3(material.emissive) * shine, material.emissive.w};
        cb.surface.z = apart ? 1.f : 0.f;
        cb.arm_tint = glm::vec4{0}; // the light keeps its own colour, not the team's
    };
    if (active_kit && !kit_aw.empty()) {
        const auto& active_mesh = active_kit->mesh;
        const auto& rig = active_kit->rig;
        const auto& world = kit_aw;
        for (std::size_t i = 0; i < world.size(); ++i) {
            palette[i] = mount * world[i] * rig.inverse[i];
        }
        upload_bones(context, world.size());
        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, active_mesh.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(active_mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        for (const auto& group : active_mesh.groups) {
            const auto transparent = group.material.transparent;
            context->RSSetState(group.material.back_cull
                ? (input.left_handed ? raster_cull_back.Get() : raster_cull_front.Get())
                : raster.Get());
            context->OMSetBlendState(transparent ? (group.material.additive ? additive_blend.Get() : blend.Get()) : nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(model_depth(transparent), 1);
            surface_shader(group.material);
            cb.tint = group.material.tint;
            cb.material = group.material.values;
            cb.emissive = group.material.emissive;
            cb.emit_pan = group_pan(group.material);
            cb.glow_mask = group.material.glow_mask;
            cb.kuronami = group.material.kuronami;
            cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
            cb.surface = group.material.surface;
            cb.surface.z = 0.f;
            cb.iridescence = group.material.iridescence;
            apply_arm_tint_and_mask(active_mesh, group);
            apply_clip_glow(group.material, effects != nullptr);
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            const auto& bound_textures =
                input.valorant_lighting ? group.material.valorant_textures : group.material.textures;
            context->PSSetShaderResources(0, 6, bound_textures.data());
            context->DrawIndexed(group.count, group.first, 0);
        }
        if (!active_kit->launcher_only) {
            for (const auto& effect : input.ability_effects) {
                const auto ready = ability_effects ? ability_effects->ready(effect.name) : nullptr;
                if (!ready) continue;
                ready->draw(context, target, depth.Get(), w, h, finisher::View{cb.projection}, mount, effect.seconds,
                            {.opacity = input.ability_clip_weight});
                context->OMSetRenderTargets(1, &target, depth.Get());
            }
            return;
        }
    }
    const bool arms_only = input.streaming_arms || (active_kit && !kit_aw.empty() && active_kit->launcher_only);
    const bool glow_layer = effects && !(studio_input && studio_no_vfx());
    // Parts with a shader of their game (game_shader.hpp) come between the solid and the see-through ones of ours.
    const auto by_game = [&](const Mesh& m, const Group& group) {
        return group.material.game && !m.arms && !(skin_state_on && state_out.blend(group.material.name));
    };
    if (!ambient_cube.view && !game_cube_missing && std::ranges::any_of(meshes, [&](const Mesh& m) {
            return std::ranges::any_of(m.groups, [&](const Group& group) { return by_game(m, group); }); })) {
        game_cube_missing = true;
        av::log(LogLevel::warning, "Game shaders of the gun not used: the cube picture they reflect is missing");
    }
    const bool any_game = !arms_only && ambient_cube.view && std::ranges::any_of(meshes, [&](const Mesh& m) {
        return std::ranges::any_of(m.groups, [&](const Group& group) { return by_game(m, group); });
    });
    // Seconds since the strike of this number of a row began (5: the heavy one), below zero when it is another's turn.
    if (input.equip_seconds >= 0.f && input.equip_seconds < .05f) sight_in = false, sight_since = -1.f;
    if (const bool in = input.ads > sight_was || input.ads >= 1.f; input.ads != sight_was && in != sight_in)
        sight_in = in, sight_since = input.seconds;
    sight_was = input.ads;
    const auto game_frame = [&] {
        if (input.equip_seconds >= 0.f) held_from = input.seconds - input.equip_seconds;
        return game_shader::Frame{
            .projection = cb.projection, .view_to_world = glm::make_mat4(cb.view_to_world.data()),
            .size = {static_cast<float>(w), static_cast<float>(h)}, .seconds = input.seconds,
            .sun = glm::vec3(cb.sun_direction),
            .sun_light = {input.map_lighting.sun_light[0], input.map_lighting.sun_light[1], input.map_lighting.sun_light[2]},
            .ambient = input.spot_light[3] < 0 ? glm::vec3(cb.gun_probe)
                : glm::vec3{input.spot_light[0], input.spot_light[1], input.spot_light[2]},
            .place = input.spot_light[3] < 0 ? cb.gun_probe.w : input.spot_light[3],
            .cube_gain = cb.gun_cube.x, .cube_mips = cb.gun_cube.y, .cube = ambient_cube.view.Get(),
            .mirrored = input.left_handed, .bones = {palette.data(), std::min(gw.size(), palette.size())},
            .clocks = {input.equip_seconds, input.reload_seconds, input.inspect_seconds, input.fire_seconds,
                       input.ammo >= 0 && input.magazine_size > 0
                           ? std::min(1.f, static_cast<float>(input.ammo) / static_cast<float>(input.magazine_size)) : -1.f,
                       std::max(0.f, input.seconds - held_from), input.eliminations ? input.elimination_seconds : -1.f,
                       static_cast<float>(input.eliminations),
                       state_program && state_program->meter ? meter : game_shader::Frame::meter_off,
                       strike(0), strike(1), strike(2), strike(3), strike(4), strike(5),
                       sight_in ? input.seconds - sight_since : -1.f,
                       !sight_in && sight_since >= 0.f ? input.seconds - sight_since : -1.f}};
    };
    const auto draw_game_parts = [&] {
        game_shader::Frame frame = game_frame();
        if (!game_layer) game_layer = std::make_unique<game_shader::Layer>(device.Get());
        game_layer->open(context, depth.Get());
        for (std::size_t i = 0; i < gw.size(); ++i) palette[i] = gun_mount * gw[i] * gun.inverse[i];
        // AIMVAL_POSE_LOG=<file>: what the gun is drawn with, a line per picture (tools read it to measure loose parts).
        static const char* const pose_log = std::getenv("AIMVAL_POSE_LOG");
        if (pose_log && *pose_log) {
            json bones = json::array();
            for (std::size_t i = 0; i < gw.size(); ++i) {
                const glm::mat4 full = cb.projection * palette[i];
                bones.push_back(std::vector<float>(glm::value_ptr(full), glm::value_ptr(full) + 16));
            }
            std::ofstream(pose_log, std::ios::app) << json{{"t", input.seconds}, {"fire", input.fire_seconds}, {"ads", input.ads}, {"bones", bones}}.dump() << '\n';
        }
        upload_bones(context, gw.size());
        const bool looks_through = std::ranges::any_of(meshes, [&](const auto& m) {
            return !m.arms && std::ranges::any_of(m.groups, [&](const auto& g) {
                return g.material.game && g.material.game->reads_scene() && !state_hidden(m, g); });
        });
        for (const bool see_through : {false, true}) {
            if (see_through && looks_through) {
                frame.scene = game_layer->scene(context, target, depth.Get());
                context->RSSetState(raster.Get());
                context->IASetInputLayout(layout.Get());
                context->VSSetShader(vs.Get(), nullptr, 0);
                context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
            }
            context->OMSetDepthStencilState(model_depth(see_through), 1);
            for (const auto& m : meshes) {
                if (m.arms || (!show_reload_round && m.part == "reloadRound") || (hide_spare && m.part == "magazineSpare") || (hide_magazine && m.part == "magazine")) continue;
                const UINT stride = sizeof(Vertex);
                const UINT offset = 0;
                context->IASetVertexBuffers(0, 1, m.vertices.GetAddressOf(), &stride, &offset);
                context->IASetIndexBuffer(m.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
                for (const auto& group : m.groups) {
                    if (!by_game(m, group)) continue;
                    const auto& mat = group.material;
                    const auto& shader = mat.game_away && part_moves && part_moves->away(gun.index(mat.away_bone)) ? mat.game_away : mat.game;
                    if (shader->see_through() != see_through || state_hidden(m, group) || layer_hidden(mat)) continue;
                    if (shader->own_vertices()) {
                        const UINT more = sizeof(game_shader::MoreVertex);
                        context->IASetVertexBuffers(1, 1, m.more.GetAddressOf(), &more, &offset);
                    }
                    frame.plain = m.plain.get();
                    shader->bind(context, frame, shader->plain() && group.bone < gw.size() ? palette[group.bone] : gun_mount);
                    context->DrawIndexed(group.count, group.first, 0);
                    if (shader->own_vertices()) { // the parts after it use ours
                        context->IASetInputLayout(layout.Get());
                        context->VSSetConstantBuffers(10, 1, bone_buffer.GetAddressOf());
                    }
                }
            }
        }
        game_layer->composite(context, target);
        // what the parts after this expect, see the start of the pass
        context->OMSetRenderTargets(1, &target, depth.Get());
        context->RSSetState(raster.Get());
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetSamplers(0, 2, samplers.data());
        context->PSSetShaderResources(9, 1, ambient_cube.view.GetAddressOf());
    };
    for (int round = 0; round < (any_game ? 2 : 1); ++round) {
    if (round) draw_game_parts();
    for (const auto& m : meshes) {
        if (arms_only && !m.arms) {
            continue;  // raze-hands-v1: hideGun during Raze clips.
        }
        if (studio_input && m.arms) {
            continue;
        }
        if ((!show_reload_round && m.part == "reloadRound") ||
            (hide_spare && m.part == "magazineSpare") || (hide_magazine && m.part == "magazine")) {
            continue;
        }
        const bool use_kayo = m.arms && kayo_arms && input.kayo_arms_enabled &&
            input.team_tint >= 0 && !kaw.empty();
        const auto& active_mesh = m.arms && pose.local_arms ? pose.local_arms->mesh :
            use_kayo ? kayo_arms->mesh : arms_mesh(m);
        const auto& rig = m.arms && pose.local_arms ? pose.local_arms->rig :
            use_kayo ? kayo_arms->rig : (m.arms ? arms : gun);
        const auto& world = m.arms && pose.local_arms ? pose.local_aw :
            use_kayo ? kaw : (m.arms ? aw : gw);
        const auto& origin = m.arms ? mount : gun_mount;
        for (std::size_t i = 0; i < world.size(); ++i) {
            palette[i] = origin * world[i] * rig.inverse[i];
        }
        upload_bones(context, world.size());
        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, active_mesh.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(active_mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        for (const std::size_t group_index : draw_order(active_mesh.groups, glow_layer)) {
            if (!m.arms && is_bladestorm &&
                static_cast<int>(group_index) >= input.bladestorm_knives) {
                continue;
            }
            const auto& group = active_mesh.groups[group_index];
            if (state_hidden(m, group)) continue;
            if (layer_hidden(group.material)) continue;
            const auto* coming = skin_state_on && !m.arms ? state_out.blend(group.material.name) : nullptr;
            const auto transparent = group.material.transparent || coming;
            if (any_game && (by_game(m, group) || transparent != (round == 1))) continue;
            context->RSSetState(group.material.back_cull
                ? (input.left_handed ? raster_cull_back.Get() : raster_cull_front.Get())
                : raster.Get());
            context->OMSetBlendState(transparent ? (group.material.additive ? additive_blend.Get() : blend.Get()) : nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(model_depth(transparent), 1);
            surface_shader(group.material);
            if (coming) {
                context->PSSetShader(ps.Get(), nullptr, 0);
                const auto& a = coming->sweep->along;
                cb.sweep_along = {a[0], a[1], a[2], a[3]};
            }
            cb.sweep_now = {coming ? coming->fading ? 2.f : 1.f : 0.f, coming ? coming->amount : 0.f, 0.f, 0.f};
            cb.tint = group_tint(m, group);
            cb.material = group.material.values;
            cb.emissive = group_emission(active_mesh, group);
            cb.emit_pan = group_pan(group.material);
            cb.glow_mask = group.material.glow_mask;
            cb.kuronami = group.material.kuronami;
            cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
            cb.surface = group.material.surface;
            cb.surface.z = glow_layer && glows_apart(group.material) ? 1.f : 0.f;
            cb.iridescence = group.material.iridescence;
            apply_skin_shader_constants(group);
            apply_arm_tint_and_mask(active_mesh, group);
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            const auto& bound_textures =
                input.valorant_lighting ? group.material.valorant_textures : group.material.textures;
            context->PSSetShaderResources(0, 6, bound_textures.data());
            context->DrawIndexed(group.count, group.first, 0);
            if (m.arms && group.count && !input.hidden && !use_kayo &&
                (pose.local_arms || player_arms || (is_bladestorm && player_arms_name == "jett-player-arms") ||
                 (chamber_motion && player_arms_name == "chamber-player-arms")))
                drew_selected_arms = true;
        }
    }
    }
    cb.sweep_now = glm::vec4{0};
    if (input.streaming_arms) {
        ID3D11ShaderResourceView* clear = nullptr;
        context->PSSetShaderResources(6, 1, &clear);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
        return; // No old weapon attachments, emissive geometry, sights or muzzle effects.
    }
    cb.skin_state = glm::vec4{0};
    if (evori_familiar && !arms_only && !input.hidden &&
        evori_familiar->mount_bone >= 0 &&
        static_cast<std::size_t>(evori_familiar->mount_bone) < gw.size()) {
        const auto& ef = *evori_familiar;
        const Clip* active_clip = nullptr;
        float clip_time = 0.f;
        const bool reloading = input.reload_seconds >= 0.f && ef.reload_clip &&
            input.reload_seconds < ef.reload_clip->duration;
        const bool inspecting = !reloading && input.equip_seconds < 0.f &&
            !(input.fire_seconds >= 0.f && input.fire_seconds <= input.inspect_seconds) &&
            input.inspect_seconds >= 0.f && ef.inspect_clip &&
            input.inspect_seconds < ef.inspect_clip->duration;
        if (reloading) {
            active_clip = &*ef.reload_clip;
            clip_time = input.reload_seconds;
        } else if (inspecting) {
            active_clip = &*ef.inspect_clip;
            clip_time = input.inspect_seconds;
        }
        if (active_clip) {
            auto ef_pose = ef.rig.bind;
            active_clip->sample(clip_time, false, ef_pose);
            const auto ef_world = ef.rig.world(ef_pose);
            const glm::mat4 ef_origin = gun_mount * gw[static_cast<std::size_t>(ef.mount_bone)];
            for (std::size_t i = 0; i < ef_world.size(); ++i) {
                palette[i] = ef_origin * ef_world[i] * ef.rig.inverse[i];
            }
            upload_bones(context, ef_world.size());
            const UINT stride = sizeof(Vertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, ef.mesh.vertices.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(ef.mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
            for (const auto& group : ef.mesh.groups) {
                const auto transparent = group.material.transparent;
                context->RSSetState(group.material.back_cull
                    ? (input.left_handed ? raster_cull_back.Get() : raster_cull_front.Get())
                    : raster.Get());
                context->OMSetBlendState(transparent ? (group.material.additive ? additive_blend.Get() : blend.Get()) : nullptr, nullptr, UINT_MAX);
                context->OMSetDepthStencilState(model_depth(transparent), 1);
                surface_shader(group.material);
                cb.tint = group.material.tint;
                cb.material = group.material.values;
                cb.emissive = group_emission(ef.mesh, group);
                cb.emit_pan = group_pan(group.material);
                cb.glow_mask = group.material.glow_mask;
                cb.kuronami = group.material.kuronami;
                cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
                cb.surface = group.material.surface;
                cb.surface.z = glow_layer && glows_apart(group.material) ? 1.f : 0.f;
                cb.iridescence = group.material.iridescence;
                apply_skin_shader_constants(group);
                apply_arm_tint_and_mask(ef.mesh, group);
                context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
                const auto& bound_textures =
                    input.valorant_lighting ? group.material.valorant_textures : group.material.textures;
                context->PSSetShaderResources(0, 6, bound_textures.data());
                context->DrawIndexed(group.count, group.first, 0);
            }
        }
    }
    // Gun buddy: hung off the animated Gun_Buddy socket, as the game attaches it. A clip that moves
    // the socket (inspects of skins like Oni) moves the buddy; the procedural sway goes on top.
    if (input.gun_buddy != buddy_id) {
        load_buddy(input.gun_buddy);
    }
    if (buddy && buddy_socket >= 0 && !arms_only && !input.hidden && !input.is_melee) {
        const auto& bd = *buddy;
        const int parent = gun.parents[static_cast<std::size_t>(buddy_socket)];
        const glm::mat4 parent_world = parent >= 0 && static_cast<std::size_t>(parent) < gw.size()
            ? gw[static_cast<std::size_t>(parent)] : glm::mat4{1};
        const glm::mat4 socket_pose = static_cast<std::size_t>(buddy_socket) < gw.size()
            ? gw[static_cast<std::size_t>(buddy_socket)] : parent_world * buddy_socket_local;
        const glm::mat4 mount_origin = gun_mount * socket_pose * bd.offset;
        // midnight-locket-v2: 1=25% red, 2=50%, 3=75%, 4=100% red, 5=explode, 6+=black forever
        static const bool midnight_loop = std::getenv("AIMVAL_MIDNIGHT_LOOP") != nullptr &&
            std::string_view(std::getenv("AIMVAL_MIDNIGHT_LOOP")) != "0";
        auto eval_curve = [](float f, const std::array<float, 18>& vals) -> float {
            static constexpr std::array<float, 18> knots{1,24,48,60,75,90,105,120,135,146,147,160,180,204,205,220,240,264};
            if (f <= knots.front()) return vals.front();
            if (f >= knots.back()) return vals.back();
            for (std::size_t k = 0; k + 1 < knots.size(); ++k) {
                if (f <= knots[k + 1]) {
                    if (k == 9 || k == 13) return vals[k];
                    const float u = (f - knots[k]) / (knots[k + 1] - knots[k]);
                    return vals[k] + (vals[k + 1] - vals[k]) * u;
                }
            }
            return vals.back();
        };
        static constexpr std::array<float, 18> kFill{-4.4f,-4.4f,-1.732f,-1.452f,-0.343f,0.113f,0.92f,3.816f,4.2f,4.2f,4.2f,4.2f,4.2f,4.2f,4.2f,4.2f,4.2f,4.2f};
        static constexpr std::array<float, 18> kStreak{0,0,0,0,0,0,0.913f,0,0,0,0,0,0,0,0,0,0,0};
        static constexpr std::array<float, 18> kCrack{0,0,0,0,0,0.005f,0.45f,0.807f,0.95f,1,1,1,1,1,1,1,1,1};
        static constexpr std::array<float, 18> kGlow{1,1,1,1,1,1,1,1,1.543f,1.5f,1,1,1,1,1,1,1,1};
        static constexpr std::array<float, 18> kObs{0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1};
        static constexpr std::array<float, 18> kCore{0,0,0,0,0,0,0,0,0,0,0,0,0,0,1.5f,0.789f,1.191f,0.752f};
        static constexpr std::array<float, 18> kBoil{1,1.098f,1.264f,1.3f,1.55f,1.734f,1.978f,2.575f,3.127f,3.4f,3.392f,3.025f,1.903f,1.002f,1,1,1,1};
        static constexpr std::array<float, 18> kTime{0.022f,0.582f,1.352f,1.997f,2.952f,4.073f,5.656f,7.632f,9.824f,11.407f,11.567f,13.521f,15.622f,16.557f,16.577f,16.877f,17.277f,17.757f};

        float mn_frame = 1.f;
        float mn_fill = -4.4f, mn_streak = 0.f, mn_crack = 0.f, mn_glow = 1.f;
        float mn_obs = 0.f, mn_core = 0.f, mn_boil = 1.f, mn_time = input.seconds * 1.4f;
        float mn_shatter_u = 0.f, mn_crimson_flash = 0.f, mn_rebirth_flash = 0.f;

        // Red is always the full kill-4 red; original never reacts; purple is always purple.
        if (midnight_style >= 3) {
            mn_frame = 220.f;
            mn_fill = 4.2f;
            mn_obs = 1.f;
            mn_core = 0.95f + 0.30f * std::sin(input.seconds * 2.4f);
        } else if (midnight_style == 2) {
            mn_frame = 136.f;
            mn_fill = 4.2f;
            mn_crack = 0.95f;
            mn_glow = 1.54f;
            mn_boil = 3.15f;
        } else if (midnight_style == 0) {
            const bool timeline_mode = (midnight_loop ||
                (input.eliminations == 0 && input.inspect_seconds >= 0.f && input.inspect_seconds < 11.5f));
            if (timeline_mode) {
                mn_frame = midnight_loop
                    ? (1.f + std::fmod(std::max(0.f, input.seconds) * 24.f, 264.f))
                    : std::min(264.f, 1.f + input.inspect_seconds * 24.f);
                mn_fill   = eval_curve(mn_frame, kFill);
                mn_streak = eval_curve(mn_frame, kStreak);
                mn_crack  = eval_curve(mn_frame, kCrack);
                mn_glow   = eval_curve(mn_frame, kGlow);
                mn_obs    = eval_curve(mn_frame, kObs);
                mn_core   = eval_curve(mn_frame, kCore);
                mn_boil   = eval_curve(mn_frame, kBoil);
                mn_time   = eval_curve(mn_frame, kTime);
                mn_shatter_u = (mn_frame >= 147.f && mn_frame < 205.f) ? std::clamp((mn_frame - 147.f) / 57.f, 0.f, 1.f) : 0.f;
                mn_crimson_flash = (mn_frame >= 147.f && mn_frame < 157.f) ? (1.f - (mn_frame - 147.f) / 10.f) : 0.f;
                mn_rebirth_flash = (mn_frame >= 205.f && mn_frame < 216.f) ? (1.f - (mn_frame - 205.f) / 11.f) : 0.f;
            } else if (input.eliminations >= 1 && input.eliminations <= 4) {
                const float dt = input.elimination_seconds >= 0.f ? input.elimination_seconds : 1.f;
                const float ease = std::clamp(dt / 0.45f, 0.f, 1.f);
                const float smooth = ease * ease * (3.f - 2.f * ease);
                static constexpr std::array<float, 5> kKillFill{-4.4f, -1.75f, -0.35f, 0.95f, 4.20f};
                const auto kidx = static_cast<std::size_t>(input.eliminations);
                mn_frame = 40.f + static_cast<float>(input.eliminations) * 24.f;
                mn_fill = kKillFill[kidx - 1] + (kKillFill[kidx] - kKillFill[kidx - 1]) * smooth;
                static constexpr std::array<float, 4> kKillCrack{0.0f, 0.14f, 0.55f, 0.95f};
                static constexpr std::array<float, 4> kKillGlow{1.0f, 1.12f, 1.30f, 1.54f};
                static constexpr std::array<float, 4> kKillBoil{1.25f, 1.65f, 2.30f, 3.15f};
                const auto idx = static_cast<std::size_t>(input.eliminations - 1);
                mn_crack = kKillCrack[idx];
                mn_glow  = kKillGlow[idx];
                mn_boil  = kKillBoil[idx];
                mn_streak = (input.eliminations == 3 && dt < 0.7f) ? (1.f - dt / 0.7f) * 0.9f : 0.f;
            } else if (input.eliminations == 5) {
                // 5th kill: explodes and stays shattered until 6th kill
                const float dt = input.elimination_seconds >= 0.f ? input.elimination_seconds : 3.f;
                mn_frame = std::min(204.f, 147.f + dt * 24.f);
                mn_fill = 4.2f;
                mn_crack = 1.f;
                mn_glow = 1.5f;
                mn_boil = 3.2f;
                mn_shatter_u = std::clamp(dt / 2.35f, 0.f, 1.f);
                mn_crimson_flash = dt < 0.42f ? (1.f - dt / 0.42f) : 0.f;
            } else if (input.eliminations >= 6) {
                // 6th kill+: comes back and turns glossy black obsidian forever
                const float dt = input.elimination_seconds >= 0.f ? input.elimination_seconds : 2.f;
                mn_frame = 220.f;
                mn_fill = 4.2f;
                mn_obs = 1.f;
                mn_core = 0.95f + 0.30f * std::sin(input.seconds * 2.4f);
                mn_boil = 1.f;
                mn_rebirth_flash = (input.eliminations == 6 && dt < 0.55f) ? (1.f - dt / 0.55f) : 0.f;
            }
        }
        const auto draw_mesh_groups = [&](const Mesh& m, bool is_midnight) {
            const UINT stride = sizeof(Vertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, m.vertices.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(m.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
            for (std::size_t gi = 0; gi < m.groups.size(); ++gi) {
                const auto& group = m.groups[gi];
                const auto transparent = group.material.transparent;
                context->RSSetState(raster.Get());
                context->OMSetBlendState(transparent ? (group.material.additive ? additive_blend.Get() : blend.Get()) : nullptr, nullptr, UINT_MAX);
                context->OMSetDepthStencilState(model_depth(transparent), 1);
                surface_shader(group.material);
                cb.tint = group.material.tint;
                cb.material = group.material.values;
                cb.emissive = group_emission(m, group);
                cb.emit_pan = group_pan(group.material);
                cb.glow_mask = group.material.glow_mask;
                cb.kuronami = group.material.kuronami;
                cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
                cb.surface = group.material.surface;
                cb.surface.z = glow_layer && glows_apart(group.material) ? 1.f : 0.f;
                cb.iridescence = group.material.iridescence;
                apply_skin_shader_constants(group);
                apply_arm_tint_and_mask(m, group);
                if (is_midnight) {
                    const float pid = gi < midnight_part_ids.size() ? midnight_part_ids[gi] : 0.f;
                    cb.skin_state = {-1.f, pid, mn_frame, input.seconds};
                    cb.skin_action = {mn_fill, mn_crack, mn_glow, mn_obs};
                    cb.skin_times = {mn_streak, mn_core, mn_boil, mn_time};
                    cb.skin_event = {midnight_z_range.x, midnight_z_range.y, mn_shatter_u, mn_rebirth_flash};
                    cb.skin_shots = {midnight_heart_center.x, midnight_heart_center.y, midnight_heart_center.z, mn_crimson_flash};
                } else {
                    cb.skin_state = glm::vec4{0};
                }
                context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
                const auto& bound_textures =
                    input.valorant_lighting ? group.material.valorant_textures : group.material.textures;
                context->PSSetShaderResources(0, 6, bound_textures.data());
                context->DrawIndexed(group.count, group.first, 0);
            }
        };
        // buddy-mount-game-v1 (17 Dec 2026): Gunbuddy_Attachment_Skeletal does
        // AddSkeletalMeshToMesh(mount, "Gun_Buddy") then AddSkeletalMeshToMesh(charm, "Ring"):
        // the holder sits exactly on the gun's own Gun_Buddy socket (skins like Oni move that socket
        // themselves) and the charm sits exactly on the holder's Ring bone. No per-gun shift or twist;
        // those are only for a charm without a holder. buddy-swing-v1: where that point lies inside
        // the gun, holder and charm move out just as far as needed (buddy_swing.hpp).
        glm::mat4 origin = mount_origin;
        if (buddy_mount) {
            const auto& bm = *buddy_mount;
            const auto mworld = bm.rig.world(bm.rig.bind);
            const glm::mat4 socket_world = gun_mount * socket_pose * glm::translate(glm::mat4{1}, buddy_room.push);
            for (std::size_t i = 0; i < mworld.size(); ++i) {
                palette[i] = socket_world * mworld[i] * bm.rig.inverse[i];
            }
            upload_bones(context, mworld.size());
            draw_mesh_groups(bm.mesh, false);
            const int ring = bm.rig.index("Ring");
            origin = ring >= 0 && static_cast<std::size_t>(ring) < mworld.size()
                ? socket_world * mworld[static_cast<std::size_t>(ring)]
                : socket_world * glm::translate(glm::mat4{1}, bm.ring_offset);
        }
        // buddy-swing-v1: the charm hangs down and swings on its ring, whatever way the gun turns.
        // A studio still is square to the gun, so its view is level.
        const glm::vec3 away = glm::mat3(gun_mount * socket_pose) * buddy_room.out;
        origin = hang_along(origin, buddy_swing.step({
            .seconds = input.seconds,
            .hook = glm::vec3(origin[3]),
            .out = glm::dot(away, away) > 0.f ? glm::normalize(away) : glm::vec3{0},
            .lean = buddy_room.lean,
            .yaw = studio_input ? 0.f : input.world_camera.yaw,
            .pitch = studio_input ? 0.f : input.world_camera.pitch,
            .speed = {input.right_speed, input.vertical_speed, input.forward_speed}}));
        // Spin of the inner disc (SWAY in gun-buddy.mjs).
        auto bpose = bd.rig.bind;
        const float el = input.seconds;
        if (bpose.size() > 2 && midnight_style < 0) {
            bpose[2].rotation = bpose[2].rotation * glm::angleAxis(el, glm::vec3{0, 0, 1});
        }
        const auto bworld = bd.rig.world(bpose);
        for (std::size_t i = 0; i < bworld.size(); ++i) {
            palette[i] = origin * bworld[i] * bd.rig.inverse[i];
        }
        upload_bones(context, bworld.size());
        draw_mesh_groups(bd.mesh, midnight_style >= 0);
        // midnight-aura-v1: black smoke behind the charm once it turns (6th kill onward)
        if ((midnight_style == 0 || midnight_style == 4) && mn_obs > 0.5f) {
            context->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(model_depth(true), 1);
            cb.skin_state = {-2.f, mn_rebirth_flash, 0.f, input.seconds};
            cb.skin_shots = {midnight_heart_center.x, midnight_heart_center.y, midnight_heart_center.z, 0.f};
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            context->Draw(6, 0);
        }
        cb.skin_state = glm::vec4{0};
        cb.skin_action = glm::vec4{0};
        cb.skin_times = glm::vec4{0};
        cb.skin_event = glm::vec4{0};
        cb.skin_shots = glm::vec4{-1.f};
    }
    // Collection sights: the device hangs off the gun's Reflex socket and folds with ADS.
    // port: app/site/next/js/DXHU7cEs.js:35,182 and device-runtime.mjs:4 @91eb5be
    if (sight && pose.sight_visible && !pose.sw.empty() &&
        sight->socket >= 0 && static_cast<std::size_t>(sight->socket) < gw.size()) {
        const glm::mat4 device_mount = gun_mount *
            gw[static_cast<std::size_t>(sight->socket)] *
            glm::translate(glm::mat4{1}, {0.f, 0.f, sight->route.mount_z});
        const glm::mat4& device_world = device_mount;
        if (std::getenv("AIMVAL_SIGHT_DIAG") && *std::getenv("AIMVAL_SIGHT_DIAG")) {
            glm::vec3 ndc_min{std::numeric_limits<float>::max()};
            glm::vec3 ndc_max{std::numeric_limits<float>::lowest()};
            float min_w = std::numeric_limits<float>::max();
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 local{(corner & 1) ? sight->bind_max.x : sight->bind_min.x,
                                      (corner & 2) ? sight->bind_max.y : sight->bind_min.y,
                                      (corner & 4) ? sight->bind_max.z : sight->bind_min.z};
                const auto clip = cb.projection * device_world * glm::vec4{local, 1.f};
                min_w = std::min(min_w, clip.w);
                const auto ndc = glm::vec3{clip} / (clip.w == 0.f ? 1.f : clip.w);
                ndc_min = glm::min(ndc_min, ndc);
                ndc_max = glm::max(ndc_max, ndc);
            }
            std::ostringstream diag;
            diag << "draw device=" << sight_device_name(sight->route.device)
                 << " open=" << pose.sight_open << " mount_z=" << sight->route.mount_z
                 << " socket_world=" << (gun_mount * gw[static_cast<std::size_t>(sight->socket)])[3].x
                 << ',' << (gun_mount * gw[static_cast<std::size_t>(sight->socket)])[3].y
                 << ',' << (gun_mount * gw[static_cast<std::size_t>(sight->socket)])[3].z
                 << " root_world=" << device_mount[3].x << ',' << device_mount[3].y << ','
                 << device_mount[3].z << " ndc_min=" << ndc_min.x << ',' << ndc_min.y << ','
                 << ndc_min.z << " ndc_max=" << ndc_max.x << ',' << ndc_max.y << ','
                 << ndc_max.z << " min_w=" << min_w;
            if (!pose.sw.empty()) {
                const auto lens = sight->rig.index("Lens");
                diag << " seconds=" << input.seconds << " bind0=" << pose.sw[0][3].x << ','
                     << pose.sw[0][3].y << ',' << pose.sw[0][3].z;
                if (lens >= 0) {
                    diag << " lens=" << pose.sw[static_cast<std::size_t>(lens)][3].x << ','
                         << pose.sw[static_cast<std::size_t>(lens)][3].y << ','
                         << pose.sw[static_cast<std::size_t>(lens)][3].z;
                    const auto clip = cb.projection * device_world *
                        pose.sw[static_cast<std::size_t>(lens)][3];
                    if (std::abs(clip.w) > 1e-6f) {
                        diag << " lens_ndc=" << clip.x / clip.w << ',' << clip.y / clip.w
                             << ',' << clip.z / clip.w;
                    }
                }
                const auto wing = device_world * pose.sw[2] * sight->rig.inverse[2];
                diag << " wing_x=" << wing[0][0] << ',' << wing[0][1] << ',' << wing[0][2];
                const auto glow_clip = cb.projection * device_world *
                    glm::vec4{sight->glow_center, 1.f};
                if (std::abs(glow_clip.w) > 1e-6f) {
                    diag << " glow_ndc=" << glow_clip.x / glow_clip.w << ','
                         << glow_clip.y / glow_clip.w << ',' << glow_clip.z / glow_clip.w;
                }
            }
            sight_diag(diag.str());
        }
        const auto palette_count = std::min(pose.sw.size(), palette.size());
        for (std::size_t i = 0; i < palette_count; ++i) {
            palette[i] = device_world * pose.sw[i] * sight->rig.inverse[i];
        }
        upload_bones(context, palette_count);
        const auto bind_sight = [&](const Mesh& mesh) {
            const UINT stride = sizeof(Vertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        };
        const auto draw_group = [&](const Group& group, bool emissive_pass) {
            if (emissive_pass) {
                context->PSSetShader(emissive_ps.Get(), nullptr, 0);
                context->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
                context->OMSetDepthStencilState(blend_depth.Get(), 0);
                cb.emissive = {group.material.emissive.x, group.material.emissive.y,
                               group.material.emissive.z, 0.f};
                cb.emit_pan = group_pan(group.material);
            } else {
                surface_shader(group.material);
                context->OMSetBlendState(group.material.transparent ? blend.Get() : nullptr,
                                         nullptr, UINT_MAX);
                context->OMSetDepthStencilState(
                    group.material.transparent ? blend_depth.Get() : nullptr, 0);
                cb.emissive = group.material.emissive;
                cb.emit_pan = group_pan(group.material);
            }
            cb.tint = group.material.tint;
            cb.material = group.material.values;
            cb.glow_mask = {0.f, 0.f, 0.f, 0.f};
            cb.kuronami = {0.f, 0.f, 0.f, 0.f};
            cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
            cb.surface = group.material.surface;
            cb.surface.z = 1.f;
            cb.iridescence = {0.f, 0.f, 0.f, 0.f};
            cb.arm_tint = {0.f, 0.f, 0.f, 0.f};
            cb.arm_mask_info = {0.f, 0.f, 0.f, 0.f};
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            const auto& bound_textures = input.valorant_lighting
                ? group.material.valorant_textures : group.material.textures;
            context->PSSetShaderResources(0, 6, bound_textures.data());
            context->DrawIndexed(group.count, group.first, 0);
        };
        if (!sight->body.groups.empty()) {
            bind_sight(sight->body);
            for (const auto& group : sight->body.groups) {
                draw_group(group, false);
            }
        }
        if (!sight->glow.groups.empty()) {
            bind_sight(sight->glow);
            for (const auto& group : sight->glow.groups) {
                draw_group(group, true);
            }
        }
        if (!sight->reticle.groups.empty() && pose.sight_open) {
            bind_sight(sight->reticle);
            for (const auto& group : sight->reticle.groups) {
                draw_group(group, true);
            }
        }
        context->PSSetShader(ps.Get(), nullptr, 0);
    }
    const bool reflex_housing_on = reflex_housing_vb && reflex_bone >= 0 && !arms_only && !input.hidden;
    if (reflex_housing_on) {
        // reflex-housing-lit-v1: device-runtime.mjs body material (map, roughness, metalness,
        // ORM, normal and emissive maps per skin runtime) through the gun's lit shader.
        upload_bones(context, reflex_sight->housing_palette(
            gun_mount * gw[static_cast<std::size_t>(reflex_bone)], palette));
        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, reflex_housing_vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(reflex_sight->housing_indices(), DXGI_FORMAT_R16_UINT, 0);
        context->RSSetState(raster.Get());
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(model_depth(false), 1);
        context->PSSetShader(opaque_ps.Get(), nullptr, 0);
        for (const auto& g : reflex_sight->housing_body_groups()) {
            const float normal_scale = g.normal ? 1.f : 0.f;
            cb.tint = {1.f, 1.f, 1.f, 1.f};
            cb.material = {normal_scale, normal_scale, g.roughness, g.metalness};
            cb.emissive = {g.emissive ? g.emissive_color : glm::vec3{0.f}, 0.f};
            cb.emit_pan = glm::vec4{0.f};
            cb.glow_mask = {0.f, 0.f, 0.f, 0.f};
            cb.kuronami = {0.f, 0.f, 0.f, 0.f};
            cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
            // DXHU7cEs.js Re: gunAlbedoLift 0.45. reflex-housing-env-v1: no reflected sky on the
            // sight body (sky_light.w), so full-metal housings (Prime) stay dark gunmetal as on web.
            cb.skin_state.x = static_cast<float>(controller.sight);
            cb.surface = {.45f, 0.f, 0.f, 0.f};
            cb.sky_light.w = 1.f;
            cb.iridescence = {0.f, 0.f, 0.f, 0.f};
            cb.arm_tint = {0.f, 0.f, 0.f, 0.f};
            cb.arm_mask_info = {0.f, 0.f, 0.f, 0.f};
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            const std::array<ID3D11ShaderResourceView*, 6> textures{
                g.color, g.normal ? g.normal : reflex_white.Get(), g.orm ? g.orm : reflex_white.Get(),
                g.emissive ? g.emissive : reflex_black.Get(), reflex_white.Get(), reflex_white.Get()};
            context->PSSetShaderResources(0, 6, textures.data());
            context->DrawIndexed(g.count, g.start, 0);
        }
        context->PSSetShader(ps.Get(), nullptr, 0);
        cb.skin_state = glm::vec4{0};
        cb.sky_light.w = 0.f;
    }
    // Weapon glow (glow.hpp): made on first use; any failure turns it off for this viewmodel and
    // the frame keeps its old look.
    ViewmodelGlow* const glow_frame = [&]() -> ViewmodelGlow* {
        if (input.glow_level <= 0 || glow_failed || folder_skin) return nullptr;
        if (!glow_pass) {
            try {
                glow_pass = std::make_unique<ViewmodelGlow>(device.Get());
            } catch (const std::exception& e) {
                glow_failed = true;
                av::log(LogLevel::warning, std::string("Weapon glow off: ") + e.what());
                return nullptr;
            }
        }
        glow_pass->cancel();
        return glow_pass.get();
    }();
    const auto glow_step = [&](auto&& step) {
        if (!glow_frame || glow_failed) return;
        try {
            step();
        } catch (const std::exception& e) {
            glow_failed = true;
            glow_frame->cancel();
            context->OMSetRenderTargets(1, &target, depth.Get());
            context->RSSetViewports(1, &viewport);
            av::log(LogLevel::warning, std::string("Weapon glow off: ") + e.what());
        }
    };
    // Effect light blooms from here on. A skin's vfx layer blooms its own effects, so with one
    // the copy waits until that layer is composited. A frame without effect light needs no copy.
    const bool flash_light = muzzle && !studio_input && !own_muzzle &&
        !(vandal_fx && vandal_fx->has_skin_flash()) && muzzle_bone_ >= 0 &&
        static_cast<std::size_t>(muzzle_bone_) < gw.size() && muzzle->live(input);
    const bool folder_light = !arms_only && !input.hidden &&
        std::ranges::any_of(folder_meshes, [&](const FolderMesh& mesh) {
            return mesh.visible(input, folder_inspect, pose.idle);
        });
    const bool reflex_on = reflex_sight && reflex_sight->ready() && !own_reticle && reflex_bone >= 0 &&
        !arms_only && !input.hidden;
    const bool sigil_on = sigil_outline && !arms_only &&
        !(skin_state_on && !state_out.visible("sigilOutline", ""));
    const bool skin_light = naru_fx || vandal_fx || kogitsune_sim || reaver_fx || sigil_on ||
        (hh_sight && is_headhunter && pose.hh_sight_fade > 1e-4f) ||
        (reflex_on && reflex_sight->draws(reflex_housing_on));
    if (!effects && (flash_light || folder_light || skin_light)) {
        glow_step([&] { glow_frame->snapshot(context, target); });
    }
    if (naru_fx) {
        const bool use_kayo_arms = kayo_arms && input.kayo_arms_enabled &&
            input.team_tint >= 0 && !kaw.empty();
        const auto& arms_rig_ref = use_kayo_arms ? kayo_arms->rig : arms;
        const auto& arms_world_ref = use_kayo_arms ? kaw : aw;
        const NaruKamiFrame fx_frame{
            cb.projection,
            mount,
            gun_mount,
            gun.names,
            gw,
            arms_rig_ref.names,
            arms_world_ref,
            input.seconds,
            input.equip_seconds,
            input.inspect_seconds,
            input.fire_seconds,
            input.fire_tick,
            pose.visual_kunai,
            input.melee_kunai,
            input.melee_transform,
            input.melee_from_kunai,
            true,
        };
        naru_fx->draw(context, target, fx_frame);
    }
    if (vandal_fx && !arms_only && !input.hidden) {
        vandal_fx->draw(context, target, depth.Get(),
                        {cb.projection, gun_mount, gun.names, gw,
                         input.seconds, input.equip_seconds, input.inspect_seconds,
                         input.fire_seconds, input.melee_heavy, input.ads, true});
    }
    if (kogitsune_sim && !arms_only && !input.hidden) {
        const bool use_kayo_arms = kayo_arms && input.kayo_arms_enabled &&
            input.team_tint >= 0 && !kaw.empty();
        const auto& arms_rig_ref = use_kayo_arms ? kayo_arms->rig : arms;
        const auto& arms_world_ref = use_kayo_arms ? kaw : aw;
        kogitsune_sim->draw(context, target, depth.Get(),
                            {cb.projection, mount, gun_mount, gun.names, gw,
                             arms_rig_ref.names, arms_world_ref,
                             input.seconds, input.equip_seconds, input.reload_seconds,
                             input.inspect_seconds, input.fire_seconds,
                             static_cast<int>(input.melee_combo), input.melee_heavy, input.is_melee, true});
    }
    if (reaver_fx && !arms_only && !input.hidden) {
        const bool use_kayo_arms = kayo_arms && input.kayo_arms_enabled &&
            input.team_tint >= 0 && !kaw.empty();
        const auto& arms_rig_ref = use_kayo_arms ? kayo_arms->rig : arms;
        const auto& arms_world_ref = use_kayo_arms ? kaw : aw;
        reaver_fx->draw(context, target, depth.Get(),
                        {cb.projection, mount, gun_mount, gun.names, gw,
                         arms_rig_ref.names, arms_world_ref,
                         input.seconds, input.equip_seconds,
                         input.inspect_seconds, input.fire_seconds,
                         static_cast<int>(input.melee_combo), input.melee_heavy, true});
    }
    if (hh_sight && is_headhunter && pose.hh_sight_fade > 1e-4f) {
        hh_sight->draw(context, target, w, h, cb.projection, pose.hh_sight_fade);
    }
    if (reflex_on) {
        reflex_sight->draw(context, target, depth.Get(), w, h, cb.projection,
                           gun_mount * gw[static_cast<std::size_t>(reflex_bone)],
                           input.map_lighting, input.seconds, input.left_handed, reflex_housing_on, input.ads);
    }
    // skin-state-parts-v1: the top player outline is a state part ("part": "sigilOutline"), so one skin can show it
    // only after the first kill instead of being a separate "MVP" skin.
    if (sigil_on) {
        const auto& o = *sigil_outline;
        context->IASetInputLayout(o.layout.Get());
        context->VSSetShader(o.vs.Get(), nullptr, 0);
        context->PSSetShader(o.ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, o.constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, o.constants.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        const std::array<ID3D11ShaderResourceView*, 2> osrvs{o.smoke, o.scroll};
        context->PSSetShaderResources(0, 2, osrvs.data());
        context->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(blend_depth.Get(), 0);
        context->RSSetState(input.left_handed ? o.cull_back.Get() : o.cull_front.Get());
        const UINT stride = sizeof(SigilOutline::Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, o.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(o.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        SigilOutline::Constants ocb{};
        ocb.model_view = gun_mount;
        ocb.projection = cb.projection;
        for (const auto& [width_scale, opacity] : std::array<std::pair<float, float>, 2>{{{4.2f, .32f}, {1.7f, .78f}}}) {
            ocb.color_opacity = {o.color, opacity};
            ocb.params = {o.near_width * width_scale, o.far_width * width_scale, o.distance_m,
                          input.seconds * o.speed};
            context->UpdateSubresource(o.constants.Get(), 0, nullptr, &ocb, 0, 0);
            context->DrawIndexed(o.index_count, 0, 0);
        }
        context->RSSetState(raster.Get());
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
    }
    // Emissive parts of the held meshes into the HDR layer that `open` makes and binds before the
    // first of them (vfx layer or weapon glow). Without a lit part there is no layer and no bloom.
    // Additive light parts join only while the glow is on (glow::blooms_additive).
    const bool additive_light = glow::blooms_additive(input.glow_level);
    const auto draw_emissive_meshes = [&](auto&& open) {
        bool opened = false;
        for (const auto& m : meshes) {
            if ((arms_only && !m.arms) || (studio_input && m.arms)) {
                continue;
            }
            if ((!show_reload_round && m.part == "reloadRound") ||
                (hide_spare && m.part == "magazineSpare") || (hide_magazine && m.part == "magazine")) {
                continue;
            }
            const bool use_kayo = m.arms && kayo_arms && input.kayo_arms_enabled &&
                input.team_tint >= 0 && !kaw.empty();
            const auto& active_mesh = m.arms && pose.local_arms ? pose.local_arms->mesh :
                use_kayo ? kayo_arms->mesh : arms_mesh(m);
            bool bound = false;
            for (std::size_t group_index = 0; group_index < active_mesh.groups.size(); ++group_index) {
                if (!m.arms && is_bladestorm &&
                    static_cast<int>(group_index) >= input.bladestorm_knives) {
                    continue;
                }
                const auto& group = active_mesh.groups[group_index];
                const auto& material = group.material;
                if (state_hidden(m, group) || layer_hidden(material)) continue;
                if (any_game && by_game(m, group)) continue; // its shader gave the light already
                if (skin_state_on && !m.arms && state_out.blend(material.name)) continue; // the look below still gives the light
                if ((material.transparent && !(additive_light && material.additive)) ||
                    (!material.champions_source && material.fresnel_params.y <= .5f &&
                     material.emissive.x <= 0 &&
                     material.emissive.y <= 0 && material.emissive.z <= 0)) {
                    continue;
                }
                const glm::vec4 emission = group_emission(active_mesh, group);
                // A skin's own shader program may add light the material values don't show.
                if (controller.program.empty() && !lights_up(material, emission)) continue;
                if (!opened) {
                    open();
                    opened = true;
                }
                if (!bound) {
                    bound = true;
                    const auto& rig = m.arms && pose.local_arms ? pose.local_arms->rig : use_kayo ? kayo_arms->rig : (m.arms ? arms : gun);
                    const auto& world = m.arms && pose.local_arms ? pose.local_aw : use_kayo ? kaw : (m.arms ? aw : gw);
                    const auto& origin = m.arms ? mount : gun_mount;
                    for (std::size_t i = 0; i < world.size(); ++i) {
                        palette[i] = origin * world[i] * rig.inverse[i];
                    }
                    upload_bones(context, world.size());
                    const UINT stride = sizeof(Vertex);
                    const UINT offset = 0;
                    context->IASetVertexBuffers(0, 1, active_mesh.vertices.GetAddressOf(), &stride, &offset);
                    context->IASetIndexBuffer(active_mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
                }
                context->RSSetState(material.back_cull // as in the main pass: an outline's hull shows only its far side
                    ? (input.left_handed ? raster_cull_back.Get() : raster_cull_front.Get()) : raster.Get());
                cb.tint = group_tint(m, group);
                cb.material = material.values;
                cb.emissive = emission;
                cb.emit_pan = group_pan(material);
                cb.glow_mask = material.glow_mask;
                cb.kuronami = material.kuronami;
                cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
                cb.surface = material.surface;
                cb.iridescence = material.iridescence;
                apply_skin_shader_constants(group);
                apply_arm_tint_and_mask(active_mesh, group);
                context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
                const auto& bound_textures =
                    input.valorant_lighting ? material.valorant_textures : material.textures;
                context->PSSetShaderResources(0, 6, bound_textures.data());
                if (material.additive) context->OMSetBlendState(light_blend.Get(), nullptr, UINT_MAX);
                context->DrawIndexed(group.count, group.first, 0);
                if (material.additive) context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            }
        }
        if (opened) context->RSSetState(raster.Get());
    };
    if (effects) {
        effects->set_bloom_scale(input.glow_level < 0 ? 1.f : glow::level_strength(input.glow_level));
        if (has_glow_look && input.glow_level > glow::level_off) {
            const auto& d = effects->descriptor_bloom();
            const auto b = glow::effects_bloom(glow_look, {d.x, d.y, d.z, d.w});
            effects->set_bloom_look(glm::vec4{b[0], b[1], b[2], b[3]});
        } else {
            effects->set_bloom_look(std::nullopt);
        }
        effects->defer_hdr(context, target, depth.Get());
        // The sights and skin effects above draw with their own shaders and leave them bound.
        context->IASetInputLayout(layout.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetSamplers(0, 2, samplers.data());
        context->PSSetShader(emissive_ps.Get(), nullptr, 0);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(blend_depth.Get(), 0);
        if (active_kit && !kit_aw.empty()) {
        effects->open_hdr(context);
        const auto& active_mesh = active_kit->mesh;
        const auto& rig = active_kit->rig;
        const auto& world = kit_aw;
        for (std::size_t i = 0; i < world.size(); ++i) {
            palette[i] = mount * world[i] * rig.inverse[i];
        }
        upload_bones(context, world.size());
        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, active_mesh.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(active_mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        for (const auto& group : active_mesh.groups) {
            const auto transparent = group.material.transparent;
            context->RSSetState(group.material.back_cull
                ? (input.left_handed ? raster_cull_back.Get() : raster_cull_front.Get())
                : raster.Get());
            context->OMSetBlendState(transparent ? (group.material.additive ? additive_blend.Get() : blend.Get()) : nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(model_depth(transparent), 1);
            cb.tint = group.material.tint;
            cb.material = group.material.values;
            cb.emissive = group.material.emissive;
            cb.emit_pan = group_pan(group.material);
            cb.glow_mask = group.material.glow_mask;
            cb.kuronami = group.material.kuronami;
            cb.view_time = {input.seconds, 0.f, 0.f, 0.f};
            cb.surface = group.material.surface;
            cb.surface.z = 0.f;
            cb.iridescence = group.material.iridescence;
            apply_arm_tint_and_mask(active_mesh, group);
            apply_clip_glow(group.material, false);
            context->UpdateSubresource(constants.Get(), 0, nullptr, &cb, 0, 0);
            const auto& bound_textures =
                input.valorant_lighting ? group.material.valorant_textures : group.material.textures;
            context->PSSetShaderResources(0, 6, bound_textures.data());
            context->DrawIndexed(group.count, group.first, 0);
        }
        if (!active_kit->launcher_only) {
            return;
        }
    }
        // The layer goes through the pack's exposure (.36), which the converter's display strength of a light does not count
        // on: twice as strong matched the game's pictures best (28 families). Skins that change with kills were matched without.
        const float own_exposure = cb.gun_cube.w;
        if (effects->film()) {
            float glow = skin_state_on ? 1.f : 2.f; // AIMVAL_GUN_GLOW=<number> tries another strength
            if (const auto* v = std::getenv("AIMVAL_GUN_GLOW")) glow = static_cast<float>(std::atof(v));
            cb.gun_cube.w = glow;
        }
        draw_emissive_meshes([&] { effects->open_hdr(context); });
        cb.gun_cube.w = own_exposure;
        const bool use_kayo_arms = kayo_arms && input.kayo_arms_enabled &&
            input.team_tint >= 0 && !kaw.empty();
        const auto& arms_rig_ref = use_kayo_arms ? kayo_arms->rig : arms;
        const auto& arms_world_ref = use_kayo_arms ? kaw : aw;
        vfx::Frame effect_frame{cb.projection, gun_mount, gun.names, gw,
                                      input.seconds, input.fire_seconds, input.equip_seconds,
                                      input.reload_seconds, pose.inspect_seconds, ads,
                                      mount, studio_input ? std::span<const std::string>{}
                                                   : std::span<const std::string>(arms_rig_ref.names),
                                      arms_world_ref, input.fire_heavy || input.melee_heavy,
                                      muzzle_local_offset_, pose.vfx_states,
                                      reflex_open ? input.seconds - reflex_open_at : -1.f,
                                      finisher && input.eliminations >= finisher->min_kills &&
                                          finisher->active(input.finisher_seconds)
                                          ? input.finisher_seconds : -1.f,
                                      input.eliminations ? input.elimination_seconds : -1.f,
                                      melee_attacks.empty() ? input.melee_combo
                                          : input.melee_combo % static_cast<unsigned>(melee_attacks.size()),
                                      meter_state.before(), meter_state.after()};
        if (input.is_melee) {
            effect_frame.fire_cut = av::melee::swing_cut(input.fire_seconds, input.inspect_seconds,
                                                         input.equip_seconds, input.reload_seconds);
        }
        // Dev aid: AIMVAL_VFX_DIAG=<path> prints the animated Muzzle frame next to every effect's
        // resolved center and long axis at the captured fire time, so a muzzle offset can be measured
        // instead of guessed.
        if (const auto* path = std::getenv("AIMVAL_VFX_DIAG"); path && *path) {
            static bool written = false;
            if (!written) {
                written = true;
                write_placement_diag(path, gun, gw, gun_mount, cb.projection, w, h,
                                     effects->placements(effect_frame));
            }
        }
        if (!arms_only && !input.without_effects && !(studio_input && studio_no_vfx())) {
            const auto place = game_frame();
            effect_frame.game = &place;
            effects->draw(context, effect_frame);
        } else {
            context->OMSetRenderTargets(1, &target, depth.Get());
        }
        if (!arms_only && (flash_light || folder_light)) {
            glow_step([&] { glow_frame->snapshot(context, target); });
        }
    }
    if (muzzle && !studio_input && !own_muzzle && !(vandal_fx && vandal_fx->has_skin_flash()) &&
        muzzle_bone_ >= 0 && static_cast<std::size_t>(muzzle_bone_) < gw.size()) {
        muzzle->draw(context, target, depth.Get(), w, h, input,
                     gun_mount * gw[static_cast<std::size_t>(muzzle_bone_)], muzzle_local_offset_);
    }
    if(!folder_meshes.empty() && !arms_only && !input.hidden){
        context->OMSetRenderTargets(1,&target,depth.Get());
        const D3D11_VIEWPORT fx_view{0,0,float(w),float(h),0,1};
        context->RSSetViewports(1,&fx_view);
        context->RSSetState(raster.Get());
        context->OMSetDepthStencilState(blend_depth.Get(),0);
        for(const auto& mesh:folder_meshes){
            if(static_cast<size_t>(mesh.bone)<gw.size())
                mesh.draw(context,input,folder_inspect,pose.idle,cb.projection,gun_mount*gw[mesh.bone],
                          mesh.additive?additive_blend.Get():blend.Get());
        }
    }
    glow_step([&] {
        if (!effects) {
            bool lit = false;
            context->RSSetState(raster.Get());
            context->IASetInputLayout(layout.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(vs.Get(), nullptr, 0);
            context->PSSetShader(emissive_ps.Get(), nullptr, 0);
            context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetSamplers(0, 2, samplers.data());
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(blend_depth.Get(), 0);
            draw_emissive_meshes([&] {
                ID3D11RenderTargetView* layer = glow_frame->emissive_layer(context, target);
                context->OMSetRenderTargets(1, &layer, depth.Get());
                context->RSSetViewports(1, &viewport);
                lit = true;
            });
            if (lit) context->OMSetRenderTargets(1, &target, depth.Get());
        }
        glow_frame->finish(context, target, glow_look, glow::level_strength(input.glow_level));
    });
    ID3D11ShaderResourceView* null_shadow = nullptr;
    context->PSSetShaderResources(6, 1, &null_shadow);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
}

Viewmodel::Viewmodel(ID3D11Device* device, const std::filesystem::path& pack,
                     const std::filesystem::path& root, std::string_view id)
{
    load_times = {};
    av::render::shader_compile_ms = 0;
    struct Report {
        std::string id;
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        ~Report()
        {
            if (!std::getenv("AIMVAL_LOAD_TIMES")) return;
            const auto total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            const auto& t = load_times;
            const double shaders = av::render::shader_compile_ms;
            av::log(LogLevel::info, "load-times " + id + " total " + std::to_string(total) + " pack " + std::to_string(t.pack) +
                " mips " + std::to_string(t.mips) + " upload " + std::to_string(t.upload) + " shaders " +
                std::to_string(shaders) + " other " + std::to_string(total - t.pack - t.mips - t.upload - shaders));
        }
    } report{std::string(id)};
    bool tried_local = false;
    try {
        impl_ = std::make_unique<Impl>(device, pack, root, id, true, &tried_local);
    } catch (const std::exception& e) {
        if (tried_local) {
            av::log(LogLevel::warning, std::string("Local Blade Storm unavailable; trying stock: ") + e.what());
            impl_ = std::make_unique<Impl>(device, pack, root, id, true, nullptr, false);
        } else {
            const auto* custom = av::custom_skins::find(id);
            if (!custom || (custom->weapon != "melee" && custom->flags.find_first_of("smvrhg")==std::string::npos)) throw;
            av::log(LogLevel::warning, "Retrying " + std::string(id) + " without optional VFX: " + e.what());
            impl_ = std::make_unique<Impl>(device, pack, root, id, false);
        }
    }
    shown_ = impl_.get();
    if (!av::melee::is_imported(id)) return;
    av::melee::Forms forms;
    if (!impl_->other_form.other.empty()) {
        const auto file = pack.parent_path() / (impl_->other_form.other + ".pack");
        try {
            other_ = std::make_unique<Impl>(device, file, root, impl_->other_form.other, true);
            forms = impl_->other_form;
        } catch (const std::exception& e) { // the knife then keeps its first shape
            av::log(LogLevel::warning, "No other shape for " + std::string(id) + ": " + e.what());
        }
    }
    av::melee::imported_forms().set(id, std::move(forms));
}

Viewmodel::~Viewmodel() = default;

void Viewmodel::prepare(const ViewmodelInput& input)
{
    const auto [pack, own] = form(input);
    shown_ = pack;
    if (own) return pack->prepare(input);
    auto mine = input;
    mine.inspect_seconds = -1;
    pack->prepare(mine);
}

std::pair<Viewmodel::Impl*, bool> Viewmodel::form(const ViewmodelInput& input) const
{
    if (!other_) return {impl_.get(), true};
    using av::melee::NaruForm;
    const auto of = [](bool other) { return other ? NaruForm::kunai : NaruForm::katana; };
    const auto& from = input.melee_kunai ? *other_ : *impl_;
    const bool inspecting = input.inspect_seconds >= 0 && from.melee_inspect &&
        av::melee::inspect_running(input.inspect_seconds, from.melee_inspect->duration, input.fire_seconds,
                                   input.reload_seconds, input.equip_seconds, input.ads);
    const auto shown = av::melee::shown_form(of(input.melee_form_now), of(input.melee_kunai), inspecting);
    return {shown == NaruForm::kunai ? other_.get() : impl_.get(), inspecting || input.inspect_seconds < 0};
}

bool Viewmodel::shows_player_arms(std::string_view expected) const noexcept
{
    return shown_->drew_selected_arms && !expected.empty() && expected == shown_->player_arms_name;
}

std::uint64_t Viewmodel::estimated_cache_bytes() const noexcept 
{
    return impl_->cache_bytes + (other_ ? other_->cache_bytes : 0);
}

void Viewmodel::preload_agent(std::string_view player_arms, std::string_view ability_kit)
{
    if (const std::string arms(player_arms); arms != impl_->player_arms_name) {
        impl_->load_player_arms(arms);
        if (other_) other_->load_player_arms(arms);
    }
    if (!ability_kit.empty()) {
        (void)impl_->load_agent_kit(ability_kit);
        if (ability_kit == "hush-kit") { // one kit per die, and the effects in her hands
            (void)impl_->load_agent_kit("hush-q-kit");
            (void)impl_->load_agent_kit("hush-e-kit");
            static constexpr std::string_view effects[]{"hush-hands-flow", "hush-hands-dash", "hush-hands-q",
                                                        "hush-hands-e", "hush-hands-x", "hush-hands-x-fire"};
            if (!impl_->ability_effects) impl_->ability_effects = finisher::Library::of(impl_->device.Get(), impl_->asset_root);
            impl_->ability_effects->load(effects);
        }
    }
}

std::optional<std::array<float, 3>> Viewmodel::muzzle_view_position() const
{
    return shown_->muzzle_view_pos_;
}

std::optional<std::array<float, 3>> Viewmodel::arm_bone_in_gun_space(std::string_view name) const
{
    if (!impl_->prepared_) {
        return std::nullopt;
    }
    const int idx = impl_->arms.index(name);
    if (idx < 0 || static_cast<std::size_t>(idx) >= impl_->prepared_->aw.size()) {
        return std::nullopt;
    }
    const glm::mat4 world = impl_->prepared_->mount *
        impl_->prepared_->aw[static_cast<std::size_t>(idx)];
    const glm::vec3 local = glm::vec3(glm::inverse(impl_->prepared_->gun_mount) * world[3]);
    return std::array<float, 3>{local.x, local.y, local.z};
}

std::optional<Viewmodel::SightInfo> Viewmodel::sight_info() const
{
    if (!impl_->sight) {
        return std::nullopt;
    }
    SightInfo info;
    info.device = sight_device_name(impl_->sight->route.device);
    info.socket = impl_->sight->socket_name;
    info.vertices = impl_->sight->vertices;
    info.open = impl_->sight_open.open;
    info.visible = impl_->sight->route.mesh_visible;
    return info;
}

std::optional<std::array<float, 3>> Viewmodel::ads_reticle_direction() const
{
    return impl_->ads_reticle_dir_;
}

std::optional<std::array<float, 3>> Viewmodel::knife_marker_view_position(unsigned index) const
{
    return index < impl_->knife_view_pos.size() ? impl_->knife_view_pos[index] : std::nullopt;
}

const std::optional<vfx::TracerColor>& Viewmodel::tracer_color() const { return impl_->tracer_color; }

const NaruKamiSnapshot* Viewmodel::naru_fx_snapshot() const
{
    return impl_->naru_fx ? &impl_->naru_fx->last_snapshot() : nullptr;
}

void Viewmodel::prepare(ID3D11RenderTargetView* target, unsigned width, unsigned height)
{
    for (auto* pack : {impl_.get(), other_.get()}) {
        if (!pack) continue;
        pack->resize(width, height, target_samples(target));
        if (pack->effects) pack->effects->prepare(target);
    }
}

void Viewmodel::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                     unsigned width, unsigned height, const ViewmodelInput& input)
{
    impl_->drew_selected_arms = false;
    if (width && height) {
        const auto [pack, own] = form(input);
        if (own) {
            pack->draw(context, target, width, height, input);
        } else {
            auto mine = input;
            mine.inspect_seconds = -1;
            pack->draw(context, target, width, height, mine);
        }
        pack->draw_finisher_overlay(context, target, width, height, input);
    }
}

std::shared_ptr<const skin_state::Program> Viewmodel::skin_state_program() const
{
    return impl_->state_program;
}

unsigned Viewmodel::skin_cracks() const
{
    return impl_->meter_state.cracks();
}

bool Viewmodel::reload_tail(float seconds) const
{
    // Clips fitted to the reload time are over with it.
    if (!impl_->game_lit || impl_->reload_clip_seconds > 0.f) return false;
    const auto runs = [&](const char* name) {
        const auto clip = impl_->clips.find(name);
        return clip != impl_->clips.end() && seconds < clip->second.duration;
    };
    return runs("armsReload") || runs("gunReload");
}

const skin_state::Finisher* Viewmodel::finisher() const
{
    return impl_->finisher ? &*impl_->finisher : nullptr;
}

}
