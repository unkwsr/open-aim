R"HLSL(
cbuffer Effect : register(b0) {
    float4x4 world;      // effect local space to viewmodel view space
    float4x4 projection;
    float4 tint;         // rgb peak color, a overall alpha
    float4 mode;         // x time, y kind (0 mesh, 1 sprite, 2 beam), z layer count, w color mode
    float4 shape;        // fresnel mult, fresnel power, gradient mult, gradient power
    float4 extent;       // width, length (view meters), pivot, jitter (view meters)
    float4 axis;         // bone frame axis, w nonzero when axis locked
    float4 color_info;   // lut exponent, gradient u scale, gradient u offset, gradient v / opacity offset
    float4 color_extra;  // lut saturation, lut saturation multiplier, ramp floor, vertex color on
    float4 camera;       // camera direction in the bone frame, w glow intensity
    float4 layer_a[3];   // scale xy, offset zw
    float4 layer_b[3];   // scroll xy, rotate (turns), power
    float4 layer_op;     // 1 multiply, 0 add, per layer
    float4 layer_flags;  // 1 scale about the center, 0 scale from the origin, per layer
    float4 layer_srgb;   // 1 linearize the sample (Unreal SRGB), per layer
    float4 radial;       // radius, density, noise radius, noise density (radius 0 is off)
    float4 radial_shape; // multiplier, power, blade base
    float4 layer_clamp;  // 0 wrap, 1 clamp, 2 clip
    float4 blades;       // inner, outer, count, depth (outer 0 is off)
    float4 layer_bias;   // per-layer post-power bias
    float4 wave_x;       // period, speed, amplitude
    float4 wave_y;       // period, speed, amplitude
    float4 distort;      // scale xy, scroll zw
    float4 distort_info; // distortion strength
    float4 bounds_min;   // local AABB min xyz
    float4 bounds_span;  // local AABB size xyz
};
Texture2D layer0 : register(t0);
Texture2D layer1 : register(t1);
Texture2D layer2 : register(t2);
Texture2D ramp : register(t3);
Texture2D distortMap : register(t4);
SamplerState wrap : register(s0);
SamplerState clamped : register(s1);

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    float4 color : COLOR0;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 p : TEXCOORD0;
    float3 n : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 gen : TEXCOORD3;
    float4 color : COLOR0;
};

Pixel vs_main(Vertex v) {
    Pixel o;
    float3 center = float3(world[0][3], world[1][3], world[2][3]);
    float3 view_p;
    float3 normal = float3(0, 0, 1);
    float2 uv = v.uv;
    if (mode.y < .5) {
        view_p = mul(world, float4(v.p, 1)).xyz;
        normal = normalize(mul((float3x3)world, v.n));
    } else {
        float3 eye = normalize(center);
        float3 along;
        float3 across;
        if (axis.w > .5) {
            // Sprites keep the authored axis in the plane that faces the camera. A muzzle flash
            // points down the barrel, which is nearly straight away from the camera; using the raw
            // 3D axis foreshortens its length to nothing and leaves the width axis to dominate, so
            // the flame reads as rotated across the barrel. Beams stay in 3D space.
            along = normalize(mul((float3x3)world, axis.xyz));
            if (mode.y < 1.5) {
                along = along - eye * dot(along, eye);
                if (dot(along, along) < 1e-6) {
                    along = cross(float3(1, 0, 0), eye);
                }
                along = normalize(along);
            }
            across = normalize(cross(along, eye));
        } else {
            across = float3(1, 0, 0);
            along = float3(0, 1, 0);
        }
        float t = v.uv.x;
        float side = v.uv.y - .5;
        if (mode.y < 1.5) {
            // Sprite: a quad centered on the bone, uv.x across and uv.y along.
            view_p = center + across * (v.uv.x - .5) * extent.x + along * (.5 - v.uv.y + extent.z) * extent.y;
            uv = v.uv;
        } else {
            // Beam: a strip of segments, uv.x along the length, pivoting at one end.
            float wobble = extent.w * sin(t * 37.0 + mode.x * 23.0) * sin(3.14159265 * t)
                * sin(t * 11.0 - mode.x * 17.0);
            view_p = center + along * (t - extent.z) * extent.y + across * (side * extent.x + wobble);
            uv = float2(t, v.uv.y);
        }
        normal = float3(0, 0, 1);
    }
    o.p = view_p;
    o.clip = mul(projection, float4(view_p, 1));
    o.n = normal;
    o.uv = uv;
    o.gen = (v.p - bounds_min.xyz) / max(bounds_span.xyz, 1e-5);
    o.color = v.color;
    return o;
}

