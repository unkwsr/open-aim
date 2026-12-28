#include "raze_vfx.hpp"

// raze-vfx-v1. Line-for-line port of original/app/site/local/raze-vfx.mjs:
//   rnd (mulberry32, seed 1), ev / one / same, family(), add(), step(), draw(), decal(), trail()/stepTrail(),
//   api.satchelBoom / rocketBoom / rocket / led / update, and the SPRITE_V/F, MESH_V/F, DECAL_F, TRAIL_F shaders
//   (GLSL -> HLSL by hand; textures sampled at (u, 1 - v) because the web flips the bitmaps on load).
// The three.js draw order is kept: opaque meshes first, then transparent things by renderOrder.

#include "av/assets/image.hpp"

#include "av/core/path_text.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"
#include "av/render/shader_cache.hpp"

#include <d3dcompiler.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <fstream>
#include <functional>
#include <numbers>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using json = nlohmann::json;
constexpr double C = .01;                   // UE cm -> m
constexpr double PI = std::numbers::pi;
constexpr int MAX = 512;                    // sprites per batch
constexpr int RN = 48;                      // ribbon points
constexpr float camera_near = .1f, camera_far = 200.f;

void require(HRESULT hr, const char* what)
{
    if (FAILED(hr)) throw std::runtime_error(std::string("raze vfx: ") + what);
}

// rnd: mulberry32, module seed 1 (raze-vfx.mjs:7).
std::int32_t seed_state = 1;
double rnd()
{
    seed_state = std::int32_t(std::uint32_t(seed_state) + 0x6D2B79F5u);
    const std::uint32_t s = std::uint32_t(seed_state);
    std::uint32_t t = (s ^ (s >> 15)) * (1u | s);
    t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
    return double(t ^ (t >> 14)) / 4294967296.0;
}

double nan() { return std::numeric_limits<double>::quiet_NaN(); }
bool truthy(double v) { return v != 0 && !std::isnan(v); }
double orv(double a, double b) { return truthy(a) ? a : b; } // JS a || b

struct Dist {
    bool present{};
    int n{1};
    double s{}, b{};
    bool r{}, l{};
    std::vector<std::vector<double>> t;
    std::vector<std::pair<double, std::vector<double>>> k;
};

Dist dist(const json& j, const char* key)
{
    Dist d;
    if (!j.contains(key) || !j.at(key).is_object()) return d;
    const auto& o = j.at(key);
    d.present = true;
    d.n = o.value("n", 1);
    d.s = o.value("s", 0.0);
    d.b = o.value("b", 0.0);
    d.r = o.contains("r") && o.at("r").is_number() && o.at("r").get<double>() != 0;
    d.l = o.contains("l") && ((o.at("l").is_number() && o.at("l").get<double>() != 0) ||
                              (o.at("l").is_boolean() && o.at("l").get<bool>()));
    if (o.contains("t"))
        for (const auto& row : o.at("t")) {
            std::vector<double> v;
            for (const auto& x : row) v.push_back(x.is_number() ? x.get<double>() : nan());
            d.t.push_back(std::move(v));
        }
    if (o.contains("k"))
        for (const auto& key_row : o.at("k")) {
            std::vector<double> v;
            for (const auto& x : key_row.at(1)) v.push_back(x.get<double>());
            d.k.emplace_back(key_row.at(0).get<double>(), std::move(v));
        }
    return d;
}

double at(const std::vector<double>& v, int i) { return i >= 0 && std::size_t(i) < v.size() ? v[std::size_t(i)] : nan(); }

bool same(const std::vector<double>& A, int n)
{
    return n == 3 && at(A, 0) == at(A, 1) && at(A, 1) == at(A, 2) && at(A, 3) == at(A, 4) && at(A, 4) == at(A, 5);
}

// ev: writes the shared ev_out like the web (later reads of ev_out[1..] can see older values on purpose).
double ev_out[4] = {0, 0, 0, 0};
const double* ev(const Dist& d, double t, const double* R)
{
    if (!d.present) return nullptr;
    const int n = d.n;
    if (!d.k.empty()) {
        const auto& k = d.k;
        std::size_t i = 0;
        while (i + 1 < k.size() && k[i + 1].first <= t) ++i;
        const auto& a = k[i];
        const auto& b = k[std::min(k.size() - 1, i + 1)];
        const double u = b.first > a.first ? std::min(1.0, std::max(0.0, (t - a.first) / (b.first - a.first))) : 0;
        for (int c = 0; c < n; ++c) ev_out[c] = at(a.second, c) + (at(b.second, c) - at(a.second, c)) * u;
        return ev_out;
    }
    if (d.t.empty()) return ev_out;
    const double x = std::max(0.0, std::min(double(d.t.size() - 1), (t - d.b) * d.s));
    const auto i = std::size_t(std::floor(x));
    const auto j = std::min(d.t.size() - 1, i + 1);
    const double u = x - double(i);
    const auto& A = d.t[i];
    const auto& B = d.t[j];
    for (int c = 0; c < n; ++c) {
        if (d.r) {
            const double q = R ? R[(d.l || same(A, n)) ? 0 : c] : .5;
            const double lo = at(A, c) + (at(B, c) - at(A, c)) * u;
            const double hi = at(A, c + n) + (at(B, c + n) - at(A, c + n)) * u;
            ev_out[c] = lo + (hi - lo) * q;
        } else {
            ev_out[c] = at(A, c) + (at(B, c) - at(A, c)) * u;
        }
    }
    return ev_out;
}

double one(const Dist& d, double t, const double* R, double def) { return d.present ? ev(d, t, R)[0] : def; }

struct Family {
    bool valid{};
    int s{-1}, m{-1};
    std::string tex, tex2;
    bool add{}, opaque{}, ribbon{}, decal{}, rndSub{};
    std::array<double, 3> cA{}, cE{};
    std::array<double, 2> grid{1, 1};
    double op{};
    int order{};
    std::string key;
};

// family(mat), raze-vfx.mjs:60-80.
Family family(const std::string& mat)
{
    Family f;
    f.valid = true;
    const auto re = [&](const char* r) { return std::regex_search(mat, std::regex(r)); };
    const std::string wraith90 = "Wraith_4Xtile90_blur_Grayscale";
    if (re("^Splatter")) { f.s = 0; f.order = 13; }
    else if (re("Glow")) { f.s = 1; f.add = true; f.order = 12; }
    else if (re("^Ball_Particle")) { f.s = 1; f.add = true; f.order = 12; }
    else if (re("^Smoke_Poof_X_Inst_JIn_4")) { f.s = 2; f.tex = "SharpCloud"; f.tex2 = wraith90; f.cA = {.245, .026, .122}; f.cE = {.662, .077, .093}; f.order = 8; f.op = .9; }
    else if (re("^Smoke_Poof_?B[57]")) { f.s = 6; f.tex = "SoftCloud"; f.tex2 = wraith90; f.order = 8; }
    else if (re("^Smoke")) { f.s = 2; f.tex = "SoftCloud"; f.tex2 = wraith90; f.cA = {.16, .02, .07}; f.cE = {.662, .077, .093}; f.order = 8; f.op = re("_Q_") ? .6 : .85; }
    else if (re("^Spikes")) { f.s = 3; f.tex = "muzzleflash_spikes_1x3_TEX"; f.order = 12; }
    else if (re("^Shine")) { f.s = 4; f.tex = "D_Flare_Horizontal_Long"; f.add = true; f.order = 14; }
    else if (re("electricity")) { f.s = 5; f.tex = "electric_spark_Grayscale"; f.grid = {3, 3}; f.add = true; f.order = 14; }
    else if (re("^CoreBlast")) { f.m = 0; f.tex = "CoreBoom"; f.order = 10; }
    else if (re("^VO_GraphicSHape")) { f.m = 4; f.order = 11; f.opaque = true; }
    else if (re("^VO_Graphic")) { f.m = 1; f.order = 9; f.opaque = true; }
    else if (re("Bubble")) { f.m = 2; f.tex = "Wraith_4Xtile92_Grayscale"; f.order = 11; }
    else if (re("^Doublesided")) { f.m = 3; f.tex = "Wraith_4Xtile92_Grayscale"; f.order = 10; f.opaque = true; }
    else if (re("BlastWave")) { f.m = 5; f.tex = "WindBlast_TFX_Grayscale"; f.order = 10; }
    else if (re("^Trail")) { f.ribbon = true; }
    else if (re("Decal|Graffiti")) { f.decal = true; }
    else f.valid = false;
    f.key = std::to_string(f.s) + f.tex + std::to_string(f.cA[0]) + (f.add ? "a" : "") + std::to_string(f.op);
    return f;
}

