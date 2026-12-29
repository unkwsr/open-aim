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
    column_major float4x4 bones[256];
    float4 actorOptions;
    float4 outlineRgb;
    float4 teamTint;
    float4 contact;
    float4 outlineParams;
    uint4 headMask[2];
    float4 bodyProjection;
    float4 burn;
};
Texture2D albedo : register(t0);
Texture2D orm : register(t1);
Texture2D teamMask : register(t2);
Texture2D normalMap : register(t3);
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
    float3 projected = output.world;
    if (actorOptions.y < 0) {
        // The camera shares the full pose. Only make room for the lens above the waist.
        float push = 1 - smoothstep(.11, .83, eye.y - output.world.y);
        // Bind vertices are Z-up centimeters; model transforms +X to world forward.
        // Stop below the waist: do not slide the feet onto the floor or through a wall.
        float waist = bodyProjection.x * smoothstep(70., 145., input.position.z);
        projected -= normalize(mul((float3x3)model, float3(1,0,0))) * (.61 * push + waist);
    }
    output.position = mul(float4(projected, 1), viewProjection);
    if (actorOptions.y < 0) {
        float z = max(.1, output.position.w);
        output.position.xy *= -actorOptions.y * z / (z + max(0, contact.z));
        // Hide the cut at the shoulders at any FOV without changing the foot depth.
        float torso = smoothstep(110, 151, input.position.z);
        output.position.y -= torso * max(0, output.position.y + 1.4 * output.position.w);
    }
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