float3 linear_from_srgb(float3 color) {
    return lerp(color / 12.92, pow(max((color + .055) / 1.055, 0), 2.4), step(.04045, color));
}

float2 layer_uv(float2 uv, int i) {
    float2 c = uv - .5;
    float turns = layer_b[i].z * 6.28318531;
    float s = sin(turns);
    float k = cos(turns);
    c = float2(c.x * k - c.y * s, c.x * s + c.y * k);
    float2 p = c + .5;
    // Scale about the center (VALORANT's Scale Center = true) or from the texture origin
    // (Scale Center = false), then offset and scroll.
    float2 scaled = layer_flags[i] > .5 ? c * layer_a[i].xy + .5 : p * layer_a[i].xy;
    return scaled + layer_a[i].zw + layer_b[i].xy * mode.x;
}

float mask(int i, float2 uv) {
    float2 p = layer_uv(uv, i);
    float a = i == 0 ? layer0.Sample(wrap, p).r : i == 1 ? layer1.Sample(wrap, p).r : layer2.Sample(wrap, p).r;
    float b = i == 0 ? layer0.Sample(clamped, p).r : i == 1 ? layer1.Sample(clamped, p).r
        : layer2.Sample(clamped, p).r;
    float clamp_mode = layer_clamp[i];
    float value = lerp(a, b, saturate(clamp_mode));
    if (clamp_mode > 1.5 && (p.x < 0 || p.x > 1 || p.y < 0 || p.y > 1)) {
        value = 0;
    }
    // A texture with SRGB set in Unreal is linearized by the sampler; AimVal mask pngs keep the
    // encoded bytes, so decode here instead.
    if (layer_srgb[i] > .5) {
        value = linear_from_srgb(value.xxx).x;
    }
    float shaped = pow(saturate(value), max(layer_b[i].w, .01));
    if (layer_bias[i] != 0) {
        shaped = saturate(shaped + layer_bias[i]);
    }
    return shaped;
}

float3 srgb(float3 color) {
    return lerp(12.92 * color, 1.055 * pow(max(color, 0), 1.0 / 2.4) - .055, step(.0031308, color));
}