// copycat-vfx-native-v1: copycat-vfx/systems.json stores the family per emitter (fam), null = not drawn.
Family stored_family(const json& j)
{
    Family f;
    if (!j.is_object()) return f;
    f.valid = true;
    const auto num = [&](const char* k, double d) { return j.contains(k) && j.at(k).is_number() ? j.at(k).get<double>() : d; };
    const auto str = [&](const char* k) { return j.contains(k) && j.at(k).is_string() ? j.at(k).get<std::string>() : std::string{}; };
    f.s = j.contains("s") && j.at("s").is_number() ? j.at("s").get<int>() : -1;
    f.m = j.contains("m") && j.at("m").is_number() ? j.at("m").get<int>() : -1;
    f.tex = str("tex");
    f.tex2 = str("tex2");
    f.add = num("add", 0) != 0;
    f.opaque = num("opaque", 0) != 0;
    f.ribbon = num("r", 0) != 0;
    f.decal = num("d", 0) != 0;
    f.rndSub = num("rndSub", 0) != 0;
    f.order = int(num("order", 0));
    f.op = num("op", 0);
    for (const auto* k : {"cA", "cE"})
        if (j.contains(k) && j.at(k).is_array())
            for (std::size_t i = 0; i < 3 && i < j.at(k).size(); ++i) (k[1] == 'A' ? f.cA : f.cE)[i] = j.at(k).at(i).get<double>();
    if (j.contains("grid") && j.at("grid").is_array() && j.at("grid").size() >= 2)
        f.grid = {j.at("grid").at(0).get<double>(), j.at("grid").at(1).get<double>()};
    f.key = std::to_string(f.s) + f.tex + "|" + f.tex2 + std::to_string(f.cA[0]) + (f.add ? "a" : "") + std::to_string(f.op);
    return f;
}

struct Emitter {
    std::string name, mat, align, mesh, from;
    double dur{}, delay{}, fromVel{};
    int loops{};
    bool local{};
    Dist rate, life, size, col, alpha, vel, radial, col0, alpha0, drag, subIdx, sizeScale, alphaScale, cam, loc, rot,
        meshRot, velLife, inherit, acc;
    std::vector<Dist> sizeLife, dyn;
    std::vector<std::array<double, 3>> bursts;
    std::optional<std::array<std::array<double, 3>, 2>> team;
    struct Sphere { bool present{}; Dist r, vs; bool surf{}, nz{}, nx{}, vel{}; } sphere;
    struct Recv { bool present{}; std::string name; Dist n; } recv;
    std::vector<std::string> gen;
    std::optional<std::array<double, 2>> pivot;
    struct PerUnit { bool present{}; double unit{}; Dist n; } perUnit;
    struct Ribbon { bool present{}; double tile{}; } ribbon;
    Family fam;
};

bool flag(const json& j, const char* key)
{
    if (!j.contains(key)) return false;
    const auto& v = j.at(key);
    return v.is_boolean() ? v.get<bool>() : v.is_number() ? v.get<double>() != 0 : !v.is_null();
}

Emitter parse_emitter(const json& j)
{
    Emitter e;
    e.name = j.value("name", std::string{});
    e.mat = j.value("mat", std::string{});
    e.align = j.contains("align") && j.at("align").is_string() ? j.at("align").get<std::string>() : std::string{};
    e.mesh = j.contains("mesh") && j.at("mesh").is_string() ? j.at("mesh").get<std::string>() : std::string{};
    e.from = j.contains("from") && j.at("from").is_string() ? j.at("from").get<std::string>() : std::string{};
    e.dur = j.value("dur", 0.0);
    e.delay = j.value("delay", 0.0);
    e.fromVel = j.value("fromVel", 0.0);
    e.loops = j.value("loops", 0);
    e.local = flag(j, "local");
    e.rate = dist(j, "rate"); e.life = dist(j, "life"); e.size = dist(j, "size"); e.col = dist(j, "col");
    e.alpha = dist(j, "alpha"); e.vel = dist(j, "vel"); e.radial = dist(j, "radial"); e.col0 = dist(j, "col0");
    e.alpha0 = dist(j, "alpha0"); e.drag = dist(j, "drag"); e.subIdx = dist(j, "subIdx");
    e.sizeScale = dist(j, "sizeScale"); e.alphaScale = dist(j, "alphaScale"); e.cam = dist(j, "cam");
    e.loc = dist(j, "loc"); e.rot = dist(j, "rot"); e.meshRot = dist(j, "meshRot"); e.velLife = dist(j, "velLife");
    e.inherit = dist(j, "inherit"); e.acc = dist(j, "acc");
    if (j.contains("sizeLife"))
        for (const auto& d : j.at("sizeLife")) { json w{{"x", d}}; e.sizeLife.push_back(dist(w, "x")); }
    if (j.contains("dyn") && j.at("dyn").is_array())
        for (const auto& d : j.at("dyn")) { json w{{"x", d}}; e.dyn.push_back(dist(w, "x")); }
    for (const auto& b : j.value("bursts", json::array()))
        e.bursts.push_back({b.at(0).get<double>(), b.at(1).get<double>(), b.at(2).get<double>()});
    if (j.contains("team") && j.at("team").is_array()) {
        std::array<std::array<double, 3>, 2> t{};
        for (int i = 0; i < 2; ++i)
            for (int c = 0; c < 3; ++c) t[i][c] = j.at("team").at(i).at(c).get<double>();
        e.team = t;
    }
    if (j.contains("sphere") && j.at("sphere").is_object()) {
        const auto& s = j.at("sphere");
        e.sphere.present = true;
        e.sphere.r = dist(s, "r");
        e.sphere.vs = dist(s, "vs");
        e.sphere.surf = flag(s, "surf");
        e.sphere.nz = flag(s, "nz");
        e.sphere.nx = flag(s, "nx");
        e.sphere.vel = flag(s, "vel");
    }
    if (j.contains("recv") && j.at("recv").is_object()) {
        e.recv.present = true;
        const auto& r = j.at("recv");
        e.recv.name = r.contains("name") && r.at("name").is_string() ? r.at("name").get<std::string>() : std::string{};
        e.recv.n = dist(r, "n");
    }
    if (j.contains("gen") && j.at("gen").is_array())
        for (const auto& g : j.at("gen")) e.gen.push_back(g.is_string() ? g.get<std::string>() : std::string{});
    if (j.contains("pivot") && j.at("pivot").is_array())
        e.pivot = std::array<double, 2>{j.at("pivot").at(0).get<double>(), j.at("pivot").at(1).get<double>()};
    if (j.contains("perUnit") && j.at("perUnit").is_object()) {
        e.perUnit.present = true;
        e.perUnit.unit = j.at("perUnit").value("unit", 0.0);
        e.perUnit.n = dist(j.at("perUnit"), "n");
    }
    if (j.contains("ribbon") && j.at("ribbon").is_object()) {
        e.ribbon.present = true;
        e.ribbon.tile = j.at("ribbon").value("tile", 0.0);
    }
    e.fam = family(e.mat);
    return e;
}

// ---- shaders -------------------------------------------------------------------------------------

constexpr char common_hlsl[] = R"(
cbuffer Frame : register(b0) {
    float4x4 view;
    float4x4 proj;
    float4x4 inv_view;
    float4 cam_pos;
};
cbuffer Draw : register(b1) {
    float4x4 model_view;
    float4x4 normal_mat;
    float4 dyn;
    float4 col;
    float4 cB_age;   // xyz cB, w age
    float4 cA_mode;  // xyz cA, w mode
    float4 cE_thr;   // xyz cEdge, w thr
    float4 grid;
};
Texture2D map : register(t0);
Texture2D map2 : register(t1);
SamplerState smp : register(s0);
float4 tex(Texture2D m, float2 uv) { return m.Sample(smp, float2(uv.x, 1. - uv.y)); }
float3 tone(float3 c) {
    c = max(c, 0.);
    float m = max(c.r, max(c.g, c.b));
    if (m > 3.) c *= (3. + log2(m / 3.) * .8) / m;
    float3 k = 1. - exp(-1.1 * c);
    return pow(saturate(k), 1. / 2.2);
}
)";

constexpr char sprite_hlsl[] = R"(
struct VIn {
    float3 position : POSITION; float2 uv : TEXCOORD0;
    float3 iPos : IPOS; float4 iSize : ISIZE; float3 iAxis : IAXIS; float4 iCol : ICOL; float4 iDyn : IDYN;
    float iFloor : IFLOOR;
};
struct VOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : TEXCOORD1; float4 dyn : TEXCOORD2;
              float fl : TEXCOORD3; };
