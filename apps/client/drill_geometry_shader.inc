R"(
cbuffer Camera : register(b0) {
    row_major float4x4 camera;
    AgentShadowParams agentShadows;
    SsaoParams ssaoParams;
};

struct Vertex {
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float3 world : TEXCOORD0;
    float depth : TEXCOORD1;
    nointerpolation float4 surface : TEXCOORD2;
    float4 local : TEXCOORD3;
    nointerpolation float4 extent : TEXCOORD4;
};

Vertex vs(float3 position : POSITION, float4 color : COLOR, float4 surface : SURFACE0,
          float4 local : SURFACE1, float4 extent : SURFACE2) {
    Vertex output;
    output.surface = surface;
    output.local = local;
    output.extent = extent;
    output.position = mul(float4(position, 1), camera);
    output.color = color;
    output.world = position;
    output.depth = output.position.w;
    return output;
}

// studio-surface-native-v1: Studio tile pattern, ported from the web block material
// (CnrSARj_.js alProject / alPixelSize / alSurfacePattern "tile", plus the "squares" edits).
float studio_hash(float2 cell) {
    return frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453123);
}

float3 studio_tile(float3 base, float3 seam, float size, float3 world) {
    float3 n = abs(cross(ddx(world), ddy(world)));
    float2 p = n.y >= n.x && n.y >= n.z ? world.xz : (n.x >= n.z ? world.zy : world.xy);
    float px = max(length(ddx(p)), length(ddy(p))) + 1e-6;
    bool squares = size < 0;
    float tile = abs(size);
    float grout = tile * (squares ? .005 : .03);
    float2 cell = p / tile;
    float2 f = abs(frac(cell) - .5);
    float edge = (.5 - max(f.x, f.y)) * tile;
    float face = smoothstep(grout - px, grout + px, edge);
    float shade = squares ? 1 : .90 + .20 * studio_hash(floor(cell));
    float3 patterned = lerp(seam, base * shade, face);
    float3 far = lerp(base, seam, squares ? .0199 : .11);
    float fade = squares ? smoothstep(tile * .05, tile * .2, px) : smoothstep(tile * .12, tile * .5, px);
    return lerp(far, patterned, 1 - fade);
}

// studio-industrial-native-v1: web aimIndustrialSurface. The 128x128 sin-hash noise texture with
// linear filtering is evaluated here directly (bilinear over the same hashed texels).
float studio_texel(float2 c) {
    c = fmod(fmod(c, 128) + 128, 128);
    float v = sin(c.x * 127.1 + c.y * 311.7) * 43758.5453;
    return frac(v);
}

