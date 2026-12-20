R"HLSL(
cbuffer Overlay : register(b0) {
    float4 rects[24];
    float4 colors[24];
    float2 center;
    float scope;
    float stretch;
    uint count;
    uint textured;
    float spreadRadius;
    float scopeDot;
    uint scopeStyle;
    float3 scopePad;
};
Texture2D housing : register(t0);
SamplerState scopeSampler : register(s0);

float4 vs_main(uint id : SV_VertexID) : SV_Position {
    return float4(id == 2 ? 3 : -1, id == 1 ? -3 : 1, 0, 1);
}

float segment(float2 p, float2 a, float2 b) {
    float2 v = b - a;
    return length(p - a - v * saturate(dot(p - a, v) / dot(v, v)));
}

float4 over(float4 behind, float4 front) {
    return float4(behind.rgb * (1 - front.a) + front.rgb * front.a,
                  behind.a * (1 - front.a) + front.a);
}

float reticle_alpha(float2 q, float radius) {
    float2 v = abs(q);
    float reticle = 1 - smoothstep(.2, .65, min(v.x, v.y));
    float distanceToMark = segment(v, float2(265, 25), float2(276, 25));
    distanceToMark = min(distanceToMark, segment(v, float2(276, 0), float2(276, 25)));
    distanceToMark = min(distanceToMark, segment(v, float2(255, 0), float2(255, 6)));
    float hardware = 1 - smoothstep(.6, 1.4, distanceToMark);
    hardware = max(hardware, 1 - smoothstep(2.1, 2.9,
        segment(v, float2(0, 246), float2(0, 286))));
    distanceToMark = min(segment(v, float2(105, 264), float2(245, 225)),
        segment(v, float2(21, 264), float2(105, 264)));
    float angle = atan2(v.y, max(.0001, q.x));
    if (angle >= .14 && angle <= .39)
        distanceToMark = min(distanceToMark, min(abs(radius - 279), abs(radius - 286)));
    hardware = max(hardware, 1 - smoothstep(.1, .9, distanceToMark));
    return max(reticle * .78, hardware);
}

// port: app/sniper-scopes.js:38-59 (drawScope, tick) @f74986c
float4 scoped(float2 p) {
    float opacity = smoothstep(0, 1, scope);
    float scale = center.y * 2 / 572 * (1 + .12 * (1 - opacity));
    float2 q = p / float2(scale * stretch, scale);
    float2 v = abs(q);
    float y = 286 - v.y;
    float wedge = y < 65 ? lerp(390, 464, saturate(y / 65))
                         : lerp(464, 512, saturate((y - 65) / 15));
    if (y < 80 && v.x > wedge)
        return 0;

    float radius = length(q);
    float mask = smoothstep(319.6, 320.4, radius);
    float3 textureColor = 0;
    if (textured && v.x <= 512 && v.y <= 286)
        textureColor = housing.Sample(scopeSampler, q / float2(1024, 572) + .5).rgb;

    float alpha = reticle_alpha(q, radius) * (1 - mask);
    float3 ink = float3(8, 10, 11) / 255;
    return float4((textureColor * mask + ink * alpha) * opacity, (mask + alpha) * opacity);
}

// port: app/sniper-scopes.js:29-34 (drawWardenScope, tick) @91eb5be
float4 warden_scoped(float2 p) {
    float opacity = smoothstep(0, 1, scope);
    float zoomScale = 1 + .12 * (1 - opacity);
    float size = center.y * 2 * (.60 / .276) * zoomScale;
    float2 uv = p / float2(size * stretch, size) + .5;
    float4 housingSample = 0;
    if (textured && all(uv >= 0) && all(uv <= 1))
        housingSample = housing.Sample(scopeSampler, uv);

    float reticleScale = center.y * 2 * (.60 / 320) * zoomScale;
    float2 q = p / float2(reticleScale * stretch, reticleScale);
    float radius = length(q);
    float lens = 1 - smoothstep(319.6, 320.4, radius);
    float alpha = reticle_alpha(q, radius) * lens;
    float3 ink = float3(8, 10, 11) / 255;
    float4 behind = float4(housingSample.rgb * housingSample.a, housingSample.a);
    return over(behind, float4(ink, alpha)) * opacity;
}

// port: app/sniper-scopes.js:35-48 (drawTourScope, tick)
float4 tour_scoped(float2 p) {
    float opacity = smoothstep(0, 1, scope);
    float zoomScale = 1 + .12 * (1 - opacity);
    float sightHeight = center.y * 2 * zoomScale;
    float sightWidth = sightHeight * (1600.0 / 900.0) * stretch;
    float2 uv = p / float2(sightWidth, sightHeight) + .5;
    float4 tex = 0;
    if (textured && all(uv >= 0) && all(uv <= 1))
        tex = housing.SampleLevel(scopeSampler, uv, 0);
    float horizontalReach = sightWidth * .335;
    float verticalReach = sightHeight * .32;
    float halfWidth = max(.75, sightHeight / 900.0) * .5;
    float lineAlpha = 0;
    if (abs(p.x) <= horizontalReach && abs(p.y) <= halfWidth + .5)
        lineAlpha = max(lineAlpha, 1 - smoothstep(max(0.0, halfWidth - .5), halfWidth + .5, abs(p.y)));
    if (abs(p.y) <= verticalReach && abs(p.x) <= halfWidth + .5)
        lineAlpha = max(lineAlpha, 1 - smoothstep(max(0.0, halfWidth - .5), halfWidth + .5, abs(p.x)));
    float4 behind = float4(tex.rgb * tex.a, tex.a);
    return over(behind, float4(1.0, 198.0 / 255.0, 69.0 / 255.0, lineAlpha * .65)) * opacity;
}

float4 ps_main(float4 position : SV_Position) : SV_Target {
    float2 p = position.xy - center;
    float4 result = scope > 0
        ? (scopeStyle == 2 ? tour_scoped(p) : scopeStyle == 1 ? warden_scoped(p) : scoped(p))
        : float4(0, 0, 0, 0);
    if (spreadRadius > 0) {
        float distanceToRing = abs(length(p / float2(stretch, 1)) - spreadRadius);
        result = over(result, float4(1, 1, 1, .65 * (1 - smoothstep(.1, .9, distanceToRing))));
    }
    for (uint i = 0; i < count; ++i) {
        if (scope > 0) {
            float dotAlpha = 1 - smoothstep(scopeDot - .5, scopeDot + .5, length(p));
            result = over(result, float4(colors[i].rgb, colors[i].a * dotAlpha));
        } else if (all(p >= rects[i].xy) && all(p < rects[i].zw))
            result = over(result, colors[i]);
    }
    return result;
}
)HLSL"