float4 ps_main(Pixel i) : SV_Target {
    float2 uv = i.uv;
    if (distort_info.x > 0) {
        float2 duv = (uv - .5) * distort.xy + .5 + distort.zw * mode.x;
        float2 offset = distortMap.Sample(wrap, duv).rg - .5;
        uv += offset * distort_info.x;
    }
    float a = 1;
    const float vertex_alpha = lerp(1.0, i.color.a, color_extra.w);
    int count = (int)mode.z;
    if (blades.y > 0) {
        // Blender Texture Coordinate.Generated centered at (0.5, 0.5, 0.5): fades to zero at both
        // the center bottom and the outer rim of the turbine dish.
        float3 d = i.gen - .5;
        float angle = atan2(d.y, d.x);
        float falloff = saturate((blades.y - length(d)) / max(blades.y - blades.x, 1e-4));
        a = falloff * (radial_shape.z + blades.w * sin(angle * blades.z));
    } else if (radial.x > 0) {
        // Riot's DonutLight fake light material: a Fresnel ring plus an exponential radial falloff,
        // multiplied by a fire mask sampled in polar coordinates.
        //   t = 1 - dist * Radius
        //   radial = 1 - exp2(-(t * Density)^2)
        //   noise  = 1 - exp2(-(1 - dist * Noise_Radius)^2 * Noise_Density^2)
        //   fresnel = min(pow(FresnelMult * (0.96 * facing^5 + 0.04), FresnelPower), 1)
        //   a = fresnel * VertexColor.a + radial + saturate(fire * noise)
        // The final particle alpha and VertexColor.a are applied once more below, as the cooked
        // shader does at its last two multiply-saturates.
        float2 d = uv - .5;
        float dist = length(d);
        float angle = frac(atan2(d.y, d.x) / 6.28318531);
        float radial_t = 1 - dist * radial.x;
        float radial_light = radial_t > 0
            ? 1 - exp2(-(radial_t * radial.y) * (radial_t * radial.y)) : 0;
        float noise_t = 1 - dist * radial.z;
        float noise = noise_t > 0
            ? 1 - exp2(-(noise_t * radial.w) * (noise_t * radial.w)) : 0;
        float facing = 1 - saturate(max(dot(normalize(i.n), normalize(-i.p)), 0));
        float fresnel_base = .96 * pow(facing, 5) + .04;
        float fresnel = min(pow(max(radial_shape.x * fresnel_base, 0), radial_shape.y), 1);
        float fire = count > 0 ? mask(0, float2(angle, dist)) : 0;
        a = fresnel * vertex_alpha + radial_light + saturate(fire * noise);
    } else {
        for (int k = 0; k < 3; ++k) {
            if (k < count) {
                float2 luv = uv;
                if (k == 0 && (wave_x.z != 0 || wave_y.z != 0)) {
                    float wx = wave_x.z != 0
                        ? sin((uv.y / max(wave_x.x, 1e-4) + mode.x * wave_x.y) * 6.28318531) * wave_x.z : 0;
                    float wy = wave_y.z != 0
                        ? sin((uv.x / max(wave_y.x, 1e-4) + mode.x * wave_y.y) * 6.28318531) * wave_y.z : 0;
                    luv += float2(wx, wy);
                }
                float m = mask(k, luv);
                a = layer_op[k] > .5 ? a * m : a + m;
            }
        }
    }
    if (shape.x > 0) {
        float3 v = normalize(-i.p);
        a *= shape.x * pow(1 - saturate(abs(dot(normalize(i.n), v))), shape.y);
    }
    if (shape.z > 0) {
        // Riot's LinearGradient: pow(max(0, uv.y * GradientMult), GradientPower). The meshes' V
        // runs from 1 at the narrow base to 0 at the open end.
        a *= pow(max(0, uv.y * shape.z), shape.w);
    }
    // Riot's opacity: fire * gradient * ParticleColor.a * VertexColor.a, saturated. Only effects
    // whose material reads the mesh vertex color multiply it in.
    float raw = a;
    float opacity = saturate(raw * tint.a * vertex_alpha);
    float3 c = tint.rgb;
    if (mode.w > .5 && mode.w < 1.5) {
        // The LUT is sampled at the unpowered opacity and can be desaturated (VALORANT's Saturation
        // and Saturation Multiplier on DStone_v3_IdleRune_Godrays_MAT).
        float3 ramp_color = ramp.Sample(clamped, float2(pow(opacity, color_info.x), .5)).rgb;
        if (color_extra.z > .5) {
            // The ramp images keep a dark but nonzero left edge. Subtract it so the transparent
            // tail adds no color and the LUT floor is zero.
            ramp_color = max(ramp_color - ramp.Sample(clamped, float2(0, .5)).rgb, 0);
        }
        float luma = dot(ramp_color, float3(.3, .59, .11));
        c *= lerp(ramp_color, luma.xxx, color_extra.x) * color_extra.y;
    } else if (mode.w > 1.5) {
        float u = camera.x * color_info.y + color_info.z;
        float v = clamp(raw * color_info.w, -.99, .99);
        c *= ramp.Sample(wrap, float2(u, v)).rgb * (1 + camera.w * raw);
    }
    // BLEND_TranslucentGreyTransmittance: emissive * opacity + background * (1 - opacity). The
    // HDR layer keeps the premultiplied emission; ps_composite tone maps it after the bloom.
    return float4(c * opacity, opacity);
}

// ---- post: bloom and tone mapping of the effect layer ----
cbuffer Post : register(b1) {
    float4 post_a;  // texel size xy of the source, highlight threshold z, bloom strength w
    float4 post_b;  // soft knee x, bloom size y, bg_is_srgb z
};

