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
};

Vertex vs(float3 position : POSITION, float4 color : COLOR, float4 surface : SURFACE) {
    Vertex output;
    output.surface = surface;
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

float4 ps(Vertex vertex) : SV_TARGET {
    // Derivatives stay outside the branch: the pattern runs for every pixel, flat blocks keep color.
    float size = vertex.surface.w != 0 ? vertex.surface.w : 1;
    float3 tiled = studio_tile(vertex.color.rgb, vertex.surface.rgb, size, vertex.world);
    vertex.color.rgb = vertex.surface.w != 0 ? tiled : vertex.color.rgb;
    float3 normal = normalize(cross(ddy(vertex.world), ddx(vertex.world)));
    float visibility = agent_ground_visibility(vertex.world, normal, agentShadows);
    visibility *= sample_ssao(vertex.position.xy, vertex.depth, ssaoParams);
    return float4(vertex.color.rgb * visibility, vertex.color.a);
}

float ssao_ps(ScreenVertex input) : SV_Target {
    return horizon_ssao(input.position.xy, ssaoParams);
}
)"
