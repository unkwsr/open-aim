#include "agent_smoke.hpp"

// agent-smoke-v1. Ports of the web smoke renderer, CnrSARj_.js @ original/app/site/next/js:
//   uC (mulberry32), AE/kF/HA/tA (distributions), Cw/Sg (rotations), gE (sub-uv), RF (spawn),
//   xF (update), XC (spawn into world), LF (emitter step), dF (system), VF (mesh particles),
//   WF/bF (sprites), gf (one smoke cloud), JF (UE View uniform block), vf (frame render).
// The web smoke-<agent>-<team>.json materials are GLSL made from the game's DXBC; tools/smoke_hlsl.py
// turns them into HLSL bytecode. Drawn like the web's fallback path (u_encode = 1): straight into the
// 8-bit scene target with hardware depth, translucent layers blended there.

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using json = nlohmann::json;
constexpr double pi = std::numbers::pi;
constexpr double tau = pi * 2;          // dw
constexpr double degrees = pi / 180;    // Nw
constexpr double sim_step = 1.0 / 60;   // qF
constexpr double gone_pad = 6;          // _F
constexpr float near_cm = 10;           // DB
constexpr float camera_near = .1f, camera_far = 200.f;

void require(HRESULT result, const char* what)
{
    if (FAILED(result)) throw std::runtime_error(std::string("agent smoke: ") + what);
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
    std::vector<std::uint8_t> out;
    out.reserve(text.size() * 3 / 4);
    int bits = 0, value = 0;
    for (const char c : text) {
        const int d = table[static_cast<unsigned char>(c)];
        if (d < 0) continue;
        value = (value << 6) | d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((value >> bits) & 0xff));
        }
    }
    return out;
}

// --- distributions (HA / tA) ---------------------------------------------------------------

struct Key {
    double t{}, v{};
    std::string interp;
    double arrive{}, leave{};
};

struct Dist {
    bool present{};
    std::optional<double> c;
    std::optional<std::array<double, 3>> c3;
    std::vector<Key> curve;
    std::vector<double> v;
    std::optional<int> st;
    int sub{}, op{}, n{}, lock{};
    double ts{}, tb{};
};

Dist parse_dist(const json& j)
{
    Dist d;
    if (!j.is_object()) return d;
    d.present = true;
    if (const auto it = j.find("c"); it != j.end() && it->is_number()) d.c = it->get<double>();
    if (const auto it = j.find("c3"); it != j.end() && it->is_array() && it->size() >= 3)
        d.c3 = std::array<double, 3>{(*it)[0].get<double>(), (*it)[1].get<double>(), (*it)[2].get<double>()};
    if (const auto it = j.find("curve"); it != j.end() && it->is_array()) {
        for (const auto& k : *it) {
            Key key;
            key.t = k.at(0).get<double>();
            key.v = k.at(1).get<double>();
            if (k.size() > 2 && k[2].is_string()) key.interp = k[2].get<std::string>();
            if (k.size() > 3 && k[3].is_number()) key.arrive = k[3].get<double>();
            if (k.size() > 4 && k[4].is_number()) key.leave = k[4].get<double>();
            d.curve.push_back(key);
        }
    }
    if (const auto it = j.find("v"); it != j.end() && it->is_array())
        for (const auto& x : *it) d.v.push_back(x.is_number() ? x.get<double>() : std::nan(""));
    if (const auto it = j.find("st"); it != j.end() && it->is_number()) d.st = it->get<int>();
    d.sub = j.value("sub", 0);
    d.op = j.value("op", 0);
    d.n = j.value("n", 0);
    d.lock = j.value("lock", 0);
    d.ts = j.value("ts", 0.0);
    d.tb = j.value("tb", 0.0);
    return d;
}

struct Rng {
    std::uint32_t g{};
    explicit Rng(std::uint32_t seed = 0) : g(seed) {}
    double operator()()
    {
        g = g + 1831565813u;
        std::uint32_t d = g;
        d = (d ^ (d >> 15)) * (d | 1u);
        d ^= d + (d ^ (d >> 7)) * (d | 61u);
        return double(d ^ (d >> 14)) / 4294967296.0;
    }
};

double lerp(double a, double b, double t) { return a + (b - a) * t; }

std::array<double, 3> ae(const Dist& a, double g)
{
    const int n = a.n;
    if (!(n > 1)) return {0, 0, 0};
    double w = (g - a.tb) * a.ts;
    if (w > 0) {
        if (w > n - 1) w = n - 1;
    } else {
        w = 0;
    }
    const double b = std::floor(w);
    return {b, std::min(b + 1, double(n - 1)), w - b};
}

double at(const std::vector<double>& v, double index)
{
    const auto i = static_cast<long long>(index);
    return i >= 0 && std::size_t(i) < v.size() ? v[std::size_t(i)] : std::nan("");
}

double curve_value(const std::vector<Key>& a, double g)
{
    if (a.empty()) return 0;
    if (g <= a.front().t) return a.front().v;
    const auto& last = a.back();
    if (g >= last.t) return last.v;
    for (std::size_t w = 0; w + 1 < a.size(); ++w) {
        const auto& b = a[w];
        const auto& c = a[w + 1];
        if (g < c.t) {
            const double q = c.t - b.t, i = (g - b.t) / q;
            if (b.interp == "CIM_Constant") return b.v;
            if (b.interp == "CIM_Linear") return lerp(b.v, c.v, i);
            const double e = i * i, p = e * i;
            return (2 * p - 3 * e + 1) * b.v + (p - 2 * e + i) * q * b.leave + (-2 * p + 3 * e) * c.v +
                   (p - e) * q * c.arrive;
        }
    }
    return last.v;
}

double ha(const Dist& a, double g, Rng& rand)
{
    if (!a.present) return 0;
    if (a.c) return *a.c;
    if (!a.curve.empty()) return curve_value(a.curve, g);
    const auto& w = a.v;
    const double st = a.st.value_or(1), sub = a.sub;
    const auto [q, i, e] = ae(a, g);
    const double p = q * st, o = i * st;
    if (a.op == 2) {
        const double l = lerp(at(w, p), at(w, o), e), h = lerp(at(w, p + sub), at(w, o + sub), e);
        return lerp(l, h, rand());
    }
    if (a.op == 3) {
        const double f = rand() > .5 ? sub : 0;
        return lerp(at(w, p + f), at(w, o + f), e);
    }
    return lerp(at(w, p), at(w, o), e);
}

using V3 = std::array<double, 3>;

V3& ta(const Dist& a, double g, V3& d, Rng& rand)
{
    d = {0, 0, 0};
    if (!a.present) return d;
    if (a.c3) {
        d = *a.c3;
        return d;
    }
    if (a.c) {
        d = {*a.c, *a.c, *a.c};
        return d;
    }
    const auto& b = a.v;
    const double c = a.st.value_or(3), q = a.sub;
    const auto [i, e, p] = ae(a, g);
    const double o = i * c, f = e * c;
    if (a.op == 2) {
        std::array<double, 3> r{rand(), rand(), rand()};
        if (a.lock == 1) r[1] = r[0];
        else if (a.lock == 2) r[2] = r[0];
        else if (a.lock == 3) r[2] = r[1];
        else if (a.lock == 4) r[1] = r[2] = r[0];
        for (int k = 0; k < 3; ++k)
            d[k] = lerp(lerp(at(b, o + k), at(b, f + k), p), lerp(at(b, o + q + k), at(b, f + q + k), p), r[k]);
        return d;
    }
    if (a.op == 3) {
        const double s = rand() > .5 ? q : 0;
        for (int k = 0; k < 3; ++k) d[k] = lerp(at(b, o + s + k), at(b, f + s + k), p);
        return d;
    }
    for (int k = 0; k < 3; ++k) d[k] = lerp(at(b, o + k), at(b, f + k), p);
    return d;
}

using M3 = std::array<double, 9>;

M3 cw(double a, double g, double d)
{
    const double w = g * degrees, b = d * degrees, c = a * degrees;
    const double q = std::sin(w), i = std::cos(w), e = std::sin(b), p = std::cos(b), o = std::sin(c), f = std::cos(c);
    const double m[3][3] = {{i * p, i * e, q},
                            {o * q * p - f * e, o * q * e + f * p, -o * i},
                            {-(f * q * p + o * e), p * o - f * q * e, f * i}};
    return {m[0][0], m[1][0], m[2][0], m[0][1], m[1][1], m[2][1], m[0][2], m[1][2], m[2][2]};
}

V3 sg(const M3& a, const V3& g)
{
    return {a[0] * g[0] + a[1] * g[1] + a[2] * g[2], a[3] * g[0] + a[4] * g[1] + a[5] * g[2],
            a[6] * g[0] + a[7] * g[1] + a[8] * g[2]};
}

// --- emitter templates ----------------------------------------------------------------------

enum class ModType { life, size, color, rot, rotrate, loc, vel, sphere, col_life, colscale_life, sml,
                     sizescale, subuv, camoff, dyn, meshrot, meshrotrate, orbit, locdirect, drag, accel,
                     unknown };

struct Channel {
    Dist d;
    bool emitter_time{}, spawn_only{};
};

struct Mod {
    ModType t{ModType::unknown};
    Dist d, c, a, r, radius, vel_scale, loc, offset, rot, rate;
    bool px{}, nx{}, py{}, ny{}, pz{}, nz{}, surface{}, velocity{}, emitter_time{}, spawn_only{};
    bool x{}, y{}, z{};
    std::vector<Channel> ch;
};

ModType mod_type(const std::string& t)
{
    static const std::map<std::string, ModType> names{
        {"life", ModType::life}, {"size", ModType::size}, {"color", ModType::color}, {"rot", ModType::rot},
        {"rotrate", ModType::rotrate}, {"loc", ModType::loc}, {"vel", ModType::vel},
        {"sphere", ModType::sphere}, {"col_life", ModType::col_life},
        {"colscale_life", ModType::colscale_life}, {"sml", ModType::sml}, {"sizescale", ModType::sizescale},
        {"subuv", ModType::subuv}, {"camoff", ModType::camoff}, {"dyn", ModType::dyn},
        {"meshrot", ModType::meshrot}, {"meshrotrate", ModType::meshrotrate}, {"orbit", ModType::orbit},
        {"locdirect", ModType::locdirect}, {"drag", ModType::drag}, {"accel", ModType::accel}};
    const auto it = names.find(t);
    return it == names.end() ? ModType::unknown : it->second;
}

Mod parse_mod(const json& j)
{
    Mod m;
    m.t = mod_type(j.value("t", std::string{}));
    const auto dist = [&](const char* key) { return j.contains(key) ? parse_dist(j.at(key)) : Dist{}; };
    const auto flag = [&](const char* key) { return j.contains(key) && j.at(key).is_boolean() && j.at(key).get<bool>(); };
    m.d = dist("d");
    m.c = dist("c");
    m.a = dist("a");
    m.r = dist("r");
    m.radius = dist("radius");
    m.vel_scale = dist("velScale");
    m.loc = dist("loc");
    m.offset = dist("offset");
    m.rot = dist("rot");
    m.rate = dist("rate");
    m.px = flag("px"); m.nx = flag("nx"); m.py = flag("py"); m.ny = flag("ny"); m.pz = flag("pz"); m.nz = flag("nz");
    m.surface = flag("surface");
    m.velocity = flag("velocity");
    m.emitter_time = flag("emitterTime");
    m.spawn_only = flag("spawnOnly");
    m.x = flag("x"); m.y = flag("y"); m.z = flag("z");
    if (const auto it = j.find("ch"); it != j.end() && it->is_array()) {
        for (const auto& c : *it) {
            Channel channel;
            channel.d = c.contains("d") ? parse_dist(c.at("d")) : Dist{};
            channel.emitter_time = c.value("emitterTime", false);
            channel.spawn_only = c.value("spawnOnly", false);
            m.ch.push_back(std::move(channel));
        }
    }
    return m;
}

