R"(
struct LocalLight {
    float4 positionRadius;
    float4 color;
    float4 directionOuter;
    float4 inner;
};

cbuffer Frame : register(b0) {
    row_major float4x4 viewProjection;
    float4 eye;
    float4 sunDirection;
    float4 sunColor;
    float4 skyLight;
    float4 fog;
    float4 fogParams;
    float4 cameraRight;
    float4 cameraUp;
    float4 cameraForward;
    row_major float4x4 shadowMatrix;
    float4 shadowParams;
    LocalLight lights[14];
    float4 lightingParams;
    float4 skyParams;
    float4 skyTint;
    row_major float4x4 cascadeMatrices[3];
    float4 cascadeSplits;
    float4 cascadeBlends;
    float4 aoProjection;
    float4 aoExtent;
    AgentShadowParams agentShadows;
};

struct Mapping {
    float4 scaleOffset;
    float4 rotationUv;
};

cbuffer Material : register(b1) {
    float4 baseColor;
    float4 emissive;
    float4 surface;
    float4 lightmap;
    uint4 flags;
    Mapping maps[5];
};

Texture2D albedo : register(t0);
Texture2D normals : register(t1);
Texture2D properties : register(t2);
Texture2D occlusion : register(t3);
Texture2D emission : register(t4);
Texture2D bakedIrr : register(t5);
Texture2D bakedSH : register(t6);
Texture2D layerColor : register(t7);
Texture2D layerNormal : register(t8);
Texture2D screenTexture : register(t9);
Texture2D shadowMap : register(t10);
Texture2DArray cascadeMaps : register(t11);
Texture2D<float> aoDepth : register(t12);
Texture2D<float> aoImage : register(t13);
SamplerComparisonState shadowSampler : register(s7);
SamplerState colorSampler : register(s0);
SamplerState normalSampler : register(s1);
SamplerState propertySampler : register(s2);
SamplerState occlusionSampler : register(s3);
SamplerState emissionSampler : register(s4);
SamplerState linearClamp : register(s5);
SamplerState linearWrap : register(s6);

struct Vertex {
    float3 world : POSITION;
    float3 normal : NORMAL;
    float4 tangent : TANGENT;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
    float4 color : COLOR;
    float2 lightUV : TEXCOORD2;
};

struct Pixel {
    float4 position : SV_Position;
    float3 world : POSITION;
    float3 normal : NORMAL;
    float4 tangent : TANGENT;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
    float4 color : COLOR;
    float2 lightUV : TEXCOORD2;
    float depth : TEXCOORD3;
};

Pixel map_vs(Vertex input) {
    Pixel output;
    output.position = mul(float4(input.world, 1), viewProjection);
    output.world = input.world;
    output.normal = input.normal;
    output.tangent = input.tangent;
    output.uv = input.uv;
    output.uv1 = input.uv1;
    output.color = input.color;
    output.lightUV = input.lightUV;
    output.depth = output.position.w;
    return output;
}

float2 uv_for(Pixel input, uint index) {
    Mapping map = maps[index];
    float2 uv = (map.rotationUv.z != 0 ? input.uv1 : input.uv) * map.scaleOffset.xy;
    float c = map.rotationUv.x, s = map.rotationUv.y;
    return float2(c * uv.x - s * uv.y, s * uv.x + c * uv.y) + map.scaleOffset.zw;
}

// openVaim app/site/next/js/BiMsX6Xn.js:4178-4213 (f74986c), b0, bv and _v.
// The original AVIF atlas carries irradiance/K without the packed exponent.
float3 baked_diffuse(float2 uv, float3 worldNormal) {
    float4 irradiance = bakedIrr.Sample(linearClamp, uv);
    float exponent = lightmap.w != 0 ? floor(irradiance.a * 255 + .5) - 255 : 0;
    float3 ue = float3(-worldNormal.z, worldNormal.x, worldNormal.y);
    float3 sh = bakedSH.Sample(linearClamp, uv).rgb * (2 * lightmap.y) - lightmap.y;
    float directional = max(0, dot(sh, ue.yzx) + lightmap.z) / lightmap.z;
    return irradiance.rgb * (lightmap.x * exp2(exponent) * directional);
}

