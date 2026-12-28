#include "flash_fx.hpp"

// flash-fx-v1. Line-for-line port of app/site/next/js/OkAdunfX.js (see flash_fx.hpp):
//   ou (hash), et / Un / No / Vn (curves), Lr (Reyna overrides), xm (spawn list), bm (particle state),
//   km / Mm (mesh frame), Am (build list), Em.render (offscreen RGBA16F target with depth, bloom
//   gm / wm, composite vm + ym), dr (materials) and pm (all fragment bodies), em (Reyna group without
//   bloom, the rest with bloom), Zh (items per agent), Lm.apply (sight test), zm (Reyna nearsight)
//   and ih Ct (Phoenix trail-only ribbon).
// GLSL -> HLSL by hand. Textures use flipY false on the web, so UVs are used as they are.
// three.js rules kept: opaque materials draw first and write depth; sprites and twoSided are double
// sided; other meshes keep the triangles three draws (BackSide, or FrontSide on a mirrored model),
// which on D3D is CullMode BACK.

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"
#include "av/render/shader_cache.hpp"

#include <d3dcompiler.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using json = nlohmann::json;
using V3 = glm::dvec3;
constexpr double PI = std::numbers::pi;
constexpr int ui = 33;        // curve keys
constexpr double wn = .01;    // cm -> m
constexpr double Sm = .4;     // exposure
constexpr double Tm = 1600;   // max offscreen width
constexpr float camera_near = .1f, camera_far = 200.f;

void require(HRESULT hr, const char* what)
{
    if (FAILED(hr)) throw std::runtime_error(std::string("flash fx: ") + what);
}

// ou: integer hash -> [0, 1).
double ou(std::int64_t e, std::int64_t t)
{
    std::uint32_t n = std::uint32_t(std::int32_t(e)) * 374761393u + std::uint32_t(std::int32_t(t)) * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return double(n ^ (n >> 16)) / 4294967296.0;
}

struct Curve {
    int kind{}; // 0 none, 1 c, 2 r, 3 k
    std::vector<double> c, lo, hi;
    std::vector<std::vector<double>> k, kHi;
};

std::vector<double> nums(const json& a)
{
    std::vector<double> v;
    for (const auto& x : a) v.push_back(x.get<double>());
    return v;
}

Curve curve_of(const json& o)
{
    Curve d;
    if (!o.is_object()) return d;
    if (o.contains("c")) {
        d.kind = 1;
        d.c = nums(o.at("c"));
    } else if (o.contains("r")) {
        d.kind = 2;
        d.lo = nums(o.at("r").at(0));
        d.hi = nums(o.at("r").at(1));
    } else if (o.contains("k")) {
        d.kind = 3;
        for (const auto& row : o.at("k")) d.k.push_back(nums(row));
        if (o.contains("kHi"))
            for (const auto& row : o.at("kHi")) d.kHi.push_back(nums(row));
    }
    return d;
}

Curve curve(const json& e, const char* key) { return e.contains(key) ? curve_of(e.at(key)) : Curve{}; }

// The random argument of et: one number, or an array (di picks n[i % length]).
struct Rnd {
    std::array<double, 3> v{};
    int n{1};
};
Rnd one(double x) { return {{x, x, x}, 1}; }
double di(const Rnd& n, std::size_t i) { return n.v[i % std::size_t(n.n)]; }

// et: returns false for a missing curve (JS null).
bool et(const Curve& e, double t, const Rnd& n, std::vector<double>& out)
{
    switch (e.kind) {
    case 1:
        out = e.c;
        return true;
    case 2:
        out.resize(e.lo.size());
        for (std::size_t r = 0; r < e.lo.size(); ++r) out[r] = e.lo[r] + (e.hi[r] - e.lo[r]) * di(n, r);
        return true;
    case 3: {
        const int last = std::min(ui, int(e.k.size())) - 1;
        const double s = std::min(1.0, std::max(0.0, t)) * (ui - 1);
        const int a = std::min(last, int(std::floor(s)));
        const int o = std::min(last, a + 1);
        const double r = s - std::floor(s);
        const auto& A = e.k[std::size_t(a)];
        const auto& B = e.k[std::size_t(o)];
        out.resize(A.size());
        for (std::size_t i = 0; i < A.size(); ++i) out[i] = A[i] + (B[i] - A[i]) * r;
        if (e.kHi.empty()) return true;
        const auto& C = e.kHi[std::size_t(a)];
        const auto& D = e.kHi[std::size_t(o)];
        for (std::size_t i = 0; i < out.size(); ++i) {
            const double c = C[i] + (D[i] - C[i]) * r;
            out[i] = out[i] + (c - out[i]) * di(n, i);
        }
        return true;
    }
    default:
        return false;
    }
}

V3 Un(const Curve& e, double t, const Rnd& n)
{
    std::vector<double> v;
    if (!et(e, t, n, v) || v.empty()) return {1, 1, 1};
    return v.size() >= 3 ? V3{v[0], v[1], v[2]} : V3{v[0], v[0], v[0]};
}
V3 No(const Curve& e, double t, const Rnd& n)
{
    std::vector<double> v;
    if (!et(e, t, n, v) || v.empty()) return {0, 0, 0};
    return v.size() >= 3 ? V3{v[0], v[1], v[2]} : V3{v[0], v[0], v[0]};
}
double Vn(const Curve& e, double t, const Rnd& n, double fallback)
{
    std::vector<double> v;
    if (!et(e, t, n, v) || v.empty()) return fallback;
    return v[0];
}

V3 Yt(V3 e)
{
    double t = glm::length(e);
    if (t == 0) t = 1;
    return e / t;
}
// Wn: rotate e about axis t by n.
V3 Wn(V3 e, V3 t, double n)
{
    const double s = std::cos(n), a = std::sin(n);
    return e * s + glm::cross(t, e) * a + t * (glm::dot(t, e) * (1 - s));
}

struct Emitter {
    int index{};
    std::string mat, mesh, align, subInterp, uvFlip, facing;
    double delay{}, duration{}, spawnRate{}, cameraOffset{}, drag{};
    int loops{};
    bool local{}, cameraFacing{}, faceDir{}, spin{}, decal{};
    std::array<double, 2> subUV{1, 1};
    V3 origin{};
    std::vector<std::pair<double, double>> bursts; // [count, time]
    Curve life, size, sizeScale, sizeLife, color, alpha, colorOver, alphaOver, colorLife, alphaLife;
    Curve rot, rotRate, meshRot, loc, vel, accel, subIndex;
    bool hasColorOver{}, hasAccelC{};
    V3 accelC{};
    struct { bool present{}, surface{}, vel{}; double r{}, velScale{}; } sphere;
    struct { bool present{}; Curve offset, rate; } orbit;
    std::vector<Curve> dyn;
};

struct System {
    double rate{1};
    std::vector<Emitter> emitters;
};

Emitter parse_emitter(const json& e)
{
    Emitter m;
    const auto str = [&](const char* k) {
        return e.contains(k) && e.at(k).is_string() ? e.at(k).get<std::string>() : std::string{};
    };
    const auto num = [&](const char* k, double d) {
        return e.contains(k) && e.at(k).is_number() ? e.at(k).get<double>() : d;
    };
    const auto flag = [&](const char* k) { return e.contains(k) && e.at(k).is_boolean() && e.at(k).get<bool>(); };
    m.index = int(num("index", 0));
    m.mat = str("mat");
    m.mesh = str("mesh");
    m.align = str("align");
    m.subInterp = str("subInterp");
    m.uvFlip = str("uvFlip");
    m.facing = str("facing");
    m.delay = num("delay", 0);
    m.duration = num("duration", 0);
    m.loops = int(num("loops", 0));
    m.spawnRate = num("spawnRate", 0);
    m.cameraOffset = num("cameraOffset", 0);
    m.drag = num("drag", 0);
    m.local = flag("local");
    m.cameraFacing = flag("cameraFacing");
    m.faceDir = flag("faceDir");
    m.spin = flag("spin");
    m.decal = flag("decal");
    if (e.contains("subUV") && e.at("subUV").is_array())
        m.subUV = {e.at("subUV").at(0).get<double>(), e.at("subUV").at(1).get<double>()};
    if (e.contains("origin") && e.at("origin").is_array()) {
        const auto v = nums(e.at("origin"));
        m.origin = {v[0], v[1], v[2]};
    }
    if (e.contains("bursts"))
        for (const auto& b : e.at("bursts")) m.bursts.emplace_back(b.at(0).get<double>(), b.at(1).get<double>());
    m.life = curve(e, "life");
    m.size = curve(e, "size");
    m.sizeScale = curve(e, "sizeScale");
    m.sizeLife = curve(e, "sizeLife");
    m.color = curve(e, "color");
    m.alpha = curve(e, "alpha");
    m.hasColorOver = e.contains("colorOver") && e.at("colorOver").is_object();
    m.colorOver = curve(e, "colorOver");
    m.alphaOver = curve(e, "alphaOver");
    m.colorLife = curve(e, "colorLife");
    m.alphaLife = curve(e, "alphaLife");
    m.rot = curve(e, "rot");
    m.rotRate = curve(e, "rotRate");
    m.meshRot = curve(e, "meshRot");
    m.loc = curve(e, "loc");
    m.vel = curve(e, "vel");
    m.accel = curve(e, "accel");
    m.subIndex = curve(e, "subIndex");
    if (e.contains("accelC") && e.at("accelC").is_array()) {
        const auto v = nums(e.at("accelC"));
        m.hasAccelC = true;
        m.accelC = {v[0], v[1], v[2]};
    }
    if (e.contains("sphere") && e.at("sphere").is_object()) {
        const auto& s = e.at("sphere");
        m.sphere.present = true;
        m.sphere.r = s.value("r", 0.0);
        m.sphere.surface = s.value("surface", false);
        m.sphere.vel = s.value("vel", false);
        m.sphere.velScale = s.value("velScale", 0.0);
    }
    if (e.contains("orbit") && e.at("orbit").is_object()) {
        m.orbit.present = true;
        m.orbit.offset = curve(e.at("orbit"), "offset");
        m.orbit.rate = curve(e.at("orbit"), "rate");
    }
    if (e.contains("dyn") && e.at("dyn").is_array())
        for (const auto& d : e.at("dyn")) m.dyn.push_back(curve_of(d.at(1)));
    return m;
}

// Lr: Reyna overrides by "<sys>:<emitter index>".
struct Override {
    double delay = -1, sizeMul = 0, alphaPow = 0, curveTimeMul = 0, offsetMul = 0;
};
const Override& Lr(const std::string& sys, int index)
{
    static const std::map<std::string, Override> m{
        {"rey.birth:39", {.08, 0, 0, 0, 0}}, {"rey.birth:50", {-1, .6, 1, 0, 0}},
        {"rey.birth:52", {-1, .35, 0, 0, 0}}, {"rey.birth:18", {-1, 0, 0, 3, 0}},
        {"rey.birth:20", {-1, 0, 0, 3, 0}}, {"rey.birth:26", {-1, .7, 0, 0, 0}},
        {"rey.death:2", {-1, .25, 0, 0, 0}}, {"rey.proj:0", {-1, 1.4, 0, 0, 0}},
        {"rey.proj:1", {-1, 1.4, 0, 0, 0}}, {"rey.proj:2", {-1, 1.4, 0, 0, 1.4}},
        {"rey.proj:3", {-1, 1.4, 0, 0, 1.4}}, {"rey.proj:4", {-1, 1.4, 0, 0, 0}},
    };
    static const Override none{};
    const auto it = m.find(sys + ":" + std::to_string(index));
    return it == m.end() ? none : it->second;
}

// dr: materials. fs names index the pixel shaders below.
enum Fs {
    fs_core, fs_targlide, fs_targlideProj, fs_eyeGlobe, fs_eyeTarglide, fs_orbEye, fs_eyeShine, fs_glowSphere,
    fs_radial, fs_swirl, fs_tarRibbon, fs_goo, fs_smoke, fs_suckIn, fs_sprite, fs_tex, fs_ball, fs_leaf, fs_ring,
    fs_decal, fs_hawk, fs_ferro, fs_shaft, fs_dot, fs_radialGlow, fs_rose, fs_tint, fs_phxrim, fs_phxring,
    fs_kyoflat, fs_liquid, fs_count
};
constexpr const char* fs_names[fs_count] = {
    "core", "targlide", "targlideProj", "eyeGlobe", "eyeTarglide", "orbEye", "eyeShine", "glowSphere",
    "radial", "swirl", "tarRibbon", "goo", "smoke", "suckIn", "sprite", "tex", "ball", "leaf", "ring",
    "decal", "hawk", "ferro", "shaft", "dot", "radialGlow", "rose", "tint", "phxrim", "phxring",
    "kyoflat", "liquid"};