VOut vs(VIn i) {
    VOut o;
    o.uv = i.uv; o.col = i.iCol; o.dyn = i.iDyn;
    float4 mv = mul(view, float4(i.iPos, 1.));
    float d = length(mv.xyz);
    float3 toCam = -mv.xyz / max(d, .001);
    mv.xyz += toCam * min(i.iSize.w, d * .8);
    float2 c = float2(i.position.x * i.iSize.x, (i.position.y - i.iDyn.w) * i.iSize.y);
    float a = i.iSize.z;
    if (dot(i.iAxis, i.iAxis) > 0.) {
        float3 ax = mul(view, float4(i.iAxis, 0.)).xyz;
        float3 up = ax - toCam * dot(ax, toCam);
        float l = length(up);
        if (l > .0001) { up /= l; float3 rt = normalize(cross(up, toCam)); mv.xyz += rt * c.x + up * c.y; }
    } else {
        mv.xy += float2(c.x * cos(a) - c.y * sin(a), c.x * sin(a) + c.y * cos(a));
    }
    float3 wp = mul(inv_view, mv).xyz;
    o.fl = wp.y - i.iFloor;
    o.pos = mul(proj, mv);
    return o;
}
float4 ps(VOut i) : SV_Target {
    int mode = (int)cA_mode.w;
    float2 p = i.uv * 2. - 1.;
    float r = length(p);
    float3 c = i.col.rgb;
    float a = i.col.a;
    float soft = smoothstep(0., .45, i.fl);
    float4 vDyn = i.dyn;
    if (mode == 0) { a = saturate(a) * smoothstep(1., .82, r); }
    else if (mode == 1) { float g = saturate(1. - r); a = pow(g, 1.6) * saturate(a) * soft * .8; }
    else if (mode == 2) {
        float an = vDyn.x * 6.2832;
        float2 q = float2(p.x * cos(an) - p.y * sin(an), p.x * sin(an) + p.y * cos(an)) * .5 + .5;
        if (r > 1.) discard;
        float4 t = tex(map, q);
        float n = tex(map2, q * .8 + float2(vDyn.x, vDyn.z)).r;
        float th = clamp(1. - a, -2., 3.) * .38;
        float m = t.a * (.55 + .6 * n);
        float k = smoothstep(th, th + .16, m) * step(.02, t.a);
        float edge = 1. - smoothstep(th + .1, th + .38, m);
        float lit = smoothstep(.45, .72, t.r);
        c = lerp(cA_mode.xyz, cE_thr.xyz, lit) * .8 + i.col.rgb * (lit * .45 + edge * .5);
        a = k * vDyn.y * smoothstep(1., .86, r) * smoothstep(0., .25, i.fl);
    }
    else if (mode == 6) {
        float an = vDyn.x * 6.2832;
        float2 q = float2(p.x * cos(an) - p.y * sin(an), p.x * sin(an) + p.y * cos(an));
        float n = tex(map2, q * .35 + vDyn.x + float2(0., vDyn.z * .4)).r;
        float m = saturate(1. - r) * 1.5 * (.35 + n);
        float th = clamp(.5 - a * .45, 0., 1.2);
        float k = smoothstep(th, th + .3, m);
        c *= lerp(.55, 1.25, smoothstep(th, th + .6, m));
        a = k * .55 * smoothstep(1., .7, r) * soft;
    }
    else if (mode == 3) {
        float4 t = tex(map, float2(i.uv.y, (vDyn.x + i.uv.x) / 3.));
        if (t.a < .35) discard;
        c *= lerp(.6, 1., t.r);
        a = 1.;
    }
    else if (mode == 4) { float t = tex(map, i.uv).r; c *= t; a = saturate(a) * t; }
    else if (mode == 7) { float t = tex(map, i.uv).r; float t2 = tex(map2, i.uv).r; a = saturate(a) * t * t2; }
    else {
        float f = floor(vDyn.x);
        float2 g = float2(fmod(f, grid.x), grid.y - 1. - floor(f / grid.x));
        float t = tex(map, (i.uv + g) / grid.xy).r;
        c *= t; a = saturate(a) * t;
    }
    if (a < .004) discard;
    return float4(tone(c), saturate(a));
}
)";

constexpr char mesh_hlsl[] = R"(
struct VIn { float3 position : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };
struct VOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 n : TEXCOORD1; float3 p : TEXCOORD2;
              float3 v : TEXCOORD3; };
float h(float3 p) { return frac(sin(dot(p, float3(12.9, 78.2, 37.7))) * 43758.5); }
VOut vs(VIn i) {
    VOut o;
    int mode = (int)cA_mode.w;
    o.uv = i.uv; o.p = i.position;
    float3 p = i.position;
    if (mode == 1) { float n = h(floor(i.normal * 5.)); p += i.normal * n * dyn.x; }
    float4 mv = mul(model_view, float4(p, 1.));
    o.n = normalize(mul((float3x3)normal_mat, i.normal));
    o.v = normalize(-mv.xyz);
    o.pos = mul(proj, mv);
    return o;
}
float4 ps(VOut i) : SV_Target {
    int mode = (int)cA_mode.w;
    float3 c = col.rgb;
    float a = col.a;
    float age = cB_age.w;
    float3 cB = cB_age.xyz;
    float f = abs(dot(normalize(i.n), i.v));
    if (mode == 0) {
        float fr = min(age * 16., 15.);
        float ii = floor(fr);
        float2 g = float2(fmod(ii, 4.), 3. - floor(ii / 4.));
        float2 q = i.p.zy * .5 + .5;
        float4 t = tex(map, (q + g) / 4.);
        if (t.a < .18) discard;
        float w = smoothstep(.25, .8, t.r);
        c = lerp(cB * (1. - age) * .6, c * (1. - .75 * age), w);
        a = smoothstep(.15, .5, t.a);
    }
    else if (mode == 1) { c = lerp(c, cB, smoothstep(.2, .55, f)); a = 1.; }
    else if (mode == 2) {
        float n = tex(map, i.uv * 2.).r;
        float k = smoothstep(.42, .5, n) * (1. - smoothstep(0., .9, f));
        if (k * a < .02) discard;
        a = saturate(a) * k * .32;
    }
    else if (mode == 3) { float n = tex(map, i.uv * float2(3., 1.)).r; if (n < .34 + a * 1.15) discard; a = 1.; }
    else if (mode == 4) { c *= .6 + .4 * f; a = 1.; }
    else if (mode == 6) {
        float n = tex(map, float2(i.uv.x, i.uv.y - age * .5)).r;
        float n2 = tex(map2, i.uv).r;
        a = saturate(a) * n * n2;
        if (a < .01) discard;
    }
    else { float n = tex(map, float2(i.uv.x * 2., i.uv.y)).r; a = saturate(a * .4) * n; if (a < .02) discard; }
    return float4(tone(c), a);
}
)";

constexpr char decal_hlsl[] = R"(
struct VIn { float3 position : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };
struct VOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VOut vs(VIn i) { VOut o; o.uv = i.uv; o.pos = mul(proj, mul(model_view, float4(i.position, 1.))); return o; }
float4 ps(VOut i) : SV_Target {
    float age = cB_age.w, thr = cE_thr.w;
    float2 p = i.uv * 2. - 1.;
    float r = length(p);
    float n = tex(map, i.uv * 1.3).r;
    float n2 = tex(map, i.uv * .55 + .3).r;
    float m = smoothstep(1., .2, r) + .55 * n2 - .35;
    float k = smoothstep(thr + age * .6, thr + .12 + age * .6, n * .55 + m * .75) * smoothstep(1., .86, r);
    if (k < .02) discard;
    float3 c = lerp(float3(.02, .02, .03), col.rgb, smoothstep(.5, .75, n) * (1. - age));
    return float4(tone(c), k * col.a * (1. - age) * .85);
}
)";

constexpr char trail_hlsl[] = R"(
struct VIn { float3 position : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct VOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : TEXCOORD1; };
VOut vs(VIn i) { VOut o; o.uv = i.uv; o.col = i.col; o.pos = mul(proj, mul(view, float4(i.position, 1.))); return o; }
float4 ps(VOut i) : SV_Target {
    float t = tex(map, i.uv).r, n = tex(map2, float2(i.uv.x * .7 + .2, i.uv.y)).r;
    float m = t * .75 + n * .4;
    float th = clamp(1. - i.col.a * .6, 0., 1.1);
    float k = smoothstep(th, th + .2, m);
    if (k < .02) discard;
    return float4(tone(i.col.rgb), k);
}
)";

ComPtr<ID3DBlob> compile(const std::string& source, const char* entry, const char* target,
                        bool expensive, auto&& create)
{
    ComPtr<ID3DBlob> code, errors;
    HRESULT creation{};
    const HRESULT hr = av::render::shader_cache::compile_checked({source, "raze vfx", entry, target,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3}, &code, &errors, expensive, create, creation);
    if (FAILED(hr)) {
        std::string message = "raze vfx shader";
        if (errors) message += std::string(": ") + static_cast<const char*>(errors->GetBufferPointer());
        throw std::runtime_error(message);
    }
    require(creation, entry);
    return code;
}

std::vector<std::uint8_t> base64(const std::string& text)
{
    static const auto table = [] {
        std::array<int, 256> t{};
        t.fill(-1);
        const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) t[static_cast<unsigned char>(chars[i])] = i;
        return t;
    }();
    std::vector<std::uint8_t> ev_out;
    int bits = 0, value = 0;
    for (const char c : text) {
        const int d = table[static_cast<unsigned char>(c)];
        if (d < 0) continue;
        value = (value << 6) | d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            ev_out.push_back(std::uint8_t((value >> bits) & 0xff));
        }
    }
    return ev_out;
}

struct FrameCB {
    glm::mat4 view, proj, inv_view;
    glm::vec4 cam_pos;
};
struct DrawCB {
    glm::mat4 model_view{1}, normal_mat{1};
    glm::vec4 dyn{}, col{}, cB_age{}, cA_mode{}, cE_thr{}, grid{1, 1, 0, 0};
};
struct SpriteInstance {
    float pos[3], size[4], axis[3], col[4], dyn[4], floor;
};
struct MeshVertex {
    float p[3], n[3], u[2];
};
struct TrailVertex {
    float p[3], u[2], c[4];
};

using V3 = glm::dvec3;

