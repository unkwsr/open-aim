R"HLSL(
struct ViewmodelLocalLight {
    float4 positionRadius;
    float4 color;
    float4 directionOuter;
    float4 inner;
};

cbuffer Model : register(b0) {
    float4x4 bones[256];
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
};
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
    if (armMaskInfo.w > .5) {
        float4 baseView = mul(skin, float4(pos, 1));
        float dist = length(baseView.xyz) * 100.0;
        float w = lerp(armTint.x, armTint.y, saturate(dist / max(armTint.z, 1e-4)));
        pos += normalize(v.n) * w;
    }
    o.p = mul(skin, float4(pos, 1)).xyz;
    o.clip = mul(projection, float4(o.p, 1));
    o.n = mul((float3x3)skin, v.n);
    o.t = float4(mul((float3x3)skin, v.tangent.xyz), v.tangent.w);
    o.uv = v.uv;
    o.localPos = v.p;
    o.localNrm = v.n;
    return o;
}

float3 srgb(float3 color) {
    return lerp(12.92 * color, 1.055 * pow(max(color, 0), 1.0 / 2.4) - .055,
                step(.0031308, color));
}

float3 sample_normal(Pixel i) {
    float3 n = normalize(i.n);
    float3 m = normalMap.Sample(materialSampler, i.uv).xyz * 2 - 1;
    m.xy *= material.xy;
    if (dot(i.t.xyz, i.t.xyz) > 1e-10) {
        float3 t = normalize(i.t.xyz);
        n = normalize(t * m.x + cross(n, t) * i.t.w * m.y + n * m.z);
    } else {
        float3 px = ddx(i.p);
        float3 py = ddy(i.p);
        float2 ux = ddx(i.uv);
        float2 uy = ddy(i.uv);
        float3 t = cross(py, n) * ux.x + cross(n, px) * uy.x;
        float3 b = cross(py, n) * ux.y + cross(n, px) * uy.y;
        float length2 = max(dot(t, t), dot(b, b));
        if (length2 > 1e-20)
            n = normalize((t * m.x + b * m.y) * rsqrt(length2) + n * m.z);
    }
    return n;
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
    clip(color.a - emissive.w);
    color.rgb = glowMask.w + (1.0 - glowMask.w) * pow(max(color.rgb, 0), surface.x);
    if (glowMask.y > .5 && glowMask.y < 1.5) {
        color.rgb = pow(max(color.rgb, 0), .75) * float3(1.12, 1.05, .99);
    }
    float mask = sample_arm_mask(i.uv);
    if (armTint.w > 0 && armMaskInfo.y <= 0) {
        color.rgb = lerp(color.rgb, color.rgb * armTint.rgb * 1.4, .45);
    }
    float3 n = sample_normal(i);
    float3 orm = ormMap.Sample(materialSampler, i.uv).rgb;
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
        float3 gradient = iridescenceGradient.Sample(materialSampler, float2(q, q)).rgb;
        float weight = saturate(pow(max(iridescenceMask.Sample(materialSampler, i.uv).r, 0), iridescence.y)
                                * iridescence.z);
        color.rgb = saturate(lerp(color.rgb, gradient, weight));
    }
    float roughness = max(.06, material.z * orm.g);
    float metalness = saturate(material.w * orm.b);
    float3 v = -normalize(i.p);
    if (skinState.x < -0.5) {
        return midnight_shade(i, color, n, orm, glow, roughness, metalness, v);
    }
    float3 champsEmit = float3(0, 0, 0);
    if (champsParams.w > .5) {
        orm.r = glow.r;
        champsEmit = champions_source_emission(i, color.rgb, roughness, metalness, n, v, glow);
    }
    float3 midasBodyEmit = float3(0, 0, 0);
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
        rgb += specEnv;
        if (surface.z < .5) {
            if (iridescence.w > 1.5) {
                glow *= blend_iridescence_grad(n, i.p);
            }
            float3 emitTint = armTint.w > 0 ? armTint.rgb : float3(1, 1, 1);
            float3 emitMask = armMaskInfo.y > 0 ? (armTint.w > 0 ? mask.xxx : float3(0, 0, 0)) : glow;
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
            float3 dEmit = baseEmit + midasBodyEmit + champsEmit + gaia_blue_emission(n, v, i.uv, glow);
            rgb += dEmit;
        }
        if (armTint.w > 0 && armMaskInfo.y <= 0) {
            float armRim = pow(1 - saturate(dot(n, v)), 3);
            rgb += armTint.rgb * armRim * .35;
        }
        if (kuronami.x > .5) {
            rgb = apply_kuronami_after_lighting(rgb, color.rgb, orm.b, i.uv);
        }
        rgb = apply_champions_blade(rgb, i.localPos);
        if (champsRef.w < .5) {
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
    float3 lit = diffuse + spec * nl + environment;
    if (surface.z < .5) {
        if (iridescence.w > 1.5) {
            glow *= blend_iridescence_grad(n, i.p);
        }
        float3 emitTint = armTint.w > 0 ? armTint.rgb : float3(1, 1, 1);
        float3 emitMask = armMaskInfo.y > 0 ? (armTint.w > 0 ? mask.xxx : float3(0, 0, 0)) : glow;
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
        lit += baseEmit + midasBodyEmit + champsEmit + gaia_blue_emission(n, v, i.uv, glow);
    }
    if (armTint.w > 0 && armMaskInfo.y <= 0) {
        float armRim = pow(1 - saturate(dot(n, v)), 3);
        lit += armTint.rgb * armRim * .35;
    }
    lit = apply_kuronami_after_lighting(lit, color.rgb, orm.b, i.uv);
    lit = apply_champions_blade(lit, i.localPos);
    float brightness = glowMask.z > 0 ? glowMask.z : 1.0;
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
    float3 emitTint = armTint.a > 0.5 ? armTint.rgb : float3(1, 1, 1);
    float3 emitMask = armMaskInfo.y > 0
        ? (armTint.a > 0.5 ? sample_arm_mask(i.uv).xxx : float3(0, 0, 0))
        : glow;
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
    return float4(baseEmit + gaia_blue_emission(n, v, i.uv, glow), 0);
}
)HLSL"
