R"HLSL(
cbuffer Effect : register(b0) {
    float4x4 world;      // effect local space to viewmodel view space
    float4x4 projection;
    float4 tint;         // rgb peak color, a overall alpha
    float4 mode;         // x time, y kind (0 mesh, 1 sprite, 2 beam), z layer count, w color mode
    float4 shape;        // fresnel mult, fresnel power, gradient mult, gradient power
    float4 extent;       // width, length (view meters, negative mirrors the picture only), pivot, jitter (view meters)
    float4 axis;         // bone frame axis, w nonzero when axis locked
    float4 color_info;   // lut exponent, gradient u scale, gradient u offset, gradient v / opacity offset
    float4 color_extra;  // lut saturation, lut saturation multiplier, ramp floor, vertex color on
    float4 camera;       // camera direction in the bone frame, w glow intensity
    float4 layer_a[3];   // scale xy, offset zw
    float4 layer_b[3];   // scroll xy, rotate (turns), power
    float4 layer_op;     // 1 multiply, 0 add, per layer
    float4 layer_flags;  // per layer: 1 scale about the center, 0 from the origin; 2 more for the second uv set
    float4 layer_srgb;   // 1 linearize the sample (Unreal SRGB), per layer
    float4 layer_polar;  // xyz: 1 UVPolar per layer, w: 1 Schlick fresnel for shape.xy
    float4 radial;       // radius, density, noise radius, noise density (radius 0 is off)
    float4 radial_shape; // multiplier, power, blade base
    float4 layer_clamp;  // 0 wrap, 1 clamp, 2 clip
    float4 blades;       // inner, outer, count, depth (outer 0 is off)
    float4 turbine_a;    // bladePower, bladeAdd, bladeMult, enabled
    float4 turbine_b;    // additivePower, additiveMult, gradientPower, gradientMult
    float4 turbine_c;    // add, subPower, subMult, square
    float4 layer_bias;   // per-layer post-power bias
    float4 wave_x;       // period, speed, amplitude
    float4 wave_y;       // period, speed, amplitude
    float4 distort;      // scale xy, scroll zw
    float4 distort_info; // x: distortion strength, y: 1 linearize distortMap (Unreal SRGB), zw: sprite turn (sine, cosine)
    float4 bounds_min;   // local AABB min xyz
    float4 bounds_span;  // local AABB size xyz
    float4 emission;     // low color rgb, w enables layer 0 green emission detail
    float4 dissolve;     // x = Cascade Dissolve threshold
    float4 style;        // additive, ribbon width and camera lift (meters), mote loop (seconds)
    float4 mote_offset;  // sine, cosine and rise (local centimeters)
    float4 ramp_control; // brightness layer (one-based), mesh V, age scroll, wrap brightness
    float4 flow_uv;      // scale xy, offset zw (scroll and age already added)
    float4 flow_info;    // on, vein power, base opacity, turn (turns)
    float4 flow_white;   // vein color, linearize
    float4 erode_uv;     // scale xy, offset zw
    float4 erode_info;   // on, threshold, hardness, turn (turns)
    float4 erode_edge;   // edge color, edge width
    float4 rim;          // edge light color, power (0 is off)
    float4 screen;       // soft fade distance (meters), light on the gun (2 with depth), background needs decoding
    float4 edge_u;       // fade in over [x, y] of U, fade out over [z, w] of 1 - U
    float4 edge_v;
    float4 flame;        // power, height, bias, turn (turns) of the noise in the erode slot
    float4 flame_cut;    // heat where the surface starts and is full, on
    float4 picture;      // turn (turns) of the whole picture on its card, for a game's own shader
};
Texture2D layer0 : register(t0);
Texture2D layer1 : register(t1);
Texture2D layer2 : register(t2);
Texture2D ramp : register(t3);
Texture2D distortMap : register(t4);
Texture2D flowMap : register(t5);
Texture2D erodeMap : register(t6);
Texture2D behindMap : register(t7);
Texture2DMS<float> depthMap : register(t8);
SamplerState wrap : register(s0);
SamplerState clamped : register(s1);

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
    float4 color : COLOR0;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 p : TEXCOORD0;
    float3 n : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 gen : TEXCOORD3;
    float2 uv1 : TEXCOORD4;
    float4 color : COLOR0;
};

