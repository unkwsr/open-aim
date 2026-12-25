R"HLSL(
// Props of a finisher (a dragon's head, chains, a crystal), drawn into the effects' HDR layer:
// premultiplied linear light, tone mapped and bloomed together with the particles.
cbuffer Prop : register(b0) {
    column_major float4x4 view_projection;
    column_major float4x4 place;
    float4 eye;
    float4 tint;
    float4 glow;
    float4 rim;
    float4 options;
    float4 bones[384];
};
Texture2D base_map : register(t0);
Texture2D light_map : register(t1);
SamplerState wrap : register(s0);

struct Input {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD1;
};

Pixel vs(Input i) {
    float3 p = 0, n = 0;
    [unroll] for (uint k = 0; k < 4; ++k) {
        const uint b = i.joints[k] * 3;
        const float3x4 m = float3x4(bones[b], bones[b + 1], bones[b + 2]);
        p += mul(m, float4(i.position, 1)) * i.weights[k];
        n += mul((float3x3)m, i.normal) * i.weights[k];
    }
    Pixel o;
    o.world = mul(place, float4(p, 1)).xyz;
    o.clip = mul(view_projection, float4(o.world, 1));
    if (options.w > 0) o.clip.z = o.clip.w; // a sky dome shows only where nothing else was drawn
    o.normal = mul((float3x3)place, n);
    o.uv = i.uv;
    return o;
}

float hash(float3 p) {
    p = frac(p * .1031);
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}
float noise(float3 p) {
    const float3 c = floor(p), f = smoothstep(0, 1, p - c);
    return lerp(lerp(lerp(hash(c), hash(c + float3(1, 0, 0)), f.x),
                     lerp(hash(c + float3(0, 1, 0)), hash(c + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash(c + float3(0, 0, 1)), hash(c + float3(1, 0, 1)), f.x),
                     lerp(hash(c + float3(0, 1, 1)), hash(c + float3(1, 1, 1)), f.x), f.y), f.z);
}

float4 ps(Pixel i) : SV_Target {
    const float4 base = base_map.Sample(wrap, i.uv);
    const float3 light = options.y > 0 ? light_map.Sample(wrap, i.uv).rgb : 0;
    if (options.x > 0 && base.a < .33) discard;
    const float3 view = normalize(eye.xyz - i.world);
    float3 normal = normalize(i.normal);
    if (dot(normal, view) < 0) normal = -normal;
    const float edge = pow(1 - saturate(dot(normal, view)), 3);
    const float day = options.w > 0 ? 1 : .3 + .25 * normal.y + .75 * saturate(dot(normal, float3(.42, .74, .52)));
    float3 color = base.rgb * tint.rgb * day + light * glow.rgb + rim.rgb * edge;
    if (options.y <= 0) color += base.rgb * glow.rgb * .5;
    float alpha = 1;
    // Nothing of a finisher stands right in front of the eye.
    const float open = options.w > 0 ? 1 : smoothstep(.8, 2.5, length(eye.xyz - i.world));
    if (rim.w < .5) {
        if (open < 1 && hash(floor(i.clip.xyx)) >= open) discard;
        // Solid props appear and leave through a burning edge.
        const float left = noise(i.world * 9) * .7 + noise(i.world * 27) * .3 - (1 - glow.w) * 1.05;
        if (glow.w < 1 && left < 0) discard;
        if (glow.w < 1) color += (rim.rgb + light * glow.rgb + .15) * 3 * saturate(1 - left * 12);
    } else {
        alpha = saturate(base.a * tint.w + edge * .35 * step(.001, dot(rim.rgb, 1))) * glow.w * open;
    }
    return float4(color * alpha, rim.w > 1.5 ? 0 : alpha);
}
)HLSL"
