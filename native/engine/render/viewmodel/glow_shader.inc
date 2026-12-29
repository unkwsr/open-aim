R"HLSL(
// Weapon glow passes (glow.cpp). Linear HDR throughout; the target is sRGB encoded UNORM unless
// glow_mix.w says the target view decodes sRGB itself.
cbuffer Glow : register(b0) {
    float4 glow_texel; // xy texel size of the source, z threshold, w knee
    float4 glow_mix;   // x effect light share, y radius, z strength, w 1 = target holds sRGB codes
    float4 glow_flags; // x emissive layer bound, y before copy bound
};
Texture2D sourceMap : register(t0);
Texture2D beforeMap : register(t1);
Texture2D afterMap : register(t2);
Texture2D bloomMap : register(t3);
SamplerState linearClamp : register(s0);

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

float3 glow_linear(float3 c) {
    if (glow_mix.w < .5) return c;
    c = saturate(c);
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

float3 glow_encode(float3 c) {
    if (glow_mix.w < .5) return c;
    c = saturate(c);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - 0.055;
}

// Half size: one bilinear tap at a half size pixel center averages a 2x2 block.
float4 ps_threshold(Screen i) : SV_Target {
    float3 c = 0;
    if (glow_flags.x > .5) c += max(sourceMap.Sample(linearClamp, i.uv).rgb, 0);
    if (glow_flags.y > .5) {
        float3 added = glow_linear(afterMap.Sample(linearClamp, i.uv).rgb)
                     - glow_linear(beforeMap.Sample(linearClamp, i.uv).rgb);
        c += max(added, 0) * glow_mix.x;
    }
    c = min(c, 32); // no single sample may flood the chain
    float peak = max(max(c.r, c.g), c.b);
    float knee = max(glow_texel.w, 1e-4);
    float soft = clamp(peak - glow_texel.z + knee, 0, 2 * knee);
    soft = soft * soft / (4 * knee);
    float weight = peak > 1e-4 ? max(soft, peak - glow_texel.z) / peak : 0;
    return float4(c * weight, 1);
}

float4 ps_down(Screen i) : SV_Target {
    float2 t = glow_texel.xy;
    float3 c = sourceMap.Sample(linearClamp, i.uv).rgb * 4;
    c += sourceMap.Sample(linearClamp, i.uv + float2(-t.x, -t.y)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(t.x, -t.y)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(-t.x, t.y)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(t.x, t.y)).rgb;
    return float4(c / 8, 1);
}

// Added onto the next larger level (blend one, one), scaled by the radius.
float4 ps_up(Screen i) : SV_Target {
    float2 t = glow_texel.xy;
    float3 c = 0;
    c += sourceMap.Sample(linearClamp, i.uv + float2(-2 * t.x, 0)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(2 * t.x, 0)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(0, -2 * t.y)).rgb;
    c += sourceMap.Sample(linearClamp, i.uv + float2(0, 2 * t.y)).rgb;
    c += 2 * sourceMap.Sample(linearClamp, i.uv + float2(-t.x, -t.y)).rgb;
    c += 2 * sourceMap.Sample(linearClamp, i.uv + float2(t.x, -t.y)).rgb;
    c += 2 * sourceMap.Sample(linearClamp, i.uv + float2(-t.x, t.y)).rgb;
    c += 2 * sourceMap.Sample(linearClamp, i.uv + float2(t.x, t.y)).rgb;
    return float4(c / 12 * glow_mix.y, 0);
}

// Full size, blend one, one: adds the step from the current color to color + glow, so an sRGB
// coded target ends up at encode(linear(color) + glow) without reading it back.
float4 ps_composite(Screen i) : SV_Target {
    float3 g = bloomMap.Sample(linearClamp, i.uv).rgb * glow_mix.z;
    if (max(max(g.r, g.g), g.b) < 1.0 / 1024) discard;
    if (glow_mix.w < .5) return float4(g, 0);
    float3 bg = afterMap.Sample(linearClamp, i.uv).rgb;
    return float4(max(glow_encode(glow_linear(bg) + g) - saturate(bg), 0), 0);
}
)HLSL"
