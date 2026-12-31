#define BLADE 1
cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InputV {float3 p:POSITION; float3 rgb:NORMAL; float2 uv:TEXCOORD0;};
struct OutputV {float4 p:SV_POSITION; float4 phase:TEXCOORD0;float u:TEXCOORD1;};
float flame(float4 phase) {
 float t=frac(timing.x*2)*4;
 float4 w=saturate(1-abs(t-float4(0,1,2,3)));
 w.x+=saturate(t-3);
 return dot(w,phase);
}
OutputV vs_main(InputV i){
 OutputV o;
 o.phase=float4(i.rgb,i.uv.x);
 o.u=i.uv.y;
 float4 view=mul(modelView,float4(i.p,1));
#ifdef BLADE
 // Animate the exported shell with the exported idle flame mask.
 float lift=flame(o.phase);
 view.y+=.011*lift*lift*smoothstep(12.,18.,i.p.z);
#endif
 o.p=mul(projection,view);
 return o;
}
float4 ps_main(OutputV i):SV_TARGET {
 float f=flame(i.phase);
#ifdef BLADE
 float gain=.76;
#else
 float gain=saturate(1-abs(timing.x-.215)*5.5)*sin(3.14159*saturate(i.u));
#endif
 return float4((tint.rgb+float3(0,.10,.018)*f*f)*f*gain*timing.z,1);
}