float studio_noise(float2 p) {
    float2 cell = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    float a = studio_texel(cell), b = studio_texel(cell + float2(1, 0));
    float c = studio_texel(cell + float2(0, 1)), d = studio_texel(cell + float2(1, 1));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float3 studio_industrial(float3 base, float3 local, float3 extent, float3 world, bool grid,
                         float scale) {
    float3 dist = max(extent - abs(local), 0);
    float second = max(min(dist.x, dist.y), min(max(dist.x, dist.y), dist.z));
    float width = max(fwidth(second), .001);
    float edge = 1 - smoothstep(.045 - width, .045 + width, second);
    float inset = smoothstep(.045, .075, second) * (1 - smoothstep(.075, .16, second));
    float height = saturate((local.y + extent.y) / max(extent.y * 2, .01));
    float3 n = abs(cross(ddx(world), ddy(world)));
    float2 tp = n.y >= max(n.x, n.z) ? world.xz : (n.x >= n.z ? world.zy : world.xy);
    float tpx = max(length(ddx(tp)), length(ddy(tp)));
    float fineFade = 1 - smoothstep(.004, .025, tpx);
    float mediumFade = 1 - smoothstep(.03, .12, tpx);
    float mottle = studio_noise(tp * 2.7);
    float aggregate = studio_noise(tp * 19);
    float fine = studio_noise(tp * 95);
    float pores = (1 - smoothstep(.12, .23, fine)) * fineFade;
    float shade = 1 + (mottle - .5) * .045 + (aggregate - .5) * .055 * mediumFade +
                  (fine - .5) * .025 * fineFade - pores * .04;
    float3 color = base * lerp(.9, 1.065, height) * shade * (1 - inset * .11);
    color = lerp(color, color * 1.32 + .019, edge * .8);
    float tile = max(scale, .25);
    float2 gp = world.xz / tile;
    float2 gd = (.5 - abs(frac(gp) - .5)) * tile;
    float gpx = max(length(ddx(world.xz)), length(ddy(world.xz)));
    float gridLine = 1 - smoothstep(.012 - gpx, .012 + gpx, min(gd.x, gd.y));
    float fade = 1 - smoothstep(.03, .15, gpx);
    float3 gridded = lerp(color, color * 1.35 + .008, gridLine * .65 * fade);
    return grid ? gridded : color;
}

// studio-crates-native-v1: web studio-crate-surface.mjs + studio-crate-occlusion.mjs.
cbuffer Crates : register(b1) {
    float4 crateEye;
    uint4 crateCount;
};
struct CrateBox { float4 box; float4 axis; };
Texture2D<float> crateLabel : register(t15);
Texture2D<float> wallLabel : register(t16);
StructuredBuffer<CrateBox> crateBoxes : register(t17);
SamplerState crateSampler : register(s3);

float crate_occlusion(float3 p) {
    float ao = 1;
    for (uint j = 0; j < crateCount.x; ++j) {
        CrateBox c = crateBoxes[j];
        float3 delta = p - c.box.xyz;
        float3 q = abs(float3(dot(delta.xz, c.axis.zw), delta.y,
                              dot(delta.xz, float2(-c.axis.w, c.axis.z)))) -
                   float3(c.axis.x, c.box.w, c.axis.y);
        float d = length(max(q, 0)) + min(max(q.x, max(q.y, q.z)), 0);
        if (d < .004 || d > 1.6) continue;
        float fade = 1 - smoothstep(.8, 1.6, d);
        ao *= 1 - .34 * exp(-d * 3.4) * fade;
    }
    return max(ao, .45);
}

float3 studio_crate(float3 base, float3 seam, float scale, float kind, float3 world,
                    float3 local, float3 extent) {
    bool floorKind = kind > 3.5 && kind < 4.5, wallKind = kind > 4.5;
    float3 n = abs(cross(ddx(world), ddy(world)));
    bool top = n.y >= n.x && n.y >= n.z;
    float2 p = top ? world.xz : (n.x >= n.z ? float2(world.z, world.y) : world.xy);
    float2 uv = p / max(scale, .25), f = frac(uv);
    float2 dist = min(f, 1 - f) * scale;
    float px = max(length(ddx(p)), length(ddy(p))) + .00001;
    float edge = 1 - smoothstep(.002 - px, .002 + px, min(dist.x, dist.y));
    // Plain crates also outline each box face (the web reads the face UV border, 1 px wide).
    float3 inside = max(extent - abs(local), 0);
    float second = max(min(inside.x, inside.y), min(max(inside.x, inside.y), inside.z));
    float frame = 1 - smoothstep(0, max(fwidth(second), .0001), second);
    edge = (!floorKind && !wallKind) ? max(edge, frame) : edge;
    // Labels read left to right on every face: +X and -Z sides and tops run the other way.
    float2 flip = top ? float2(1, crateEye.y > world.y ? -1 : 1)
                      : float2(n.x >= n.z ? (crateEye.x > world.x ? -1 : 1)
                                          : (crateEye.z > world.z ? 1 : -1), 1);
    float2 tuv = uv * flip * float2(1, -1);
    float label = wallKind ? wallLabel.Sample(crateSampler, tuv) : crateLabel.Sample(crateSampler, tuv);
    float mask = floorKind ? edge : max(edge, label);
    float3 color = floorKind ? base : base * lerp(.88, 1.04, smoothstep(0, 3.7, world.y));
    return lerp(color, seam, saturate(mask));
}

// studio-light-native-v1: web Studio lights (BiMsX6Xn.js r0) and the sun shadow map (UL).
cbuffer StudioLight : register(b2) {
    row_major float4x4 shadowViewProjection;
    float4 sunDirection;
    float4 sunLight;
    float4 skyLight;
    float4 fillBackDirection;
    float4 fillBack;
    float4 fillSideDirection;
    float4 fillSide;
    float4 bounceLight;
    float4 litFloor;
    float4 shadowParams;
};
Texture2D<float> blockShadow : register(t18);
SamplerComparisonState blockShadowSampler : register(s4);

float4 shadow_vs(float3 position : POSITION, float4 color : COLOR, float4 surface : SURFACE0,
                 float4 local : SURFACE1, float4 extent : SURFACE2) : SV_POSITION {
    return mul(float4(position, 1), shadowViewProjection);
}

float block_shadow(float3 world, float3 normal) {
    float4 p = mul(float4(world + normal * shadowParams.z, 1), shadowViewProjection);
    float2 uv = p.xy / p.w * float2(.5, -.5) + .5;
    float depth = p.z / p.w + shadowParams.y;
    float lit = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            lit += blockShadow.SampleCmpLevelZero(blockShadowSampler,
                                                  uv + float2(x, y) * shadowParams.x, depth);
    return lit / 9;
}

float3 to_linear(float3 c) { return c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4); }
float3 to_display(float3 c) { c = max(c, 0); return c <= .0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - .055; }