struct Mat {
    Fs fs;
    std::array<const char*, 3> tex;
    std::array<float, 4> k, k2, sub;
    bool additive, ray, twoSided, opaque;
};
const std::map<std::string, Mat>& dr()
{
    using T = std::array<const char*, 3>;
    using K = std::array<float, 4>;
    constexpr K z{0, 0, 0, 0};
    // {fs, tex, k, k2, sub, additive, ray, twoSided, opaque}
    static const std::map<std::string, Mat> m{
        {"core", {fs_core, T{"PandemicTearAwaySimple_TFX_Grayscale", "FlowMap_1_TEX", nullptr}, K{1, 0, 0, 0}, z, z, false, false, false, true}},
        {"targlide", {fs_targlide, T{"Wraith_4Xtile_Grayscale", "FlowMap_1_TEX", nullptr}, K{1, .02f, 0, 0}, z, z, false, false, false, false}},
        {"targlideProj", {fs_targlideProj, T{"Wraith_4Xtile_Grayscale", nullptr, "Wraith_4Xtile90_Grayscale"}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"eyeGlobe", {fs_eyeGlobe, T{"PandemicTearAwaySimple_TFX_Grayscale", nullptr, nullptr}, K{.063f, .2f, 0, 0}, z, z, false, false, false, false}},
        {"eyeTarglide", {fs_eyeTarglide, T{"Wraith_4Xtile90_Grayscale", "T_Mask_Gradient_Falloff", nullptr}, K{.5f, 1, .32f, 0}, z, z, false, false, false, false}},
        {"orbEye", {fs_orbEye, T{"GlowA01_DIFF", nullptr, nullptr}, K{2.5f, 1, 0, 0}, z, z, false, false, true, false}},
        {"orbEyeGlow", {fs_orbEye, T{"GlowA01_DIFF", nullptr, nullptr}, K{0, 2.2f, 6, 0}, z, z, false, false, true, false}},
        {"eyeShine", {fs_eyeShine, T{"T_Mask_Light_Soft", nullptr, nullptr}, K{1, 0, 0, 0}, z, z, true, false, false, false}},
        {"glowSphere", {fs_glowSphere, T{}, K{.35f, 1, 0, 0}, z, z, false, false, true, false}},
        {"glowSphereFoe", {fs_glowSphere, T{}, K{.6f, .05f, 0, 0}, z, z, false, false, true, false}},
        {"glowSphereE", {fs_glowSphere, T{}, K{1, 1, 0, 0}, z, z, false, false, true, false}},
        {"radial", {fs_radial, T{"Env_TilingDissolve_1", "T_Mask_Ramp_TopDown_Clamped", nullptr}, K{.5f, 1, 0, 0}, z, z, false, false, true, false}},
        {"swirl", {fs_swirl, T{"Wraith_Strand_falloff_Grayscale", "Wraith_Dissolve_Strip_Grayscale", "vampire_alphaGradientB"}, K{1, 4, .55f, 0}, z, z, false, false, true, false}},
        {"tarRibbon", {fs_tarRibbon, T{"GradientDouble_TEX", "T_Wraith_Ribbon_Tile", "ThorneEnergyScroll_B"}, K{.04f, 4, 12, 0}, K{.0093f, 0, .0208f, 0}, K{0, .0425f, 0, .016f}, false, false, true, false}},
        {"tarRibbonFoe", {fs_tarRibbon, T{"GradientDouble_TEX", "T_Wraith_Ribbon_Tile", "ThorneEnergyScroll_B"}, K{2, 1, 8, 4}, K{.0045f, 0, .01f, 0}, K{.7f, .06f, 0, .0107f}, false, false, true, false}},
        {"goo", {fs_goo, T{"Wraith_4Xtile90_Grayscale", "Wraith_Body_mask", "GradientDouble_TEX"}, K{1.5f, .8f, 0, 0}, z, z, false, false, true, false}},
        {"smokeRing", {fs_smoke, T{"SmokeRadial_4x2_TFX", nullptr, nullptr}, K{.0833f, 0, .0651f, .65f}, K{1, 0, .7222f, 2.5f}, z, false, false, false, false}},
        {"smokePoof", {fs_smoke, T{"SmokeRadial_4x2_TFX", nullptr, nullptr}, K{.0833f, 0, .036f, 0}, K{1, 0, .133f, 0}, z, false, false, false, false}},
        {"suckIn", {fs_suckIn, T{"Radianite_Electrity_4x3", nullptr, nullptr}, K{1, 0, 0, 0}, z, z, false, false, false, false}},
        {"spriteCircle", {fs_sprite, T{"T_Mask_Circle", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"spriteGlowGrad", {fs_sprite, T{"T_Mask_Circle_Gradient", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"spriteFlare", {fs_sprite, T{"Vampire_Orb_Flare", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"spriteSoft", {fs_sprite, T{"T_Mask_Light_Soft", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"spriteFlareWide", {fs_sprite, T{"T_Flare_Wide_01", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"spark", {fs_sprite, T{"Pandemic_Ember_Grayscale", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"brcHot", {fs_tex, T{"GodRay5A_TFX", nullptr, nullptr}, K{1.6f, 1, 0, 1}, z, z, true, false, false, false}},
        {"brcRay", {fs_tex, T{"GodRayLayered_TFX", nullptr, nullptr}, K{1, 8, 0, 1}, z, z, true, true, true, false}},
        {"brcGlowAdd", {fs_tex, T{"GlowA01_DIFF", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"brcCracks", {fs_decal, T{"CrackTile_Inverse_Grayscale", nullptr, nullptr}, K{1, 3, 0, 0}, K{1, .1f, 0, 0}, z, false, false, false, false}},
        {"brcFlashRay", {fs_tex, T{"GodRayLayered_TFX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"brcSmallFlare", {fs_tex, T{"T_Flare_Wide_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"brcBallAdd", {fs_ball, T{}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"skyLeaf", {fs_leaf, T{"Leaves24x4", nullptr, nullptr}, K{.12f, 1.6f, 0, 0}, K{2, .229f, .249f, 0}, z, false, false, true, false}},
        {"skyBallAdd", {fs_ball, T{}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"skyBallTrans", {fs_ball, T{}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"skyRing", {fs_ring, T{"Leaves24x4", nullptr, nullptr}, K{0, 1, 0, 0}, z, z, false, false, true, false}},
        {"skyRay", {fs_tex, T{"GodRayLayered_TFX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"skyGlow", {fs_tex, T{"T_Mask_Circle_01", nullptr, nullptr}, K{1.5f, 1, 1, 0}, z, z, false, false, false, false}},
        {"skyShine", {fs_tex, T{"T_Flare_Wide_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"skyStar", {fs_tex, T{"Star_Sparkle_Anim", nullptr, nullptr}, K{1, 1, 1, 1}, K{3, 3, 0, 0}, z, true, false, false, false}},
        {"skySpark", {fs_tex, T{"Sparkles", nullptr, nullptr}, K{1, 1, 0, 1}, K{2, 2, 0, 0}, z, true, false, false, false}},
        {"skyHawk", {fs_hawk, T{"TP_Hawk_S0_DF", "Wraith_4Xtile_Grayscale", nullptr}, K{.4f, .4f, 1, 0}, z, z, false, false, true, true}},
        {"yruGlowAdd", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"yruGlowTrans", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"phxTrail", {fs_tint, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, K{7, .25f, .2f, 0}, z, true, false, false, false}},
        {"phxRay", {fs_tex, T{"FlashLocation_TEX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"phxFlashRay", {fs_tex, T{"LightShaft_TEX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"phxTele", {fs_phxring, T{}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"phxBall", {fs_tex, T{"GlowA01_DIFF", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"phxRim", {fs_phxrim, T{"Phoenix_FirePan_TFX", nullptr, nullptr}, K{2.186f, 2.5f, 1, 1}, K{30, 1.8f, .6f, 0}, z, true, false, false, false}},
        {"phxRimSimple", {fs_phxrim, T{}, K{1.5f, 1, 0, 1}, K{1, 1, 1, 0}, z, true, false, false, false}},
        {"phxSolar", {fs_tex, T{"T_Mask_Ramp_Bar_Horizontal_Wiggly_Center", nullptr, nullptr}, K{1, 2, 0, 1}, z, z, true, false, false, false}},
        {"kyoGlowTrans", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 0}, z, z, false, false, false, false}},
        {"kyoGlowAdd", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"kyoFlat", {fs_kyoflat, T{}, K{0, 1, 0, 1}, K{1, .89f, .52f, 0}, z, true, false, false, false}},
        {"kyoRibbon", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"kyoSphere", {fs_phxrim, T{}, K{2, 1, 0, 1}, K{1, 1, 1, 0}, z, true, false, false, false}},
        {"kyoNanogel", {fs_tint, T{"tex_uvGrenade_01", nullptr, nullptr}, K{1, 1, 2, 0}, K{.35f, .6f, 1, 0}, z, false, false, false, false}},
        {"kyoFlare", {fs_tex, T{"T_Flare_Starburst_03", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"kyoElec", {fs_tex, T{"Elec_7x6_Dissolve_Tex_Grayscale", nullptr, nullptr}, K{1, 1, 0, 1}, K{7, 6, 0, 0}, z, true, false, false, false}},
        {"kyoSplash", {fs_tex, T{"tex_liquid_sheet_11", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"kyoRay", {fs_tex, T{"LightShaft_TEX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"yruTrail", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, .8f, 0, 1}, z, z, true, false, false, false}},
        {"yruDecal", {fs_decal, T{"tex_X_crackEquip", nullptr, nullptr}, K{1, 1, 1, 0}, K{.6f, .02f, .03f, 0}, z, false, false, false, false}},
        {"yruFerro", {fs_ferro, T{}, K{3, 1, 0, 0}, z, z, false, false, false, true}},
        {"yruShaft", {fs_shaft, T{"LightShaft_TEX", nullptr, nullptr}, K{0, 1, 0, 0}, z, z, true, false, true, false}},
        {"yruDot", {fs_dot, T{"tex_glow_01", nullptr, nullptr}, K{0, 2, 0, 0}, z, z, true, false, false, false}},
        {"yruRay", {fs_tex, T{"LightShaft_TEX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"yruFlash", {fs_tex, T{"FlashLocation_TEX", nullptr, nullptr}, K{1.3f, 1, 0, 1}, z, z, true, false, false, false}},
        {"yruShard", {fs_tex, T{"CrystalShards_TEX", nullptr, nullptr}, K{1, 1, 2, 0}, K{4, 1, 0, 0}, z, false, false, false, false}},
        {"yruLiquid", {fs_liquid, T{"tex_liquid_sheet_03", nullptr, nullptr}, K{0, 1, 0, 0}, z, z, false, false, false, false}},
        {"vysRay", {fs_tex, T{"LightShaft_TEX", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, true, false}},
        {"vysShock", {fs_radialGlow, T{}, K{0, 1, 0, 0}, z, z, false, false, true, false}},
        {"vysSpark", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, true, false, false}},
        {"vysDrop", {fs_tex, T{"tex_glow_01", nullptr, nullptr}, K{1, 1, 0, 1}, z, z, true, false, false, false}},
        {"vysRose", {fs_rose, T{"AB_Nox_S0_Flower_DF", nullptr, nullptr}, K{0, .35f, .12f, 0}, z, z, false, false, true, true}},
    };
    return m;
}
const Mat* find_mat(const std::string& name)
{
    const auto it = dr().find(name);
    return it == dr().end() ? nullptr : &it->second;
}
// nm: textures with repeat wrap; nu: jpg files.
bool repeat_texture(const std::string& n)
{
    static const std::set<std::string> nm{"PandemicTearAwaySimple_TFX_Grayscale", "FlowMap_1_TEX", "Wraith_4Xtile_Grayscale",
                                          "Wraith_4Xtile90_Grayscale", "Env_TilingDissolve_1",
                                          "Wraith_Dissolve_Strip_Grayscale", "T_Wraith_Ribbon_Tile",
                                          "CrackTile_Inverse_Grayscale"};
    return nm.count(n) > 0;
}
bool jpg_texture(const std::string& n) { return n == "TP_Hawk_S0_DF" || n == "AB_Nox_S0_Flower_DF"; }

constexpr char particle_hlsl[] = R"(
cbuffer Frame : register(b0) { float4x4 uView; float4x4 uProj; float4 uCam; float4 uTime; };
cbuffer Draw : register(b1) {
  float4x4 uModel; float4 uWarp; float4 uCenter; float4 uAx; float4 uAy; float4 uPivFlip;
  float4 uCol; float4 uDyn; float4 uSub; float4 uK; float4 uK2; float4 uClip; float4 uRelV;
};
Texture2D T0 : register(t0); Texture2D T1 : register(t1); Texture2D T2 : register(t2);
SamplerState S0 : register(s0); SamplerState S1 : register(s1); SamplerState S2 : register(s2);
#define uT uTime.x
#define uRel uRelV.x
#define tex0(uv) T0.Sample(S0, uv)
#define tex1(uv) T1.Sample(S1, uv)
#define tex2(uv) T2.Sample(S2, uv)
struct VOut { float4 pos : SV_Position; float2 vUV : TEXCOORD0; float3 vN : TEXCOORD1; float3 vV : TEXCOORD2;
              float3 vL : TEXCOORD3; float3 vW : TEXCOORD4; };
// cm
VOut vs_mesh(float3 position : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD0) {
  float3 p = position; float3 n = normal;
  if (uWarp.x != 0.0) {
    float k = smoothstep(uWarp.z, uWarp.w, abs(p.y)) * sign(p.y) * uWarp.x;
    float c = cos(k); float s = sin(k);
    p = float3(p.x, p.y * c - p.z * s, p.y * s + p.z * c);
    n = float3(n.x, n.y * c - n.z * s, n.y * s + n.z * c);
  }
  float4 w = mul(uModel, float4(p, 1.0));
  VOut o;
  o.vN = normalize(mul((float3x3)uModel, n));
  o.vV = uCam.xyz - w.xyz; o.vW = w.xyz;
  o.vUV = uv; o.vL = position;
  o.pos = mul(uProj, mul(uView, w));
  return o;
}
// um
VOut vs_sprite(float3 position : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD0) {
  float2 c = position.xy * 0.5 + 0.5;
  float3 w = uCenter.xyz + uAx.xyz * (c.x - uPivFlip.x) + uAy.xyz * (c.y - uPivFlip.y);
  VOut o;
  o.vUV = float2(c.x, 1.0 - c.y);
  if (uPivFlip.z < 0.0) o.vUV.x = 1.0 - o.vUV.x;
  if (uPivFlip.w < 0.0) o.vUV.y = 1.0 - o.vUV.y;
  o.vV = uCam.xyz - w; o.vN = normalize(o.vV); o.vL = float3(position.xy, 0.0); o.vW = w;
  o.pos = mul(uProj, mul(uView, float4(w, 1.0)));
  return o;
}
// dm
static VOut I;
float sat(float x) { return saturate(x); }
float ndv() { return sat(dot(normalize(I.vN), normalize(I.vV))); }
float fres(float p) { return pow(1.0 - ndv(), p); }
float4 emit(float3 e, float a) { a = sat(a); return float4(e * a, a); }
float gmod(float a, float b) { return a - b * floor(a / b); }
float2 flipuv(float2 uv, float f, float cols, float rows) {
  float c = gmod(f, cols); float r = floor(f / cols);
  return (float2(c, r) + clamp(uv, 0.002, 0.998)) / float2(cols, rows);
}
// fm
void clipw() {
  if (uClip.x != 0.0 || uClip.y != 0.0 || uClip.z != 0.0) { if (dot(uClip.xyz, I.vW) + uClip.w < 0.0) discard; }
}
#define BEGIN(name) float4 ps_##name(VOut i) : SV_Target { I = i; float2 vUV = i.vUV; float3 vN = i.vN; float3 vL = i.vL; clipw();
#define END }

BEGIN(core)
  float2 fl = (tex1(vUV * float2(2.0, 6.0) + float2(0.0, uT)).rg * 2.0 - 1.0) * 0.05;
  float a = sat(tex0(vUV + float2(0.0, -uT) + fl).r * 100.0);
  float3 base = lerp(float3(0.0101, 0.0, 0.0208), float3(0.0677, 0.0, 0.0263), a);
  float3 e = base + float3(0.75, 0.0, 0.082) * fres(7.0) * uK.x;
  return float4(e * uCol.rgb, 1.0);
END
BEGIN(targlide)
  float2 fl = (tex1(vUV * float2(2.0, 1.0) + uT * float2(1.0, 0.2)).rg * 2.0 - 1.0) * float2(0.0, 0.02);
  float w = tex0(vUV + float2(-0.8 * uT, 0.0) + fl).r;
  float A = sat(pow(w, 10.0) * 1.3);
  float C = sat(pow(w, 2.0) * 10.0);
  float3 col = lerp(float3(0.0026, 0.0, 0.0052), float3(0.0153, 0.0, 0.0312), C);
  col += float3(1.0, 0.2825, 0.884) * fres(3.0) * uK.y;
  return emit(col * uCol.rgb, (A * uK.x + fres(1.0) * 0.05) * uCol.a);
END
BEGIN(targlideProj)
  float w = tex0(vUV + float2(-0.8 * uT, 0.0)).r;
  float c = tex2(vUV * float2(2.0, 0.5) + float2(0.0, uT)).r;
  float A = sat(pow(w, 10.0) * 1.3);
  float C = sat(pow(c, 3.0) * 2.0);
  float3 col = lerp(float3(0.0047, 0.0, 0.0104), float3(0.0365, 0.0, 0.0348), C);
  return emit(col * uCol.rgb, (A * uK.x + fres(1.0) * 2.0 * uK.y) * uCol.a);
END
BEGIN(eyeGlobe)
  float c = ndv();
  float r = sqrt(max(0.0, 1.0 - c * c));
  float tileU = max(uDyn.x, 0.0);
  float2 uv = float2(vUV.x * (1.0 + floor(tileU + 0.5)), vUV.y * 0.6 - uT);
  float tx = sat(tex0(uv).r * 40.0);
  float streak = tx * (1.0 - smoothstep(0.55, 0.95, r));
  float k = lerp(uK.x, uK.y, streak) * (1.0 - 0.7 * smoothstep(0.8, 1.0, r));
  k += sat(pow(1.0 - c, 10.0) * 2.0) * uK.z;
  float3 col = lerp(float3(0.0048, 0.0, 0.0156), float3(20.0, 0.5, 1.0), sat(k));
  return emit(col * uCol.rgb, (1.0 - smoothstep(0.9, 1.0, r)) * uCol.a);
END
BEGIN(eyeTarglide)
  float2 uv = float2(vUV.x + uT * uK.z, vUV.y - uT);
  float w = tex0(uv).r;
  float A = sat(pow(w, 2.5327) * 1.2365);
  float B = sat(tex1(float2(0.5, 1.0 - vUV.y)).r * 50.0);
  float C = sat(pow(w, 2.9373) * 6.1386);
  float3 col = lerp(float3(0.0047, 0.0, 0.0104), float3(0.0677, 0.0, 0.0275), C) * uK.y;
  return emit(col * uCol.rgb, A * B * uK.x * uCol.a);
END
BEGIN(orbEye)
  float w = max(uDyn.x * uK.y, 0.05);
  float2 uv = float2((vUV.x - 0.5) / w + 0.5, (vUV.y - 0.5) / 0.8 + 0.5);
  float g = tex0(uv).r;
  float f = uK.x > 0.0 ? pow(ndv(), uK.x) : 1.0;
  float3 e = uCol.rgb * g * f + float3(0.1, 3.0, 2.0) * uK.z * g * g * g;
  return emit(e, g * uCol.a);
END
BEGIN(eyeShine)
  float g = tex0(vUV * 3.0 + float2(-0.8, -0.4)).r;
  return float4(uCol.rgb * g * uK.x, 0.0);
END
BEGIN(glowSphere)
  float2 d = (vUV - 0.5) / 0.5;
  float th = sqrt(max(0.0, 1.0 - dot(d, d)));
  return emit(uCol.rgb * uK.y, th * uK.x * uCol.a);
END
BEGIN(radial)
  float ramp = tex1(float2(0.5, vUV.y)).r;
  float c = tex0(vUV * float2(2.0, 1.0) + uT * float2(0.1, -1.5)).r;
  float a = smoothstep(uK.x, uK.x + 0.12, c) * ramp;
  float3 col = lerp(float3(0.0093, 0.0005, 0.0104), float3(0.0053, 0.0, 0.02), c);
  return emit(col * uCol.rgb, a * uCol.a * uK.y);
END
BEGIN(swirl)
  float sc = uDyn.x;
  float front = max(0.0, -0.153 - 1.05 * sc);
  float d = vUV.x - front;
  float strand = tex0(float2(sat(d / uK.z), vUV.y)).r * step(0.0, d);
  float diss = tex1(vUV * float2(0.5, 1.0) + float2(-0.3 * uT, 0.0)).r;
  float heat = tex2(float2(0.5, sat(d * uK.y))).r;
  float a = sat((diss * 1.109 + strand - 1.0) / (1.0 - 0.895));
  float3 col = lerp(float3(0.08, 0.0078, 0.078), float3(30.0, 1.3358, 2.0), pow(heat, 20.0));
  return emit(col * uCol.rgb, a * uCol.a * uK.x);
END
BEGIN(tarRibbon)
  float band = sat(pow(tex0(float2(0.5, vUV.y)).r, 2.0 + uK.w) * 4.0);
  float rib = tex1(float2(vUV.x + 0.2 * uT + uDyn.x, vUV.y)).r;
  float en = sat(pow(tex2(vUV).a, 1.1) * uK.y + uSub.x);
  float3 col = lerp(uK2.rgb, float3(uSub.y, uSub.z, uSub.w), en) * uK.z;
  float fade = uSub.x < 0.5 && uK.w < 0.5 ? 1.0 - smoothstep(0.55, 0.75, uRel) : 1.0;
  return emit(col * uCol.rgb, band * rib * uCol.a * uK.x * fade);
END
BEGIN(goo)
  float band = tex2(float2(0.5, sat(vUV.y * uK.x + uDyn.x))).r;
  float body = tex1(float2(0.5, sat(vUV.y))).r;
  float cells = sat(pow(tex0(vUV * float2(3.0, 1.0)).r, 2.0) * 1.444);
  float a = sat((band * body - (1.0 - cells) * uK.y) / 0.171428);
  return emit(uCol.rgb * 0.0, a * uCol.a);
END
BEGIN(smoke)
  float sa = tex0(flipuv(vUV, uSub.x, 4.0, 2.0)).r;
  float sb = tex0(flipuv(vUV, uSub.y, 4.0, 2.0)).r;
  float s = lerp(sa, sb, uSub.z);
  float3 col = lerp(uK.rgb, uK2.rgb, s) * max(uK2.w, 1.0);
  return emit(col * uCol.rgb, s * uCol.a * (uK.w > 0.0 ? uK.w : 1.0));
END
BEGIN(suckIn)
  float2 t = tex0(flipuv(vUV, uSub.x, 4.0, 3.0)).ra;
  return emit(uCol.rgb * t.x, t.y * smoothstep(0.45, 0.65, uCol.a));
END
BEGIN(sprite)
  float g = tex0(vUV).r;
  return emit(uCol.rgb * uK.y * lerp(1.0, g, uK.z), g * uCol.a);
END
BEGIN(tex)
  bool fb = uK2.x > 1.0 || uK2.y > 1.0;
  float4 t = tex0(fb ? flipuv(vUV, uSub.x, max(uK2.x, 1.0), max(uK2.y, 1.0)) : vUV);
  float4 t2 = tex0(flipuv(vUV, uSub.y, max(uK2.x, 1.0), max(uK2.y, 1.0)));
  if (fb && uSub.z > 0.0) t = lerp(t, t2, uSub.z);
  float m = uK.z < 0.5 ? t.r : uK.z < 1.5 ? t.a : dot(t.rgb, float3(0.3333, 0.3333, 0.3333));
  float g = pow(max(m, 0.0), max(uK.x, 0.01));
  float3 e = uCol.rgb * g * uK.y;
  if (uK.w > 0.5) return float4(e * max(uCol.a, 0.0), 0.0);
  return emit(e, g * uCol.a);
END
BEGIN(ball)
  float2 d = (vUV - 0.5) / 0.5;
  float th = sqrt(max(0.0, 1.0 - dot(d, d)));
  float k = th * max(uDyn.x, 0.0) * uK.y;
  if (uK.w > 0.5) return float4(uCol.rgb * max(uCol.a, 0.0) * k, 0.0);
  return emit(uCol.rgb * uK.x, k * uCol.a);
END
BEGIN(leaf)
  float4 t = tex0(flipuv(vUV, uSub.x, 2.0, 2.0));
  if (t.a < 0.3333) discard;
  float3 e = uCol.rgb * (0.35 + 0.65 * t.r) * uK.y + uK2.rgb * pow(1.0 - t.r, 3.0) * uK.x;
  return emit(e, sat(uCol.a));
END
BEGIN(ring)
  float2 p = vL.yz / 100.0;
  float r = length(p);
  float a = atan2(p.y, p.x) / 6.2831853 + 0.5 + uDyn.x * 0.15;
  float n = 9.0;
  float sec = floor(a * n);
  float2 luv = float2(frac(a * n), 1.0 - (r - 0.45) / 0.55);
  if (luv.y < 0.0 || luv.y > 1.0) discard;
  float4 t = tex0(flipuv(luv, gmod(sec, 4.0), 2.0, 2.0));
  if (t.a < 0.3333) discard;
  return emit(uCol.rgb * (0.4 + 0.6 * t.r) * uK.y, uCol.a);
END
BEGIN(decal)
  float2 d = (vUV - 0.5) * 2.0;
  float circ = 1.0 - smoothstep(0.55, 1.0, length(d));
  float4 t = tex0(vUV);
  float m = (uK.z < 0.5 ? t.r : t.a) * circ;
  return emit(uK2.rgb * uCol.rgb * m * uK.y, m * uCol.a * uK.x);
END
BEGIN(hawk)
  float3 alb = tex0(vUV).rgb;
  float lum = dot(alb, float3(0.3, 0.59, 0.11));
  float3 base = lerp(alb, float3(lum, lum, lum) * float3(2.0, 0.4, 0.4), uK.x);
  float lit = 0.55 + 0.45 * max(dot(normalize(vN), normalize(float3(0.3, 1.0, 0.2))), 0.0);
  float3 e = base * lit * uK.y + float3(2.0, 0.3, 0.3) * fres(2.5) * uK.z;
  float dn = tex1(vUV * 3.0).r;
  if (dn > uDyn.x) discard;
  return float4(e, 1.0);
END
BEGIN(ferro)
  float3 e = uCol.rgb * fres(uK.x) * uK.y + float3(0.004, 0.003, 0.002);
  return float4(e, 1.0);
END
BEGIN(shaft)
  float t = tex0(float2(vUV.x, 1.0 - vUV.y)).r;
  return float4(uCol.rgb * max(uCol.a, 0.0) * t * uK.y, 0.0);
END
BEGIN(dot)
  float g = tex0(vUV).r;
  float pulse = uDyn.x > 0.0 ? 0.6 + 0.4 * sin(uT * uDyn.x * 6.2831853) : 1.0;
  return float4(uCol.rgb * max(uCol.a, 0.0) * g * pulse * uK.y, 0.0);
END
BEGIN(radialGlow)
  float2 d = (vUV - 0.5) * 2.0;
  float r = length(d);
  float g = pow(sat(1.0 - r), 3.0) * smoothstep(0.0, 0.1, r + 0.1);
  return emit(uCol.rgb * uK.y * g, g * uCol.a * sat(1.0 - uDyn.x));
END
BEGIN(rose)
  float3 alb = tex0(vUV).rgb;
  float lit = 0.5 + 0.5 * max(dot(normalize(vN), normalize(float3(0.3, 1.0, 0.4))), 0.0);
  float3 e = alb * lit * uK.y * (1.0 + uDyn.x * 1.5) + float3(15.0, 1.035, 0.3) * fres(3.0) * uK.z * (0.4 + uDyn.x);
  return float4(e, 1.0);
END
BEGIN(tint)
  float4 t = tex0(vUV);
  float m = uK.z < 0.5 ? t.r : uK.z < 1.5 ? t.a : dot(t.rgb, float3(0.3333, 0.3333, 0.3333));
  float g = pow(max(m, 0.0), max(uK.x, 0.01));
  float3 e = uCol.rgb * uK2.rgb * g * uK.y;
  if (uK.w > 0.5) return float4(e * max(uCol.a, 0.0), 0.0);
  return emit(e, g * uCol.a);
END
BEGIN(phxrim)
  float s = tex0(vUV + float2(0.0, -4.5 * uT)).r;
  float t = uK.z > 0.5 ? pow(max(s, 0.0), 0.7) : 1.0;
  float3 e = uCol.rgb * uK2.rgb * t * fres(max(uK.x, 0.01)) * uK.y;
  return float4(e * max(uCol.a, 0.0), 0.0);
END
BEGIN(phxring)
  float r = length((vUV - 0.5) / 0.5);
  float a = smoothstep(0.7, 0.85, r) * (1.0 - smoothstep(0.9, 1.0, r));
  return float4(uCol.rgb * max(uCol.a, 0.0) * a * uK.y, 0.0);
END
BEGIN(kyoflat)
  return float4(uCol.rgb * uK2.rgb * uK.y * max(uCol.a, 0.0), 0.0);
END
BEGIN(liquid)
  float4 t = tex0(flipuv(vUV, floor(sat(uDyn.y) * 15.99), 4.0, 4.0));
  float3 col = uCol.rgb * sat(uDyn.x) * uK.y;
  return emit(col * t.r, t.a * sat(uCol.a));
END
)";

constexpr char post_hlsl[] = R"(
cbuffer Post : register(b2) { float4 uTexelDir; float4 uExpBloom; float4 uHole; float4 uFogA; float4 uEdge; };
Texture2D uSrc : register(t0); Texture2D uB1 : register(t1); Texture2D uB2 : register(t2);
SamplerState L : register(s0);
struct QOut { float4 pos : SV_Position; float2 vUV : TEXCOORD0; };
// mm
QOut vs_quad(uint id : SV_VertexID) {
  QOut o; float2 uv = float2((id << 1) & 2, id & 2);
  o.vUV = uv; o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
  return o;
}
// gm
float4 ps_down(QOut i) : SV_Target {
  float2 t = uTexelDir.xy;
  float3 c = uSrc.Sample(L, i.vUV + t * float2(-0.5, -0.5)).rgb + uSrc.Sample(L, i.vUV + t * float2(0.5, -0.5)).rgb
           + uSrc.Sample(L, i.vUV + t * float2(-0.5, 0.5)).rgb + uSrc.Sample(L, i.vUV + t * float2(0.5, 0.5)).rgb;
  return float4(c * 0.25, 1.0);
}
// wm
float4 ps_blur(QOut i) : SV_Target {
  const float w[7] = { 0.1585, 0.1465, 0.1157, 0.0781, 0.0450, 0.0221, 0.0093 };
  float2 d = uTexelDir.xy;
  float3 c = uSrc.Sample(L, i.vUV).rgb * w[0];
  [unroll] for (int k = 1; k < 7; k++) {
    c += uSrc.Sample(L, i.vUV + d * float(k)).rgb * w[k];
    c += uSrc.Sample(L, i.vUV - d * float(k)).rgb * w[k];
  }
  return float4(c, 1.0);
}
// vm
float aces1(float x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float l2s1(float c) { c = clamp(c, 0.0, 1.0); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float4 ps_darken(QOut i) : SV_Target {
  float a = clamp(uSrc.Sample(L, i.vUV).a, 0.0, 1.0);
  float t = a > 0.0 ? l2s1(aces1((1.0 - a) * 0.37970929)) / 0.75 : 1.0;
  return float4(0.0, 0.0, 0.0, 1.0 - clamp(t, 0.0, 1.0));
}
// ym
float3 l2s(float3 c) { c = clamp(c, 0.0, 1.0); return lerp(c * 12.92, 1.055 * pow(c, 1.0 / 2.4) - 0.055, step(0.0031308, c)); }
float3 aces(float3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float4 ps_add(QOut i) : SV_Target {
  float3 sum = uSrc.Sample(L, i.vUV).rgb;
  if (uExpBloom.y > 0.0) sum += (uB1.Sample(L, i.vUV).rgb * 0.6 + uB2.Sample(L, i.vUV).rgb * 0.4) * uExpBloom.y;
  return float4(l2s(aces(sum * uExpBloom.x)), 1.0);
}
// Rm (Reyna nearsight). uExpBloom.z amount, .w aspect; uHole xy hole (GL uv), z radius, w has hole.
float4 ps_near(QOut i) : SV_Target {
  float2 vUV = float2(i.vUV.x, 1.0 - i.vUV.y);
  float uAspect = uExpBloom.w;
  float2 d = (vUV - 0.5) * float2(uAspect, 1.0);
  float r = length(d);
  float r1 = 0.5 * sqrt(uAspect * uAspect + 1.0);
  float v = clamp((r - 0.42) / max(r1 - 0.42, 1e-3), 0.0, 1.0);
  float va = v < 0.55 ? 0.45 * v / 0.55 : lerp(0.45, 0.9, (v - 0.55) / 0.45);
  float3 col = lerp(uFogA.rgb, uEdge.rgb, va);
  float a = clamp(uExpBloom.z, 0.0, 1.0);
  if (uHole.w > 0.5) {
    float hr = length((vUV - uHole.xy) * float2(uAspect, 1.0));
    a *= smoothstep(uHole.z * 0.75, uHole.z * 1.15, hr);
  }
  return float4(col, a);
}
)";

// ih Ct: MeshBasicMaterial with vertex colors, sRGB output, additive blending.
constexpr char trail_hlsl[] = R"(
cbuffer Trail : register(b0) { float4x4 uViewProj; };
struct TOut { float4 pos : SV_Position; float4 col : COLOR0; };
TOut vs_trail(float3 p : POSITION, float4 c : COLOR0) {
  TOut o; o.pos = mul(uViewProj, float4(p, 1.0)); o.col = c; return o;
}
float4 ps_trail(TOut i) : SV_Target {
  float3 c = i.col.rgb;
  float3 s = lerp(pow(max(c, 0.0), 0.41666) * 1.055 - 0.055, c * 12.92, float3(c <= 0.0031308));
  return float4(s, i.col.a);
}
)";

ComPtr<ID3DBlob> compile(const char* source, std::size_t size, const char* entry, const char* target,
                        auto&& create, const char*& what)
{
    ComPtr<ID3DBlob> code, errors;
    HRESULT creation{};
    // The particle family has 33 compile variants, so its aggregate startup cost matters.
    const HRESULT hr = av::render::shader_cache::compile_checked({{source, size}, "flash fx", entry, target,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3}, &code, &errors, source == particle_hlsl,
                                  create, creation);
    if (FAILED(hr)) {
        std::string message = std::string("flash fx shader ") + entry;
        if (errors) message += std::string(": ") + static_cast<const char*>(errors->GetBufferPointer());
        throw std::runtime_error(message);
    }
    require(creation, what);
    return code;
}

struct FrameCB {
    glm::mat4 view, proj;
    glm::vec4 cam, time;
};
struct DrawCB {
    glm::mat4 model;
    glm::vec4 warp, center, ax, ay, pivflip, col, dyn, sub, k, k2, clip, rel;
};
struct PostCB {
    glm::vec4 texel_dir, exp_bloom, hole, fog, edge;
};
struct MeshVertex {
    float p[3], n[3], u[2];
};
struct TrailVertex {
    float p[3], c[4];
};
constexpr int trail_samples = 20; // Rt.trailSamples

ComPtr<ID3D11Buffer> buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* data, bool dynamic)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = (bytes + 15) & ~15u;
    desc.BindFlags = bind;
    desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    std::vector<std::uint8_t> padded;
    D3D11_SUBRESOURCE_DATA init{};
    if (data) {
        padded.assign(desc.ByteWidth, 0);
        std::memcpy(padded.data(), data, bytes);
        init.pSysMem = padded.data();
    }
    ComPtr<ID3D11Buffer> out;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &out), "buffer");
    return out;
}

void upload(ID3D11DeviceContext* context, ID3D11Buffer* b, const void* data, std::size_t bytes)
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, data, bytes);
    context->Unmap(b, 0);
}

std::string read_text(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::vector<std::filesystem::path> viewmodel_dirs(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> dirs;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.push_back(std::filesystem::path(upstream) / "app" / "site" / "aim-viewmodel");
        dirs.push_back(std::filesystem::path(upstream) / "site" / "aim-viewmodel");
        dirs.push_back(std::filesystem::path(upstream) / "base" / "aim-viewmodel");
    }
    if (const auto* assets = _wgetenv(L"AIMVAL_ASSETS"); assets && *assets)
        dirs.push_back(std::filesystem::path(assets) / "aim-viewmodel");
    dirs.push_back(root / ".." / "original" / "app" / "site" / "aim-viewmodel");
    dirs.push_back(root / ".." / "original" / "base" / "aim-viewmodel");
    return dirs;
}

std::filesystem::path find_file(const std::vector<std::filesystem::path>& dirs, const std::string& name)
{
    for (const auto& d : dirs) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(d / name, ec)) return d / name;
    }
    return {};
}

using Path = std::function<V3(double)>;

// One Zh item.
struct Item {
    std::string sys;
    double t{};
    V3 pos{}, dir{};
    Path trail;
    int order{};
    int seed{};
    std::optional<V3> up;
    std::optional<std::array<double, 4>> dyn;
    double alpha{-1};
    double scale{1};
    std::array<double, 4> warp{}, clip{};
    std::optional<std::pair<V3, V3>> surface; // n, p
};

struct Spawn {
    int id{};
    double age{}, rel{}, life{};
};

// xm
std::vector<Spawn> xm(const Emitter& e, double t, const std::string& sys)
{
    std::vector<Spawn> s;
    const auto& a = Lr(sys, e.index);
    const double o = t - (a.delay >= 0 ? a.delay : e.delay);
    if (o < 0) return s;
    const double r = e.duration > 0 ? e.duration : 1;
    const int u = e.loops > 0 ? e.loops : int(std::floor(o / r)) + 1;
    int c = 0;
    for (int l = 0; l < u; ++l) {
        const double i = l * r;
        if (i > o) break;
        const auto h = [&](double d) {
            const int p = c;
            c += 1;
            if (d > o) return;
            const double v = Vn(e.life, 0, one(ou(std::int64_t(e.index) * 131 + 7, p)), 0);
            const double f = o - d;
            if (!(v > 0 && f >= v)) s.push_back({p, f, v > 0 ? f / v : 0, v});
        };
        for (const auto& [d, p] : e.bursts)
            for (int v = 0; v < int(d); ++v) h(i + p * r);
        if (e.spawnRate > 0) {
            const int d = int(std::floor(r * e.spawnRate + 1e-6));
            for (int p = 1; p <= d; ++p) h(i + p / e.spawnRate);
        }
    }
    return s;
}

struct State {
    V3 sz, col;
    double alpha{}, rot{};
    V3 meshRot, off, vel;
    bool hasRadial{};
    V3 radial;
    bool hasAccW{};
    V3 accW;
    double subIdx{};
    std::array<double, 4> dyn{};
    std::array<double, 2> flipUV{1, 1};
};

// bm
State bm(const Emitter& e, const Spawn& t, int n, const std::string& s)
{
    const auto& a = Lr(s, e.index);
    const auto o = [&](int U) { return ou(std::int64_t(n) * 977 + std::int64_t(e.index) * 131 + U, t.id); };
    const bool r = s.rfind("rey.", 0) == 0;
    const auto u = [&](int U) { return r ? one(o(U)) : Rnd{{o(U), o(U + 50), o(U + 100)}, 3}; };
    State S;
    const V3 c = Un(e.size, 0, one(o(1))) * (a.sizeMul ? a.sizeMul : 1.0);
    const V3 l = Un(e.sizeScale, 0, one(o(2)));
    const V3 i = Un(e.sizeLife, t.rel, one(o(3)));
    S.sz = c * l * i;
    V3 d = Un(e.color, 0, one(o(4)));
    double p = Vn(e.alpha, 0, one(o(5)), 1);
    if (e.hasColorOver) {
        d = Un(e.colorOver, t.rel, one(o(6)));
        p = Vn(e.alphaOver, t.rel, one(o(7)), 1);
    }
    const double v = std::min(1.0, t.rel * (a.curveTimeMul ? a.curveTimeMul : 1.0));
    const V3 f = Un(e.colorLife, v, one(o(8)));
    const double m = Vn(e.alphaLife, t.rel, one(o(9)), 1);
    S.col = d * f;
    S.alpha = p * m;
    if (a.alphaPow) S.alpha *= std::pow(std::max(0.0, 1 - t.rel), a.alphaPow);
    const double A = Vn(e.rot, 0, one(o(10)), 0) * PI * 2;
    const double b = Vn(e.rotRate, 0, one(o(11)), 0) * PI * 2;
    S.meshRot = e.meshRot.kind ? No(e.meshRot, 0, u(12)) : V3{0, 0, 0};
    const V3 E = e.loc.kind ? No(e.loc, 0, u(13)) : V3{0, 0, 0};
    const V3 y = e.origin;
    const double _ = e.drag;
    const double R = _ > 0 ? (1 - std::exp(-_ * t.age)) / _ : t.age;
    V3 g = y + E;
    V3 I = e.vel.kind ? No(e.vel, 0, u(30)) : V3{0, 0, 0};
    if (e.sphere.present) {
        const double U = o(14) * 2 - 1, k = o(15) * PI * 2;
        const double L = e.sphere.surface ? 1 : std::cbrt(o(16));
        const double D = std::sqrt(1 - U * U);
        const V3 H{D * std::cos(k), D * std::sin(k), U};
        const V3 ee = H * (std::max(e.sphere.r, .001) * L);
        g = g + ee;
        S.hasRadial = true;
        S.radial = H;
        if (e.sphere.vel) I = I + ee * e.sphere.velScale;
    }
    g = g + I * R;
    if (e.orbit.present) {
        const V3 U = Un(e.orbit.offset, 0, u(17));
        const V3 k = Un(e.orbit.rate, 0, u(18));
        const double L = (o(19) + k[2] * t.age) * PI * 2;
        g = g + V3{U[0] * std::cos(L) - U[1] * std::sin(L), U[0] * std::sin(L) + U[1] * std::cos(L), U[2]};
    }
    if (e.accel.kind || e.hasAccelC) {
        const V3 U = e.hasAccelC ? e.accelC : No(e.accel, 0, u(60));
        S.hasAccW = true;
        S.accW = U * (.5 * t.age * t.age);
    }
    const double z = e.subUV[0] * e.subUV[1];
    double M = e.subIndex.kind ? Vn(e.subIndex, t.rel, one(o(20)), 0) : 0;
    if (e.subInterp == "PSUVIM_Random" && z > 1) M = std::floor(o(20) * z);
    for (std::size_t k = 0; k < e.dyn.size() && k < 4; ++k) S.dyn[k] = Vn(e.dyn[k], v, one(o(21 + int(k))), 0);
    if (!r && e.uvFlip == "RandomFlipUVIndependent")
        S.flipUV = {o(40) < .5 ? -1.0 : 1.0, o(41) < .5 ? -1.0 : 1.0};
    else if (!r && e.uvFlip == "FlipVOnly")
        S.flipUV = {1, -1};
    S.rot = A + b * t.age;
    S.off = g;
    S.vel = I;
    S.subIdx = M;
    return S;
}

struct Frame {
    V3 X, Y, Z;
};
V3 fi(const Frame& e, V3 t) { return e.X * t[0] + e.Y * t[1] + e.Z * t[2]; }

struct Cam {
    V3 pos, right, up, fwd;
};

// km
Frame km(const Emitter& e, V3 t, const Cam& n, const Frame& s)
{
    if (!e.mesh.empty() && e.cameraFacing) {
        const V3 a = e.faceDir ? n.fwd * -1.0 : Yt(n.pos - t);
        V3 o = e.facing == "XAxisFacing_NegativeZUp" ? V3{0, -1, 0} : V3{0, 1, 0};
        o = Yt(o - a * glm::dot(o, a));
        return {a, glm::cross(a, o), o};
    }
    return s;
}

// Mm
Frame Mm(const Frame& e, V3 t)
{
    V3 n = e.X, s = e.Y, a = e.Z;
    const double o = t[0] * PI * 2, r = t[1] * PI * 2, u = t[2] * PI * 2;
    if (u != 0) {
        n = Wn(n, e.Z, u);
        s = Wn(s, e.Z, u);
    }
    if (r != 0) {
        const V3 c = s;
        n = Wn(n, c, r);
        a = Wn(a, c, r);
    }
    if (o != 0) {
        const V3 c = n;
        s = Wn(s, c, o);
        a = Wn(a, c, o);
    }
    return {n, s, a};
}

struct DrawItem {
    const Mat* mat{};
    bool sprite{};
    std::string mesh;
    V3 center{}, ax{}, ay{};
    std::array<double, 2> piv{.5, .5}, flip{1, 1};
    glm::dmat4 model{1};
    std::array<double, 4> col{}, dyn{}, sub{}, warp{}, clip{};
    double rel{};
};

// Am
std::vector<DrawItem> Am(const std::map<std::string, System>& systems, const std::vector<Item>& n, const Cam& s)
{
    struct Entry {
        const Item* item;
        Frame frame;
        const Emitter* e;
        State st;
        Spawn p;
        V3 center;
        int order;
    };
    std::vector<Entry> o;
    for (const auto& u : n) {
        const auto sit = systems.find(u.sys);
        if (sit == systems.end()) continue;
        const System& c = sit->second;
        const double l = u.t * c.rate;
        const V3 i = Yt(u.dir);
        const V3 h = u.up ? *u.up : V3{0, 1, 0};
        V3 d = h - i * glm::dot(h, i);
        if (glm::length(d) < 1e-4) d = std::abs(i[1]) < .9 ? V3{0, 1, 0} : V3{1, 0, 0};
        d = Yt(d);
        const Frame p{i, glm::cross(i, d), d};
        for (std::size_t f = 0; f < c.emitters.size(); ++f) {
            const Emitter& v = c.emitters[f];
            if (!find_mat(v.mat)) continue;
            for (const auto& m : xm(v, l, u.sys)) {
                State A = bm(v, m, u.seed ? u.seed : 1, u.sys);
                if (u.alpha >= 0) A.alpha *= u.alpha;
                if (u.dyn) A.dyn = *u.dyn;
                V3 b = u.pos;
                if (!v.local && u.trail) b = u.trail(std::max(0.0, u.t - m.age / c.rate));
                V3 C = b + fi(p, A.off) * wn;
                if (A.hasAccW) C = C + A.accW * wn;
                const auto& E = Lr(u.sys, v.index);
                const double y = v.cameraOffset * wn * (E.offsetMul ? E.offsetMul : 1.0);
                if (y != 0) C = C + Yt(s.pos - C) * y;
                o.push_back({&u, p, &v, A, m, C, int(f)});
            }
        }
    }
    std::stable_sort(o.begin(), o.end(), [](const Entry& a, const Entry& b) {
        if (a.item->order != b.item->order) return a.item->order < b.item->order;
        if (a.order != b.order) return a.order < b.order;
        return a.p.id < b.p.id;
    });
    std::vector<DrawItem> r;
    for (const auto& u : o) {
        const Emitter& c = *u.e;
        const State& l = u.st;
        const V3 i = u.center;
        const Item& h = *u.item;
        const Mat* d = find_mat(c.mat);
        const bool p = c.mesh.empty() || c.decal;
        DrawItem f;
        f.mat = d;
        f.sprite = p;
        f.mesh = p ? std::string{} : c.mesh;
        f.center = i;
        f.flip = l.flipUV;
        f.warp = h.warp;
        f.clip = h.clip;
        f.col = {l.col[0], l.col[1], l.col[2], l.alpha};
        f.dyn = l.dyn;
        f.sub = {d->sub[0], d->sub[1], d->sub[2], d->sub[3]};
        if (c.subUV[0] > 1 || c.subUV[1] > 1) {
            const double m = c.subUV[0] * c.subUV[1];
            const double A = std::max(0.0, std::min(m - 1, l.subIdx));
            const double b = std::floor(A);
            f.sub = {b, std::min(m - 1, b + 1), c.subInterp == "PSUVIM_Linear_Blend" ? A - b : 0, 0};
        }
        f.rel = u.p.rel;
        if (p) {
            const V3 m = Yt(s.pos - i);
            const double A = l.sz[0] * wn;
            const double b = (c.align == "PSA_Square" ? l.sz[0] : l.sz[1]) * wn;
            V3 C, E;
            std::array<double, 2> y{.5, .5};
            V3 _ = i;
            if (c.decal && h.surface) {
                const V3 g = Yt(h.surface->first);
                _ = i - g * glm::dot(i - h.surface->second, g) + g * .01;
                V3 I = Yt(glm::cross(g, std::abs(g[1]) < .9 ? V3{0, 1, 0} : V3{1, 0, 0}));
                const V3 P = glm::cross(g, I);
                const double x = l.meshRot[0] * PI * 2;
                const V3 z = I * std::cos(x) + P * std::sin(x);
                const V3 M = I * -std::sin(x) + P * std::cos(x);
                const double w = std::max(l.sz[1], l.sz[0]) * wn * 2;
                C = z * w;
                E = M * w;
            } else if (c.align == "PSA_Velocity" || c.align == "PSA_AwayFromCenter") {
                V3 g = c.align == "PSA_AwayFromCenter" ? (l.hasRadial ? l.radial : l.off) : l.vel;
                g = fi(u.frame, g);
                if (glm::length(g) < 1e-6) g = {0, 1, 0};
                const V3 I = Yt(g);
                V3 P = glm::cross(m, I);
                if (glm::length(P) < 1e-6) P = s.right;
                P = Yt(P);
                C = P * A;
                E = I * b;
                if (d->ray) y = {.5, 0};
            } else {
                const V3 g = Yt(glm::cross(s.up, m));
                const V3 I = glm::cross(m, g);
                const double P = std::cos(l.rot), x = std::sin(l.rot);
                C = (g * P + I * x) * A;
                E = (g * -x + I * P) * b;
            }
            f.center = _;
            f.ax = C;
            f.ay = E;
            f.piv = y;
            if (d->ray) f.flip = {l.flipUV[0], -1};
        } else {
            Frame m = km(c, i, s, u.frame);
            m = Mm(m, l.meshRot);
            if (c.spin && l.rot != 0) m = {m.X, Wn(m.Y, m.X, l.rot), Wn(m.Z, m.X, l.rot)};
            const double A = h.scale ? h.scale : 1;
            const double b = l.sz[0] * wn * A, C = l.sz[1] * wn * A, E = l.sz[2] * wn * A;
            f.model = glm::dmat4(glm::dvec4(m.X * b, 0), glm::dvec4(m.Y * C, 0), glm::dvec4(m.Z * E, 0),
                                 glm::dvec4(i, 1));
        }
        r.push_back(std::move(f));
    }
    return r;
}

// Ts: flat XZ direction.
V3 Ts(V3 e, V3 t)
{
    const double n = t.x - e.x, s = t.z - e.z, a = std::hypot(n, s);
    return a > 1e-6 ? V3{n / a, 0, s / a} : V3{0, 0, -1};
}

struct Target {
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    UINT w{}, h{};
};

struct Camera {
    glm::dmat4 view, proj;
    Cam w;
    double tan_half_y{};
};

Camera camera_of(const av::MapCamera& camera, unsigned width, unsigned height)
{
    const auto f = av::map_forward(camera.yaw, camera.pitch);
    const V3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    glm::dmat4 view = glm::lookAtRH(eye, eye + V3{f[0], f[1], f[2]}, V3{0, 1, 0});
    if (camera.roll != 0.f) view = glm::rotate(glm::dmat4{1}, double(camera.roll), V3{0, 0, 1}) * view;
    const double tan_y = std::tan(double(camera.fov_16_9) * (PI / 360)) * 9 / 16;
    const glm::dmat4 proj = glm::perspectiveRH_ZO(std::atan(tan_y) * 2, double(width) / double(height),
                                                  double(camera_near), double(camera_far));
    const glm::dmat4 world = glm::inverse(view);
    Camera c{view, proj, {}, tan_y};
    c.w.right = V3(world[0]);
    c.w.up = V3(world[1]);
    c.w.fwd = -V3(world[2]);
    c.w.pos = V3(world[3]);
    return c;
}

// __aimPhxSampler: 72 samples every 0.01 s up to the pop.
Path phx_sampler(const av::sim::FlashRules& rules, const av::sim::DrillFlashThrow& n)
{
    auto a = std::make_shared<std::array<V3, 72>>();
    for (int i = 0; i < 72; ++i)
        (*a)[std::size_t(i)] =
            av::sim::flash_arc_point(rules, n.origin, n.yaw, n.right, n.scale, std::min(i * .01, rules.pop));
    const double pop = rules.pop;
    return [a, pop](double h) {
        const double f = std::min(std::max(h, 0.0), pop) / .01;
        const int i = std::min(70, int(std::floor(f)));
        const double w = f - i;
        return (*a)[std::size_t(i)] + ((*a)[std::size_t(i) + 1] - (*a)[std::size_t(i)]) * w;
    };
}

// Zh: the particle items of one shot.
std::vector<Item> Zh(const av::sim::DrillFlashThrow& n, const av::sim::FlashRules& rules, double now)
{
    std::vector<Item> s;
    const double o = now - n.thrownAt;
    if (o < 0) return s;
    const int r = int(n.id % 97) + 1;
    const std::optional<double> u = n.brokenAt >= 0 ? std::optional<double>(n.brokenAt - n.thrownAt) : std::nullopt;
    const double c = n.teleAt - n.thrownAt, l = n.detonateAt - n.thrownAt;
    const auto shot = std::make_shared<av::sim::DrillFlashThrow>(n);
    shot->kpath.clear();
    const Path i = [shot](double h) { return av::sim::flash_agent_point(*shot, h); };
    const V3 boom = n.boom;
    const auto Do = [&](double t, V3 fallback) {
        const V3 a = i(std::max(0.0, t)), b = i(std::max(0.0, t) + .01);
        const V3 d = b - a;
        const double len = glm::length(d);
        return len > 1e-6 ? d / len : fallback;
    };
    const auto add = [&](std::string sys, double t, V3 pos, V3 dir, int order, int seed) -> Item& {
        Item it;
        it.sys = std::move(sys);
        it.t = t;
        it.pos = pos;
        it.dir = dir;
        it.order = order;
        it.seed = seed;
        s.push_back(std::move(it));
        return s.back();
    };
    if (n.agent == "reyna") {
        const V3 h = Ts(n.origin, boom);
        const double d = u ? std::min(*u, n.endAt - n.thrownAt) : n.endAt - n.thrownAt;
        if (o < c) add("rey.proj", o, i(o), h, 0, r + 2).trail = i;
        if (o >= c && o < d) add("rey.birth", o - c, boom, h, 1, r + 4);
        if (o >= d && o < d + 1.2) add("rey.death", o - d, boom, h, 2, r + 6);
    } else if (n.agent == "breach") {
        const V3 h = Ts(n.origin, boom);
        const V3 d{boom.x - h[0] * .5, boom.y, boom.z - h[2] * .5};
        const std::array<double, 4> p{h[0], h[1], h[2], -glm::dot(h, d)};
        if (o >= c && o < l) {
            auto& it = add("brc.tele", o - c, boom, h, 0, r + 2);
            it.clip = p;
            it.surface = std::pair{h, d};
        }
        if (o >= l && o < l + 2.5) {
            auto& it = add("brc.action", o - l, boom, h, 1, r + 4);
            it.clip = p;
            it.surface = std::pair{h, d};
        }
    } else if (n.agent == "skye") {
        constexpr double fullAt = .75, maxFlight = 2;
        const V3 h = Ts(n.origin, n.target);
        if (o < c) {
            const double v = -.075 + 1.415 * std::min(1.0, o / .5);
            const V3 f = Do(o, h);
            auto& hawk = add("sky.hawk", o, i(o), f, 0, r);
            hawk.warp = {.45 * std::sin(o * PI * 6), 0, 15, 90};
            hawk.dyn = std::array<double, 4>{v, 0, 0, 0};
            add("sky.aura", o, i(o), f, 1, r + 1);
            if (o >= fullAt) add("sky.star", o - fullAt, i(o), f, 2, r + 3);
        }
        if (o < 1) add("sky.summon", o, i(0), Do(0, h), 3, r + 5).trail = i;
        if (c >= maxFlight - 1e-6 && o >= c && o < c + 1.2) add("sky.gone", o - c, i(c), Do(c, h), 4, r + 7);
        const V3 p = Do(c, h);
        if (o >= c && o < c + 1.2) add("sky.flash", o - c, boom, p, 5, r + 6);
        if (n.flashed && o >= l && o < l + 1.2) add("sky.flash", o - l, boom, p, 6, r + 8);
    } else if (n.agent == "phoenix") {
        const Path P = phx_sampler(rules, n);
        const V3 d = Ts(n.origin, boom);
        if (o >= .07 && o < l) add("phx.proj", o, P(o), d, 1, r + 3).trail = P;
        if (o >= l && o < l + 1) add("phx.boom", o - l, boom, d, 2, r + 4);
    } else if (n.agent == "kayo") {
        const auto kp = std::make_shared<std::vector<double>>(n.kpath);
        const Path P = [kp, boom](double h) {
            const auto& p = *kp;
            if (p.size() < 6) return boom;
            constexpr double DT = .05;
            const double f = std::max(0.0, h) / DT;
            const int m = int(p.size() / 3) - 1;
            const int i = std::min(m - 1, int(std::floor(f)));
            const double w = std::min(1.0, f - i);
            const std::size_t a = std::size_t(i) * 3;
            return V3{p[a] + (p[a + 3] - p[a]) * w, p[a + 1] + (p[a + 4] - p[a + 1]) * w,
                      p[a + 2] + (p[a + 5] - p[a + 2]) * w};
        };
        const V3 d = Ts(n.origin, boom);
        const double arm = std::max(0.0, l - .3);
        if (o < l) add("kyo.fly", o, P(o), d, 1, r + 3).trail = P;
        if (o >= arm && o < l) add(n.kUnder ? "kyo.armedUH" : "kyo.armed", o - arm, P(o), d, 2, r + 5).trail = P;
        if (n.kBounce >= 0 && o >= n.kBounce && o < n.kBounce + 1)
            add("kyo.bounce", o - n.kBounce, P(n.kBounce), V3{0, 1, 0}, 0, r + 7);
        if (o >= l && o < l + 1.2) add("kyo.boom", o - l, boom, d, 3, r + 4);
    } else if (n.agent == "yoru") {
        const V3 h = Ts(n.origin, n.target);
        if (n.fizzle) {
            if (o < l) add("yru.light", o, i(o), h, 1, r + 3).trail = i;
            if (o >= l && o < l + 1.2) add("yru.fizzle", o - l, boom, h, 0, r + 5);
            return s;
        }
        const V3 d = n.normal;
        if (o >= c && o < c + 1.5) add("yru.splash", o - c, n.target, d, 0, r + 2).surface = std::pair{d, n.target};
        if (o < l) add("yru.light", o, i(o), h, 1, r + 3).trail = i;
        if (o >= l && o < l + 1.5) add("yru.boom", o - l, boom, h, 2, r + 4);
    }
    return s;
}

std::string pack_of(const std::string& agent)
{
    if (agent == "reyna") return "rey";
    if (agent == "breach") return "brc";
    if (agent == "skye") return "sky";
    if (agent == "yoru") return "yru";
    if (agent == "phoenix") return "phx";
    if (agent == "kayo") return "kyo";
    return {};
}

} // namespace

struct FlashFx::Impl {
    bool ok{};
    ComPtr<ID3D11Device> device;
    std::map<std::string, System> systems;
    std::set<std::string> packs;
    struct MeshGeo {
        ComPtr<ID3D11Buffer> vb, ib;
        UINT count{};
    };
    std::map<std::string, MeshGeo> meshes;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> tex;
    ComPtr<ID3D11ShaderResourceView> black;
    ComPtr<ID3D11VertexShader> mesh_vs, sprite_vs, quad_vs, trail_vs;
    std::array<ComPtr<ID3D11PixelShader>, fs_count> ps;
    ComPtr<ID3D11PixelShader> down_ps, blur_ps, darken_ps, add_ps, near_ps, trail_ps;
    ComPtr<ID3D11InputLayout> layout, trail_layout;
    ComPtr<ID3D11Buffer> frame_cb, draw_cb, post_cb, trail_cb, quad_vb, quad_ib, trail_vb, trail_ib;
    ComPtr<ID3D11SamplerState> clamp_sampler, repeat_sampler, rt_sampler;
    ComPtr<ID3D11BlendState> normal_blend, add_blend, darken_blend, screen_blend, trail_blend, alpha_blend;
    ComPtr<ID3D11DepthStencilState> no_depth, trail_depth, particle_depth, opaque_depth;
    ComPtr<ID3D11RasterizerState> no_cull, back_cull;
    Target f, m, A, b, C;
    ComPtr<ID3D11Texture2D> f_depth;
    ComPtr<ID3D11DepthStencilView> f_dsv;
    double near_amount{}, near_last{-1};

    ID3D11ShaderResourceView* texture(const char* name) const
    {
        if (!name) return black.Get();
        const auto it = tex.find(name);
        return it == tex.end() ? black.Get() : it->second.Get();
    }
    ID3D11SamplerState* sampler(const char* name) const
    {
        return name && repeat_texture(name) ? repeat_sampler.Get() : clamp_sampler.Get();
    }

    Target make_target(UINT w, UINT h)
    {
        Target t;
        t.w = w;
        t.h = h;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc, nullptr, &t.tex), "target");
        require(device->CreateRenderTargetView(t.tex.Get(), nullptr, &t.rtv), "target rtv");
        require(device->CreateShaderResourceView(t.tex.Get(), nullptr, &t.srv), "target srv");
        return t;
    }

    // y: targets sized like the web (f full with depth, m and A 1/4, b and C 1/16).
    void size_targets(UINT L, UINT D)
    {
        if (f.tex && f.w == L && f.h == D) return;
        const auto ee = [&](double o) {
            return std::pair<UINT, UINT>{UINT(std::max(1.0, std::round(L / o))), UINT(std::max(1.0, std::round(D / o)))};
        };
        f = make_target(L, D);
        D3D11_TEXTURE2D_DESC dd{};
        dd.Width = L;
        dd.Height = D;
        dd.MipLevels = dd.ArraySize = 1;
        dd.Format = DXGI_FORMAT_D32_FLOAT;
        dd.SampleDesc.Count = 1;
        dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        require(device->CreateTexture2D(&dd, nullptr, &f_depth), "depth");
        require(device->CreateDepthStencilView(f_depth.Get(), nullptr, &f_dsv), "dsv");
        const auto q = ee(4), s = ee(16);
        m = make_target(q.first, q.second);
        A = make_target(q.first, q.second);
        b = make_target(s.first, s.second);
        C = make_target(s.first, s.second);
    }

    void load_pack(const std::vector<std::filesystem::path>& dirs, const std::string& key)
    {
        const auto file = find_file(dirs, "flashfx." + key + ".json");
        if (file.empty()) {
            av::log(av::LogLevel::warning, "flash fx: flashfx." + key + ".json not found");
            return;
        }
        const auto j = json::parse(read_text(file));
        for (const auto& [name, s] : j.at("systems").items()) {
            System sys;
            sys.rate = s.value("rate", 1.0);
            for (const auto& e : s.at("emitters")) sys.emitters.push_back(parse_emitter(e));
            systems[key + "." + name] = std::move(sys);
        }
        if (j.contains("meshes"))
            for (const auto& [name, mj] : j.at("meshes").items()) {
                if (meshes.count(name)) continue;
                const auto pos = nums(mj.at("pos")), nrm = nums(mj.at("nrm")), uv = nums(mj.at("uv"));
                std::vector<std::uint32_t> idx;
                for (const auto& x : mj.at("idx")) idx.push_back(x.get<std::uint32_t>());
                const std::size_t count = pos.size() / 3;
                std::vector<MeshVertex> v(count);
                for (std::size_t k = 0; k < count; ++k) {
                    for (int c = 0; c < 3; ++c) {
                        v[k].p[c] = float(pos[k * 3 + c]);
                        v[k].n[c] = k * 3 + c < nrm.size() ? float(nrm[k * 3 + c]) : 0.f;
                    }
                    for (int c = 0; c < 2; ++c) v[k].u[c] = k * 2 + c < uv.size() ? float(uv[k * 2 + c]) : 0.f;
                }
                MeshGeo geo;
                geo.vb = buffer(device.Get(), UINT(v.size() * sizeof(MeshVertex)), D3D11_BIND_VERTEX_BUFFER, v.data(), false);
                geo.ib = buffer(device.Get(), UINT(idx.size() * 4), D3D11_BIND_INDEX_BUFFER, idx.data(), false);
                geo.count = UINT(idx.size());
                meshes.emplace(name, std::move(geo));
            }
        packs.insert(key);
    }
};

FlashFx::FlashFx(ID3D11Device* device, const std::filesystem::path& root) : impl_(std::make_unique<Impl>())
{
    auto& I = *impl_;
    I.device = device;
    try {
        const auto dirs = viewmodel_dirs(root);
        for (const char* key : {"phx", "kyo", "rey", "brc", "sky", "yru"}) {
            try {
                I.load_pack(dirs, key);
            } catch (const std::exception& error) {
                av::log(av::LogLevel::warning, std::string("flash fx pack ") + key + ": " + error.what());
            }
        }

        ComPtr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        // am: raw (no color space), flipY false, mipmaps; repeat for the nm set, else clamp.
        std::set<std::string> wanted;
        for (const auto& [name, sys] : I.systems)
            for (const auto& e : sys.emitters)
                if (const Mat* mat = find_mat(e.mat))
                    for (const char* t : mat->tex)
                        if (t) wanted.insert(t);
        for (const auto& name : wanted) {
            const auto file = find_file(dirs, "flashfx.tex." + name + (jpg_texture(name) ? ".jpg" : ".png"));
            if (file.empty()) {
                av::log(av::LogLevel::warning, "flash fx: missing texture " + name);
                continue;
            }
            try {
                const auto bytes = av::assets::read_asset_bytes(file);
                const auto image =
                    av::assets::decode_image(bytes, file.filename().string(), av::assets::ImageUsage::linear);
                const auto& mip = image.mips.front();
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = mip.width;
                desc.Height = mip.height;
                desc.MipLevels = 0;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                ComPtr<ID3D11Texture2D> t;
                require(device->CreateTexture2D(&desc, nullptr, &t), "texture");
                context->UpdateSubresource(t.Get(), 0, nullptr, mip.bytes.data(), mip.width * 4, 0);
                ComPtr<ID3D11ShaderResourceView> view;
                require(device->CreateShaderResourceView(t.Get(), nullptr, &view), "texture view");
                context->GenerateMips(view.Get());
                I.tex[name] = view;
            } catch (const std::exception& error) {
                av::log(av::LogLevel::warning, "flash fx texture " + name + ": " + error.what());
            }
        }
        {
            // o: 1x1 (0,0,0,0) for a missing texture.
            const std::uint32_t zero = 0;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = desc.Height = 1;
            desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA init{&zero, 4, 4};
            ComPtr<ID3D11Texture2D> t;
            require(device->CreateTexture2D(&desc, &init, &t), "black");
            require(device->CreateShaderResourceView(t.Get(), nullptr, &I.black), "black view");
        }

        const auto vs = [&](const char* src, std::size_t n, const char* entry, ComPtr<ID3D11VertexShader>& out) {
            return compile(src, n, entry, "vs_5_0", [&](ID3DBlob* b) {
                return device->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr,
                                                   out.ReleaseAndGetAddressOf());
            }, entry);
        };
        const auto ps = [&](const char* src, std::size_t n, const char* entry, ComPtr<ID3D11PixelShader>& out) {
            compile(src, n, entry, "ps_5_0", [&](ID3DBlob* b) {
                return device->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr,
                                                  out.ReleaseAndGetAddressOf());
            }, entry);
        };
        const auto pn = sizeof(particle_hlsl) - 1;
        const D3D11_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        const char* mesh_what = "vs_mesh";
        compile(particle_hlsl, pn, "vs_mesh", "vs_5_0", [&](ID3DBlob* b) {
            mesh_what = "vs_mesh";
            const auto hr = device->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr,
                                                        I.mesh_vs.ReleaseAndGetAddressOf());
            if (FAILED(hr)) return hr;
            mesh_what = "layout";
            return device->CreateInputLayout(layout, 3, b->GetBufferPointer(), b->GetBufferSize(),
                                             I.layout.ReleaseAndGetAddressOf());
        }, mesh_what);
        vs(particle_hlsl, pn, "vs_sprite", I.sprite_vs);
        for (int k = 0; k < fs_count; ++k) ps(particle_hlsl, pn, (std::string("ps_") + fs_names[k]).c_str(), I.ps[std::size_t(k)]);
        const auto qn = sizeof(post_hlsl) - 1;
        vs(post_hlsl, qn, "vs_quad", I.quad_vs);
        ps(post_hlsl, qn, "ps_down", I.down_ps);
        ps(post_hlsl, qn, "ps_blur", I.blur_ps);
        ps(post_hlsl, qn, "ps_darken", I.darken_ps);
        ps(post_hlsl, qn, "ps_add", I.add_ps);
        ps(post_hlsl, qn, "ps_near", I.near_ps);
        const auto tn = sizeof(trail_hlsl) - 1;
        const auto trail_code = vs(trail_hlsl, tn, "vs_trail", I.trail_vs);
        ps(trail_hlsl, tn, "ps_trail", I.trail_ps);
        const D3D11_INPUT_ELEMENT_DESC trail_layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        require(device->CreateInputLayout(trail_layout, 2, trail_code->GetBufferPointer(), trail_code->GetBufferSize(),
                                          &I.trail_layout),
                "trail layout");

        I.frame_cb = buffer(device, sizeof(FrameCB), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        I.draw_cb = buffer(device, sizeof(DrawCB), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        I.post_cb = buffer(device, sizeof(PostCB), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        I.trail_cb = buffer(device, sizeof(glm::mat4), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        // is(2, 2): PlaneGeometry corners and indices.
        const MeshVertex quad[] = {{{-1, 1, 0}, {0, 0, 1}, {0, 1}},
                                   {{1, 1, 0}, {0, 0, 1}, {1, 1}},
                                   {{-1, -1, 0}, {0, 0, 1}, {0, 0}},
                                   {{1, -1, 0}, {0, 0, 1}, {1, 0}}};
        const std::uint32_t quad_idx[] = {0, 2, 1, 2, 3, 1};
        I.quad_vb = buffer(device, sizeof(quad), D3D11_BIND_VERTEX_BUFFER, quad, false);
        I.quad_ib = buffer(device, sizeof(quad_idx), D3D11_BIND_INDEX_BUFFER, quad_idx, false);
        I.trail_vb = buffer(device, UINT(sizeof(TrailVertex) * (trail_samples + 1) * 2), D3D11_BIND_VERTEX_BUFFER,
                            nullptr, true);
        std::vector<std::uint32_t> tidx;
        for (int u = 0; u < trail_samples; ++u) {
            const std::uint32_t a = std::uint32_t(u * 2);
            for (const std::uint32_t k : {a, a + 1, a + 2, a + 1, a + 3, a + 2}) tidx.push_back(k);
        }
        I.trail_ib = buffer(device, UINT(tidx.size() * 4), D3D11_BIND_INDEX_BUFFER, tidx.data(), false);

        D3D11_SAMPLER_DESC s{};
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&s, &I.clamp_sampler), "sampler");
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        require(device->CreateSamplerState(&s, &I.repeat_sampler), "sampler");
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.MaxLOD = 0;
        require(device->CreateSamplerState(&s, &I.rt_sampler), "rt sampler");

        const auto blend = [&](D3D11_BLEND src, D3D11_BLEND dst, D3D11_BLEND srcA, D3D11_BLEND dstA,
                               ComPtr<ID3D11BlendState>& out) {
            D3D11_BLEND_DESC d{};
            d.RenderTarget[0] = {TRUE, src, dst, D3D11_BLEND_OP_ADD, srcA, dstA, D3D11_BLEND_OP_ADD,
                                 D3D11_COLOR_WRITE_ENABLE_ALL};
            require(device->CreateBlendState(&d, &out), "blend");
        };
        // p(): src One, dst additive ? One : OneMinusSrcAlpha; alpha additive ? Zero/One : One/OneMinusSrcAlpha.
        blend(D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, I.normal_blend);
        blend(D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, I.add_blend);
        // vm: Zero / OneMinusSrcAlpha; ym: OneMinusDstColor / One; alpha Zero / One.
        blend(D3D11_BLEND_ZERO, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, I.darken_blend);
        blend(D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, I.screen_blend);
        // three AdditiveBlending: SrcAlpha / One.
        blend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, I.trail_blend);
        // zm: SrcAlpha / OneMinusSrcAlpha.
        blend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, I.alpha_blend);

        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable = FALSE;
        require(device->CreateDepthStencilState(&dd, &I.no_depth), "depth");
        dd.DepthEnable = TRUE;
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        require(device->CreateDepthStencilState(&dd, &I.trail_depth), "trail depth");
        require(device->CreateDepthStencilState(&dd, &I.particle_depth), "particle depth");
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        require(device->CreateDepthStencilState(&dd, &I.opaque_depth), "opaque depth");

        D3D11_RASTERIZER_DESC r{};
        r.FillMode = D3D11_FILL_SOLID;
        r.CullMode = D3D11_CULL_NONE;
        r.DepthClipEnable = TRUE;
        require(device->CreateRasterizerState(&r, &I.no_cull), "raster");
        r.CullMode = D3D11_CULL_BACK;
        require(device->CreateRasterizerState(&r, &I.back_cull), "raster");
        I.ok = true;
    } catch (const std::exception& error) {
        av::log(av::LogLevel::warning, std::string("flash fx disabled: ") + error.what());
    }
}

FlashFx::~FlashFx() = default;

bool FlashFx::ready() const { return impl_->ok; }

void FlashFx::draw_trail(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                         ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                         const av::MapCamera& camera, double now,
                         std::span<const av::sim::DrillFlashThrow> throws, const av::sim::FlashRules& rules)
{
    auto& I = *impl_;
    if (!I.ok || !width || !height || !I.packs.count("phx")) return;
    const Camera cam = camera_of(camera, width, height);
    bool bound = false;
    for (const auto& x : throws) {
        if (x.agent != "phoenix" || x.thrownAt < 0 || x.detonateAt < 0) continue;
        const double z = now - x.thrownAt, M = now - x.detonateAt;
        if (z < 0 || M >= 0) continue; // trail only before the pop
        const Path P = phx_sampler(rules, x);
        const double w = std::min(.4, z);
        if (w < .001) continue;
        std::array<TrailVertex, (trail_samples + 1) * 2> v{};
        for (int U = 0; U <= trail_samples; ++U) {
            const double k = double(U) / trail_samples;
            const double L = z - w * k;
            const V3 D = P(L);
            const V3 H = P(std::min(z, L + w / trail_samples));
            V3 h = H - D;
            if (glm::dot(h, h) < 1e-12) h = {0, 0, 1};
            const V3 d = cam.w.pos - D;
            V3 p = glm::cross(h, d);
            if (glm::dot(p, p) < 1e-12) p = {1, 0, 0};
            p = glm::normalize(p) * (.035 * (1.2 - k));
            const float r0 = float(1 - .4 * k), g0 = float(.42 - .38 * k), b0 = float(.34 - .3 * k),
                        a0 = float(.9 * (1 - k));
            const V3 a = D + p, b = D - p;
            v[std::size_t(U * 2)] = {{float(a.x), float(a.y), float(a.z)}, {r0, g0, b0, a0}};
            v[std::size_t(U * 2 + 1)] = {{float(b.x), float(b.y), float(b.z)}, {r0, g0, b0, a0}};
        }
        if (!bound) {
            bound = true;
            const glm::mat4 vp(cam.proj * cam.view);
            upload(context, I.trail_cb.Get(), &vp, sizeof(vp));
            context->OMSetRenderTargets(1, &target, depth);
            const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
            context->RSSetViewports(1, &viewport);
            context->RSSetState(I.no_cull.Get());
            context->OMSetBlendState(I.trail_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth ? I.trail_depth.Get() : I.no_depth.Get(), 0);
            context->IASetInputLayout(I.trail_layout.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->IASetIndexBuffer(I.trail_ib.Get(), DXGI_FORMAT_R32_UINT, 0);
            context->VSSetShader(I.trail_vs.Get(), nullptr, 0);
            context->VSSetConstantBuffers(0, 1, I.trail_cb.GetAddressOf());
            context->PSSetShader(I.trail_ps.Get(), nullptr, 0);
        }
        upload(context, I.trail_vb.Get(), v.data(), sizeof(v));
        const UINT stride = sizeof(TrailVertex), offset = 0;
        context->IASetVertexBuffers(0, 1, I.trail_vb.GetAddressOf(), &stride, &offset);
        context->DrawIndexed(UINT(trail_samples * 6), 0, 0);
    }
    if (bound) {
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetState(nullptr);
    }
}

void FlashFx::draw_particles(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, unsigned width,
                             unsigned height, const av::MapCamera& camera, double now,
                             std::span<const av::sim::DrillFlashThrow> throws, const av::sim::FlashRules& rules,
                             bool nearsight, const Blocked& blocked)
{
    auto& I = *impl_;
    if (!I.ok || !width || !height) return;
    const Camera cam = camera_of(camera, width, height);

    // Lm.apply: Zh items of every shot whose pack is loaded, minus the ones out of sight.
    std::vector<Item> rey, rest;
    std::optional<V3> eye_hole;
    for (const auto& n : throws) {
        const auto key = pack_of(n.agent);
        if (key.empty() || !I.packs.count(key)) continue;
        for (auto& item : Zh(n, rules, now)) {
            V3 q = item.pos;
            if (item.sys.rfind("brc.", 0) == 0) {
                // aim-breach-visible: test sight 1 m toward the camera, not inside the wall.
                const V3 d = cam.w.pos - q;
                const double L = glm::length(d);
                if (L > 1e-6) q = q + d * (std::min(1.0, L * .9) / L);
            }
            if (blocked && blocked(cam.w.pos, q)) continue;
            (item.sys.rfind("rey.", 0) == 0 ? rey : rest).push_back(std::move(item));
        }
        if (n.agent == "reyna" && now >= n.teleAt && now < (n.brokenAt >= 0 ? n.brokenAt : n.endAt) + .05)
            eye_hole = n.boom;
    }

    ID3D11ShaderResourceView* none[3]{};
    const auto v4 = [](const std::array<double, 4>& a) {
        return glm::vec4(float(a[0]), float(a[1]), float(a[2]), float(a[3]));
    };
    bool drew = false;
    // em: Reyna without bloom, the rest with bloom.
    for (int group = 0; group < 2; ++group) {
        const auto& items = group == 0 ? rey : rest;
        const double bloom = group == 0 ? 0 : 1;
        if (items.empty()) continue;
        const auto list = Am(I.systems, items, cam.w);
        if (list.empty()) continue;
        const double ee = std::min(1.0, Tm / std::max(1.0, double(width)));
        I.size_targets(UINT(std::max(1.0, std::round(width * ee))), UINT(std::max(1.0, std::round(height * ee))));
        drew = true;

        context->PSSetShaderResources(0, 3, none);
        const float clear[4] = {0, 0, 0, 0};
        context->ClearRenderTargetView(I.f.rtv.Get(), clear);
        context->ClearDepthStencilView(I.f_dsv.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->OMSetRenderTargets(1, I.f.rtv.GetAddressOf(), I.f_dsv.Get());
        const D3D11_VIEWPORT fv{0, 0, float(I.f.w), float(I.f.h), 0, 1};
        context->RSSetViewports(1, &fv);
        context->IASetInputLayout(I.layout.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const FrameCB frame{glm::mat4(cam.view), glm::mat4(cam.proj), glm::vec4(glm::vec3(cam.w.pos), 1),
                            glm::vec4(float(now), 0, 0, 0)};
        upload(context, I.frame_cb.Get(), &frame, sizeof(frame));
        ID3D11Buffer* cbs[] = {I.frame_cb.Get(), I.draw_cb.Get()};
        context->VSSetConstantBuffers(0, 2, cbs);
        context->PSSetConstantBuffers(0, 2, cbs);
        // three: opaque materials first, then the transparent ones, each in renderOrder.
        for (int pass = 0; pass < 2; ++pass) {
            for (const auto& k : list) {
                const Mat& D = *k.mat;
                if (D.opaque != (pass == 0)) continue;
                const Impl::MeshGeo* geo = nullptr;
                if (!k.sprite) {
                    const auto it = I.meshes.find(k.mesh);
                    if (it == I.meshes.end()) continue;
                    geo = &it->second;
                }
                DrawCB dc{};
                dc.model = glm::mat4(k.model);
                dc.warp = v4(k.warp);
                dc.center = glm::vec4(glm::vec3(k.center), 0);
                dc.ax = glm::vec4(glm::vec3(k.ax), 0);
                dc.ay = glm::vec4(glm::vec3(k.ay), 0);
                dc.pivflip = {float(k.piv[0]), float(k.piv[1]), float(k.flip[0]), float(k.flip[1])};
                dc.col = v4(k.col);
                dc.dyn = v4(k.dyn);
                dc.sub = v4(k.sub);
                dc.k = {D.k[0], D.k[1], D.k[2], D.k[3]};
                dc.k2 = {D.k2[0], D.k2[1], D.k2[2], D.k2[3]};
                dc.clip = v4(k.clip);
                dc.rel = {float(k.rel), 0, 0, 0};
                upload(context, I.draw_cb.Get(), &dc, sizeof(dc));
                ID3D11ShaderResourceView* maps[] = {I.texture(D.tex[0]), I.texture(D.tex[1]), I.texture(D.tex[2])};
                ID3D11SamplerState* samplers[] = {I.sampler(D.tex[0]), I.sampler(D.tex[1]), I.sampler(D.tex[2])};
                context->PSSetShaderResources(0, 3, maps);
                context->PSSetSamplers(0, 3, samplers);
                context->OMSetBlendState(D.additive ? I.add_blend.Get() : I.normal_blend.Get(), nullptr, UINT_MAX);
                context->OMSetDepthStencilState(D.opaque ? I.opaque_depth.Get() : I.particle_depth.Get(), 0);
                context->RSSetState(k.sprite || D.twoSided ? I.no_cull.Get() : I.back_cull.Get());
                context->VSSetShader(k.sprite ? I.sprite_vs.Get() : I.mesh_vs.Get(), nullptr, 0);
                context->PSSetShader(I.ps[D.fs].Get(), nullptr, 0);
                const UINT stride = sizeof(MeshVertex), offset = 0;
                if (k.sprite) {
                    context->IASetVertexBuffers(0, 1, I.quad_vb.GetAddressOf(), &stride, &offset);
                    context->IASetIndexBuffer(I.quad_ib.Get(), DXGI_FORMAT_R32_UINT, 0);
                    context->DrawIndexed(6, 0, 0);
                } else {
                    context->IASetVertexBuffers(0, 1, geo->vb.GetAddressOf(), &stride, &offset);
                    context->IASetIndexBuffer(geo->ib.Get(), DXGI_FORMAT_R32_UINT, 0);
                    context->DrawIndexed(geo->count, 0, 0);
                }
            }
        }

        context->RSSetState(I.no_cull.Get());
        context->OMSetDepthStencilState(I.no_depth.Get(), 0);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(I.quad_vs.Get(), nullptr, 0);
        context->PSSetConstantBuffers(2, 1, I.post_cb.GetAddressOf());
        context->PSSetSamplers(0, 1, I.rt_sampler.GetAddressOf());
        if (bloom > 0) {
            // M: bloom.
            const auto pass = [&](ID3D11PixelShader* shader, ID3D11ShaderResourceView* src, const Target& dst,
                                  glm::vec4 texel_dir) {
                context->PSSetShaderResources(0, 3, none);
                context->OMSetRenderTargets(1, dst.rtv.GetAddressOf(), nullptr);
                const D3D11_VIEWPORT v{0, 0, float(dst.w), float(dst.h), 0, 1};
                context->RSSetViewports(1, &v);
                PostCB pc{};
                pc.texel_dir = texel_dir;
                upload(context, I.post_cb.Get(), &pc, sizeof(pc));
                context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                context->PSSetShader(shader, nullptr, 0);
                context->PSSetShaderResources(0, 1, &src);
                context->Draw(3, 0);
            };
            const float L = float(I.f.w), Dh = float(I.f.h);
            pass(I.down_ps.Get(), I.f.srv.Get(), I.m, {1 / L, 1 / Dh, 0, 0});
            pass(I.blur_ps.Get(), I.m.srv.Get(), I.A, {1.2f / float(I.m.w), 0, 0, 0});
            pass(I.blur_ps.Get(), I.A.srv.Get(), I.m, {0, 1.2f / float(I.m.h), 0, 0});
            pass(I.down_ps.Get(), I.m.srv.Get(), I.b, {2 / float(I.m.w), 2 / float(I.m.h), 0, 0});
            pass(I.blur_ps.Get(), I.b.srv.Get(), I.C, {1.2f / float(I.b.w), 0, 0, 0});
            pass(I.blur_ps.Get(), I.C.srv.Get(), I.b, {0, 1.2f / float(I.b.h), 0, 0});
        }
        // Composite: vm darkens, ym adds (screen) the tone-mapped particles + bloom.
        context->PSSetShaderResources(0, 3, none);
        context->OMSetRenderTargets(1, &target, nullptr);
        const D3D11_VIEWPORT v{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &v);
        PostCB pc{};
        pc.exp_bloom = {float(Sm), float(bloom), 0, 0};
        upload(context, I.post_cb.Get(), &pc, sizeof(pc));
        ID3D11ShaderResourceView* maps[] = {I.f.srv.Get(), bloom > 0 ? I.m.srv.Get() : I.black.Get(),
                                            bloom > 0 ? I.b.srv.Get() : I.black.Get()};
        context->PSSetShaderResources(0, 3, maps);
        context->OMSetBlendState(I.darken_blend.Get(), nullptr, UINT_MAX);
        context->PSSetShader(I.darken_ps.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->OMSetBlendState(I.screen_blend.Get(), nullptr, UINT_MAX);
        context->PSSetShader(I.add_ps.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->PSSetShaderResources(0, 3, none);
    }

    // zm: Reyna nearsight (fades in 0.1 s, out 0.3 s) with a hole at the eye.
    const double dt = I.near_last < 0 || now < I.near_last ? 0 : now - I.near_last;
    I.near_last = now;
    I.near_amount = nearsight ? std::min(1.0, I.near_amount + dt / .1) : std::max(0.0, I.near_amount - dt / .3);
    if (I.near_amount > 0) {
        PostCB pc{};
        const float aspect = float(width) / float(height);
        pc.exp_bloom = {0, 0, float(I.near_amount), aspect};
        pc.fog = {73 / 255.f, 28 / 255.f, 66 / 255.f, 0};
        pc.edge = {32 / 255.f, 0, 37 / 255.f, 0};
        if (eye_hole) {
            const glm::dvec4 clip = cam.proj * cam.view * glm::dvec4(*eye_hole, 1);
            if (clip.w > 1e-9) {
                // three project(): NDC z in (-1, 1) means between the near and far planes.
                const double x = clip.x / clip.w, y = clip.y / clip.w, zc = clip.z / clip.w;
                if (zc > 0 && zc < 1) {
                    const double dist = glm::length(*eye_hole - cam.w.pos);
                    const double hr = .5 * .56 / std::max(.1, dist * cam.tan_half_y);
                    pc.hole = {float(x * .5 + .5), float(y * .5 + .5), float(hr), 1};
                }
            }
        }
        upload(context, I.post_cb.Get(), &pc, sizeof(pc));
        context->PSSetShaderResources(0, 3, none);
        context->OMSetRenderTargets(1, &target, nullptr);
        const D3D11_VIEWPORT v{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &v);
        context->RSSetState(I.no_cull.Get());
        context->OMSetDepthStencilState(I.no_depth.Get(), 0);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(I.quad_vs.Get(), nullptr, 0);
        context->PSSetConstantBuffers(2, 1, I.post_cb.GetAddressOf());
        context->OMSetBlendState(I.alpha_blend.Get(), nullptr, UINT_MAX);
        context->PSSetShader(I.near_ps.Get(), nullptr, 0);
        context->Draw(3, 0);
        drew = true;
    }
    if (drew) {
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetState(nullptr);
    }
}

} // namespace aimval
