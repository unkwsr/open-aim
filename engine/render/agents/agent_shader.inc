R"(
cbuffer Scene : register(b0) {
    row_major float4x4 viewProjection;
    float4 eye;
    float4 sunDirection;
    float4 sun;
    float4 sky;
    float4 groundLight;
    float4 environmentSky;
    float4 environmentSun;
};
cbuffer Actor : register(b1) {
    column_major float4x4 model;
    column_major float4x4 bones[128];
    float4 actorOptions;
    float4 outlineRgb;
    float4 teamTint;
    float4 contact;
    float4 outlineParams;
};
Texture2D albedo : register(t0);
Texture2D orm : register(t1);
Texture2D teamMask : register(t2);
SamplerState atlas : register(s0);

struct Vtx {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
};
struct Pixel {
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD1;
    float height : TEXCOORD2;
    float depth : TEXCOORD3;
};
Pixel vs(Vtx input) {
    float3 p = 0;
    float3 n = 0;
    [unroll] for (uint i = 0; i < 4; ++i) {
        p += mul(bones[input.joints[i]], float4(input.position, 1)).xyz * input.weights[i];
        n += mul((float3x3)bones[input.joints[i]], input.normal) * input.weights[i];
    }
    Pixel output;
    output.world = mul(model, float4(p, 1)).xyz;
    output.position = mul(float4(output.world, 1), viewProjection);
    output.depth = output.position.w;
    output.normal = mul((float3x3)model, n);
    output.uv = input.uv;
    output.height = input.position.z / 180;
    return output;
}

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

// port: app/site/next/js/CnrSARj_.js (beautified 5982-6040, 6276-6290) @f74986c
static const float lightRamp[32] = {
    77, 77, 77, 77, 77, 77, 77, 77, 77, 88, 100, 112, 123, 135, 147, 159,
    171, 183, 195, 207, 219, 231, 243, 255, 255, 255, 255, 255, 255, 255, 255, 255
};
// port: app/site/next/js/BiMsX6Xn.js (beautified 2212-2312) @f74986c
static const float outlineRamp[32] = {
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    250, 223, 195, 168, 141, 114, 87, 60, 32, 5, 0, 0, 0, 0, 0, 0
};

float4 ps(Pixel input) : SV_TARGET {
    float4 albedoSample = albedo.Sample(atlas, input.uv);
    float3 base = albedoSample.rgb;
    float3 packed = orm.Sample(atlas, input.uv).rgb;
    if (actorOptions.z > 0 && albedoSample.a < actorOptions.w) discard;
    float emissiveMask = 0;
    float armorMask = 0;
    float accentMask = 0;
    if (teamTint.w > 0) {
        if (contact.w > 0) {
            // Local Grenadier pack: its own team mask drives tint and panel glow.
            float4 ids = teamMask.Sample(atlas, input.uv);
            base = lerp(base, base * teamTint.rgb, ids.r);
            base = lerp(base, base * teamTint.rgb, ids.g);
            emissiveMask = ids.g * (1 - ids.a);
        } else {
            // TP_Grenadier_S0_Team01_PO_Mask: red is the armour plate group, green the accent
            // group. Both take Color Tint A in the Glitched (Vulcan) set.
            float3 ids = saturate(teamMask.Sample(atlas, input.uv).rgb);
            armorMask = ids.r;
            accentMask = ids.g;
            float greenLead = base.g - base.r;
            float notBlue = smoothstep(0.0, 0.12, base.g - base.b * 0.72);
            emissiveMask = smoothstep(0.035, 0.14, greenLead) * notBlue;
            float maxTint = max(.01, max(teamTint.r, max(teamTint.g, teamTint.b)));
            float tintCoverage = saturate(armorMask * .65 + accentMask * .4);
            base = lerp(base, base * teamTint.rgb / maxTint, tintCoverage);
        }
    }
    float3 normal = normalize(input.normal);
    // StaticMap binds the shadow resources through its opaque callback.
    float mapVisibility = environmentSun.w > 0
        ? sun_shadow(input.world, input.depth, normal) : 1;
    float diffuseT = saturate(dot(normal, sunDirection.xyz) * .5 + .5) * 32 - .5;
    int band = clamp((int)floor(diffuseT), 0, 30);
    float direct = lerp(lightRamp[band], lightRamp[band + 1],
                        saturate(diffuseT - band)) / 255;
    float3 hemi = lerp(groundLight.rgb, sky.rgb, normal.y * .5 + .5);
    if (actorOptions.y > 0) {
        float3 lambert = base *
            ((hemi + max(dot(normal, sunDirection.xyz), 0) * sun.rgb * mapVisibility / sun.w) / 3.14159265
             + .38 * sky.w);
        return float4(srgb(environmentSky.w > 0 ? aces(lambert) : saturate(lambert)), 1);
    }
    float3 view = normalize(eye.xyz - input.world);
    // port: app/site/next/js/BiMsX6Xn.js (beautified 36869-36914) @f74986c
    // shortcut: analytic roughness filtering in place of Three.js PMREM convolution.
    float3 horizon = lerp(environmentSky.rgb, 1, .55);
    float3 indirect = lerp(horizon * .5, environmentSky.rgb, .5 + .5 * normal.y);
    float3 reflected = reflect(-view, normal);
    float roughness = max(.0525, packed.g);
    float3 reflection = reflected.y >= 0
        ? lerp(horizon, environmentSky.rgb, pow(reflected.y, .45))
        : horizon * (1 - saturate(-reflected.y * 1.6));
    float sunAngle = acos(clamp(dot(reflected, sunDirection.xyz), -1, 1));
    float broad = saturate(1 - sunAngle / (.55 + roughness));
    float tight = saturate(1 - sunAngle / (.12 + roughness));
    reflection += environmentSun.rgb * mapVisibility * (1.4 * broad * broad + 8 * tight * tight) *
                  (1 - roughness);
    float3 specular = lerp(.12 * (1 - roughness), base, packed.b);
    float3 color = base * (1 - packed.b) * packed.r *
                   (direct * sun.rgb * mapVisibility + hemi * (.3 / 3.14159265));
    // Three.js applies the stylized .3 gain to hemisphere diffuse and adds the IBL
    // diffuse through RE_IndirectSpecular_Physical at its normal strength.
    color += environmentSky.w * packed.r * (indirect * base * (1 - packed.b) *
             (1 - .12 * (1 - roughness)) + reflection * specular * (1 - .5 * roughness));
    float feet = 1 - smoothstep(.03, .45, (input.world.y - contact.x) / max(contact.y, .01));
    color *= 1 - contact.z * feet;
    if (teamTint.w > 0) {
        color += teamTint.rgb * max(emissiveMask * .55, accentMask * .22);
    }
    float alpha = 0;
    if (actorOptions.x > 0 && outlineParams.y > 0) {
        float dist = distance(eye.xyz, input.world);
        float grazing = saturate(dot(normal, view) * 1.25 / max(outlineParams.x, 0.01));
        float widen = outlineParams.z * smoothstep(5, 30, dist);
        float u = saturate(.3 + .8 * grazing - .15 * widen - .05 * max(normal.y, 0));
        float x = u * 32 - .5;
        int k = clamp((int)floor(x), 0, 30);
        alpha = lerp(outlineRamp[k], outlineRamp[k + 1], saturate(x - k)) / 255;
        alpha *= (1 + .6 * widen) * lerp(.25, 1, smoothstep(-.95, -.35, normal.y));
        alpha *= lerp(.5, 1, smoothstep(.14, .56, input.height));
        alpha *= outlineParams.y;
    }
    const bool hdrOutline = actorOptions.x > 0 && outlineRgb.w > 0;
    if (hdrOutline) {
        color += outlineRgb.rgb * saturate(alpha) * actorOptions.w;
    }
    color = environmentSky.w > 0 || hdrOutline ? aces(color) : saturate(color);
    if (actorOptions.x > 0 && !hdrOutline) {
        float3 highlight = actorOptions.w > 0 ? outlineRgb.rgb :
            lerp(float3(1, .0109601, 0), float3(1, .838799, .00091), saturate(actorOptions.z));
        color = lerp(color, highlight, saturate(alpha));
    }
    return float4(srgb(color), 1);
}

