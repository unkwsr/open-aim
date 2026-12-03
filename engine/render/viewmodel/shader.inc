R"HLSL(
cbuffer Model : register(b0) {
    float4x4 bones[256];
    float4x4 projection;
    float4 tint;
    float4 material;
    float4 emissive;
    float4 surface;
    float4 iridescence;  // mode 1: diffuse offset, contrast, intensity; mode 2: minU, maxU, sheen
};
Texture2D colorMap : register(t0);
Texture2D normalMap : register(t1);
Texture2D ormMap : register(t2);
Texture2D glowMap : register(t3);
Texture2D iridescenceMask : register(t4);
Texture2D iridescenceGradient : register(t5);
SamplerState materialSampler : register(s0);
SamplerState clampedSampler : register(s1);

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
    float4 tangent : TANGENT;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 p : TEXCOORD0;
    float3 n : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 t : TEXCOORD3;
};
Pixel vs_main(Vertex v) {
    float4x4 skin = bones[v.joints.x] * v.weights.x + bones[v.joints.y] * v.weights.y
        + bones[v.joints.z] * v.weights.z + bones[v.joints.w] * v.weights.w;
    Pixel o;
    o.p = mul(skin, float4(v.p, 1)).xyz;
    o.clip = mul(projection, float4(o.p, 1));
    o.n = mul((float3x3)skin, v.n);
    o.t = float4(mul((float3x3)skin, v.tangent.xyz), v.tangent.w);
    o.uv = v.uv;
    return o;
}

float3 srgb(float3 color) {
    return lerp(12.92 * color, 1.055 * pow(max(color, 0), 1.0 / 2.4) - .055,
                step(.0031308, color));
}

float3 sample_normal(Pixel i) {
    float3 n = normalize(i.n);
    float3 m = normalMap.Sample(materialSampler, i.uv).xyz * 2 - 1;
    m.xy *= material.xy;
    if (dot(i.t.xyz, i.t.xyz) > 1e-10) {
        float3 t = normalize(i.t.xyz);
        n = normalize(t * m.x + cross(n, t) * i.t.w * m.y + n * m.z);
    } else {
        float3 px = ddx(i.p);
        float3 py = ddy(i.p);
        float2 ux = ddx(i.uv);
        float2 uy = ddy(i.uv);
        float3 t = cross(py, n) * ux.x + cross(n, px) * uy.x;
        float3 b = cross(py, n) * ux.y + cross(n, px) * uy.y;
        float length2 = max(dot(t, t), dot(b, b));
        if (length2 > 1e-20)
            n = normalize((t * m.x + b * m.y) * rsqrt(length2) + n * m.z);
    }
    return n;
}

float3 blend_iridescence_grad(float3 n, float3 view_pos) {
    // PreludeToChaos_Vandal.blend AK_DemonStone_v1_MI: LayerWeight Facing mapped onto [minU, maxU].
    float facing = 1 - saturate(dot(n, -normalize(view_pos)));
    float u = lerp(iridescence.x, iridescence.y, facing);
    return iridescenceGradient.Sample(clampedSampler, float2(u, .5)).rgb;
}

float4 ps_main(Pixel i) : SV_Target {
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
    clip(color.a - emissive.w);
    color.rgb = pow(max(color.rgb, 0), surface.x);
    float3 n = sample_normal(i);
    float3 orm = ormMap.Sample(materialSampler, i.uv).rgb;
    float3 glow = glowMap.Sample(materialSampler, i.uv).rgb;
    if (surface.w > .5) {
        orm = float3(glow.r, orm.g, orm.r);
        glow = color.rgb * glow.g;
    }
    if (iridescence.w > 1.5) {
        color.rgb = saturate(color.rgb + iridescence.z * blend_iridescence_grad(n, i.p));
    } else if (iridescence.z > 0) {
        // 1P_Iridescence3, recovered from SM5 bytecode: the gradient is read on its diagonal at
        // the facing term plus the albedo red times Diffuse Offset, and blended over the albedo by
        // saturate(AEM.b ^ Contrast * Intensity).
        float facing = saturate(dot(n, -normalize(i.p)));
        float q = facing + color.r * iridescence.x;
        float3 gradient = iridescenceGradient.Sample(materialSampler, float2(q, q)).rgb;
        float weight = saturate(pow(max(iridescenceMask.Sample(materialSampler, i.uv).r, 0), iridescence.y)
                                * iridescence.z);
        color.rgb = saturate(lerp(color.rgb, gradient, weight));
    }
    float roughness = max(.06, material.z * orm.g);
    float metalness = saturate(material.w * orm.b);
    float3 l = normalize(float3(.6, 1, .8));
    float3 h = normalize(l - normalize(i.p));
    float3 v = -normalize(i.p);
    float nl = saturate(dot(n, l));
    float nv = saturate(dot(n, v));
    float nh = saturate(dot(n, h));
    float a2 = roughness * roughness;
    a2 *= a2;
    float denom = nh * nh * (a2 - 1) + 1;
    float d = a2 / (3.14159265 * denom * denom);
    float k = (roughness + 1) * (roughness + 1) * .125;
    float3 f0 = lerp(float3(.04, .04, .04), color.rgb, metalness);
    float3 f = f0 + (1 - f0) * pow(1 - saturate(dot(v, h)), 5);
    float3 spec = f * d / max(.001, 4 * lerp(nl, 1, k) * lerp(nv, 1, k));
    float3 illumination = .52 * orm.r + .96 * nl * float3(1, .89, .745)
        + .32 * saturate(dot(n, normalize(float3(-.8, .2, -.6)))) * float3(.323, .468, .687);
    float3 diffuse = color.rgb * illumination * (1 - metalness) / 3.14159265;
    float3 environment = f0 * orm.r * surface.y * metalness;
    float3 lit = diffuse + spec * nl + environment;
    if (surface.z < .5) {
        if (iridescence.w > 1.5) {
            glow *= blend_iridescence_grad(n, i.p);
        }
        lit += emissive.rgb * glow;
    }
    return float4(srgb(lit), color.a);
}

float4 ps_emissive(Pixel i) : SV_Target {
    float4 color = colorMap.Sample(materialSampler, i.uv) * tint;
    clip(color.a - emissive.w);
    float3 glow = glowMap.Sample(materialSampler, i.uv).rgb;
    if (surface.w > .5) {
        glow = color.rgb * glow.g;
    }
    if (iridescence.w > 1.5) {
        float3 n = sample_normal(i);
        glow *= blend_iridescence_grad(n, i.p);
    }
    return float4(emissive.rgb * glow, 0);
}
)HLSL"