struct Template {
    int i{};
    bool local{}, kill_on_deactivate{};
    double duration{}, delay{}, rand_img_time{};
    int loops{}, peak{}, max_draw{-1};
    std::vector<std::array<double, 3>> burst;
    Dist burst_scale, rate;
    std::vector<Mod> mods;
    std::array<double, 2> sub{1, 1};
    std::array<double, 2> pivot{0, 0};
    std::string interp, align, lock, sort, mat_id, mesh;
};

Template parse_template(const json& j)
{
    Template t;
    t.i = j.value("i", 0);
    t.local = j.value("local", false);
    t.kill_on_deactivate = j.value("killOnDeactivate", false);
    t.duration = j.value("duration", 0.0);
    t.delay = j.value("delay", 0.0);
    t.rand_img_time = j.value("randImgTime", 0.0);
    t.loops = j.value("loops", 0);
    t.peak = j.value("peak", 0);
    t.max_draw = j.value("maxDraw", -1);
    for (const auto& b : j.value("burst", json::array()))
        t.burst.push_back({b.at(0).get<double>(), b.at(1).get<double>(), b.at(2).get<double>()});
    if (j.contains("burstScale")) t.burst_scale = parse_dist(j.at("burstScale"));
    if (j.contains("rate")) t.rate = parse_dist(j.at("rate"));
    for (const auto& m : j.value("mods", json::array())) t.mods.push_back(parse_mod(m));
    if (const auto it = j.find("sub"); it != j.end() && it->is_array() && it->size() >= 2)
        t.sub = {(*it)[0].is_number() ? (*it)[0].get<double>() : 1, (*it)[1].is_number() ? (*it)[1].get<double>() : 1};
    if (const auto it = j.find("pivot"); it != j.end() && it->is_array() && it->size() >= 2)
        t.pivot = {(*it)[0].get<double>(), (*it)[1].get<double>()};
    t.interp = j.value("interp", std::string{});
    t.align = j.value("align", std::string{});
    t.lock = j.value("lock", std::string{"NONE"});
    t.sort = j.value("sort", std::string{});
    t.mat_id = j.value("matId", std::string{});
    if (const auto it = j.find("mesh"); it != j.end() && it->is_string()) t.mesh = it->get<std::string>();
    return t;
}

// BE: instance capacity of one emitter.
unsigned capacity(const Template& t)
{
    double burst = 0;
    for (const auto& b : t.burst) burst += b[0];
    const double g = std::max({double(t.peak), burst, 2.0});
    return unsigned(std::min(std::ceil(g * 1.5) + 2, 1024.0));
}

// --- particles ------------------------------------------------------------------------------

struct Orbit {
    V3 off{}, rot{}, rate{};
};

struct Particle {
    int id{};
    V3 loc{}, vel{}, bvel{}, size{}, bsize{}, col{1, 1, 1}, bcol{1, 1, 1};
    double alpha{1}, balpha{1}, rt{}, inv{}, sub{}, cam_off{};
    V3 mesh_rot{}, mesh_rot_rate{};
    std::array<double, 4> dyn{1, 1, 1, 1};
    std::optional<Orbit> orbit;
    bool world{};
    double rot{}, rot_rate{};
    std::optional<double> sub_t;
    std::optional<double> sub_r;
};

double sub_uv(const Template& tpl, const Mod& mod, Particle& p, Rng& rand)
{
    if (tpl.interp == "Random" || tpl.interp == "Random_Blend") {
        const double c = tpl.sub[0] * tpl.sub[1];
        if (!p.sub_t || tpl.rand_img_time == 0 || p.rt - *p.sub_t > tpl.rand_img_time) {
            p.sub_t = p.rt;
            p.sub_r = std::trunc(rand() * c);
        }
        return p.sub_r.value_or(0);
    }
    const double b = ha(mod.d, p.rt, rand);
    return tpl.interp == "Linear_Blend" ? b : std::trunc(b);
}

V3 s_scratch;

Particle spawn(const Template& tpl, double g, Rng& rand)
{
    Particle b;
    b.col = b.bcol = {1, 1, 1};
    V3& s = s_scratch;
    for (const auto& c : tpl.mods) {
        switch (c.t) {
        case ModType::life: {
            const double q = ha(c.d, g, rand);
            b.inv = q > 0 ? 1 / q : 0;
            break;
        }
        case ModType::size:
            ta(c.d, g, s, rand);
            for (int q = 0; q < 3; ++q) b.size[q] += s[q], b.bsize[q] += s[q];
            break;
        case ModType::color:
            ta(c.c, g, s, rand);
            b.col = s;
            b.bcol = s;
            b.alpha = b.balpha = ha(c.a, g, rand);
            break;
        case ModType::rot: b.rot += tau * ha(c.d, g, rand); break;
        case ModType::rotrate: b.rot_rate += tau * ha(c.d, g, rand); break;
        case ModType::loc:
            ta(c.d, g, s, rand);
            for (int q = 0; q < 3; ++q) b.loc[q] += s[q];
            break;
        case ModType::vel: {
            ta(c.d, g, s, rand);
            for (int i = 0; i < 3; ++i) b.vel[i] += s[i], b.bvel[i] += s[i];
            const double q = ha(c.r, g, rand);
            if (q) {
                double i = std::hypot(b.loc[0], b.loc[1], b.loc[2]);
                if (!i) i = 1;
                for (int e = 0; e < 3; ++e) {
                    const double p = b.loc[e] / i * q;
                    b.vel[e] += p, b.bvel[e] += p;
                }
            }
            break;
        }
        case ModType::sphere: {
            const auto axis = [&](bool e, bool m) { return e && m ? rand() * 2 - 1 : e ? rand() : m ? -rand() : 0.0; };
            V3 i;
            i[0] = axis(c.px, c.nx);
            i[1] = axis(c.py, c.ny);
            i[2] = axis(c.pz, c.nz);
            double e = std::hypot(i[0], i[1], i[2]);
            if (!e) e = 1;
            const V3 p{i[0] / e, i[1] / e, i[2] / e};
            V3 o = c.surface ? p : i;
            if (std::hypot(o[0], o[1], o[2]) > 1) o = p;
            const double f = ha(c.radius, g, rand);
            V3 loc{0, 0, 0};
            if (c.loc.present) ta(c.loc, g, loc, rand);
            for (int k = 0; k < 3; ++k) b.loc[k] += loc[k] + o[k] * f;
            if (c.velocity) {
                const double scale = ha(c.vel_scale, g, rand);
                for (int k = 0; k < 3; ++k) b.vel[k] += p[k] * scale * f, b.bvel[k] += p[k] * scale * f;
            }
            break;
        }
        case ModType::col_life:
            ta(c.c, b.rt, s, rand);
            b.col = s;
            b.bcol = s;
            b.alpha = b.balpha = ha(c.a, b.rt, rand);
            break;
        case ModType::colscale_life: {
            const double t = c.emitter_time ? g : b.rt;
            ta(c.c, t, s, rand);
            for (int q = 0; q < 3; ++q) b.col[q] *= s[q];
            b.alpha *= ha(c.a, t, rand);
            break;
        }
        case ModType::sml:
            ta(c.d, b.rt, s, rand);
            if (c.x) b.size[0] *= s[0];
            if (c.y) b.size[1] *= s[1];
            if (c.z) b.size[2] *= s[2];
            break;
        case ModType::sizescale:
            ta(c.d, b.rt, s, rand);
            if (c.x) b.size[0] = b.bsize[0] * s[0];
            if (c.y) b.size[1] = b.bsize[1] * s[1];
            if (c.z) b.size[2] = b.bsize[2] * s[2];
            break;
        case ModType::subuv: b.sub = sub_uv(tpl, c, b, rand); break;
        case ModType::camoff: b.cam_off = ha(c.d, g, rand); break;
        case ModType::dyn:
            for (std::size_t i = 0; i < c.ch.size(); ++i) {
                if (i < 4) b.dyn[i] = ha(c.ch[i].d, c.ch[i].emitter_time ? g : 0, rand);
            }
            break;
        case ModType::meshrot:
            ta(c.d, g, s, rand);
            for (int q = 0; q < 3; ++q) b.mesh_rot[q] += s[q] * 360;
            break;
        case ModType::meshrotrate:
            ta(c.d, g, s, rand);
            for (int q = 0; q < 3; ++q) b.mesh_rot_rate[q] += s[q] * 360;
            break;
        case ModType::orbit: {
            V3 q{0, 0, 0}, i{0, 0, 0}, e{0, 0, 0};
            if (c.offset.present) ta(c.offset, g, q, rand);
            if (c.rot.present) ta(c.rot, g, i, rand);
            if (c.rate.present) ta(c.rate, g, e, rand);
            b.orbit = Orbit{q, {i[0] * 360, i[1] * 360, i[2] * 360}, {e[0] * 360, e[1] * 360, e[2] * 360}};
            break;
        }
        case ModType::locdirect:
            ta(c.d, b.rt, s, rand);
            b.loc = s;
            break;
        default: break;
        }
    }
    return b;
}

struct System;

struct Emitter {
    const Template* tpl{};
    System* sys{};
    double t{};
    std::vector<Particle> parts;
    std::vector<bool> fired;
    double acc{};
    long long loop{};
    bool active{true}, spawn_done{};
    int counter{};
};

struct System {
    std::string role;
    V3 pos{};
    double scale{1};
    M3 r = cw(0, 0, 0);
    std::vector<Emitter> emitters;
    double t{};
    bool active{true};

    void reset()
    {
        t = 0;
        active = true;
        for (auto& e : emitters) {
            e.t = 0;
            e.parts.clear();
            e.fired.assign(e.tpl->burst.size(), false);
            e.acc = 0;
            e.loop = 0;
            e.active = true;
            e.spawn_done = false;
            e.counter = 0;
        }
    }
    void deactivate()
    {
        active = false;
        for (auto& e : emitters) {
            e.active = false;
            if (e.tpl->kill_on_deactivate) e.parts.clear();
            else std::erase_if(e.parts, [](const Particle& p) { return !(p.inv > 0); });
        }
    }
};