Pixel vs_main(Vertex v) {
    Pixel o;
    float3 center = float3(world[0][3], world[1][3], world[2][3]);
    float3 view_p;
    float3 normal = float3(0, 0, 1);
    float2 uv = v.uv;
    float particle_alpha = 1;
    if (style.w > 0) {
        float life = frac(mode.x / style.w + v.uv1.x);
        float angle = 6.28318531 * (life + v.uv1.x);
        float3 drift = mote_offset.xyz * float3(sin(angle), cos(angle), life);
        view_p = mul(world, float4(v.p + drift, 1)).xyz;
        view_p.xy += (v.uv - .5) * extent.xy;
        particle_alpha = sin(3.14159265 * life) * (1 - life);
    } else if (style.y > 0) {
        view_p = mul(world, float4(v.p, 1)).xyz;
        float3 eye = normalize(-view_p);
        float3 tangent = normalize(mul((float3x3)world, v.n));
        float3 across = cross(tangent, eye);
        across *= rsqrt(max(dot(across, across), 1e-8));
        view_p += across * (v.uv.x - .5) * style.y + eye * style.z;
    } else if (mode.y < .5) {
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
        float2 size = abs(extent.xy);
        bool2 mirrored = extent.xy < 0;
        if (mode.y < 1.5) {
            // Sprite: a quad centered on the bone, uv.x across and uv.y along.
            float2 corner = float2(v.uv.x - .5, .5 - v.uv.y + extent.z) * size;
            corner = float2(corner.x * distort_info.w - corner.y * distort_info.z,
                            corner.x * distort_info.z + corner.y * distort_info.w);
            view_p = center + across * corner.x + along * corner.y;
            uv = float2(mirrored.x ? 1 - v.uv.x : v.uv.x, mirrored.y ? 1 - v.uv.y : v.uv.y);
        } else {
            // Beam: a strip of segments, uv.x along the length, pivoting at one end.
            float wobble = extent.w * sin(t * 37.0 + mode.x * 23.0) * sin(3.14159265 * t)
                * sin(t * 11.0 - mode.x * 17.0);
            view_p = center + along * (t - extent.z) * size.y + across * (side * size.x + wobble);
            uv = float2(mirrored.y ? 1 - t : t, mirrored.x ? 1 - v.uv.y : v.uv.y);
        }
        if (picture.x != 0) {
            float s, k;
            sincos(picture.x * 6.28318531, s, k);
            float2 c = uv - .5;
            uv = float2(c.x * k - c.y * s, c.x * s + c.y * k) + .5;
        }
        normal = float3(0, 0, 1);
    }
    o.p = view_p;
    o.clip = mul(projection, float4(view_p, 1));
    o.n = normal;
    o.uv = uv;
    o.uv1 = mode.y < .5 ? v.uv1 : uv;
    o.gen = (v.p - bounds_min.xyz) / max(bounds_span.xyz, 1e-5);
    o.color = v.color * float4(1, 1, 1, particle_alpha);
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
    float2 scaled = fmod(layer_flags[i], 2) > .5 ? c * layer_a[i].xy + .5 : p * layer_a[i].xy;
    return scaled + layer_a[i].zw + layer_b[i].xy * mode.x;
}

// UVs of the flow and erode pictures: turn, scale from the origin, offset.
float2 map_uv(float2 uv, float4 place, float turns) {
    float s = sin(turns * 6.28318531);
    float k = cos(turns * 6.28318531);
    float2 c = uv - .5;
    return (float2(c.x * k - c.y * s, c.x * s + c.y * k) + .5) * place.xy + place.zw;
}

float edge_fade(float t, float4 edge) {
    float a = edge.y > edge.x ? smoothstep(edge.x, edge.y, t) : 1;
    float b = edge.w > edge.z ? smoothstep(edge.z, edge.w, 1 - t) : 1;
    return a * b;
}

// Unreal's UVPolar (VectorToRadialValue): angle in [0, 1), radius scaled 4x from center.
float2 polar_uv(float2 uv) {
    float2 d = (uv - .5) * 4.0;
    return float2(frac(atan2(d.y, d.x) / 6.28318531), length(d));
}

