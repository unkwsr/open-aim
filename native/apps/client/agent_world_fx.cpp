#include "agent_world_fx.hpp"

#include "av/core/path_text.hpp"

// agent-world-fx-v1: Iso world effects (shield orb, pop, timeout, timer bar, shield on a bot) and
// Raze world effects (satchel, LED, blast, rocket trail and blast, cast ring).
// port: original/app/site/local/iso-display.mjs
// port: original/app/site/local/iso-bot-shield.mjs
// port: original/app/site/local/raze-vfx.mjs
// port: original/app/site/local/raze-kit.mjs (timings)
// Spec: team/freebuff-vfx-spec.md 3.1, 3.2, 3.4, 4.1, 4.2, 4.3.

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"
#include "av/sim/abilities.hpp"

#include <d3dcompiler.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

// iso-display.mjs:16-22 (ORB_R, FRAME, GLOW, ORB_LIFE, BAR_W, BAR_H, BAR_Y, BIRTH, POP, TIMEOUT).
constexpr float kOrbRadius = .25f;
constexpr float kOrbFrame = .62f;
constexpr float kOrbGlow = 1.5f;
constexpr double kOrbLife = 3.0;
constexpr float kBarWidth = .5f, kBarHeight = .07f, kBarY = -.46f;
constexpr double kOrbBirth = .25, kOrbPop = .4, kOrbTimeout = .3;
// iso-bot-shield.mjs:27-30 (CM, CENTER, SIZE, FORM_RIM, FORM_FRAME, ENEMY).
constexpr float kBotFormRim = .3f, kBotFormFrame = .4f;

