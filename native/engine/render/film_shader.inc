R"HLSL(
// VALORANT's film curve: Unreal's own (FilmToneMap in TonemapCommon.ush, with the gamut and blue steps around it) at
// its default numbers, which is what the game's maps use. Linear sRGB in, linear sRGB out. Unlike the ACES fit it
// keeps bright orange orange and red red; greys come out as before.
float3 ue_film(float3 c) {
    static const float3 lum = float3(.2722287, .6740818, .0536895);
    float3 a = mul(float3x3(.6131915, .3395121, .0473663, .0702069, .9163358, .0134500, .0206189, .1095673, .8696067), max(c, 0));
    float y = max(dot(a, lum), 1e-6);
    float3 away = a / y - 1;
    float expand = (1 - exp2(-4 * dot(away, away))) * (1 - exp2(-4 * y * y));
    a = lerp(a, mul(float3x3(1.3701991, -.3292051, -.0636683, -.0834471, 1.0971185, -.0108619, -.0257998, -.0986568, 1.2039829), a), expand);
    float3 p = mul(float3x3(.6698482, .1263965, .2037553, .0431454, .7723943, .1844603, -.0053224, .0036166, 1.0017059), a);
    // the glow of dark saturated colors and the darker reds
    float top = max(p.r, max(p.g, p.b)), low = min(p.r, min(p.g, p.b));
    float saturation = (max(top, 1e-10) - max(low, 1e-10)) / max(top, 1e-2);
    float chroma = sqrt(max(p.b * (p.b - p.g) + p.g * (p.g - p.r) + p.r * (p.r - p.b), 0));
    float bright = (p.r + p.g + p.b + 1.75 * chroma) / 3;
    float x = (saturation - .4) / .2, bend = max(1 - abs(.5 * x), 0);
    float glow = .025 * (1 + sign(x) * (1 - bend * bend));
    p *= 1 + (bright <= .16 / 3 ? glow : bright >= .16 ? 0 : glow * (.08 / bright - .5));
    float2 wheel = float2(2 * p.r - p.g - p.b, 1.7320508 * (p.g - p.b));
    float hue = dot(wheel, wheel) < 1e-12 ? 0 : degrees(atan2(wheel.y, wheel.x));
    float red = smoothstep(0, 1, 1 - abs(2 * hue / 135));
    p.r += red * red * saturation * (.03 - p.r) * .18;
    float3 w = max(mul(float3x3(1.4514393, -.2365107, -.2149286, -.0765538, 1.1762297, -.0996759, .0083161, -.0060324, .9977163), p), 0);
    w = lerp(dot(w, lum).xxx, w, .96);
    float3 l = log2(max(w, 1e-10)) * .30103;
    float3 toe = .9 / (1 + exp(-3.9111111 * (l + .3902772)));
    float3 shoulder = 1.04 - 1.56 / (1 + exp(2.2564103 * (l + .6061863)));
    float3 straight = .88 * (l + .9016409);
    toe = l < -.3902772 ? toe : straight;
    shoulder = l > -.6061863 ? shoulder : straight;
    float3 t = 1 - saturate((l + .3902772) / -.2159091);
    w = lerp(toe, shoulder, (3 - 2 * t) * t * t);
    w = max(lerp(dot(w, lum).xxx, w, .93), 0);
    return saturate(mul(float3x3(1.7716613, -.6976575, -.0741376, -.1353734, 1.2802354, -.1448503, -.0249505, -.1447631, 1.1699533), w));
}
)HLSL"
