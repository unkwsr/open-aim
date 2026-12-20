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
Pixel vs_main(Vertex v) {
    float4x4 skin = bones[v.joints.x] * v.weights.x + bones[v.joints.y] * v.weights.y
        + bones[v.joints.z] * v.weights.z + bones[v.joints.w] * v.weights.w;
    Pixel o;
    float3 pos = v.p;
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
float4 ps_main(Pixel i) : SV_Target {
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