constexpr char mesh_shader[] = R"(
cbuffer Mesh : register(b0) {
    row_major float4x4 view_projection;
    row_major float4x4 model;
    float4 tint;
    float4 params;  // x time, y mode, z reveal/seed, w boost
    float4 extra;   // x enemy, yzw eye
};
Texture2D map0 : register(t0);
Texture2D map1 : register(t1);
SamplerState smp : register(s0);
float2 d3d(float2 uv) { return float2(uv.x, 1.0 - uv.y); }
float h31(float3 p) {
    p = frac(p * .1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}
float vnoise(float3 p) {
    float3 i = floor(p), f = frac(p);
    f = f * f * (3. - 2. * f);
    return lerp(lerp(lerp(h31(i), h31(i + float3(1, 0, 0)), f.x),
                     lerp(h31(i + float3(0, 1, 0)), h31(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(h31(i + float3(0, 0, 1)), h31(i + float3(1, 0, 1)), f.x),
                     lerp(h31(i + float3(0, 1, 1)), h31(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float fbm2(float3 p) { return .65 * vnoise(p) + .35 * vnoise(p * 2.1); }
struct In { float3 position : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };
struct Out { float4 position : SV_Position; float3 normal : TEXCOORD0; float3 world : TEXCOORD1;
             float2 uv : TEXCOORD2; float3 local : TEXCOORD3; };
Out vs(In input) {
    Out o;
    float3 p = input.position;
    if ((int)params.y == 12) { // reyna-display.mjs:65 orb vertex displacement
        float w = vnoise(p * 9. + float3(0., params.x * 1.6, params.z));
        p += input.normal * (w - .5) * .05;
    }
    float4 world = mul(float4(p, 1), model);
    o.position = mul(world, view_projection);
    o.world = world.xyz;
    // three.js normalMatrix: inverse transpose, so non-uniform scales (the 60 x 44.65 x 50 shield) bend
    // normals the right way. For model = S * R * T, n * S^-1 * R = (n / s^2) * (S * R).
    float3x3 m3 = (float3x3)model;
    float3 inv_s2 = 1. / max(float3(dot(m3[0], m3[0]), dot(m3[1], m3[1]), dot(m3[2], m3[2])), 1e-12);
    o.normal = normalize(mul(input.normal * inv_s2, m3));
    o.uv = input.uv;
    o.local = p;
    return o;
}
float4 ps(Out input) : SV_Target {
    int mode = (int)params.y;
    float time = params.x;
    float a = tint.a;
    float3 n = normalize(input.normal);
    float3 v = normalize(extra.yzw - input.world);
    if (mode == 0) { // iso-display.mjs:31-51 orb core: rim + scrolling shapes, additive
        float f = 1. - clamp(dot(n, v), 0., 1.);
        float rim = min(pow(f, 4.) * 2. * 2., 1.2);
        float3 s = map0.Sample(smp, d3d(float2(input.uv.x * 2., input.uv.y * .5 - time * .8))).rgb;
        float shape = s.r * (1. - s.b * .5);
        float3 c = float3(.066, .036, .667) * 1.1 + float3(.70, .25, 1) * shape * .35
                 + lerp(float3(.70, .25, 1), float3(1, .84, 1), .45) * rim * .8;
        return float4(c * a, 1);
    }
    if (mode == 1) { // iso-bot-shield.mjs:66-74 rim capsule, folding reveal
        float m = map0.Sample(smp, d3d(input.uv * float2(1.7, 1.))).r;
        float reveal = params.z;
        if (m > reveal * 1.02) discard;
        float edge = smoothstep(reveal - .08, reveal, m) * step(reveal, .999);
        float f = 1. - abs(dot(n, v));
        float rim = pow(f, 4.);
        float tri = map0.Sample(smp, d3d(input.uv * 3. + float2(.61, -time * .3))).r;
        float3 body = float3(.07, .06, .33) * (.55 + .45 * tri);
        float3 c = body + lerp(float3(.1, .15, 1.), float3(1.11, .78, 2.), rim) * (.427 * f + rim * 1.3);
        float3 enemy = float3(1, .08, .1) * extra.x;
        c = lerp(c, c * .35 + enemy * rim * 1.6, .55);
        c += float3(1.17, 1.46, 3.73) * edge * .5;
        return float4(c * a * params.w * .55, 1);
    }
    if (mode == 2) { // iso-bot-shield.mjs:76-81 outline (back side)
        float f = 1. - abs(dot(n, v));
        float l = smoothstep(.82, .97, f);
        float3 enemy = float3(1, .08, .1) * extra.x;
        return float4(lerp(float3(.81, .38, 1.), enemy, .7) * l * a * 1.4, 1);
    }
    if (mode == 3) { // iso-bot-shield.mjs:83-92 frame (frame-thin.png, uv 1.7 / 1.5, offset -.7 / -.4)
        float2 u = input.uv * float2(1.7, 1.5) + float2(-.7, -.4);
        float m = 0.;
        if (u.x > 0. && u.x < 1. && u.y > 0. && u.y < 1.) m = map0.Sample(smp, d3d(u)).r;
        float2 u2 = float2(1. - input.uv.x, input.uv.y) * float2(1.7, 1.5) + float2(-.7, -.4);
        if (u2.x > 0. && u2.x < 1. && u2.y > 0. && u2.y < 1.)
            m = max(m, map0.Sample(smp, d3d(u2)).r);
        return float4((tint.rgb + float3(.5, .45, .6) * m * m) * m * a, 1);
    }
    if (mode == 7) { // satchel body: satchel-color.png, simple key light (web MeshStandardMaterial)
        float d = max(dot(n, normalize(float3(.35, .8, .45))), 0.);
        float3 c = map0.Sample(smp, d3d(input.uv)).rgb * (.55 + .55 * d) * tint.rgb;
        return float4(c, a);
    }
    if (mode == 9) { // raze-vfx.mjs:75-77 CoreBoom flip-book dome, 16 fps over 15 frames
        float fr = min(time * 16., 15.);
        float i = floor(fr);
        float2 g = float2(fmod(i, 4.), 3. - floor(i / 4.));
        float2 q = input.local.zy * .5 + .5;
        float4 t = map0.Sample(smp, d3d((q + g) / 4.));
        if (t.a < .18) discard;
        float w = smoothstep(.25, .8, t.r);
        float3 c = lerp(float3(.3, .05, .02), tint.rgb * (1. - .75 * params.z), w);
        float al = smoothstep(.15, .5, t.a) * a;
        return float4(c, al);
    }
    if (mode == 10) { // shell quads (light pillar, base glow) use the uv radial falloff
        float2 p = input.uv * 2. - 1.;
        float g = saturate(1. - length(p));
        return float4(tint.rgb * g * a, g * a);
    }
    if (mode == 12) { // reyna-display.mjs:68-74 soul orb core
        float tear = fbm2(input.local * 14. + float3(time * .2, time * .5, params.z));
        if (tear < .33 * (1. - a) + .06) discard;
        float nv = vnoise(input.local * 7. + float3(-time * .2, -time * .2, params.z));
        float3 base = lerp(float3(.03, 0., .05), float3(.16, 0., .26), saturate(nv * 1.6));
        float vein = smoothstep(.04, 0., abs(fbm2(input.local * 11. + float3(params.z, time * .4, 0.)) - .5));
        float facing = saturate(dot(n, v));
        float fr = pow(1. - facing, 3.);
        float3 c = base + float3(1., .18, .75) * vein * (.6 + .4 * sin(time * 3. + params.z))
                 + float3(1., .42, .88) * min(fr * 3., 1.6) + float3(.9, .3, 1.) * pow(facing, 8.) * .35;
        return float4(c * a, 1.);
    }
    if (mode == 13) { // reyna-display.mjs:80-83 tar disc
        float2 d = input.uv - .5;
        float r = length(d) * 2.;
        if (r > 1.) discard;
        float ang = atan2(d.y, d.x);
        float streak = fbm2(float3(ang * 2.5 + params.z, r * 3. - time * .6, params.z));
        float ramp = saturate(1. - r);
        float o = smoothstep(.35, .75, streak) * ramp * ramp * a;
        float hi = smoothstep(.62, .8, streak) * ramp;
        return float4(lerp(lerp(tint.rgb, float3(.014413, 0., .02), streak),
                           float3(.7, .04, .55), hi * .7), o * .9);
    }
    float vy = input.local.y;
    if (mode == 14) { // iso-bot-shield.mjs:106-111 HexaFire on the capsule bottom (map0 hexa, map1 clouds)
        float h = saturate((vy + .023) / .022);
        float e = map0.Sample(smp, d3d(float2(input.uv.x, input.uv.y * .5 - time * .2))).r;
        float cl = map1.Sample(smp, d3d(float2(input.uv.x * 2. + .257, input.uv.y - time * .4))).r;
        float k = clamp(e * .3 + cl * e * 1.6, 0., 1.5) * (1. - h) * (1. - h);
        return float4(float3(.249, .095, .531) * 2. * k * a * 1.4, 1.);
    }
    if (mode == 15) { // iso-bot-shield.mjs:115-116 BaseStatic dark gradient (normal blending)
        float h = saturate((vy + .023) / .022);
        return float4(float3(.04, .03, .26) * .6, pow(1. - h, 6.) * .55 * a);
    }
    if (mode == 16) { // iso-bot-shield.mjs:122-123 light pillar
        float h = saturate(vy / .13);
        return float4(float3(.26, .015, .086) * 2.5 * (1. - h) * a, 1.);
    }
    if (mode == 17) { // iso-bot-shield.mjs:132-133 break flash capsule
        float f = 1. - abs(dot(n, v));
        return float4((float3(.9, .7, 1.) * (.35 + f * f * 1.6) + float3(1., .1, .12) * f * f) * a, 1.);
    }
    if (mode == 18) { // Cypher Cyber Cage (cypher-cage-vfx-v2): StaticWall look from the game's own
        // textures. map0.rgb square_noise_blur, map0.a AnglesMask_TEX, map1 scanlines. params.z = wall height (m).
        // extra.x picks the half: 0 = far side (inner faces), 1 = near side, so the far wall is drawn first.
        float nv = dot(n, v);
        if ((extra.x > .5) != (nv > 0.)) discard;
        float H = max(params.z, .05);
        float u = input.uv.x;
        float y = saturate(input.uv.y) * H; // metres above the floor
        float stepT = floor(time * 12.);
        float row = floor(y * 4.);
        float jr = h31(float3(row, stepT, 7.));
        float glitch = jr > .92 ? 1. : 0.;
        float jitter = glitch * (h31(float3(row, stepT, 3.)) - .5) * .05;
        // cypher-cage-vfx-v3 (matched to an in-game shot): milky white wall, big dark angular shards,
        // fine pixel static, yellow/violet aberration on the silhouette, bright thin base line.
        float shardA = map0.Sample(smp, d3d(float2(u * 9. + jitter + time * .004, y / 1.8))).a;
        float shardB = map0.Sample(smp, d3d(float2(u * 8. - time * .006 + .37, y / 2.2 + .5))).a;
        float scan = map1.Sample(smp, d3d(float2(u * 48. + jitter * 6., y / .45 - time * .25))).r;
        scan = saturate((scan - .38) / .24);
        float shard = smoothstep(.30, .36, shardA) * .6 + smoothstep(.62, .68, shardB) * .4;
        float lum = .90 - .10 * shard - .28 * (1. - smoothstep(.0, .18, min(shardA, shardB))) + .06 * (scan - .5) + glitch * .05;
        float3 col = lum * float3(.95, .98, 1.02);
        col = lerp(col, float3(.55, .58, .66), saturate(1. - smoothstep(.10, .20, shardA)) * .55);
        float fres = 1. - saturate(abs(nv));
        // CAbbColors: yellow / violet bands only at the silhouette, broken into vertical blocks.
        float band = h31(float3(floor(y * 7.), floor(u * 90.), stepT * .25));
        float rim = smoothstep(.55, .85, fres);
        col = lerp(col, band > .5 ? float3(1., .92, .25) : float3(.62, .45, 1.), rim * step(.35, band) * .85);
        // Base: a thin bright white-cyan line plus a short glow.
        float foot = exp(-y / .05);
        float footSoft = exp(-y / .35);
        col = lerp(col, float3(.85, 1., 1.), saturate(foot + footSoft * .45));
        col += float3(.3, .8, .9) * foot * .6;
        float top = 1. - smoothstep(H * .72, H, y);
        float alpha = (.97 + .03 * fres) * top; // VALORANT cage blocks sight: opaque
        alpha = max(alpha, foot * top);
        if (nv < 0.) col *= .92;
        return float4(col, saturate(alpha * a));
    }
    if (mode == 19) { // hush-kit-v1: one of her dice, a key-lit cube with glowing edges and a pip on each face
        float d = dot(n, normalize(float3(.35, .8, .45))) * .5 + .5;
        float2 q = abs(input.uv - .5) * 2.;
        float edge = smoothstep(.74, .90, max(q.x, q.y));
        float pip = 1. - smoothstep(.24, .34, length(q));
        float3 c = tint.rgb * (.30 + .55 * d);
        return float4(lerp(c, lerp(tint.rgb, float3(1., .92, 1.), .7), max(edge, pip)), 1.);
    }
    return float4(tint.rgb * a, a); // 11 flat, additive (iso-bot-shield.mjs:119 hexMat)
}
)";

constexpr char quad_shader[] = R"(
cbuffer Quad : register(b0) {
    row_major float4x4 view_projection;
    float4 right;
    float4 up;
    float4 center_size;
    float4 tint;
    float4 params; // x spin, y mode, z frac, w sheet column
};
Texture2D map0 : register(t0);
Texture2D map1 : register(t1);
SamplerState smp : register(s0);
float2 d3d(float2 uv) { return float2(uv.x, 1.0 - uv.y); }
struct Out { float4 position : SV_Position; float2 uv : TEXCOORD0; };
Out vs(uint id : SV_VertexID) {
    const float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1),
                                float2(-1,-1), float2(1,1), float2(-1,1) };
    float2 c = corners[id];
    Out o;
    if (params.y > 10.5 && params.y < 12.5) { // mode 11/12: fullscreen screen tint
        o.position = float4(c, 0., 1.);
        o.uv = c * .5 + .5;
        return o;
    }
    float3 world = center_size.xyz + (right.xyz * c.x + up.xyz * c.y) * (center_size.w * .5);
    o.position = mul(float4(world, 1), view_projection);
    o.uv = c * .5 + .5;
    return o;
}
float qh31(float3 p) {
    p = frac(p * .1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}
float qvnoise(float3 p) {
    float3 i = floor(p), f = frac(p);
    f = f * f * (3. - 2. * f);
    return lerp(lerp(lerp(qh31(i), qh31(i + float3(1, 0, 0)), f.x),
                     lerp(qh31(i + float3(0, 1, 0)), qh31(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(qh31(i + float3(0, 0, 1)), qh31(i + float3(1, 0, 1)), f.x),
                     lerp(qh31(i + float3(0, 1, 1)), qh31(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float qfbm2(float3 p) { return .65 * qvnoise(p) + .35 * qvnoise(p * 2.1); }
float4 ps(Out input) : SV_Target {
    int mode = (int)params.y;
    float a = tint.a;
    if (mode == 11) { // reyna-display.mjs:135-144 premultiplied screen tint
        float dismiss = tint.x, devour = tint.y, time = tint.z, aspect = tint.w;
        float2 d = (input.uv - .5) * 2.;
        float r = length(d * float2(1., .92));
        if (r < .42) discard;
        float2 w = d * float2(aspect, 1.);
        float n = qfbm2(float3(w * 1.6, time * .35));
        float rr = r + (n - .5) * .38;
        float dark = smoothstep(.62, 1.38, rr);
        dark *= dark * (3. - 2. * dark);
        float ang = atan2(d.y, d.x);
        float streak = qvnoise(float3(cos(ang) * 5., sin(ang) * 5., r * 2.5 - time * .9));
        float band = exp(-pow((rr - .92) / .03, 2.)) * smoothstep(.55, .75, streak);
        float3 rgb = float3(.75, .04, .55) * band * .22 * dismiss * (.85 + .15 * sin(time * 6.))
                   + float3(.06, 0., .09) * dark * dismiss;
        float al = dismiss * .78 * dark;
        float eq = smoothstep(.75, 1.4, rr);
        rgb += float3(.9, .12, .6) * eq * devour * .28 * (.75 + .25 * sin(time * 9.));
        al += devour * .12 * eq;
        return float4(rgb, clamp(al, 0., .92));
    }
    if (mode == 12) { // iso-display.mjs:62-67 premultiplied shield screen edge
        float shield = tint.x, form = tint.y, brk = tint.z, time = tint.w;
        float aspect = params.z;
        float2 d = (input.uv - .5) * 2.;
        float e = max(abs(d.x), abs(d.y) * .92);
        float r = length(d * float2(1., .9));
        if (e < .72 && r < .95) discard;
        float2 w = d * float2(aspect, 1.) * 9.;
        float2 h = abs(frac(float2(w.x + w.y * .577, w.y * 1.155)) - .5);
        float hex = smoothstep(.42, .5, max(h.x, h.y));
        float edge = smoothstep(.78, 1., e);
        float band = edge * (.35 + .65 * hex);
        float pulse = .85 + .15 * sin(time * 4.);
        float3 col = float3(.42, .26, 1.);
        float3 rgb = col * band * .3 * shield * pulse
                   + float3(.75, .6, 1.) * band * .55 * form
                   + (float3(.8, .7, 1.) * edge * .35 + float3(1., .9, 1.) * band * .5) * brk;
        float a_out = band * .13 * shield + band * .2 * form + edge * .3 * brk;
        return float4(rgb, clamp(a_out, 0., .8));
    }
    if (mode == 9) { // reyna-display.mjs:88-90 orb glow
        float r = length(input.uv - .5) * 2.;
        float g = pow(saturate(1. - r), 2.);
        float core = pow(saturate(1. - r * 2.2), 2.);
        return float4((float3(.55, .04, .45) * g * .55 + float3(1., .35, .85) * core * .5) * a, 1);
    }
    if (mode == 10) { // reyna-display.mjs:95-97 orb timer bar (#FF4BFF + tip)
        float fill = step(input.uv.x, params.z);
        float tip = smoothstep(.06, 0., abs(input.uv.x - params.z)) * fill;
        float3 c = lerp(float3(0, 0, 0), float3(1., .294, 1.), fill) + float3(.4, .2, .4) * tip;
        return float4(c, lerp(.7, 1., fill) * a);
    }
    if (mode == 0) { // iso-display.mjs:41-43 fake glow: (0.20,.12,.85) falloff + (0.75,.55,1) core
        float r = length(input.uv - .5) * 2.;
        float g = pow(clamp(1. - r, 0., 1.), 2.2);
        float core = pow(clamp(1. - r * 2.6, 0., 1.), 2.);
        float3 c = (float3(.20, .12, .85) * g * .5 + float3(.75, .55, 1.) * core * .5) * a;
        return float4(c, 1);
    }
    if (mode == 3) { // iso-display.mjs:52-56 timer bar: fill #FF4BFF, alpha .7 empty / 1 full
        float fill = step(input.uv.x, params.z);
        float3 c = lerp(float3(0, 0, 0), float3(.62, .45, 1.), fill);
        return float4(c, lerp(.7, 1., fill) * a);
    }
    if (mode == 2 || mode == 13) { // iso-display.mjs:42-44 / iso-bot-shield.mjs:127-129 spun sprite, clamped uv
        float2 d = input.uv - .5;
        float c0 = cos(params.x), s0 = sin(params.x);
        float2 u = saturate(float2(c0 * d.x - s0 * d.y, s0 * d.x + c0 * d.y) + .5);
        float m = map0.Sample(smp, d3d(u)).r;
        return float4(tint.rgb * m * a, 1);
    }
    if (mode == 4) { // soft cloud (SoftCloud / SharpCloud): alpha map, normal blending
        // raze-vfx.mjs:34-35 smoke (mode 2): rotated cloud map, noise dissolve, cA/cEdge lighting.
        // tint.rgb = vCol, tint.a = opacity (vDyn.y), params.z = life alpha (vCol.a), params.w = seed.
        float2 p = input.uv * 2. - 1.;
        float r = length(p);
        if (r > 1.) discard;
        float an = params.x;
        float2 q = float2(p.x * cos(an) - p.y * sin(an), p.x * sin(an) + p.y * cos(an)) * .5 + .5;
        float4 t = map0.Sample(smp, d3d(q));
        float n = map1.Sample(smp, d3d(q * .8 + float2(params.w, params.w * .37))).r;
        float th = clamp(1. - params.z, -2., 3.) * .38;
        float m = t.a * (.55 + .6 * n);
        float k = smoothstep(th, th + .16, m) * step(.02, t.a);
        float edge = 1. - smoothstep(th + .1, th + .38, m);
        float lit = smoothstep(.45, .72, t.r);
        float3 c = lerp(float3(.16, .02, .07), float3(.662, .077, .093), lit) * .8 + tint.rgb * (lit * .45 + edge * .5);
        return float4(c, k * a * smoothstep(1., .86, r));
    }
    if (mode == 5) { // procedural ring (ground hexa ring / cast ring)
        float r = length(input.uv - .5) * 2.;
        float band = smoothstep(.55, .85, r) * (1. - smoothstep(.85, .99, r));
        return float4(tint.rgb * band * a, band * a);
    }
    if (mode == 6) { // raze-vfx.mjs:70-71 spike sheet, one of three columns
        // raze-vfx.mjs:37: texture2D(map, vec2(vUv.y, (dyn + vUv.x) / 3.))
        float4 t = map0.Sample(smp, d3d(float2(input.uv.y, (params.w + input.uv.x) / 3.)));
        if (t.a < .35) discard;
        return float4(tint.rgb * (lerp(.6, 1., t.r)) * a, a);
    }
    if (mode == 7) { // two-sample frame mask on a flat quad
        float2 u = input.uv * float2(1.7, 1.5) + float2(-.7, -.4);
        float m = 0.;
        if (u.x > 0. && u.x < 1. && u.y > 0. && u.y < 1.) m = map0.Sample(smp, d3d(u)).r;
        return float4(tint.rgb * m * a, m * a);
    }
    if (mode == 8) { // no map: soft ball (raze-vfx.mjs:33 mode 1)
        float r = length(input.uv - .5) * 2.;
        float g = pow(clamp(1. - r, 0., 1.), 1.6);
        return float4(tint.rgb * g * a, g * a);
    }
    // 1 = texture r channel * tint (orb-frame, glow-triangle, flare, spikes as a mask)
    float2 d = input.uv - .5;
    float c0 = cos(params.x), s0 = sin(params.x);
    float2 u = float2(c0 * d.x - s0 * d.y, s0 * d.x + c0 * d.y) + .5;
    float m = map0.Sample(smp, d3d(u)).r;
    return float4(tint.rgb * m * a, 1);
}
)";

constexpr char trail_shader[] = R"(
cbuffer Trail : register(b0) {
    row_major float4x4 view_projection;
    float4 tint; // mode 0: raze; mode 1: reyna strands (time,len,alpha,1); mode 2: reyna glow (time,len,alpha,2)
};
Texture2D map0 : register(t0);
SamplerState smp : register(s0);
float th31(float3 p) {
    p = frac(p * .1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}
float tvnoise(float3 p) {
    float3 i = floor(p), f = frac(p);
    f = f * f * (3. - 2. * f);
    return lerp(lerp(lerp(th31(i), th31(i + float3(1, 0, 0)), f.x),
                     lerp(th31(i + float3(0, 1, 0)), th31(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(th31(i + float3(0, 0, 1)), th31(i + float3(1, 0, 1)), f.x),
                     lerp(th31(i + float3(0, 1, 1)), th31(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float tfbm2(float3 p) { return .65 * tvnoise(p) + .35 * tvnoise(p * 2.1); }
struct In { float3 position : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR0; };
struct Out { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR0; };
Out vs(In input) {
    Out o;
    o.position = mul(float4(input.position, 1), view_projection);
    o.uv = input.uv;
    o.color = input.color;
    return o;
}
float4 ps(Out input) : SV_Target {
    int mode = (int)tint.w;
    if (mode == 1) { // reyna-display.mjs:110-116 devour tendril strands
        float time = tint.x, len = tint.y, alpha = tint.z, strand = input.color.r;
        float across = abs(input.uv.y - .5) * 2.;
        float flow = tfbm2(float3(input.uv.x * len * 4. - time * 5., input.uv.y * 2., strand * 3.7 + time * .5));
        float core = pow(saturate(1. - across), 1.3);
        float hot = pow(saturate(1. - across * 1.6), 2.);
        float blob = smoothstep(.78, 1., frac(input.uv.x * len * 1.3 - time * 2.4 + strand * .33));
        float ends = smoothstep(0., .05, input.uv.x) * smoothstep(1., .9, input.uv.x);
        float3 c = lerp(float3(.10, 0., .20), float3(1., .16, .72), hot * (.55 + .6 * flow));
        c = lerp(c, float3(1., .75, .95), hot * blob * .8);
        float o = saturate(core * (.65 + .5 * flow) + blob * hot) * ends * alpha;
        return float4(c, o);
    }
    if (mode == 2) { // reyna-display.mjs:121-125 devour glow ribbon
        float time = tint.x, len = tint.y, alpha = tint.z;
        float across = abs(input.uv.y - .5) * 2.;
        float g = pow(saturate(1. - across), 2.2);
        float flow = .7 + .5 * tvnoise(float3(input.uv.x * len * 2. - time * 3., 0., time * .4));
        float ends = smoothstep(0., .08, input.uv.x) * smoothstep(1., .85, input.uv.x);
        return float4(float3(.75, .05, .55) * g * flow * ends * alpha * .6, 1.);
    }
    float t = map0.Sample(smp, float2(input.uv.x, 1.0 - input.uv.y)).r;
    float k = smoothstep(.1, .9, t) * input.color.a;
    if (k < .02) discard;
    return float4(input.color.rgb, k);
}
)";

void require(HRESULT result, const char* what)
{
    if (FAILED(result)) throw std::runtime_error(what);
}

ComPtr<ID3DBlob> compile(const char* source, const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(source, std::strlen(source), "agent world fx", nullptr, nullptr, entry,
                          profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        std::string message = "Cannot compile agent world fx shader";
        if (errors) message += std::string(": ") + static_cast<const char*>(errors->GetBufferPointer());
        throw std::runtime_error(message);
    }
    return code;
}

XMFLOAT4X4 view_projection(const av::MapCamera& camera, unsigned width, unsigned height)
{
    // Same camera as DrillDraw and ability_world_fx.
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                 XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                 XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0.f) view = view * XMMatrixRotationZ(camera.roll);
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                     float(width) / float(height), .1f, 200.f);
    XMFLOAT4X4 matrix{};
    XMStoreFloat4x4(&matrix, view * projection);
    return matrix;
}

std::vector<std::byte> read_file(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot read " + av::path_text(file));
    std::vector<std::byte> bytes;
    stream.seekg(0, std::ios::end);
    bytes.resize(std::size_t(stream.tellg()));
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()));
    return bytes;
}

std::vector<std::byte> decode_base64(const std::string& base64)
{
    std::vector<std::byte> out;
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    int acc = 0, bits = 0;
    for (const char c : base64) {
        const int digit = value(c);
        if (digit < 0) {
            if (c == '=') break;
            continue;
        }
        acc = (acc << 6) | digit;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(std::byte((acc >> bits) & 0xFF));
        }
    }
    return out;
}

std::vector<float> decode_floats(const std::string& base64)
{
    const auto out = decode_base64(base64);
    std::vector<float> floats(out.size() / sizeof(float));
    if (!floats.empty()) std::memcpy(floats.data(), out.data(), floats.size() * sizeof(float));
    return floats;
}

std::vector<std::uint16_t> decode_u16(const std::string& base64)
{
    const auto out = decode_base64(base64);
    std::vector<std::uint16_t> values(out.size() / sizeof(std::uint16_t));
    if (!values.empty()) std::memcpy(values.data(), out.data(), values.size() * sizeof(std::uint16_t));
    return values;
}

std::filesystem::path find_local_dir(const std::filesystem::path& root, const char* name,
                                     const char* probe)
{
    std::vector<std::filesystem::path> dirs;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.push_back(std::filesystem::path(upstream) / "app" / "site" / "local" / name);
        dirs.push_back(std::filesystem::path(upstream) / "site" / "local" / name);
    }
    if (const auto* assets = _wgetenv(L"AIMVAL_ASSETS"); assets && *assets) {
        dirs.push_back(std::filesystem::path(assets) / name);
    }
    dirs.push_back(root.parent_path() / "original" / "app" / "site" / "local" / name);
    dirs.push_back(root / "assets-local" / name);
    std::error_code ec;
    for (const auto& dir : dirs) {
        if (std::filesystem::is_regular_file(dir / probe, ec)) return dir;
    }
    return {};
}

} // namespace

AgentWorldFx::AgentWorldFx(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), root_(root)
{
    const auto mvs = compile(mesh_shader, "vs", "vs_5_0");
    const auto mps = compile(mesh_shader, "ps", "ps_5_0");
    const auto qvs = compile(quad_shader, "vs", "vs_5_0");
    const auto qps = compile(quad_shader, "ps", "ps_5_0");
    const auto tvs = compile(trail_shader, "vs", "vs_5_0");
    const auto tps = compile(trail_shader, "ps", "ps_5_0");
    require(device->CreateVertexShader(mvs->GetBufferPointer(), mvs->GetBufferSize(), nullptr, &mesh_vs_), "mesh vs");
    require(device->CreatePixelShader(mps->GetBufferPointer(), mps->GetBufferSize(), nullptr, &mesh_ps_), "mesh ps");
    require(device->CreateVertexShader(qvs->GetBufferPointer(), qvs->GetBufferSize(), nullptr, &quad_vs_), "quad vs");
    require(device->CreatePixelShader(qps->GetBufferPointer(), qps->GetBufferSize(), nullptr, &quad_ps_), "quad ps");
    require(device->CreateVertexShader(tvs->GetBufferPointer(), tvs->GetBufferSize(), nullptr, &trail_vs_), "trail vs");
    require(device->CreatePixelShader(tps->GetBufferPointer(), tps->GetBufferSize(), nullptr, &trail_ps_), "trail ps");

    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(layout, 3, mvs->GetBufferPointer(), mvs->GetBufferSize(), &mesh_layout_),
            "mesh layout");
    const D3D11_INPUT_ELEMENT_DESC trail_layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(trail_layout, 3, tvs->GetBufferPointer(), tvs->GetBufferSize(), &trail_layout_),
            "trail layout");

    // Unit sphere (iso-display.mjs:71 SphereGeometry(ORB_R, 24, 16), scaled by the draw).
    constexpr int ws = 24, hs = 16;
    std::vector<float> verts;
    for (int iy = 0; iy <= hs; ++iy) {
        const float v = float(iy) / hs;
        for (int ix = 0; ix <= ws; ++ix) {
            const float u = float(ix) / ws;
            const float phi = u * 2 * std::numbers::pi_v<float>, theta = v * std::numbers::pi_v<float>;
            verts.insert(verts.end(), {-std::cos(phi) * std::sin(theta), std::cos(theta),
                                       std::sin(phi) * std::sin(theta), -std::cos(phi) * std::sin(theta),
                                       std::cos(theta), std::sin(phi) * std::sin(theta), u, 1 - v});
        }
    }
    std::vector<std::uint16_t> indices;
    for (int iy = 0; iy < hs; ++iy) {
        for (int ix = 0; ix < ws; ++ix) {
            const auto a = std::uint16_t(iy * (ws + 1) + ix + 1), b = std::uint16_t(iy * (ws + 1) + ix);
            const auto c = std::uint16_t((iy + 1) * (ws + 1) + ix), d = std::uint16_t((iy + 1) * (ws + 1) + ix + 1);
            if (iy != 0) indices.insert(indices.end(), {a, b, d});
            if (iy != hs - 1) indices.insert(indices.end(), {b, c, d});
        }
    }
    sphere_count_ = unsigned(indices.size());
    const UINT stride = sizeof(float) * 8;
    D3D11_BUFFER_DESC vb{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
    D3D11_SUBRESOURCE_DATA vdata{verts.data()};
    require(device->CreateBuffer(&vb, &vdata, &sphere_), "orb vertex buffer");
    D3D11_BUFFER_DESC ib{UINT(indices.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
    D3D11_SUBRESOURCE_DATA idata{indices.data()};
    require(device->CreateBuffer(&ib, &idata, &sphere_index_), "orb index buffer");

    // Hush's die (hush-kit-v1): a cube of half size 1, four corners a face so the edges stay sharp.
    std::vector<float> die_verts;
    std::vector<std::uint16_t> die_indices;
    for (int face = 0; face < 6; ++face) {
        const int axis = face / 2, first = face * 4;
        const float sign = face % 2 ? -1.f : 1.f;
        for (int corner = 0; corner < 4; ++corner) {
            const float u = corner == 1 || corner == 2 ? 1.f : 0.f, v = corner >= 2 ? 1.f : 0.f;
            float p[3]{}, n[3]{};
            p[axis] = n[axis] = sign;
            p[(axis + 1) % 3] = u * 2.f - 1.f;
            p[(axis + 2) % 3] = v * 2.f - 1.f;
            die_verts.insert(die_verts.end(), {p[0], p[1], p[2], n[0], n[1], n[2], u, v});
        }
        for (const int i : {0, 1, 2, 0, 2, 3}) die_indices.push_back(std::uint16_t(first + i));
    }
    const D3D11_BUFFER_DESC die_vb{UINT(die_verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA die_vdata{die_verts.data()};
    require(device->CreateBuffer(&die_vb, &die_vdata, &die_), "die vertex buffer");
    const D3D11_BUFFER_DESC die_ib{UINT(die_indices.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA die_idata{die_indices.data()};
    require(device->CreateBuffer(&die_ib, &die_idata, &die_index_), "die index buffer");

    // Unit capsule for the bot shield (iso-bot-shield.mjs:27-28: 60 x 44.65 x 50 cm at .97 m).
    {
        constexpr int ring = 20, seg = 8;
        constexpr float half = .35f;
        std::vector<float> cv;
        std::vector<std::uint16_t> ci;
        for (int part = 0; part < 2; ++part) {
            const float sign = part == 0 ? 1.f : -1.f;
            for (int iy = 0; iy <= seg; ++iy) {
                const float phi = float(iy) / seg * (std::numbers::pi_v<float> / 2.f);
                for (int ix = 0; ix <= ring; ++ix) {
                    const float u = float(ix) / ring;
                    const float th = u * 2 * std::numbers::pi_v<float>;
                    const float nx = std::cos(th) * std::cos(phi), nz = std::sin(th) * std::cos(phi);
                    const float ny = std::sin(phi) * sign;
                    cv.insert(cv.end(), {nx, ny + sign * half, nz, nx, ny, nz, u, float(iy) / seg});
                }
            }
        }
        for (int ix = 0; ix <= ring; ++ix) { // cylinder side
            const float u = float(ix) / ring, th = u * 2 * std::numbers::pi_v<float>;
            const float nx = std::cos(th), nz = std::sin(th);
            cv.insert(cv.end(), {nx, half, nz, nx, 0, nz, u, 0});
            cv.insert(cv.end(), {nx, -half, nz, nx, 0, nz, u, 1});
        }
        const int hemi = (seg + 1) * (ring + 1);
        for (int part = 0; part < 2; ++part) {
            const int base = part * hemi;
            for (int iy = 0; iy < seg; ++iy) {
                for (int ix = 0; ix < ring; ++ix) {
                    const auto a = std::uint16_t(base + iy * (ring + 1) + ix);
                    const auto b = std::uint16_t(base + iy * (ring + 1) + ix + 1);
                    const auto c = std::uint16_t(base + (iy + 1) * (ring + 1) + ix);
                    const auto d = std::uint16_t(base + (iy + 1) * (ring + 1) + ix + 1);
                    if (part == 0) ci.insert(ci.end(), {a, c, b, b, c, d});
                    else ci.insert(ci.end(), {a, b, c, b, d, c});
                }
            }
        }
        const int side_base = 2 * hemi;
        for (int ix = 0; ix < ring; ++ix) {
            const auto a = std::uint16_t(side_base + ix * 2), b = std::uint16_t(side_base + ix * 2 + 1);
            const auto c = std::uint16_t(side_base + ix * 2 + 2), d = std::uint16_t(side_base + ix * 2 + 3);
            ci.insert(ci.end(), {a, b, c, b, d, c});
        }
        capsule_count_ = unsigned(ci.size());
        D3D11_BUFFER_DESC cb{UINT(cv.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
        D3D11_SUBRESOURCE_DATA cdata{cv.data()};
        require(device->CreateBuffer(&cb, &cdata, &capsule_), "capsule vertex buffer");
        D3D11_BUFFER_DESC cib{UINT(ci.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
        D3D11_SUBRESOURCE_DATA cidata{ci.data()};
        require(device->CreateBuffer(&cib, &cidata, &capsule_index_), "capsule index buffer");

        // Procedural double-sided hollow open-ended cylinder (radius 1, y in [0, 1]) for Cyber Cage.
        {
            constexpr int kCageSegs = 48;
            std::vector<float> cw;
            std::vector<std::uint16_t> cwi;
            cw.reserve((kCageSegs + 1) * 2 * 8);
            for (int i = 0; i <= kCageSegs; ++i) {
                const float u = float(i) / float(kCageSegs);
                const float a = u * 2.f * 3.14159265f;
                const float x = std::cos(a), z = std::sin(a);
                cw.insert(cw.end(), {x, 0.f, z, x, 0.f, z, u, 0.f});
                cw.insert(cw.end(), {x, 1.f, z, x, 0.f, z, u, 1.f});
            }
            for (int i = 0; i < kCageSegs; ++i) {
                const auto b0 = std::uint16_t(i * 2), t0 = std::uint16_t(i * 2 + 1);
                const auto b1 = std::uint16_t((i + 1) * 2), t1 = std::uint16_t((i + 1) * 2 + 1);
                cwi.insert(cwi.end(), {b0, b1, t0, t0, b1, t1});
            }
            cypher_cage_wall_.count = unsigned(cwi.size());
            D3D11_BUFFER_DESC cwb{UINT(cw.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
            D3D11_SUBRESOURCE_DATA cwdata{cw.data()};
            require(device->CreateBuffer(&cwb, &cwdata, &cypher_cage_wall_.vertices), "cypher cage wall vertices");
            D3D11_BUFFER_DESC cwib{UINT(cwi.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
            D3D11_SUBRESOURCE_DATA cwidata{cwi.data()};
            require(device->CreateBuffer(&cwib, &cwidata, &cypher_cage_wall_.indices), "cypher cage wall indices");
        }

        D3D11_BUFFER_DESC mcb{sizeof(MeshConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        require(device->CreateBuffer(&mcb, nullptr, &mesh_constants_), "mesh constants");
        mcb.ByteWidth = sizeof(QuadConstants);
        require(device->CreateBuffer(&mcb, nullptr, &quad_constants_), "quad constants");
        mcb.ByteWidth = sizeof(TrailConstants);
        require(device->CreateBuffer(&mcb, nullptr, &trail_constants_), "trail constants");
        const UINT ts = sizeof(TrailVertex) * 256;
        D3D11_BUFFER_DESC tb{ts, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER};
        tb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        require(device->CreateBuffer(&tb, nullptr, &trail_vertices_), "trail vertices");
        std::vector<std::uint16_t> tri;
        for (int i = 0; i < 47; ++i) {
            const auto a = std::uint16_t(i * 2);
            tri.insert(tri.end(), {a, std::uint16_t(a + 1), std::uint16_t(a + 2),
                                   std::uint16_t(a + 1), std::uint16_t(a + 3), std::uint16_t(a + 2)});
        }
        D3D11_BUFFER_DESC tib{UINT(tri.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
        D3D11_SUBRESOURCE_DATA tidata{tri.data()};
        require(device->CreateBuffer(&tib, &tidata, &trail_index_), "trail indices");
        // Reyna Devour beam: 3 strands * 40 segments (reyna-display.mjs:148-159).
        std::vector<std::uint16_t> rbi;
        constexpr int kSeg = 40, kStrands = 3;
        rbi.reserve(kStrands * kSeg * 6);
        for (int s = 0; s < kStrands; ++s) {
            for (int i = 0; i < kSeg; ++i) {
                const auto v = std::uint16_t((s * (kSeg + 1) + i) * 2);
                rbi.insert(rbi.end(), {v, std::uint16_t(v + 1), std::uint16_t(v + 2),
                                       std::uint16_t(v + 2), std::uint16_t(v + 1), std::uint16_t(v + 3)});
            }
        }
        D3D11_BUFFER_DESC rbib{UINT(rbi.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
        D3D11_SUBRESOURCE_DATA rbdata{rbi.data()};
        require(device->CreateBuffer(&rbib, &rbdata, &reyna_beam_index_), "reyna beam indices");
    }

    // Satchel body from local/raze-intercept/meshes.json (same mesh the web draws).
    if (const auto dir = find_local_dir(root, "raze-intercept", "meshes.json"); !dir.empty()) {
        try {
            const auto json = nlohmann::json::parse(std::string(
                reinterpret_cast<const char*>(read_file(dir / "meshes.json").data()),
                std::filesystem::file_size(dir / "meshes.json")));
            std::vector<float> verts;
            std::vector<std::uint16_t> tri;
            for (const auto& part : json.at("satchel")) {
                const auto position = decode_floats(part.at("position").get<std::string>());
                const auto normal = decode_floats(part.at("normal").get<std::string>());
                const auto uv = decode_floats(part.at("uv").get<std::string>());
                const auto index = decode_u16(part.at("index").get<std::string>());
                const std::size_t base = verts.size() / 8;
                for (std::size_t i = 0; i < position.size() / 3; ++i) {
                    verts.insert(verts.end(), {position[i * 3], position[i * 3 + 1], position[i * 3 + 2],
                                               i * 3 + 2 < normal.size() ? normal[i * 3] : 0.f,
                                               i * 3 + 2 < normal.size() ? normal[i * 3 + 1] : 1.f,
                                               i * 3 + 2 < normal.size() ? normal[i * 3 + 2] : 0.f,
                                               i * 2 + 1 < uv.size() ? uv[i * 2] : 0.f,
                                               i * 2 + 1 < uv.size() ? uv[i * 2 + 1] : 0.f});
                }
                for (const auto v : index) tri.push_back(std::uint16_t(base + v));
            }
            satchel_count_ = unsigned(tri.size());
            D3D11_BUFFER_DESC sb{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
            D3D11_SUBRESOURCE_DATA sdata{verts.data()};
            require(device->CreateBuffer(&sb, &sdata, &satchel_), "satchel vertices");
            D3D11_BUFFER_DESC sib{UINT(tri.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
            D3D11_SUBRESOURCE_DATA sidata{tri.data()};
            require(device->CreateBuffer(&sib, &sidata, &satchel_index_), "satchel indices");
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Raze satchel mesh unavailable: ") + e.what());
        }
    }
    // raze-bot-fx-v1: the Showstopper launcher with its own third-person tracks
    // (local/raze-intercept/launcher.json, tools/raze-intercept/build-launcher.cjs): rigid parts on bones.
    if (const auto dir = find_local_dir(root, "raze-intercept", "launcher.json"); !dir.empty()) {
        try {
            const auto json = nlohmann::json::parse(std::string(
                reinterpret_cast<const char*>(read_file(dir / "launcher.json").data()),
                std::filesystem::file_size(dir / "launcher.json")));
            Launcher l;
            for (const auto& b : json.at("bones")) {
                l.parent.push_back(b.at("parent").get<int>());
                const auto r = b.at("r").get<std::vector<float>>();
                if (r.size() != 7) throw std::runtime_error("bone transform");
                l.rest.push_back({r[0], r[1], r[2], r[3], r[4], r[5], r[6]});
                if (b.value("name", std::string{}) == "Barrel") l.barrel = int(l.rest.size()) - 1;
            }
            l.moving = json.at("moving").get<std::vector<int>>();
            for (const auto& [name, c] : json.at("clips").items()) {
                LauncherClip clip{c.at("frames").get<unsigned>(), c.at("duration").get<double>(),
                                  decode_floats(c.at("data").get<std::string>())};
                if (clip.data.size() != std::size_t(clip.frames) * l.moving.size() * 7) continue;
                l.clips.emplace(name, std::move(clip));
            }
            for (const auto& part : json.at("parts")) {
                const auto position = decode_floats(part.at("position").get<std::string>());
                const auto normal = decode_floats(part.at("normal").get<std::string>());
                const auto uv = decode_floats(part.at("uv").get<std::string>());
                const auto index = decode_u16(part.at("index").get<std::string>());
                std::vector<float> verts;
                for (std::size_t i = 0; i < position.size() / 3; ++i) {
                    verts.insert(verts.end(), {position[i * 3], position[i * 3 + 1], position[i * 3 + 2],
                                               i * 3 + 2 < normal.size() ? normal[i * 3] : 0.f,
                                               i * 3 + 2 < normal.size() ? normal[i * 3 + 1] : 1.f,
                                               i * 3 + 2 < normal.size() ? normal[i * 3 + 2] : 0.f,
                                               i * 2 + 1 < uv.size() ? uv[i * 2] : 0.f,
                                               i * 2 + 1 < uv.size() ? uv[i * 2 + 1] : 0.f});
                }
                LauncherPart p;
                p.bone = part.at("bone").get<int>();
                p.display = part.value("material", std::string{}).find("Display") != std::string::npos;
                p.count = unsigned(index.size());
                if (verts.empty() || index.empty() || p.bone < 0 || p.bone >= int(l.parent.size())) continue;
                D3D11_BUFFER_DESC vb{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
                D3D11_SUBRESOURCE_DATA vdata{verts.data()};
                require(device->CreateBuffer(&vb, &vdata, &p.vertices), "launcher vertices");
                D3D11_BUFFER_DESC ib{UINT(index.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
                D3D11_SUBRESOURCE_DATA idata{index.data()};
                require(device->CreateBuffer(&ib, &idata, &p.indices), "launcher indices");
                l.parts.push_back(std::move(p));
            }
            launcher_ = std::move(l);
        } catch (const std::exception& e) {
            launcher_ = {};
            av::log(av::LogLevel::warning, std::string("Raze launcher mesh unavailable: ") + e.what());
        }
    }

    const auto load = [&](Texture& texture, const std::filesystem::path& file) {
        if (file.empty()) return;
        try {
            const auto bytes = av::assets::read_asset_bytes(file);
            const auto decoded = av::assets::decode_image(bytes, file.filename().string(),
                                                          av::assets::ImageUsage::linear);
            const auto& mip = decoded.mips.front();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = mip.width;
            desc.Height = mip.height;
            desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
            ComPtr<ID3D11Texture2D> image;
            require(device->CreateTexture2D(&desc, &data, &image), "agent fx texture");
            require(device->CreateShaderResourceView(image.Get(), nullptr, &texture.view), "agent fx view");
            texture.ready = true;
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Agent fx map ") + file.filename().string()
                                               + " unavailable: " + e.what());
        }
    };
    if (const auto iso = find_local_dir(root, "iso-fx", "orb-shapes.png"); !iso.empty()) {
        load(orb_shapes_, iso / "orb-shapes.png");
        load(orb_frame_, iso / "orb-frame.png");
        load(orb_glow_, iso / "break-glow.png");
    }
    if (const auto shield = find_local_dir(root, "iso-shield3p", "meshes.json"); !shield.empty()) {
        load(frame_thin_, shield / "frame-thin.png");
        load(folding_, shield / "folding.png");
        load(hexa_, shield / "hexa-dissolve.png");
        load(triangle_, shield / "glow-triangle.png");
        load(clouds_, shield / "clouds.png");
        // iso-shield-port-v1: the 1 cm capsule / frame / bottom / hexaflower / pillar meshes (build-shield.cjs).
        try {
            const auto bytes = read_file(shield / "meshes.json");
            const auto json = nlohmann::json::parse(reinterpret_cast<const char*>(bytes.data()),
                                                    reinterpret_cast<const char*>(bytes.data()) + bytes.size());
            const auto upload = [&](const char* key, ShieldMesh& out) {
                const auto& entry = json.at(key);
                const auto position = decode_floats(entry.at("position").get<std::string>());
                const auto normal = decode_floats(entry.at("normal").get<std::string>());
                const auto uv = decode_floats(entry.at("uv").get<std::string>());
                const auto index = decode_u16(entry.at("index").get<std::string>());
                std::vector<float> verts;
                verts.reserve((position.size() / 3) * 8);
                for (std::size_t i = 0; i < position.size() / 3; ++i) {
                    const bool hn = i * 3 + 2 < normal.size(), hu = i * 2 + 1 < uv.size();
                    verts.insert(verts.end(), {position[i * 3], position[i * 3 + 1], position[i * 3 + 2],
                                               hn ? normal[i * 3] : 0.f, hn ? normal[i * 3 + 1] : 1.f,
                                               hn ? normal[i * 3 + 2] : 0.f,
                                               hu ? uv[i * 2] : 0.f, hu ? uv[i * 2 + 1] : 0.f});
                }
                out.count = unsigned(index.size());
                D3D11_BUFFER_DESC vbd{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
                D3D11_SUBRESOURCE_DATA vdata{verts.data()};
                require(device->CreateBuffer(&vbd, &vdata, &out.vertices), key);
                D3D11_BUFFER_DESC ibd{UINT(index.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
                D3D11_SUBRESOURCE_DATA idata{index.data()};
                require(device->CreateBuffer(&ibd, &idata, &out.indices), key);
            };
            upload("capsule", shield_capsule_);
            upload("frame", shield_frame_);
            upload("bottom", shield_bottom_);
            upload("hexa", shield_hexa_);
            upload("pillar", shield_pillar_);
        } catch (const std::exception& e) {
            shield_capsule_ = {};
            av::log(av::LogLevel::warning, std::string("Iso shield meshes unavailable: ") + e.what());
        }
    }
    if (const auto raze = find_local_dir(root, "raze-vfx", "systems.json"); !raze.empty()) {
        load(soft_cloud_, raze / "SoftCloud.png");
        load(sharp_cloud_, raze / "SharpCloud.png");
        load(core_boom_, raze / "CoreBoom.png");
        load(flare_, raze / "D_Flare_Horizontal_Long.png");
        load(wraith92_, raze / "Wraith_4Xtile92_Grayscale.png");
        load(wraith90_, raze / "Wraith_4Xtile90_blur_Grayscale.png");
        load(spikes_, raze / "muzzleflash_spikes_1x3_TEX.png");
    }
    // Reyna soul orb & tar disc meshes from local/reyna-fx/meshes.json (reyna-display.mjs:180-190).
    if (const auto rdir = find_local_dir(root, "reyna-fx", "meshes.json"); !rdir.empty()) {
        try {
            const auto bytes = read_file(rdir / "meshes.json");
            const auto json = nlohmann::json::parse(
                reinterpret_cast<const char*>(bytes.data()),
                reinterpret_cast<const char*>(bytes.data()) + bytes.size());
            const auto upload_entry = [&](const nlohmann::json& entry,
                                          ComPtr<ID3D11Buffer>& vb, ComPtr<ID3D11Buffer>& ib,
                                          unsigned& count, const char* tag) {
                const auto position = decode_floats(entry.at("position").get<std::string>());
                const auto normal = decode_floats(entry.at("normal").get<std::string>());
                const auto uv = decode_floats(entry.at("uv").get<std::string>());
                const auto index = decode_u16(entry.at("index").get<std::string>());
                std::vector<float> verts;
                verts.reserve((position.size() / 3) * 8);
                for (std::size_t i = 0; i < position.size() / 3; ++i) {
                    verts.insert(verts.end(), {
                        position[i * 3], position[i * 3 + 1], position[i * 3 + 2],
                        i * 3 + 2 < normal.size() ? normal[i * 3] : 0.f,
                        i * 3 + 2 < normal.size() ? normal[i * 3 + 1] : 1.f,
                        i * 3 + 2 < normal.size() ? normal[i * 3 + 2] : 0.f,
                        i * 2 + 1 < uv.size() ? uv[i * 2] : 0.f,
                        i * 2 + 1 < uv.size() ? uv[i * 2 + 1] : 0.f});
                }
                count = unsigned(index.size());
                D3D11_BUFFER_DESC vbd{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
                D3D11_SUBRESOURCE_DATA vdata{verts.data()};
                require(device->CreateBuffer(&vbd, &vdata, &vb), tag);
                D3D11_BUFFER_DESC ibd{UINT(index.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
                D3D11_SUBRESOURCE_DATA idata{index.data()};
                require(device->CreateBuffer(&ibd, &idata, &ib), tag);
            };
            upload_entry(json.at("orb"), reyna_orb_, reyna_orb_index_, reyna_orb_count_, "reyna orb mesh");
            upload_entry(json.at("disc"), reyna_disc_, reyna_disc_index_, reyna_disc_count_, "reyna disc mesh");
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Reyna FX meshes unavailable: ") + e.what());
        }
    }
    if (const auto cdir = find_local_dir(root, "cypher-fx", "meshes.json"); !cdir.empty()) {
        try {
            const auto bytes = read_file(cdir / "meshes.json");
            const auto json = nlohmann::json::parse(
                reinterpret_cast<const char*>(bytes.data()),
                reinterpret_cast<const char*>(bytes.data()) + bytes.size());
            const auto upload_cypher = [&](const char* key, ShieldMesh& dst, const char* tag) {
                const auto& entry = json.at(key);
                const auto position = decode_floats(entry.at("position").get<std::string>());
                const auto normal = decode_floats(entry.at("normal").get<std::string>());
                const auto uv = decode_floats(entry.at("uv").get<std::string>());
                const auto index = decode_u16(entry.at("index").get<std::string>());
                std::vector<float> verts;
                verts.reserve((position.size() / 3) * 8);
                for (std::size_t i = 0; i < position.size() / 3; ++i) {
                    verts.insert(verts.end(), {
                        position[i * 3], position[i * 3 + 1], position[i * 3 + 2],
                        i * 3 + 2 < normal.size() ? normal[i * 3] : 0.f,
                        i * 3 + 2 < normal.size() ? normal[i * 3 + 1] : 1.f,
                        i * 3 + 2 < normal.size() ? normal[i * 3 + 2] : 0.f,
                        i * 2 + 1 < uv.size() ? uv[i * 2] : 0.f,
                        i * 2 + 1 < uv.size() ? uv[i * 2 + 1] : 0.f});
                }
                dst.count = unsigned(index.size());
                D3D11_BUFFER_DESC vbd{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
                D3D11_SUBRESOURCE_DATA vdata{verts.data()};
                require(device->CreateBuffer(&vbd, &vdata, &dst.vertices), tag);
                D3D11_BUFFER_DESC ibd{UINT(index.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
                D3D11_SUBRESOURCE_DATA idata{index.data()};
                require(device->CreateBuffer(&ibd, &idata, &dst.indices), tag);
            };
            upload_cypher("spycam", cypher_spycam_, "cypher spycam mesh");
            upload_cypher("cage_disc", cypher_cage_disc_, "cypher cage disc mesh");
            upload_cypher("trapwire", cypher_trapwire_, "cypher trapwire mesh");
            if (std::filesystem::exists(cdir / "cypher-color.png")) {
                load(cypher_color_, cdir / "cypher-color.png");
            }
            if (std::filesystem::exists(cdir / "cage-noise.png")) {
                load(cypher_cage_noise_, cdir / "cage-noise.png");
            }
            if (std::filesystem::exists(cdir / "cage-scan.png")) {
                load(cypher_cage_scan_, cdir / "cage-scan.png");
            }
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Cypher FX meshes unavailable: ") + e.what());
        }
    }

    if (const auto raze_dir = find_local_dir(root, "raze-vfx", "systems.json"); !raze_dir.empty()) {
        raze_vfx_ = std::make_unique<RazeVfx>(device, raze_dir); // raze-vfx-v1
        if (!raze_vfx_->ready()) raze_vfx_.reset();
    }
    if (const auto dir = find_local_dir(root, "copycat-vfx", "systems.json"); !dir.empty()) {
        copycat_vfx_ = std::make_unique<RazeVfx>(device, dir, true); // copycat-vfx-native-v1
        if (!copycat_vfx_->ready()) copycat_vfx_.reset();
    }
    if (const auto satchel = find_local_dir(root, "raze-intercept", "satchel-color.png"); !satchel.empty()) {
        load(satchel_color_, satchel / "satchel-color.png");
        if (!launcher_.parts.empty()) {
            load(launcher_color_, satchel / "launcher-color.png");
            load(launcher_display_, satchel / "launcher-display.png");
        }
    }
    if (const auto reyna = find_local_dir(root, "reyna-fx", "orb-flare.png"); !reyna.empty()) {
        load(reyna_flare_, reyna / "orb-flare.png");
    }

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &wrap_), "agent fx sampler");
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    require(device->CreateSamplerState(&sampler, &clamp_), "agent fx clamp sampler");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &no_cull_), "agent fx raster");
    // three.js meshes are counter-clockwise in front (WebGL); with D3D's default (clockwise) the cull states
    // were swapped and FrontSide meshes drew only their inside: every pixel got the full fresnel rim
    // (Reyna orb solid pink, Iso orb white).
    raster.FrontCounterClockwise = TRUE;
    raster.CullMode = D3D11_CULL_FRONT; // three.js BackSide (outline)
    require(device->CreateRasterizerState(&raster, &front_cull_), "agent fx front cull");
    raster.CullMode = D3D11_CULL_BACK;
    require(device->CreateRasterizerState(&raster, &back_cull_), "agent fx back cull");
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &additive_), "agent fx blend");
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &alpha_blend_), "agent fx alpha blend");
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &premul_blend_), "agent fx premul blend");
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &depth_write_), "agent fx depth");
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    require(device->CreateDepthStencilState(&depth, &depth_read_), "agent fx depth read");
    depth.DepthEnable = FALSE;
    require(device->CreateDepthStencilState(&depth, &depth_none_), "agent fx depth none");

}

void AgentWorldFx::reset()
{
    reyna_orbs_.clear();
    reyna_exits_.clear();
    orbs_.clear();
    exits_.clear();
    shields_.clear();
    bot_bursts_.clear();
    particles_.clear();
    rocket_trail_.clear();
    rocket_id_ = 0;
}

void AgentWorldFx::bind_mesh(ID3D11DeviceContext* context)
{
    const UINT stride = sizeof(float) * 8, offset = 0;
    context->IASetInputLayout(mesh_layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetVertexBuffers(0, 1, sphere_.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(sphere_index_.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->VSSetShader(mesh_vs_.Get(), nullptr, 0);
    context->PSSetShader(mesh_ps_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, mesh_constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, mesh_constants_.GetAddressOf());
}

void AgentWorldFx::bind_quad(ID3D11DeviceContext* context)
{
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(quad_vs_.Get(), nullptr, 0);
    context->PSSetShader(quad_ps_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, quad_constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, quad_constants_.GetAddressOf());
}

void AgentWorldFx::mesh(ID3D11DeviceContext* context, const float* vp, const float* model,
                        ID3D11Buffer* vertices, unsigned stride_bytes, ID3D11Buffer* indices,
                        unsigned index_count, const float tint[4], int mode, float time, float reveal,
                        float boost, const Texture* map, const Texture* map2, bool additive,
                        bool depth, float enemy, bool alpha_blend, bool depth_test)
{
    if (!index_count) return;
    const UINT stride = stride_bytes, offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(indices, DXGI_FORMAT_R16_UINT, 0);
    context->OMSetBlendState(additive ? additive_.Get() : (alpha_blend ? alpha_blend_.Get() : nullptr),
                             nullptr, UINT_MAX);
    context->OMSetDepthStencilState(!depth_test ? depth_none_.Get()
                                                : (depth ? depth_write_.Get() : depth_read_.Get()), 0);
    MeshConstants c{};
    std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
    std::memcpy(c.model, model, sizeof(c.model));
    std::memcpy(c.tint, tint, sizeof(c.tint));
    c.params[0] = time;
    c.params[1] = float(mode);
    c.params[2] = reveal;
    c.params[3] = boost;
    c.extra[0] = enemy;
    c.extra[1] = eye_[0];
    c.extra[2] = eye_[1];
    c.extra[3] = eye_[2];
    context->UpdateSubresource(mesh_constants_.Get(), 0, nullptr, &c, 0, 0);
    ID3D11ShaderResourceView* maps[] = {map && map->ready ? map->view.Get() : nullptr,
                                        map2 && map2->ready ? map2->view.Get() : nullptr};
    context->PSSetShaderResources(0, 2, maps);
    context->PSSetSamplers(0, 1, wrap_.GetAddressOf());
    context->DrawIndexed(index_count, 0, 0);
}

void AgentWorldFx::quad(ID3D11DeviceContext* context, const float* vp, const float center[3],
                        const float right[3], const float up[3], float size, const float tint[4],
                        int mode, float spin, float frac, float sheet, const Texture* map,
                        const Texture* map2)
{
    // Bind this quad's own maps; before, quads sampled whatever the last mesh draw left bound.
    const bool has_map = map && map->ready;
    if (mode == 1 && !has_map) mode = 8;
    ID3D11ShaderResourceView* maps[] = {has_map ? map->view.Get() : nullptr,
                                        map2 && map2->ready ? map2->view.Get() : nullptr};
    context->PSSetShaderResources(0, 2, maps);
    context->PSSetSamplers(0, 1, wrap_.GetAddressOf());
    QuadConstants c{};
    std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
    c.right[0] = right[0]; c.right[1] = right[1]; c.right[2] = right[2];
    c.up[0] = up[0]; c.up[1] = up[1]; c.up[2] = up[2];
    c.center_size[0] = center[0]; c.center_size[1] = center[1]; c.center_size[2] = center[2];
    c.center_size[3] = size;
    std::memcpy(c.tint, tint, sizeof(c.tint));
    c.params[0] = spin; c.params[1] = float(mode); c.params[2] = frac; c.params[3] = sheet;
    context->UpdateSubresource(quad_constants_.Get(), 0, nullptr, &c, 0, 0);
    context->Draw(6, 0);
}

float AgentWorldFx::random()
{
    rng_state_ = rng_state_ * 1664525 + 1013904223;
    return float((static_cast<unsigned>(rng_state_) >> 8) & 0xFFFFFF) / 16777216.f;
}

void AgentWorldFx::spawn_blast(std::array<float, 3> position, bool armed, bool enemy)
{
    // raze-vfx.mjs:60-83 family table + team/freebuff-vfx-spec.md 4.1. Not the full Cascade
    // emitter list; counts, colours and lives follow the web families.
    const int spikes = armed ? 25 : 15;
    for (int i = 0; i < spikes; ++i) {
        Particle p;
        p.position = {position[0], position[1] + .1f, position[2]};
        p.velocity = {(random() - .5f) * 9.f, random() * 6.f + 1.f, (random() - .5f) * 9.f};
        p.life = .1f + random() * .05f;
        p.size0 = 1.2f + random() * 1.5f;
        p.size1 = 2.6f + random() * 1.6f;
        p.tint[0] = 1.f; p.tint[1] = .62f; p.tint[2] = .18f; p.tint[3] = 1.f;
        p.mode = 6; p.texture = &spikes_; p.additive = true; p.gravity = -6.f;
        particles_.push_back(p);
    }
    // additive core ball (raze-vfx.mjs:63 Ball_Particle, .4 s)
    {
        Particle p;
        p.position = {position[0], position[1] + .2f, position[2]};
        p.life = .4f;
        p.size0 = .8f; p.size1 = 5.f;
        p.tint[0] = 1.f; p.tint[1] = .72f; p.tint[2] = .35f; p.tint[3] = 1.f;
        p.mode = 0; p.texture = &orb_glow_; p.additive = true;
        particles_.push_back(p);
    }
    // soft smoke poofs (SoftCloud / SharpCloud, .3-.5 s)
    for (int i = 0; i < (armed ? 12 : 8); ++i) {
        Particle p;
        p.position = {position[0] + (random() - .5f) * .6f, position[1] + .3f + random() * .5f,
                      position[2] + (random() - .5f) * .6f};
        p.velocity = {(random() - .5f) * 2.2f, .8f + random() * 1.4f, (random() - .5f) * 2.2f};
        p.life = .3f + random() * .2f;
        p.size0 = 1.4f + random() * .8f;
        p.size1 = 3.4f + random() * 1.2f;
        p.tint[0] = .62f; p.tint[1] = .3f; p.tint[2] = .26f; p.tint[3] = .85f;
        p.mode = 4; p.texture = (i % 2) ? &sharp_cloud_ : &soft_cloud_; p.spin = random() * 6.28f; p.seed = random();
        p.spin_rate = (random() - .5f) * 1.2f;
        particles_.push_back(p);
    }
    // ground splat, raze-vfx.mjs:212: 5 m quad, (.067,.495,.35), 3 s, only when y < .35
    if (position[1] < .35f) {
        Particle p;
        p.position = {position[0], .02f, position[2]};
        p.life = 3.f;
        p.size0 = 4.6f; p.size1 = 5.f;
        p.tint[0] = .067f; p.tint[1] = .495f; p.tint[2] = .35f; p.tint[3] = .8f;
        p.mode = 1; p.texture = &wraith92_;
        particles_.push_back(p);
    }
}

void AgentWorldFx::spawn_rocket_blast(std::array<float, 3> position)
{
    // raze-vfx.mjs:207-213 + spec 4.2: CoreBoom flip-book dome, smoke poofs, bubble, spikes, shards.
    {
        Particle p; // CoreBoom dome, 16 fps over 15 frames
        p.position = {position[0], position[1], position[2]};
        p.life = 15.f / 16.f;
        p.size0 = 2.5f; p.size1 = 11.f;
        p.tint[0] = 1.f; p.tint[1] = .55f; p.tint[2] = .2f; p.tint[3] = 1.f;
        p.mode = 1; p.texture = &core_boom_; p.additive = true;
        particles_.push_back(p);
    }
    for (int i = 0; i < 18; ++i) {
        Particle p;
        p.position = {position[0] + (random() - .5f) * 1.2f, position[1] + .5f + random(),
                      position[2] + (random() - .5f) * 1.2f};
        p.velocity = {(random() - .5f) * 4.f, 1.4f + random() * 2.f, (random() - .5f) * 4.f};
        p.life = .55f + random() * .1f;
        p.size0 = 2.2f + random(); p.size1 = 6.f + random() * 2.f;
        p.tint[0] = .5f; p.tint[1] = .28f; p.tint[2] = .24f; p.tint[3] = .8f;
        p.mode = 4; p.texture = &soft_cloud_; p.spin = random() * 6.28f; p.seed = random();
        p.spin_rate = (random() - .5f);
        particles_.push_back(p);
    }
    for (int i = 0; i < 30; ++i) {
        Particle p;
        p.position = {position[0], position[1] + .3f, position[2]};
        p.velocity = {(random() - .5f) * 16.f, random() * 10.f, (random() - .5f) * 16.f};
        p.life = .15f + random() * .1f;
        p.size0 = 1.5f; p.size1 = 4.f;
        p.tint[0] = 1.f; p.tint[1] = .7f; p.tint[2] = .25f; p.tint[3] = 1.f;
        p.mode = 6; p.texture = &spikes_; p.additive = true; p.gravity = -8.f;
        particles_.push_back(p);
    }
    if (position[1] < .4f) {
        Particle p; // raze-vfx.mjs:213: 9.5 m quad, (7,1,0), 3 s
        p.position = {position[0], .02f, position[2]};
        p.life = 3.f;
        p.size0 = 8.6f; p.size1 = 9.5f;
        p.tint[0] = 1.f; p.tint[1] = .43f; p.tint[2] = 0.f; p.tint[3] = .85f;
        p.mode = 1; p.texture = &wraith92_;
        particles_.push_back(p);
    }
}

void AgentWorldFx::draw_particles(ID3D11DeviceContext* context, const float* vp,
                                  const av::MapCamera& camera, unsigned width, unsigned height)
{
    (void)width;
    (void)height;
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);
    const float right_v[3] = {right.x, right.y, right.z};
    const float up_v[3] = {up.x, up.y, up.z};
    const float ground_right[3] = {1, 0, 0};
    const float ground_up[3] = {0, 0, 1};
    for (const auto& p : particles_) {
        const float u01 = p.life > 0.f ? std::clamp(p.age / p.life, 0.f, 1.f) : 1.f;
        float pos[3] = {p.position.x + p.velocity.x * p.age,
                        p.position.y + p.velocity.y * p.age + .5f * p.gravity * p.age * p.age,
                        p.position.z + p.velocity.z * p.age};
        const float size = p.size0 + (p.size1 - p.size0) * u01;
        float tint[4] = {p.tint[0], p.tint[1], p.tint[2],
                         p.tint[3] * (p.mode == 4 ? 1.f : (1.f - u01) * (1.f - u01))};
        const bool ground = p.mode == 1 && p.texture == &wraith92_;
        context->OMSetBlendState(p.additive ? additive_.Get() : nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        quad(context, vp, pos, ground ? ground_right : right_v, ground ? ground_up : up_v, size,
             tint, p.mode, p.spin + p.spin_rate * p.age, p.mode == 4 ? 1.f - u01 : 1.f,
             p.mode == 4 ? p.seed : 0.f, p.texture, p.mode == 4 ? &wraith90_ : nullptr);
    }
}

void AgentWorldFx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                        ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                        const av::MapCamera& camera, double seconds, std::int64_t tick,
                        const av::sim::AbilityState& state,
                        std::span<const av::sim::DrillBot> bots, const RazeBotFx* raze_bot)
{
    if (!width || !height) return;
    if (raze_bot && raze_bot->fx.actorId == 0) raze_bot = nullptr;
    const bool copycats = draw_copycats(bots, tick);
    const bool any_shield = !shields_.empty() || !bot_bursts_.empty() ||
        std::any_of(bots.begin(), bots.end(), [](const av::sim::DrillBot& b) { return b.alive && b.isoShield; });
    const bool agent_fx = state.agent == av::sim::AgentId::reyna ||
        state.agent == av::sim::AgentId::iso || state.agent == av::sim::AgentId::raze ||
        state.agent == av::sim::AgentId::cypher || (state.agent == av::sim::AgentId::hush && state.enabled);
    if (!agent_fx && !any_shield && !raze_bot) {
        reset();
        if (copycats) copycat_vfx_->draw(context, target, depth, width, height, camera, double(tick) * av::sim::tick_seconds);
        return;
    }
    eye_ = {float(camera.eye[0]), float(camera.eye[1]), float(camera.eye[2])};
    if (last_seconds_ >= 0.0 && seconds < last_seconds_ - .05) {
        reyna_orbs_.clear();
        reyna_exits_.clear();
    }
    const double dt = last_seconds_ < 0 ? 0 : std::clamp(seconds - last_seconds_, 0.0, .1);
    last_seconds_ = seconds;
    for (auto& p : particles_) p.age += float(dt);
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.life; });

    const auto matrix = view_projection(camera, width, height);
    context->OMSetRenderTargets(1, &target, depth);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(no_cull_.Get());
    bind_mesh(context);
    bind_quad(context);
    if (state.agent == av::sim::AgentId::reyna) {
        draw_reyna(context, &matrix.m[0][0], camera, width, height, seconds, tick, state);
    } else if (state.agent == av::sim::AgentId::iso) {
        draw_iso(context, &matrix.m[0][0], camera, width, height, seconds, tick, state, bots);
    } else if (state.agent == av::sim::AgentId::raze) {
        draw_raze(context, &matrix.m[0][0], camera, seconds, tick, state);
    } else if (state.agent == av::sim::AgentId::cypher) {
        draw_cypher(context, &matrix.m[0][0], camera, seconds, tick, state, bots);
    } else if (state.agent == av::sim::AgentId::hush) {
        draw_hush(context, target, depth, width, height, &matrix.m[0][0], camera, seconds, tick, state);
    }
    if (raze_bot) draw_raze_bot(context, &matrix.m[0][0], seconds, tick, *raze_bot);
    draw_bot_shields(context, &matrix.m[0][0], camera, seconds, bots);
    draw_particles(context, &matrix.m[0][0], camera, width, height);
    if (raze_vfx_) {
        if (state.agent == av::sim::AgentId::raze || raze_bot)
            raze_vfx_->draw(context, target, depth, width, height, camera, double(tick) * av::sim::tick_seconds);
        else
            raze_vfx_->clear();
    }
    if (copycats) copycat_vfx_->draw(context, target, depth, width, height, camera, double(tick) * av::sim::tick_seconds);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
}

// copycat-vfx-native-v1 (port: copycat-vfx-display.mjs update): on each copycat movement state start
// (bot ccMs: 1 Neon High Gear, 2 Neon slide, 3 Jett dash, 4 Updraft, 5 drift, 6 Raze satchel launch)
// its systems play at their spot on the body; the ones without a fixed spot follow the bot until the
// state ends. Returns whether the copycat player has anything to draw this frame.
bool AgentWorldFx::draw_copycats(std::span<const av::sim::DrillBot> bots, std::int64_t tick)
{
    if (!copycat_vfx_) return false;
    struct System { const char* name; double up, back, side; bool fixed; };
    static const std::vector<System> systems[7] = {
        {},
        {{"neonSprint", 1.3, .18, 0, false}},
        {{"neonSlide", .25, 0, 0, false}, {"neonFootL", .12, -.35, -.14, false}, {"neonFootR", .12, -.35, .14, false}},
        {{"jettDash", 1, 0, 0, false}, {"jettDashOrigin", 1, 0, 0, true}},
        {{"jettUpdraft", 0, 0, 0, true}},
        {{"jettDrift", .9, 0, 0, false}},
        {{"razeBoost", .2, 0, 0, true}, {"razeTrail", 1, 0, 0, false}},
    };
    const double now = double(tick) * av::sim::tick_seconds;
    bool any = false;
    for (const auto& a : bots) {
        auto it = copycat_fx_.find(a.id);
        if (a.ccMs == 0 && it == copycat_fx_.end()) continue;
        if (it == copycat_fx_.end() || it->second.born != a.bornTick)
            it = copycat_fx_.insert_or_assign(a.id, CopycatFx{a.bornTick, 0, 0, 0, tick}).first;
        auto& st = it->second;
        st.seen = tick;
        any = true;
        const int ms = a.alive && a.visible && a.ccMs >= 1 && a.ccMs <= 6 ? a.ccMs : 0;
        const double mst = a.ccMst;
        const double yaw = a.yaw;
        const double px = a.position.x + a.offset.x, py = a.position.y, pz = a.position.z + a.offset.z;
        const auto place = [&](const System& s) -> RazeVfx::Vec {
            const double sn = std::sin(yaw), cs = std::cos(yaw);
            return {float(px - sn * s.back + cs * s.side), float(py + s.up), float(pz - cs * s.back - sn * s.side)};
        };
        const bool restart = ms == st.ms && ms != 0 && mst < st.mst - .02;
        if (ms != st.ms || restart) {
            st.token = ++copycat_token_;
            st.ms = ms;
            for (std::size_t n = 0; n < systems[ms].size(); ++n) {
                const auto& s = systems[ms][n];
                copycat_vfx_->play(s.name, place(s), now, true,
                                   s.fixed ? std::nullopt : std::optional<std::uint64_t>(st.token * 8 + n));
            }
        }
        for (std::size_t n = 0; n < systems[st.ms].size(); ++n)
            if (!systems[st.ms][n].fixed) copycat_vfx_->set_follow(st.token * 8 + n, place(systems[st.ms][n]));
        st.mst = mst;
    }
    std::erase_if(copycat_fx_, [&](const auto& e) { return e.second.seen != tick; });
    if (!any) copycat_vfx_->clear();
    return any;
}

void AgentWorldFx::draw_reyna(ID3D11DeviceContext* context, const float* vp,
                              const av::MapCamera& camera, unsigned width, unsigned height,
                              double seconds, std::int64_t tick,
                              const av::sim::AbilityState& state)
{
    using av::sim::tick_seconds;
    constexpr double kReynaOrbLife = 3.0;
    constexpr float kPulseRate = 8.f, kPulseLife = .25f, kPulseGrow = 9.655f, kPulseSize = .08f;
    constexpr float kBirthLife = .2f, kBirthSize = .06f, kBirthGrow = 18.f;
    constexpr double kExitLife = .22, kExpireLife = .35;
    constexpr float kReynaBarW = .5f, kReynaBarH = .07f, kReynaBarY = -.46f;

    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);
    const float right_v[3] = {right.x, right.y, right.z};
    const float up_v[3] = {up.x, up.y, up.z};
    // Left hand in camera space during Devour (reyna-display.mjs:21, 221): (-0.14, -0.12, -0.34).
    const XMFLOAT3 hand{
        float(camera.eye[0]) - right.x * .14f - up.x * .12f + forward[0] * .34f,
        float(camera.eye[1]) - right.y * .14f - up.y * .12f + forward[1] * .34f,
        float(camera.eye[2]) - right.z * .14f - up.z * .12f + forward[2] * .34f,
    };

    // 1. Sync Soul Orbs (reyna-display.mjs:260-267).
    // Note: tick-based ages use (tick - eventTick) * tick_seconds because frame.drill_seconds
    // (elapsed round time) may have a different zero point than the sim tick counter.
    std::vector<ReynaOrb> seen;
    seen.reserve(state.reOrbs.size());
    for (const auto& orb : state.reOrbs) {
        auto found = std::find_if(reyna_orbs_.begin(), reyna_orbs_.end(),
                                  [&](const ReynaOrb& o) { return o.id == orb.id; });
        ReynaOrb live;
        const double remaining = double(orb.untilTick - tick) * tick_seconds;
        if (found == reyna_orbs_.end()) {
            live = {orb.id, {float(orb.position.x), float(orb.position.y), float(orb.position.z)},
                    seconds, seconds + remaining};
        } else {
            live = *found;
            live.expire_at = seconds + remaining;
        }
        seen.push_back(live);
    }
    const double devour_age = state.reDevourAt >= 0 ? double(tick - state.reDevourAt) * tick_seconds : 1e9;
    const double dismiss_age = state.reDismissAt >= 0 ? double(tick - state.reDismissAt) * tick_seconds : 1e9;
    for (const auto& old : reyna_orbs_) {
        const bool kept = std::any_of(seen.begin(), seen.end(),
                                      [&](const ReynaOrb& o) { return o.id == old.id; });
        if (kept) continue;
        const bool used = std::abs(devour_age) < .2 || std::abs(dismiss_age) < .2;
        reyna_exits_.push_back({old, seconds, used, used ? kExitLife : kExpireLife});
    }
    reyna_orbs_ = std::move(seen);
    std::erase_if(reyna_exits_, [&](const ReynaOrbExit& e) {
        return seconds - e.at >= e.life || seconds < e.at;
    });

    const auto draw_orb = [&](const ReynaOrb& orb, float scale, float alpha, bool is_exit,
                              bool to_hand, double exit_u) {
        const float seed = float(std::fmod(double(orb.id) * 7.31, 17.0));
        const double t = seconds - orb.born;
        const float bob = std::sin(float(seconds) * 1.7f + seed) * .02f;
        const float pos[3] = {orb.position.x, orb.position.y + bob, orb.position.z};

        // Glow quad (scale 2.2, additive, renderOrder -1).
        bind_quad(context);
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        const float glow_tint[4] = {1.f, 1.f, 1.f, alpha};
        quad(context, vp, pos, right_v, up_v, 2.2f * scale, glow_tint, 9);

        // Two tar discs (discB scale 4.0, discA scale 2.5, faced to camera +X, spun).
        if (reyna_disc_ && reyna_disc_count_) {
            bind_mesh(context);
            context->RSSetState(no_cull_.Get());
            XMVECTOR fx = XMVector3Normalize(XMVectorSet(eye_[0] - pos[0], eye_[1] - pos[1], eye_[2] - pos[2], 0.f));
            float fx_y = XMVectorGetY(fx);
            XMVECTOR ref_up = std::abs(fx_y) < .99f ? XMVectorSet(0.f, 1.f, 0.f, 0.f) : XMVectorSet(0.f, 0.f, 1.f, 0.f);
            XMVECTOR fz = XMVector3Normalize(XMVector3Cross(fx, ref_up));
            XMVECTOR fy = XMVector3Cross(fz, fx);
            const auto draw_disc = [&](float dscale, float spin, float dseed, const float col[3]) {
                const float cs = std::cos(spin), sn = std::sin(spin);
                XMVECTOR sy = fy * cs + fz * sn;
                XMVECTOR sz = -fy * sn + fz * cs;
                XMMATRIX rot(fx, sy, sz, XMVectorSet(0, 0, 0, 1));
                XMMATRIX m = XMMatrixScaling(dscale * scale, dscale * scale, dscale * scale) * rot *
                             XMMatrixTranslation(pos[0], pos[1], pos[2]);
                XMFLOAT4X4 mat{};
                XMStoreFloat4x4(&mat, m);
                const float dtint[4] = {col[0], col[1], col[2], alpha};
                context->OMSetBlendState(alpha_blend_.Get(), nullptr, UINT_MAX);
                context->OMSetDepthStencilState(depth_read_.Get(), 0);
                // Inline mesh call with alpha_blend_ (mesh() only toggles additive/opaque).
                const UINT stride = sizeof(float) * 8, offset = 0;
                context->IASetVertexBuffers(0, 1, reyna_disc_.GetAddressOf(), &stride, &offset);
                context->IASetIndexBuffer(reyna_disc_index_.Get(), DXGI_FORMAT_R16_UINT, 0);
                MeshConstants mc{};
                std::memcpy(mc.view_projection, vp, sizeof(mc.view_projection));
                std::memcpy(mc.model, &mat.m[0][0], sizeof(mc.model));
                std::memcpy(mc.tint, dtint, sizeof(mc.tint));
                mc.params[0] = float(seconds);
                mc.params[1] = 13.f;
                mc.params[2] = dseed;
                mc.params[3] = 1.f;
                mc.extra[1] = eye_[0]; mc.extra[2] = eye_[1]; mc.extra[3] = eye_[2];
                context->UpdateSubresource(mesh_constants_.Get(), 0, nullptr, &mc, 0, 0);
                context->DrawIndexed(reyna_disc_count_, 0, 0);
            };
            const float col_b[3] = {.0144f, 0.f, .02f};
            const float col_a[3] = {.009293f, .000501f, .010417f};
            draw_disc(4.f, -float(seconds) * .25f, seed + 3.7f, col_b);
            draw_disc(2.5f, float(seconds) * .4f, seed, col_a);
        }

        // Core orb mesh (opaque, depth write on, spun around +Y).
        if (reyna_orb_ && reyna_orb_count_) {
            bind_mesh(context);
            context->RSSetState(back_cull_.Get());
            const float yaw = float(seconds) * .3f * (2.f * std::numbers::pi_v<float>) / 3.f;
            XMMATRIX m = XMMatrixScaling(scale, scale, scale) * XMMatrixRotationY(yaw) *
                         XMMatrixTranslation(pos[0], pos[1], pos[2]);
            XMFLOAT4X4 mat{};
            XMStoreFloat4x4(&mat, m);
            const float ctint[4] = {1.f, 1.f, 1.f, alpha};
            mesh(context, vp, &mat.m[0][0], reyna_orb_.Get(), sizeof(float) * 8,
                 reyna_orb_index_.Get(), reyna_orb_count_, ctint, 12, float(seconds), seed, 1.f,
                 nullptr, nullptr, false, true);
        }

        // Flare pulses (3 quads, 8/s, 0.25 s life) + birth/expiry flash (orb-flare.png, additive).
        bind_quad(context);
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        if (reyna_flare_.ready) {
            const float period = 3.f / kPulseRate;
            for (int k = 0; k < 3; ++k) {
                const float age = std::fmod(float(t) + float(k) / kPulseRate, period);
                if (age >= kPulseLife || t <= 0.0 || age < 0.f) continue;
                const float u_p = age / kPulseLife;
                const float psize = kPulseSize * (1.f + (kPulseGrow - 1.f) * u_p);
                const float ptint[4] = {1.f, .22f, .78f, alpha * (1.f - u_p) * (1.f - u_p) * .8f * 1.6f};
                quad(context, vp, pos, right_v, up_v, psize, ptint, 1, 0.f, 1.f, 0.f, &reyna_flare_);
            }
            if (is_exit && !to_hand) {
                const float eu = float(exit_u);
                const float esize = kBirthSize * (1.f + 11.f * eu);
                const float etint[4] = {1.f, .45f, .9f, std::pow(1.f - eu, 1.5f) * 1.2f * 1.6f};
                quad(context, vp, pos, right_v, up_v, esize, etint, 1, 0.f, 1.f, 0.f, &reyna_flare_);
            } else if (t >= 0.0 && t < kBirthLife) {
                const float bu = float(t / kBirthLife);
                const float bsize = kBirthSize * (1.f + (kBirthGrow - 1.f) * bu) * scale;
                const float btint[4] = {1.f, .45f, .9f, (1.f - bu) * (1.f - bu) * 1.6f};
                quad(context, vp, pos, right_v, up_v, bsize, btint, 1, 0.f, 1.f, 0.f, &reyna_flare_);
            }
        }

        // Timer bar (live orbs only, does not bob, depthTest false).
        if (!is_exit) {
            const float frac = float(std::clamp((orb.expire_at - seconds) / kReynaOrbLife, 0.0, 1.0));
            const float bar_pos[3] = {orb.position.x, orb.position.y + kReynaBarY, orb.position.z};
            QuadConstants c{};
            std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
            c.right[0] = right.x * kReynaBarW; c.right[1] = right.y * kReynaBarW; c.right[2] = right.z * kReynaBarW;
            c.up[0] = up.x * kReynaBarH; c.up[1] = up.y * kReynaBarH; c.up[2] = up.z * kReynaBarH;
            c.center_size[0] = bar_pos[0]; c.center_size[1] = bar_pos[1]; c.center_size[2] = bar_pos[2];
            c.center_size[3] = 1.f;
            c.tint[0] = c.tint[1] = c.tint[2] = c.tint[3] = 1.f;
            c.params[1] = 10.f;
            c.params[2] = frac;
            context->UpdateSubresource(quad_constants_.Get(), 0, nullptr, &c, 0, 0);
            context->OMSetBlendState(alpha_blend_.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth_none_.Get(), 0);
            context->Draw(6, 0);
        }
    };

    for (const auto& orb : reyna_orbs_) {
        draw_orb(orb, 1.f, 1.f, false, false, 0.0);
    }
    for (const auto& ex : reyna_exits_) {
        const double eu = (seconds - ex.at) / ex.life;
        ReynaOrb o = ex.orb;
        if (ex.to_hand) {
            const float u2 = float(eu * eu);
            o.position.x = ex.orb.position.x + (hand.x - ex.orb.position.x) * u2;
            o.position.y = ex.orb.position.y + (hand.y - ex.orb.position.y) * u2;
            o.position.z = ex.orb.position.z + (hand.z - ex.orb.position.z) * u2;
            const float k = float(1.0 - eu);
            draw_orb(o, std::max(.05f, k), k, true, true, eu);
        } else {
            const float k = float(1.0 - eu * eu);
            draw_orb(o, std::max(.05f, k), k, true, false, eu);
        }
    }

    // 2. Devour Beam: 3 twisting strands + 1 additive glow ribbon (reyna-display.mjs:148-179, 286-301).
    if (state.reHealActive && state.reHealUntil > tick) {
        constexpr int kSeg = 40, kStrands = 3;
        const XMVECTOR bA = XMVectorSet(float(state.reHealPos.x), float(state.reHealPos.y), float(state.reHealPos.z), 0.f);
        const XMVECTOR bC = XMVectorSet(hand.x, hand.y, hand.z, 0.f);
        const float len = XMVectorGetX(XMVector3Length(bC - bA));
        if (len > 1e-4f) {
            const XMVECTOR mid = (bA + bC) * .5f + XMVectorSet(0.f, std::min(.12f, len * .03f), 0.f, 0.f);
            const XMVECTOR eye_v = XMVectorSet(eye_[0], eye_[1], eye_[2], 0.f);

            const auto fill_ribbon = [&](std::vector<TrailVertex>& out, int strand_idx,
                                         float phase, float radius, bool is_glow) {
                for (int i = 0; i <= kSeg; ++i) {
                    const float u_t = float(i) / float(kSeg), iu = 1.f - u_t;
                    XMVECTOR p = bA * (iu * iu) + mid * (2.f * iu * u_t) + bC * (u_t * u_t);
                    XMVECTOR tang = XMVector3Normalize((mid - bA) * (2.f * iu) + (bC - mid) * (2.f * u_t));
                    XMVECTOR n1 = XMVector3Normalize(XMVector3Cross(eye_v - p, tang));
                    XMVECTOR n2 = XMVector3Cross(tang, n1);
                    if (radius > 0.f) {
                        const float env = std::pow(std::sin(std::numbers::pi_v<float> * std::min(1.f, u_t * 1.15f)), .8f);
                        const float ang = phase + u_t * 7.f - float(seconds) * 6.f;
                        p = p + n1 * (std::cos(ang) * radius * env) + n2 * (std::sin(ang) * radius * env);
                    }
                    const float half_w = is_glow ? (.22f * (1.f - u_t) + .06f * u_t)
                                                 : (.055f * (1.f - u_t) + .018f * u_t);
                    XMVECTOR side = XMVector3Normalize(XMVector3Cross(eye_v - p, tang)) * half_w;
                    XMFLOAT3 p1{}, p2{};
                    XMStoreFloat3(&p1, p + side);
                    XMStoreFloat3(&p2, p - side);
                    out.push_back({{p1.x, p1.y, p1.z}, {u_t, 0.f}, {float(strand_idx), 0.f, 0.f, 1.f}});
                    out.push_back({{p2.x, p2.y, p2.z}, {u_t, 1.f}, {float(strand_idx), 0.f, 0.f, 1.f}});
                }
            };

            const float since = state.reDevourAt >= 0 ? float(devour_age) : 1.f;
            const float rem = float(double(state.reHealUntil - tick) * tick_seconds);
            const float al = std::clamp(since / .1f, 0.f, 1.f) * std::clamp(rem / .15f, 0.f, 1.f);

            const auto draw_ribbon = [&](const std::vector<TrailVertex>& verts, UINT idx_count,
                                         bool additive, float mode) {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                if (FAILED(context->Map(trail_vertices_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
                std::memcpy(mapped.pData, verts.data(), verts.size() * sizeof(TrailVertex));
                context->Unmap(trail_vertices_.Get(), 0);
                TrailConstants tc{};
                std::memcpy(tc.view_projection, vp, sizeof(tc.view_projection));
                tc.tint[0] = float(seconds);
                tc.tint[1] = len;
                tc.tint[2] = al;
                tc.tint[3] = mode;
                context->UpdateSubresource(trail_constants_.Get(), 0, nullptr, &tc, 0, 0);
                const UINT stride = sizeof(TrailVertex), offset = 0;
                context->IASetInputLayout(trail_layout_.Get());
                context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                context->IASetVertexBuffers(0, 1, trail_vertices_.GetAddressOf(), &stride, &offset);
                context->IASetIndexBuffer(reyna_beam_index_.Get(), DXGI_FORMAT_R16_UINT, 0);
                context->VSSetShader(trail_vs_.Get(), nullptr, 0);
                context->PSSetShader(trail_ps_.Get(), nullptr, 0);
                context->VSSetConstantBuffers(0, 1, trail_constants_.GetAddressOf());
                context->PSSetConstantBuffers(0, 1, trail_constants_.GetAddressOf());
                context->RSSetState(no_cull_.Get());
                context->OMSetBlendState(additive ? additive_.Get() : alpha_blend_.Get(), nullptr, UINT_MAX);
                context->OMSetDepthStencilState(depth_read_.Get(), 0);
                context->DrawIndexed(idx_count, 0, 0);
            };

            trail_vertices_data_.clear();
            fill_ribbon(trail_vertices_data_, 0, 0.f, 0.f, true);
            draw_ribbon(trail_vertices_data_, kSeg * 6, true, 2.f);

            trail_vertices_data_.clear();
            for (int k = 0; k < kStrands; ++k) {
                fill_ribbon(trail_vertices_data_, k, float(k) * 2.f * std::numbers::pi_v<float> / float(kStrands),
                            .045f, false);
            }
            draw_ribbon(trail_vertices_data_, kStrands * kSeg * 6, false, 1.f);
        }
    }

    // 3. Dismiss / Devour screen tint (reyna-display.mjs:129-145, 306-314).
    const bool dismissing = state.reDismissAt >= 0 && state.reDismissUntil > tick;
    const float dismiss_rem = dismissing ? float(double(state.reDismissUntil - tick) * tick_seconds) : 0.f;
    const float dismiss_w = dismissing
        ? std::clamp(float(dismiss_age) / .08f, 0.f, 1.f) * std::clamp(dismiss_rem / .15f, 0.f, 1.f)
        : 0.f;
    const bool devouring = state.reHealActive && state.reHealUntil > tick;
    const float devour_rem = devouring ? float(double(state.reHealUntil - tick) * tick_seconds) : 0.f;
    const float devour_w = devouring ? std::clamp(devour_rem / .2f, 0.f, 1.f) : 0.f;
    if (dismiss_w + devour_w > .001f) {
        bind_quad(context);
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(premul_blend_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_none_.Get(), 0);
        QuadConstants c{};
        c.tint[0] = dismiss_w;
        c.tint[1] = devour_w;
        c.tint[2] = float(seconds);
        c.tint[3] = height ? float(width) / float(height) : 1.78f;
        c.params[1] = 11.f;
        context->UpdateSubresource(quad_constants_.Get(), 0, nullptr, &c, 0, 0);
        context->Draw(6, 0);
    }
}

void AgentWorldFx::draw_iso(ID3D11DeviceContext* context, const float* vp, const av::MapCamera& camera,
                            unsigned width, unsigned height, double seconds, std::int64_t tick,
                            const av::sim::AbilityState& state,
                            std::span<const av::sim::DrillBot> bots)
{
    using av::sim::tick_seconds;
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);
    const float right_v[3] = {right.x, right.y, right.z};
    const float up_v[3] = {up.x, up.y, up.z};

    // Orbs: iso-display.mjs:85-104, 129-149. Sim fields: AbilityState::isoOrbs (3 s life).
    std::vector<LiveOrb> seen;
    for (const auto& orb : state.isoOrbs) {
        auto found = std::find_if(orbs_.begin(), orbs_.end(),
                                  [&](const LiveOrb& o) { return o.id == orb.id; });
        LiveOrb live;
        const double remaining = double(orb.untilTick - tick) * tick_seconds;
        if (found == orbs_.end()) {
            live = {orb.id, {float(orb.position.x), float(orb.position.y), float(orb.position.z)},
                    seconds, seconds + remaining};
        } else {
            live = *found;
            live.expire_at = seconds + remaining;
        }
        seen.push_back(live);
    }
    const double shield_age = state.isoShieldAt >= 0 ? double(tick - state.isoShieldAt) * tick_seconds : 1e9;
    for (const auto& old : orbs_) {
        const bool kept = std::any_of(seen.begin(), seen.end(),
                                      [&](const LiveOrb& o) { return o.id == old.id; });
        if (kept) continue;
        const bool popped = std::abs(shield_age) < .2; // iso-display.mjs:133
        exits_.push_back({old, seconds, popped, popped ? kOrbPop : kOrbTimeout});
    }
    orbs_ = seen;
    std::erase_if(exits_, [&](const OrbExit& e) { return seconds - e.at >= e.life || seconds < e.at; });

    const auto draw_orb = [&](const LiveOrb& orb, float scale, float alpha, bool popped, double age,
                              bool is_exit) {
        float pos[3] = {orb.position.x, orb.position.y, orb.position.z};
        const float seed = float(std::fmod(float(orb.id) * 2.39f, 6.28318f)); // iso-display.mjs:86
        const double t = seconds - orb.born;
        const float grow = float(std::min(1.0, t / kOrbBirth));
        const float s = scale * (.4f + .6f * (1.f - std::pow(1.f - grow, 3.f))); // iso-display.mjs:87
        pos[1] += std::sin(float(seconds) * 2.f + seed) * .015f;
        XMMATRIX model = XMMatrixScaling(kOrbRadius * s, kOrbRadius * s, kOrbRadius * s)
                       * XMMatrixTranslation(pos[0], pos[1], pos[2]);
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, model);
        const float core_tint[4] = {1, 1, 1, alpha};
        // three.js default FrontSide: back faces would add a full-strength rim over the whole orb.
        context->RSSetState(back_cull_.Get());
        bind_mesh(context);
        mesh(context, vp, &m.m[0][0], sphere_.Get(), sizeof(float) * 8, sphere_index_.Get(), sphere_count_,
             core_tint, 0, float(seconds), 1.f, 1.f, &orb_shapes_, nullptr, true, false);
        context->RSSetState(no_cull_.Get());
        bind_quad(context);
        // glow quad, 1.5 x, renderOrder -1 (iso-display.mjs:90)
        const float glow_tint[4] = {1, 1, 1, alpha};
        quad(context, vp, pos, right_v, up_v, kOrbGlow * s, glow_tint, 0);
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        // frame, .62 x, spin .1 turns/s + seed, tint (.38,.24,1) x .75 (iso-display.mjs:89)
        if (!popped) {
            const float frame_tint[4] = {.38f, .24f, 1.f, alpha * .75f};
            quad(context, vp, pos, right_v, up_v, kOrbFrame * s, frame_tint, 2,
                 float(seconds) * .1f * 6.28318f + seed, 1.f, 0.f, &orb_frame_);
        } else {
            // iso-display.mjs:146-149: the one frame flies out x1.35 -> 2.6, hot flare .5 -> 2.7 m
            const float u = float(age / kOrbPop);
            const float pop_tint[4] = {.38f, .24f, 1.f, (1.f - u) * 1.4f};
            quad(context, vp, pos, right_v, up_v, kOrbFrame * (1.35f + 1.25f * u), pop_tint, 2,
                 float(seconds) * .1f * 6.28318f + seed, 1.f, 0.f, &orb_frame_);
            const float hot[4] = {1.f, .84f, 1.f, std::pow(1.f - u, 1.5f) * 1.6f};
            quad(context, vp, pos, right_v, up_v, .5f + 2.2f * u, hot, 1, 0.f, 1.f, 0.f, &orb_glow_);
        }
        if (!popped && t < kOrbBirth) {
            // iso-display.mjs:100-104: flash .3 -> 1.5 m over .25 s
            const float u = float(t / kOrbBirth);
            const float hot[4] = {1.f, .84f, 1.f, (1.f - u) * (1.f - u)};
            quad(context, vp, pos, right_v, up_v, .3f + 1.2f * u, hot, 1, 0.f, 1.f, 0.f, &orb_glow_);
        }
        // timer bar: iso-display.mjs:92, 108-111, .5 x .07 m, 46 cm below, through walls; hidden on exit (:131)
        if (!is_exit) {
            const float frac = float(std::clamp((orb.expire_at - seconds) / kOrbLife, 0.0, 1.0));
            const float bar_pos[3] = {pos[0], pos[1] + kBarY - std::sin(float(seconds) * 2.f + seed) * .015f, pos[2]};
            const float bar_tint[4] = {1, 1, 1, 1};
            QuadConstants c{};
            std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
            c.right[0] = right.x * kBarWidth; c.right[1] = right.y * kBarWidth; c.right[2] = right.z * kBarWidth;
            c.up[0] = up.x * kBarHeight; c.up[1] = up.y * kBarHeight; c.up[2] = up.z * kBarHeight;
            c.center_size[0] = bar_pos[0]; c.center_size[1] = bar_pos[1]; c.center_size[2] = bar_pos[2];
            c.center_size[3] = 1.f;
            std::memcpy(c.tint, bar_tint, sizeof(c.tint));
            c.params[1] = 3.f;
            c.params[2] = frac;
            context->UpdateSubresource(quad_constants_.Get(), 0, nullptr, &c, 0, 0);
            context->OMSetBlendState(alpha_blend_.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth_none_.Get(), 0);
            context->Draw(6, 0);
        }
    };
    for (const auto& orb : orbs_) {
        draw_orb(orb, 1.f, 1.f, false, seconds - orb.born, false);
    }
    for (const auto& e : exits_) {
        const double u = (seconds - e.at) / e.life;
        if (e.popped) draw_orb(e.orb, 1.f + .5f * float(u), float(std::pow(1.0 - u, 2.0)), true, u * e.life, true);
        else draw_orb(e.orb, std::max(.05f, float(1.0 - u * u)), float(1.0 - u), false, 0.f, true);
    }

    // bot-shield-any-agent-v1: the bot shield draws in draw_bot_shields for every player agent.
    // Screen edge while the shield is up (iso-display.mjs:58-67, 154-161).
    const float shield_w = state.isoShield ? 1.f : 0.f;
    const float form_t = state.isoShieldAt >= 0 ? float(double(tick - state.isoShieldAt) * tick_seconds) : 1e9f;
    const float brk_t = state.isoBreakAt >= 0 ? float(double(tick - state.isoBreakAt) * tick_seconds) : 1e9f;
    const float form_w = form_t >= 0.f && form_t < .45f ? (1.f - form_t / .45f) * (1.f - form_t / .45f) : 0.f;
    const float brk_w = brk_t >= 0.f && brk_t < .35f ? (1.f - brk_t / .35f) * (1.f - brk_t / .35f) : 0.f;
    if (shield_w + form_w + brk_w > .001f) {
        bind_quad(context);
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(premul_blend_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_none_.Get(), 0);
        QuadConstants c{};
        c.tint[0] = shield_w;
        c.tint[1] = form_w;
        c.tint[2] = brk_w;
        c.tint[3] = float(seconds);
        c.params[1] = 12.f;
        c.params[2] = height ? float(width) / float(height) : 1.78f;
        context->UpdateSubresource(quad_constants_.Get(), 0, nullptr, &c, 0, 0);
        context->Draw(6, 0);
    }
}

void AgentWorldFx::draw_bot_shields(ID3D11DeviceContext* context, const float* vp, const av::MapCamera& camera,
                                    double seconds, std::span<const av::sim::DrillBot> bots)
{
    // bot-shield-any-agent-v1: the Kill Contract duel bot carries the shield whoever the player plays.
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);
    const float right_v[3] = {right.x, right.y, right.z};
    const float up_v[3] = {up.x, up.y, up.z};

    // Shield on a bot: iso-shield-port-v1, iso-bot-shield.mjs 154-250 with the real meshes (iso-shield3p/meshes.json).
    // Root = the bot's feet; the capsule meshes sit at CENTER + .02 and turn to the camera around Y (faceCam).
    constexpr float kCenter = .97f + .02f;
    const auto ramp = [](float age, float a, float d) { return std::clamp((age - a) / d, 0.f, 1.f); };
    const auto shield_draw = [&](const ShieldMesh& sm, const XMMATRIX& model, const float tint[4], int mode,
                                 float time, float reveal, float boost, const Texture* map, const Texture* map2,
                                 ID3D11BlendState* blend, ID3D11RasterizerState* raster) {
        if (!sm.count) return;
        XMFLOAT4X4 mm{};
        XMStoreFloat4x4(&mm, model);
        const UINT stride = sizeof(float) * 8, offset = 0;
        context->IASetVertexBuffers(0, 1, sm.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(sm.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->OMSetBlendState(blend, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        context->RSSetState(raster);
        MeshConstants c{};
        std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
        std::memcpy(c.model, &mm.m[0][0], sizeof(c.model));
        std::memcpy(c.tint, tint, sizeof(c.tint));
        c.params[0] = time; c.params[1] = float(mode); c.params[2] = reveal; c.params[3] = boost;
        c.extra[0] = 1.f; // ENEMY colour is always mixed in (iso-bot-shield.mjs:72, 88)
        c.extra[1] = eye_[0]; c.extra[2] = eye_[1]; c.extra[3] = eye_[2];
        context->UpdateSubresource(mesh_constants_.Get(), 0, nullptr, &c, 0, 0);
        ID3D11ShaderResourceView* maps[] = {map && map->ready ? map->view.Get() : nullptr,
                                            map2 && map2->ready ? map2->view.Get() : nullptr};
        context->PSSetShaderResources(0, 2, maps);
        context->PSSetSamplers(0, 1, wrap_.GetAddressOf());
        context->DrawIndexed(sm.count, 0, 0);
    };
    const auto face_yaw = [&](const std::array<float, 3>& p) {
        return std::atan2(float(camera.eye[0]) - p[0], float(camera.eye[2]) - p[2]);
    };
    const auto capsule_model = [&](const std::array<float, 3>& feet, float sx, float sy, float sz, float yaw,
                                   float y) {
        return XMMatrixScaling(sx, sy, sz) * XMMatrixRotationY(yaw) * XMMatrixTranslation(feet[0], feet[1] + y, feet[2]);
    };
    const auto sprite = [&](const float pos[3], float size, const float tint[4], float spin) {
        quad(context, vp, pos, right_v, up_v, size, tint, 13, spin, 1.f, 0.f, &triangle_);
    };

    std::vector<BotShield> seen_shields;
    for (const auto& bot : bots) {
        if (!bot.alive || !bot.isoShield) continue;
        const auto found = std::find_if(shields_.begin(), shields_.end(),
                                        [&](const BotShield& s) { return s.id == bot.id; });
        BotShield shield;
        if (found != shields_.end()) {
            shield = std::move(*found);
        } else {
            shield.id = bot.id;
            shield.born = seconds;
        }
        shield.position = {float(bot.position.x + bot.offset.x), float(bot.position.y + bot.offset.y),
                           float(bot.position.z + bot.offset.z)};
        seen_shields.push_back(std::move(shield));
    }
    for (const auto& old : shields_) {
        if (std::any_of(seen_shields.begin(), seen_shields.end(), [&](const BotShield& s) { return s.id == old.id; })) {
            continue;
        }
        // breakBurst only when the bot is still alive (shield broken), not when it died (iso-bot-shield.mjs:286).
        const bool alive = std::any_of(bots.begin(), bots.end(),
                                       [&](const av::sim::DrillBot& b) { return b.id == old.id && b.alive; });
        if (!alive) continue;
        BotBurst burst;
        burst.position = old.position;
        burst.at = seconds;
        for (auto& r : burst.rise) r = .5f + random() * .5f;
        for (int i = 0; i < 20; ++i) {
            const float a = random() * 6.283f, h = random() * 2.5f - .25f;
            ShieldShard sh;
            sh.local[0] = std::cos(a) * .5f; sh.local[1] = std::max(.05f, .97f + h * .5f); sh.local[2] = std::sin(a) * .5f;
            sh.life = .2f + random() * .1f;
            sh.size = .3f + random() * .4f;
            sh.velocity[0] = std::cos(a) * .25f; sh.velocity[1] = (random() - .3f) * .3f; sh.velocity[2] = std::sin(a) * .25f;
            sh.rot = random() * 6.28f;
            burst.shards.push_back(sh);
        }
        bot_bursts_.push_back(std::move(burst));
    }
    shields_ = std::move(seen_shields);
    std::erase_if(bot_bursts_, [&](const BotBurst& b) { return seconds - b.at > .5 || seconds < b.at; });

    const float pi = std::numbers::pi_v<float>;
    for (auto& s : shields_) {
        const float age = float(seconds - s.born);
        const float t = float(seconds);
        const float yaw = face_yaw(s.position);
        // tickShield (iso-bot-shield.mjs:176-215)
        const float form_rim = std::min(1.f, age / kBotFormRim), form_frame = std::min(1.f, age / kBotFormFrame);
        const float reveal = 1.f - (1.f - form_rim) * (1.f - form_rim);
        const float boost = age < kBotFormRim ? 1.f + .4f * form_rim : 1.f;
        const float frame_alpha = age < kBotFormFrame
            ? 1.1f * (1.f + .7f * form_frame) * std::sqrt(form_frame)
            : 1.1f * (1.f + .25f * std::max(0.f, 1.f - (age - kBotFormFrame) / .25f));
        if (age >= s.next_flower) {
            s.next_flower = age + 1.0;
            s.flowers.push_back(seconds);
        }
        std::erase_if(s.flowers, [&](double at) { return (seconds - at) / 2.0 >= 1.0 || seconds < at; });
        if (age > .3f) {
            while (s.next_tri <= age) {
                s.next_tri = std::max(s.next_tri, .3) + .1;
                const float a = random() * 6.283f;
                ShieldTri tri;
                tri.local[0] = std::cos(a) * .4f; tri.local[1] = .27f + (random() - .5f) * .1f; tri.local[2] = std::sin(a) * .4f;
                tri.at = seconds;
                tri.life = .75f + random() * .25f;
                tri.velocity[0] = (random() - .5f) * .2f; tri.velocity[1] = .1f + random() * .2f; tri.velocity[2] = (random() - .5f) * .2f;
                tri.size = 1.5f + random() * .25f;
                tri.rot = random() * 6.28f;
                tri.rot_rate = (random() - .5f) * .6f * 6.28f;
                s.tris.push_back(tri);
            }
        }
        std::erase_if(s.tris, [&](const ShieldTri& p) { return (seconds - p.at) / p.life >= 1.0 || seconds < p.at; });

        bind_mesh(context);
        // renderOrder 29: pillar, outer hexa, flowers (all additive, double side)
        const float pillar_tint[4] = {1, 1, 1, ramp(age, 0.f, .2f) * .5f};
        shield_draw(shield_pillar_, capsule_model(s.position, 18.f, 4.8f, 18.f, 0.f, .005f), pillar_tint, 16, t, 1, 1,
                    nullptr, nullptr, additive_.Get(), no_cull_.Get());
        const float outer_tint[4] = {.128f, .758f, 1.f, ramp(age, .2f, .15f) * .5f};
        shield_draw(shield_hexa_, capsule_model(s.position, 9.f, 9.f, 9.f, pi, .012f), outer_tint, 11, t, 1, 1,
                    nullptr, nullptr, additive_.Get(), no_cull_.Get());
        for (const double at : s.flowers) {
            const float u = float((seconds - at) / 2.0);
            const float sc = std::max(1e-4f, 12.5f * u);
            const float flower_tint[4] = {.75f * 1.6f, .521f * 1.6f, 1.6f, .5f * (1.f - u)};
            shield_draw(shield_hexa_, capsule_model(s.position, sc, sc, sc, pi, .01f), flower_tint, 11, t, 1, 1,
                        nullptr, nullptr, additive_.Get(), no_cull_.Get());
        }
        // 30 dark base, 31 hexa fire (bottom mesh), 32 outline, 33 rim, 34 frame
        const float ground_a = ramp(age, .2f, .15f);
        const float dark_tint[4] = {1, 1, 1, ground_a};
        shield_draw(shield_bottom_, capsule_model(s.position, 60.f, 44.65f, 50.f, yaw, kCenter), dark_tint, 15, t, 1, 1,
                    nullptr, nullptr, alpha_blend_.Get(), no_cull_.Get());
        const float fire_tint[4] = {1, 1, 1, ground_a};
        shield_draw(shield_bottom_, capsule_model(s.position, 60.f, 44.65f, 50.f, yaw, kCenter), fire_tint, 14, t, 1, 1,
                    &hexa_, &clouds_, additive_.Get(), no_cull_.Get());
        const float ol_tint[4] = {1, 1, 1, ramp(age, .3f, .1f)};
        shield_draw(shield_capsule_, capsule_model(s.position, 60.6f, 44.65f * 1.005f, 50.5f, yaw, kCenter), ol_tint, 2,
                    t, 1, 1, nullptr, nullptr, additive_.Get(), front_cull_.Get());
        const float rim_tint[4] = {1, 1, 1, 1};
        shield_draw(shield_capsule_, capsule_model(s.position, 60.f, 44.65f, 50.f, yaw, kCenter), rim_tint, 1, t,
                    reveal, boost, &folding_, nullptr, additive_.Get(), no_cull_.Get());
        const float frame_tint[4] = {.62f, .42f, 1.f, frame_alpha};
        shield_draw(shield_frame_, capsule_model(s.position, 60.f, 44.65f, 55.f, yaw, kCenter), frame_tint, 3, t, 1, 1,
                    &frame_thin_, nullptr, additive_.Get(), no_cull_.Get());
        // 35 radianite triangles: billboards drifting up, size .2 -> .3 x 1.5-1.75
        bind_quad(context);
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        for (const auto& p : s.tris) {
            const float dt = float(seconds - p.at), u = dt / p.life;
            const float pos[3] = {s.position[0] + p.local[0] + p.velocity[0] * dt,
                                  s.position[1] + p.local[1] + p.velocity[1] * dt,
                                  s.position[2] + p.local[2] + p.velocity[2] * dt};
            const float tint[4] = {(.584f + (.298f - .584f) * u) * 1.3f, (.701f + (.514f - .701f) * u) * 1.3f, .922f * 1.3f,
                                   std::min(1.f, u / .3f) * std::sqrt(std::max(0.f, 1.f - u))};
            sprite(pos, p.size * (.2f + .1f * u), tint, p.rot + p.rot_rate * dt);
        }
    }

    // Break burst (iso-bot-shield.mjs:218-250): frame .1 s, rims .2 / .4 s, flash .1 s, rising + swelling; 20 shards.
    for (const auto& b : bot_bursts_) {
        const float age = float(seconds - b.at);
        const float yaw = face_yaw(b.position);
        const float bt = float(b.at);
        bind_mesh(context);
        struct Part { const ShieldMesh* mesh; float life, grow, z, xyz_scale; int mode; bool face; };
        const Part parts[4] = {{&shield_frame_, .1f, .15f, 55.f, 1.f, 3, true},
                               {&shield_capsule_, .2f, .21f, 50.f, 1.f, 1, true},
                               {&shield_capsule_, .4f, .25f, 50.f, 1.f, 1, true},
                               {&shield_capsule_, .1f, .35f, 45.f, 1.3f, 17, false}};
        for (int i = 0; i < 4; ++i) {
            const auto& p = parts[i];
            const float u = age / p.life;
            if (u >= 1.f || u < 0.f) continue;
            const float k = p.xyz_scale * (1.f + p.grow * u);
            const auto model = capsule_model(b.position, 60.f * k, 44.65f * k, p.z * k, p.face ? yaw : 0.f,
                                             kCenter + b.rise[i] * age);
            if (p.mode == 1) { // rim copy: reveal 1, boost 1.6, alpha 1 - u, time frozen at the break
                const float tint[4] = {1, 1, 1, 1.f - u};
                shield_draw(*p.mesh, model, tint, 1, bt, 1.f, 1.6f, &folding_, nullptr, additive_.Get(), no_cull_.Get());
            } else if (p.mode == 3) { // frame copy tinted 1 / .8 / 1.2
                const float tint[4] = {1.f, .8f, 1.2f, (1.f - u) * 1.6f};
                shield_draw(*p.mesh, model, tint, 3, bt, 1, 1, &frame_thin_, nullptr, additive_.Get(), no_cull_.Get());
            } else {
                const float tint[4] = {1, 1, 1, (1.f - u) * 1.6f};
                shield_draw(*p.mesh, model, tint, 17, bt, 1, 1, nullptr, nullptr, additive_.Get(), no_cull_.Get());
            }
        }
        bind_quad(context);
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        for (const auto& sh : b.shards) {
            const float dt = age - .15f, u = dt / sh.life;
            if (u < 0.f || u >= 1.f) continue;
            const float pos[3] = {b.position[0] + sh.local[0] + sh.velocity[0] * dt,
                                  b.position[1] + sh.local[1] + sh.velocity[1] * dt,
                                  b.position[2] + sh.local[2] + sh.velocity[2] * dt};
            const float tint[4] = {(1.221f + (.081f - 1.221f) * u) * .6f, (.672f + (.037f - .672f) * u) * .6f,
                                   (3.f + (.422f - 3.f) * u) * .6f, 1.f};
            sprite(pos, sh.size, tint, sh.rot);
        }
    }
}

void AgentWorldFx::draw_raze(ID3D11DeviceContext* context, const float* vp, const av::MapCamera& camera,
                             double seconds, std::int64_t tick, const av::sim::AbilityState& state)
{
    using av::sim::tick_seconds;
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);
    const float right_v[3] = {right.x, right.y, right.z};
    const float up_v[3] = {up.x, up.y, up.z};


    // Blast Pack body: raze-kit-display.mjs:16-22, scaled 2, spin while flying, +Y to normal when stuck.
    if (state.rzSat) {
        const auto& sat = *state.rzSat;
        float pos[3] = {float(sat.position.x), float(sat.position.y), float(sat.position.z)};
        XMMATRIX rotation;
        if (sat.stuck) {
            const XMVECTOR normal = XMVector3Normalize(XMVectorSet(float(sat.normal.x), float(sat.normal.y),
                                                                   float(sat.normal.z), 0));
            const XMVECTOR axis = XMVector3Cross(XMVectorSet(0, 1, 0, 0), normal);
            const float length = XMVectorGetX(XMVector3Length(axis));
            if (length < .001f) {
                rotation = XMVectorGetY(normal) < 0 ? XMMatrixRotationX(std::numbers::pi_v<float>)
                                                    : XMMatrixIdentity();
            } else {
                const float angle = std::acos(std::clamp(XMVectorGetY(normal), -1.f, 1.f));
                rotation = XMMatrixRotationAxis(XMVector3Normalize(axis), angle);
            }
        } else {
            rotation = XMMatrixRotationX(.2f) * XMMatrixRotationY(float(seconds) * 9.f)
                     * XMMatrixRotationZ(.4f);
        }
        const XMMATRIX model = XMMatrixScaling(2.f, 2.f, 2.f) * rotation
                             * XMMatrixTranslation(pos[0], pos[1], pos[2]);
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, model);
        bind_mesh(context);
        context->RSSetState(back_cull_.Get());
        const float tint[4] = {1, 1, 1, 1};
        mesh(context, vp, &m.m[0][0], satchel_.Get(), sizeof(float) * 8, satchel_index_.Get(),
             satchel_count_, tint, 7, float(seconds), 1.f, 1.f, &satchel_color_, nullptr, false, true);
        context->RSSetState(no_cull_.Get());
        // raze-vfx-v1: armed LED from the game's ledAlly system, following the pack (raze-kit-display.mjs:25).
        if (raze_vfx_) {
            const std::uint64_t key = sat.id | (1ull << 63);
            raze_vfx_->set_follow(key, {pos[0], pos[1], pos[2]});
            if (sat.armed && !satchel_armed_) raze_vfx_->led(key, double(tick) * tick_seconds, false);
        }
        satchel_armed_ = sat.armed;
    }

    // raze-vfx-v1: blasts, rocket trail and rocket blast are the game's own particle systems played by
    // RazeVfx (raze-kit-display.mjs:24-27). The player kit draws no cast ring.
    if (state.rzSatchelBoom && state.rzSatchelBoomTick >= 0
        && state.rzSatchelBoomTick != satchel_boom_tick_) {
        satchel_boom_tick_ = state.rzSatchelBoomTick;
        const auto& boom = *state.rzSatchelBoom;
        if (raze_vfx_)
            raze_vfx_->satchel_boom({float(boom.x), float(boom.y), float(boom.z)},
                                    double(satchel_boom_tick_) * tick_seconds, false, satchel_armed_);
    }
    if (!state.rzSatchelBoom) satchel_boom_tick_ = -1;
    if (!state.rzSat && !state.rzSatchelBoom) satchel_armed_ = false;

    if (state.rzRocket) {
        const auto& rocket = *state.rzRocket;
        if (raze_vfx_) {
            raze_vfx_->set_follow(rocket.id, {float(rocket.position.x), float(rocket.position.y),
                                              float(rocket.position.z)});
            if (rocket.id != rocket_id_) raze_vfx_->rocket(rocket.id, double(tick) * tick_seconds, false);
        }
        rocket_id_ = rocket.id;
    } else {
        rocket_id_ = 0;
    }
    if (state.rzRocketBoom && state.rzRocketBoomTick >= 0 && state.rzRocketBoomTick != rocket_boom_tick_) {
        rocket_boom_tick_ = state.rzRocketBoomTick;
        const auto& boom = *state.rzRocketBoom;
        if (raze_vfx_)
            raze_vfx_->rocket_boom({float(boom.x), float(boom.y), float(boom.z)},
                                   double(rocket_boom_tick_) * tick_seconds, false);
    }
    if (!state.rzRocketBoom) rocket_boom_tick_ = -1;
    (void)tick;
    (void)tick_seconds;
}

// raze-bot-fx-v1 (port: raze-intercept-display.mjs update): the COUNTER RAZE ULT bot's packs (mesh,
// armed LED), pack blasts, rocket trail and blast, and the launcher in her hand. All enemy-coloured;
// each effect starts once (the web's once(key)).
void AgentWorldFx::draw_cypher(ID3D11DeviceContext* context, const float* vp,
                               const av::MapCamera& camera, double seconds, std::int64_t tick,
                               const av::sim::AbilityState& state,
                               std::span<const av::sim::DrillBot> bots)
{
    using namespace DirectX;
    bind_mesh(context);
    const auto draw_sphere = [&](const av::sim::Vec3& p, float r, const float tint[4], bool additive, bool depth) {
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(r, r, r) * XMMatrixTranslation(float(p.x), float(p.y), float(p.z)));
        mesh(context, vp, &m.m[0][0], sphere_.Get(), sizeof(float) * 8, sphere_index_.Get(),
             sphere_count_, tint, 11, float(seconds), 1.f, 1.f, nullptr, nullptr, additive, depth);
    };
    const auto draw_beam = [&](const av::sim::Vec3& a, const av::sim::Vec3& b, float radius, const float tint[4], bool depth) {
        const XMVECTOR va = XMVectorSet(float(a.x), float(a.y), float(a.z), 0.f);
        const XMVECTOR vb = XMVectorSet(float(b.x), float(b.y), float(b.z), 0.f);
        const XMVECTOR diff = vb - va;
        const float len = XMVectorGetX(XMVector3Length(diff));
        if (len < 1e-4f) return;
        const XMVECTOR dir = diff / len;
        const XMVECTOR up = XMVectorSet(0.f, 1.f, 0.f, 0.f);
        XMVECTOR axis = XMVector3Cross(up, dir);
        const float axisLen = XMVectorGetX(XMVector3Length(axis));
        const float dot = std::clamp(XMVectorGetX(XMVector3Dot(up, dir)), -1.f, 1.f);
        XMMATRIX rot = XMMatrixIdentity();
        if (axisLen > 1e-5f) {
            rot = XMMatrixRotationAxis(axis / axisLen, std::acos(dot));
        } else if (dot < 0.f) {
            rot = XMMatrixRotationX(XM_PI);
        }
        const XMVECTOR mid = (va + vb) * 0.5f;
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(radius, len * 0.5f, radius) * rot * XMMatrixTranslationFromVector(mid));
        mesh(context, vp, &m.m[0][0], sphere_.Get(), sizeof(float) * 8, sphere_index_.Get(),
             sphere_count_, tint, 11, float(seconds), 1.f, 1.f, nullptr, nullptr, true, depth);
    };

    const auto orient_x_to = [&](const av::sim::Vec3& dirVec) -> XMMATRIX {
        const XMVECTOR n = XMVector3Normalize(XMVectorSet(float(dirVec.x), float(dirVec.y), float(dirVec.z), 0.f));
        const XMVECTOR xAxis = XMVectorSet(1.f, 0.f, 0.f, 0.f);
        const XMVECTOR axis = XMVector3Cross(xAxis, n);
        const float axisLen = XMVectorGetX(XMVector3Length(axis));
        const float d = std::clamp(XMVectorGetX(XMVector3Dot(xAxis, n)), -1.f, 1.f);
        if (axisLen > 1e-5f) return XMMatrixRotationAxis(axis / axisLen, std::acos(d));
        if (d < 0.f) return XMMatrixRotationY(XM_PI);
        return XMMatrixIdentity();
    };
    const auto draw_cypher_prop = [&](const ShieldMesh& sm, const av::sim::Vec3& pos,
                                      const av::sim::Vec3& normal, float scale,
                                      const float tint[4], bool textured, bool additive) {
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(scale, scale, scale) * orient_x_to(normal) *
            XMMatrixTranslation(float(pos.x), float(pos.y), float(pos.z)));
        const int drawMode = (textured && cypher_color_.ready) ? 7 : 11;
        const Texture* tex = (textured && cypher_color_.ready) ? &cypher_color_ : nullptr;
        mesh(context, vp, &m.m[0][0], sm.vertices.Get(), sizeof(float) * 8, sm.indices.Get(),
             sm.count, tint, drawMode, float(seconds), 1.f, 1.f, tex, nullptr, additive, true);
    };

    // 1. Placement previews (Trapwire C / Spycam E) — cyan when valid, red when invalid (Ability_Gumshoe_4_TripWire).
    if (state.cyEquipping == 1 && state.cyTrapPreviewAim) {
        const float previewTint[4]{
            state.cyTrapPreviewValid ? 0.15f : 0.90f,
            state.cyTrapPreviewValid ? 0.80f : 0.10f,
            state.cyTrapPreviewValid ? 1.00f : 0.08f,
            0.70f,
        };
        draw_sphere(state.cyTrapPreviewA, 0.065f, previewTint, true, true);
        if (state.cyTrapPreviewValid) {
            draw_sphere(state.cyTrapPreviewB, 0.065f, previewTint, true, true);
        }
        draw_beam(state.cyTrapPreviewA, state.cyTrapPreviewB, 0.018f, previewTint, true);
    }
    if (state.cyEquipping == 3 && state.cyCamPreviewAim) {
        const float camPreviewTint[4]{
            state.cyCamPreviewValid ? 0.18f : 0.90f,
            state.cyCamPreviewValid ? 0.85f : 0.10f,
            state.cyCamPreviewValid ? 1.00f : 0.08f,
            0.75f,
        };
        if (cypher_spycam_.count) {
            const av::sim::Vec3 wallPos = state.cyCamPreviewPos - state.cyCamPreviewNormal * 0.16;
            draw_cypher_prop(cypher_spycam_, wallPos, state.cyCamPreviewNormal, 1.4f, camPreviewTint, false, true);
        } else {
            draw_sphere(state.cyCamPreviewPos, 0.11f, camPreviewTint, true, true);
        }
    }

    // 2. Placed Trapwires.
    for (const auto& trap : state.cyTraps) {
        if (!trap.active) continue;
        const bool armed = tick >= trap.armedAtTick;
        const bool triggered = trap.triggeredAtTick >= 0;
        const float wireTint[4]{
            triggered ? 1.0f : armed ? 0.30f : 0.55f,
            triggered ? 0.25f : armed ? 0.82f : 0.65f,
            triggered ? 0.20f : armed ? 1.00f : 0.75f,
            triggered ? 0.95f : armed ? 0.75f : 0.45f,
        };
        const float whiteTint[4]{1.0f, 1.0f, 1.0f, 1.0f};
        const float nodeTint[4]{0.20f, 0.70f, 0.95f, 0.90f};
        if (cypher_trapwire_.count && cypher_color_.ready) {
            const av::sim::Vec3 ab = trap.b - trap.a;
            const av::sim::Vec3 ba = trap.a - trap.b;
            draw_cypher_prop(cypher_trapwire_, trap.a, ab, 1.8f, whiteTint, true, false);
            draw_cypher_prop(cypher_trapwire_, trap.b, ba, 1.8f, whiteTint, true, false);
        } else {
            draw_sphere(trap.a, 0.055f, nodeTint, false, true);
            draw_sphere(trap.b, 0.055f, nodeTint, false, true);
        }
        draw_beam(trap.a, trap.b, triggered ? 0.025f : 0.012f, wireTint, true);
    }

    // 3. Cyber Cages (landed disc & active 3.45m radius x 7.26m height hollow cylinder).
    for (const auto& cage : state.cyCages) {
        if (cypher_cage_disc_.count && cypher_color_.ready) {
            const float whiteTint[4]{1.0f, 1.0f, 1.0f, 1.0f};
            draw_cypher_prop(cypher_cage_disc_, {cage.position.x, cage.position.y + 0.015, cage.position.z},
                             {0.0, 1.0, 0.0}, 2.0f, whiteTint, true, false);
        } else if (!cage.activated) {
            const float discTint[4]{0.25f, 0.80f, 1.0f, 0.90f};
            XMFLOAT4X4 m{};
            XMStoreFloat4x4(&m, XMMatrixScaling(0.18f, 0.04f, 0.18f) *
                XMMatrixTranslation(float(cage.position.x), float(cage.position.y + 0.02), float(cage.position.z)));
            mesh(context, vp, &m.m[0][0], sphere_.Get(), sizeof(float) * 8, sphere_index_.Get(),
                 sphere_count_, discTint, 11, float(seconds), 1.f, 1.f, nullptr, nullptr, false, true);
        }
        if (cage.activated) {
            const double age = static_cast<double>(tick - cage.activateTick) * av::sim::tick_seconds;
            const double deploy = 0.35, sustain = 6.4, contract = 0.5;
            double hScale = 1.0;
            if (age < deploy) hScale = std::clamp(age / deploy, 0.05, 1.0);
            else if (age > deploy + sustain) hScale = std::clamp(1.0 - (age - deploy - sustain) / contract, 0.0, 1.0);
            if (hScale > 0.01) {
                // cypher-cage-vfx-v2: the gameplay radius (cageRadius 3.45 m), not a smaller look-alike.
                const float r = 3.35f; // Zone_Gumshoe_Q_Cage CapsuleRadius 335
                const float fullH = float(2.9 * hScale);
                // Ground perimeter glow ring (mode 5 peaks at r=0.85 of half-size).
                {
                    context->RSSetState(no_cull_.Get());
                    context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
                    context->OMSetDepthStencilState(depth_read_.Get(), 0);
                    bind_quad(context);
                    const float cpos[3]{float(cage.position.x), float(cage.position.y + 0.02), float(cage.position.z)};
                    const float right_v[3]{1.f, 0.f, 0.f};
                    const float up_v[3]{0.f, 0.f, 1.f};
                    const float ringTint[4]{0.45f, 0.92f, 1.0f, float(hScale) * 0.10f};
                    quad(context, vp, cpos, right_v, up_v, r * 2.f / 0.85f, ringTint, 5);
                    bind_mesh(context);
                }
                const float cageTint[4]{1.0f, 1.0f, 1.0f, float(hScale)};
                XMFLOAT4X4 m{};
                XMStoreFloat4x4(&m, XMMatrixScaling(r, fullH, r) *
                    XMMatrixTranslation(float(cage.position.x), float(cage.position.y), float(cage.position.z)));
                // Far half first, then the near half (the shader keeps one half per pass by facing), so
                // the near wall always lies over the far one whatever the triangle winding.
                context->RSSetState(no_cull_.Get());
                for (float half : {0.f, 1.f}) {
                    mesh(context, vp, &m.m[0][0], cypher_cage_wall_.vertices.Get(), sizeof(float) * 8,
                         cypher_cage_wall_.indices.Get(), cypher_cage_wall_.count, cageTint, 18,
                         float(seconds), fullH, r,
                         cypher_cage_noise_.ready ? &cypher_cage_noise_ : nullptr,
                         cypher_cage_scan_.ready ? &cypher_cage_scan_ : nullptr,
                         false, false, half, true, true);
                }
                context->RSSetState(no_cull_.Get());
            }
        }
    }

    // 4. Placed Spycam & Dart Tracer.
    if (state.cyCam.active && !state.cyCamPossessed) {
        if (cypher_spycam_.count && cypher_color_.ready) {
            const float whiteTint[4]{1.0f, 1.0f, 1.0f, 1.0f};
            const av::sim::Vec3 wallPos = state.cyCam.position - state.cyCam.normal * 0.16;
            draw_cypher_prop(cypher_spycam_, wallPos, state.cyCam.normal, 1.4f, whiteTint, true, false);
            const float eyeTint[4]{0.35f, 0.95f, 1.0f, 0.95f};
            draw_sphere(state.cyCam.position + state.cyCam.normal * 0.04, 0.025f, eyeTint, true, true);
        } else {
            const float camTint[4]{0.25f, 0.90f, 1.0f, 0.95f};
            draw_sphere(state.cyCam.position, 0.09f, camTint, false, true);
        }
    }
    if (state.cyDartShotTick >= 0 && tick - state.cyDartShotTick <= 25) {
        const float a = float(1.0 - double(tick - state.cyDartShotTick) / 25.0);
        const float dartTint[4]{1.0f, 0.85f, 0.25f, a};
        draw_beam(state.cyDartShotFrom, state.cyDartShotTo, 0.018f, dartTint, true);
    }

    // 5. Revealed bots: drawn by the agent renderer's x-ray pass (frame_loop.cpp cypher-reveal-xray-v1).
    (void)bots;
    (void)camera;
}

// hush-kit-v1: Hush's dice, bursts, Suspension and the Flow anchor, drawn with this file's own shapes (no
// game art). Sizes follow data/rulesets/upstream.json "hush": Displacement 5.75 m, Suspension 7 m for 4 s.
// Each part gives way to the game's own effect when its pack is installed.
void AgentWorldFx::draw_hush(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                             ID3D11DepthStencilView* depth, unsigned width, unsigned height, const float* vp,
                             const av::MapCamera& camera, double seconds, std::int64_t tick,
                             const av::sim::AbilityState& state)
{
    if (!hush_fx_) {
        static constexpr std::string_view names[]{
            "hush-flow-windup", "hush-flow-burst", "hush-flash-windup", "hush-flash-pop", "hush-pull-windup",
            "hush-pull-pop", "hush-die-q", "hush-die-e", "hush-die-q-held", "hush-die-e-held", "hush-die-q-sent",
            "hush-die-e-sent", "hush-orb", "hush-lift"};
        hush_fx_ = av::finisher::Library::of(device_.Get(), root_);
        hush_fx_->load(names);
    }
    using namespace DirectX;
    using Die = av::sim::AbilityState::HushDiePhase;
    using Flow = av::sim::AbilityState::HushFlowPhase;
    constexpr float pull_radius = 5.75f, lift_radius = 7.f, lift_seconds = 4.f;
    const auto age_of = [&](std::int64_t since) { return float(double(tick - since) * av::sim::tick_seconds); };
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    const XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0.f);
    const XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0.f, 1.f, 0.f, 0.f)));
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, XMVector3Cross(r, f));
    const float right_v[3]{right.x, right.y, right.z}, up_v[3]{up.x, up.y, up.z};
    const float flat_x[3]{1.f, 0.f, 0.f}, flat_z[3]{0.f, 0.f, 1.f};

    const auto glow = [&](const av::sim::Vec3& at, float size, const float tint[4], int mode, bool flat = false) {
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        bind_quad(context);
        const float center[3]{float(at.x), float(at.y), float(at.z)};
        quad(context, vp, center, flat ? flat_x : right_v, flat ? flat_z : up_v, size, tint, mode);
    };
    // How much of a streak is left this close to the eye: what trails behind a die that leaves the hand
    // would fill the screen. `half` is how far the light reaches along `along`.
    const av::sim::Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const auto clear_of_eye = [&](const av::sim::Vec3& at, const av::sim::Vec3& along, double half) {
        const double nearest = std::clamp(glm::dot(eye - at, along), -half, half);
        return float(std::clamp((glm::length(at + along * nearest - eye) - .35) / .5, 0., 1.));
    };
    // A soft ball drawn long and thin.
    const auto streak = [&](const av::sim::Vec3& at, const float along[3], const float across[3], float length,
                            float width, const float color[4]) {
        const float left = clear_of_eye(at, {along[0], along[1], along[2]}, length);
        if (left <= 0.f) return;
        const float tint[4]{color[0], color[1], color[2], color[3] * left};
        const float thin = width / length;
        const float w[3]{across[0] * thin, across[1] * thin, across[2] * thin};
        context->RSSetState(no_cull_.Get());
        context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_read_.Get(), 0);
        bind_quad(context);
        const float center[3]{float(at.x), float(at.y), float(at.z)};
        quad(context, vp, center, along, w, length, tint, 8);
    };
    const auto cube = [&](const av::sim::Vec3& at, float size, float spin, const float tint[4]) {
        bind_mesh(context);
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(size, size, size) * XMMatrixRotationRollPitchYaw(.6f + spin, spin * .7f, .5f + spin * .4f)
            * XMMatrixTranslation(float(at.x), float(at.y), float(at.z)));
        mesh(context, vp, &m.m[0][0], die_.Get(), sizeof(float) * 8, die_index_.Get(), 36,
             tint, 19, float(seconds), 1.f, 1.f, nullptr, nullptr, false, true);
    };
    const auto ball = [&](const av::sim::Vec3& at, float size, const float tint[4]) {
        bind_mesh(context);
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(size, size, size) * XMMatrixTranslation(float(at.x), float(at.y), float(at.z)));
        mesh(context, vp, &m.m[0][0], sphere_.Get(), sizeof(float) * 8, sphere_index_.Get(), sphere_count_,
             tint, 11, float(seconds), 1.f, 1.f, nullptr, nullptr, false, true);
    };

    const auto vec = [](const av::sim::Vec3& v) { return glm::vec3{float(v.x), float(v.y), float(v.z)}; };
    // The game's own effect, `since` the tick it began. False when it is not on this PC.
    const auto own = [&](std::string_view name, const av::sim::Vec3& at, const av::sim::Vec3& way, std::int64_t since,
                         const av::sim::Vec3& speed = {}) {
        const auto effect = hush_fx_->ready(name);
        if (!effect) return false;
        // `seconds` runs between the ticks; an effect must not step with them.
        const float age = float(seconds - double(since) * av::sim::tick_seconds);
        if (age >= 0.f) {
            effect->draw(context, target, depth, width, height, camera, av::finisher::placement(vec(at), vec(way)), age,
                         {.drift = vec(speed)});
            context->OMSetRenderTargets(1, &target, depth);
            context->RSSetState(no_cull_.Get());
        }
        return true;
    };
    const av::sim::Vec3 ahead{forward[0], 0, forward[2]};
    const auto level = [](av::sim::Vec3 way) { way.y = 0; return way; };

    // Flow: a light at the anchor while she charges, streaks past her while she flies, a ring where she lands.
    const av::sim::Vec3 anchor = state.huFlowAnchor;
    const float flow_age = age_of(state.huFlowSince);
    const av::sim::Vec3 toward = level(state.huFlowWay);
    const bool own_burst = state.huFlowDashAt >= 0 && own("hush-flow-burst", anchor, toward, state.huFlowDashAt);
    // 15 m away the game's own effect alone is hard to see, so our light stays around it, dimmer.
    if (state.huFlow == Flow::windup || (state.huFlow != Flow::none && !own_burst)) {
        const bool drawn = state.huFlow == Flow::windup && own("hush-flow-windup", anchor, ahead, state.huFlowSince);
        const float in = state.huFlow == Flow::windup ? std::clamp(flow_age / .7f, 0.f, 1.f) : 1.f, dim = drawn ? .6f : 1.f;
        const float ring[4]{1.f, .45f, .85f, dim * (.45f + .55f * in)}, core[4]{1.f, .40f, .85f, dim * (.55f + .45f * in)};
        glow(state.huFlowAnchor + av::sim::Vec3{0, -.9, 0}, 3.2f - 1.4f * in, ring, 5, true);
        glow(anchor, 1.f + 1.f * in, core, 8);
        streak(anchor + av::sim::Vec3{0, 1.2, 0}, up_v, right_v, 5.f, .22f + .2f * in, core);
    }
    if (state.huFlow == Flow::dash) {
        const av::sim::Vec3 dir = state.huFlowWay;
        // From the start of the push to a little past the anchor, whichever way her lift carries her.
        const double left = glm::length(anchor - state.huFlowFrom) - 22.5 * flow_age;
        {
            const av::sim::Vec3 side = glm::normalize(std::abs(dir.y) > .95 ? glm::cross(dir, av::sim::Vec3{1, 0, 0})
                                                                             : glm::cross(dir, av::sim::Vec3{0, 1, 0}));
            const av::sim::Vec3 over = glm::cross(side, dir);
            const float along[3]{float(dir.x), float(dir.y), float(dir.z)};
            const float in = std::clamp(flow_age / .08f, 0.f, 1.f);
            // Fixed in the world, .45 m apart along the path, so they rush past at her own speed.
            const int first = std::max(0, int((left - 9.) / .45)), last = int((left + 3.) / .45);
            for (int i = first; i <= last; ++i) {
                const double a = double(i) * 2.399963, out = 1.1 + .35 * double(i * 7 % 5);
                const av::sim::Vec3 off = side * (std::cos(a) * out) + over * (std::sin(a) * out);
                const av::sim::Vec3 at = anchor - dir * (double(i) * .45) + off;
                const av::sim::Vec3 across = glm::normalize(glm::cross(dir, off));
                const float wide[3]{float(across.x), float(across.y), float(across.z)};
                const float tint[4]{1.f, .45f + .1f * float(i % 4), .88f, .85f * in};
                streak(at, along, wide, 2.6f, .05f, tint);
            }
        }
    } else if (!own_burst && state.huFlow == Flow::none && state.huFlowSince > 0 && flow_age >= 0.f && flow_age < .4f) {
        const float u = flow_age / .4f;
        const float ring[4]{1.f, .5f, .88f, .9f * (1.f - u)};
        glow(state.huFlowAnchor + av::sim::Vec3{0, -.9, 0}, 1.2f + 4.f * u, ring, 5, true);
    }

    // The dice: Flashbulb is pale and hot, Displacement is violet.
    for (std::size_t i = 0; i < state.huDice.size(); ++i) {
        const auto& die = state.huDice[i];
        if (die.phase == Die::none) continue;
        const float age = age_of(die.since);
        static constexpr std::string_view names[2][4]{
            {"hush-die-q", "hush-die-q-held", "hush-die-q-sent", "hush-flash-windup"},
            {"hush-die-e", "hush-die-e-held", "hush-die-e-sent", "hush-pull-windup"}};
        const int stage = die.phase == Die::thrown ? 0 : die.phase == Die::held ? 1 : die.phase == Die::directed ? 2 : 3;
        const bool flies = stage == 0 || stage == 2;
        const bool drawn = own(names[i][stage], die.position, stage == 2 ? die.velocity : flies ? level(die.velocity) : ahead,
                               die.since, flies ? die.velocity : av::sim::Vec3{});
        const float shell[4]{i == 0 ? .95f : .42f, i == 0 ? .80f : .16f, i == 0 ? .92f : .62f, 1.f};
        const float shine[4]{i == 0 ? 1.f : .62f, i == 0 ? .72f : .28f, i == 0 ? .92f : 1.f, .55f};
        if (die.phase == Die::windup) {
            const float life = i == 0 ? .5f : .8f, u = std::clamp(age / life, 0.f, 1.f);
            const float hot[4]{shine[0], shine[1], shine[2], .5f + .5f * u};
            glow(die.position, .45f + 1.1f * u, hot, 8);
            if (i == 1) { // the reach of the pull, shown before it goes off
                const float reach[4]{.70f, .30f, 1.f, .25f + .45f * u};
                glow(die.position, 2.f * pull_radius / .85f, reach, 5);
            }
            if (!drawn) cube(die.position, .09f * (1.f - .4f * u), float(seconds) * 14.f, shell);
            continue;
        }
        // The line she would send it along: bright to the first wall, faint behind it, a ring on the wall.
        const av::sim::Vec3 path = die.guide - die.position;
        if (const double long_way = glm::length(path); die.phase == Die::thrown && long_way > .5) {
            const av::sim::Vec3 dir = path / long_way;
            const float along[3]{float(dir.x), float(dir.y), float(dir.z)};
            for (double at = 1; at < long_way; at += 1.2) {
                const av::sim::Vec3 spot = die.position + dir * at;
                const av::sim::Vec3 cross = glm::cross(dir, av::sim::Vec3{camera.eye[0], camera.eye[1], camera.eye[2]} - spot);
                const double wide = glm::length(cross);
                if (wide < 1e-3) continue;
                const float across[3]{float(cross.x / wide), float(cross.y / wide), float(cross.z / wide)};
                const float dim = die.guideWall >= 0 && at > die.guideWall ? .2f : .75f;
                const float tint[4]{shine[0], shine[1], shine[2], dim};
                streak(spot, along, across, .7f, .06f, tint);
            }
            if (die.guideWall >= 0) glow(die.position + dir * std::max(0., die.guideWall - .05), .5f, shine, 5);
        }
        // A die that just left the hand is still so close that its light would tint the whole view.
        const float halo_in = flies ? float(std::clamp((glm::length(die.position - eye) - 1.5) / 2., 0., 1.)) : 1.f;
        const float halo[4]{shine[0], shine[1], shine[2], shine[3] * halo_in};
        glow(die.position, die.phase == Die::held ? .55f : .60f, halo, 8);
        // The game's dice draw a ribbon behind them, which the effect packs cannot: a streak stands in for it.
        if (const double speed = glm::length(die.velocity); drawn && flies && speed > 1.) {
            const av::sim::Vec3 dir = die.velocity / speed, back = die.position - dir * .45;
            const av::sim::Vec3 cross = glm::cross(dir, av::sim::Vec3{camera.eye[0], camera.eye[1], camera.eye[2]} - back);
            if (const double wide = glm::length(cross); wide > 1e-3) {
                const float along[3]{float(dir.x), float(dir.y), float(dir.z)};
                const float across[3]{float(cross.x / wide), float(cross.y / wide), float(cross.z / wide)};
                streak(back, along, across, 1.1f, .10f, shine);
            }
        }
        if (!drawn) cube(die.position, die.phase == Die::held ? .06f : .08f, float(seconds) * (die.phase == Die::held ? 1.6f : 9.f), shell);
    }

    // Suspension on its way.
    if (state.huOrb && !own("hush-orb", state.huOrb->position, state.huOrb->velocity, state.huOrb->born,
                            state.huOrb->velocity)) {
        const float shine[4]{1.f, .38f, .82f, .75f}, core[4]{1.f, .86f, .97f, 1.f}, ring[4]{.85f, .35f, 1.f, .5f};
        const float beat = .5f + .5f * std::sin(float(seconds) * 18.f);
        glow(state.huOrb->position, 1.25f + .15f * beat, shine, 8);
        glow(state.huOrb->position, .85f + .2f * beat, ring, 5);
        ball(state.huOrb->position, .14f, core);
    }

    // Bursts: flash, pull, lift.
    if (const auto& flash = state.huBursts[0]; flash.tick >= 0) {
        own("hush-flash-pop", flash.position, {}, flash.tick); // small: the white light below is what one sees
        const float u = age_of(flash.tick) / .28f;
        if (u >= 0.f && u < 1.f) {
            const float white[4]{1.f, .94f, 1.f, 1.f - u}, ring[4]{1.f, .6f, .9f, .8f * (1.f - u)};
            glow(flash.position, 1.6f + 3.2f * u, white, 8);
            glow(flash.position, 1.f + 5.f * u, ring, 5);
        }
    }
    if (const auto& pull = state.huBursts[1]; pull.tick >= 0) {
        const float dim = own("hush-pull-pop", pull.position, {}, pull.tick) ? .6f : 1.f;
        const float u = age_of(pull.tick) / .5f;
        if (u >= 0.f && u < 1.f) {
            const float left = (1.f - u) * (1.f - u); // the ring falls into the middle with the bodies
            const float ring[4]{.72f, .32f, 1.f, .75f * dim * (1.f - .5f * u)}, core[4]{.60f, .25f, 1.f, .8f * dim * (1.f - u)};
            glow(pull.position, 2.f * pull_radius / .85f * std::max(.05f, left), ring, 5);
            glow(pull.position, .8f + 1.6f * u, core, 8);
        }
    }
    if (const auto& lift = state.huBursts[2]; lift.tick >= 0) {
        const bool drawn = own("hush-lift", lift.position, {}, lift.tick);
        const float age = age_of(lift.tick);
        if (age >= 0.f && age < lift_seconds) {
            const float in = std::clamp(age / .25f, 0.f, 1.f), out = std::clamp((lift_seconds - age) / .5f, 0.f, 1.f);
            const float grow = 1.f - (1.f - in) * (1.f - in), beat = .85f + .15f * std::sin(age * 5.f);
            const float shell[4]{.80f, .30f, .85f, .50f * out * beat}, haze[4]{.55f, .16f, .60f, .30f * out};
            const float spark[4]{1.f, .62f, .92f, .95f * out};
            glow(lift.position, 2.f * lift_radius / .85f * grow, shell, 5);
            if (!drawn) glow(lift.position, 2.f * lift_radius * grow, haze, 8);
            for (int i = 0; i < 28; ++i) { // motes rising through the zone, the same for every frame rate
                const float a = float(i) * 2.399963f, out_to = lift_radius * std::sqrt((float(i) + .5f) / 28.f) * grow;
                const float rise = std::fmod(age * .9f + float(i) * .37f, 3.f);
                const av::sim::Vec3 at = lift.position + av::sim::Vec3{std::cos(a) * out_to, rise - 1.5f, std::sin(a) * out_to};
                glow(at, .20f + .08f * float(i % 3), spark, 8);
            }
        }
    }
    bind_mesh(context);
}

void AgentWorldFx::draw_raze_bot(ID3D11DeviceContext* context, const float* vp, double seconds,
                                 std::int64_t tick, const RazeBotFx& bot)
{
    constexpr double tick_seconds = av::sim::tick_seconds;
    const double now = double(tick) * tick_seconds;
    if (tick < bot_fx_tick_) bot_fx_done_.clear();
    bot_fx_tick_ = tick;
    const auto once = [&](std::uint64_t key) { return bot_fx_done_.insert(key).second; };
    const std::uint64_t attempt = std::uint64_t(std::max(0, bot.fx.attempt)) << 40;
    const auto& fx = bot.fx;
    // raze-bot-anim-v2 (display: vfx.cast at the launcher's barrel when it shows, else at the rocket).
    std::optional<RazeVfx::Vec> cast_at;
    RazeVfx::Vec cast_dir{};

    // Packs: the satchel mesh flying / stuck (scale 1, spinning like the web), LED once armed.
    for (const auto& pack : fx.satchels) {
        const float pos[3] = {float(pack.position.x), float(pack.position.y), float(pack.position.z)};
        if (satchel_ && satchel_count_) {
            const auto model = XMMatrixRotationX(.2f) * XMMatrixRotationY(float(seconds) * 2.f)
                             * XMMatrixRotationZ(.4f) * XMMatrixTranslation(pos[0], pos[1], pos[2]);
            XMFLOAT4X4 m{};
            XMStoreFloat4x4(&m, model);
            bind_mesh(context);
            context->RSSetState(back_cull_.Get());
            const float tint[4] = {1, 1, 1, 1};
            mesh(context, vp, &m.m[0][0], satchel_.Get(), sizeof(float) * 8, satchel_index_.Get(),
                 satchel_count_, tint, 7, float(seconds), 1.f, 1.f, &satchel_color_, nullptr, false, true);
            context->RSSetState(no_cull_.Get());
        }
        if (raze_vfx_) {
            const std::uint64_t key = (3ull << 62) | attempt | pack.index;
            raze_vfx_->set_follow(key, {pos[0], pos[1], pos[2]});
            if (pack.armed && once(key)) raze_vfx_->led(key, now, true);
        }
    }
    if (raze_vfx_) {
        for (const auto& boom : fx.satchelBooms) {
            if (tick - boom.tick >= 40 || !once((1ull << 61) | std::uint64_t(boom.tick))) continue;
            raze_vfx_->satchel_boom({float(boom.position.x), float(boom.position.y), float(boom.position.z)},
                                    double(boom.tick) * tick_seconds, true, boom.armed);
            // raze-bot-anim-v2 (display: vfx.boost at her root + .4 when her model is alive).
            if (bot.body)
                raze_vfx_->boost({float(bot.body->x), float(bot.body->y) + .4f, float(bot.body->z)},
                                 double(boom.tick) * tick_seconds, true);
        }
        if (fx.rocket) {
            const std::uint64_t key = (1ull << 60) | std::uint64_t(fx.rocket->born);
            raze_vfx_->set_follow(key, {float(fx.rocket->position.x), float(fx.rocket->position.y),
                                        float(fx.rocket->position.z)});
            if (once(key)) {
                raze_vfx_->rocket(key, now, true);
                cast_dir = {float(fx.rocket->direction.x), float(fx.rocket->direction.y), float(fx.rocket->direction.z)};
                cast_at = {float(fx.rocket->position.x), float(fx.rocket->position.y), float(fx.rocket->position.z)};
            }
        }
        if (fx.rocketBoom && tick - fx.rocketBoom->tick < 60 &&
            once((1ull << 59) | std::uint64_t(fx.rocketBoom->tick))) {
            const auto& b = fx.rocketBoom->position;
            raze_vfx_->rocket_boom({float(b.x), float(b.y), float(b.z)},
                                   double(fx.rocketBoom->tick) * tick_seconds, true);
        }
    }

    // Launcher: at R_WeaponPoint, barrel along the weapon point's Z, top along -Y (mirrored skeleton).
    if (!bot.launcher || !bot.hand || launcher_.parts.empty()) {
        if (cast_at && raze_vfx_) raze_vfx_->cast(*cast_at, cast_dir, now, true);
        return;
    }
    const glm::mat4 hand = glm::make_mat4(&bot.hand->m[0][0]);
    glm::vec3 bx = glm::normalize(glm::vec3(hand[2]));
    glm::vec3 by = glm::normalize(-glm::vec3(hand[1]));
    const glm::vec3 bz = glm::normalize(glm::cross(bx, by));
    by = glm::cross(bz, bx);
    glm::mat4 root(1.f);
    root[0] = glm::vec4(bx, 0);
    root[1] = glm::vec4(by, 0);
    root[2] = glm::vec4(bz, 0);
    root[3] = hand[3];
    auto local = launcher_.rest;
    const char* name = bot.gun_clip == 2 ? "fire" : bot.gun_clip == 1 ? "equip" : "idle";
    if (const auto it = launcher_.clips.find(name); it != launcher_.clips.end() && it->second.frames) {
        const auto& c = it->second;
        const std::size_t n = launcher_.moving.size();
        const double x = std::min(double(c.frames - 1), std::max(0.0, bot.gun_time / c.duration * c.frames));
        const std::size_t a = std::size_t(x), b = std::min<std::size_t>(c.frames - 1, a + 1);
        const float u = float(x - double(a));
        for (std::size_t i = 0; i < n; ++i) {
            const int bone = launcher_.moving[i];
            if (bone < 0 || bone >= int(local.size())) continue;
            const float* A = &c.data[(a * n + i) * 7];
            const float* B = &c.data[(b * n + i) * 7];
            const glm::quat qa(A[6], A[3], A[4], A[5]), qb(B[6], B[3], B[4], B[5]);
            const glm::quat q = glm::slerp(qa, qb, u);
            local[bone] = {A[0] + (B[0] - A[0]) * u, A[1] + (B[1] - A[1]) * u, A[2] + (B[2] - A[2]) * u,
                           q.x, q.y, q.z, q.w};
        }
    }
    std::vector<glm::mat4> world(local.size());
    for (std::size_t i = 0; i < local.size(); ++i) {
        const auto& r = local[i];
        const glm::mat4 m = glm::translate(glm::mat4(1.f), {r[0], r[1], r[2]})
                          * glm::mat4_cast(glm::quat(r[6], r[3], r[4], r[5]));
        const int parent = launcher_.parent[i];
        world[i] = (parent >= 0 && parent < int(i) ? world[parent] : root) * m;
    }
    if (cast_at && raze_vfx_) {
        if (launcher_.barrel >= 0 && launcher_.barrel < int(world.size())) {
            const glm::vec3 tip(world[launcher_.barrel][3]);
            cast_at = RazeVfx::Vec{tip.x, tip.y, tip.z};
        }
        raze_vfx_->cast(*cast_at, cast_dir, now, true);
    }
    bind_mesh(context);
    context->RSSetState(no_cull_.Get());
    const float tint[4] = {1, 1, 1, 1};
    for (const auto& part : launcher_.parts) {
        const auto& texture = part.display ? launcher_display_ : launcher_color_;
        mesh(context, vp, glm::value_ptr(world[part.bone]), part.vertices.Get(), sizeof(float) * 8,
             part.indices.Get(), part.count, tint, 7, float(seconds), 1.f, 1.f,
             texture.ready ? &texture : &satchel_color_, nullptr, false, true);
    }
}

void AgentWorldFx::draw_cypher_cages(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                     ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                                     const av::MapCamera& camera, double seconds,
                                     std::span<const CypherCageProp> cages)
{
    if (cages.empty() || !width || !height || !cypher_cage_wall_.count) {
        return;
    }
    const auto matrix = view_projection(camera, width, height);
    const float* vp = &matrix.m[0][0];
    context->OMSetRenderTargets(1, &target, depth);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(no_cull_.Get());
    bind_mesh(context);
    for (const auto& cage : cages) {
        const double age = seconds - cage.at;
        if (age < 0.0) {
            continue;
        }
        const double deploy = 0.35, sustain = cage.life > 0.0 ? cage.life : 6.4, contract = 0.5;
        if (age >= deploy + sustain + contract) {
            continue;
        }
        double hScale = 1.0;
        if (age < deploy) {
            hScale = std::clamp(age / deploy, 0.05, 1.0);
        } else if (age > deploy + sustain) {
            hScale = std::clamp(1.0 - (age - deploy - sustain) / contract, 0.0, 1.0);
        }
        if (hScale <= 0.01) {
            continue;
        }
        if (cypher_cage_disc_.count && cypher_color_.ready) {
            const float whiteTint[4]{1.0f, 1.0f, 1.0f, 1.0f};
            XMFLOAT4X4 dm{};
            XMStoreFloat4x4(&dm, XMMatrixScaling(2.0f, 2.0f, 2.0f) * XMMatrixRotationZ(XM_PIDIV2) *
                XMMatrixTranslation(float(cage.position.x), float(cage.position.y + 0.015), float(cage.position.z)));
            mesh(context, vp, &dm.m[0][0], cypher_cage_disc_.vertices.Get(), sizeof(float) * 8,
                 cypher_cage_disc_.indices.Get(), cypher_cage_disc_.count, whiteTint, 7, float(seconds),
                 1.f, 1.f, &cypher_color_, nullptr, false, true);
        }
        const float r = 3.35f;
        const float fullH = float(2.9 * hScale);
        {
            context->RSSetState(no_cull_.Get());
            context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(depth_read_.Get(), 0);
            bind_quad(context);
            const float cpos[3]{float(cage.position.x), float(cage.position.y + 0.02), float(cage.position.z)};
            const float right_v[3]{1.f, 0.f, 0.f};
            const float up_v[3]{0.f, 0.f, 1.f};
            const float ringTint[4]{0.45f, 0.92f, 1.0f, float(hScale) * 0.10f};
            quad(context, vp, cpos, right_v, up_v, r * 2.f / 0.85f, ringTint, 5);
            bind_mesh(context);
        }
        const float cageTint[4]{1.0f, 1.0f, 1.0f, float(hScale)};
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, XMMatrixScaling(r, fullH, r) *
            XMMatrixTranslation(float(cage.position.x), float(cage.position.y), float(cage.position.z)));
        context->RSSetState(no_cull_.Get());
        for (float half : {0.f, 1.f}) {
            mesh(context, vp, &m.m[0][0], cypher_cage_wall_.vertices.Get(), sizeof(float) * 8,
                 cypher_cage_wall_.indices.Get(), cypher_cage_wall_.count, cageTint, 18,
                 float(seconds), fullH, r,
                 cypher_cage_noise_.ready ? &cypher_cage_noise_ : nullptr,
                 cypher_cage_scan_.ready ? &cypher_cage_scan_ : nullptr,
                 false, false, half, true, true);
        }
    }
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
}

} // namespace aimval