// The lit floor keeps the color it had before (the approved brightness); sides, shade and
// shadow follow the web's light ratios.
float3 studio_lit(float3 color, float3 world, float3 normal) {
    float sun = max(0, dot(normal, sunDirection.xyz)) * block_shadow(world, normal);
    float3 light = skyLight.rgb * (.5 * normal.y + .5) + sunLight.rgb * sun +
                   fillBack.rgb * max(0, dot(normal, fillBackDirection.xyz)) +
                   fillSide.rgb * max(0, dot(normal, fillSideDirection.xyz)) +
                   bounceLight.rgb * max(0, -normal.y);
    return to_display(to_linear(saturate(color)) * light / litFloor.rgb);
}

float4 ps(Vertex vertex) : SV_TARGET {
    // Derivatives stay outside the branch: the pattern runs for every pixel, flat blocks keep color.
    float3 base = vertex.color.rgb;
    float size = vertex.surface.w != 0 ? vertex.surface.w : 1;
    float3 tiled = studio_tile(vertex.color.rgb, vertex.surface.rgb, size, vertex.world);
    vertex.color.rgb = vertex.surface.w != 0 ? tiled : vertex.color.rgb;
    float3 concrete = studio_industrial(base, vertex.local.xyz, vertex.extent.xyz,
                                        vertex.world, vertex.local.w > 1.5, abs(size));
    float3 crate = studio_crate(base, vertex.surface.rgb, abs(size), vertex.local.w,
                                vertex.world, vertex.local.xyz, vertex.extent.xyz);
    vertex.color.rgb = vertex.local.w > 2.5 ? crate
                     : vertex.local.w > .5  ? concrete : vertex.color.rgb;
    // Contact shadow only on crate surfaces, like the web (it darkens indirect light there).
    if (vertex.local.w > 2.5 && crateCount.x > 0) {
        vertex.color.rgb *= lerp(1, crate_occlusion(vertex.world), .6);
    }
    float3 normal = normalize(cross(ddy(vertex.world), ddx(vertex.world)));
    if (sunDirection.w > .5 && vertex.extent.w > .5) {
        // Face the camera: blocks draw with no culling, so take the side we see.
        float3 facing = dot(normal, crateEye.xyz - vertex.world) < 0 ? -normal : normal;
        vertex.color.rgb = studio_lit(vertex.color.rgb, vertex.world, facing);
    }
    float visibility = agent_ground_visibility(vertex.world, normal, agentShadows);
    visibility *= sample_ssao(vertex.position.xy, vertex.depth, ssaoParams);
    return float4(vertex.color.rgb * visibility, vertex.color.a);
}

float ssao_ps(ScreenVertex input) : SV_Target {
    return horizon_ssao(input.position.xy, ssaoParams);
}
)"