void update_particle(Emitter& a, Particle& g, double dt, Rng& w)
{
    g.size = g.bsize;
    g.col = g.bcol;
    g.vel = g.bvel;
    g.alpha = g.balpha;
    bool direct = false;
    V3& s = s_scratch;
    for (const auto& c : a.tpl->mods) {
        switch (c.t) {
        case ModType::col_life:
            ta(c.c, g.rt, g.col, w);
            g.alpha = ha(c.a, g.rt, w);
            break;
        case ModType::colscale_life: {
            const double q = c.emitter_time ? a.t : g.rt;
            ta(c.c, q, s, w);
            for (int i = 0; i < 3; ++i) g.col[i] *= s[i];
            g.alpha *= ha(c.a, q, w);
            break;
        }
        case ModType::sml:
            ta(c.d, g.rt, s, w);
            if (c.x) g.size[0] *= s[0];
            if (c.y) g.size[1] *= s[1];
            if (c.z) g.size[2] *= s[2];
            break;
        case ModType::sizescale:
            ta(c.d, g.rt, s, w);
            if (c.x) g.size[0] = g.bsize[0] * s[0];
            if (c.y) g.size[1] = g.bsize[1] * s[1];
            if (c.z) g.size[2] = g.bsize[2] * s[2];
            break;
        case ModType::subuv: g.sub = sub_uv(*a.tpl, c, g, w); break;
        case ModType::drag: {
            const double q = ha(c.d, g.rt, w), i = std::max(0.0, 1 - q * dt);
            for (int e = 0; e < 3; ++e) g.vel[e] *= i, g.bvel[e] *= i;
            break;
        }
        case ModType::accel:
            ta(c.d, g.rt, s, w);
            for (int q = 0; q < 3; ++q) g.vel[q] += s[q] * dt, g.bvel[q] += s[q] * dt;
            break;
        case ModType::camoff:
            if (!c.spawn_only) g.cam_off = ha(c.d, g.rt, w);
            break;
        case ModType::dyn:
            for (std::size_t i = 0; i < c.ch.size(); ++i) {
                if (i < 4 && !c.ch[i].spawn_only) g.dyn[i] = ha(c.ch[i].d, c.ch[i].emitter_time ? a.t : g.rt, w);
            }
            break;
        case ModType::locdirect:
            ta(c.d, g.rt, s, w);
            g.loc = s;
            direct = true;
            break;
        default: break;
        }
    }
    if (!direct)
        for (int c = 0; c < 3; ++c) g.loc[c] += g.vel[c] * dt;
    for (int c = 0; c < 3; ++c) g.mesh_rot[c] += g.mesh_rot_rate[c] * dt;
    if (g.orbit)
        for (int c = 0; c < 3; ++c) g.orbit->rot[c] += g.orbit->rate[c] * dt;
    g.rot += g.rot_rate * dt;
}

Particle spawn_world(Emitter& a, double g, Rng& rand)
{
    auto w = spawn(*a.tpl, g, rand);
    a.counter += 1;
    w.id = a.counter;
    if (!a.tpl->local) {
        const auto& b = *a.sys;
        w.world = true;
        const auto c = sg(b.r, w.loc);
        w.loc = {b.pos[0] + c[0] * b.scale, b.pos[1] + c[1] * b.scale, b.pos[2] + c[2] * b.scale};
        const auto q = sg(b.r, w.bvel);
        w.bvel = {q[0] * b.scale, q[1] * b.scale, q[2] * b.scale};
        w.vel = w.bvel;
    }
    return w;
}

void step_emitter(Emitter& a, double g, Rng& d)
{
    const auto& w = *a.tpl;
    a.t += g;
    for (std::size_t p = a.parts.size(); p-- > 0;) {
        auto& o = a.parts[p];
        o.rt += g * o.inv;
        if (o.rt > 1) a.parts.erase(a.parts.begin() + std::ptrdiff_t(p));
    }
    for (auto& p : a.parts) update_particle(a, p, g, d);
    if (!a.active || a.spawn_done) return;
    const double b = a.t - w.delay;
    if (b < 0) return;
    const double c = std::max(w.duration, 1e-4);
    const auto q = static_cast<long long>(std::floor(b / c));
    if (w.loops > 0 && q >= w.loops) {
        a.spawn_done = true;
        return;
    }
    if (q != a.loop) {
        a.loop = q;
        a.fired.assign(w.burst.size(), false);
    }
    const double i = b - double(q) * c;
    for (std::size_t o = 0; o < w.burst.size(); ++o) {
        const auto& p = w.burst[o];
        if (a.fired[o] || i < p[2] * c) continue;
        a.fired[o] = true;
        const double f = p[1] >= 0 ? p[1] + std::floor(d() * (p[0] - p[1] + 1)) : p[0];
        const double scale = w.burst_scale.present ? ha(w.burst_scale, i, d) : 1;
        const auto count = static_cast<long long>(std::floor(f * scale + .5));
        for (long long e = 0; e < count; ++e) a.parts.push_back(spawn_world(a, i, d));
    }
    const double e = w.rate.present ? ha(w.rate, i, d) : 0;
    if (e > 0) {
        for (a.acc += e * g; a.acc >= 1;) {
            a.acc -= 1;
            a.parts.push_back(spawn_world(a, i, d));
        }
    }
}

// wB: three.js metres -> UE centimetres.
V3 to_ue(double x, double y, double z) { return {-z * 100, x * 100, y * 100}; }

// Agent smoke timing (CnrSARj_.js JQ, CA for Jett).
struct SmokeSpec {
    double delay, life, contract, telegraph, lift;
    std::vector<std::array<double, 2>> contract_curve;
    bool contract_in_telegraph;
    double radius; // JQ radius (m); If() sizes the HDR pass region from it
};

const SmokeSpec* smoke_spec(const std::string& agent)
{
    static const std::map<std::string, SmokeSpec> specs{
        {"brimstone", {1, 19.25, .5, 1.5, 0, {{0, 1}, {.43, 1}, {.431, 0}, {1, 0}}, false, 4.1}},
        {"omen", {.3, 14.7, 1, 1.5, .65, {{0, 1}, {.25, 1}, {.2501, 0}, {1, 0}}, false, 4.1}},
        {"astra", {0, 15, .5, 1.5, 0, {{0, 1}, {.1, 1}, {.71, .78}, {.711, 0}, {1, 0}}, false, 4.75}},
        {"clove", {1, 13.5, .5, 1.5, .65, {{0, 1}, {.8, 1}, {.801, 0}, {1, 0}}, false, 4.1}},
        {"miks", {1, 16.25, 1, 1.5, 0, {{0, 1}, {.62, 1}, {.621, 0}, {1, 0}}, false, 4.1}},
        {"jett", {0, 2.5, 0, .75, .65, {{0, 1}, {.7, 1}, {.78, 0}, {1, 0}}, true, 3.35}},
    };
    const auto it = specs.find(agent);
    return it == specs.end() ? nullptr : &it->second;
}

// pP
double smoke_end(const SmokeSpec& a)
{
    double g = 1;
    for (std::size_t w = 1; w < a.contract_curve.size(); ++w) {
        if (a.contract_curve[w][1] <= 0) {
            g = a.contract_curve[w][0];
            break;
        }
    }
    return a.contract_in_telegraph ? a.delay + a.life - a.telegraph + a.telegraph * g
                                   : a.delay + a.life + a.contract * g;
}

std::uint32_t fnv(const std::string& s)
{
    std::uint32_t g = 2166136261u;
    for (const unsigned char c : s) g ^= c, g *= 16777619u;
    return g;
}

ComPtr<ID3D11Buffer> make_buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* data, bool dynamic)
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
    ComPtr<ID3D11Buffer> buffer;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &buffer), "buffer");
    return buffer;
}

} // namespace

// --- pack ------------------------------------------------------------------------------------

struct Mesh {
    std::array<ComPtr<ID3D11Buffer>, 8> streams;
    std::array<UINT, 8> strides{};
    ComPtr<ID3D11Buffer> index;
    UINT index_count{};
};

struct Material {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    std::vector<std::uint8_t> vs_code;
    std::string blend;
    bool two_sided{}, translucent{}, sprite{};
    std::vector<std::pair<std::string, std::string>> inputs;  // name, type
    struct Cb {
        std::string ub;
        int size{};
        int slot{};
        bool vs{};
    };
    std::vector<Cb> cbs;
    struct Tex {
        int slot{};
        bool vs{};
        std::string kind;
        int image{-1};
        std::string sampler_source;
        bool volume{};
    };
    std::vector<Tex> textures;
    int host_vs{}, host_ps{};
    std::vector<float> material;
};

struct AgentSmoke::Pack {
    json data;
    std::vector<std::byte> bin;
    std::map<std::string, Template> templates;  // key: system|emitter index
    std::map<std::string, Material> materials;
    std::map<std::string, Mesh> meshes;
    struct Image {
        ComPtr<ID3D11ShaderResourceView> srv;
        std::string address_x, address_y;
    };
    std::vector<Image> images;
    std::map<std::string, ComPtr<ID3D11SamplerState>> samplers;
    double telegraph_lead{}, lift{};
};

struct Draw {
    Emitter* em{};
    const Material* mat{};
    const Mesh* mesh{};
    bool sprite{};
    int role{};
    int order{};
    unsigned capacity{};
    unsigned count{};
    ComPtr<ID3D11InputLayout> layout;
    std::array<ComPtr<ID3D11Buffer>, 16> instance;
    ComPtr<ID3D11Buffer> material_cb, primitive_cb, sprite_cb;
    std::vector<ComPtr<ID3D11ShaderResourceView>> srvs;
    std::vector<ComPtr<ID3D11SamplerState>> samplers;
    std::array<std::vector<float>, 16> data;
};

struct AgentSmoke::Cloud {
    SmokeNode node;
    Pack* pack{};
    double start{}, end{}, gone{};
    V3 center{};
    double radius{}; // m, three.js units
    std::uint32_t seed{};
    Rng rand;
    std::vector<std::unique_ptr<System>> systems;
    std::vector<std::unique_ptr<Draw>> draws;
    ComPtr<ID3D11Buffer> primitive;
    std::array<float, 256> primitive_data{};
    std::optional<double> sim_t;
    bool ended{};

    bool live(double g) const { return g >= 0 && g < gone; }
    void simulate_to(double g)
    {
        if (!sim_t || g < *sim_t - 1e-9) {
            rand = Rng(seed);
            for (auto& s : systems) s->reset();
            sim_t = 0;
            ended = false;
        }
        const double lead = pack->telegraph_lead;
        while (*sim_t < g - 1e-9) {
            const double w = std::min(sim_step, g - *sim_t), b = *sim_t;
            if (!ended && b >= end) {
                ended = true;
                for (auto& c : systems)
                    if (c->role == "loop") c->deactivate();
            }
            for (auto& c : systems) {
                const bool run = c->role == "intro" ||
                    (c->role == "loop" ? b >= start : c->role == "telegraph" ? b >= end - lead : b >= end);
                if (run) {
                    c->t += w;
                    for (auto& e : c->emitters) step_emitter(e, w, rand);
                }
            }
            *sim_t += w;
        }
    }
};