float mask(int i, float2 uv, float2 ddx_uv, float2 ddy_uv, bool use_grad) {
    float2 p = layer_uv(uv, i);
    float a = 0;
    float b = 0;
    if (use_grad) {
        a = i == 0 ? layer0.SampleGrad(wrap, p, ddx_uv, ddy_uv).r
          : i == 1 ? layer1.SampleGrad(wrap, p, ddx_uv, ddy_uv).r
                   : layer2.SampleGrad(wrap, p, ddx_uv, ddy_uv).r;
        b = i == 0 ? layer0.SampleGrad(clamped, p, ddx_uv, ddy_uv).r
          : i == 1 ? layer1.SampleGrad(clamped, p, ddx_uv, ddy_uv).r
                   : layer2.SampleGrad(clamped, p, ddx_uv, ddy_uv).r;
    } else {
        a = i == 0 ? layer0.Sample(wrap, p).r : i == 1 ? layer1.Sample(wrap, p).r : layer2.Sample(wrap, p).r;
        b = i == 0 ? layer0.Sample(clamped, p).r : i == 1 ? layer1.Sample(clamped, p).r
            : layer2.Sample(clamped, p).r;
    }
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

// Unreal ExponentialDensity / RadialGradientExponential: 1 - exp2(-pow(t * density, 2)).
float radial_gradient(float dist, float radius, float density) {
    float t = 1.0 - dist / max(radius, 1e-5);
    if (t <= 0.0 || abs(t) <= 1e-5) {
        return 0.0;
    }
    return 1.0 - exp2(-pow(t * density, 2.0));
}

)HLSL"
R"HLSL(
float4 ps_main(Pixel i) : SV_Target {
    float2 uv = i.uv;
    float2 ddx_uv = ddx_coarse(i.uv);
    float2 ddy_uv = ddy_coarse(i.uv);
    if (distort_info.x > 0) {
        float2 duv = (uv - .5) * distort.xy + .5 + distort.zw * mode.x;
        float2 sample_d = distortMap.Sample(wrap, duv).rg;
        if (distort_info.y > .5) {
            sample_d = linear_from_srgb(float3(sample_d, 0)).rg;
        }
        uv += (sample_d - .5) * distort_info.x;
    }
    float a = 1;
    int count = (int)mode.z;
    float vertex_a = lerp(1.0, i.color.a, color_extra.w);
    if (blades.y > 0) {
        // Blender Texture Coordinate.Generated centered at (0.5, 0.5, 0.5): fades to zero at both
        // the center bottom and the outer rim of the turbine dish.
        float3 d = i.gen - .5;
        float angle = atan2(d.y, d.x);
        float falloff = saturate((blades.y - length(d)) / max(blades.y - blades.x, 1e-4));
        a = falloff * (radial_shape.z + blades.w * sin(angle * blades.z));
    } else if (turbine_a.w > .5) {
        // DStone_IdleTurbine_MAT: UV1 radial blade/rim equation with mesh vertex color alpha.
        float u = i.uv1.x;
        float v = i.uv1.y;
        float b_in = max(1.0 - v, 0.0);
        float b_pow = b_in > 0.0 ? pow(b_in, turbine_a.x) : 0.0;
        float blade = saturate((b_pow + turbine_a.y) * turbine_a.z);
        float add_t = u > 0.0 ? saturate(pow(u, turbine_b.x) * turbine_b.y) : 0.0;
        float grad = u > 0.0 ? pow(u, turbine_b.z) * turbine_b.w : 0.0;
        float sub_t = u > 0.0 ? saturate(pow(u, turbine_c.x) * turbine_c.y) : 0.0;
        float core = blade + add_t;
        if (turbine_c.w > .5) {
            core *= core;
        } else {
            core *= tint.a;
        }
        float inner = u > 0.0 ? saturate(core * grad) : 0.0;
        a = (inner + turbine_c.z - sub_t) * vertex_a;
    } else if (radial.x > 0) {
        // DStone_IdleRune_FakeLight_MAT: Fresnel ring + RadialGradientExponential + polar fire.
        float3 n = normalize(i.n);
        float3 v = normalize(-i.p);
        float facing = 1.0 - max(dot(n, v), 0.0);
        float schlick = facing <= 0.0 ? 0.04 : 0.96 * pow(facing, 5.0) + 0.04;
        float fresnel_in = radial_shape.x * schlick;
        float fresnel = fresnel_in <= 0.0 ? 0.0 : min(pow(fresnel_in, radial_shape.y), 1.0) * vertex_a;
        float dist = length(uv - .5);
        float rad = radial_gradient(dist, radial.x, radial.y);
        float fire = 1.0;
        if (count > 0) {
            float noise = radial_gradient(dist, radial.z, radial.w);
            fire = saturate(noise * mask(0, polar_uv(uv), ddx_uv, ddy_uv, true));
        }
        a = saturate((fresnel + rad + fire) * vertex_a);
    } else {
        for (int k = 0; k < 3; ++k) {
            if (k < count && k + 1 != (int)ramp_control.x) {
                float2 luv = layer_flags[k] > 1.5 ? i.uv1 : uv;
                if (k == 0 && (wave_x.z != 0 || wave_y.z != 0)) {
                    float wx = wave_x.z != 0
                        ? sin((uv.y / max(wave_x.x, 1e-4) + mode.x * wave_x.y) * 6.28318531) * wave_x.z : 0;
                    float wy = wave_y.z != 0
                        ? sin((uv.x / max(wave_y.x, 1e-4) + mode.x * wave_y.y) * 6.28318531) * wave_y.z : 0;
                    luv += float2(wx, wy);
                }
                bool is_polar = layer_polar[k] > .5;
                if (is_polar) {
                    luv = polar_uv(luv);
                }
                float m = mask(k, luv, ddx_uv, ddy_uv, is_polar);
                a = layer_op[k] > .5 ? a * m : a + m;
            }
        }
    }
    if (shape.x > 0) {
        float3 v = normalize(-i.p);
        float ndv = layer_polar.w > .5 ? max(dot(normalize(i.n), v), 0.0) : abs(dot(normalize(i.n), v));
        float facing = 1.0 - ndv;
        if (layer_polar.w > .5) {
            float schlick = facing <= 0.0 ? 0.04 : 0.96 * pow(facing, 5.0) + 0.04;
            float f_in = shape.x * schlick;
            a *= f_in <= 0.0 ? 0.0 : pow(f_in, shape.y);
        } else {
            // A negative power is strongest where the surface faces the viewer.
            a *= shape.x * pow(shape.y < 0 ? ndv : facing, abs(shape.y));
        }
    }
    if (shape.z > 0) {
        // Riot's LinearGradient: pow(max(0, uv.y * GradientMult), GradientPower). The meshes' V
        // runs from 1 at the narrow base to 0 at the open end.
        a *= pow(max(0, uv.y * shape.z), shape.w);
    }
    a = saturate(a - dissolve.x);
    a *= edge_fade(i.uv.x, edge_u) * edge_fade(i.uv.y, edge_v);
    float heat = 1;
    [branch] if (flame_cut.z > .5) {
        float grain = erodeMap.Sample(wrap, map_uv(uv, erode_uv, flame.w)).r;
        float fall = pow(max(1 - i.uv.y, 1e-4), flame.x) * flame.y;
        heat = saturate(1 + flame.z - fall * (.35 + 1.3 * grain) - (1 - grain) * .35);
        heat *= a;
        a *= smoothstep(flame_cut.x, max(flame_cut.y, flame_cut.x + .01), heat);
    }
    float3 added = 0;
    [branch] if (erode_info.x > .5 && erode_info.y > 0) {
        float grain = erodeMap.Sample(wrap, map_uv(uv, erode_uv, erode_info.w)).r;
        float softness = 1.0 / erode_info.z;
        float left = (grain - erode_info.y * (1 + softness)) / softness + 1;
        a *= saturate(left);
        if (erode_edge.w > 0) {
            added += erode_edge.rgb * saturate(1 - abs(left - .5) / (erode_edge.w * erode_info.z));
        }
    }
    float flow = 1;
    [branch] if (flow_info.x > .5) {
        flow = flowMap.Sample(wrap, map_uv(uv, flow_uv, flow_info.w)).r;
        if (flow_white.w > .5) flow = linear_from_srgb(flow.xxx).x;
        float vein = saturate(pow(max(flow, 1e-4), flow_info.y));
        added += flow_white.rgb * vein;
        a *= lerp(flow_info.z, 1, vein);
    }
    if (rim.w > 0) {
        float edge = 1 - abs(dot(normalize(i.n), normalize(-i.p)));
        added += rim.rgb * pow(max(edge, 1e-4), rim.w);
    }
    [branch] if (screen.x > 0) {
        // The gun's own surface behind this pixel, back in view meters.
        float stored = depthMap.Load(int2(i.clip.xy), 0);
        float behind = projection[2][3] / (stored + projection[2][2]);
        a *= saturate((behind + i.p.z) / screen.x);
    }
    // Riot's opacity: fire * gradient * ParticleColor.a * VertexColor.a, saturated. Radial and
    // turbine modes already fold VertexColor.a (and non-square turbine's tint.a) into `a`.
    float raw = a;
    float outer_vc = (radial.x > 0 || turbine_a.w > .5) ? 1.0 : vertex_a;
    float outer_alpha = (turbine_a.w > .5 && turbine_c.w <= .5) ? 1.0 : tint.a;
    float raw_op = raw * outer_alpha * outer_vc;
    if (style.w > 0) {
        float radius = 2 * length(uv - .5);
        float dot_mask = 1 - smoothstep(.18, .26, radius) + .35 * pow(saturate(1 - radius), 6);
        raw_op *= dot_mask * i.color.a;
    }
    float opacity = saturate(raw_op);
    float3 c = tint.rgb;
    if (mode.w > .5 && mode.w < 1.5) {
        // The LUT is sampled at the unpowered opacity and can be desaturated (VALORANT's Saturation
        // and Saturation Multiplier on DStone_v3_IdleRune_Godrays_MAT).
        float brightness = opacity;
        if (flame_cut.z > .5) brightness = heat;
        else if (ramp_control.y > 2.5) brightness = flow;
        else if (ramp_control.y > 1.5) brightness = saturate(raw);
        else if (ramp_control.y > .5) brightness = uv.y;
        if (ramp_control.x > .5) {
            brightness = mask((int)ramp_control.x - 1, uv, ddx_uv, ddy_uv, false);
            if (ramp_control.w > .5) {
                brightness = frac(brightness + ramp_control.z);
            }
        }
        float3 ramp_color = ramp.Sample(clamped, float2(pow(brightness, color_info.x), .5)).rgb;
        if (color_extra.z > .5) {
            // The ramp images keep a dark but nonzero left edge. Subtract it so the transparent
            // tail adds no color and the LUT floor is zero.
            ramp_color = max(ramp_color - ramp.Sample(clamped, float2(0, .5)).rgb, 0);
        }
        float luma = dot(ramp_color, float3(.3, .59, .11));
        c *= lerp(ramp_color, luma.xxx, color_extra.x) * color_extra.y;
    } else if (mode.w > 2.5) {
        // A painted effect: its own colors, read at the same place as the first layer.
        float2 at = layer_uv(uv, 0);
        c *= layer_clamp[0] > .5 ? ramp.Sample(clamped, at).rgb : ramp.Sample(wrap, at).rgb;
    } else if (mode.w > 1.5) {
        float u = camera.x * color_info.y + color_info.z;
        float v = clamp(raw_op * color_info.w, -.99, .99);
        c *= ramp.Sample(wrap, float2(u, v)).rgb * (1 + camera.w * raw_op);
        if (color_info.x != 1.0) {
            c = pow(max(c, 0.0), color_info.x);
        }
        if (color_extra.x != 0.0 || color_extra.y != 1.0) {
            float luma = dot(c, float3(.3, .59, .11));
            c = lerp(c, luma.xxx, color_extra.x) * color_extra.y;
        }
    }
    if (emission.w > .5) {
        // The muzzle atlas alpha is a silhouette; its RGB carries the shaded flame interior.
        float detail = linear_from_srgb(layer0.Sample(clamped, layer_uv(uv, 0)).ggg).x;
        c = lerp(emission.rgb, c, detail);
    }
    c += added;
    [branch] if (screen.y > .5) {
        float3 behind = behindMap.Load(int3(i.clip.xy, 0)).rgb;
        c *= screen.z > .5 ? linear_from_srgb(behind) : behind;
        // Only the gun and the arms are lit, not the world behind them.
        if (screen.y > 1.5 && depthMap.Load(int2(i.clip.xy), 0) >= 1) c = 0;
    }
    // BLEND_TranslucentGreyTransmittance: emissive * opacity + background * (1 - opacity). The
    // HDR layer keeps the premultiplied emission; ps_composite tone maps it after the bloom.
    return float4(c * opacity, style.x > .5 ? 0 : opacity);
}

)HLSL"
R"HLSL(
// ---- post: bloom and tone mapping of the effect layer ----
cbuffer Post : register(b1) {
    float4 post_a;  // texel size xy of the source, highlight threshold z, bloom strength w
    float4 post_b;  // soft knee x, bloom size y, bg_is_srgb z, exposure in front of the film curve w (0: AgX)
    float4 post_c;  // x: the frame behind has factors (factorMap)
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
    float knee = max(post_b.w > 0 ? post_b.x / post_b.w : post_b.x, 1e-4); // the threshold is meant after the exposure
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

// An ACES fit and its exact inverse, to bring the drawn frame to scene light and back. Without its exposure of
// 1 / 0.6: effects are authored far above 1, and with it a bright red turns to peach.
float3 film(float3 c) {
    c = mul(float3x3(.59719, .35458, .04823, .07600, .90834, .01566, .02840, .13383, .83777), c);
    c = (c * (c + .0245786) - .000090537) / (c * (c * .983729 + .4329510) + .238081);
    return saturate(mul(float3x3(1.60475, -.53108, -.07367, -.10208, 1.10813, -.00605, -.00327, -.07276, 1.07602), c));
}
float3 scene_light(float3 c) {
    c = saturate(mul(float3x3(0.6430382, 0.3111868, 0.0457755, 0.0592687, 0.9314365, 0.0092949, 0.0059619, 0.0639290, 0.9301184), saturate(c)));
    const float3 a = 1 - .983729 * c, b = .0245786 - .4329510 * c;
    c = (sqrt(b * b + 4 * a * (.000090537 + .238081 * c)) - b) / (2 * a);
    return mul(float3x3(1.7647410, -0.6757777, -0.0889633, -0.1470279, 1.1602515, -0.0132237, -0.0363368, -0.1624364, 1.1987733), c);
}

)HLSL"
#include "../film_shader.inc"
R"HLSL(
Texture2D<float4> frameMap : register(t0);
RWTexture2D<float4> sceneLight : register(u0);
// The frame behind as the light it was, for the game's shaders that bend or tint it.
[numthreads(8, 8, 1)]
void cs_scene(uint3 at : SV_DispatchThreadID) {
    float3 c = frameMap.Load(int3(at.xy, 0)).rgb;
    sceneLight[at.xy] = float4(clamp(scene_light(post_b.z > .5 ? c : linear_from_srgb(c)), 0, 3), 1);
}

