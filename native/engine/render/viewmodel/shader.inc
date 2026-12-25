R"HLSL(
struct ViewmodelLocalLight {
    float4 positionRadius;
    float4 color;
    float4 directionOuter;
    float4 inner;
};

cbuffer Bones : register(b10) {
    float4x4 bones[256];
};

cbuffer Model : register(b0) {
    float4x4 projection;
    float4 tint;
    float4 material;
    float4 emissive;
    float4 glowMask;  // x: 0 = glow.rgb, 1 = AEM green, 2 = albedo alpha, 3 = alphaMap; y: 1 = gaia blue bark, 2 = crystal; z: displayBrightness; w: albedoFloor
    float4 kuronami;  // x: 1 std-steel, 2 blk-steel, 3 std-water, 4 blk-water, 5 shf-w-steel, 6 shf-w-water, 7 shf-b-water, 8 packed, 9 legion-edge
    float4 viewTime;  // x: seconds, for the water seam scroll
    float4 surface;
    float4 iridescence;  // mode 1: diffuse offset, contrast, intensity; mode 2: minU, maxU, sheen
    float4 lightingFlags;  // x = valorant_lighting, y = local_count
    float4 sunDirection;
    float4 sunColor;
    float4 skyLight;
    float4 skyUp;
    row_major float4x4 viewToWorld;
    ViewmodelLocalLight locals[4];
    float4 armTint;
    float4 armMaskInfo; // x = channel (0..3), y = mask strength (0 = off)
    float4 champsLogo;     // x = scale, y = ratio, z = offsetU, w = offsetV
    float4 champsParams;   // x = logoMetallic, y = logoRough, z = logoEnabled, w = isChampionsSource
    float4 champsEmitCol;  // rgb = Emissive Color, w = Emissive Intensity
    float4 champsLogoEmit; // rgb = Logo Emissive Color, w = Logo Emissive Intensity
    float4 champsGlowCol;  // rgb = Glow Color, w = mvpLogoIntensity
    float4 champsRef;      // x = goldMinRoughness, y = goldFill, z = mvpGoldFill, w = untoned
    float4 champsState;    // x = inspect, y = mvp, z = 0, w = beat
    float4 midasMode;      // x = 0 off, 1 bodyTrim, 2 decalTrim, 3 red, 4 shimmer; y = mainPower, z = noiseStrength, w = fade
    float4 midasParams;    // xy = speed, zw = tile
    float4 midasNoiseP;    // xy = noiseSpeed, zw = noiseTile
    float4 midasScroll;    // x = scroll, y = time, z = sigilEnvEnabled, w = sigilEnvRot
    float4 reconCamo;      // x = mode (0 off, 1 darkUpper, 2 housing, 3 goldFinish), y = lowerCm, z = upperCm, w = 0
    float4 reconOffset;    // xyz = offset, w = 0
    float4 skinState;
    float4 skinAction;
    float4 skinTimes; // equip, reload, fire, ADS
    float4 skinEvent; // elimination count, controller pulse, age, event weight
    float4 skinShots; // per-slot seconds since fire, cycling xyzw, -1 when unused
    float4 liveMode;  // x: 0 off, 1 facing glow, 2 moving liquid, 3 glass, 4 logo glass; y = power / steps / rim / kill flash, z = gain, w = seconds
    float4 liveA;     // facing: rgb seen from the side; liquid: xy tiling, zw speed
    float4 liveB;     // facing: rgb seen head on
    float4 emitPan;   // xy glow mask UV offset of "emissivePan" (wrapped), w = 1 when it pans plus .4 x reveal rest, z = 1 + reveal, 0 = all
    float4 fresnelColor;  // rgb = colour x intensity of the facing glow ("fresnelGlow")
    float4 fresnelParams; // x = exponent, y = 1 when on, z = 1 with a fresnelRamp picture (t5)
    float4 gunProbe;  // rgb = ambient light at the gun, w = its brightness ("gunLight")
    float4 gunLevels; // light gain at a dark / bright place, reflection gain at a dark / bright place
    float4 gunLight;  // x = 1 when on, y = dark place, z = bright place, w = saturation of light and reflection
    float4 gunCube;   // x = brightness of the reflection cube, y = its mip count, w = strength of the skin's own light (0: 1)
    float4 gunKind;   // "gunSurface": x = kind (0 off), y = driven value (lava)
    float4 gunData[8]; // its numbers, see gun_surface; a "logo" live surface keeps its own here, see logo_glass
    float4 sweepAlong; // a look on its way in: dot(xyz, rest position) + w runs 0 to 1 along the model
    float4 sweepNow;   // x = 0 off, 1 along the model, 2 even fade; y = how far, 0 to 1
#define FOLDER_SHOT_CLOCKS 1
};
Texture2D colorMap : register(t0);
Texture2D normalMap : register(t1);
Texture2D ormMap : register(t2);
Texture2D glowMap : register(t3);
Texture2D iridescenceMask : register(t4);
Texture2D iridescenceGradient : register(t5);
Texture2D armMask : register(t7);
Texture2D sigilEnv : register(t8);
TextureCube ambientCube : register(t9);
Texture2D surfaceMask : register(t10);
Texture2D surfaceInner : register(t11);
Texture2D surfaceGradient : register(t12);
Texture2D surfaceReflection : register(t13);
Texture2D surfaceFlow : register(t14);
SamplerState materialSampler : register(s0);
SamplerState clampedSampler : register(s1);

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
    float4 tangent : TANGENT;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 p : TEXCOORD0;
    float3 n : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 t : TEXCOORD3;
    float3 localPos : TEXCOORD4;
    float3 localNrm : TEXCOORD5;
    float3 localEye : TEXCOORD6; // towards the camera, in the space of localPos (length means nothing)
};
// "gunSurface" growth: how far a point still has to grow, 1 = not there yet. order: the sooner the higher
float still_to_grow(float order) {
    float edge = gunData[0].x;
    return saturate(edge * (1 - order) - (edge - (edge + 1) * (1 - saturate(gunKind.y))));
}
static const float MN_AURA_SIZE = 0.82;  // midnight smoke size
Pixel vs_main(Vertex v, uint vid : SV_VertexID) {
    float4x4 skin = bones[v.joints.x] * v.weights.x + bones[v.joints.y] * v.weights.y
        + bones[v.joints.z] * v.weights.z + bones[v.joints.w] * v.weights.w;
    Pixel o;
    float3 pos = v.p;
    // midnight-aura-v1: camera facing smoke quad, drawn with Draw(6, 0)
    if (skinState.x < -1.5) {
        static const float2 corner[6] = { float2(-1, 0), float2(1, 0), float2(-1, 1), float2(-1, 1), float2(1, 0), float2(1, 1) };
        float2 c = corner[vid % 6];
        float2 q = float2(c.x * 4.0, lerp(-4.0, 5.8, c.y)) * MN_AURA_SIZE;
        float scale = length(mul((float3x3)bones[1], float3(1.0, 0.0, 0.0)));
        float3 centre = mul(bones[1], float4(skinShots.xyz, 1.0)).xyz;
        float3 view = centre + float3(q, 0.0) * scale;
        view *= 1.0 + 1.2 * scale / max(length(centre), 1e-4); // sit just behind the charm
        Pixel a = (Pixel)0;
        a.p = view;
        a.clip = mul(projection, float4(view, 1.0));
        a.localPos = float3(q, 0.0);
        return a;
    }
    // midnight-shader-v2
    if (skinState.x < -0.5) {
        float mnPid = skinState.y;
        float mnF = skinState.z;
        bool mnIsShard = (mnPid > 4.5 && mnPid < 5.5);
        bool mnIsHeart = (mnPid > 0.5 && !mnIsShard);
        bool mnShattered = (mnF >= 147.0 && mnF < 205.0);
        if ((mnIsShard && !mnShattered) || ((mnPid > 2.5 && mnPid < 4.5 || mnPid > 6.5) && mnShattered)) {
            o.clip = float4(0.0, 0.0, -2.0, 1.0);
            o.p = float3(0.0, 0.0, 0.0);
            o.n = float3(0.0, 0.0, 1.0);
            o.uv = float2(0.0, 0.0);
            o.t = float4(1.0, 0.0, 0.0, 1.0);
            o.localPos = v.p;
            o.localNrm = v.n;
            return o;
        }
        if (mnIsHeart && mnF > 132.0 && mnF < 147.0) {
            float vib = smoothstep(132.0, 146.5, mnF) * 0.032;
            pos += float3(sin(skinState.w * 73.0 + v.p.z * 9.0), cos(skinState.w * 61.0 + v.p.x * 7.0), sin(skinState.w * 89.0)) * vib;
        }
        if (mnIsShard && mnShattered) {
            float u = saturate(skinEvent.z);
            float3 dir = v.tangent.xyz;
            float seed = v.tangent.w;
            float dlen = dot(dir, dir);
            dir = dlen > 1e-6 ? dir * rsqrt(dlen) : float3(0.0, -1.0, 0.0);
            float speed = 2.6 + seed * 3.8;
            float3 sway = float3(sin(u * 9.0 + seed * 31.0), cos(u * 7.0 + seed * 19.0), sin(u * 11.0 + seed * 43.0)) * (0.28 * u);
            pos += dir * (u * speed + u * u * 1.1) + sway;
            pos.z -= u * u * (1.8 + seed * 1.2);
            float fadeScale = 1.0 - smoothstep(0.68, 1.0, u) * 0.85;
            float3 hc = skinShots.xyz;
            pos = hc + (pos - hc) * (0.85 + 0.15 * fadeScale);
        }
    }
    // @folder_vertex
    // A growing mesh keeps the way it is pulled in and its order where others have a tangent.
    bool grows = gunKind.x > 8.5 && gunKind.x < 9.5;
    if (grows) pos += v.tangent.xyz * still_to_grow(v.tangent.w);
    if (armMaskInfo.w > .5) {
        float4 baseView = mul(skin, float4(pos, 1));
        float dist = length(baseView.xyz) * 100.0;
        float w = lerp(armTint.x, armTint.y, saturate(dist / max(armTint.z, 1e-4)));
        pos += normalize(v.n) * w;
    }
    o.p = mul(skin, float4(pos, 1)).xyz;
    o.clip = mul(projection, float4(o.p, 1));
    o.n = mul((float3x3)skin, v.n);
    // a mirrored pose (left hand) turns the third axis around
    o.t = float4(mul((float3x3)skin, v.tangent.xyz), v.tangent.w * (determinant((float3x3)skin) < 0 ? -1 : 1));
    if (grows) o.t = float4(0, 0, 0, v.tangent.w);
    o.uv = v.uv;
    o.localPos = v.p;
    // The liquid core and the jelly read a second uv set, which their mesh keeps in the tangent's place.
    bool secondUv = gunKind.x > 9.5 && gunKind.x < 10.5 || gunKind.x > 4.5 && gunKind.x < 5.5;
    if (secondUv) o.t = 0;
    o.localNrm = secondUv ? float3(v.tangent.xy, 0) : v.n;
    // a studio still has no perspective: every ray runs straight at the picture
    o.localEye = mul(projection._44 > .5 ? float3(0, 0, 1) : -o.p, (float3x3)skin);
    return o;
}

// Share of a look that is on its way in. The numbers of the edge are the game's own (Midas body material).
float sweep_amount(float3 rest) {
    if (sweepNow.x > 1.5) return sweepNow.y;
    float u = saturate(dot(sweepAlong.xyz, rest) + sweepAlong.w);
    return smoothstep(0, 1, saturate((u + 1.5 * sweepNow.y - 1.3) / .2));
}

float3 srgb(float3 color) {
    return lerp(12.92 * color, 1.055 * pow(max(color, 0), 1.0 / 2.4) - .055,
                step(.0031308, color));
}

float3 bend_normal(Pixel i, float3 m) {
    float3 n = normalize(i.n);
    m.xy *= material.xy;
    if (dot(i.t.xyz, i.t.xyz) > 1e-10) {
        float3 t = normalize(i.t.xyz);
        n = normalize(t * m.x + cross(n, t) * i.t.w * m.y + n * m.z);
    } else {
        float3 px = ddx(i.p);
        float3 py = ddy(i.p);
        float2 ux = ddx(i.uv);
        float2 uy = ddy(i.uv);
        // ddy runs down the screen, so both come out turned around: t is turned back, b stays against +v like a mesh's own.
        float3 t = -(cross(py, n) * ux.x + cross(n, px) * uy.x);
        float3 b = cross(py, n) * ux.y + cross(n, px) * uy.y;
        float length2 = max(dot(t, t), dot(b, b));
        if (length2 > 1e-20)
            n = normalize((t * m.x + b * m.y) * rsqrt(length2) + n * m.z);
    }
    return n;
}
float3 sample_normal(Pixel i) {
    return bend_normal(i, normalMap.Sample(materialSampler, i.uv).xyz * 2 - 1);
}

float3 blend_iridescence_grad(float3 n, float3 view_pos) {
    // PreludeToChaos_Vandal.blend AK_DemonStone_v1_MI: LayerWeight Facing mapped onto [minU, maxU].
    float facing = 1 - saturate(dot(n, -normalize(view_pos)));
    float u = lerp(iridescence.x, iridescence.y, facing);
    return iridescenceGradient.Sample(clampedSampler, float2(u, .5)).rgb;
}

float3 aces(float3 color) {
    color = mul(float3x3(.59719, .35458, .04823, .07600, .90834, .01566,
                        .02840, .13383, .83777), color / .6);
    float3 a = color * (color + .0245786) - .000090537;
    float3 b = color * (color * .983729 + .4329510) + .238081;
    return saturate(mul(float3x3(1.60475, -.53108, -.07367, -.10208, 1.10813, -.00605,
                                 -.00327, -.07276, 1.07602), a / b));
}

)HLSL"
#include "../film_shader.inc"
R"HLSL(
float3 env_brdf_approx(float3 f0, float roughness, float ndv) {
    float4 r = roughness * float4(-1, -.0275, -.572, .022) +
               float4(1, .0425, 1.04, -.04);
    float a004 = min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y;
    float2 ab = float2(-1.04, 1.04) * a004 + r.zw;
    return max(0, f0 * ab.x + ab.y);
}

float3 ggx_light(float3 normal, float3 view, float3 direction, float ndv,
                 float roughness, float3 f0, float3 diffuseColor) {
    static const float pi = 3.14159265;
    float ndl = saturate(dot(normal, direction));
    float3 halfAngle = view + direction;
    halfAngle *= rsqrt(max(dot(halfAngle, halfAngle), 1e-8));
    float ndh = saturate(dot(normal, halfAngle));
    float vdh = saturate(dot(view, halfAngle));
    float alpha = roughness * roughness;
    float a2 = alpha * alpha;
    float d = (ndh * a2 - ndh) * ndh + 1;
    float distribution = a2 / (pi * d * d);
    float k = (roughness + 1) * (roughness + 1) / 8;
    float visibility = .25 / (lerp(k, 1, ndv) * lerp(k, 1, ndl));
    float3 fresnel = lerp(f0, 1, pow(1 - vdh, 5));
    return ndl * (diffuseColor * (1 - fresnel) / pi + distribution * visibility * fresnel);
}