namespace {

void load_material(ID3D11Device* device, Material& m, const json& j)
{
    const auto vs_code = base64(j.at("vs_dxbc").get<std::string>());
    const auto ps_code = base64(j.at("fs_dxbc").get<std::string>());
    require(device->CreateVertexShader(vs_code.data(), vs_code.size(), nullptr, &m.vs), "vertex shader");
    require(device->CreatePixelShader(ps_code.data(), ps_code.size(), nullptr, &m.ps), "pixel shader");
    m.vs_code = vs_code;
    m.blend = j.value("blend", std::string{"Opaque"});
    m.two_sided = j.value("twoSided", false);
    m.translucent = m.blend == "Translucent" || m.blend == "Additive" || m.blend == "Modulate";
    m.sprite = j.value("vf", std::string{}) == "sprite";
    for (const auto& in : j.at("vs_slots").at("inputs"))
        m.inputs.emplace_back(in.at(0).get<std::string>(), in.at(1).get<std::string>());
    const auto& vs_cb = j.at("vs_slots").at("cb");
    const auto& ps_cb = j.at("fs_slots").at("cb");
    for (const auto& item : j.at("cbs").items()) {
        const auto& name = item.key();
        const auto& cb = item.value();
        Material::Cb c;
        c.ub = cb.at("ub").get<std::string>();
        c.size = cb.at("size").get<int>();
        c.vs = name.starts_with("vs_");
        const auto& slots = c.vs ? vs_cb : ps_cb;
        if (!slots.contains(name)) continue;
        c.slot = slots.at(name).get<int>();
        m.cbs.push_back(c);
    }
    m.host_vs = j.at("vs_slots").at("host").get<int>();
    m.host_ps = j.at("fs_slots").at("host").get<int>();
    const auto& vs_tex = j.at("vs_slots").at("tex");
    const auto& ps_tex = j.at("fs_slots").at("tex");
    std::set<std::string> bound;
    for (const auto& item : j.at("textures").items()) {
        const auto& name = item.key();
        const auto& tex = item.value();
        Material::Tex t;
        t.vs = name.starts_with("vs_");
        const auto& slots = t.vs ? vs_tex : ps_tex;
        if (!slots.contains(name)) continue;
        t.slot = slots.at(name).get<int>();
        t.kind = tex.value("kind", std::string{});
        t.image = tex.value("image", -1);
        if (const auto it = tex.find("samplerSource"); it != tex.end() && it->is_string())
            t.sampler_source = it->get<std::string>();
        t.volume = t.kind == "volFog3d";
        m.textures.push_back(t);
        bound.insert(name);
    }
    // Samplers the shader declares but the pack does not list: white (or the 3D dummy), like wE.
    const auto rest = [&](const json& slots, bool vs, const std::string& hlsl) {
        for (const auto& item : slots.items()) {
            const auto& name = item.key();
            const auto& slot = item.value();
            if (bound.contains(name)) continue;
            Material::Tex t;
            t.vs = vs;
            t.slot = slot.get<int>();
            t.kind = "white";
            t.volume = hlsl.find("Texture3D " + name + " ") != std::string::npos;
            m.textures.push_back(t);
        }
    };
    rest(vs_tex, true, j.value("vs", std::string{}));
    rest(ps_tex, false, j.value("fs", std::string{}));
    for (const auto& v : j.at("material")) m.material.push_back(v.is_number() ? v.get<float>() : 0.f);
}

D3D11_TEXTURE_ADDRESS_MODE address(const std::string& mode)
{
    if (mode == "TA_Clamp") return D3D11_TEXTURE_ADDRESS_CLAMP;
    if (mode == "TA_Mirror") return D3D11_TEXTURE_ADDRESS_MIRROR;
    return D3D11_TEXTURE_ADDRESS_WRAP;
}

DXGI_FORMAT stream_format(int components, bool integer)
{
    if (integer) return DXGI_FORMAT_R32G32B32A32_SINT;
    switch (components) {
    case 2: return DXGI_FORMAT_R32G32_FLOAT;
    case 3: return DXGI_FORMAT_R32G32B32_FLOAT;
    default: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    }
}

// Mesh particle instance streams (SF) and sprite instance streams (zF): attribute -> components.
int mesh_instance_components(int attribute)
{
    switch (attribute) {
    case 8: case 9: case 10: case 11: case 13: case 14: case 15: return 4;
    case 12: return 2;
    default: return 0;
    }
}

int sprite_instance_components(int attribute)
{
    switch (attribute) {
    case 0: case 1: case 2: case 3: case 5: return 4;
    default: return 0;
    }
}

int mesh_vertex_components(int attribute)
{
    switch (attribute) {
    case 0: case 1: return 3;
    case 2: case 3: return 4;
    case 4: case 5: case 6: case 7: return 2;
    default: return 0;
    }
}

// JF: the UE View uniform block for the three.js-style camera, written as float rows.
glm::dvec3 fill_view(float* c, const av::MapCamera& camera, unsigned width, unsigned height, double time)
{
    std::fill(c, c + 256 * 4, 0.f);
    const auto f = av::map_forward(camera.yaw, camera.pitch);
    const glm::dvec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const glm::dvec3 forward{f[0], f[1], f[2]};
    glm::dmat4 view = glm::lookAtRH(eye, eye + forward, glm::dvec3{0, 1, 0});
    if (camera.roll != 0.f) view = glm::rotate(glm::dmat4{1}, double(camera.roll), glm::dvec3{0, 0, 1}) * view;
    const double tan_y = std::tan(double(camera.fov_16_9) * (pi / 360)) * 9 / 16;
    // Same projection as DrillDraw (D3D depth 0..1), so the hardware depth test agrees with the map.
    const glm::dmat4 projection = glm::perspectiveRH_ZO(std::atan(tan_y) * 2, double(width) / double(height),
                                                        double(camera_near), double(camera_far));
    glm::dmat4 jc{0.0};
    jc[1][0] = .01;
    jc[2][1] = .01;
    jc[0][2] = -.01;
    jc[3][3] = 1;
    const glm::dmat4 de = glm::scale(glm::dmat4{1}, glm::dvec3{100, 100, -100});
    const glm::dmat4 xf = glm::inverse(de);
    const glm::dmat4 translate = glm::translate(glm::dmat4{1}, eye);
    const auto q = to_ue(eye.x, eye.y, eye.z);
    const auto write = [&](int row, const glm::dmat4& m, double k) {
        const double* e = glm::value_ptr(m);
        for (int r = 0; r < 16; ++r) c[row * 4 + r] = float(e[r] * k);
    };
    const glm::dmat4 p = projection * view * translate * jc;
    write(8, p, 100);
    const glm::dmat4 o = de * view * translate * jc;
    write(28, o, 1);
    write(36, o, 1);
    const glm::dmat4 oi = glm::inverse(o);
    write(32, oi, 1);
    write(40, oi, 1);
    const glm::dmat4 vc = projection * xf;
    write(44, vc, 100);
    write(48, vc, 100);
    const glm::dmat4 e = p * glm::translate(glm::dmat4{1}, glm::dvec3{-q[0], -q[1], -q[2]});
    write(20, e, 100);
    write(24, glm::inverse(e), 1);
    const auto m = to_ue(forward.x, forward.y, forward.z);
    const auto set = [&](int row, std::initializer_list<double> values) {
        int i = 0;
        for (const double v : values) c[row * 4 + i++] = float(v);
    };
    set(80, {0, 0, 0});
    set(82, {m[0] / 100, m[1] / 100, m[2] / 100});
    set(87, {0, 0, 1 / double(near_cm), 0});
    set(88, {.5, -.5, .5, .5});
    set(89, {q[0], q[1], q[2]});
    set(90, {0, 0, 0});
    set(92, {-q[0], -q[1], -q[2]});
    set(144, {0, 0, 0, 0});
    set(145, {double(width), double(height), 1.0 / width, 1.0 / height});
    set(152, {1, 1, 1, 1});
    set(155, {0, 0, 0, 1});
    set(158, {0, 0, 0, 1});
    set(159, {time, time, 0, 0});
    set(160, {0, 1, 0, 0});
    return {q[0], q[1], q[2]};
}

// WF: SpriteVF block.
void fill_sprite_vf(float* d, const Template& a, const M3& g)
{
    std::fill(d, d + 11 * 4, 0.f);
    const auto w = [&](int e, std::array<double, 4> p) {
        for (int f = 0; f < 4; ++f) d[e * 4 + f] = float(p[f]);
    };
    std::array<double, 4> b{1, 0, 0, 0};
    double c = 1, q = 0;
    if (a.align == "Velocity") b = {0, 1, 0, 0};
    else if (a.align == "FacingCameraPosition" || a.align == "FacingCameraDistanceBlend") b = {0, 0, 0, 1};
    const auto& lock = a.lock.empty() ? std::string("NONE") : a.lock;
    if (lock != "NONE" && b[0] == 1) {
        const M3 identity{1, 0, 0, 0, 1, 0, 0, 0, 1};
        const M3& e = a.local ? g : identity;
        const auto col = [&](int k) { return V3{e[k], e[3 + k], e[6 + k]}; };
        const auto neg = [](V3 v) { return V3{-v[0], -v[1], -v[2]}; };
        V3 F{0, 0, 0}, f{0, 0, 0};
        if (lock == "X") F = col(2), f = neg(col(1));
        else if (lock == "Y") F = col(2), f = col(0);
        else if (lock == "Z") F = col(0), f = neg(col(1));
        else if (lock == "NEGATIVE_X") F = col(2), f = col(1);
        else if (lock == "NEGATIVE_Y") F = col(2), f = neg(col(0));
        else if (lock == "NEGATIVE_Z") F = col(0), f = col(1);
        else if (lock.starts_with("ROTATE_")) {
            f = col(lock == "ROTATE_X" ? 0 : lock == "ROTATE_Y" ? 1 : 2);
            b = {0, 0, 1, 0};
            c = 0;
            q = lock == "ROTATE_Z" ? pi / 2 : 0;
        }
        w(0, {f[0], f[1], f[2], 1});
        w(1, {F[0], F[1], F[2], 1});
    }
    w(2, b);
    w(5, {a.sub[0], a.sub[1], 1 / a.sub[0], 1 / a.sub[1]});
    w(6, {0, 0, 0, 1});
    w(7, {0, 0, 1.0 / 200, 1.0 / 200});
    w(8, {c, q, 0, 60});
    w(10, {-.5 + a.pivot[0], -.5 + a.pivot[1], 0, 1});
}

void write_dynamic(ID3D11DeviceContext* context, ID3D11Buffer* buffer, const void* data, std::size_t bytes)
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, data, bytes);
    context->Unmap(buffer, 0);
}