// skin-finishers-v1: the victim burns away through noise with a glowing edge.
float burnHash(float3 p) {
    p = frac(p * .1031);
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}
float burnNoise(float3 p) {
    const float3 c = floor(p), f = smoothstep(0, 1, p - c);
    return lerp(lerp(lerp(burnHash(c), burnHash(c + float3(1, 0, 0)), f.x),
                     lerp(burnHash(c + float3(0, 1, 0)), burnHash(c + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(burnHash(c + float3(0, 0, 1)), burnHash(c + float3(1, 0, 1)), f.x),
                     lerp(burnHash(c + float3(0, 1, 1)), burnHash(c + float3(1, 1, 1)), f.x), f.y), f.z);
}

float4 ps(Pixel input) : SV_TARGET {
    float burnEdge = 0;
    if (burn.w > 0) {
        const float left = burnNoise(input.world * 11) * .7 + burnNoise(input.world * 31) * .3 - burn.w * 1.05;
        if (left < 0) discard;
        burnEdge = saturate(1 - left * 10);
    }
    if (actorOptions.y < 0 && distance(input.world, eye.xyz) < eye.w) discard;
    float4 albedoSample = albedo.Sample(atlas, input.uv);
    float3 base = albedoSample.rgb;
    float3 packed = orm.Sample(atlas, input.uv).rgb;
    const bool localBody = contact.w < 0;
    if (localBody ? albedoSample.a < .004 : (actorOptions.z > 0 && albedoSample.a < actorOptions.w)) discard;
    // bot-red-display-v1 (port: CnrSARj_.js __aimRdInject): grey body, the cyan lights go dark here
    // and red after tone mapping.
    float rdL = 0, rdLed = 0;
    if (outlineParams.w > 0) {
        rdL = dot(base, float3(.2126, .7152, .0722));
        float rdC = max(max(base.r, base.g), base.b) - min(min(base.r, base.g), base.b);
        rdLed = smoothstep(.10, .24, rdC) * smoothstep(.03, .12, min(base.g, base.b) - base.r);
        base = lerp((float3)lerp(.045, 1.0, smoothstep(.02, .45, rdL)), (float3).05, rdLed);
    }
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
    if (localBody) {
        float3 dp1 = ddx(input.world), dp2 = ddy(input.world);
        float2 duv1 = ddx(input.uv), duv2 = ddy(input.uv);
        float3 a = cross(dp2, normal), b = cross(normal, dp1);
        float3 T = a*duv1.x + b*duv2.x, B = a*duv1.y + b*duv2.y;
        float scale = rsqrt(max(1e-16, max(dot(T,T), dot(B,B))));
        float3 nm = normalMap.Sample(atlas, input.uv).xyz * 2 - 1;
        normal = normalize(normal * max(.001, nm.z) + (T*nm.x - B*nm.y)*scale);
    }
    float diffuseT = saturate(dot(normal, sunDirection.xyz) * .5 + .5) * 32 - .5;
    int band = clamp((int)floor(diffuseT), 0, 30);
    float direct = lerp(lightRamp[band], lightRamp[band + 1],
                        saturate(diffuseT - band)) / 255;
    float3 hemi = lerp(groundLight.rgb, sky.rgb, normal.y * .5 + .5);
    if (actorOptions.y > 0) {
        float3 lambert = base *
            ((hemi + max(dot(normal, sunDirection.xyz), 0) * sun.rgb / sun.w) / 3.14159265
             + .38 * sky.w);
        return float4(srgb(environmentSky.w > 0 ? aces(lambert) : saturate(lambert)), 1);
    }
)" R"(    float3 view = normalize(eye.xyz - input.world);
    // port: app/site/next/js/BiMsX6Xn.js (beautified 36869-36914) @f74986c
    // shortcut: analytic roughness filtering in place of Three.js PMREM convolution.
    float3 horizon = lerp(environmentSky.rgb, 1, .55);
    float3 indirect = lerp(horizon * .5, environmentSky.rgb, .5 + .5 * normal.y);
    float3 reflected = reflect(-view, normal);
    float roughness = max(.0525, packed.g);
    float3 reflection = reflected.y >= 0
        ? lerp(horizon, environmentSky.rgb, pow(max(0, reflected.y), .45))
        : horizon * (1 - saturate(-reflected.y * 1.6));
    float sunAngle = acos(clamp(dot(reflected, sunDirection.xyz), -1, 1));
    float broad = saturate(1 - sunAngle / (.55 + roughness));
    float tight = saturate(1 - sunAngle / (.12 + roughness));
    reflection += environmentSun.rgb * (1.4 * broad * broad + 8 * tight * tight) *
                  (1 - roughness);
    // Match the viewmodel dielectric F0 on local bodies. Preserve legacy and weapon shading.
    float dielectric = localBody && contact.y > 0 ? .04 : .12 * (1 - roughness);
    float3 specular = lerp(dielectric, base, packed.b);
    float3 color = base * (1 - packed.b) * packed.r *
                   (direct * sun.rgb + hemi * (.3 / 3.14159265));
    // Three.js applies the stylized .3 gain to hemisphere diffuse and adds the IBL
    // diffuse through RE_IndirectSpecular_Physical at its normal strength.
    color += environmentSky.w * packed.r * (indirect * base * (1 - packed.b) *
             (1 - dielectric) + reflection * specular * (1 - .5 * roughness));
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
    if (localBody && contact.w > -1.5) color += base * orm.Sample(atlas, input.uv).a;
    color = environmentSky.w > 0 || hdrOutline ? aces(color) : saturate(color);
    if (outlineParams.w > 0) color = lerp(color, float3(1, .018, .012) * (.8 + .9 * rdL), rdLed);
    if (actorOptions.x > 0 && !hdrOutline) {
        float3 highlight = actorOptions.w > 0 ? outlineRgb.rgb :
            lerp(float3(1, .0109601, 0), float3(1, .838799, .00091), saturate(actorOptions.z));
        color = lerp(color, highlight, saturate(alpha));
    }
    color = lerp(color, saturate(burn.rgb * 1.6 + .1), burnEdge * burnEdge);
    return float4(srgb(color), localBody ? albedoSample.a : 1);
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

// bot-tracking-glow-v1 (port: CnrSARj_.js __aimTrOlMaterial / __aimTrOlSplit): back faces pushed
// 3.6/viewport out along the screen normal, flat cyan. headMask = head-bone mask bits,
// contact = (part 1 torso / 2 head, viewport w, h), teamTint = (colour, alpha).
struct GlowPixel {
    float4 position : SV_POSITION;
    float head : TEXCOORD0;
};
GlowPixel vs_glow(Vtx input) {
    float3 p = 0;
    float3 n = 0;
    float h = 0;
    [unroll] for (uint i = 0; i < 4; ++i) {
        p += mul(bones[input.joints[i]], float4(input.position, 1)).xyz * input.weights[i];
        n += mul((float3x3)bones[input.joints[i]], input.normal) * input.weights[i];
        const uint j = input.joints[i];
        if (input.weights[i] > 0 && ((headMask[j >> 7][(j >> 5) & 3] >> (j & 31)) & 1)) h += input.weights[i];
    }
    float3 world = mul(model, float4(p, 1)).xyz;
    float3 worldNormal = mul((float3x3)model, n);
    GlowPixel output;
    output.position = mul(float4(world, 1), viewProjection);
    float2 vp = max(contact.yz, 1);
    float2 d = mul(float4(worldNormal, 0), viewProjection).xy * vp;
    output.position.xy += d / max(length(d), .0001) * (3.6 / vp) * output.position.w;
    output.head = h;
    return output;
}
float4 ps_glow(GlowPixel input) : SV_TARGET {
    if ((input.head >= .5) != (contact.x > 1.5)) discard;
    return float4(srgb(teamTint.rgb), teamTint.w);
}

// copycat-ghost-native-v1 (port: copycat-vfx-display.mjs GHOST_F): Reyna's Dismiss as enemies see it,
// 3P_Vampire_E_FX_Inst values (BaseColor, BaseHighlight, BaseHighlightB power 5, Fresnel_Alpha, birth
// flash). teamTint.x = birth (1 -> 0 over .35 s).
float4 ps_ghost(Pixel input) : SV_TARGET {
    float n2 = dot(input.normal, input.normal);
    float3 normal = n2 > 1e-12 ? input.normal * rsqrt(n2) : float3(0, 1, 0);
    float3 toEye = eye.xyz - input.world;
    float v2 = dot(toEye, toEye);
    float3 view = v2 > 1e-12 ? toEye * rsqrt(v2) : float3(0, 0, 1);
    float f = 1 - abs(dot(normal, view));
    float3 c = float3(.003, 0, .052) + float3(.62, 0, 1.5) * f * .6
        + float3(2, 0, 1.36) * pow(max(f, 0), 5) * .5 + float3(1, .05, .78) * teamTint.x;
    c = 1 - exp(-c * 1.2);
    c = pow(saturate(c), 1 / 2.2);
    return float4(c, saturate(.6 + .75 * f));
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

// Full local rig rendered from the sun, then resolved once on the opaque scene.
// t12..14 do not overlap the agent material slots.
cbuffer PlayerShadow : register(b2) {
    row_major float4x4 clipToLight;
    float4 shadowScale; // inverse viewport, inverse map resolution, opacity
};
Texture2D<float> playerDepth : register(t12);
Texture2D<float> sceneDepth : register(t13);
Texture2DMS<float> sceneDepthMS : register(t14);
SamplerComparisonState shadowCompare : register(s1);

void ps_caster(Pixel input) {
    clip(albedo.Sample(atlas, input.uv).a - .35);
}
float4 vs_shadow(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1);
}
float4 resolveShadow(float2 pixel, float depth) {
    if (depth >= 1) discard;
    float2 ndc = pixel * shadowScale.xy * float2(2,-2) + float2(-1,1);
    float4 light = mul(float4(ndc, depth, 1), clipToLight);
    float3 coord = light.xyz / max(light.w, 1e-6);
    if (any(abs(coord.xy) >= 1) || coord.z <= 0 || coord.z >= 1) discard;
    float2 uv = coord.xy * float2(.5,-.5) + .5;
    float amount = 0;
    [unroll] for (int i=0; i<4; ++i) {
        float2 delta = float2((i&1) ? .8 : -.8, (i&2) ? .8 : -.8);
        amount += playerDepth.SampleCmpLevelZero(shadowCompare, uv + delta*shadowScale.z, coord.z - .0006);
    }
    float fade = 1 - smoothstep(.72, .99, coord.z);
    return float4(.035, .045, .07, amount * (.25 * shadowScale.w) * fade);
}
float4 ps_shadow(float4 pos : SV_Position) : SV_Target {
    return resolveShadow(pos.xy, sceneDepth.Load(int3(pos.xy, 0)));
}
float4 ps_shadow_ms(float4 pos : SV_Position) : SV_Target {
    return resolveShadow(pos.xy, sceneDepthMS.Load(int2(pos.xy), 0));
}
)"
