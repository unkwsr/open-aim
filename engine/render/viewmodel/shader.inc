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
    float4 kuronami;  // x: 1 std-steel, 2 blk-steel, 3 std-water, 4 blk-water, 5 shf-w-steel, 6 shf-w-water, 7 shf-b-water
    float4 viewTime;  // x: seconds, for the water seam scroll
    float4 surface;
    float4 iridescence;  // mode 1: diffuse offset, contrast, intensity; mode 2: minU, maxU, sheen
    float4 lightingFlags;  // x = valorant_lighting, y = local_count, z = shadows
    float4 sunDirection;
    float4 sunColor;
    float4 skyLight;
    float4 skyUp;
    row_major float4x4 viewToWorld;
    row_major float4x4 shadowMatrix;
    float4 shadowParams;
    ViewmodelLocalLight locals[4];
    float4 armTint;
    float4 armMaskInfo; // x = channel (0..3), y = mask strength (0 = off)
};
Texture2D colorMap : register(t0);
Texture2D normalMap : register(t1);
Texture2D ormMap : register(t2);
Texture2D glowMap : register(t3);
Texture2D iridescenceMask : register(t4);
Texture2D iridescenceGradient : register(t5);
Texture2D shadowMap : register(t6);
Texture2D armMask : register(t7);
SamplerState materialSampler : register(s0);
SamplerState clampedSampler : register(s1);
SamplerComparisonState shadowSampler : register(s2);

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
};
Pixel vs_main(Vertex v) {
    float4x4 skin = bones[v.joints.x] * v.weights.x + bones[v.joints.y] * v.weights.y
        + bones[v.joints.z] * v.weights.z + bones[v.joints.w] * v.weights.w;
    Pixel o;
    float3 pos = v.p;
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

float sun_shadow(float3 world, float3 worldNormal) {
    if (lightingFlags.z <= 0) {
        return 1;
    }
    float4 p = mul(float4(world + worldNormal * shadowParams.y, 1), shadowMatrix);
    float3 c = p.xyz / p.w;
    float2 uv = c.xy * float2(.5, -.5) + .5;
    if (any(uv < 0) || any(uv > 1) || c.z > 1) {
        return 1;
    }
    float z = c.z + shadowParams.x;
    float sum = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            sum += shadowMap.SampleCmpLevelZero(shadowSampler,
                                                uv + float2(x, y) * shadowParams.z, z);
        }
    }
    return sum / 9;
}

float sample_arm_mask(float2 uv) {
    if (armMaskInfo.y <= 0) {
        return 0;
    }
    float4 m = armMask.Sample(materialSampler, uv);
    int ch = (int)armMaskInfo.x;
    float value = ch == 1 ? m.g : (ch == 2 ? m.b : (ch == 3 ? m.a : m.r));
    return saturate(value * armMaskInfo.y);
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
        float blueSteel = smoothstep(.005, .045, base_rgb.b - base_rgb.r);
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
    } else if (kuronami.x > 5.5) {
        float2 waterUv = frac(uv * .35 + float2(.02, .08) * viewTime.x);
        float foam = glowMap.Sample(materialSampler, waterUv).r;
        float vein = smoothstep(.18, .8, foam);
        float3 glowCol = kuronami.x < 6.5 ? float3(.48, .62, .85) : float3(.06, .10, .16);
        lit += glowCol * (.22 + vein * .9);
    }
    return lit;
}

float3 gaia_blue_emission(float3 n, float3 v, float2 uv, float3 glow) {
    if (glowMask.y < .5) {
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

float4 ps_main(Pixel i) : SV_Target {
    if (armMaskInfo.w > .5) {
        return float4(srgb(emissive.rgb), tint.a);
    }
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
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
    if (surface.w > .5) {
        orm = float3(glow.r, orm.g, orm.r);
        glow = color.rgb * glow.g;
    } else if (kuronami.x > .5) {
        float ao = kuronami.x > 5.5 ? 1.0 : glow.r;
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
    if (lightingFlags.x > 0) {
        static const float pi = 3.14159265;
        static const float3 luminance = float3(.2126, .7152, .0722);
        float3 diffuseColor = color.rgb * (1 - metalness);
        float3 f0 = lerp(.04, color.rgb, metalness);
        float ndv = saturate(dot(n, v));
        float3 worldPos = mul(float4(i.p, 1), viewToWorld).xyz;
        float3 worldNormal = normalize(mul(float4(n, 0), viewToWorld).xyz);
        float shadow = sun_shadow(worldPos, worldNormal);
        float skyLum = max(dot(skyLight.rgb, luminance), 1e-4);
        float3 diffuseSky = skyLight.rgb * max(1.0, 1.25 / skyLum);
        float worldY = dot(n, skyUp.xyz);
        float3 hemiSky = lerp(diffuseSky * .72, diffuseSky * 1.15, worldY * .5 + .5);
        float3 rgb = diffuseColor * (hemiSky * orm.r / pi);
        rgb += ggx_light(n, v, sunDirection.xyz, ndv, roughness, f0, diffuseColor) *
               sunColor.rgb * shadow;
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
        float bounce = clamp(dot(hemiSky / pi + sunColor.rgb * (shadow * .15), luminance),
                             .22, 1);
        rgb += envLight * bounce * orm.r * env_brdf_approx(f0, roughness, ndv) * (1 - step(.5, skyLight.w));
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
            rgb += display_emission(emitTint, emitMask) + gaia_blue_emission(n, v, i.uv, glow);
        }
        if (armTint.w > 0 && armMaskInfo.y <= 0) {
            float armRim = pow(1 - saturate(dot(n, v)), 3);
            rgb += armTint.rgb * armRim * .35;
        }
        if (kuronami.x > .5) {
            rgb = apply_kuronami_after_lighting(rgb, color.rgb, orm.b, i.uv);
        }
        rgb = aces(rgb);
        float gray = dot(rgb, luminance);
        rgb = lerp(rgb, gray, .08 * smoothstep(.65, 1, gray));
        float brightness = glowMask.z > 0 ? glowMask.z : 1.0;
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
        lit += display_emission(emitTint, emitMask) + gaia_blue_emission(n, v, i.uv, glow);
    }
    if (armTint.w > 0 && armMaskInfo.y <= 0) {
        float armRim = pow(1 - saturate(dot(n, v)), 3);
        lit += armTint.rgb * armRim * .35;
    }
    lit = apply_kuronami_after_lighting(lit, color.rgb, orm.b, i.uv);
    float brightness = glowMask.z > 0 ? glowMask.z : 1.0;
    return float4(srgb(lit) * brightness, color.a);
}

float4 ps_emissive(Pixel i) : SV_Target {
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
    clip(color.a - emissive.w);
    float3 glow = glowMap.Sample(materialSampler, i.uv).rgb;
    if (surface.w > .5) {
        glow = color.rgb * glow.g;
    }
    if (iridescence.w > 1.5) {
        float3 n = sample_normal(i);
        glow *= blend_iridescence_grad(n, i.p);
    }
    float3 emitTint = armTint.a > 0.5 ? armTint.rgb : float3(1, 1, 1);
    float3 emitMask = armMaskInfo.y > 0
        ? (armTint.a > 0.5 ? sample_arm_mask(i.uv).xxx : float3(0, 0, 0))
        : glow;
    if (glowMask.x > .5 && glowMask.x < 2.5) {
        float m = glowMask.x < 1.5 ? glow.g : color.a;
        emitMask = m.xxx;
    }
    return float4(emissive.rgb * emitTint * emitMask + gaia_blue_emission(sample_normal(i), -normalize(i.p), i.uv, glow), 0);
}
)HLSL"
