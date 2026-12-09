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

float4 ps(Vertex vertex) : SV_TARGET {
    // Derivatives stay outside the branch: the pattern runs for every pixel, flat blocks keep color.
    float3 base = vertex.color.rgb;
    float size = vertex.surface.w != 0 ? vertex.surface.w : 1;
    float3 tiled = studio_tile(vertex.color.rgb, vertex.surface.rgb, size, vertex.world);
    vertex.color.rgb = vertex.surface.w != 0 ? tiled : vertex.color.rgb;
    float3 concrete = studio_industrial(base, vertex.local.xyz, vertex.extent.xyz,
                                        vertex.world, vertex.local.w > 1.5, abs(size));
    vertex.color.rgb = vertex.local.w > .5 ? concrete : vertex.color.rgb;
    float3 normal = normalize(cross(ddy(vertex.world), ddx(vertex.world)));
    float visibility = agent_ground_visibility(vertex.world, normal, agentShadows);
    visibility *= sample_ssao(vertex.position.xy, vertex.depth, ssaoParams);
    return float4(vertex.color.rgb * visibility, vertex.color.a);
}

float ssao_ps(ScreenVertex input) : SV_Target {
    return horizon_ssao(input.position.xy, ssaoParams);
}
)"