// openVaim app/site/next/js/BiMsX6Xn.js:2201-2221,4164 (f74986c), ACES and cL.
float3 aces(float3 color) {
    color = mul(float3x3(.59719, .35458, .04823, .07600, .90834, .01566,
                        .02840, .13383, .83777), color / .6);
    float3 a = color * (color + .0245786) - .000090537;
    float3 b = color * (color * .983729 + .4329510) + .238081;
    return saturate(mul(float3x3(1.60475, -.53108, -.07367, -.10208, 1.10813, -.00605,
                                 -.00327, -.07276, 1.07602), a / b));
}

float3 srgb(float3 rgb) {
    return lerp(rgb * 12.92, 1.055 * pow(max(rgb, 0), 1 / 2.4) - .055,
                step(.0031308, rgb));
}

float3 mapped_normal(Pixel input, float3 normal, float2 uv, float3 bump) {
    // Derivatives preserve the tangent frame when glTF did not supply tangents
    // and when a texture uses KHR_texture_transform or a different UV set.
    float3 dx = ddx(input.world), dy = ddy(input.world);
    float2 tx = ddx(uv), ty = ddy(uv);
    float3 tangent = cross(dy, normal) * tx.x + cross(normal, dx) * ty.x;
    float3 bitangent = cross(dy, normal) * tx.y + cross(normal, dx) * ty.y;
    float size = max(dot(tangent, tangent), dot(bitangent, bitangent));
    return size > 1e-16
        ? normalize((tangent * bump.x + bitangent * bump.y) * rsqrt(size) + normal * bump.z)
        : normal;
}

float3 surface_normal(Pixel input, float3 normal, float2 uv, float3 bump,
                      float2 scale, float3 rotationUv) {
    float3 tangent = input.tangent.xyz - normal * dot(normal, input.tangent.xyz);
    if (rotationUv.z != 0 || any(abs(scale) < 1e-5) || dot(tangent, tangent) <= .01) {
        return mapped_normal(input, normal, uv, bump);
    }
    tangent = normalize(tangent);
    float3 bitangent = cross(normal, tangent) * input.tangent.w;
    float c = rotationUv.x, s = rotationUv.y;
    float3 u = normalize(tangent * (c / scale.x) - bitangent * (s / scale.y));
    float3 v = normalize(tangent * (s / scale.x) + bitangent * (c / scale.y));
    return normalize(u * bump.x + v * bump.y + normal * bump.z);
}

static const float pi = 3.14159265;
static const float3 luminance = float3(.2126, .7152, .0722);

float3 wall_detail(Pixel input, float3 geometric, inout float3 albedoColor) {
    uint width, height;
    albedo.GetDimensions(width, height);
    float2 texel = 1.0 / float2(width, height);
    float2 uv = uv_for(input, 0);
    float3 west = albedo.Sample(colorSampler, uv - float2(texel.x, 0)).rgb;
    float3 east = albedo.Sample(colorSampler, uv + float2(texel.x, 0)).rgb;
    float3 north = albedo.Sample(colorSampler, uv - float2(0, texel.y)).rgb;
    float3 south = albedo.Sample(colorSampler, uv + float2(0, texel.y)).rgb;
    albedoColor = saturate(albedoColor + .25 *
        clamp(albedoColor - .25 * (west + east + north + south), -.10, .10));
    float2 gradient = float2(dot(east - west, luminance), dot(south - north, luminance));
    gradient /= .20 + abs(gradient);
    return mapped_normal(input, geometric, uv, float3(-.16 * gradient, 1));
}