float sample_arm_mask(float2 uv) {
    if (armMaskInfo.y <= 0) {
        return 0;
    }
    float4 m = armMask.Sample(materialSampler, uv);
    int ch = (int)armMaskInfo.x;
    float value = ch == 1 ? m.g : (ch == 2 ? m.b : (ch == 3 ? m.a : m.r));
    return saturate(value * armMaskInfo.y);
)HLSL" R"HLSL(}

// Animated VALORANT glow surfaces, liquids and glass of imported skins (manifest "liveSurface").
float3 live_surface(float2 uv, float3 n, float3 v, inout float4 color) {
    float facing = saturate(abs(dot(n, v)));
    if (liveMode.x < 1.5) {
        return lerp(liveA.rgb, liveB.rgb, pow(facing, liveMode.y)) * liveMode.z;
    }
    if (liveMode.x < 2.5) {
        // Two layers of the same noise drift against each other and pick the color from the ramp.
        float2 p = uv * liveA.xy;
        float a = iridescenceMask.Sample(materialSampler, p + liveA.zw * liveMode.w).r;
        float b = iridescenceMask.Sample(materialSampler, p * .73 + .37 - liveA.zw * liveMode.w * .6).r;
        // Dark and calm where it is seen head on, bright along the edges.
        float edge = pow(1 - facing, 2);
        float t = saturate((a * .2 + b * .15) * lerp(.5, 1.2, a) + edge * .8);
        if (liveMode.y > 1.5) {
            float s = t * liveMode.y;
            t = (floor(s) + smoothstep(.2, .8, frac(s))) / liveMode.y;
        }
        float3 ramp = iridescenceGradient.Sample(clampedSampler, float2(lerp(.02, .98, t), .5)).rgb;
        color.rgb = ramp * .15;
        return ramp * liveMode.z * lerp(.2, 1.3, t);
    }
    float rim = pow(1 - facing, 3);
    color.a = saturate(color.a + rim * liveMode.y);
    if (liveB.w > .5) {
        // glass with its own environment picture: lat-long lookup of the reflected view direction
        float3 r = reflect(-v, n);
        float2 e = float2(atan2(r.x, r.z) * .15915494 + .5, acos(clamp(r.y, -1, 1)) * .31830989);
        color.rgb = iridescenceGradient.Sample(materialSampler, e).rgb * liveB.rgb;
    }
    return color.rgb * (rim * liveMode.z);
}

)HLSL" R"HLSL(// "logo": dark glass with a picture inside it, on planes fixed to the model. Where the view ray meets a plane says
// which spot of the picture is seen, so the picture lies deep in the glass and moves against it.
// gunData: 0 middle of the logo, strength; 1 step to the next plane, strength at a kill; 2 across, 3 down (each over
// the size) + middle of the gradient (model uv); 4 plane normal, 1 / radius; 5 inner colour, hardness; 6 outer
// colour, strength of the outlines; 7 tint of the reflection, 1 = the same again on the other side. liveA / liveB: near / far colour of the outlines.
// Picture: r = the logo, g = its outline on three planes behind it. With liveA.w >= 0 also the shards on the glass itself:
// b = the shards, a = when each lights up (the brightest first), liveA.w = the light of those that are still off. A "reveal"
// rule says how many are lit: emitPan.z - 1, 0 to 1.
// Without shards a is when a part of the logo shows (the gun's star, a quarter with every kill); the rule then holds a
// third of the game's "Kill Counter". Without a rule, or with a = 1 all over, the whole logo shows.
float2 logo_uv(Pixel i, float step) {
    float3 middle = gunData[0].xyz + gunData[1].xyz * step;
    float3 toEye = normalize(i.localEye);
    float facing = dot(toEye, gunData[4].xyz), side = 1;
    if (facing < 0 && gunData[7].w > .5) {
        // a knife blade: the plane mirrored to the other side of the model, readable from there
        middle -= 2 * dot(middle, gunData[4].xyz) * gunData[4].xyz;
        side = -1;
    }
    if (facing * side < 1e-3) return 0; // seen from behind: the empty edge of the picture
    float3 p = i.localPos + toEye * (dot(middle - i.localPos, gunData[4].xyz) / facing) - middle;
    return saturate(float2(dot(p, gunData[2].xyz) * side, dot(p, gunData[3].xyz)) + .5);
}

float2 logo_picture(float2 uv) {
    float4 s = iridescenceMask.SampleLevel(clampedSampler, uv, 0);
    if (liveA.w >= 0) return s.rg;
    float kills = emitPan.z < .5 ? 3 : (emitPan.z - 1) * 3;
    return s.rg * smoothstep(0, 1, saturate((s.a + .25 * kills - .85) / .15));
}

float3 logo_glass(Pixel i, float3 n, float3 v, inout float4 color) {
    float3 ground = color.rgb;
    color.rgb = 0; // nothing of it is lit by the map
    float inside = max(0, 1 - distance(i.uv, float2(gunData[2].w, gunData[3].w)) * gunData[4].w) * gunData[5].w;
    float gradient = 1 - exp(-inside * inside);
    float outline = .5 * logo_picture(logo_uv(i, 1)).g
        + .3 * logo_picture(logo_uv(i, 2)).g
        + .05 * logo_picture(logo_uv(i, 3)).g;
    float3 light = lerp(ground, lerp(liveB.rgb, liveA.rgb, gradient), outline * gunData[6].w) * gunData[0].w;
    float logo = logo_picture(logo_uv(i, 0)).r;
    if (liveA.w >= 0) {
        float shard = iridescenceMask.Sample(clampedSampler, i.uv).b;
        float order = iridescenceMask.SampleLevel(clampedSampler, i.uv, 0).a;
        // the rule's value is a rounded float: a step counts just before it is reached, never after
        float lit = order + max(0, emitPan.z - 1) > 1.005 ? 1 : 0;
        logo = saturate(logo + shard * saturate(lit + liveA.w));
    }
    float3 paint = lerp(ground, lerp(gunData[6].rgb, gunData[5].rgb, gradient), logo);
    light = lerp(light, paint * lerp(gunData[0].w, gunData[1].w, liveMode.y), logo);
    if (liveB.w > .5) {
        float3 r = reflect(-v, n);
        float2 e = float2(atan2(r.x, r.z) * .15915494 + .5, acos(clamp(r.y, -1, 1)) * .31830989);
        light += iridescenceGradient.SampleLevel(materialSampler, e, 2).rgb * gunData[7].rgb;
    }
    return light * liveMode.z;
}

)HLSL" R"HLSL(// "emissivePan": the emissive mask (glow.rgb) scrolls; the rest of the glow map stays put.
// "reveal" skin state rules: emitPan.z - 1 is the threshold, the glow map's alpha says when a spot lights up.
float3 emit_mask_glow(float2 uv, float3 glow) {
    float3 mask = emitPan.w < .5 ? glow : glowMap.Sample(materialSampler, uv + emitPan.xy).rgb;
    if (emitPan.z < .5) return mask;
    float at = emitPan.z - 1, edge = .02;
    float rest = (emitPan.w - step(.5, emitPan.w)) * 2.5; // what is not lit yet keeps this share
    return mask * lerp(rest, 1, at <= 0 ? 0 : smoothstep(-edge, edge, at - glowMap.Sample(materialSampler, uv).a + edge));
}

// "fresnelGlow": a glow along the edges seen side on, colour x intensity x (1 - facing)^exponent. Off: no change.
float3 fresnel_glow(float3 n, float3 v) {
    if (fresnelParams.y < .5) return 0;
    float side = 1 - saturate(abs(dot(n, v)));
    float3 c = fresnelColor.rgb;
    // "ramp": the game's reflection vector gradient, read along how side on the surface is seen
    if (fresnelParams.z > .5) c *= iridescenceGradient.Sample(clampedSampler, float2(side, .5)).rgb;
    return c * pow(side, max(fresnelParams.x, .01));
}

// "gunLight": VALORANT's own first-person weapon lighting (docs/SKINS_VFX.md). No sun highlight and no
// light per lamp: one ambient colour for the whole gun, a soft falloff away from the sun and one
// reflection cube. How bright the place is picks the strength of both. Linear light, before the film curve.
float3 gun_light(float3 albedo, float metalness, float roughness, float specular, float ao, float3 n, float3 v) {
    static const float3 grey = float3(.3, .59, .11);
    float place = saturate((gunProbe.w - gunLight.y) / max(gunLight.z - gunLight.y, 1e-3));
    float3 ambient = lerp(dot(gunProbe.rgb, grey).xxx, gunProbe.rgb, gunLight.w)
        * lerp(gunLevels.x, gunLevels.y, place);
    float ndv = dot(n, v);
    float3 r = mul(float4(2 * ndv * n - v, 0), viewToWorld).xyz;
    float mip = (gunCube.y - 1) - (1 - 1.2 * log2(max(roughness, .001)));
    // the cube keeps the game's axes, where z is up
    // The sun in the cube is thousands of times brighter than the room; 64 is white already and doesn't sparkle.
    float3 env = min(ambientCube.SampleLevel(clampedSampler, r.xzy, max(mip, 0)).rgb, 64) * gunCube.x;
    env = lerp(dot(env, grey).xxx, env, gunLight.w) * lerp(gunLevels.z, gunLevels.w, place);
    float falloff = smoothstep(-.1, .2, dot(n, sunDirection.xyz));
    float3 base = saturate(albedo) * lerp(1, falloff, clamp(.5 * gunProbe.w, 0, .6));
    float3 f0 = lerp((.16 * specular).xxx, base, metalness);
    float4 k = roughness * float4(-1, -.0275, -.572, .022) + float4(1, .0425, 1.04, -.04);
    float a004 = min(k.x * k.x, exp2(-9.28 * saturate(ndv))) * k.x + k.y;
    float2 ab = float2(-1.04, 1.04) * a004 + k.zw;
    float3 reflected = env * (f0 * ab.x + saturate(50 * f0.g) * ab.y);
#ifdef AV_STUDIO_CHANNEL
    if (AV_STUDIO_CHANNEL == 7) return reflected;
    if (AV_STUDIO_CHANNEL == 8) return base * (1 - metalness) * ambient;
    if (AV_STUDIO_CHANNEL == 9) return specular.xxx;
#endif
    return (base * (1 - metalness) * ambient + reflected) * ao;
}

)HLSL"
#include "gun_film.inc"
R"HLSL(
// The numbers and pictures of a "gunSurface" (docs/SKINS_VFX.md), ports of VALORANT's special weapon masters.
struct GunSurface {
    float3 albedo;
    float metalness;
    float roughness;
    float specular;
    float3 n;
    float alpha;
    float3 light; // its own light, linear and before the film curve
};

float2 lat_long(float3 r) {
    // the game's axes, z up
    return float2(atan2(r.y, r.x) * .15915494 + .5, acos(clamp(r.z, -1, 1)) * .31830989);
}

