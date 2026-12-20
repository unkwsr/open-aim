R"(
struct SsaoParams {
    float4 projection;
    float4 extent;
};

Texture2D<float> aoDepth : register(t12);
Texture2D<float> aoImage : register(t13);

struct ScreenVertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

ScreenVertex screen_vs(uint vertex : SV_VertexID) {
    ScreenVertex output;
    output.uv = float2((vertex << 1) & 2, vertex & 2);
    output.position = float4(output.uv * float2(2, -2) + float2(-1, 1), 1, 1);
    return output;
}

float linear_depth(float depth, SsaoParams params) {
    return params.projection.w / (depth + params.projection.z);
}

float sample_ssao(float2 position, float depth, SsaoParams params) {
    if (params.extent.x == 0 || depth >= 60) {
        return 1;
    }
    float2 sampleUV = position * params.extent.zw * params.extent.xy - .5;
    int2 origin = int2(floor(sampleUV));
    float2 blend = frac(sampleUV);
    float sum = 0, weights = 0;
    [unroll] for (int y = 0; y < 2; ++y) {
        [unroll] for (int x = 0; x < 2; ++x) {
            int2 p = clamp(origin + int2(x, y), int2(0, 0), int2(params.extent.xy) - 1);
            float raw = aoDepth.Load(int3(p, 0));
            float diff = abs(linear_depth(raw, params) - depth);
            float weight = (x ? blend.x : 1 - blend.x) * (y ? blend.y : 1 - blend.y);
            weight *= raw < 1 ? 1 - smoothstep(.035, .3, diff) : 0;
            sum += weight * aoImage.Load(int3(p, 0));
            weights += weight;
        }
    }
    return weights > .001 ? sum / weights : 1;
}

float3 ao_position(int2 p, float raw, SsaoParams params) {
    float2 ndc = ((float2(p) + .5) / params.extent.xy) * float2(2, -2) + float2(-1, 1);
    return float3(ndc * params.projection.xy, 1) * linear_depth(raw, params);
}

float3 ao_neighbor(int2 p, SsaoParams params) {
    p = clamp(p, int2(0, 0), int2(params.extent.xy) - 1);
    return ao_position(p, aoDepth.Load(int3(p, 0)), params);
}

float horizon_ssao(float2 position, SsaoParams params) {
    static const float radius = .6, thickness = .3, intensity = .7, power = 1.5, fade = 60;
    static const float2 directions[8] = {
        float2(1, 0), float2(.7071, .7071), float2(0, 1), float2(-.7071, .7071),
        float2(-1, 0), float2(-.7071, -.7071), float2(0, -1), float2(.7071, -.7071)
    };
    int2 pixel = int2(position);
    float raw = aoDepth.Load(int3(pixel, 0));
    float3 center = ao_position(pixel, raw, params);
    if (raw >= 1 || center.z >= fade) {
        return 1;
    }
    float3 left = center - ao_neighbor(pixel - int2(1, 0), params);
    float3 right = ao_neighbor(pixel + int2(1, 0), params) - center;
    float3 up = center - ao_neighbor(pixel - int2(0, 1), params);
    float3 down = ao_neighbor(pixel + int2(0, 1), params) - center;
    float3 dx = abs(left.z) < abs(right.z) ? left : right;
    float3 dy = abs(up.z) < abs(down.z) ? up : down;
    if (dot(dx, dx) == 0) dx = left + right;
    if (dot(dy, dy) == 0) dy = up + down;
    float3 normal = cross(dx, dy);
    float normalSq = dot(normal, normal);
    if (normalSq < 1e-16) {
        return 1;
    }
    normal *= rsqrt(normalSq);
    float2 pixelRadius = radius * params.extent.xy / (2 * params.projection.xy * center.z);
    float occlusion = 0;
    [loop] for (uint direction = 0; direction < 8; ++direction) {
        float horizon = 0;
        [unroll] for (uint step = 1; step <= 4; ++step) {
            int2 p = pixel + int2(round(directions[direction] * pixelRadius * (step * .25)));
            if (any(p < 0) || any(p >= params.extent.xy) || all(p == pixel)) {
                continue;
            }
            float sampleDepth = aoDepth.Load(int3(p, 0));
            if (sampleDepth >= 1) {
                continue;
            }
            float3 delta = ao_position(p, sampleDepth, params) - center;
            float distanceSq = dot(delta, delta);
            float angle = dot(delta, normal) * rsqrt(max(distanceSq, 1e-8));
            float weight = saturate(1 - distanceSq / (radius * radius));
            weight *= 1 - smoothstep(thickness, radius, abs(delta.z));
            horizon = max(horizon, (angle - .025) * weight);
        }
        occlusion += horizon;
    }
    float visibility = pow(saturate(1 - intensity * (occlusion / 8)), power);
    return lerp(visibility, 1, smoothstep(.8 * fade, fade, center.z));
}

)"