// openVaim app/site/next/js/BiMsX6Xn.js:4164 (f74986c), UL and three.js PCF directional
// shadows: bias, normal bias and a 3x3 compare filter. Outside the shadow frustum is lit.
float full_map_shadow(float3 world, float3 normal) {
    float4 p = mul(float4(world + normal * shadowParams.y, 1), shadowMatrix);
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

float cascade_shadow(uint index, float3 world, float3 normal) {
    float3 c = mul(float4(world + normal * .03, 1), cascadeMatrices[index]).xyz;
    float2 uv = c.xy * float2(.5, -.5) + .5;
    float cosine = saturate(dot(normal, sunDirection.xyz));
    float slope = sqrt(1 - cosine * cosine) / max(cosine, .2);
    float z = c.z - (.00008 + .00006 * slope);
    static const float2 poisson[25] = {
        float2(0.00, 0.00), float2(-2.44, 0.52), float2(-0.64, -2.36), float2(-0.13, 2.49), float2(2.48, -0.32),
        float2(1.21, -1.86), float2(1.80, 1.55), float2(-1.69, -0.96), float2(-1.13, 1.37), float2(1.20, -0.49),
        float2(0.07, -1.29), float2(0.40, 1.31), float2(-1.38, 0.12), float2(1.13, 0.54), float2(0.92, 2.22),
        float2(2.15, 0.63), float2(1.92, -1.14), float2(0.38, -2.35), float2(-0.88, -0.88), float2(-1.52, -1.86),
        float2(-0.38, 0.77), float2(-2.09, -0.32), float2(-1.06, 2.23), float2(-1.92, 1.60), float2(-0.52, 1.75)
    };
    float sum = 0;
    [unroll] for (uint i = 0; i < 25; ++i) {
        sum += cascadeMaps.SampleCmpLevelZero(shadowSampler,
            float3(uv + poisson[i] * cascadeSplits.w, index), z);
    }
    return sum / 25;
}

float sun_shadow(Pixel input, float3 normal) {
    if (shadowParams.w == 0) {
        return 1;
    }
    if (cascadeSplits.w == 0 || input.depth >= cascadeSplits.z) {
        return full_map_shadow(input.world, normal);
    }
    uint index = input.depth < cascadeSplits.x ? 0 : input.depth < cascadeSplits.y ? 1 : 2;
    float shadow = cascade_shadow(index, input.world, normal);
    if (input.depth > cascadeBlends[index]) {
        float next = index < 2 ? cascade_shadow(min(index + 1, 2), input.world, normal)
                              : full_map_shadow(input.world, normal);
        shadow = lerp(shadow, next, smoothstep(cascadeBlends[index], cascadeSplits[index],
                                             input.depth));
    }
    return shadow;
}

float linear_depth(float depth) {
    return aoProjection.w / (depth + aoProjection.z);
}

float map_ao(Pixel input) {
    if (aoExtent.x == 0 || input.depth >= 60) {
        return 1;
    }
    float2 sampleUV = input.position.xy * aoExtent.zw * aoExtent.xy - .5;
    int2 origin = int2(floor(sampleUV));
    float2 blend = frac(sampleUV);
    float sum = 0, weights = 0;
    [unroll] for (int y = 0; y < 2; ++y) {
        [unroll] for (int x = 0; x < 2; ++x) {
            int2 p = clamp(origin + int2(x, y), int2(0, 0), int2(aoExtent.xy) - 1);
            float raw = aoDepth.Load(int3(p, 0));
            float diff = abs(linear_depth(raw) - input.depth);
            float weight = (x ? blend.x : 1 - blend.x) * (y ? blend.y : 1 - blend.y);
            weight *= raw < 1 ? 1 - smoothstep(.035, .3, diff) : 0;
            sum += weight * aoImage.Load(int3(p, 0));
            weights += weight;
        }
    }
    return weights > .001 ? sum / weights : 1;
}

float3 illuminate(Pixel input, float3 normal, float3 geometric) {
    float3 direct = sunColor.rgb * saturate(dot(normal, sunDirection.xyz)) *
                    sun_shadow(input, geometric);
    [loop] for (uint i = 0; i < (uint)eye.w; ++i) {
        LocalLight light = lights[i];
        float3 toLight = light.positionRadius.xyz - input.world;
        float d2 = dot(toLight, toLight);
        float3 direction = toLight * rsqrt(max(d2, 1e-8));
        float ratio = d2 * light.positionRadius.w;
        float attenuation = saturate(1 - ratio * ratio);
        attenuation *= attenuation / max(d2, .01);
        if (light.directionOuter.w >= 0) {
            float cone = dot(direction, light.directionOuter.xyz);
            attenuation *= smoothstep(light.directionOuter.w, light.inner.x, cone);
        }
        direct += light.color.rgb * (attenuation * saturate(dot(normal, direction)));
    }
    return direct;
}

)"
// Keep each embedded shader literal under the MSVC size limit.
R"(float3 ggx_light(float3 normal, float3 view, float3 direction, float ndv,
                 float roughness, float3 f0, float3 diffuseColor) {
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

float3 env_brdf_approx(float3 f0, float roughness, float ndv) {
    float4 r = roughness * float4(-1, -.0275, -.572, .022) +
               float4(1, .0425, 1.04, -.04);
    float a004 = min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y;
    float2 ab = float2(-1.04, 1.04) * a004 + r.zw;
    return max(0, f0 * ab.x + ab.y);
}

float3 valorant_light(Pixel input, float3 normal, float3 geometric, float3 color, float ao) {
    float roughness = surface.x > .01 ? clamp(surface.x, .25, .96) : .82;
    float metallic = 0;
    if (flags.x & 4) {
        float2 rm = properties.Sample(propertySampler, uv_for(input, 2)).gb * surface.xy;
        roughness = clamp(rm.x, .08, 1);
        metallic = saturate(rm.y);
    }
    float3 diffuseColor = color * (1 - metallic);
    float3 f0 = lerp(.04, color, metallic);
    float3 toEye = eye.xyz - input.world;
    float3 view = toEye * rsqrt(max(dot(toEye, toEye), 1e-8));
    float ndv = saturate(dot(normal, view));
    float3 light = lightmap.x > 0 ? baked_diffuse(input.lightUV, normal) :
        skyLight.rgb * (.5 + .5 * normal.y);
    float3 rgb = diffuseColor * (light * ao / pi);
    rgb += ggx_light(normal, view, sunDirection.xyz, ndv, roughness, f0, diffuseColor) *
           sunColor.rgb * sun_shadow(input, geometric);
    [loop] for (uint i = 0; i < (uint)eye.w; ++i) {
        LocalLight local = lights[i];
        float3 toLight = local.positionRadius.xyz - input.world;
        float d2 = dot(toLight, toLight);
        float3 direction = toLight * rsqrt(max(d2, 1e-8));
        float ratio = d2 * local.positionRadius.w;
        float attenuation = saturate(1 - ratio * ratio);
        attenuation *= attenuation / max(d2, .01);
        if (local.directionOuter.w >= 0) {
            float cone = dot(direction, local.directionOuter.xyz);
            attenuation *= smoothstep(local.directionOuter.w, local.inner.x, cone);
        }
        rgb += ggx_light(normal, view, direction, ndv, roughness, f0, diffuseColor) *
               local.color.rgb * attenuation;
    }
    float3 reflection = reflect(-view, normal);
    float sky = lerp(.55, 1, saturate(reflection.y));
    float ground = lerp(.55, .24, saturate(-reflection.y));
    float sun = pow(saturate(dot(reflection, sunDirection.xyz)), lerp(16, 2, roughness));
    float3 environment = skyLight.rgb * (reflection.y >= 0 ? sky : ground) +
                         sunColor.rgb * (.10 * sun);
    float bounce = clamp(dot(light / pi, luminance), .18, 1);
    return rgb + environment * bounce * ao * env_brdf_approx(f0, roughness, ndv);
}

float4 shade(Pixel input, bool front, bool masked) {
    bool valorant = lightingParams.x != 0;
    float3 sampledAlbedo = 1;
    float4 color = baseColor * input.color;
    if (flags.x & 1) {
        float4 sampled = albedo.Sample(colorSampler, uv_for(input, 0));
        color *= sampled;
        sampledAlbedo = sampled.rgb;
    }
    if (masked) {
        clip(color.a - emissive.w);
    }
    if (flags.y == 2) {
        return float4(lerp(1, color.rgb, color.a), 1);
    }

    float3 face = cross(ddy(input.world), ddx(input.world));
    float3 geometric = dot(input.normal, input.normal) > .01
        ? normalize(input.normal) * (front ? 1 : -1)
        : normalize(face);
    float3 normal = geometric;
    if (flags.x & 2) {
        float2 uv = uv_for(input, 1);
        float3 bump = normals.Sample(normalSampler, uv).xyz * 2 - 1;
        if (flags.x & 32) {
            bump.z = sqrt(saturate(1 - dot(bump.xy, bump.xy)));
        }
        bump.xy *= surface.z;
        normal = valorant
            ? surface_normal(input, geometric, uv, bump, maps[1].scaleOffset.xy, maps[1].rotationUv.xyz)
            : mapped_normal(input, geometric, uv, bump);
    } else if (valorant && (flags.x & 1) && flags.y == 0 && !masked) {
        normal = wall_detail(input, geometric, sampledAlbedo);
        color.rgb = baseColor.rgb * input.color.rgb * sampledAlbedo;
    }
    if (flags.x & 64) {
        float2 uv = input.uv * 4;
        float blend = saturate(1 - input.color.r);
        color.rgb = lerp(color.rgb, layerColor.Sample(linearWrap, uv).rgb, blend);
        float3 bump = layerNormal.Sample(linearWrap, uv).xyz * 2 - 1;
        if (valorant) {
            bump.xy *= surface.z;
        }
        float3 layer = valorant
            ? surface_normal(input, geometric, uv, bump, float2(1, 1), float3(1, 0, 0))
            : mapped_normal(input, geometric, uv, bump);
        normal = normalize(lerp(normal, layer, blend));
    }
    float ao = (flags.x & 8)
        ? lerp(1, occlusion.Sample(occlusionSampler, uv_for(input, 3)).r, surface.w) : 1;
    float3 rgb;
    [branch] if (valorant) {
        rgb = valorant_light(input, normal, geometric, color.rgb, ao);
        if (lightmap.x > 0) {
            rgb += color.rgb * emissive.rgb;
        }
    } else {
        float3 diffuse = color.rgb;
        if (flags.x & 4) {
            float2 rm = properties.Sample(propertySampler, uv_for(input, 2)).gb * surface.xy;
            // Upstream maps use Lambert shading. Keep the packed material properties
            // available for authored PBR materials without changing that map lighting.
            if (flags.z) {
                diffuse *= (1 - rm.y);
                float3 halfAngle = normalize(sunDirection.xyz + normalize(eye.xyz - input.world));
                float spec = pow(saturate(dot(normal, halfAngle)), lerp(128, 2, saturate(rm.x)));
                diffuse += lerp(.04, color.rgb, rm.y) * spec;
            }
        }
        float3 ambient = skyLight.rgb * (.5 + .5 * normal.y);
        float3 light = lightmap.x > 0 ? baked_diffuse(input.lightUV, geometric) : ambient;
        float3 lit = (light * ao + illuminate(input, normal, geometric)) / 3.14159265;
        rgb = diffuse * (lit + (lightmap.x > 0 ? emissive.rgb : 0));
    }
    if (lightmap.x <= 0) {
        float3 glow = emissive.rgb;
        if (flags.x & 16) {
            glow *= emission.Sample(emissionSampler, uv_for(input, 4)).rgb;
        } else if (flags.x & 1) {
            glow *= albedo.Sample(colorSampler, uv_for(input, 0)).rgb;
        }
        rgb += glow;
    }
    rgb = aces(rgb * map_ao(input) * agent_ground_visibility(input.world, geometric, agentShadows));
    if (valorant) {
        float gray = dot(rgb, luminance);
        rgb = lerp(rgb, gray, .08 * smoothstep(.65, 1, gray));
    }
    rgb = srgb(rgb);
    if (fog.w > 0) {
        float factor = smoothstep(fogParams.x, fogParams.y, input.depth);
        if (fogParams.z > 0) {
            float thickness = max(0, input.depth - fogParams.x) * fogParams.z;
            factor = (1 - exp(-thickness * thickness)) * fogParams.w;
        }
        rgb = lerp(rgb, fog.rgb, factor);
    }
    return float4(rgb, flags.y == 1 ? color.a : 1);
}

float4 map_ps(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    return shade(input, front, false);
}

float4 cutout_ps(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    return shade(input, front, true);
}

struct ScreenVertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

ScreenVertex screen_vs(uint vertex : SV_VertexID) {
    ScreenVertex output;
    output.uv = float2((vertex << 1) & 2, vertex & 2);
    output.position = float4(output.uv * float2(2, -2) + float2(-1, 1), 1, 1);
    return output;
}

float3 ao_position(int2 p, float raw) {
    float2 ndc = ((float2(p) + .5) / aoExtent.xy) * float2(2, -2) + float2(-1, 1);
    return float3(ndc * aoProjection.xy, 1) * linear_depth(raw);
}

float3 ao_neighbor(int2 p) {
    p = clamp(p, int2(0, 0), int2(aoExtent.xy) - 1);
    return ao_position(p, aoDepth.Load(int3(p, 0)));
}

float ssao_ps(ScreenVertex input) : SV_Target {
    static const float radius = .6, thickness = .3, intensity = .7, power = 1.5, fade = 60;
    static const float2 directions[8] = {
        float2(1, 0), float2(.7071, .7071), float2(0, 1), float2(-.7071, .7071),
        float2(-1, 0), float2(-.7071, -.7071), float2(0, -1), float2(.7071, -.7071)
    };
    int2 pixel = int2(input.position.xy);
    float raw = aoDepth.Load(int3(pixel, 0));
    float3 center = ao_position(pixel, raw);
    if (raw >= 1 || center.z >= fade) {
        return 1;
    }
    float3 left = center - ao_neighbor(pixel - int2(1, 0));
    float3 right = ao_neighbor(pixel + int2(1, 0)) - center;
    float3 up = center - ao_neighbor(pixel - int2(0, 1));
    float3 down = ao_neighbor(pixel + int2(0, 1)) - center;
    float3 dx = abs(left.z) < abs(right.z) ? left : right;
    float3 dy = abs(up.z) < abs(down.z) ? up : down;
    if (dot(dx, dx) == 0) dx = left + right;
    if (dot(dy, dy) == 0) dy = up + down;
    float3 normal = cross(dx, dy);
    float normalSq = dot(normal, normal);
    if (normalSq < 1e-16) {
        return 1;
    }
    normal *= rsqrt(normalSq);
    float2 pixelRadius = radius * aoExtent.xy / (2 * aoProjection.xy * center.z);
    float occlusion = 0;
    [loop] for (uint direction = 0; direction < 8; ++direction) {
        float horizon = 0;
        [unroll] for (uint step = 1; step <= 4; ++step) {
            int2 p = pixel + int2(round(directions[direction] * pixelRadius * (step * .25)));
            if (any(p < 0) || any(p >= aoExtent.xy) || all(p == pixel)) {
                continue;
            }
            float sampleDepth = aoDepth.Load(int3(p, 0));
            if (sampleDepth >= 1) {
                continue;
            }
            float3 delta = ao_position(p, sampleDepth) - center;
            float distanceSq = dot(delta, delta);
            float angle = dot(delta, normal) * rsqrt(max(distanceSq, 1e-8));
            float weight = saturate(1 - distanceSq / (radius * radius));
            weight *= 1 - smoothstep(thickness, radius, abs(delta.z));
            horizon = max(horizon, (angle - .025) * weight);
        }
        occlusion += horizon;
    }
    float visibility = pow(saturate(1 - intensity * (occlusion / 8)), power);
    return lerp(visibility, 1, smoothstep(.8 * fade, fade, center.z));
}

float4 copy_ps(ScreenVertex input) : SV_Target {
    return screenTexture.SampleLevel(linearClamp, input.uv, 0);
}

// Depth pass for the sun shadow map: alpha cutouts clip like the colour pass.
void shadow_ps(Pixel input) {
    float4 color = baseColor * input.color;
    if (flags.x & 1) {
        color *= albedo.Sample(colorSampler, uv_for(input, 0));
    }
    clip(color.a - emissive.w);
}

float4 decode_ps(ScreenVertex input) : SV_Target {
    return screenTexture.Load(int3(input.position.xy, 0));
}

// openVaim app/site/local/sky-background.mjs:1-44 (f74986c) and the equirectUv
// shader in app/site/next/js/BiMsX6Xn.js, plus VALORANT per-map skydome UVs.
float4 sky_ps(ScreenVertex input) : SV_Target {
    float2 ndc = input.uv * float2(2, -2) + float2(-1, 1);
    float3 d = normalize(cameraForward.xyz + cameraRight.xyz * ndc.x + cameraUp.xyz * ndc.y);
    float2 uv;
    if (skyParams.x > 0) {
        float yaw = atan2(d.x, -d.z) - skyParams.y;
        float elev = asin(saturate(d.y));
        uv = float2(.75 - yaw / (2 * pi), (1 - elev / (pi * .5)) * skyParams.z);
    } else {
        uv = float2(atan2(d.z, d.x) / (2 * pi) + .5 + skyParams.y / (2 * pi),
                    .5 - asin(clamp(d.y, -1.0, 1.0)) / pi);
    }
    float3 rgb = screenTexture.SampleLevel(linearWrap, uv, 0).rgb * skyTint.rgb;
    if (skyParams.w > 0) {
        rgb = aces(rgb);
    }
    return float4(srgb(rgb), 1);
}
)"
