// AVFX 1. D3D11 constants are shared by all parts of this effect.
// timing = seconds since trigger, animation phase, visibility envelope, ADS.
cbuffer Frame : register(b0) {
    float4x4 projection, modelView, normalView;
    float4 tint, timing;
};
struct Input {float3 pos:POSITION; float3 normal:NORMAL; float2 uv:TEXCOORD0;};
struct Pixel {float4 pos:SV_POSITION; float3 view:TEXCOORD0; float3 n:TEXCOORD1; float2 uv:TEXCOORD2;};
Pixel vs_main(Input v) {
    Pixel p;
    float4 view=mul(modelView,float4(v.pos,1));
    view.xy+=float2(.0033*sin(v.uv.x*14.+timing.x*16.),.0023*cos(v.uv.x*21.-timing.x*13.))*sin(v.uv.x*3.14);
    p.pos=mul(projection,view);
    p.view=view.xyz;
    p.n=mul((float3x3)normalView,v.normal);
    p.uv=v.uv;
    return p;
}
float4 ps_main(Pixel p):SV_TARGET {
 float u=p.uv.x, t=timing.x / 0.315;
 float v=2.*p.uv.y-1.;
 float wav=.12*sin(17.*u-11.*t)+.053*sin(43.*u+7.*v-22.*t);
 float head=1.57*t+.065, tail=1.57*t-.64;
 float mask=smoothstep(tail-.16,tail+.16,u)*(1.-smoothstep(head-.13,head+.06,u));
 float band=abs(v+wav);
 float fog=1.-smoothstep(.21,.99,band);
 float ink=1.-smoothstep(.25,.71,band+.09*sin(26.*u-12.*t));
 float streak=exp2(-100.*pow(abs(v+wav+.29+.12*sin(9.*u-13.*t)),2.));
 float3 col=tint.rgb*(.072+.095*(1.-ink)+.51*streak)+float3(.013,.008,.027);
 float a=saturate(.54*fog+.58*ink)*mask*timing.z*tint.a;
 return float4(col,a);
}