// three Quaternion.setFromUnitVectors
glm::dquat from_unit(V3 a, V3 b)
{
    double r = glm::dot(a, b) + 1;
    V3 axis;
    if (r < 1e-8) {
        r = 0;
        axis = std::abs(a.x) > std::abs(a.z) ? V3{-a.y, a.x, 0} : V3{0, -a.z, a.y};
    } else {
        axis = glm::cross(a, b);
    }
    return glm::normalize(glm::dquat(r, axis.x, axis.y, axis.z));
}

} // namespace

struct RazeVfx::Impl {
    ComPtr<ID3D11Device> device;
    bool ok{};
    bool copycat{}; // copycat-vfx-native-v1
    std::map<std::string, std::vector<Emitter>> S;
    struct MeshGeo { ComPtr<ID3D11Buffer> vb, ib; UINT count{}; };
    std::map<std::string, MeshGeo> meshes;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> tex;
    ComPtr<ID3D11VertexShader> sprite_vs, mesh_vs, decal_vs, trail_vs;
    ComPtr<ID3D11PixelShader> sprite_ps, mesh_ps, decal_ps, trail_ps;
    ComPtr<ID3D11InputLayout> sprite_layout, mesh_layout, trail_layout;
    ComPtr<ID3D11Buffer> frame_cb, draw_cb, quad_vb, quad_ib, plane_vb, plane_ib, trail_vb, trail_ib;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> normal_blend, add_blend;
    ComPtr<ID3D11DepthStencilState> depth_write, depth_read;
    ComPtr<ID3D11RasterizerState> no_cull, decal_raster;

    struct Particle {
        double R[3]{};
        double age{}, life{};
        double x{}, y{}, z{}, vx{}, vy{}, vz{};
        double rot{}, f{};
        double s[3]{};
        double c[3]{};
        double a{}, cam{};
        std::optional<glm::dquat> mr;
        std::optional<V3> o;
    };
    struct State {
        const Emitter* em{};
        std::vector<Particle> p;
        double time{-1}, acc{};
    };
    struct Effect {
        std::string name;
        double t0{}, scale{1};
        bool enemy{};
        std::optional<std::uint64_t> follow;
        std::vector<State> ems;
        bool built{}, done{}, stop{};
        double t{};
        V3 pos{};
        std::optional<V3> last, v;
        glm::dquat q{1, 0, 0, 0};
    };
    std::vector<std::unique_ptr<Effect>> live;
    struct Decal { bool used{}; double t0{}, life{}, grow{}; V3 pos{}; double spin{}; std::array<double, 4> col{}; double thr{}; };
    std::vector<Decal> decals;
    struct TrailPoint { V3 p; double b{}, d{}; V3 v; };
    struct Trail {
        const Emitter* em{};
        std::uint64_t follow{};
        double t0{}, d{};
        bool stop{};
        std::vector<TrailPoint> pts;
    };
    std::vector<Trail> trails;
    std::map<std::uint64_t, V3> follow_now;

    std::optional<V3> follow(std::uint64_t id) const
    {
        const auto it = follow_now.find(id);
        if (it == follow_now.end()) return std::nullopt;
        return it->second;
    }

    void spawn(const std::string& name, V3 pos, double t0, bool enemy, std::optional<std::uint64_t> fol)
    {
        if (!ok || !S.contains(name)) return;
        auto e = std::make_unique<Effect>();
        e->name = name;
        e->t0 = t0;
        e->enemy = enemy;
        e->follow = fol;
        e->pos = pos;
        live.push_back(std::move(e));
    }

    Particle* add(const Emitter& em, Effect& e, State& st, const Particle* at = nullptr, const double* vel = nullptr)
    {
        if (st.p.size() >= 160) return nullptr;
        const auto& f = em.fam;
        Particle p;
        p.R[0] = rnd(); p.R[1] = rnd(); p.R[2] = rnd();
        const double et = std::max(0.0, st.time);
        { const double r[3] = {rnd(), 0, 0}; p.life = orv(one(em.life, et, r, 1), 1e9); }
        { const double r[3] = {rnd(), 0, 0}; p.rot = one(em.rot, 0, r, 0) * PI * 2; }
        p.f = rnd();
        rnd(); rnd(); rnd(); // R2
        if (em.loc.present) {
            const double r[3] = {rnd(), rnd(), rnd()};
            const double* v = ev(em.loc, et, r);
            p.x += v[0]; p.y += v[1]; p.z += v[2];
        }
        if (em.sphere.present) {
            double a, b, c, l;
            do {
                a = rnd() * 2 - 1; b = rnd() * 2 - 1; c = rnd() * 2 - 1;
                l = std::hypot(a, b, c);
            } while (l > 1 || l < .01);
            const double r = one(em.sphere.r, et, nullptr, 0) * (em.sphere.surf ? 1 : std::cbrt(rnd()));
            a *= r / l; b *= r / l; c *= r / l;
            if (!em.sphere.nz) c = std::abs(c);
            if (!em.sphere.nx) a = std::abs(a);
            p.x += a; p.y += b; p.z += c;
            if (em.sphere.vel) {
                const double k = one(em.sphere.vs, et, nullptr, 1);
                p.vx += a * k; p.vy += b * k; p.vz += c * k;
            }
        }
        if (em.vel.present) {
            const double r[3] = {rnd(), rnd(), rnd()};
            const double* v = ev(em.vel, et, r);
            p.vx += v[0]; p.vy += v[1]; p.vz += v[2];
        }
        if (em.radial.present) {
            const double r[3] = {rnd(), 0, 0};
            const double k = one(em.radial, et, r, 0);
            if (truthy(k)) {
                const double l = orv(std::hypot(p.x, p.y, p.z), 1);
                p.vx += p.x / l * k; p.vy += p.y / l * k; p.vz += p.z / l * k;
            }
        }
        if (at) {
            p.x += at->x; p.y += at->y; p.z += at->z;
            if (em.radial.present) {
                const double l = orv(std::hypot(at->x, at->y, at->z), 1);
                const double r[3] = {rnd(), 0, 0};
                const double k = one(em.radial, et, r, 0);
                p.vx = at->x / l * k; p.vy = at->y / l * k; p.vz = at->z / l * k;
            }
            if (vel) { p.vx += vel[0]; p.vy += vel[1]; p.vz += vel[2]; }
        }
        if (em.inherit.present && e.v) {
            const double* k = ev(em.inherit, 0, nullptr);
            p.vx += e.v->x * 100 * k[0]; p.vy += e.v->z * 100 * k[1]; p.vz += e.v->y * 100 * k[2];
        }
        if (em.size.present) {
            const double* sz = ev(em.size, et, p.R);
            p.s[0] = sz[0]; p.s[1] = sz[1]; p.s[2] = sz[2];
            if (em.size.n == 1) p.s[1] = p.s[2] = p.s[0];
        } else {
            p.s[0] = 100; p.s[1] = 0; p.s[2] = 0;
        }
        if (em.sizeScale.present) {
            const double* v = ev(em.sizeScale, 0, nullptr);
            p.s[0] *= v[0]; p.s[1] *= v[1]; p.s[2] *= v[2];
        }
        if (em.col0.present) {
            const double* c0 = ev(em.col0, et, p.R);
            p.c[0] = c0[0]; p.c[1] = c0[1]; p.c[2] = c0[2];
        } else {
            p.c[0] = p.c[1] = p.c[2] = 1;
        }
        p.a = one(em.alpha0, et, p.R, 1);
        { const double r[3] = {rnd(), 0, 0}; p.cam = one(em.cam, 0, r, 0); }
        if (em.meshRot.present || f.m >= 0) {
            double v[3] = {0, 0, 0};
            if (em.meshRot.present) {
                const double r[3] = {rnd(), rnd(), rnd()};
                const double* o = ev(em.meshRot, 0, r);
                v[0] = o[0]; v[1] = o[1]; v[2] = o[2];
            }
            // three Euler(x = roll, y = yaw, z = pitch, 'YXZ'): R = Ry * Rx * Rz
            const double ex = v[0] * 6.2832, ey = v[2] * 6.2832, ez = v[1] * 6.2832;
            p.mr = glm::angleAxis(ey, V3{0, 1, 0}) * glm::angleAxis(ex, V3{1, 0, 0}) * glm::angleAxis(ez, V3{0, 0, 1});
        }
        if (!em.local) p.o = e.pos;
        st.p.push_back(p);
        const std::size_t index = st.p.size() - 1;
        for (const auto& g : em.gen) {
            for (auto& other : e.ems) {
                if (other.em->recv.present && (other.em->recv.name == g || g.empty())) {
                    const double r[3] = {rnd(), 0, 0};
                    const double n = std::round(one(other.em->recv.n, 0, r, 1));
                    const Particle source = st.p[index];
                    for (int i = 0; i < int(n); ++i) add(*other.em, e, other, &source, nullptr);
                }
            }
        }
        return &st.p[index];
    }