// VF.update: mesh particle instances.
void sync_mesh(Draw& draw, const V3&)
{
    auto& a = *draw.em;
    const auto& o = *a.sys;
    const unsigned limit = a.tpl->max_draw > 0 ? unsigned(a.tpl->max_draw) : ~0u;
    unsigned u = 0;
    auto& m = draw.data[8];
    auto& s = draw.data[9];
    auto& y = draw.data[10];
    auto& l = draw.data[12];
    auto& k = draw.data[13];
    auto& n = draw.data[14];
    auto& r = draw.data[15];
    for (const auto& d : a.parts) {
        if (u >= draw.capacity || u >= limit) break;
        V3 p = d.loc;
        if (d.orbit) {
            const auto off = sg(cw(d.orbit->rot[0], d.orbit->rot[1], d.orbit->rot[2]), d.orbit->off);
            p = {p[0] + off[0], p[1] + off[1], p[2] + off[2]};
        }
        const auto h = cw(d.mesh_rot[0], d.mesh_rot[1], d.mesh_rot[2]);
        std::array<double, 12> i{h[0] * d.size[0], h[1] * d.size[1], h[2] * d.size[2], p[0],
                                 h[3] * d.size[0], h[4] * d.size[1], h[5] * d.size[2], p[1],
                                 h[6] * d.size[0], h[7] * d.size[1], h[8] * d.size[2], p[2]};
        V3 vel = d.vel;
        if (d.world) {
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 3; ++col) i[row * 4 + col] *= o.scale;
        } else {
            std::array<double, 12> x{};
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 4; ++col)
                    x[row * 4 + col] = o.scale * (o.r[row * 3] * i[col] + o.r[row * 3 + 1] * i[4 + col] +
                                                  o.r[row * 3 + 2] * i[8 + col]);
                x[row * 4 + 3] += o.pos[row];
            }
            i = x;
            const auto q = sg(o.r, vel);
            vel = {q[0] * o.scale, q[1] * o.scale, q[2] * o.scale};
        }
        const std::size_t t = std::size_t(u) * 4;
        for (int c = 0; c < 4; ++c) m[t + c] = float(i[c]), s[t + c] = float(i[4 + c]), y[t + c] = float(i[8 + c]);
        l[std::size_t(u) * 2] = 0;
        l[std::size_t(u) * 2 + 1] = float(d.rt);
        for (int c = 0; c < 4; ++c) k[t + c] = float(d.dyn[c]);
        n[t] = float(d.col[0]), n[t + 1] = float(d.col[1]), n[t + 2] = float(d.col[2]), n[t + 3] = float(d.alpha);
        const double speed = std::hypot(vel[0], vel[1], vel[2]);
        r[t] = speed ? float(vel[0] / speed) : 0.f;
        r[t + 1] = speed ? float(vel[1] / speed) : 0.f;
        r[t + 2] = speed ? float(vel[2] / speed) : 0.f;
        r[t + 3] = float(speed);
        ++u;
    }
    draw.count = u;
}

// The camOff push in VF.update needs the camera; it is applied here (same formula).
void mesh_cam_off(Draw& draw, const V3& camera)
{
    auto& a = *draw.em;
    unsigned u = 0;
    auto& m = draw.data[8];
    auto& s = draw.data[9];
    auto& y = draw.data[10];
    for (const auto& d : a.parts) {
        if (u >= draw.count) break;
        if (d.cam_off) {
            const std::size_t t = std::size_t(u) * 4;
            const double l = camera[0] - m[t + 3], k = camera[1] - s[t + 3], j = camera[2] - y[t + 3];
            double q = std::hypot(l, k, j);
            if (!q) q = 1;
            m[t + 3] += float(l / q * d.cam_off);
            s[t + 3] += float(k / q * d.cam_off);
            y[t + 3] += float(j / q * d.cam_off);
        }
        ++u;
    }
}

// bF.update: sprite instances.
void sync_sprite(Draw& draw, const V3& camera)
{
    auto& a = *draw.em;
    const auto& tpl = *a.tpl;
    const auto& sys = *a.sys;
    const double e = sys.scale;
    const auto& m = sys.r;
    V3 u = camera;
    if (tpl.local) {
        const V3 d{camera[0] - sys.pos[0], camera[1] - sys.pos[1], camera[2] - sys.pos[2]};
        u = {(m[0] * d[0] + m[3] * d[1] + m[6] * d[2]) / e, (m[1] * d[0] + m[4] * d[1] + m[7] * d[2]) / e,
             (m[2] * d[0] + m[5] * d[1] + m[8] * d[2]) / e};
    }
    const auto place = [&](const Particle& p) -> V3 {
        if (!p.orbit) return p.loc;
        auto t = sg(cw(p.orbit->rot[0], p.orbit->rot[1], p.orbit->rot[2]), p.orbit->off);
        if (p.world) {
            const auto r = sg(sys.r, t);
            t = {r[0] * e, r[1] * e, r[2] * e};
        }
        return {p.loc[0] + t[0], p.loc[1] + t[1], p.loc[2] + t[2]};
    };
    std::vector<const Particle*> order;
    order.reserve(a.parts.size());
    for (const auto& p : a.parts) order.push_back(&p);
    if (tpl.sort == "Age_NewestFirst") {
        std::reverse(order.begin(), order.end());
    } else if (tpl.sort == "ViewProjDepth" || tpl.sort == "DistanceToView") {
        const auto dist = [&](const Particle* p) {
            const auto r = place(*p);
            return (r[0] - u[0]) * (r[0] - u[0]) + (r[1] - u[1]) * (r[1] - u[1]) + (r[2] - u[2]) * (r[2] - u[2]);
        };
        std::stable_sort(order.begin(), order.end(), [&](const Particle* x, const Particle* y) { return dist(y) < dist(x); });
    }
    const unsigned limit = tpl.max_draw > 0 ? unsigned(tpl.max_draw) : ~0u;
    const bool square = tpl.align == "Square" || tpl.align == "FacingCameraPosition" ||
                        tpl.align == "FacingCameraDistanceBlend";
    auto& n = draw.data[0];
    auto& rr = draw.data[1];
    auto& x = draw.data[2];
    auto& col = draw.data[3];
    auto& o = draw.data[5];
    unsigned i = 0;
    for (const auto* pa : order) {
        if (i >= draw.capacity || i >= limit) break;
        const auto& p = *pa;
        const auto t = place(p);
        double r = t[0], l = t[1], k = t[2];
        if (p.cam_off) {
            const double oa = u[0] - r, ma = u[1] - l, z = u[2] - k;
            double w = std::hypot(oa, ma, z);
            if (!w) w = 1;
            const double na = std::min(p.cam_off, w - 1);
            r += oa / w * na, l += ma / w * na, k += z / w * na;
        }
        const std::size_t j = std::size_t(i) * 4;
        n[j] = float(r), n[j + 1] = float(l), n[j + 2] = float(k), n[j + 3] = float(p.rt);
        rr[j] = float(r - p.vel[0] / 60), rr[j + 1] = float(l - p.vel[1] / 60), rr[j + 2] = float(k - p.vel[2] / 60);
        rr[j + 3] = float(p.id / 1e4);
        const double q = std::abs(p.size[0] * e);
        x[j] = float(q);
        x[j + 1] = float(square ? q : std::abs(p.size[1] * e));
        x[j + 2] = float(p.rot);
        x[j + 3] = float(p.sub);
        col[j] = float(p.col[0]), col[j + 1] = float(p.col[1]), col[j + 2] = float(p.col[2]), col[j + 3] = float(p.alpha);
        for (int c = 0; c < 4; ++c) o[j + c] = float(p.dyn[c]);
        ++i;
    }
    draw.count = i;
}

} // namespace

// smoke-hdr-v1: port of the web's main smoke path (CnrSARj_.js vf render, Ef targets, KC/Cf/Qf
// shaders, If region). u: copy the scene color and depth; Cf: the copy decoded to linear into a
// half-float target; the translucent layers drawn there (u_encode 0, tested against the depth
// copy, which is also the materials' sceneDepth); Qf: clamped and encoded back to sRGB.
namespace {
constexpr char hdr_shader[] = R"(
struct V { float4 pos : SV_Position; };
V vs(uint id : SV_VertexID) {
  V v; float2 p = float2((id << 1) & 2, id & 2);
  v.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); return v;
}
Texture2D<float> depth_in : register(t0);
float ps_depth(V v) : SV_Depth { return depth_in.Load(int3(v.pos.xy, 0)); }
Texture2DMS<float> depth_ms : register(t0);
float ps_depth_ms(V v) : SV_Depth { return depth_ms.Load(int2(v.pos.xy), 0); }
Texture2D<float4> src : register(t0);
float4 ps_decode(V v) : SV_Target {
  float3 c = src.Load(int3(v.pos.xy, 0)).rgb;
  return float4(lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c)), 1);
}
float4 ps_encode(V v) : SV_Target {
  float3 c = saturate(src.Load(int3(v.pos.xy, 0)).rgb);
  return float4(lerp(c * 12.92, 1.055 * pow(c, 1.0 / 2.4) - 0.055, step(0.0031308, c)), 1);
}
)";

ComPtr<ID3DBlob> compile_hdr(const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(hdr_shader, sizeof(hdr_shader) - 1, "smoke hdr", nullptr, nullptr, entry, target,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
        throw std::runtime_error(std::string("smoke hdr shader: ") +
                                 (errors ? static_cast<const char*>(errors->GetBufferPointer()) : entry));
    return code;
}
} // namespace

struct AgentSmoke::Hdr {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> depth_ps, depth_ms_ps, decode_ps, encode_ps;
    ComPtr<ID3D11DepthStencilState> depth_always;
    ComPtr<ID3D11RasterizerState> scissor;
    // Sized to the scene target.
    unsigned width{}, height{}, samples{};
    DXGI_FORMAT depth_format{DXGI_FORMAT_UNKNOWN};
    ComPtr<ID3D11Texture2D> color_copy, depth_copy, depth, hdr;
    ComPtr<ID3D11ShaderResourceView> color_srv, depth_copy_srv, depth_srv, hdr_srv;
    ComPtr<ID3D11DepthStencilView> depth_dsv, depth_read_dsv;
    ComPtr<ID3D11RenderTargetView> hdr_rtv;

    explicit Hdr(ID3D11Device* device)
    {
        const auto v = compile_hdr("vs", "vs_5_0");
        require(device->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs), "smoke hdr vs");
        const auto pixel = [&](const char* entry, ComPtr<ID3D11PixelShader>& out) {
            const auto code = compile_hdr(entry, "ps_5_0");
            require(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &out), entry);
        };
        pixel("ps_depth", depth_ps);
        pixel("ps_depth_ms", depth_ms_ps);
        pixel("ps_decode", decode_ps);
        pixel("ps_encode", encode_ps);
        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable = TRUE;
        ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        ds.DepthFunc = D3D11_COMPARISON_ALWAYS;
        require(device->CreateDepthStencilState(&ds, &depth_always), "smoke hdr depth");
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.ScissorEnable = TRUE;
        rs.DepthClipEnable = TRUE;
        require(device->CreateRasterizerState(&rs, &scissor), "smoke hdr scissor");
    }

    // Ef: the copies match the scene target's size, sample count and depth format.
    void size(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& color, const D3D11_TEXTURE2D_DESC* scene_depth)
    {
        const auto format = scene_depth ? scene_depth->Format : DXGI_FORMAT_UNKNOWN;
        if (hdr && width == color.Width && height == color.Height && samples == color.SampleDesc.Count &&
            depth_format == format)
            return;
        color_copy.Reset(); depth_copy.Reset(); depth.Reset(); hdr.Reset();
        color_srv.Reset(); depth_copy_srv.Reset(); depth_srv.Reset(); hdr_srv.Reset();
        depth_dsv.Reset(); depth_read_dsv.Reset(); hdr_rtv.Reset();
        width = color.Width;
        height = color.Height;
        samples = color.SampleDesc.Count;
        depth_format = format;
        D3D11_TEXTURE2D_DESC d{};
        d.Width = width;
        d.Height = height;
        d.MipLevels = d.ArraySize = 1;
        d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&d, nullptr, &color_copy), "smoke scene color copy");
        require(device->CreateShaderResourceView(color_copy.Get(), nullptr, &color_srv), "smoke scene color view");
        d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        require(device->CreateTexture2D(&d, nullptr, &hdr), "smoke hdr target");
        require(device->CreateShaderResourceView(hdr.Get(), nullptr, &hdr_srv), "smoke hdr view");
        require(device->CreateRenderTargetView(hdr.Get(), nullptr, &hdr_rtv), "smoke hdr rtv");
        d.Format = DXGI_FORMAT_R32_TYPELESS;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
        require(device->CreateTexture2D(&d, nullptr, &depth), "smoke scene depth");
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = DXGI_FORMAT_R32_FLOAT;
        sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels = 1;
        require(device->CreateShaderResourceView(depth.Get(), &sv, &depth_srv), "smoke scene depth view");
        D3D11_DEPTH_STENCIL_VIEW_DESC dv{};
        dv.Format = DXGI_FORMAT_D32_FLOAT;
        dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        require(device->CreateDepthStencilView(depth.Get(), &dv, &depth_dsv), "smoke scene depth dsv");
        dv.Flags = D3D11_DSV_READ_ONLY_DEPTH;
        require(device->CreateDepthStencilView(depth.Get(), &dv, &depth_read_dsv), "smoke scene depth read dsv");
        if (scene_depth) {
            // Only 32-bit float scene depth is read (the map and arena depth buffers).
            if (format != DXGI_FORMAT_D32_FLOAT && format != DXGI_FORMAT_R32_TYPELESS)
                throw std::runtime_error("smoke hdr: unsupported scene depth format");
            auto c = *scene_depth;
            c.Format = DXGI_FORMAT_R32_TYPELESS;
            c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            c.MiscFlags = 0;
            c.CPUAccessFlags = 0;
            c.Usage = D3D11_USAGE_DEFAULT;
            require(device->CreateTexture2D(&c, nullptr, &depth_copy), "smoke depth copy");
            D3D11_SHADER_RESOURCE_VIEW_DESC cv{};
            cv.Format = DXGI_FORMAT_R32_FLOAT;
            cv.ViewDimension = c.SampleDesc.Count > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
            cv.Texture2D.MipLevels = 1;
            require(device->CreateShaderResourceView(depth_copy.Get(), &cv, &depth_copy_srv), "smoke depth copy view");
        }
    }

};

