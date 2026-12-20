cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float k:TEXCOORD1;};
P vs_main(V v){
 P o;float4 p=mul(modelView,float4(v.p,1.));
 o.p=mul(projection,p);o.uv=v.uv;
 float3 n=normalize(mul((float3x3)normalView,v.n));
 o.k=.18+.49*saturate(dot(n,normalize(float3(-.6,.66,.42))))+.5*pow(1.-abs(dot(normalize(-p.xyz),n)),3.);
 return o;
}
float4 ps_main(P i):SV_TARGET{
 float3 c=lerp(float3(.22,.14,.055),float3(.98,.75,.31),i.k);
 c=lerp(c, tint.rgb+.22,i.uv.x);
 return float4(c,1.);
}