    void step(Effect& e, double dt)
    {
        if (e.follow) {
            if (const auto p = follow(*e.follow)) {
                if (!e.last) e.last = e.pos;
                *e.last = e.pos;
                e.pos = *p;
                if (!e.v) e.v = V3{0, 0, 0};
                if (glm::dot(e.pos - *e.last, e.pos - *e.last) > 1e-8) e.v = (e.pos - *e.last) / std::max(1e-3, dt);
            } else {
                e.stop = true;
            }
        }
        e.t += dt;
        bool alive = false;
        const double moved = e.last ? glm::length(e.pos - *e.last) * 100 : 0;
        for (auto& st : e.ems) {
            const auto& em = *st.em;
            const double was = st.time;
            st.time = e.t - em.delay;
            if (st.time < 0) { alive = true; continue; }
            const double dur = em.dur > 0 ? em.dur : 1;
            const bool loop = em.loops == 0;
            const bool inside = !e.stop && (loop || st.time <= dur * std::max(1, em.loops));
            if (inside && !em.ribbon.present) {
                for (const auto& b : em.bursts) {
                    const double T0 = loop && em.dur > 0 ? std::floor(st.time / dur) * dur + b[2] : b[2];
                    if ((was < T0 && st.time >= T0) || (was < 0 && T0 == 0) || (st.time == 0 && T0 == 0)) {
                        const double n = b[1] >= 0 ? b[1] + std::round((b[0] - b[1]) * rnd()) : b[0];
                        for (int i = 0; i < int(n); ++i) add(em, e, st);
                    }
                }
                if (em.rate.present) {
                    const double r[3] = {rnd(), 0, 0};
                    st.acc += one(em.rate, std::min(1.0, st.time / dur), r, 0) * dt;
                    while (st.acc >= 1) {
                        st.acc--;
                        if (!em.from.empty()) {
                            State* L = nullptr;
                            for (auto& q : e.ems) if (q.em->name == em.from) { L = &q; break; }
                            if (L && !L->p.empty()) {
                                const Particle s = L->p[std::size_t(std::floor(rnd() * double(L->p.size())))];
                                const double v[3] = {s.vx * em.fromVel, s.vy * em.fromVel, s.vz * em.fromVel};
                                add(em, e, st, &s, v);
                            }
                        } else {
                            add(em, e, st);
                        }
                    }
                }
                if (em.perUnit.present && moved > 0) {
                    const double r[3] = {rnd(), 0, 0};
                    st.acc += moved / em.perUnit.unit * one(em.perUnit.n, 0, r, 1);
                    int k = int(std::min(8.0, std::floor(st.acc)));
                    st.acc -= std::floor(st.acc);
                    while (k-- > 0) {
                        Particle* p = add(em, e, st);
                        if (p && p->o) { const double u = rnd(); p->o = *e.last + (e.pos - *e.last) * u; }
                    }
                }
                alive = true;
            } else if (inside) {
                alive = true;
            }
            for (std::size_t i = st.p.size(); i-- > 0;) {
                auto& p = st.p[i];
                p.age += dt;
                if (p.age >= p.life || (e.stop && p.life > 1e8)) {
                    st.p.erase(st.p.begin() + std::ptrdiff_t(i));
                    continue;
                }
                if (em.acc.present) {
                    const double* v = ev(em.acc, 0, nullptr);
                    p.vx += v[0] * dt; p.vy += v[1] * dt; p.vz += v[2] * dt;
                }
                if (em.drag.present) {
                    const double k = std::exp(-one(em.drag, p.age / p.life, p.R, 0) * dt);
                    p.vx *= k; p.vy *= k; p.vz *= k;
                }
                double k = 1;
                if (em.velLife.present && em.velLife.k.empty() && em.velLife.t.size() > 1)
                    k = ev(em.velLife, p.age / p.life, nullptr)[0];
                p.x += p.vx * dt * k; p.y += p.vy * dt * k; p.z += p.vz * dt * k;
                alive = true;
            }
        }
        if (!alive) e.done = true;
    }

    // draw output
    struct SpriteBatch {
        Family fam;
        std::vector<SpriteInstance> items;
        ComPtr<ID3D11Buffer> vb;
    };
    std::map<std::string, SpriteBatch> batches;
    struct MeshItem {
        const Family* fam{};
        const MeshGeo* geo{};
        glm::dmat4 model{1};
        DrawCB cb;
        double depth{};
    };
    std::vector<MeshItem> mesh_items;

    void collect(Effect& e, const V3& cam)
    {
        for (auto& st : e.ems) {
            const auto& em = *st.em;
            const auto& f = em.fam;
            if (!f.valid || f.ribbon || f.decal) continue;
            const std::array<double, 3>* team = em.team ? &(*em.team)[e.enemy ? 1 : 0] : nullptr;
            for (auto& p : st.p) {
                const double t = p.age / p.life;
                double sx = p.s[0], sy = orv(p.s[1], p.s[0]), sz = orv(p.s[2], p.s[0]);
                for (const auto& d : em.sizeLife) {
                    const double* v = ev(d, t, nullptr);
                    sx *= v[0];
                    sy *= orv(orv(v[1], d.n == 1 ? v[0] : 0), v[0]);
                    sz *= orv(v[2], v[0]);
                }
                double r = p.c[0], g = p.c[1], b = p.c[2], a = p.a;
                if (em.col.present) { const double* v = ev(em.col, t, p.R); r = v[0]; g = v[1]; b = v[2]; }
                if (em.alpha.present) a = one(em.alpha, t, p.R, 1);
                if (em.alphaScale.present) a *= one(em.alphaScale, t, p.R, 1);
                if (team) {
                    if (f.s == 2) {
                        const double k = std::min(1.0, r / 25);
                        r = (*team)[0] * k; g = (*team)[1] * k; b = (*team)[2] * k;
                    } else {
                        r *= (*team)[0]; g *= (*team)[1]; b *= (*team)[2];
                    }
                }
                const double scale = e.scale;
                V3 v0 = e.q * V3{p.x * C, p.z * C, p.y * C};
                v0 = v0 * scale + (p.o ? *p.o : e.pos);
                const double k = C * scale;
                if (f.s >= 0) {
                    auto& B = batches[f.key];
                    B.fam = f;
                    if (int(B.items.size()) >= MAX) continue;
                    SpriteInstance s{};
                    s.pos[0] = float(v0.x); s.pos[1] = float(v0.y); s.pos[2] = float(v0.z);
                    const bool square = em.align.empty() || em.align == "Square" || em.align == "FacingCameraDistanceBlend";
                    s.size[0] = float(sx * k); s.size[1] = float((square ? sx : sy) * k);
                    s.size[2] = float(p.rot); s.size[3] = float(p.cam * k);
                    if (em.align == "Velocity") {
                        V3 v1 = e.q * V3{p.vx, p.vz, p.vy};
                        if (glm::dot(v1, v1) < 1) v1 = {0, 1, 0};
                        v1 = glm::normalize(v1);
                        s.axis[0] = float(v1.x); s.axis[1] = float(v1.y); s.axis[2] = float(v1.z);
                    }
                    s.col[0] = float(r); s.col[1] = float(g); s.col[2] = float(b); s.col[3] = float(a);
                    s.floor = e.follow ? -999.f : float(e.pos.y - .08);
                    std::array<double, 4> dy{p.f, 1, 0, 0};
                    if (f.s == 2) dy = {p.f, f.op, t * .5, 0};
                    else if (f.s == 6) dy = {p.f, 1, t, 0};
                    else if (f.s == 3) dy = {std::floor(p.f * 3), 0, 0, em.pivot ? (*em.pivot)[1] : 0};
                    else if (f.s == 5) dy = {f.rndSub ? std::floor(p.f * f.grid[0] * f.grid[1])
                                                      : std::min(8.0, one(em.subIdx, t, p.R, t * 8)), 0, 0, 0};
                    for (int c = 0; c < 4; ++c) s.dyn[c] = float(dy[std::size_t(c)]);
                    B.items.push_back(s);
                } else {
                    const auto geo = meshes.find(em.mesh);
                    if (geo == meshes.end()) continue;
                    V3 position = v0;
                    glm::dquat quat{1, 0, 0, 0};
                    if (em.align == "TypeSpecific" || f.m == 0 || f.m == 1) {
                        V3 v1 = cam - v0;
                        const double l = orv(glm::length(v1), 1);
                        v1 *= 1 / l;
                        quat = from_unit(V3{1, 0, 0}, v1);
                        quat = quat * glm::angleAxis(p.rot, V3{1, 0, 0});
                        if (truthy(p.cam)) position += v1 * std::min(p.cam * k, l * .5);
                    } else {
                        quat = e.q * p.mr.value_or(glm::dquat{1, 0, 0, 0});
                    }
                    const V3 sc = V3{std::max(1e-4, sx), std::max(1e-4, sz), std::max(1e-4, sy)} * scale;
                    MeshItem item;
                    item.fam = &f;
                    item.geo = &geo->second;
                    item.model = glm::translate(glm::dmat4{1}, position) * glm::mat4_cast(quat) * glm::scale(glm::dmat4{1}, sc);
                    double dx = 0;
                    if (!em.dyn.empty() && f.m == 1) {
                        const double d0 = one(em.dyn[0], t, p.R, 0);
                        const double d1 = em.dyn.size() > 1 ? one(em.dyn[1], t, p.R, 1) : 1;
                        dx = std::min(1.8, std::abs(d0 * d1) * C) / std::max(.05, sx);
                    }
                    auto& cb = item.cb;
                    cb.dyn = {float(dx), 0, 0, 0};
                    glm::dvec4 colv{r, g, b, a};
                    glm::dvec3 cB{r * .12, g * .12, b * .12};
                    if (f.m == 0) {
                        colv = {std::min(r, 20.0), std::min(g, 20.0), std::min(b, 20.0), a};
                        if (team)
                            colv = {std::min(6.0, (*team)[0] * .06 + .2), std::min(6.0, (*team)[1] * .02 + .01),
                                    std::min(6.0, (*team)[2] * .02 + .01), a};
                        cB = {.02, .005, .01};
                    } else if (f.m == 1) {
                        const std::array<double, 3> h = team ? *team : std::array<double, 3>{r, g, b};
                        const double l = std::max({h[0], h[1], h[2], .01});
                        colv = {h[0] / l * 2.5, h[1] / l * 2.5, h[2] / l * 2.5, 1};
                        cB = {.02, .004, .012};
                    }
                    cb.col = glm::vec4(colv);
                    cb.cB_age = {float(cB.x), float(cB.y), float(cB.z), float(t)};
                    cb.cA_mode = {0, 0, 0, float(f.m)};
                    item.depth = glm::length(position - cam);
                    mesh_items.push_back(item);
                }
            }
        }
    }