AgentSmoke::AgentSmoke(ID3D11Device* device, const std::filesystem::path& root) : device_(device)
{
    std::vector<std::filesystem::path> dirs;
    if (const auto* env = _wgetenv(L"AIMVAL_PACK_ROOT"); env && *env) dirs.push_back(std::filesystem::path(env) / "smoke");
    dirs.push_back(av::pack_root(root) / "smoke");
    std::error_code ec;
    for (const auto& d : dirs) {
        if (std::filesystem::is_directory(d, ec)) {
            dir_ = d;
            break;
        }
    }
    if (dir_.empty()) av::log(av::LogLevel::warning, "Agent smoke packs not found (run tools/smoke_hlsl.py)");

    view_ = make_buffer(device, 256 * 16, D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
    host_ = make_buffer(device, 32, D3D11_BIND_CONSTANT_BUFFER, nullptr, true);
    std::vector<float> zeros(256 * 4, 0.f);
    zeros_ = make_buffer(device, UINT(zeros.size() * 4), D3D11_BIND_CONSTANT_BUFFER, zeros.data(), false);

    const auto texture = [&](const void* pixels, DXGI_FORMAT format, UINT pitch) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        const D3D11_SUBRESOURCE_DATA init{pixels, pitch, 0};
        ComPtr<ID3D11Texture2D> image;
        require(device->CreateTexture2D(&desc, &init, &image), "1x1 texture");
        ComPtr<ID3D11ShaderResourceView> view;
        require(device->CreateShaderResourceView(image.Get(), nullptr, &view), "1x1 view");
        return view;
    };
    const std::uint8_t white[4] = {255, 255, 255, 255};
    white_ = texture(white, DXGI_FORMAT_R8G8B8A8_UNORM, 4);
    const float far_depth = 1.f;
    far_depth_ = texture(&far_depth, DXGI_FORMAT_R32_FLOAT, 4);
    {
        D3D11_TEXTURE3D_DESC desc{};
        desc.Width = desc.Height = desc.Depth = desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        const std::uint8_t black[4] = {0, 0, 0, 255};
        const D3D11_SUBRESOURCE_DATA init{black, 4, 4};
        ComPtr<ID3D11Texture3D> image;
        require(device->CreateTexture3D(&desc, &init, &image), "3d dummy");
        require(device->CreateShaderResourceView(image.Get(), nullptr, &black3d_), "3d dummy view");
    }
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &point_), "point sampler");

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_BACK;
    raster.DepthClipEnable = TRUE;
    // smoke-front-face-v1: WebGL's front faces are counter-clockwise (three.js FrontSide, and
    // gl_FrontFacing feeds the materials' lighting and opacity masks); D3D's default is clockwise.
    raster.FrontCounterClockwise = TRUE;
    require(device->CreateRasterizerState(&raster, &cull_back_), "raster");
    raster.CullMode = D3D11_CULL_NONE;
    require(device->CreateRasterizerState(&raster, &cull_none_), "raster");

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &translucent_), "blend");
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    require(device->CreateBlendState(&blend, &additive_), "blend");
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
    require(device->CreateBlendState(&blend, &modulate_), "blend");

    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &depth_write_), "depth");
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    require(device->CreateDepthStencilState(&depth, &depth_read_), "depth");

    const float uv[8] = {0, 0, 0, 1, 1, 1, 1, 0};  // pF
    quad_uv_ = make_buffer(device, sizeof(uv), D3D11_BIND_VERTEX_BUFFER, uv, false);
    const std::uint16_t index[6] = {0, 2, 3, 0, 1, 2};  // KF
    quad_index_ = make_buffer(device, sizeof(index), D3D11_BIND_INDEX_BUFFER, index, false);
}

AgentSmoke::~AgentSmoke() = default;

void AgentSmoke::reset() { clouds_.clear(); }

AgentSmoke::Pack* AgentSmoke::pack(ID3D11DeviceContext* context, const std::string& agent, const std::string& team)
{
    const auto key = agent + "-" + team;
    if (const auto it = packs_.find(key); it != packs_.end()) return it->second.get();
    auto& slot = packs_[key];
    if (dir_.empty()) return nullptr;
    const auto file = dir_ / ("smoke-" + key + ".json");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return nullptr;
    try {
        auto p = std::make_unique<Pack>();
        p->data = av::read_json(file);
        p->bin = av::assets::read_asset_bytes(dir_ / p->data.at("bin").get<std::string>());
        p->telegraph_lead = p->data.value("telegraphLead", 0.0);
        p->lift = p->data.value("lift", 0.0);
        auto* device = device_.Get();
        for (const auto& item : p->data.at("materials").items()) load_material(device, p->materials[item.key()], item.value());
        for (const auto& item : p->data.at("meshes").items()) {
            const auto& name = item.key();
            const auto& m = item.value();
            Mesh mesh;
            const auto vertices = m.at("vertices").get<std::size_t>();
            std::size_t offset = m.at("offset").get<std::size_t>();
            const auto take = [&](std::size_t floats) {
                if (offset + floats * 4 > p->bin.size()) throw std::runtime_error("mesh past end of bin");
                const auto* data = reinterpret_cast<const float*>(p->bin.data() + offset);
                offset += floats * 4;
                return std::vector<float>(data, data + floats);
            };
            const auto pos = take(vertices * 3);
            const auto tangent = take(vertices * 4);
            const auto normal = take(vertices * 3);
            const int uv_channels = m.value("uvChannels", 1);
            std::vector<std::vector<float>> uvs;
            for (int s = 0; s < uv_channels; ++s) uvs.push_back(take(vertices * 2));
            std::vector<float> colors = m.value("hasColors", false) ? take(vertices * 4)
                                                                    : std::vector<float>(vertices * 4, 1.f);
            const auto index_count = m.at("indices").get<std::size_t>();
            if (offset + index_count * 4 > p->bin.size()) throw std::runtime_error("indices past end of bin");
            const auto* indices = reinterpret_cast<const std::uint32_t*>(p->bin.data() + offset);
            const auto stream = [&](int slot, const std::vector<float>& data, UINT components) {
                mesh.streams[std::size_t(slot)] =
                    make_buffer(device, UINT(data.size() * 4), D3D11_BIND_VERTEX_BUFFER, data.data(), false);
                mesh.strides[std::size_t(slot)] = components * 4;
            };
            stream(0, pos, 3);
            stream(1, normal, 3);
            stream(2, tangent, 4);
            stream(3, colors, 4);
            for (int s = 0; s < 4; ++s) stream(4 + s, uvs[std::size_t(std::min(s, uv_channels - 1))], 2);
            mesh.index = make_buffer(device, UINT(index_count * 4), D3D11_BIND_INDEX_BUFFER, indices, false);
            mesh.index_count = UINT(index_count);
            p->meshes.emplace(name, std::move(mesh));
        }
        for (const auto& image : p->data.at("images")) {
            Pack::Image out;
            out.address_x = image.value("addressX", std::string{"TA_Wrap"});
            out.address_y = image.value("addressY", std::string{"TA_Wrap"});
            try {
                const auto start = image.at("offset").get<std::size_t>();
                const auto length = image.at("byteLength").get<std::size_t>();
                const bool srgb = image.value("srgb", false);
                const auto decoded = av::assets::decode_image(
                    std::span<const std::byte>(p->bin.data() + start, length), image.value("mime", std::string{}),
                    srgb ? av::assets::ImageUsage::color : av::assets::ImageUsage::linear);
                if (decoded.mips.empty() || decoded.format != av::assets::TextureFormat::rgba8)
                    throw std::runtime_error("unsupported image format");
                const auto& mip = decoded.mips.front();
                if (mip.bytes.size() < std::size_t(mip.width) * mip.height * 4)
                    throw std::runtime_error("short image");
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = mip.width;
                desc.Height = mip.height;
                desc.MipLevels = 0;
                desc.ArraySize = 1;
                desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                ComPtr<ID3D11Texture2D> tex;
                require(device->CreateTexture2D(&desc, nullptr, &tex), "image");
                context->UpdateSubresource(tex.Get(), 0, nullptr, mip.bytes.data(), mip.width * 4, 0);
                require(device->CreateShaderResourceView(tex.Get(), nullptr, &out.srv), "image view");
                context->GenerateMips(out.srv.Get());
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::string("Agent smoke image skipped: ") + e.what());
            }
            p->images.push_back(std::move(out));
        }
        for (const auto& item : p->data.at("systems").items()) {
            const auto& name = item.key();
            const auto& emitters = item.value().at("emitters");
            for (std::size_t i = 0; i < emitters.size(); ++i)
                p->templates.emplace(name + "|" + std::to_string(i), parse_template(emitters[i]));
        }
        slot = std::move(p);
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, "Agent smoke pack " + key + " failed: " + e.what());
        slot.reset();
    }
    return slot.get();
}

namespace {

ID3D11SamplerState* pack_sampler(ID3D11Device* device, AgentSmoke::Pack& pack, const std::string& x, const std::string& y)
{
    const auto key = x + "|" + y;
    auto& s = pack.samplers[key];
    if (!s) {
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_ANISOTROPIC;  // three: LinearMipmapLinear, anisotropy 4
        desc.MaxAnisotropy = 4;
        desc.AddressU = address(x);
        desc.AddressV = address(y);
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&desc, &s), "pack sampler");
    }
    return s.Get();
}

} // namespace

