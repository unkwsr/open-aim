R"HLSL(
// How the light on a gun is shown. MEASURED, not read from the game's files: gun_light above against VALORANT's own menu pictures of
// 16 guns, sorted brightness of the whole gun (10, 25, 50, 75, 95, 99 percent points) and mean saturation. Unreal's default film curve
// is right for bright paint but gives dark paint a tenth of the picture, 2x / (1 + 2x) is right for dark paint but makes metal flat
// and colors pale. So dark light takes mostly the second (.7) and from brightness .05 to .3 it goes over to the film curve; 1.12 gives
// the colors back what the lift takes. The skin's own light keeps the film curve, its strengths were matched with it. The two are
// joined as a screen blend, so there is no step where own light fades out on paint.
float3 gun_film(float3 all, float3 lit) {
    static const float3 lum = float3(.2126, .7152, .0722);
    lit = max(lit, 0);
    float3 shown = lerp(ue_film(lit), 2 * lit / (1 + 2 * lit), .7 * (1 - smoothstep(.05, .3, dot(lit, lum))));
    shown = saturate(lerp(dot(shown, lum).xxx, shown, 1.12));
    return 1 - (1 - shown) * (1 - ue_film(max(all - lit, 0)));
}
)HLSL"