    ID3D11ShaderResourceView* texture(const std::string& name) const
    {
        const auto it = tex.find(name);
        return it == tex.end() ? nullptr : it->second.Get();
    }
};

namespace {

std::string read_text(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + av::path_text(path));
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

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
    ComPtr<ID3D11Buffer> ev_out;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &ev_out), "buffer");
    return ev_out;
}

void upload(ID3D11DeviceContext* context, ID3D11Buffer* b, const void* data, std::size_t bytes)
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, data, bytes);
    context->Unmap(b, 0);
}

} // namespace

RazeVfx::RazeVfx(ID3D11Device* device, const std::filesystem::path& dir, bool copycat) : impl_(std::make_unique<Impl>())
{
    auto& I = *impl_;
    I.device = device;
    I.copycat = copycat;
    try {
        const auto file = json::parse(read_text(dir / "systems.json"));
        const auto& systems = copycat ? file.at("systems") : file;
        for (const auto& item : systems.items()) {
            auto& list = I.S[item.key()];
            for (const auto& e : item.value()) {
                list.push_back(parse_emitter(e));
                if (copycat) list.back().fam = stored_family(e.contains("fam") ? e.at("fam") : json());
            }
        }
        const auto meshes = json::parse(read_text(dir / "meshes.json"));
        for (const auto& item : meshes.items()) {
            const auto p = base64(item.value().at("p").get<std::string>());
            const auto n = base64(item.value().at("n").get<std::string>());
            const auto u = base64(item.value().at("u").get<std::string>());
            const auto i = base64(item.value().at("i").get<std::string>());
            const std::size_t count = p.size() / 12;
            std::vector<MeshVertex> v(count);
            for (std::size_t k = 0; k < count; ++k) {
                std::memcpy(v[k].p, p.data() + k * 12, 12);
                if (n.size() >= (k + 1) * 12) std::memcpy(v[k].n, n.data() + k * 12, 12);
                if (u.size() >= (k + 1) * 8) std::memcpy(v[k].u, u.data() + k * 8, 8);
            }
            Impl::MeshGeo geo;
            geo.vb = buffer(device, UINT(v.size() * sizeof(MeshVertex)), D3D11_BIND_VERTEX_BUFFER, v.data(), false);
            geo.ib = buffer(device, UINT(i.size()), D3D11_BIND_INDEX_BUFFER, i.data(), false);
            geo.count = UINT(i.size() / 2);
            I.meshes.emplace(item.key(), std::move(geo));
        }
        std::vector<std::string> names{"CoreBoom", "SoftCloud", "SharpCloud", "Wraith_4Xtile92_Grayscale",
                               "Wraith_4Xtile90_blur_Grayscale", "muzzleflash_spikes_1x3_TEX",
                               "D_Flare_Horizontal_Long", "wraith_ribbon_pan_dissolve", "Clouds_TEX",
                               "WindBlast_TFX_Grayscale", "electric_spark_Grayscale"};
        if (copycat) {
            names.clear();
            for (const auto& n : file.at("textures")) names.push_back(n.get<std::string>());
        }
        ComPtr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        for (const auto& name : names) {
            const auto file = dir / (name + ".png");
            const auto bytes = av::assets::read_asset_bytes(file);
            const auto image = av::assets::decode_image(bytes, file.filename().string(), av::assets::ImageUsage::linear);
            const auto& mip = image.mips.front();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = mip.width;
            desc.Height = mip.height;
            desc.MipLevels = 0;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; // NoColorSpace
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
        }

        const std::string common = common_hlsl;
        const auto make = [&](const char* body, ComPtr<ID3D11VertexShader>& vs, ComPtr<ID3D11PixelShader>& ps) {
            const auto src = common + body;
            auto v = compile(src, "vs", "vs_5_0", false, [&](ID3DBlob* b) {
                return device->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr,
                                                   vs.ReleaseAndGetAddressOf());
            });
            compile(src, "ps", "ps_5_0", body == sprite_hlsl || body == mesh_hlsl, [&](ID3DBlob* b) {
                return device->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr,
                                                  ps.ReleaseAndGetAddressOf());
            });
            return v;
        };
        const auto sv = make(sprite_hlsl, I.sprite_vs, I.sprite_ps);
        const D3D11_INPUT_ELEMENT_DESC sprite_layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"IPOS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, offsetof(SpriteInstance, pos), D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"ISIZE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(SpriteInstance, size), D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"IAXIS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, offsetof(SpriteInstance, axis), D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"ICOL", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(SpriteInstance, col), D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"IDYN", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(SpriteInstance, dyn), D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"IFLOOR", 0, DXGI_FORMAT_R32_FLOAT, 1, offsetof(SpriteInstance, floor), D3D11_INPUT_PER_INSTANCE_DATA, 1},
        };
        require(device->CreateInputLayout(sprite_layout, 8, sv->GetBufferPointer(), sv->GetBufferSize(), &I.sprite_layout),
                "sprite layout");
        const auto mv = make(mesh_hlsl, I.mesh_vs, I.mesh_ps);
        const D3D11_INPUT_ELEMENT_DESC mesh_layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        require(device->CreateInputLayout(mesh_layout, 3, mv->GetBufferPointer(), mv->GetBufferSize(), &I.mesh_layout),
                "mesh layout");
        make(decal_hlsl, I.decal_vs, I.decal_ps);
        const auto tv = make(trail_hlsl, I.trail_vs, I.trail_ps);
        const D3D11_INPUT_ELEMENT_DESC trail_layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        require(device->CreateInputLayout(trail_layout, 3, tv->GetBufferPointer(), tv->GetBufferSize(), &I.trail_layout),
                "trail layout");

        I.frame_cb = buffer(device, sizeof(FrameCB), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        I.draw_cb = buffer(device, sizeof(DrawCB), D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
        const float quad[] = {-.5f, -.5f, 0, 0, 0, .5f, -.5f, 0, 1, 0, .5f, .5f, 0, 1, 1, -.5f, .5f, 0, 0, 1};
        I.quad_vb = buffer(device, sizeof(quad), D3D11_BIND_VERTEX_BUFFER, quad, false);
        const std::uint16_t qi[] = {0, 1, 2, 0, 2, 3};
        I.quad_ib = buffer(device, sizeof(qi), D3D11_BIND_INDEX_BUFFER, qi, false);
        // PlaneGeometry(1, 1): (-.5,.5) uv(0,1), (.5,.5) uv(1,1), (-.5,-.5) uv(0,0), (.5,-.5) uv(1,0)
        const MeshVertex plane[] = {{{-.5f, .5f, 0}, {0, 0, 1}, {0, 1}}, {{.5f, .5f, 0}, {0, 0, 1}, {1, 1}},
                                    {{-.5f, -.5f, 0}, {0, 0, 1}, {0, 0}}, {{.5f, -.5f, 0}, {0, 0, 1}, {1, 0}}};
        I.plane_vb = buffer(device, sizeof(plane), D3D11_BIND_VERTEX_BUFFER, plane, false);
        const std::uint16_t pi[] = {0, 2, 1, 2, 3, 1};
        I.plane_ib = buffer(device, sizeof(pi), D3D11_BIND_INDEX_BUFFER, pi, false);
        I.trail_vb = buffer(device, UINT(RN * 2 * sizeof(TrailVertex)), D3D11_BIND_VERTEX_BUFFER, nullptr, true);
        std::vector<std::uint16_t> ti;
        for (int i = 0; i < RN - 1; ++i) {
            const auto a = std::uint16_t(i * 2);
            ti.insert(ti.end(), {a, std::uint16_t(a + 1), std::uint16_t(a + 2), std::uint16_t(a + 1),
                                 std::uint16_t(a + 3), std::uint16_t(a + 2)});
        }
        I.trail_ib = buffer(device, UINT(ti.size() * 2), D3D11_BIND_INDEX_BUFFER, ti.data(), false);

        D3D11_SAMPLER_DESC s{};
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        s.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&s, &I.sampler), "sampler");
        D3D11_BLEND_DESC b{};
        b.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
        require(device->CreateBlendState(&b, &I.normal_blend), "blend");
        b.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
        b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        require(device->CreateBlendState(&b, &I.add_blend), "blend");
        D3D11_DEPTH_STENCIL_DESC d{};
        d.DepthEnable = TRUE;
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        d.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        require(device->CreateDepthStencilState(&d, &I.depth_write), "depth");
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        require(device->CreateDepthStencilState(&d, &I.depth_read), "depth");
        D3D11_RASTERIZER_DESC r{};
        r.FillMode = D3D11_FILL_SOLID;
        r.CullMode = D3D11_CULL_NONE;
        r.DepthClipEnable = TRUE;
        require(device->CreateRasterizerState(&r, &I.no_cull), "raster");
        r.DepthBias = -400;            // polygonOffset(-2, -4)
        r.SlopeScaledDepthBias = -2.f;
        require(device->CreateRasterizerState(&r, &I.decal_raster), "raster");
        I.ok = true;
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, std::string("Raze effects off: ") + e.what());
    }
}