void AgentSmoke::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                      unsigned width, unsigned height, const av::MapCamera& camera, double now,
                      std::span<const SmokeNode> nodes)
{
    if (!width || !height) return;
    // Clouds follow the node list (player-smoke-cache.mjs pool, without reuse).
    std::set<std::string> wanted;
    for (const auto& node : nodes) {
        wanted.insert(node.id);
        if (clouds_.contains(node.id)) continue;
        const auto* agent_spec = smoke_spec(node.agent);
        auto* p = agent_spec ? pack(context, node.agent, node.team) : nullptr;
        if (!p) continue;
        // CnrSARj_.js aimSmokeSpec: a Studio smoke can set its life (seconds, at most 1800).
        auto timing = *agent_spec;
        if (node.life > 0) timing.life = std::min(1800.0, node.life);
        const auto* spec = &timing;
        try {
            auto cloud = std::make_unique<Cloud>();
            cloud->node = node;
            cloud->pack = p;
            cloud->start = spec->delay;
            cloud->end = spec->delay + spec->life;
            cloud->gone = smoke_end(*spec) + gone_pad;
            cloud->center = {node.position[0], node.position[1] + spec->lift, node.position[2]};
            cloud->radius = spec->radius;
            cloud->seed = fnv(node.id);
            cloud->rand = Rng(cloud->seed);
            const auto i = to_ue(node.position[0], node.position[1], node.position[2]);
            const V3 e{i[0], i[1], i[2] + p->lift};
            std::uint32_t flag = 32768;
            std::memcpy(&cloud->primitive_data[0], &flag, 4);
            for (int k = 0; k < 3; ++k) cloud->primitive_data[96 + k] = float(i[k]);
            cloud->primitive = make_buffer(device_.Get(), 256 * 4, D3D11_BIND_CONSTANT_BUFFER,
                                           cloud->primitive_data.data(), false);
            for (const auto& phase : p->data.at("phases")) {
                const auto name = phase.at("system").get<std::string>();
                const auto& sys_json = p->data.at("systems").at(name);
                auto sys = std::make_unique<System>();
                sys->role = phase.value("role", std::string{"loop"});
                sys->pos = e;
                sys->scale = phase.value("scale", 1.0);
                const auto count = sys_json.at("emitters").size();
                sys->emitters.resize(count);
                for (std::size_t k = 0; k < count; ++k) {
                    auto& em = sys->emitters[k];
                    em.tpl = &p->templates.at(name + "|" + std::to_string(k));
                    em.sys = sys.get();
                    em.fired.assign(em.tpl->burst.size(), false);
                }
                static const std::map<std::string, int> roles{{"intro", 0}, {"loop", 1}, {"telegraph", 2}, {"outro", 3}};
                for (auto& em : sys->emitters) {
                    const auto mat = p->materials.find(em.tpl->mat_id);
                    if (mat == p->materials.end()) continue;
                    auto d = std::make_unique<Draw>();
                    d->em = &em;
                    d->mat = &mat->second;
                    d->sprite = em.tpl->mesh.empty();
                    d->role = roles.contains(sys->role) ? roles.at(sys->role) : 0;
                    d->capacity = capacity(*em.tpl);
                    if (!d->sprite) {
                        const auto mesh = p->meshes.find(em.tpl->mesh);
                        if (mesh == p->meshes.end()) continue;
                        d->mesh = &mesh->second;
                        d->primitive_cb = cloud->primitive;  // gf: one Primitive block per cloud
                    }
                    // Every instance stream the sync code writes, read by the shader or not.
                    for (int a = 0; a < 16; ++a) {
                        const int n = d->sprite ? sprite_instance_components(a) : mesh_instance_components(a);
                        if (n) d->data[std::size_t(a)].assign(std::size_t(d->capacity) * std::size_t(n), 0.f);
                    }
                    // Input layout from the shader's inputs, one vertex buffer slot per attribute.
                    std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
                    std::vector<std::string> names;
                    names.reserve(d->mat->inputs.size());
                    for (const auto& [in_name, type] : d->mat->inputs) {
                        const int attribute = std::stoi(in_name.substr(std::string("a_ATTRIBUTE").size()));
                        const int instanced = d->sprite ? sprite_instance_components(attribute)
                                                        : mesh_instance_components(attribute);
                        const int per_vertex = d->sprite ? (attribute == 4 ? 2 : 0) : mesh_vertex_components(attribute);
                        const bool integer = type.starts_with("int");
                        const int components = instanced ? instanced : per_vertex ? per_vertex : 4;
                        names.push_back("A_ATTRIBUTE");
                        D3D11_INPUT_ELEMENT_DESC el{};
                        el.SemanticIndex = UINT(attribute);
                        el.Format = stream_format(components, integer);
                        el.InputSlot = UINT(attribute);
                        el.AlignedByteOffset = 0;
                        el.InputSlotClass = per_vertex ? D3D11_INPUT_PER_VERTEX_DATA : D3D11_INPUT_PER_INSTANCE_DATA;
                        el.InstanceDataStepRate = per_vertex ? 0 : 1;
                        elements.push_back(el);
                        if (!per_vertex) {
                            d->data[std::size_t(attribute)].assign(std::size_t(d->capacity) * std::size_t(components), 0.f);
                            d->instance[std::size_t(attribute)] = make_buffer(
                                device_.Get(), UINT(d->capacity * components * 4), D3D11_BIND_VERTEX_BUFFER,
                                nullptr, true);
                        }
                    }
                    for (std::size_t k = 0; k < elements.size(); ++k) elements[k].SemanticName = names[k].c_str();
                    require(device_->CreateInputLayout(elements.data(), UINT(elements.size()), d->mat->vs_code.data(),
                                                       d->mat->vs_code.size(), &d->layout),
                            "input layout");
                    // Material block (wE: Vg(max(size, len/4)) filled with the material floats).
                    int material_rows = 0;
                    for (const auto& cb : d->mat->cbs)
                        if (cb.ub == "Material") material_rows = std::max(material_rows, cb.size);
                    material_rows = std::max(material_rows, int((d->mat->material.size() + 3) / 4));
                    std::vector<float> material(std::size_t(material_rows) * 4, 0.f);
                    std::copy(d->mat->material.begin(), d->mat->material.end(), material.begin());
                    d->material_cb = make_buffer(device_.Get(), UINT(material.size() * 4), D3D11_BIND_CONSTANT_BUFFER,
                                                 material.data(), false);
                    if (d->sprite) {
                        auto prim = cloud->primitive_data;
                        const double s = sys->scale;
                        const auto& r = sys->r;
                        const std::array<std::array<double, 3>, 4> rows = em.tpl->local
                            ? std::array<std::array<double, 3>, 4>{{{r[0] * s, r[3] * s, r[6] * s},
                                                                    {r[1] * s, r[4] * s, r[7] * s},
                                                                    {r[2] * s, r[5] * s, r[8] * s},
                                                                    {sys->pos[0], sys->pos[1], sys->pos[2]}}}
                            : std::array<std::array<double, 3>, 4>{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}};
                        for (int row = 0; row < 4; ++row) {
                            for (int c = 0; c < 3; ++c) prim[std::size_t((2 + row) * 4 + c)] = float(rows[std::size_t(row)][std::size_t(c)]);
                            prim[std::size_t((2 + row) * 4 + 3)] = row == 3 ? 1.f : 0.f;
                        }
                        d->primitive_cb = make_buffer(device_.Get(), UINT(prim.size() * 4), D3D11_BIND_CONSTANT_BUFFER,
                                                      prim.data(), false);
                        std::array<float, 44> vf{};
                        fill_sprite_vf(vf.data(), *em.tpl, sys->r);
                        d->sprite_cb = make_buffer(device_.Get(), UINT(vf.size() * 4), D3D11_BIND_CONSTANT_BUFFER,
                                                   vf.data(), false);
                    }
                    for (const auto& t : d->mat->textures) {
                        ID3D11ShaderResourceView* srv = t.volume ? black3d_.Get() : white_.Get();
                        ID3D11SamplerState* sampler = point_.Get();
                        if (t.kind == "asset" && t.image >= 0 && std::size_t(t.image) < p->images.size() &&
                            p->images[std::size_t(t.image)].srv) {
                            const auto& img = p->images[std::size_t(t.image)];
                            srv = img.srv.Get();
                            auto x = img.address_x, y = img.address_y;
                            if (t.sampler_source == "SSM_Wrap_WorldGroupSettings") x = y = "TA_Wrap";
                            if (t.sampler_source == "SSM_Clamp_WorldGroupSettings") x = y = "TA_Clamp";
                            sampler = pack_sampler(device_.Get(), *p, x, y);
                        } else if (t.kind == "sceneDepth") {
                            srv = far_depth_.Get();
                        }
                        d->srvs.emplace_back(srv);
                        d->samplers.emplace_back(sampler);
                    }
                    cloud->draws.push_back(std::move(d));
                }
                cloud->systems.push_back(std::move(sys));
            }
            clouds_.emplace(node.id, std::move(cloud));
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Agent smoke cloud failed: ") + e.what());
        }
    }
    std::erase_if(clouds_, [&](const auto& entry) { return !wanted.contains(entry.first); });

    std::vector<Cloud*> live;
    for (auto& [id, cloud] : clouds_) {
        const double w = now - cloud->node.at;
        if (cloud->live(w)) live.push_back(cloud.get());
        else if (w < 0) cloud->sim_t.reset();
    }
    if (live.empty()) return;

    std::array<float, 256 * 4> view{};
    const auto cam = fill_view(view.data(), camera, width, height, now);
    write_dynamic(context, view_.Get(), view.data(), sizeof(view));
    const float host[8] = {float(height), near_cm, camera_near, camera_far, 1.f, 0, 0, 0};  // u_sv, u_host.x = encode
    write_dynamic(context, host_.Get(), host, sizeof(host));

    const glm::dvec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const auto distance = [&](const Cloud* c) {
        return (c->center[0] - eye.x) * (c->center[0] - eye.x) + (c->center[1] - eye.y) * (c->center[1] - eye.y) +
               (c->center[2] - eye.z) * (c->center[2] - eye.z);
    };
    std::sort(live.begin(), live.end(), [&](const Cloud* a, const Cloud* b) { return distance(b) < distance(a); });
    const V3 camera_ue{cam.x, cam.y, cam.z};
    std::vector<Draw*> opaque, translucent;
    for (std::size_t index = 0; index < live.size(); ++index) {
        auto* cloud = live[index];
        cloud->simulate_to(now - cloud->node.at);
        for (auto& d : cloud->draws) {
            if (d->sprite) {
                sync_sprite(*d, camera_ue);
            } else {
                sync_mesh(*d, camera_ue);
                mesh_cam_off(*d, camera_ue);
            }
            d->order = int(index) * 1000 + d->role * 100 + d->em->tpl->i;
            if (!d->count) continue;
            (d->mat->translucent ? translucent : opaque).push_back(d.get());
        }
    }
    const auto by_order = [](const Draw* a, const Draw* b) { return a->order < b->order; };
    std::stable_sort(opaque.begin(), opaque.end(), by_order);
    std::stable_sort(translucent.begin(), translucent.end(), by_order);

    // If: the screen box of every live cloud (radius * 1.8 + 1.5 m cube), 2 px wider; a corner at or
    // behind the near plane takes the whole screen. No box, nothing drawn.
    D3D11_RECT region{0, 0, LONG(width), LONG(height)};
    {
        const auto f = av::map_forward(camera.yaw, camera.pitch);
        const glm::dvec3 forward{f[0], f[1], f[2]};
        glm::dmat4 view = glm::lookAtRH(eye, eye + forward, glm::dvec3{0, 1, 0});
        if (camera.roll != 0.f) view = glm::rotate(glm::dmat4{1}, double(camera.roll), glm::dvec3{0, 0, 1}) * view;
        const double tan_y = std::tan(double(camera.fov_16_9) * (pi / 360)) * 9 / 16;
        const glm::dmat4 clip = glm::perspectiveRH_ZO(std::atan(tan_y) * 2, double(width) / double(height),
                                                      double(camera_near), double(camera_far)) * view;
        double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
        bool whole = false;
        for (const auto* cloud : live) {
            const double o = cloud->radius * 1.8 + 1.5;
            for (int k = 0; k < 8 && !whole; ++k) {
                const glm::dvec4 at = clip * glm::dvec4{cloud->center[0] + (k & 1 ? o : -o),
                                                        cloud->center[1] + (k & 2 ? o : -o),
                                                        cloud->center[2] + (k & 4 ? o : -o), 1};
                if (at.w <= camera_near) { whole = true; break; }
                const double sx = at.x / at.w * .5 + .5, sy = at.y / at.w * .5 + .5;
                x0 = std::min(x0, sx); y0 = std::min(y0, sy); x1 = std::max(x1, sx); y1 = std::max(y1, sy);
            }
        }
        if (!whole) {
            // GL rows count from the bottom; D3D scissor rows from the top.
            const LONG left = std::max(0L, LONG(std::floor(x0 * width)) - 2);
            const LONG right = std::min(LONG(width), LONG(std::ceil(x1 * width)) + 2);
            const LONG bottom_up0 = std::max(0L, LONG(std::floor(y0 * height)) - 2);
            const LONG bottom_up1 = std::min(LONG(height), LONG(std::ceil(y1 * height)) + 2);
            if (right <= left || bottom_up1 <= bottom_up0) return;
            region = {left, LONG(height) - bottom_up1, right, LONG(height) - bottom_up0};
        }
    }

    context->OMSetRenderTargets(1, &target, depth);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    ID3D11ShaderResourceView* scene_depth_srv = nullptr; // smoke-hdr-v1: else far_depth_ (fallback)
    const auto render = [&](Draw& d) {
        const auto& m = *d.mat;
        for (int a = 0; a < 16; ++a) {
            if (d.instance[std::size_t(a)])
                write_dynamic(context, d.instance[std::size_t(a)].Get(), d.data[std::size_t(a)].data(),
                              std::size_t(d.count) * (d.data[std::size_t(a)].size() / d.capacity) * 4);
        }
        context->IASetInputLayout(d.layout.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        std::array<ID3D11Buffer*, 16> buffers{};
        std::array<UINT, 16> strides{}, offsets{};
        for (const auto& [in_name, type] : m.inputs) {
            const int a = std::stoi(in_name.substr(std::string("a_ATTRIBUTE").size()));
            if (d.instance[std::size_t(a)]) {
                buffers[std::size_t(a)] = d.instance[std::size_t(a)].Get();
                strides[std::size_t(a)] = UINT(d.data[std::size_t(a)].size() / d.capacity * 4);
            } else if (d.sprite) {
                buffers[std::size_t(a)] = quad_uv_.Get();
                strides[std::size_t(a)] = 8;
            } else if (a < 8) {
                buffers[std::size_t(a)] = d.mesh->streams[std::size_t(a)].Get();
                strides[std::size_t(a)] = d.mesh->strides[std::size_t(a)];
            }
        }
        context->IASetVertexBuffers(0, 16, buffers.data(), strides.data(), offsets.data());
        context->VSSetShader(m.vs.Get(), nullptr, 0);
        context->PSSetShader(m.ps.Get(), nullptr, 0);
        for (const auto& cb : m.cbs) {
            ID3D11Buffer* b = zeros_.Get();
            if (cb.ub == "View") b = view_.Get();
            else if (cb.ub == "Primitive") b = d.primitive_cb.Get();
            else if (cb.ub == "Material") b = d.material_cb.Get();
            else if (cb.ub == "SpriteVF" && d.sprite_cb) b = d.sprite_cb.Get();
            if (!b) b = zeros_.Get();
            if (cb.vs) context->VSSetConstantBuffers(UINT(cb.slot), 1, &b);
            else context->PSSetConstantBuffers(UINT(cb.slot), 1, &b);
        }
        context->VSSetConstantBuffers(UINT(m.host_vs), 1, host_.GetAddressOf());
        context->PSSetConstantBuffers(UINT(m.host_ps), 1, host_.GetAddressOf());
        for (std::size_t t = 0; t < m.textures.size(); ++t) {
            ID3D11ShaderResourceView* srv = scene_depth_srv && m.textures[t].kind == "sceneDepth"
                ? scene_depth_srv : d.srvs[t].Get();
            ID3D11SamplerState* sampler = d.samplers[t].Get();
            if (m.textures[t].vs) {
                context->VSSetShaderResources(UINT(m.textures[t].slot), 1, &srv);
                context->VSSetSamplers(UINT(m.textures[t].slot), 1, &sampler);
            } else {
                context->PSSetShaderResources(UINT(m.textures[t].slot), 1, &srv);
                context->PSSetSamplers(UINT(m.textures[t].slot), 1, &sampler);
            }
        }
        context->RSSetState(m.two_sided ? cull_none_.Get() : cull_back_.Get());
        if (m.translucent) {
            ID3D11BlendState* b = m.blend == "Additive" ? additive_.Get()
                : m.blend == "Modulate" ? modulate_.Get() : translucent_.Get();
            context->OMSetBlendState(b, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth_read_.Get(), 0);
        } else {
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth_write_.Get(), 0);
        }
        if (d.sprite) {
            context->IASetIndexBuffer(quad_index_.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexedInstanced(6, d.count, 0, 0, 0);
        } else {
            context->IASetIndexBuffer(d.mesh->index.Get(), DXGI_FORMAT_R32_UINT, 0);
            context->DrawIndexedInstanced(d.mesh->index_count, d.count, 0, 0, 0);
        }
    };
    for (auto* d : opaque) render(*d);
    if (!translucent.empty() && !draw_hdr(context, target, depth, width, height, region,
                                          [&](ID3D11ShaderResourceView* scene_depth) {
                                              scene_depth_srv = scene_depth;
                                              const float linear[8] = {float(height), near_cm, camera_near,
                                                                       camera_far, 0.f, 0, 0, 0};
                                              write_dynamic(context, host_.Get(), linear, sizeof(linear));
                                              for (auto* d : translucent) render(*d);
                                          })) {
        // The web's fallback (O): encoded straight into the 8-bit scene with hardware depth.
        context->OMSetRenderTargets(1, &target, depth);
        context->RSSetViewports(1, &viewport);
        for (auto* d : translucent) render(*d);
    }

    ID3D11Buffer* none[16]{};
    context->IASetVertexBuffers(0, 16, none, std::array<UINT, 16>{}.data(), std::array<UINT, 16>{}.data());
    ID3D11ShaderResourceView* no_srv[8]{};
    context->VSSetShaderResources(0, 8, no_srv);
    context->PSSetShaderResources(0, 8, no_srv);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
}

