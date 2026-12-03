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

// openVaim app/site/next/js/BiMsX6Xn.js:4164 (f74986c), UL and three.js PCF directional
// shadows: bias, normal bias and a 3x3 compare filter. Outside the shadow frustum is lit.
float sun_shadow(float3 world, float3 normal) {
    if (shadowParams.w == 0) {
        return 1;
    }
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

float3 illuminate(Pixel input, float3 normal, float3 geometric) {
    float3 direct = sunColor.rgb * saturate(dot(normal, sunDirection.xyz)) *
                    sun_shadow(input.world, geometric);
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

float4 shade(Pixel input, bool front, bool masked) {
    float4 color = baseColor * input.color;
    if (flags.x & 1) {
        color *= albedo.Sample(colorSampler, uv_for(input, 0));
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
        normal = mapped_normal(input, geometric, uv, bump);
    }
    if (flags.x & 64) {
        float2 uv = input.uv * 4;
        float blend = saturate(1 - input.color.r);
        color.rgb = lerp(color.rgb, layerColor.Sample(linearWrap, uv).rgb, blend);
        float3 bump = layerNormal.Sample(linearWrap, uv).xyz * 2 - 1;
        normal = normalize(lerp(normal, mapped_normal(input, geometric, uv, bump), blend));
    }
    float ao = (flags.x & 8)
        ? lerp(1, occlusion.Sample(occlusionSampler, uv_for(input, 3)).r, surface.w) : 1;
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
    float3 rgb = diffuse * (lit + (lightmap.x > 0 ? emissive.rgb : 0));
    if (lightmap.x <= 0) {
        float3 glow = emissive.rgb;
        if (flags.x & 16) {
            glow *= emission.Sample(emissionSampler, uv_for(input, 4)).rgb;
        } else if (flags.x & 1) {
            glow *= albedo.Sample(colorSampler, uv_for(input, 0)).rgb;
        }
        rgb += glow;
    }
    rgb = srgb(aces(rgb));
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
// shader in app/site/next/js/BiMsX6Xn.js. The panorama is display-only.
float4 sky_ps(ScreenVertex input) : SV_Target {
    float2 ndc = input.uv * float2(2, -2) + float2(-1, 1);
    float3 d = normalize(cameraForward.xyz + cameraRight.xyz * ndc.x + cameraUp.xyz * ndc.y);
    float2 uv = float2(atan2(d.z, d.x) / 6.2831853 + .5, .5 - asin(d.y) / 3.14159265);
    return float4(srgb(screenTexture.SampleLevel(linearWrap, uv, 0).rgb), 1);
}
)"