RazeVfx::~RazeVfx() = default;

bool RazeVfx::ready() const { return impl_->ok; }

void RazeVfx::satchel_boom(Vec pos, double t0, bool enemy, bool armed)
{
    auto& I = *impl_;
    I.spawn(armed ? "armed" : enemy ? "unarmedEnemy" : "unarmed", V3{pos[0], pos[1], pos[2]}, t0, enemy, std::nullopt);
    if (pos[1] < .35f)
        I.decals.push_back({true, t0 + .1, 3, 5, V3{pos[0], std::max(0.0, double(pos[1]) - .06), pos[2]}, rnd() * 6.28,
                            {.067, .495, .35, 1}, .58});
}

void RazeVfx::rocket_boom(Vec pos, double t0, bool enemy)
{
    auto& I = *impl_;
    I.spawn("rocketBlast", V3{pos[0], pos[1], pos[2]}, t0, enemy, std::nullopt);
    if (pos[1] < .4f)
        I.decals.push_back({true, t0 + .15, 3, 9.5, V3{pos[0], std::max(0.0, double(pos[1]) - .02), pos[2]},
                            rnd() * 6.28, {7, 1, 0, 1}, .44});
}

void RazeVfx::rocket(std::uint64_t id, double t0, bool enemy)
{
    auto& I = *impl_;
    const auto p = I.follow(id);
    if (!p) return;
    const std::string name = enemy ? "rocketTrailEnemy" : "rocketTrail";
    I.spawn(name, *p, t0, enemy, id);
    if (I.S.contains(name))
        for (const auto& em : I.S.at(name))
            if (em.ribbon.present) I.trails.push_back({&em, id, t0, 0, false, {}});
}

void RazeVfx::led(std::uint64_t id, double t0, bool enemy)
{
    auto& I = *impl_;
    if (const auto p = I.follow(id)) I.spawn(enemy ? "ledEnemy" : "ledAlly", *p, t0, enemy, id);
}

void RazeVfx::cast(Vec pos, Vec dir, double t0, bool enemy)
{
    auto& I = *impl_;
    const std::size_t before = I.live.size();
    I.spawn("cast", V3{pos[0], pos[1], pos[2]}, t0, enemy, std::nullopt);
    if (I.live.size() == before) return;
    auto& e = *I.live.back();
    e.scale = .4; // the ring's scale on the barrel is not in the files (web)
    const glm::dvec3 d = glm::dvec3(dir[0], dir[1], dir[2]);
    if (glm::length(d) > 1e-6) e.q = glm::dquat(glm::dvec3(0, 1, 0), glm::normalize(d));
}

void RazeVfx::boost(Vec pos, double t0, bool enemy)
{
    impl_->spawn("boost", V3{pos[0], pos[1], pos[2]}, t0, enemy, std::nullopt);
}

void RazeVfx::set_follow(std::uint64_t id, Vec pos) { impl_->follow_now[id] = V3{pos[0], pos[1], pos[2]}; }

void RazeVfx::play(const std::string& name, Vec pos, double t0, bool enemy, std::optional<std::uint64_t> follow)
{
    auto& I = *impl_;
    if (!I.ok || !I.S.contains(name)) return;
    const auto& list = I.S.at(name);
    const V3 at{pos[0], pos[1], pos[2]};
    if (std::ranges::any_of(list, [](const Emitter& e) { return e.fam.valid && !e.fam.ribbon && !e.ribbon.present; }))
        I.spawn(name, at, t0, enemy, follow);
    if (follow)
        for (const auto& em : list)
            if (em.ribbon.present && em.fam.valid) I.trails.push_back({&em, *follow, t0, 0, false, {}});
}

void RazeVfx::clear()
{
    auto& I = *impl_;
    I.live.clear();
    I.decals.clear();
    I.trails.clear();
    I.follow_now.clear();
}

