#define REFILL 1
cbuffer Frame:register(b0) {float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V {float3 p:POSITION;float3 mask:NORMAL;float2 uv:TEXCOORD0;};
struct O {float4 p:SV_POSITION;float3 mask:TEXCOORD0;float x:TEXCOORD1;};
O vs_main(V i){
 O o;
 o.p=mul(projection,mul(modelView,float4(i.p,1)));
 o.mask=i.mask;
 o.x=i.p.x;
 return o;
}
float4 ps_main(O i):SV_TARGET{
 float t=timing.x;
 float a=.26+.12*sin(t*6.283+i.mask.y*6.);
#ifdef DRAW
 a=.76*saturate(1.-abs(i.x+126.-t*125.)/15.);
#endif
#ifdef REFILL
 a=.84*saturate(1.-abs(i.x+125.-(t-1.25)*88.)/18.);
#endif
 return float4(tint.rgb*a*i.mask*timing.z,1);
}