Texture2D bloomMap : register(t1);
Texture2D bgMap : register(t2);
Texture2D factorMap : register(t3); // light on the picture behind, with post_c.x only

float4 ps_composite(Screen i) : SV_Target {
    float4 base = layer0.Sample(clamped, i.uv);
    float3 glow = bloomMap.Sample(clamped, i.uv).rgb;
    float3 factor = 1;
    [branch] if (post_c.x > 0) factor = max(factorMap.Sample(clamped, i.uv).rgb, 0);
    float lit = max(max(abs(factor.r - 1), abs(factor.g - 1)), abs(factor.b - 1));
    // Most of the frame has no effect light: below AgX's black point it changes no pixel, so keep the frame.
    [branch] if (base.a <= 0 && lit < 1e-3 && max(max(base.r + glow.r * post_a.w, base.g + glow.g * post_a.w),
                                    base.b + glow.b * post_a.w) < 1e-4) discard;
    float3 bg_sample = bgMap.Sample(clamped, i.uv).rgb;
    float3 bg_lin = post_b.z > .5 ? bg_sample : linear_from_srgb(bg_sample);
    float3 hdr = base.rgb + glow * post_a.w;
    float3 attenuated = bg_lin * factor * (1 - saturate(base.a));
    [branch] if (post_b.w > 0) {
        hdr *= post_b.w;
        // As in the game: the frame behind back to scene light, the effects on it, then one curve for the sum.
        // A faint light keeps its color, and only a really bright core turns white.
        // A clipped white in the frame comes back as 25 and more; under smoke it counts as a lit wall, else it shines through.
        float a = saturate(base.a);
        float3 behind = scene_light(bg_lin);
        behind = lerp(behind, min(behind, 3), saturate(4 * a)) * (1 - a);
        // The frame keeps its pixels (its own way through the curve and back), the light on top follows the game's curve.
        // Light cast on what is behind (a factor above 1) comes the same way; one below 1 darkens the frame itself.
        float3 kept = behind * min(factor, 1);
        return float4(srgb(film(kept) + max(ue_film(behind * factor + hdr) - ue_film(kept), 0)), 1);
    }
    // Low-radiance tails (godrays, bloom halo) blend linearly so they never lift dark pixels;
    // bright HDR cores smoothly hand over to AgX on the full sum so highlights never clip flat.
    float k = saturate(max(hdr.r, max(hdr.g, hdr.b)));
    float3 out_lin = lerp(attenuated + agx(hdr), agx(attenuated + hdr), k);
    return float4(srgb(out_lin), 1);
}
)HLSL"