void RazeVfx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                   unsigned width, unsigned height, const av::MapCamera& camera, double now)
{
    auto& I = *impl_;
    if (!I.ok || !width || !height) {
        I.follow_now.clear();
        return;
    }
    // Camera, same projection as the map pass.
    const auto f = av::map_forward(camera.yaw, camera.pitch);
    const glm::dvec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    glm::dmat4 view = glm::lookAtRH(eye, eye + glm::dvec3{f[0], f[1], f[2]}, glm::dvec3{0, 1, 0});
    if (camera.roll != 0.f) view = glm::rotate(glm::dmat4{1}, double(camera.roll), glm::dvec3{0, 0, 1}) * view;
    const double tan_y = std::tan(double(camera.fov_16_9) * (PI / 360)) * 9 / 16;
    const glm::dmat4 proj = glm::perspectiveRH_ZO(std::atan(tan_y) * 2, double(width) / double(height),
                                                  double(camera_near), double(camera_far));

    // update(now)
    for (auto& b : I.batches) b.second.items.clear();
    I.mesh_items.clear();
    for (std::size_t i = I.live.size(); i-- > 0;) {
        auto& e = *I.live[i];
        if (!e.built) {
            e.built = true;
            for (const auto& em : I.S.at(e.name))
                if (em.fam.valid && !(I.copycat && em.fam.ribbon)) e.ems.push_back({&em, {}, -1, 0});
        }
        const double target_t = now - e.t0;
        if (target_t < -.05 || (target_t > 12 && !e.follow)) {
            I.live.erase(I.live.begin() + std::ptrdiff_t(i));
            continue;
        }
        int guard = 0;
        while (target_t - e.t > 1e-4 && guard++ < 24) I.step(e, std::min(1.0 / 60, target_t - e.t));
        if (target_t - e.t > 0) e.t = target_t;
        if (e.done && e.t > .3) {
            I.live.erase(I.live.begin() + std::ptrdiff_t(i));
            continue;
        }
        I.collect(e, eye);
    }

    FrameCB frame{glm::mat4(view), glm::mat4(proj), glm::mat4(glm::inverse(view)), glm::vec4(glm::vec3(eye), 1)};
    upload(context, I.frame_cb.Get(), &frame, sizeof(frame));
    context->OMSetRenderTargets(1, &target, depth);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(I.no_cull.Get());
    ID3D11Buffer* cbs[] = {I.frame_cb.Get(), I.draw_cb.Get()};
    context->VSSetConstantBuffers(0, 2, cbs);
    context->PSSetConstantBuffers(0, 2, cbs);
    context->PSSetSamplers(0, 1, I.sampler.GetAddressOf());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const auto bind_maps = [&](ID3D11ShaderResourceView* a, ID3D11ShaderResourceView* b) {
        ID3D11ShaderResourceView* maps[] = {a, b};
        context->PSSetShaderResources(0, 2, maps);
    };
    const auto draw_mesh = [&](const Impl::MeshItem& m) {
        const auto& f = *m.fam;
        DrawCB cb = m.cb;
        const glm::dmat4 mv = view * m.model;
        cb.model_view = glm::mat4(mv);
        cb.normal_mat = glm::mat4(glm::transpose(glm::inverse(glm::dmat3(mv))));
        upload(context, I.draw_cb.Get(), &cb, sizeof(cb));
        context->IASetInputLayout(I.mesh_layout.Get());
        context->VSSetShader(I.mesh_vs.Get(), nullptr, 0);
        context->PSSetShader(I.mesh_ps.Get(), nullptr, 0);
        if (I.copycat)
            bind_maps(I.texture(f.tex), f.tex2.empty() ? I.texture("00_White_DIFF") : I.texture(f.tex2));
        else
            bind_maps(f.tex.empty() ? I.texture("CoreBoom") : I.texture(f.tex), nullptr);
        if (f.opaque) {
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(I.depth_write.Get(), 0);
        } else {
            context->OMSetBlendState(f.add ? I.add_blend.Get() : I.normal_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(I.depth_read.Get(), 0);
        }
        const UINT stride = sizeof(MeshVertex), offset = 0;
        context->IASetVertexBuffers(0, 1, m.geo->vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(m.geo->ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(m.geo->count, 0, 0);
    };

    // Opaque meshes first (three's opaque list: renderOrder, then near to far).
    std::vector<const Impl::MeshItem*> opaque, transparent_mesh;
    for (const auto& m : I.mesh_items) (m.fam->opaque ? opaque : transparent_mesh).push_back(&m);
    std::stable_sort(opaque.begin(), opaque.end(), [](auto* a, auto* b) {
        return a->fam->order != b->fam->order ? a->fam->order < b->fam->order : a->depth < b->depth;
    });
    for (const auto* m : opaque) draw_mesh(*m);

    // Transparent list: decals (5), trails (7), sprite batches and meshes by renderOrder.
    struct Item { int order; double depth; int kind; const void* ptr; };
    std::vector<Item> items;
    for (auto& d : I.decals) if (d.used) items.push_back({5, 0, 0, &d});
    for (auto& t : I.trails) items.push_back({7, 0, 1, &t});
    for (auto& [key, b] : I.batches) if (!b.items.empty()) items.push_back({b.fam.order, 0, 2, &b});
    for (const auto* m : transparent_mesh) items.push_back({m->fam->order, m->depth, 3, m});
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.order != b.order ? a.order < b.order : a.depth > b.depth;
    });

    for (const auto& item : items) {
        if (item.kind == 0) {
            auto& d = *const_cast<Impl::Decal*>(static_cast<const Impl::Decal*>(item.ptr));
            const double a = (now - d.t0) / d.life;
            if (a >= 1 || a < -1) { d.used = false; continue; }
            if (a < 0) continue;
            const double g = d.grow * (.6 + .4 * std::min(1.0, std::max(0.0, (now - d.t0) / .09)));
            const glm::dquat q = from_unit(glm::dvec3{0, 0, 1}, glm::dvec3{0, 1, 0}) *
                                 glm::angleAxis(d.spin, glm::dvec3{0, 0, 1});
            const glm::dmat4 model = glm::translate(glm::dmat4{1}, d.pos + glm::dvec3{0, .015, 0}) *
                                     glm::mat4_cast(q) * glm::scale(glm::dmat4{1}, glm::dvec3{g, g, 1});
            DrawCB cb;
            cb.model_view = glm::mat4(view * model);
            cb.col = glm::vec4(glm::dvec4(d.col[0], d.col[1], d.col[2], d.col[3]));
            cb.cB_age = {0, 0, 0, float(std::max(0.0, a))};
            cb.cE_thr = {0, 0, 0, float(d.thr)};
            upload(context, I.draw_cb.Get(), &cb, sizeof(cb));
            context->RSSetState(I.decal_raster.Get());
            context->IASetInputLayout(I.mesh_layout.Get());
            context->VSSetShader(I.decal_vs.Get(), nullptr, 0);
            context->PSSetShader(I.decal_ps.Get(), nullptr, 0);
            bind_maps(I.texture("Wraith_4Xtile92_Grayscale"), nullptr);
            context->OMSetBlendState(I.normal_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(I.depth_read.Get(), 0);
            const UINT stride = sizeof(MeshVertex), offset = 0;
            context->IASetVertexBuffers(0, 1, I.plane_vb.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(I.plane_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexed(6, 0, 0);
            context->RSSetState(I.no_cull.Get());
        } else if (item.kind == 1) {
            auto& r = *const_cast<Impl::Trail*>(static_cast<const Impl::Trail*>(item.ptr));
            // stepTrail(r, now)
            const auto& em = *r.em;
            std::optional<V3> p = r.stop ? std::nullopt : I.follow(r.follow);
            if (!p) r.stop = true;
            const double life = one(em.life, 0, nullptr, .6);
            if (p) {
                const double l = r.pts.empty() ? 9 : glm::length(*p - r.pts.back().p);
                const double unit = em.perUnit.present && truthy(em.perUnit.unit) ? em.perUnit.unit : 200;
                if (l > std::min(.6, unit * C * .3)) {
                    r.d += r.pts.empty() ? 0 : l;
                    V3 k{0, 0, 0};
                    if (em.vel.present) {
                        const double R[3] = {rnd(), rnd(), rnd()};
                        const double* v = ev(em.vel, 0, R);
                        k = {v[0], v[1], v[2]};
                    }
                    r.pts.push_back({*p, now, r.d, V3{k.x * C, k.z * C, k.y * C}});
                    if (int(r.pts.size()) > RN - 1) r.pts.erase(r.pts.begin());
                }
            }
            while (!r.pts.empty() && now - r.pts.front().b > life) r.pts.erase(r.pts.begin());
            std::vector<Impl::TrailPoint> list = r.pts;
            if (p && !r.pts.empty()) list.push_back({*p, now, r.d + .01, V3{0, 0, 0}});
            const int n = int(list.size());
            if (n < 2) continue;
            std::vector<TrailVertex> verts(std::size_t(n) * 2);
            for (int i = 0; i < n; ++i) {
                const auto& a = list[std::size_t(i)];
                const auto& q = list[std::size_t(std::min(n - 1, i + 1))];
                const auto& o = list[std::size_t(std::max(0, i - 1))];
                const double t = std::min(1.0, (now - a.b) / life);
                const V3 tan = q.p - o.p, c = eye - a.p;
                const V3 nn = glm::cross(tan, c);
                const double l = orv(glm::length(nn), 1);
                double w = one(em.size, 0, nullptr, 30) * C * .5;
                for (const auto& d : em.sizeLife) w *= ev(d, t, nullptr)[0];
                const double drift = t * t * life * .18;
                const V3 x = a.p + a.v * drift;
                const double u = a.d / ((truthy(em.ribbon.tile) ? em.ribbon.tile : 600) * C);
                double R = 1, G = 1, B = 1;
                if (em.col.present) { const double* cc = ev(em.col, t, nullptr); R = cc[0]; G = cc[1]; B = cc[2]; }
                const double al = one(em.alpha, t, nullptr, 1);
                const V3 side = nn / l * w;
                for (int s = 0; s < 2; ++s) {
                    auto& v = verts[std::size_t(i * 2 + s)];
                    const V3 pos = s == 0 ? x + side : x - side;
                    v.p[0] = float(pos.x); v.p[1] = float(pos.y); v.p[2] = float(pos.z);
                    v.u[0] = float(u); v.u[1] = float(s);
                    v.c[0] = float(R); v.c[1] = float(G); v.c[2] = float(B); v.c[3] = float(al);
                }
            }
            upload(context, I.trail_vb.Get(), verts.data(), verts.size() * sizeof(TrailVertex));
            context->IASetInputLayout(I.trail_layout.Get());
            context->VSSetShader(I.trail_vs.Get(), nullptr, 0);
            context->PSSetShader(I.trail_ps.Get(), nullptr, 0);
            const auto& F = em.fam;
            bind_maps(F.tex.empty() ? I.texture("wraith_ribbon_pan_dissolve") : I.texture(F.tex),
                      F.tex2.empty() ? I.texture("Clouds_TEX") : I.texture(F.tex2));
            context->OMSetBlendState(F.add ? I.add_blend.Get() : I.normal_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(I.depth_read.Get(), 0);
            const UINT stride = sizeof(TrailVertex), offset = 0;
            context->IASetVertexBuffers(0, 1, I.trail_vb.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(I.trail_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexed(UINT((n - 1) * 6), 0, 0);
        } else if (item.kind == 2) {
            auto& b = *const_cast<Impl::SpriteBatch*>(static_cast<const Impl::SpriteBatch*>(item.ptr));
            if (!b.vb) b.vb = buffer(I.device.Get(), UINT(MAX * sizeof(SpriteInstance)), D3D11_BIND_VERTEX_BUFFER, nullptr, true);
            upload(context, b.vb.Get(), b.items.data(), b.items.size() * sizeof(SpriteInstance));
            const auto& f = b.fam;
            DrawCB cb;
            cb.cA_mode = {float(f.cA[0]), float(f.cA[1]), float(f.cA[2]), float(f.s)};
            cb.cE_thr = {float(f.cE[0]), float(f.cE[1]), float(f.cE[2]), 0};
            cb.grid = {float(f.grid[0]), float(f.grid[1]), 0, 0};
            upload(context, I.draw_cb.Get(), &cb, sizeof(cb));
            context->IASetInputLayout(I.sprite_layout.Get());
            context->VSSetShader(I.sprite_vs.Get(), nullptr, 0);
            context->PSSetShader(I.sprite_ps.Get(), nullptr, 0);
            bind_maps(f.tex.empty() ? nullptr : I.texture(f.tex), f.tex2.empty() ? nullptr : I.texture(f.tex2));
            context->OMSetBlendState(f.add ? I.add_blend.Get() : I.normal_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(I.depth_read.Get(), 0);
            ID3D11Buffer* vbs[] = {I.quad_vb.Get(), b.vb.Get()};
            const UINT strides[] = {20, sizeof(SpriteInstance)}, offsets[] = {0, 0};
            context->IASetVertexBuffers(0, 2, vbs, strides, offsets);
            context->IASetIndexBuffer(I.quad_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexedInstanced(6, UINT(b.items.size()), 0, 0, 0);
        } else {
            draw_mesh(*static_cast<const Impl::MeshItem*>(item.ptr));
        }
    }
    std::erase_if(I.trails, [](const Impl::Trail& r) { return r.stop && r.pts.size() < 2; });
    std::erase_if(I.decals, [](const Impl::Decal& d) { return !d.used; });

    ID3D11Buffer* none[2]{};
    const UINT zero[2]{};
    context->IASetVertexBuffers(0, 2, none, zero, zero);
    ID3D11ShaderResourceView* no_srv[2]{};
    context->PSSetShaderResources(0, 2, no_srv);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
    I.follow_now.clear();
}

} // namespace aimval