float camera_turn() {
    float3 ahead = mul(float4(0, 0, -1, 0), viewToWorld).xyz;
    return frac(atan2(ahead.z, ahead.x) * .15915494);
}

)HLSL" R"HLSL(// 10 the Champions 2024 core: a liquid with veins and a logo that turns to engraved gold with kills.
// gunKind: y = kill steps 0 to 8, z = the pulse's way (PulseTime), w = gold: 0 to 1 while it spreads, 2 = done.
// gunData 0: light, contrast of the shade, blur and contrast of the room; 1: glass rgb, roughness of the liquid;
// 2: where the logo sits xy, during the pulse zw; 3: middle of the pulse xy, its strength, seconds of the flow; 4: aiming.
// Pictures: color, normal, orm = the gold (orm: green roughness). surfaceMask: shade, edges, cracks and engraved logo.
// surfaceInner: veins, liquid, flow xy. surfaceGradient: colours. surfaceFlow: logo (inner line, outline, fill).
float2 liquid_flow(float2 l, float2 flow, float t) {
    float a = frac(.1 * t), b = frac(.1 * t - .5);
    float2 at = l * float2(6, 3) + t * float2(.02, .01);
    float mixing = a < .5 ? 2 * a : 2 * (1 - a);
    float liquid = lerp(surfaceInner.Sample(materialSampler, at + flow * b + .5).g,
                        surfaceInner.Sample(materialSampler, at + flow * a).g, mixing);
    return (liquid - .5) * 2;
}
void liquid_core(Pixel i, float3 r, float3 mask, inout GunSurface s) {
    static const float turn = 6.2831853;
    float2 uv = i.uv, second = i.localNrm.xy;
    float t = gunData[3].w, pulse = gunKind.z, still = 1 - gunData[4].x;
    bool done = gunKind.w > 1.5;
    // the liquid and its veins
    float2 l = float2(.9 * second.x, second.y * second.y * second.y);
    float2 flow = surfaceInner.Sample(materialSampler, uv).ba;
    flow = ((flow * 2 - 1.2) * saturate(2.16 * second.x - .7) - .3) * 2 * saturate(second.y + .2) * float2(-.15, .15);
    float2 bent = liquid_flow(l, flow, t) * saturate(mask.g * .2 + .15);
    float near = length(second - float2(.09, .75));
    float wave = max(0, sin(turn * saturate(4 * (near - pulse + .1)))) * max(0, (.35 - near) * 2.857);
    float2 q = (l * float2(3, 1.5) + .066 * wave) * still + bent;
    float veins = saturate(surfaceInner.Sample(materialSampler, q + t * float2(-.025, -.01)).r
        * surfaceInner.Sample(materialSampler, 1 - .9 * q.yx + 1.1 * t * float2(-.01, -.025)).r);
    // the ring that runs out with a kill
    float away = length(second + (veins - .5) * 2 * (.2 * pulse + .05) - gunData[3].xy);
    float wide = .8 - .2 * saturate(pulse);
    float edge = saturate((away - pulse + .02) / (wide * .5)) + saturate((away - pulse + .075) / wide);
    float within = saturate((pulse + .005 - away) / .005);
    float late = max(0, pulse - .2);
    float inside = lerp(saturate(away - late * late) * within, (pulse + .2) * within, saturate(1 - pulse / .2));
    float ring = saturate((edge * within + inside * inside) * 6 * (1 - pulse)) * (1 - near) * gunData[3].z * still;
    float gold = done ? 1 : saturate(gunKind.w * max(0, 1 - 5 * edge));
    // the logo
    float push = 1 - saturate(pulse / .15);
    push = max(0, sin(turn * (1 - push * push))) * still;
    float2 c = saturate((17 - 3 * push) * (second + lerp(gunData[2].xy, gunData[2].zw, push))) - .5;
    c = float2(dot(c, float2(.9993, -.0375)), dot(c, float2(.0375, .9993))) + .5;
    float4 logo = surfaceFlow.SampleBias(clampedSampler, c, -1);
    float fill = saturate((logo.b - .9) * 2.857), solid = saturate((logo.b - .94) * 16.7);
    float on = logo.a + gunKind.y / 8 > 1 ? 1 : 0;
    float mark = saturate(.33 * logo.r + saturate((logo.g - .945) * 40) + .25 * fill + 1.5 * on * fill);
    float beat = sin(4.147 * viewTime.x);
    float breath = 1 + .1 * (beat + frac(beat)) * still;
    mark = saturate(1.5 * (max(0, (.1 - near) * 2) + max(0, (.033 - near) * 4.29)) * breath + mark);
    // both through the colour table, in twelve soft steps
    float z = 12 * veins;
    float steps = (ceil(z) + (cos(turn * max(.5, (frac(z) + .2) / 1.2)) + 1) * .5) / 12 * (1 - solid) * saturate(1.33 - second.y);
    float place = saturate(.825 * (1.25 * steps + .35 * mask.g + mark + ring) - .05);
    float3 light = surfaceGradient.Sample(clampedSampler, float2(place, .5)).rgb * pow(max(mask.r, 0), gunData[0].y);
    light = lerp(light, dot(light, float3(.3, .59, .11)).xxx, .2);
    // the gold with its cracks
    float hot = saturate(mask.b * ring);
    light = lerp(light, surfaceGradient.Sample(clampedSampler, float2(saturate((place + hot) * 2.2), .5)).rgb, gold);
    float3 room = surfaceReflection.SampleLevel(materialSampler, lat_long(r), gunData[0].z).rgb * 4;
    float3 shine = light * gunData[0].x + gunData[1].rgb * pow(max(room, 0), gunData[0].w);
    float cracks = lerp(1, mask.b, gold);
    float3 flash = ring * shine * gold * (1 + gold * hot) * cracks;
    s.light = (shine + 4 * flash) * cracks;
    s.albedo = saturate(lerp(light * .15, s.albedo, gold) * (2 - gold) + 4 * flash);
    s.metalness = 1;
    s.roughness = lerp(gunData[1].w, saturate(s.roughness + .075), gold);
    s.specular = 0;
    s.n = bend_normal(i, lerp(float3(.5, .5, 1), normalMap.Sample(materialSampler, uv).xyz, gold) * 2 - 1);
}
)HLSL" R"HLSL(void gun_surface(Pixel i, float3 v, float ao, inout GunSurface s) {
    float t = viewTime.x;
    float2 uv = i.uv;
    float kind = gunKind.x;
    float ndv = saturate(dot(s.n, v));
    float3 r = mul(float4(2 * dot(s.n, v) * s.n - v, 0), viewToWorld).xzy;
    float3 mask = surfaceMask.Sample(materialSampler, uv).rgb;
    // the view direction along the surface, for layers that seem to lie below it
    float3 vn = normalize(i.n);
    float3 tangent = i.t.xyz - vn * dot(i.t.xyz, vn);
    tangent *= rsqrt(max(dot(tangent, tangent), 1e-8));
    float2 below = float2(dot(tangent, v), dot(cross(vn, tangent) * i.t.w, v) * (material.y < 0 ? -1 : 1));
    [branch] if (kind < 1.5) {
        // 1 crystal. 0: tiling, pan xy, depth; 1: mask from, to, contrast, channel (0 blue, 1 green);
        // 2: gradient read (0 red, 1 green and blue, 2 as a picture), strengths, boost; 3: crack rgb, paint;
        // 4: surface rgb, reflection; 5: under surface rgb, contrast; 6: reflection shift xy, crack depth, flow on; 7: flow speed xy
        float2 pan = t * gunData[0].yz;
        float2 moved = pan;
        if (gunData[6].w > .5)
            moved += (surfaceFlow.Sample(materialSampler, uv + t * gunData[7].xy).rg - .5) * float2(-.5, .5) + uv;
        float3 inner = surfaceInner.Sample(materialSampler, uv * gunData[0].x + below * (gunData[0].w * .05 - .025) + moved).rgb;
        float amount = pow(max(lerp(gunData[1].x, gunData[1].y, gunData[1].w > .5 ? mask.g : mask.b), 0), gunData[1].z);
        float3 smoke;
        if (gunData[2].x < .5)
            smoke = surfaceGradient.Sample(clampedSampler, float2(inner.r, .5)).rgb * gunData[2].y;
        else if (gunData[2].x < 1.5)
            smoke = surfaceGradient.Sample(clampedSampler, float2(inner.g, .5)).rgb * gunData[2].y
                  + surfaceGradient.Sample(clampedSampler, float2(inner.b, .5)).rgb * gunData[2].z;
        else
            smoke = surfaceGradient.Sample(clampedSampler, inner.rg).rgb * gunData[2].y;
        float3 reflected = surfaceReflection.SampleLevel(materialSampler, r.xy + gunData[6].xy, 0).rgb * gunData[4].w;
        float under = surfaceMask.Sample(materialSampler, uv + below * gunData[6].z * .05).g;
        s.light = (amount * smoke + reflected + inner.r * mask.g * gunData[3].rgb + mask.g * gunData[4].rgb
            + pow(max(under, 0), gunData[5].w) * gunData[5].rgb) * gunData[2].w + s.albedo * gunData[3].w;
    } else [branch] if (kind < 2.5) {
        // 2 clear coat or chrome with a room picture. 0: blur from, to, contrast, strength; 1: rgb where the blue mask is, 1 = chrome
        float level = lerp(gunData[0].x, gunData[0].y, s.roughness);
        float3 room = pow(max(surfaceReflection.SampleLevel(materialSampler, lat_long(r), level).rgb * 4, 0), gunData[0].z)
            * gunData[0].w;
        s.light = gunData[1].w > .5 ? lerp(room, gunData[1].rgb, mask.b) * mask.g : room * mask.g * mask.b;
        // Carbon weave. 2: pattern scale xy, turn, depth; 3: offset normal, strength (0 = none). The room above keeps
        // the plain normal; the woven one lights the paint and picks the reflection cube, as in the game.
        [branch] if (gunData[3].w > 0) {
            // The surface frame: the mesh's tangent, or (packs carry none) the one sample_normal finds from the uv slopes.
            float3 along = tangent, side = cross(vn, tangent) * i.t.w;
            if (dot(i.t.xyz, i.t.xyz) <= 1e-10) {
                float3 px = ddx(i.p), py = ddy(i.p);
                float2 ux = ddx(uv), uy = ddy(uv);
                along = -(cross(py, vn) * ux.x + cross(vn, px) * uy.x);
                side = cross(py, vn) * ux.y + cross(vn, px) * uy.y;
                float size = rsqrt(max(max(dot(along, along), dot(side, side)), 1e-20));
                along *= size;
                side *= size;
            }
            float flip = material.y < 0 ? -1 : 1;
            float2 turn;
            sincos(gunData[2].z * 6.2831853, turn.x, turn.y);
            float2 p = uv * gunData[2].xy - .5;
            p = float2(dot(p, float2(turn.y, -turn.x)), dot(p, turn)) + .5
              + float2(dot(along, v), dot(side, v) * flip) * (gunData[2].w * .05 - .025);
            float2 xy = surfaceFlow.Sample(materialSampler, p).rg * 2 - 1;
            float3 weave = float3(xy, sqrt(saturate(1 - dot(xy, xy)))) + gunData[3].xyz;
            weave.y *= flip;
            float w = (1 - surfaceInner.Sample(materialSampler, p).r) * mask.b * gunData[3].w;
            // The game blends in the surface frame before it normalizes; the frame is linear, so this is the same.
            s.n = normalize(lerp(s.n, weave.x * along + weave.y * side + weave.z * vn, w));
        }
    } else [branch] if (kind < 3.5) {
        // 3 pearl paint with gold. 0: sun, size; 1: falloff, metal limit, rainbow, paint shift;
        // 2: gold contrast, gold strength, light, camera shift; 3: light colour, pan speed
        float gold = s.metalness;
        float glint = min(pow(saturate(dot(r - gunData[0].xyz, 1 - mul(float4(s.n, 0), viewToWorld).xzy) + gunData[0].w),
                              gunData[1].x), 1);
        float at = s.albedo.r * gunData[1].w + ndv + camera_turn() * gunData[2].w;
        float3 paint = s.albedo + saturate(gunData[1].z) * surfaceFlow.Sample(materialSampler, float2(at, .5)).rgb;
        paint = saturate(lerp(paint, surfaceGradient.Sample(clampedSampler, float2(s.albedo.g, .5)).rgb, gold));
        float3 shine = pow(max(surfaceReflection.Sample(clampedSampler, float2(glint, .5)).rgb, 0), gunData[2].x) * gunData[2].y;
        float3 moving = surfaceInner.Sample(materialSampler, uv + float2(t * gunData[3].w, 0)).rgb;
        s.light = lerp(mask.g * gunData[3].rgb * moving, shine, gold) * gunData[2].z;
        s.albedo = paint;
        s.metalness = min(gold, gunData[1].y);
        s.specular += .5 * glint;
    } else [branch] if (kind < 4.5) {
        // 4 crystal with a colour run over the whole gun. 0: tiling, pan xy, depth; 1: flow speed xy, normal share, contrast;
        // 2: inner strength, run strength, -, boost; 3: shade rgb, shade contrast; 4: start and 1 / length of the mesh (from the engine). Mask: occlusion, -, inner.
        // The paint picture's own light (everything that doesn't move) is in the glow map, an eighth as bright.
        float2 flow = (surfaceFlow.Sample(materialSampler, uv + t * gunData[1].xy).rg - .5) * float2(-.5, .5) + uv + t * gunData[0].yz;
        float2 cells = surfaceInner.Sample(materialSampler, flow + uv * gunData[0].x + below * (gunData[0].w * .05 - .025)).rg;
        float3 noise = surfaceGradient.Sample(clampedSampler, cells).rgb;
        float up = pow(saturate(dot(mul(float4(s.n, 0), viewToWorld).xyz, float3(0, 1, 0))), gunData[1].w);
        float run = saturate(lerp((i.localPos.x - gunData[4].x) * gunData[4].y + .5, up, gunData[1].z)); // the game starts half way: the front half is all one end
        float3 whole = surfaceReflection.Sample(clampedSampler, float2(run, .5)).rgb * gunData[2].y;
        float3 shade = pow(max(lerp(gunData[3].rgb, 1, mask.r), 0), gunData[3].w);
        s.light = (noise * mask.b * gunData[2].x + whole) * shade * gunData[2].w
            + glowMap.Sample(materialSampler, uv).rgb * 8;
        s.specular += .5 * saturate(r.x + r.y);
    } else [branch] if (kind < 5.5) {
        // 5 jelly. 0: shape tiling, depth, speed xy; 1: inner tiling, speed xy, strength; 2: noise tiling, speed xy, upper strength;
        // 3: inner rgb, scatter; 4: edge rgb, edge exponent; 5: light rgb, edge contrast; 6: room blur, room strength, paint, blue mask strength;
        // 7: scatter: how flat the mirrored view may lie for the full light, falloff beyond it, offset; noise depth.
        // The noise uses the second uv set, which the mesh keeps in the tangent's place (i.localNrm, see the vertex shader).
        float3 px = ddx(i.p), py = ddy(i.p);
        float2 ux = ddx(uv), uy = ddy(uv);
        float3 along = -(cross(py, vn) * ux.x + cross(vn, px) * uy.x);
        float3 side = cross(py, vn) * ux.y + cross(vn, px) * uy.y;
        float size = rsqrt(max(max(dot(along, along), dot(side, side)), 1e-20));
        along *= size;
        side *= size * (material.y < 0 ? -1 : 1);
        below = float2(dot(along, v), dot(side, v));
        float2 deep = below * (gunData[0].y * .05 - .025);
        float2 at = uv * gunData[0].x + t * gunData[0].zw + deep;
        float upper = surfaceInner.Sample(materialSampler, at).r * gunData[2].w;
        float inside = surfaceInner.Sample(materialSampler, uv * gunData[0].x * gunData[1].x + t * gunData[1].yz + deep).g * gunData[1].w;
        float detail = surfaceInner.Sample(materialSampler, uv * 4 + t * float2(-.015, .015)).b;
        float3 cloud = surfaceGradient.Sample(materialSampler, i.localNrm.xy * gunData[2].x + below * (gunData[7].w * .05 - .025) + t * gunData[2].yz).r
            * gunData[3].rgb * (1 + detail * upper * 5 + inside);
        float edge = pow(1 - ndv, gunData[4].w) * .8 + .2;
        edge = saturate(edge * (2 * gunData[5].w + 1) - gunData[5].w);
        cloud = lerp(cloud, gunData[4].rgb, edge);
        // The game bends the normal by the world's own axes here, and mirrors the view on that.
        float3 facing = mul(float4(vn, 0), viewToWorld).xzy;
        float3 bent = facing.x * along + facing.y * side + facing.z * vn;
        float3 mirrored = 2 * dot(bent, v) * bent - v, inWorld = mul(float4(mirrored, 0), viewToWorld).xyz;
        float flat = abs(.5 * inWorld.x - .25 * inWorld.z - gunData[7].z);
        float scatter = (flat >= gunData[7].x ? pow(saturate(1 - flat), gunData[7].y) : 1) * gunData[3].w;
        float3 room = surfaceReflection.SampleLevel(materialSampler, lat_long(normalize(mirrored)), gunData[6].x * 5).rgb * 4 * gunData[6].y * mask.r;
        s.light = (room + mask.b * gunData[6].w * (room + scatter) + scatter * cloud) * mask.g * gunData[5].rgb;
        s.albedo = saturate(scatter * cloud * gunData[6].z);
    } else [branch] if (kind < 6.5) {
        // 6 a second coat over the paint: lava, ice. 0: from, to; 1: light rgb; 2: how much brighter at y = 1 (0 = the same), own normal picture.
        // Mask: glow of the paint, glow of the coat, its height. y = how far it is out
        float lava = smoothstep(0, 1, saturate((saturate(mask.b + gunKind.y - 1) - gunData[0].x)
            / max(gunData[0].y - gunData[0].x, 1e-3)));
        float3 surfaceOf = surfaceGradient.Sample(materialSampler, uv).rgb;
        s.albedo = lerp(s.albedo, surfaceInner.Sample(materialSampler, uv).rgb, lava);
        s.metalness = lerp(s.metalness, surfaceOf.r, lava);
        s.roughness = lerp(s.roughness, surfaceOf.g, lava);
        s.specular = lerp(s.specular, surfaceOf.b, lava);
        s.light = lerp(mask.r, mask.g, lava) * gunData[1].rgb * lerp(1, max(gunData[2].x, 1), saturate(gunKind.y));
        [branch] if (gunData[2].y > .5)
            s.n = bend_normal(i, lerp(normalMap.Sample(materialSampler, uv).xyz, surfaceFlow.Sample(materialSampler, uv).xyz, lava) * 2 - 1);
    } else [branch] if (kind > 10.5) {
        // 11 paint whose most metallic parts mirror a room of their own. 0: blur from, to, contrast, strength; 1: metal from, most,
        // 1 = by the mask's dark blue instead of by metal
        float3 room = pow(max(surfaceReflection.SampleLevel(materialSampler, lat_long(r),
            lerp(gunData[0].x, gunData[0].y, s.roughness)).rgb * 4, 0), gunData[0].z);
        s.light = min(room, gunData[1].y) * gunData[0].w
            * (gunData[1].z > .5 ? 1 - mask.b : smoothstep(gunData[1].x, 1, s.metalness));
    } else [branch] if (kind > 9.5) {
        liquid_core(i, r, mask, s);
    } else [branch] if (kind > 8.5) {
        // 9 a mesh that grows with y. 0: edge. The paint stays
        clip(5 * (1 - still_to_grow(i.t.w)) - .333);
    } else [branch] if (kind > 7.5) {
        // 8 glass that frosts over. 0: blur, edge, pattern share, pattern tiling; 1: glass rgb, y where it starts; 2: glare rgb;
        // 3: frost rgb in its dark parts; 4: in its bright parts. Mask: glare; inner: order (red), pattern (green). y = the frost
        float3 glass = surfaceReflection.SampleLevel(materialSampler, lat_long(r), gunData[0].x).rgb * 4 * gunData[1].rgb
            + mask.r * gunData[2].rgb;
        float order = surfaceInner.Sample(materialSampler, uv).r;
        float pattern = surfaceInner.Sample(materialSampler, uv * gunData[0].w).g;
        float grown = saturate(gunKind.y - gunData[1].w), edge = gunData[0].y;
        float frost = saturate(.5 * edge * (order + gunData[0].z * pattern) - (edge - grown * (edge + 1)));
        s.albedo = lerp(glass, lerp(gunData[3].rgb, gunData[4].rgb, pattern), frost);
        s.metalness = 0;
        s.specular = 0;
    } else {
        // 7 see-through plastic. 0: blur, contrast, brightness, least; 1: tint rgb, most; 2: opacity, edge exponent, edge contrast
        float3 room = surfaceReflection.SampleLevel(materialSampler, lat_long(r), s.roughness * gunData[0].x * .3).rgb * 4;
        room = clamp(pow(max(gunData[0].y * (room - .5) + .5, 0), gunData[0].z), gunData[0].w, gunData[1].w);
        float3 plastic = s.albedo * gunData[1].rgb * room;
        float edge = pow(1 - ndv, gunData[2].y) * .96 + .04;
        edge = saturate(lerp(-gunData[2].z, gunData[2].z + 1, edge));
        s.light = saturate(plastic * ao) + plastic;
        s.alpha = saturate(s.metalness * gunData[2].x + min(max(room.r, gunData[0].w), .3) + edge);
        s.albedo = 0;
        s.metalness = 0;
        s.specular = 0;
    }
}

)HLSL" R"HLSL(
GunSurface gun_material(Pixel i, float4 color, float3 n, float3 v, float4 orm) {
    GunSurface s;
    s.albedo = color.rgb;
    s.metalness = saturate(material.w * orm.b);
    s.roughness = max(.001, material.z * orm.g);
    s.specular = orm.a;
    s.n = n;
    s.alpha = color.a;
    s.light = 0;
    [branch] if (gunKind.x > .5) gun_surface(i, v, orm.r, s);
    return s;
}

float3 display_emission(float3 emitTint, float3 emitMask) {
    float3 energy = emissive.rgb * emitTint;
    if (armMaskInfo.y > 0) {
        // Keep the panel hue when its exported HDR gain exceeds display white.
        energy /= 1 + max(energy.r, max(energy.g, energy.b));
    }
    return energy * emitMask;
}

float3 kuronami_water(float3 base, float3 aem, float2 uv) {
    float crystal = pow(saturate(aem.b), .66);
    float2 cuv = uv * 1.3 + viewTime.x * float2(.02, .06);
    float raw = iridescenceMask.Sample(materialSampler, cuv).r;
    float smoke = smoothstep(.002, .5, raw) * 6.6;
    float3 grad = iridescenceGradient.Sample(materialSampler, float2(saturate(raw), .5)).rgb;
    if (kuronami.x > 3.5) {
        return base + crystal * float3(.10, .12, .16) + base * .34 + grad * smoke * .12;
    }
    return base + crystal * 1.75 * float3(.15, .65, 1.20) + base * .46 + grad * smoke;
}

float3 apply_kuronami_after_lighting(float3 lit, float3 base_rgb, float kuronami_metal, float2 uv) {
    if (kuronami.x > .5 && kuronami.x < 1.5) {
        float3 authoredSteel = pow(max(base_rgb, 0), .72);
        float silver = smoothstep(.32, .87, kuronami_metal);
        float blueSteel = smoothstep(.005, .045, base_rgb.b - base_rgb.r);)HLSL" R"HLSL(
        float steelValue = dot(authoredSteel, float3(.2126, .7152, .0722));
        float3 coolSteel = lerp(authoredSteel, steelValue * float3(.90, 1.02, 1.20), .32);
        float3 restored = lerp(coolSteel, authoredSteel * 1.06, silver);
        float coverage = max(.91 * silver, .80 * blueSteel);
        lit = lerp(lit, max(lit, restored), coverage);
    } else if (kuronami.x > 1.5 && kuronami.x < 2.5) {
        float3 authored = pow(max(base_rgb, 0), .64);
        float silver = smoothstep(.32, .84, kuronami_metal);
        float value = dot(authored, float3(.2126, .7152, .0722));
        float3 burgundy = lerp(authored, value * float3(1.05, .97, .97), .46);
        float trimContrast = lerp(.24, 1.0, smoothstep(.23, .51, value));
        float3 trim = lerp(authored, value.xxx, .62) * float3(1.26, 1.22, 1.22) * trimContrast;
        float3 restored = lerp(burgundy, trim, silver);
        float shadowLift = lerp(.68, 1.0, smoothstep(.025, .24, value));
        lit = lerp(lit, max(lit, restored), lerp(.76, .96, silver) * shadowLift);
    } else if (kuronami.x > 2.5 && kuronami.x < 4.5) {
        float2 wuv = uv + float2(.030, .050) * viewTime.x;
        lit = kuronami_water(lit, glowMap.Sample(materialSampler, wuv).rgb, uv);
    } else if (kuronami.x > 4.5 && kuronami.x < 5.5) {
        float3 silver = pow(max(base_rgb, 0), .78) * float3(1.04, 1.04, 1.06);
        lit = lerp(lit, max(lit, silver), .78);
    } else if (kuronami.x > 5.5 && kuronami.x < 7.5) { // sheriff water only: 8 packed / 9 legion-edge had a scrolling blue sheen (packed-no-water-v1)
        float2 waterUv = frac(uv * .35 + float2(.02, .08) * viewTime.x);
        float foam = glowMap.Sample(materialSampler, waterUv).r;
        float vein = smoothstep(.18, .8, foam);
        float3 glowCol = kuronami.x < 6.5 ? float3(.48, .62, .85) : float3(.06, .10, .16);
        lit += glowCol * (.22 + vein * .9);
    }
    return lit;
}

float3 gaia_blue_emission(float3 n, float3 v, float2 uv, float3 glow) {
    if (glowMask.y < .5 || glowMask.y > 2.5) {
        return float3(0, 0, 0);
    }
    if (glowMask.y < 1.5) {
        float vein = glow.g;
        float feather = glowMap.SampleBias(materialSampler, uv, 2.25).g;
        float core = smoothstep(.025, .60, vein);
        return float3(.015, .42, 1.06) * core +
               float3(.012, .14, .47) * max(0.0, feather - vein) * .62;
    }
    float rim = pow(1.0 - abs(dot(n, v)), 3.0);
    float3 halfAngle = normalize(v + normalize(float3(-.55, .84, .76)));
    float glint = pow(max(0.0, dot(n, halfAngle)), 28.0);
    return float3(.025, .25, .54) * rim + float3(.55, .77, 1.0) * glint * .34;
}

float3 soulstrife_emission(float3 n, float3 v, float2 uv, float3 baseEmit) {
    float n1 = iridescenceMask.Sample(materialSampler, uv * 1.6 + float2(0.0, -viewTime.x * 0.05)).r;
    float n2 = iridescenceMask.Sample(materialSampler, uv * 3.2 + float2(viewTime.x * 0.035, -viewTime.x * 0.09)).r;
    float smoke = smoothstep(0.4, 0.95, n1 * 0.6 + n2 * 0.4);
    float pulse = 0.85 + 0.15 * sin(viewTime.x * 1.6);
    float edge = dot(baseEmit, float3(0.333, 0.333, 0.333));
    float rim = pow(1.0 - abs(dot(n, v)), 3.0);
    return float3(0.78, 0.86, 1.0) * 1.8 * (edge * (0.45 + 0.9 * smoke) * pulse + rim * (0.35 + smoke) * 0.18);
}

float3 apply_champions_blade(float3 outRgb, float3 localPos) {
    if (glowMask.y > 3.5 && glowMask.y < 4.5) {
        float2 p = localPos.xz;
        float flow = 0.5 + 0.5 * sin(p.y * 0.16 + sin(p.x * 0.7 - viewTime.x * 0.8) * 1.8 - viewTime.x * 1.1);
        float fine = pow(0.5 + 0.5 * sin(p.y * 0.8 + p.x * 0.5 - viewTime.x * 2.0), 10.0);
        float3 purple = lerp(float3(0.025, 0.002, 0.085), float3(0.13, 0.008, 0.32), flow)
                      + float3(0.12, 0.015, 0.22) * fine;
        float bandPos = 76.0 + sin(viewTime.x * 0.65) * 3.0;
        float band = 1.0 - smoothstep(1.0, 5.5, abs(p.y + p.x * 0.65 - bandPos));
        float hot = 1.0 - smoothstep(0.15, 1.1, abs(p.y + p.x * 0.65 - bandPos));
        return (lerp(purple, float3(1.6, 0.28, 0.012), band) + float3(1.3, 0.8, 0.15) * hot)
             * (1.0 + 0.18 * champsState.z);
    }
    if (glowMask.y > 4.5 && glowMask.y < 5.5) {
        return outRgb * 0.36;
    }
    if (glowMask.y > 5.5 && glowMask.y < 6.5) {
        return float3(1.35, 0.48, 0.025) * (1.0 + 0.12 * sin(localPos.z * 0.12 - viewTime.x * 1.4) + 0.2 * champsState.z);
    }
    return outRgb;
}

float3 champions_source_emission(Pixel i, inout float3 colorRgb, inout float roughness, inout float metalness, float3 n, float3 v, float3 glow) {
    float width = champsLogo.x;
    float height = width * champsLogo.y;
    float2 logoUv = float2(0.5 - (i.localPos.x - champsLogo.z) / max(width, 1e-4),
                           0.5 - (i.localPos.z - champsLogo.w) / max(height, 1e-4));
    float bounds = step(0.0, logoUv.x) * step(logoUv.x, 1.0) * step(0.0, logoUv.y) * step(logoUv.y, 1.0);
    float side = step(0.5, abs(normalize(i.localNrm).y));
    float logo = iridescenceMask.Sample(clampedSampler, saturate(logoUv)).b * bounds * side * champsParams.z;
    float2 haloStep = float2(0.006, 0.024);
    float halo = iridescenceMask.Sample(clampedSampler, saturate(logoUv + float2(haloStep.x, 0.0))).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv - float2(haloStep.x, 0.0))).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv + float2(0.0, haloStep.y))).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv - float2(0.0, haloStep.y))).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv + haloStep)).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv - haloStep)).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv + float2(haloStep.x, -haloStep.y))).b
               + iridescenceMask.Sample(clampedSampler, saturate(logoUv + float2(-haloStep.x, haloStep.y))).b;
    halo = max(0.0, halo * 0.125 - logo) * bounds * side * champsParams.z;
    float3 gold = iridescenceGradient.Sample(clampedSampler, float2(saturate(abs(dot(n, v))), 0.5)).rgb;
    colorRgb = lerp(colorRgb, gold, logo);
    metalness = lerp(metalness, champsParams.x, logo);
    roughness = lerp(roughness, champsParams.y, logo);
    float mask = glow.g;
    float song = champsState.x * champsState.w;
    float goldTrim = step(colorRgb.b * 1.25, colorRgb.g) * step(colorRgb.b * 1.5, colorRgb.r)
                   * step(colorRgb.r * 0.48, colorRgb.g) * step(0.08, colorRgb.r);
    roughness = max(roughness, goldTrim * champsRef.x);
    return colorRgb * goldTrim * (champsRef.y + champsState.y * champsRef.z)
         + champsLogoEmit.rgb * logo * (champsLogoEmit.w + champsState.y * champsGlowCol.w + song)
         + champsGlowCol.rgb * halo * champsState.y * 0.15
         + champsEmitCol.rgb * mask * (champsEmitCol.w + song);
}

)HLSL" R"HLSL(
// @folder_surface
)HLSL" R"HLSL(
)HLSL" R"HLSL(
// midnight-shader-v2: exact Blender RefProjection + HeartProj + HeartState + Caustic + FX_shard
float3 mn_to_blend_pos(float3 p) {
    float bx = (p.x * 0.7489557f + p.y * -0.6626201f) * 1.6670217f + -0.9601194f;
    float by = (p.x * 0.6626201f + p.y * 0.7489557f) * 1.6670217f + -0.0629559f;
    float bz = p.z * 1.6670217f + 5.7261256f;
    return float3(bx, by, bz);
}
float3 mn_to_blend_nrm(float3 n) {
    return normalize(float3(n.x * 0.7489557f + n.y * -0.6626201f, n.x * 0.6626201f + n.y * 0.7489557f, n.z));
}
float2 mn_blend_uv(float3 pb) {
    float dx = pb.x + 0.466, dz = pb.z - 0.022;
    float lx = 0.99568 * dx - 0.09287 * dz;
    float lz = 0.09287 * dx + 0.99568 * dz;
    return float2((lx * 100.0 + 432.0) / 864.0, (lz * 100.0 + 462.0) / 1152.0);
}
float2 mn_to_dx_uv(float2 buv) {
    return clamp(float2(buv.x, 1.0 - buv.y), float2(0.001, 0.001), float2(0.999, 0.999));
}
float mn_map_smooth(float x, float a, float b) {
    float t = saturate((x - a) / (b - a));
    return t * t * (3.0 - 2.0 * t);
}
float mn_hash31(float3 p) {
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.x + p.y) * p.z);
}
float3 mn_hash33(float3 p) {
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.xxy + p.yxx) * p.zyx);
}
float mn_noise3_val(float3 p) {
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = mn_hash31(i + float3(0, 0, 0));
    float n100 = mn_hash31(i + float3(1, 0, 0));
    float n010 = mn_hash31(i + float3(0, 1, 0));
    float n110 = mn_hash31(i + float3(1, 1, 0));
    float n001 = mn_hash31(i + float3(0, 0, 1));
    float n101 = mn_hash31(i + float3(1, 0, 1));
    float n011 = mn_hash31(i + float3(0, 1, 1));
    float n111 = mn_hash31(i + float3(1, 1, 1));
    float nx00 = lerp(n000, n100, f.x);
    float nx10 = lerp(n010, n110, f.x);
    float nx01 = lerp(n001, n101, f.x);
    float nx11 = lerp(n011, n111, f.x);
    return lerp(lerp(nx00, nx10, f.y), lerp(nx01, nx11, f.y), f.z);
}
)HLSL" R"HLSL(
float3 mn_noise3_rgb(float3 p) {
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float3 c000 = mn_hash33(i + float3(0, 0, 0));
    float3 c100 = mn_hash33(i + float3(1, 0, 0));
    float3 c010 = mn_hash33(i + float3(0, 1, 0));
    float3 c110 = mn_hash33(i + float3(1, 1, 0));
    float3 c001 = mn_hash33(i + float3(0, 0, 1));
    float3 c101 = mn_hash33(i + float3(1, 0, 1));
    float3 c011 = mn_hash33(i + float3(0, 1, 1));
    float3 c111 = mn_hash33(i + float3(1, 1, 1));
    float3 cx00 = lerp(c000, c100, f.x);
    float3 cx10 = lerp(c010, c110, f.x);
    float3 cx01 = lerp(c001, c101, f.x);
    float3 cx11 = lerp(c011, c111, f.x);
    return lerp(lerp(cx00, cx10, f.y), lerp(cx01, cx11, f.y), f.z);
}
float mn_fbm3_val(float3 p, int octs) {
    float sum = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int k = 0; k < 4; ++k) {
        if (k >= octs) break;
        sum += amp * mn_noise3_val(p);
        norm += amp;
        p = p * 2.0 + float3(17.1, 31.7, 47.3);
        amp *= 0.5;
    }
    return sum / max(norm, 1e-4);
}
float3 mn_fbm3_rgb(float3 p, int octs) {
    float3 sum = float3(0.0, 0.0, 0.0);
    float amp = 0.5;
    float norm = 0.0;
    for (int k = 0; k < 3; ++k) {
        if (k >= octs) break;
        sum += amp * mn_noise3_rgb(p);
        norm += amp;
        p = p * 2.0 + float3(13.7, 29.3, 41.9);
        amp *= 0.5;
    }
    return sum / max(norm, 1e-4);
}
float mn_voronoi3_edge(float3 p) {
    float3 n = floor(p);
    float3 f = frac(p);
    float3 mr = float3(0.0, 0.0, 0.0);
    float md = 8.0;
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                float3 g = float3(x, y, z);
                float3 o = mn_hash33(n + g);
                float3 r = g + o - f;
                float d = dot(r, r);
                if (d < md) {
                    md = d;
                    mr = r;
                }
            }
        }
    }
    float edge = 8.0;
    for (int z2 = -1; z2 <= 1; ++z2) {
        for (int y2 = -1; y2 <= 1; ++y2) {
            for (int x2 = -1; x2 <= 1; ++x2) {
                float3 g = float3(x2, y2, z2);
                float3 o = mn_hash33(n + g);
                float3 r = g + o - f;
                float3 diff = r - mr;
                float d2 = dot(diff, diff);
                if (d2 > 1e-5) {
                    edge = min(edge, dot(0.5 * (mr + r), diff * rsqrt(d2)));
                }
            }
        }
    }
    return edge;
}
)HLSL" R"HLSL(
float3 mn_crimson_ramp(float t) {
    t = saturate(t);
    float3 c0 = float3(0.012, 0.000, 0.001);
    float3 c1 = float3(0.110, 0.001, 0.003);
    float3 c2 = float3(0.420, 0.004, 0.008);
    float3 c3 = float3(0.800, 0.016, 0.022);
    float3 c4 = float3(1.000, 0.270, 0.270);
    if (t < 0.30) return lerp(c0, c1, t / 0.30);
    if (t < 0.55) return lerp(c1, c2, (t - 0.30) / 0.25);
    if (t < 0.78) return lerp(c2, c3, (t - 0.55) / 0.23);
    return lerp(c3, c4, (t - 0.78) / 0.22);
}
float3 mn_obsidian_ramp(float t) {
    t = saturate(t);
    float3 c0 = float3(0.001, 0.001, 0.002);
    float3 c1 = float3(0.006, 0.005, 0.009);
    float3 c2 = float3(0.045, 0.040, 0.062);
    float3 c3 = float3(0.200, 0.180, 0.270);
    float3 c4 = float3(0.700, 0.640, 0.840);
    if (t < 0.50) return lerp(c0, c1, t / 0.50);
    if (t < 0.72) return lerp(c1, c2, (t - 0.50) / 0.22);
    if (t < 0.90) return lerp(c2, c3, (t - 0.72) / 0.18);
    return lerp(c3, c4, (t - 0.90) / 0.10);
}
float3 mn_shard_ramp(float t) {
    t = saturate(t);
    float3 c0 = float3(0.020, 0.000, 0.001);
    float3 c1 = float3(0.200, 0.001, 0.004);
    float3 c2 = float3(0.650, 0.006, 0.012);
    float3 c3 = float3(1.000, 0.050, 0.050);
    float3 c4 = float3(1.000, 0.300, 0.300);
    if (t < 0.25) return lerp(c0, c1, t / 0.25);
    if (t < 0.50) return lerp(c1, c2, (t - 0.25) / 0.25);
    if (t < 0.75) return lerp(c2, c3, (t - 0.50) / 0.25);
    return lerp(c3, c4, (t - 0.75) / 0.25);
}
void mn_heart_warp_and_flow(float3 pb, out float2 warp, out float3 n0Signed, out float3 tVec) {
    float ht = skinTimes.w;
    float boil = skinTimes.z;
    float3 p0 = float3(pb.x, 0.0, pb.z);
    tVec = float3(ht * 0.35, ht * 0.60, ht * -1.0);
    n0Signed = mn_fbm3_rgb((p0 + tVec) * 0.75, 3) - 0.5;
    float rWarp = length(float2(pb.x, pb.z + 0.35));
    float warpMask = mn_map_smooth(rWarp, 2.55, 1.85);
    warp = float2(n0Signed.x * 0.045, n0Signed.y * 0.035) * (warpMask * boil);
}
float3 mn_heart_state(float3 pb, float3 cIn, float3 n0Signed, float3 tVec, out float fillOut, out float crackOut, out float coreOut) {
    float fillVal = skinAction.x;
    float crackVal = skinAction.y;
    float glowVal = skinAction.z;
    float obsVal = skinAction.w;
    float streakVal = skinTimes.x;
    float coreVal = skinTimes.y;

    float3 p0 = float3(pb.x, 0.0, pb.z);
    float3 pWarped = p0 + n0Signed * 2.2;

    float lum = dot(cIn, float3(0.3, 0.6, 0.1));
    float cmax = max(cIn.r, max(cIn.g, cIn.b));
    float cmin = min(cIn.r, min(cIn.g, cIn.b));
    float sat = (cmax - cmin) / (cmax + 0.001);
    float satMask = mn_map_smooth(sat, 0.12, 0.60);
    float3 cIdle = cIn;

    fillOut = 0.0;
    crackOut = 0.0;
    coreOut = 0.0;
    float3 cStep = cIdle;

    if (obsVal < 0.999) {
        if (fillVal > -4.35) {
            float n1 = mn_fbm3_val((pWarped + tVec) * 1.3, 4);
            float zFill = pWarped.z + (n1 - 0.5) * 2.6;
            float fillMain = mn_map_smooth(zFill, fillVal + 0.22, fillVal - 0.22);
            float n2 = mn_fbm3_val((pWarped + tVec) * float3(1.5, 1.0, 0.55) * 1.15, 2);
            float tendril = mn_map_smooth(abs(n2 - 0.5), 0.045, 0.012);
            float aboveFill = mn_map_smooth(pWarped.z, fillVal + 2.0, fillVal);
            float fillActive = mn_map_smooth(fillVal, -4.2, -3.2);
            fillOut = max(fillMain, tendril * aboveFill * fillActive);
            float3 cCrim = mn_crimson_ramp(lum + (n1 - 0.5) * 0.25) * glowVal;
            cStep = lerp(cStep, cCrim, fillOut);
        }
        if (streakVal > 0.001) {
            float n3 = mn_noise3_val(pWarped * float3(1.8, 1.0, 0.45));
            float sMask = mn_map_smooth(abs(n3 - 0.47), 0.016, 0.003) * streakVal;
            cStep = lerp(cStep, float3(0.015, 0.30, 0.55), sMask);
        }
        if (crackVal > 0.001) {
            float3 n4 = mn_fbm3_rgb(p0 * 2.4, 3);
            float3 pCrack = p0 + (n4 - 0.5) * 0.45;
            float vEdge = mn_voronoi3_edge(pCrack * 1.15);
            float cLine = mn_map_smooth(vEdge, 0.038, 0.004);
            float n5 = mn_fbm3_val(p0 * 0.7, 2);
            float cThr = 0.78 - crackVal * 0.60;
            float cSpread = mn_map_smooth(n5, cThr, cThr + 0.08);
            float cOn = mn_map_smooth(crackVal, 0.0, 0.05);
            crackOut = cLine * cSpread * cOn * glowVal;
            cStep += float3(2.4, 0.07, 0.09) * crackOut;
        }
    }
    if (obsVal > 0.001) {
        float3 obsBase = mn_obsidian_ramp(lum);
        float rCore = length(float2(pb.x, pb.z + 0.45)) / 0.82;
        float coreGauss = exp(-(rCore * rCore));
        float n6 = mn_fbm3_val((pWarped + tVec) * 0.9, 2);
        float coreNoise = 0.12 + 1.7 * mn_map_smooth(n6, 0.42, 0.68);
        coreOut = coreGauss * coreNoise * coreVal;
        float3 cObs = obsBase + float3(0.62, 0.05, 1.25) * coreOut;
        cStep = lerp(cStep, cObs, obsVal);
    }
    return cStep;
}
)HLSL" R"HLSL(
float3 mn_pbr_metal(float3 baseCol, float3 n, float3 v, float rough, float metal, float ao,
                    float3 lKey, float3 cKey, float3 lRim, float3 cRim, float3 lBack, float3 cBack, float3 hemi) {
    float ndv = saturate(dot(n, v));
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), baseCol, metal);
    float3 diff = baseCol * (1.0 - metal);
    float r2 = max(rough * rough, 0.015);
    float specExp = max(8.0, 2.0 / (r2 * r2) - 2.0);
    float specNorm = (specExp + 8.0) * 0.04;

    float3 hKey = normalize(lKey + v);
    float3 hRim = normalize(lRim + v);
    float3 hBack = normalize(lBack + v);
    float ndlK = saturate(dot(n, lKey));
    float ndlR = saturate(dot(n, lRim));
    float ndlB = saturate(dot(n, lBack));
    float3 fres = f0 + (1.0 - f0) * pow(max(1.0 - ndv, 0.0), 5.0);

    float sK = pow(max(saturate(dot(n, hKey)), 0.0), min(specExp, 140.0)) * specNorm;
    float sR = pow(max(saturate(dot(n, hRim)), 0.0), min(specExp * 0.8, 110.0)) * specNorm;
    float sB = pow(max(saturate(dot(n, hBack)), 0.0), min(specExp * 0.6, 80.0)) * specNorm;

    float3 lit = diff * (hemi * 0.55 + cKey * ndlK * 0.65 + cRim * ndlR * 0.35 + cBack * ndlB * 0.25);
    lit += fres * (cKey * sK * ndlK + cRim * sR * ndlR * 0.8 + cBack * sB * ndlB * 0.5);
    lit += fres * hemi * (0.55 * (1.0 - rough * 0.65));
    return lit * lerp(0.55, 1.0, ao);
}
)HLSL" R"HLSL(
// midnight-shell-v1: during the burst the crystal keeps only its outer rim (hollow shell)
static const float MN_SHELL_INNER = 0.80; // higher = thinner shell
static const float MN_HEART_R[64] = {
    1.971, 2.139, 2.336, 2.494, 2.696, 2.750, 2.833, 2.900,
    2.997, 3.037, 3.051, 3.055, 3.041, 3.037, 3.017, 3.026,
    3.058, 2.999, 2.970, 2.919, 2.894, 2.881, 2.855, 2.856,
    2.886, 2.869, 2.880, 2.918, 2.987, 3.024, 3.090, 3.190,
    3.329, 3.190, 3.090, 3.024, 2.987, 2.918, 2.880, 2.869,
    2.886, 2.856, 2.855, 2.881, 2.894, 2.919, 2.970, 2.999,
    3.058, 3.026, 3.017, 3.037, 3.041, 3.055, 3.051, 3.037,
    2.997, 2.900, 2.833, 2.750, 2.696, 2.494, 2.336, 2.139
};
float mn_shell_radius(float3 pb) {
    float2 d = float2(pb.x - (-0.4692), pb.z);
    float a = frac(atan2(d.x, d.y) / 6.2831853) * 64.0;
    int k = (int)a;
    float edge = lerp(MN_HEART_R[k & 63], MN_HEART_R[(k + 1) & 63], frac(a));
    return length(d) / edge;
}
)HLSL" R"HLSL(
// midnight-aura-v1: 6th kill onward. Blacks become royal purple, violet cracks pulse, black smoke rises.
static const float MN_AURA_DARK = 0.92;  // smoke opacity
float3 mn_void_purple(float3 c, float3 pb, float fres, float pid) {
    float t = sqrt(saturate(dot(c, float3(0.2126, 0.7152, 0.0722))));
    float3 p = lerp(float3(0.022, 0.001, 0.062), float3(0.130, 0.012, 0.340), saturate(t / 0.55));
    p = lerp(p, float3(0.450, 0.140, 0.880), saturate((t - 0.55) / 0.25));
    p = lerp(p, float3(0.950, 0.820, 1.000), saturate((t - 0.80) / 0.20));
    float time = skinState.w;
    float pulse = 0.65 + 0.35 * sin(time * 2.4);
    p *= 1.35; // frame and glass: lighter than the heart, so the shapes stay readable
    p += float3(0.42, 0.06, 0.95) * fres * (0.45 + 0.35 * pulse);
    return p;
}
// The heart itself from the 6th kill: the original wave art in purple, a slow vortex and a glowing core.
static const float MN_HEART_SWIRL = 1.00; // strength of the moving nebula (0 = wave art only)
float3 mn_void_heart(float3 pb, float2 buv) {
    float time = skinState.w;
    float2 d = float2(pb.x + 0.47, pb.z);
    float r = length(d);
    // twist more near the middle and keep turning
    float ang = 1.6 * exp(-r * 0.7) - time * 0.35;
    float2 sp = float2(d.x * cos(ang) - d.y * sin(ang), d.x * sin(ang) + d.y * cos(ang));
    float3 q = float3(sp * 1.1, time * 0.12);
    float w = mn_fbm3_val(q * 1.3 + 5.0, 3);
    float n = mn_fbm3_val(q + w * 1.8, 4);
    float ribbon = pow(saturate(1.0 - abs(n - 0.5) * 6.0), 3.0) * MN_HEART_SWIRL;
    // original art, gently rippled so it stays recognisable
    float2 ripple = float2(n - 0.5, w - 0.5) * 0.018 * MN_HEART_SWIRL;
    float3 art = glowMap.Sample(materialSampler, mn_to_dx_uv(buv + ripple)).rgb;
    float detail = smoothstep(0.02, 0.60, dot(art, float3(0.3, 0.6, 0.1)));
    float3 c = lerp(float3(0.012, 0.000, 0.045), float3(0.200, 0.015, 0.520), saturate(detail * 1.6));
    c = lerp(c, float3(0.620, 0.240, 1.000), saturate(detail * 1.6 - 0.7));
    c = lerp(c, float3(0.960, 0.850, 1.000), saturate(detail * 2.2 - 1.55));
    c += float3(0.550, 0.060, 0.900) * ribbon * 0.55 * saturate(n * 1.6);
    float beat = 0.75 + 0.25 * sin(time * 2.4);
    c += float3(0.750, 0.250, 1.000) * exp(-r * r * 1.1) * beat * 0.85;
    // twinkling stars
    float2 cell = d * 4.5;
    float3 h = mn_hash33(float3(floor(cell), 3.0));
    float star = step(0.80, h.z) * (1.0 - smoothstep(0.02, 0.13, length(frac(cell) - (0.2 + 0.6 * h.xy))));
    c += float3(0.900, 0.750, 1.000) * star * pow(0.5 + 0.5 * sin(time * 3.0 + h.x * 40.0), 3.0);
    return c;
}
float4 midnight_aura(float2 q) {
    // q is in mesh units around the heart centre; the heart is about 1.9 units in radius
    float2 h = q / (1.9 * MN_AURA_SIZE);
    float time = skinState.w;
    float burst = skinState.y;
    float3 flow = float3(h.x * 2.1, h.y * 1.5 - time * 1.15, time * 0.22);
    flow.x += (mn_noise3_val(flow * 0.9) - 0.5) * 1.1;
    float n = mn_fbm3_val(flow, 4);
    float2 shaped = float2(h.x * (1.0 + 0.30 * saturate(h.y)), h.y * (h.y > 0.0 ? 0.55 : 0.95));
    float d = length(shaped) - (n - 0.5) * (1.3 + 1.1 * saturate(h.y)) - burst * 0.35;
    float smoke = 1.0 - smoothstep(0.75, 1.65, d);
    float rim = exp(-pow((smoke - 0.22) / 0.13, 2.0));
    // small violet embers drifting up
    float2 cell = float2(h.x * 6.0 + sin(h.y * 3.0 + time) * 0.35, h.y * 6.0 - time * 2.6);
    float3 r = mn_hash33(float3(floor(cell), 7.0));
    float ember = step(0.86, r.z) * (1.0 - smoothstep(0.04, 0.16, length(frac(cell) - (0.25 + 0.5 * r.xy))));
    ember *= (1.0 - smoothstep(1.2, 2.0, length(shaped)));
    float edge = (1.0 - smoothstep(1.55, 2.0, abs(h.x))) * smoothstep(-2.0, -1.5, h.y) * (1.0 - smoothstep(2.2, 2.9, h.y));
    float3 col = float3(0.004, 0.000, 0.010);
    col = lerp(col, float3(0.300, 0.030, 0.720), saturate(rim * 0.85 + burst * smoke * 0.5));
    col = lerp(col, float3(0.800, 0.450, 1.000), ember);
    float alpha = max(max(smoke * MN_AURA_DARK, rim * 0.50), ember) * edge;
    clip(alpha - 0.004);
    return float4(srgb(col), saturate(alpha));
}
float4 midnight_shade(Pixel i, float4 color, float3 n, float3 orm, float3 glow, float roughness, float metalness, float3 v) {
    float pid = skinState.y;
    float obs = skinAction.w;
    float crimFlash = skinShots.w;
    float rebFlash = skinEvent.w;
    float ndv = saturate(dot(n, v));
    float fres = pow(max(1.0 - ndv, 0.0), 3.0);

    float3 lKey  = normalize(lightingFlags.x > 0.5 ? sunDirection.xyz : float3(-0.55, 0.72, 0.42));
    float3 cKey  = lightingFlags.x > 0.5 ? max(sunColor.rgb, float3(0.9, 0.9, 0.95)) : float3(1.55, 1.52, 1.48);
    float3 lRim  = normalize(float3(0.75, 0.25, -0.60));
    float3 cRim  = float3(0.95, 1.02, 1.22);
    float3 lBack = normalize(float3(-0.35, -0.80, 0.45));
    float3 cBack = float3(0.55, 0.60, 0.72);
    float3 hemi  = lightingFlags.x > 0.5 ? lerp(skyLight.rgb * 0.55, skyLight.rgb * 1.15, saturate(n.y * 0.5 + 0.5))
                                         : lerp(float3(0.20, 0.22, 0.27), float3(0.62, 0.66, 0.74), saturate(n.y * 0.5 + 0.5));

    float3 pb = mn_to_blend_pos(i.localPos);
    float3 nb = mn_to_blend_nrm(i.localNrm);
    float2 buv = mn_blend_uv(pb);
    float projFront = saturate((-nb.y - 0.03) / 0.22) * 0.92;
    float projBack  = saturate(( nb.y - 0.03) / 0.22) * 0.74;
    float projW = max(projFront, projBack);

    float3 rgb = float3(0.0, 0.0, 0.0);
    float outAlpha = 1.0;

    bool shattered = (skinState.z >= 147.0 && skinState.z < 205.0);

    if (shattered && pid > 1.5 && pid < 2.5) {
        // hollow shell left behind after the burst: clear silver crystal rim
        float3 shell = mn_pbr_metal(float3(0.50, 0.55, 0.64), n, v, 0.20, 0.85, orm.r,
                                    lKey, cKey, lRim, cRim, lBack, cBack, hemi);
        float glint = pow(max(saturate(dot(n, normalize(lKey + v))), 0.0), 120.0);
        rgb = shell + float3(0.85, 0.90, 1.0) * (glint + fres * 0.30) + float3(1.0, 0.12, 0.10) * crimFlash * 0.65;
    } else if (pid > 4.5 && pid < 5.5) {
        // FX_shard: exact waves_clean rest-position lookup + crimson shard ramp + glossy red highlight
        float u = saturate(skinEvent.z);
        float3 wCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv)).rgb;
        float lum = dot(wCol, float3(0.3, 0.6, 0.1));
        float nNrm = mn_noise3_val(nb * 2.2);
        float fac = saturate(lum * 0.6 + (nNrm - 0.5) * 2.4);
        float3 shardCol = mn_shard_ramp(fac);
        float3 h1 = normalize(lKey + v);
        float3 h2 = normalize(lRim + v);
        float gloss = pow(max(saturate(dot(n, h1)), 0.0), 96.0) * 1.1 + pow(max(saturate(dot(n, h2)), 0.0), 64.0) * 0.6;
        rgb = shardCol + float3(1.0, 0.25, 0.25) * (gloss + fres * 0.35);
        rgb += float3(1.0, 0.12, 0.10) * crimFlash * 0.8;
        outAlpha = saturate(1.0 - smoothstep(0.72, 1.0, u));
    } else if (pid > 2.5 && pid < 3.5) {
        // Mat_Waves: pure projected waves_clean.png with HeartState.Warp + HeartState.Color
        float2 warp; float3 n0S, tVec;
        mn_heart_warp_and_flow(pb, warp, n0S, tVec);
        float3 wCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv + warp)).rgb;
        float fillOut, crackOut, coreOut;
        rgb = mn_heart_state(pb, wCol, n0S, tVec, fillOut, crackOut, coreOut);
        rgb += float3(1.0, 0.10, 0.10) * crimFlash * 0.55 + float3(0.35, 0.25, 0.65) * rebFlash * 0.45;
        outAlpha = 1.0;
    } else if ((pid > 1.5 && pid < 2.5) || pid > 6.5) {
        // Mat_Crystal_*: HeartProj (waves_clean + HeartState blended over HeartState-tinted crystal PBR)
        float2 warp; float3 n0S, tVec;
        mn_heart_warp_and_flow(pb, warp, n0S, tVec);
        if (pid > 6.5) warp = float2(0.0, 0.0);
        float3 wCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv + warp)).rgb;
        float fillOut, crackOut, coreOut;
        float3 projCol = mn_heart_state(pb, wCol, n0S, tVec, fillOut, crackOut, coreOut);
        float fDummy, cDummy, kDummy;
        float3 baseTinted = mn_heart_state(pb, color.rgb, n0S, tVec, fDummy, cDummy, kDummy);
        float3 crystalPbr = mn_pbr_metal(baseTinted, n, v, max(roughness * 0.45, 0.06), metalness * 0.35, orm.r,
                                         lKey, cKey, lRim, cRim, lBack, cBack, hemi);
        if (pid > 6.5) projCol = lerp(projCol, wCol, obs);
        // same blend on every facet of the heart, so tilted facets no longer make a patchwork
        rgb = lerp(crystalPbr, projCol, pid < 2.5 ? 0.88 : projW);
        float3 h1 = normalize(lKey + v);
        float3 h2 = normalize(lRim + v);
        float spark = pow(max(saturate(dot(n, h1)), 0.0), 120.0) * 1.05 + pow(max(saturate(dot(n, h2)), 0.0), 84.0) * 0.55;
        float3 sparkTint = lerp(lerp(float3(0.92, 0.96, 1.0), float3(1.0, 0.45, 0.45), fillOut), float3(0.80, 0.72, 0.96), obs);
        rgb += spark * sparkTint * (0.55 + 0.45 * fres) * 0.45;
        rgb += lerp(float3(0.65, 0.80, 1.0), float3(1.0, 0.18, 0.16), fillOut) * fres * 0.24 * (1.0 - obs);
        rgb += float3(0.45, 0.36, 0.68) * fres * 0.22 * obs;
        rgb += float3(1.0, 0.12, 0.10) * crimFlash * 0.65 + float3(0.38, 0.28, 0.70) * rebFlash * 0.55;
        outAlpha = max(color.a, 0.96);
    } else if (pid > 3.5 && pid < 4.5) {
        // Mat_Heart_Pane (glass): clear glossy pane with subtle HeartState tint & crisp speculars
        float2 warp; float3 n0S, tVec;
        mn_heart_warp_and_flow(pb, warp, n0S, tVec);
        float fillOut, crackOut, coreOut;
        float3 paneTint = mn_heart_state(pb, float3(0.95, 0.97, 1.0), n0S, tVec, fillOut, crackOut, coreOut);
        float3 h1 = normalize(lKey + v);
        float3 h2 = normalize(lRim + v);
        float spec = pow(max(saturate(dot(n, h1)), 0.0), 160.0) * 1.4 + pow(max(saturate(dot(n, h2)), 0.0), 96.0) * 0.7;
        rgb = paneTint * (0.14 + 0.26 * fres) + lerp(float3(0.92, 0.96, 1.0), paneTint, 0.4) * spec;
        rgb += float3(1.0, 0.14, 0.12) * crimFlash * 0.4 + float3(0.45, 0.35, 0.80) * rebFlash * 0.35;
        outAlpha = saturate(0.14 + fres * 0.42 + spec * 0.35 + obs * 0.10);
    } else {
        // clasp (0), bezel (1), heart_bezel (6): exact RefProjection (ref_image.png) over metallic PBR
        float3 refCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv)).rgb;
        float3 metalPbr = mn_pbr_metal(color.rgb, n, v, max(roughness, 0.16), max(metalness, 0.75), orm.r,
                                       lKey, cKey, lRim, cRim, lBack, cBack, hemi);
        rgb = lerp(metalPbr, refCol, projW);
        float3 h1 = normalize(lKey + v);
        float3 h2 = normalize(lRim + v);
        float coat = pow(max(saturate(dot(n, h1)), 0.0), 72.0) * 0.28 + pow(max(saturate(dot(n, h2)), 0.0), 48.0) * 0.16;
        rgb += float3(0.92, 0.95, 1.0) * coat + hemi * fres * 0.12;
        if (!shattered && pid > 0.5 && (skinAction.x > -3.5 || obs > 0.5)) {
            float cGlow = saturate((skinAction.x + 3.5) / 6.0) * 0.12 * (1.0 - obs) + obs * 0.08;
            float zCaustic = mn_map_smooth(pb.z, -0.2, -1.6);
            if (zCaustic > 0.01 && cGlow > 0.005) {
                float3 cp = pb + float3(skinTimes.w * 0.4, 0.0, skinTimes.w * 0.7);
                float cv = mn_map_smooth(mn_voronoi3_edge(cp * 2.2), 0.12, 0.0);
                rgb += float3(1.0, 0.01, 0.01) * (cv * zCaustic * cGlow);
            }
        }
        rgb += float3(1.0, 0.08, 0.06) * (crimFlash * 0.35 * fres) + float3(0.35, 0.25, 0.65) * (rebFlash * 0.25 * fres);
        outAlpha = 1.0;
    }

    // 6th kill onward: everything, blacks included, turns purple
    if (obs > 0.001) {
        float3 voidCol = mn_void_purple(rgb, pb, fres, pid);
        if (pid > 1.5 && pid < 3.5)
            voidCol = mn_void_heart(pb, buv) + float3(0.42, 0.06, 0.95) * fres * 0.5;
        rgb = lerp(rgb, voidCol, saturate(obs));
    }
    return float4(srgb(saturate(rgb)), outAlpha);
}
)HLSL" R"HLSL(
float4 midnight_emissive(Pixel i) {
    float pid = skinState.y;
    float f = skinState.z;
    bool mnIsShard = (pid > 4.5 && pid < 5.5);
    bool mnIsHeart = (pid > 0.5 && !mnIsShard);
    bool mnShattered = (f >= 147.0 && f < 205.0);
    if ((mnIsShard && !mnShattered) || (mnShattered && (pid > 1.5 && pid < 4.5 || pid > 6.5))) clip(-1.0);
    if (pid < 1.5 || pid > 5.5) return float4(0.0, 0.0, 0.0, 0.0);

    float3 pb = mn_to_blend_pos(i.localPos);
    float2 buv = mn_blend_uv(pb);
    if (mnIsShard) {
        float u = saturate(skinEvent.z);
        float3 wCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv)).rgb;
        float lum = dot(wCol, float3(0.3, 0.6, 0.1));
        float3 sc = mn_shard_ramp(saturate(lum * 0.8 + 0.25));
        float fade = saturate(1.0 - smoothstep(0.68, 1.0, u));
        return float4(sc * (0.85 * fade), 0.0);
    }
    if (pid > 1.5 && pid < 3.5) {
        float2 warp; float3 n0S, tVec;
        mn_heart_warp_and_flow(pb, warp, n0S, tVec);
        float3 wCol = glowMap.Sample(materialSampler, mn_to_dx_uv(buv + warp)).rgb;
        float fillOut, crackOut, coreOut;
        float3 hs = mn_heart_state(pb, wCol, n0S, tVec, fillOut, crackOut, coreOut);
        // Match Blender Composite_6Kill Glare threshold (~1.05) so bloom hits crimson cracks, core & flashes
        float3 hdr = max(hs - float3(1.02, 1.02, 1.02), float3(0.0, 0.0, 0.0)) * 0.65;
        hdr += float3(1.0, 0.05, 0.06) * (crackOut * 0.55) + float3(0.45, 0.05, 1.0) * (coreOut * 0.45);
        hdr += float3(1.0, 0.10, 0.08) * (skinShots.w * 0.60) + float3(0.35, 0.25, 0.65) * (skinEvent.w * 0.45);
        return float4(hdr, 0.0);
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}
)HLSL" R"HLSL(float4 ps_main(Pixel i) : SV_Target {
    if (skinState.x < -1.5) return midnight_aura(i.localPos.xy);
    if (skinState.x < -0.5) {
        bool mnIsShard = (skinState.y > 4.5 && skinState.y < 5.5);
        bool mnIsHeart = (skinState.y > 0.5 && !mnIsShard);
        bool mnShattered = (skinState.z >= 147.0 && skinState.z < 205.0);
        if ((mnIsShard && !mnShattered) || (mnShattered && (skinState.y > 2.5 && skinState.y < 4.5 || skinState.y > 6.5))) clip(-1.0);
        if (mnShattered && skinState.y > 1.5 && skinState.y < 2.5) {
            clip(mn_shell_radius(mn_to_blend_pos(i.localPos)) - MN_SHELL_INNER);
        }
    }
#ifdef SKIN_OVERRIDE
    if (skinState.x > 0.) {
        float4 result;
        if (skinOverride(i, result)) return result;
    }
#endif
    if (armMaskInfo.w > .5) {
        return float4(srgb(emissive.rgb), tint.a);
    }
    if (midasMode.x > 1.5) {
        float4 base = colorMap.Sample(materialSampler, i.uv);
        float alpha = tint.a * midasMode.w;
        float3 rgb = tint.rgb;
        if (midasMode.x < 2.5) {
            float lineMask = base.a;
            float core = smoothstep(0.32, 0.84, lineMask);
            float2 dx = ddx(i.uv) * 0.85;
            float2 dy = ddy(i.uv) * 0.85;
            float halo = 0.25 * (
                colorMap.Sample(materialSampler, i.uv - dx).a + colorMap.Sample(materialSampler, i.uv + dx).a +
                colorMap.Sample(materialSampler, i.uv - dy).a + colorMap.Sample(materialSampler, i.uv + dy).a
            );
            rgb = lerp(float3(1.0, 0.57, 0.22), float3(1.0, 0.94, 0.79), core);
            alpha *= min(1.0, 1.4 * core + 0.17 * halo);
        } else if (midasMode.x < 3.5) {
            float movingMain = iridescenceMask.Sample(materialSampler, frac(i.uv * midasParams.zw + midasParams.xy * midasScroll.y)).r;
            float movingNoise = iridescenceGradient.Sample(materialSampler, frac(i.uv * midasNoiseP.zw + midasNoiseP.xy * midasScroll.y)).r;
            float glowMaskVal = max(base.r, base.g);
            rgb = tint.rgb * glowMaskVal * lerp(0.35, 1.0, pow(max(movingMain, 0.0), midasMode.y));
            alpha *= lerp(1.0, movingNoise, saturate(abs(midasMode.z) / 6.0));
        } else {
            float lineReveal = midasScroll.x <= 0.0 ? 1.0 : smoothstep(midasScroll.x - 0.05, midasScroll.x + 0.05, i.uv.x);
            float shimmer = iridescenceMask.Sample(materialSampler, frac(i.uv * midasParams.zw + midasParams.xy * midasScroll.y)).r;
            rgb = tint.rgb * base.rgb;
            alpha *= base.a * lineReveal * lerp(0.7, 1.0, shimmer);
)HLSL" R"HLSL(        }
        return float4(srgb(rgb), saturate(alpha));
    }
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
    if (reconCamo.x > 0.5 && reconCamo.x < 1.5) {
        float rcUpperMask = smoothstep(reconCamo.y, reconCamo.z, i.localPos.z);
        float3 rcNative = glowMap.Sample(materialSampler, i.uv).rgb;
        float rcNativeLight = dot(rcNative, float3(0.2126, 0.7152, 0.0722));
        float3 rcCharcoal = saturate(rcNativeLight * 0.22 + 0.008) * float3(0.97, 0.985, 1.0);
        color.rgb = lerp(color.rgb, rcCharcoal, rcUpperMask);
    } else if (reconCamo.x > 1.5 && reconCamo.x < 2.5) {
        float3 rcP = i.localPos * 0.061 + reconOffset.xyz;
        rcP += 0.11 * sin(rcP.zxy * 2.7 + float3(0.7, 2.1, 4.3));
        float3 rcWeights = pow(abs(normalize(i.localNrm)), float3(6.0, 6.0, 6.0));
        rcWeights /= max(0.001, rcWeights.x + rcWeights.y + rcWeights.z);
        float3 rcPattern = glowMap.Sample(materialSampler, frac(rcP.yz)).rgb * rcWeights.x
                         + glowMap.Sample(materialSampler, frac(rcP.xz)).rgb * rcWeights.y
                         + glowMap.Sample(materialSampler, frac(rcP.xy)).rgb * rcWeights.z;
        float rcLight = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
        float rcMask = smoothstep(0.012, 0.065, rcLight);
        float3 rcPaint = rcPattern * clamp(pow(max(rcLight, 0.001), 0.32) * 1.5, 0.38, 1.15);
        color.rgb = lerp(color.rgb, rcPaint, rcMask);
    } else if (reconCamo.x > 2.5) {
        float tourGoldMask = smoothstep(0.01, 0.12, color.r - color.b) * smoothstep(0.0, 0.06, color.g - color.b);
        color.rgb = lerp(color.rgb, pow(max(color.rgb, 0.0), 0.82) * float3(1.12, 1.07, 0.9), tourGoldMask);
    }
    if (glowMask.x > 2.5) {
        color.a *= iridescenceMask.Sample(materialSampler, i.uv).g;
    }
#ifndef OPAQUE_SURFACE
    clip(color.a - emissive.w);
#endif
    if (sweepNow.x > .5) color.a = sweep_amount(i.localPos);
    color.rgb = glowMask.w + (1.0 - glowMask.w) * pow(max(color.rgb, 0), surface.x);
    if (glowMask.y > .5 && glowMask.y < 1.5) {
        color.rgb = pow(max(color.rgb, 0), .75) * float3(1.12, 1.05, .99);
    }
    float mask = sample_arm_mask(i.uv);
    if (armTint.w > 0 && armMaskInfo.y <= 0) {
        color.rgb = lerp(color.rgb, color.rgb * armTint.rgb * 1.4, .45);
    }
    float3 n = sample_normal(i);
    float4 ormSpecular = ormMap.Sample(materialSampler, i.uv);
    float3 orm = ormSpecular.rgb;
    float3 glow = glowMap.Sample(materialSampler, i.uv).rgb;
    if (reconCamo.x > 0.5 && reconCamo.x < 2.5) {
        glow = float3(0, 0, 0);
    }
    if (surface.w > .5) {
        orm = float3(glow.r, orm.g, orm.r);
        glow = color.rgb * glow.g;
    } else if (kuronami.x > .5) {
        float ao = (kuronami.x > 5.5 && kuronami.x < 7.5) ? 1.0 : glow.r;
        orm = float3(ao, orm.g, orm.r);
    }
    if (iridescence.w > 1.5) {
        color.rgb = saturate(color.rgb + iridescence.z * blend_iridescence_grad(n, i.p));
    } else if (iridescence.z > 0) {
        // 1P_Iridescence3, recovered from SM5 bytecode: the gradient is read on its diagonal at
        // the facing term plus the albedo red times Diffuse Offset, and blended over the albedo by
        // saturate(AEM.b ^ Contrast * Intensity).
        float facing = saturate(dot(n, -normalize(i.p)));
        float q = facing + color.r * iridescence.x;
        if (gunLight.x > .5) q += camera_turn() * gunCube.z;
        float3 gradient = iridescenceGradient.Sample(materialSampler, float2(q, q)).rgb;
        float weight = saturate(pow(max(iridescenceMask.Sample(materialSampler, i.uv).r, 0), iridescence.y)
                                * iridescence.z);
        color.rgb = saturate(lerp(color.rgb, gradient, weight));
    }
    float3 gunLit = 0; // the light on a "gunLight" surface, without the light of its own
    float roughness = max(.06, material.z * orm.g);
    float metalness = saturate(material.w * orm.b);
    float3 v = -normalize(i.p);
#ifdef AV_STUDIO_CHANNEL
    if (AV_STUDIO_CHANNEL == 1) return float4(srgb(color.rgb), 1);
    if (AV_STUDIO_CHANNEL == 2) return float4(metalness.xxx, 1);
    if (AV_STUDIO_CHANNEL == 3) return float4(roughness.xxx, 1);
    if (AV_STUDIO_CHANNEL == 4) return float4(orm.rrr, 1);
    if (AV_STUDIO_CHANNEL == 5) return float4(n * .5 + .5, 1);
    if (AV_STUDIO_CHANNEL == 6) return float4(srgb(saturate(emissive.rgb * glow)), 1);
#endif
    if (skinState.x < -0.5) {
        return midnight_shade(i, color, n, orm, glow, roughness, metalness, v);
    }
    float3 champsEmit = float3(0, 0, 0);
    if (champsParams.w > .5) {
        orm.r = glow.r;
        champsEmit = champions_source_emission(i, color.rgb, roughness, metalness, n, v, glow);
    }
    float3 midasBodyEmit = float3(0, 0, 0);
    if (liveMode.x > 3.5) {
        midasBodyEmit = logo_glass(i, n, v, color);
        orm.r = 0; // no light or reflection of the map on top
    } else if (liveMode.x > .5) midasBodyEmit = live_surface(i.uv, n, v, color);
    float midasBodyScale = 1.0;
    if (midasMode.x > .5 && midasMode.x < 1.5) {
        float2 trimDx = ddx(i.uv) * 1.4;
        float2 trimDy = ddy(i.uv) * 1.4;)HLSL" R"HLSL(
        float trim = glow.r;
        float4 trimNeighbors = float4(
            glowMap.Sample(materialSampler, i.uv - trimDx).r,
            glowMap.Sample(materialSampler, i.uv + trimDx).r,
            glowMap.Sample(materialSampler, i.uv - trimDy).r,
            glowMap.Sample(materialSampler, i.uv + trimDy).r
        );
        float trimMin = min(min(trimNeighbors.x, trimNeighbors.y), min(trimNeighbors.z, trimNeighbors.w));
        float trimCore = saturate(trim - trimMin);
        float trimHalo = dot(trimNeighbors, float4(0.25, 0.25, 0.25, 0.25));
        color.rgb *= 1.0 - 0.12 * trim;
        midasBodyScale = 0.045 * trim + 0.18 * trimHalo;
        midasBodyEmit = float3(1.0, 0.82, 0.58) * trimCore * 0.95;
    }
    if (lightingFlags.x > 0) {
        static const float pi = 3.14159265;
        static const float3 luminance = float3(.2126, .7152, .0722);
        float3 diffuseColor = color.rgb * (1 - metalness);
        float3 f0 = lerp(.04, color.rgb, metalness);
        float ndv = saturate(dot(n, v));
        float skyLum = max(dot(skyLight.rgb, luminance), 1e-4);
        float3 diffuseSky = skyLight.rgb * max(1.0, 1.25 / skyLum);
        float worldY = dot(n, skyUp.xyz);
        float3 hemiSky = lerp(diffuseSky * .72, diffuseSky * 1.15, worldY * .5 + .5);
        float3 rgb = diffuseColor * (hemiSky * orm.r / pi);
        rgb += ggx_light(n, v, sunDirection.xyz, ndv, roughness, f0, diffuseColor) *
               sunColor.rgb;
        [loop] for (uint idx = 0; idx < (uint)lightingFlags.y; ++idx) {
            ViewmodelLocalLight local = locals[idx];
            float3 toLight = local.positionRadius.xyz - i.p;
            float d2 = dot(toLight, toLight);
            float3 direction = toLight * rsqrt(max(d2, 1e-8));
            float ratio = d2 * local.positionRadius.w;
            float attenuation = saturate(1 - ratio * ratio);
            attenuation *= attenuation / max(d2, .01);
            if (local.directionOuter.w >= 0) {
                float cone = dot(direction, local.directionOuter.xyz);
                attenuation *= smoothstep(local.directionOuter.w, local.inner.x, cone);
            }
            rgb += ggx_light(n, v, direction, ndv, roughness, f0, diffuseColor) *
                   local.color.rgb * attenuation;
        }
        float3 reflection = reflect(-v, n);
        float reflY = dot(reflection, skyUp.xyz);
        float sky = lerp(.55, 1, saturate(reflY));
        float ground = lerp(.55, .24, saturate(-reflY));
        float sunRefl = pow(saturate(dot(reflection, sunDirection.xyz)), lerp(16, 2, roughness));
        float3 specSky = skyLight.rgb * max(1.0, .65 / skyLum);
        float3 envLight = specSky * (reflY >= 0 ? sky : ground) +
                          sunColor.rgb * (.10 * sunRefl);
        if (midasScroll.z > 0.5) {
            float cs = cos(midasScroll.w), sn = sin(midasScroll.w);
            float3 er = float3(reflection.x * cs + reflection.z * sn, reflection.y, -reflection.x * sn + reflection.z * cs);
            float eu = atan2(er.z, er.x) / (2.0 * pi) + 0.5;
            float ev = acos(clamp(er.y, -1.0, 1.0)) / pi;
            envLight = sigilEnv.Sample(materialSampler, float2(eu, ev)).rgb * surface.y;
        }
        // A skin's own env map (studio-steel-v1, Sigil HDR, Midas) is not lit by the map on web.
        float bounce = midasScroll.z > 0.5 ? 1.0
                     : clamp(dot(hemiSky / pi + sunColor.rgb * .15, luminance), .22, 1);
        float3 specEnv = envLight * bounce * orm.r * env_brdf_approx(f0, roughness, ndv) * (1 - step(.5, skyLight.w));
        if (midasMode.x > .5 && midasMode.x < 1.5) {
            float midasLuma = dot(specEnv, luminance);
            float midasHighlight = 0.58 * smoothstep(0.02, 0.22, midasLuma);
            specEnv = lerp(specEnv, midasLuma * float3(0.92, 1.03, 1.2), midasHighlight);
        }
#ifdef AV_STUDIO_CHANNEL
        if (AV_STUDIO_CHANNEL == 7 && gunLight.x < .5) return float4(srgb(saturate(specEnv)), 1);
        if (AV_STUDIO_CHANNEL == 8 && gunLight.x < .5) return float4(srgb(saturate(rgb)), 1);
#endif
        rgb += specEnv;
        if (gunLight.x > .5) {
            GunSurface g = gun_material(i, color, n, v, ormSpecular);
            gunLit = gun_light(g.albedo, g.metalness, g.roughness, g.specular, orm.r, g.n, v);
            rgb = gunLit + g.light * orm.r * gunCube.w;
            color.a = g.alpha;
#ifdef AV_STUDIO_CHANNEL
            return float4(srgb(saturate(rgb)), 1);
#endif
        }
        if (surface.z < .5) {
            if (iridescence.w > 1.5) {
                glow *= blend_iridescence_grad(n, i.p);
            }
            float3 emitTint = armTint.w > 0 ? armTint.rgb : float3(1, 1, 1);
            float3 emitMask = armMaskInfo.y > 0 ? (armTint.w > 0 ? mask.xxx : float3(0, 0, 0)) : emit_mask_glow(i.uv, glow);
            if (glowMask.x > .5 && glowMask.x < 2.5) {
                float m = glowMask.x < 1.5 ? glow.g : color.a;
                emitMask = m.xxx;
)HLSL" R"HLSL(            }
            float3 baseEmit = display_emission(emitTint, emitMask) * midasBodyScale;
        if (kuronami.x > 8.5) {
            float legionTip = smoothstep(61.0, 72.0, i.localPos.x);
            float legionBevel = 1.0 - smoothstep(0.0, 0.96, abs(i.localPos.y));
            float legionFacet = smoothstep(-3.0, 4.6, i.localPos.z);
            float legionGlow = legionTip * (0.085 + 0.14 * legionFacet + 0.94 * legionBevel);
            float3 rawEmit = emissive.rgb * emitTint * legionGlow
                           + float3(0.32, 0.32, 0.32) * (legionTip * pow(legionBevel, 4.0));
        rawEmit *= champsState.x; // aemondir-inspect-glow-v2: blade edge glows only while inspecting
            baseEmit = (rawEmit * (2.51 * rawEmit + 0.03)) / (rawEmit * (2.43 * rawEmit + 0.59) + 0.14);
        }
            if (glowMask.y > 2.5 && glowMask.y < 3.5) {
                baseEmit = soulstrife_emission(n, v, i.uv, baseEmit);
            }
            float3 dEmit = baseEmit + midasBodyEmit + champsEmit + gaia_blue_emission(n, v, i.uv, glow) + fresnel_glow(n, v);
            rgb += dEmit * (gunLight.x > .5 ? gunCube.w : 1);
        }
        if (armTint.w > 0 && armMaskInfo.y <= 0) {
            float armRim = pow(1 - saturate(dot(n, v)), 3);
            rgb += armTint.rgb * armRim * .35;
        }
        if (kuronami.x > .5) {
            rgb = apply_kuronami_after_lighting(rgb, color.rgb, orm.b, i.uv);
        }
        rgb = apply_champions_blade(rgb, i.localPos);
        if (gunLight.x > .5) rgb = gun_film(rgb, gunLit);
        else if (champsRef.w < .5) {
            rgb = aces(rgb);
            float gray = dot(rgb, luminance);
            rgb = lerp(rgb, gray, .08 * smoothstep(.65, 1, gray));
        }
        float brightness = glowMask.z > 0 ? glowMask.z : 1.0;
        #ifdef SKIN_SURFACE
    if (skinState.x > 0.) return skinShade(i, float4(srgb(rgb)*brightness,1));
#endif
        return float4(srgb(rgb) * brightness, color.a);
    }
    float3 l = normalize(float3(.6, 1, .8));
    float3 h = normalize(l - normalize(i.p));
    float nl = saturate(dot(n, l));
    float nv = saturate(dot(n, v));
    float nh = saturate(dot(n, h));
    float a2 = roughness * roughness;
    a2 *= a2;
    float denom = nh * nh * (a2 - 1) + 1;
    float d = a2 / (3.14159265 * denom * denom);
    float k = (roughness + 1) * (roughness + 1) * .125;
    float3 f0 = lerp(float3(.04, .04, .04), color.rgb, metalness);
    float3 f = f0 + (1 - f0) * pow(1 - saturate(dot(v, h)), 5);
    float3 spec = f * d / max(.001, 4 * lerp(nl, 1, k) * lerp(nv, 1, k));
    float3 illumination = .52 * orm.r + .96 * nl * float3(1, .89, .745)
        + .32 * saturate(dot(n, normalize(float3(-.8, .2, -.6)))) * float3(.323, .468, .687);
    float3 diffuse = color.rgb * illumination * (1 - metalness) / 3.14159265;
    float3 environment = f0 * orm.r * surface.y * metalness;
    if (midasScroll.z > 0.5) {
        float3 refl = reflect(-v, n);
        float cs = cos(midasScroll.w), sn = sin(midasScroll.w);
        float3 er = float3(refl.x * cs + refl.z * sn, refl.y, -refl.x * sn + refl.z * cs);
        float eu = atan2(er.z, er.x) / (6.2831853) + 0.5;
        float ev = acos(clamp(er.y, -1.0, 1.0)) / 3.14159265;
        // three.js split-sum (f0 * A + B), as on web: black metal still shows a grey Fresnel sheen.
        environment = env_brdf_approx(f0, roughness, nv) * orm.r *
                      sigilEnv.Sample(materialSampler, float2(eu, ev)).rgb * surface.y;
    }
#ifdef AV_STUDIO_CHANNEL
    if (AV_STUDIO_CHANNEL == 7 && gunLight.x < .5) return float4(srgb(saturate(environment)), 1);
    if (AV_STUDIO_CHANNEL == 8 && gunLight.x < .5) return float4(srgb(saturate(diffuse + spec * nl)), 1);
#endif
    float3 lit = diffuse + spec * nl + environment;
    if (gunLight.x > .5) {
        GunSurface g = gun_material(i, color, n, v, ormSpecular);
        gunLit = gun_light(g.albedo, g.metalness, g.roughness, g.specular, orm.r, g.n, v);
        lit = gunLit + g.light * orm.r * gunCube.w;
        color.a = g.alpha;
#ifdef AV_STUDIO_CHANNEL
        return float4(srgb(saturate(lit)), 1);
#endif
    }
    if (surface.z < .5) {
        if (iridescence.w > 1.5) {
            glow *= blend_iridescence_grad(n, i.p);
        }
        float3 emitTint = armTint.w > 0 ? armTint.rgb : float3(1, 1, 1);
        float3 emitMask = armMaskInfo.y > 0 ? (armTint.w > 0 ? mask.xxx : float3(0, 0, 0)) : emit_mask_glow(i.uv, glow);
        if (glowMask.x > .5 && glowMask.x < 2.5) {
            float m = glowMask.x < 1.5 ? glow.g : color.a;
            emitMask = m.xxx;
        }
        float3 baseEmit = display_emission(emitTint, emitMask) * midasBodyScale;
        if (kuronami.x > 8.5) {
            float legionTip = smoothstep(61.0, 72.0, i.localPos.x);
            float legionBevel = 1.0 - smoothstep(0.0, 0.96, abs(i.localPos.y));
            float legionFacet = smoothstep(-3.0, 4.6, i.localPos.z);
            float legionGlow = legionTip * (0.085 + 0.14 * legionFacet + 0.94 * legionBevel);
            float3 rawEmit = emissive.rgb * emitTint * legionGlow
                           + float3(0.32, 0.32, 0.32) * (legionTip * pow(legionBevel, 4.0));
        rawEmit *= champsState.x; // aemondir-inspect-glow-v2: blade edge glows only while inspecting
            baseEmit = (rawEmit * (2.51 * rawEmit + 0.03)) / (rawEmit * (2.43 * rawEmit + 0.59) + 0.14);
        }
        if (glowMask.y > 2.5 && glowMask.y < 3.5) {
            baseEmit = soulstrife_emission(n, v, i.uv, baseEmit);
        }
        float3 ownLight = baseEmit + midasBodyEmit + champsEmit + gaia_blue_emission(n, v, i.uv, glow) + fresnel_glow(n, v);
        lit += ownLight * (gunLight.x > .5 ? gunCube.w : 1);
    }
    if (armTint.w > 0 && armMaskInfo.y <= 0) {
        float armRim = pow(1 - saturate(dot(n, v)), 3);
        lit += armTint.rgb * armRim * .35;
    }
    lit = apply_kuronami_after_lighting(lit, color.rgb, orm.b, i.uv);
    lit = apply_champions_blade(lit, i.localPos);
    if (gunLight.x > .5) lit = gun_film(lit, gunLit);
    float brightness = glowMask.z > 0 ? glowMask.z : 1.0;
    if (liveMode.x > 2.5) {
        // Glass: the game mixes before the picture is encoded, this target holds the encoded picture. The share of
        // what is behind is encoded as well, or everything seen through dark glass is far too dark.
        float cover = 1 - pow(saturate(1 - color.a), 1 / 2.2);
        lit = srgb(lit * color.a) / max(cover, 1e-3);
        return float4(saturate(lit * brightness), cover);
    }
    #ifdef SKIN_SURFACE
    if (skinState.x > 0.) return skinShade(i, float4(srgb(lit)*brightness,1));
#endif
    return float4(srgb(lit) * brightness, color.a);
}

float4 ps_emissive(Pixel i) : SV_Target {
    if (skinState.x < -0.5) return midnight_emissive(i);
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
    if (reconCamo.x > 0.5 && reconCamo.x < 1.5) {
        float rcUpperMask = smoothstep(reconCamo.y, reconCamo.z, i.localPos.z);
        float3 rcNative = glowMap.Sample(materialSampler, i.uv).rgb;
        float rcNativeLight = dot(rcNative, float3(0.2126, 0.7152, 0.0722));
        float3 rcCharcoal = saturate(rcNativeLight * 0.22 + 0.008) * float3(0.97, 0.985, 1.0);
        color.rgb = lerp(color.rgb, rcCharcoal, rcUpperMask);
    } else if (reconCamo.x > 1.5 && reconCamo.x < 2.5) {
        float3 rcP = i.localPos * 0.061 + reconOffset.xyz;
        rcP += 0.11 * sin(rcP.zxy * 2.7 + float3(0.7, 2.1, 4.3));
        float3 rcWeights = pow(abs(normalize(i.localNrm)), float3(6.0, 6.0, 6.0));
        rcWeights /= max(0.001, rcWeights.x + rcWeights.y + rcWeights.z);
        float3 rcPattern = glowMap.Sample(materialSampler, frac(rcP.yz)).rgb * rcWeights.x
                         + glowMap.Sample(materialSampler, frac(rcP.xz)).rgb * rcWeights.y
                         + glowMap.Sample(materialSampler, frac(rcP.xy)).rgb * rcWeights.z;
        float rcLight = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
        float rcMask = smoothstep(0.012, 0.065, rcLight);
        float3 rcPaint = rcPattern * clamp(pow(max(rcLight, 0.001), 0.32) * 1.5, 0.38, 1.15);
        color.rgb = lerp(color.rgb, rcPaint, rcMask);
    } else if (reconCamo.x > 2.5) {
        float tourGoldMask = smoothstep(0.01, 0.12, color.r - color.b) * smoothstep(0.0, 0.06, color.g - color.b);
        color.rgb = lerp(color.rgb, pow(max(color.rgb, 0.0), 0.82) * float3(1.12, 1.07, 0.9), tourGoldMask);
    }
    clip(color.a - emissive.w);
    float3 glow = glowMap.Sample(materialSampler, i.uv).rgb;
    if (reconCamo.x > 0.5 && reconCamo.x < 2.5) {
        glow = float3(0, 0, 0);
    }
    if (surface.w > .5) {
        glow = color.rgb * glow.g;
    }
    float3 n = sample_normal(i);
    if (iridescence.w > 1.5) {
        glow *= blend_iridescence_grad(n, i.p);
    }
    float3 v = -normalize(i.p);
    if (champsParams.w > .5) {
        float r = material.z, m = material.w;
        float3 ce = champions_source_emission(i, color.rgb, r, m, n, v, glow);
        return float4(ce, 0);
    }
    if (liveMode.x > 3.5) return float4(logo_glass(i, n, v, color), 0);
    if (liveMode.x > .5) return float4(live_surface(i.uv, n, v, color), 0);
    if (gunKind.x > .5 && gunKind.x < 10.5) {
        float4 surfaceOf = ormMap.Sample(materialSampler, i.uv);
        return float4(gun_material(i, color, n, v, surfaceOf).light * surfaceOf.r * (gunCube.w > 0 ? gunCube.w : 1), 0);
    }
    float3 emitTint = armTint.a > 0.5 ? armTint.rgb : float3(1, 1, 1);
    float3 emitMask = armMaskInfo.y > 0
        ? (armTint.a > 0.5 ? sample_arm_mask(i.uv).xxx : float3(0, 0, 0))
        : emit_mask_glow(i.uv, glow);
    if (glowMask.x > .5 && glowMask.x < 2.5) {
        float m = glowMask.x < 1.5 ? glow.g : color.a;
        emitMask = m.xxx;
    }
    float3 baseEmit = emissive.rgb * emitTint * emitMask;
    if (kuronami.x > 8.5) {
        float legionTip = smoothstep(61.0, 72.0, i.localPos.x);
        float legionBevel = 1.0 - smoothstep(0.0, 0.96, abs(i.localPos.y));
        float legionFacet = smoothstep(-3.0, 4.6, i.localPos.z);
        float legionGlow = legionTip * (0.085 + 0.14 * legionFacet + 0.94 * legionBevel);
        float3 rawEmit = emissive.rgb * emitTint * legionGlow
                       + float3(0.32, 0.32, 0.32) * (legionTip * pow(legionBevel, 4.0));
        rawEmit *= champsState.x; // aemondir-inspect-glow-v2: blade edge glows only while inspecting
        baseEmit = (rawEmit * (2.51 * rawEmit + 0.03)) / (rawEmit * (2.43 * rawEmit + 0.59) + 0.14);
    }
    if (glowMask.y > 2.5 && glowMask.y < 3.5) {
        baseEmit = soulstrife_emission(n, v, i.uv, baseEmit);
    }
    return float4((baseEmit + gaia_blue_emission(n, v, i.uv, glow) + fresnel_glow(n, v)) * (gunCube.w > 0 ? gunCube.w : 1), 0);
}
)HLSL"