float4 ps_face(Pixel input) : SV_TARGET {
    // The stock face is projected into 0..1; the local visor mesh UV1 runs outside it.
    if (teamTint.w <= 0 && (any(input.uv < 0) || any(input.uv > 1))) {
        discard;
    }
    float2 size;
    albedo.GetDimensions(size.x, size.y);
    const float2 halfTexel = .5 / size;
    // The glitch offset must not reach the neighbouring atlas cell.
    float2 uv = clamp(actorOptions.xy + input.uv * actorOptions.zw + teamTint.xy,
        actorOptions.xy + halfTexel, actorOptions.xy + actorOptions.zw - halfTexel);
    float4 sampleColor = albedo.Sample(atlas, uv);
    float3 color = sampleColor.rgb;
    if (teamTint.w > 0) {
        // Local mask atlases supply independent core and halo channels.
        const float pixels = orm.Sample(atlas, input.uv).r;
        color = sampleColor.r * outlineRgb.rgb + sampleColor.g * contact.rgb +
                float3(0, 0, pixels * outlineRgb.w);
        sampleColor.a = 1;
    } else {
        // The projected stock face fades out at the visor edge.
        float edge = min(min(input.uv.x, 1 - input.uv.x), min(input.uv.y, 1 - input.uv.y));
        sampleColor.a *= saturate(edge / .06);
    }
    if (sampleColor.a <= 0.004) {
        discard;
    }
    color *= teamTint.z;
    color = environmentSky.w > 0 ? aces(color) : saturate(color);
    return float4(srgb(color), sampleColor.a);
}

// port: app/site/next/js/CnrSARj_.js:260 (next-bot-xray-v1) @91eb5be
float4 ps_xray(Pixel input) : SV_TARGET {
    float n2 = dot(input.normal, input.normal);
    float3 normal = n2 > 1e-12 ? input.normal * rsqrt(n2) : float3(0, 1, 0);
    float3 toEye = eye.xyz - input.world;
    float v2 = dot(toEye, toEye);
    float3 view = v2 > 1e-12 ? toEye * rsqrt(v2) : float3(0, 0, 1);
    float edge = 1 - saturate(abs(dot(normal, view)));
    float alpha = lerp(.16, .95, pow(max(edge, 0), 1.6));
    float3 highlight = actorOptions.w > 0 ? outlineRgb.rgb :
        lerp(float3(1, .0109601, 0), float3(1, .838799, .00091), saturate(actorOptions.z));
    if (outlineRgb.w > 0) {
        highlight = aces(highlight * actorOptions.w);
    }
    return float4(srgb(highlight), alpha);
}
)"