bool AgentSmoke::draw_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                          ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                          const D3D11_RECT& region,
                          const std::function<void(ID3D11ShaderResourceView*)>& layers)
{
    if (hdr_failed_) return false;
    ComPtr<ID3D11Texture2D> color_tex, depth_tex;
    D3D11_TEXTURE2D_DESC color{}, depth_desc{};
    try {
        ComPtr<ID3D11Resource> resource;
        target->GetResource(&resource);
        if (FAILED(resource.As(&color_tex))) return false;
        color_tex->GetDesc(&color);
        if (color.Format != DXGI_FORMAT_R8G8B8A8_UNORM || color.Width != width || color.Height != height)
            return false;
        if (depth) {
            ComPtr<ID3D11Resource> depth_resource;
            depth->GetResource(&depth_resource);
            if (FAILED(depth_resource.As(&depth_tex))) return false;
            depth_tex->GetDesc(&depth_desc);
            if (depth_desc.Width != width || depth_desc.Height != height ||
                depth_desc.SampleDesc.Count != color.SampleDesc.Count)
                return false;
        }
        if (!hdr_) hdr_ = std::make_unique<Hdr>(device_.Get());
        hdr_->size(device_.Get(), color, depth ? &depth_desc : nullptr);
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, std::string("Smoke HDR pass off (fallback path): ") + e.what());
        hdr_failed_ = true;
        hdr_.reset();
        return false;
    }
    auto& h = *hdr_;
    ID3D11ShaderResourceView* none[8]{};
    const auto quad = [&](ID3D11PixelShader* ps, ID3D11ShaderResourceView* srv) {
        context->RSSetState(h.scissor.Get());
        context->RSSetScissorRects(1, &region);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(h.vs.Get(), nullptr, 0);
        context->PSSetShader(ps, nullptr, 0);
        context->PSSetShaderResources(0, 1, &srv);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->Draw(3, 0);
        context->PSSetShaderResources(0, 8, none);
    };
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    // u: copy the scene color and depth (whole, like the blit's source framebuffer).
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (color.SampleDesc.Count > 1)
        context->ResolveSubresource(h.color_copy.Get(), 0, color_tex.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    else
        context->CopyResource(h.color_copy.Get(), color_tex.Get());
    if (depth) {
        context->CopyResource(h.depth_copy.Get(), depth_tex.Get());
        context->OMSetRenderTargets(0, nullptr, h.depth_dsv.Get());
        context->OMSetDepthStencilState(h.depth_always.Get(), 0);
        quad(depth_desc.SampleDesc.Count > 1 ? h.depth_ms_ps.Get() : h.depth_ps.Get(), h.depth_copy_srv.Get());
    } else {
        context->ClearDepthStencilView(h.depth_dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    }
    // Cf: the scene copy, linear, into the half-float target.
    context->OMSetRenderTargets(1, h.hdr_rtv.GetAddressOf(), nullptr);
    context->OMSetDepthStencilState(nullptr, 0);
    quad(h.decode_ps.Get(), h.color_srv.Get());
    // The translucent layers, u_encode 0, behind the scene depth (gl_FragCoord.z > depth discards).
    context->OMSetRenderTargets(1, h.hdr_rtv.GetAddressOf(), h.depth_read_dsv.Get());
    layers(h.depth_srv.Get());
    context->VSSetShaderResources(0, 8, none);
    context->PSSetShaderResources(0, 8, none);
    // Qf: clamped, encoded to sRGB, back into the scene.
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetDepthStencilState(nullptr, 0);
    quad(h.encode_ps.Get(), h.hdr_srv.Get());
    context->OMSetRenderTargets(1, &target, depth);
    return true;
}

} // namespace aimval