struct Screen {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

Screen vs_screen(uint id : SV_VertexID) {
    Screen o;
    float2 p = float2((id << 1) & 2, id & 2);
    o.uv = p;
    o.clip = float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}

// Highlights above the threshold, with a soft knee (Blender's Glare Bloom: Threshold, Smoothness).
float4 ps_threshold(Screen i) : SV_Target {
    float3 c = layer0.Sample(clamped, i.uv).rgb;
    float peak = max(max(c.r, c.g), c.b);
    float knee = max(post_b.x, 1e-4);
    float soft = clamp(peak - post_a.z + knee, 0, 2 * knee);
    soft = soft * soft / (4 * knee);
    float contribution = max(soft, peak - post_a.z) / max(peak, 1e-4);
    return float4(c * contribution, 1);
}

float4 ps_down(Screen i) : SV_Target {
    float2 t = post_a.xy;
    float3 c = layer0.Sample(clamped, i.uv).rgb * 4;
    c += layer0.Sample(clamped, i.uv + float2(-t.x, -t.y)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(t.x, -t.y)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(-t.x, t.y)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(t.x, t.y)).rgb;
    return float4(c / 8, 1);
}

float4 ps_up(Screen i) : SV_Target {
    float2 t = post_a.xy;
    float3 c = 0;
    c += layer0.Sample(clamped, i.uv + float2(-2 * t.x, 0)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(2 * t.x, 0)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(0, -2 * t.y)).rgb;
    c += layer0.Sample(clamped, i.uv + float2(0, 2 * t.y)).rgb;
    c += 2 * layer0.Sample(clamped, i.uv + float2(-t.x, -t.y)).rgb;
    c += 2 * layer0.Sample(clamped, i.uv + float2(t.x, -t.y)).rgb;
    c += 2 * layer0.Sample(clamped, i.uv + float2(-t.x, t.y)).rgb;
    c += 2 * layer0.Sample(clamped, i.uv + float2(t.x, t.y)).rgb;
    return float4(c / 12, saturate(post_b.y));
}

// AgX base contrast (Blender 5.3 AgX Base Rec.1886 view transform): fitted in linear sRGB
// against Blender's AgX_Base_sRGB.cube so saturated blues stay cyan-blue rather than shifting violet.
float3 agx_contrast(float3 x) {
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return saturate(37.339778 * x4 * x2 - 104.343354 * x4 * x + 102.369286 * x4
        - 41.705934 * x2 * x + 7.627430 * x2 - 0.261372 * x);
}

float3 agx(float3 c) {
    const float3x3 inset = float3x3(0.7287598, 0.1968213, 0.0744189,
                                    0.0986426, 0.8045093, 0.0968481,
                                    0.0749561, 0.1223291, 0.8027148);
    const float3x3 outset = float3x3(1.3639478, -0.1979224, -0.1660254,
                                     -0.1617480, 1.1494360, 0.0123120,
                                     -0.1596509, -0.1177905, 1.2774414);
    float3 v = mul(inset, max(c, 0));
    v = log2(max(v, 1e-10));
    v = saturate((v + 12.47393) / 16.5);
    v = agx_contrast(v);
    return pow(saturate(mul(outset, v)), 2.4);
}

Texture2D bloomMap : register(t1);
Texture2D bgMap : register(t2);

float4 ps_composite(Screen i) : SV_Target {
    float4 base = layer0.Sample(clamped, i.uv);
    float3 glow = bloomMap.Sample(clamped, i.uv).rgb;
    float3 bg_sample = bgMap.Sample(clamped, i.uv).rgb;
    float3 bg_lin = post_b.z > .5 ? bg_sample : linear_from_srgb(bg_sample);
    float3 hdr = base.rgb + glow * post_a.w;
    float3 attenuated = bg_lin * (1 - saturate(base.a));
    // Low-radiance tails (godrays, bloom halo) blend linearly so they never lift dark pixels;
    // bright HDR cores smoothly hand over to AgX on the full sum so highlights never clip flat.
    float k = saturate(max(hdr.r, max(hdr.g, hdr.b)));
    float3 out_lin = lerp(attenuated + agx(hdr), agx(attenuated + hdr), k);
    return float4(srgb(out_lin), 1);
}
)HLSL"
