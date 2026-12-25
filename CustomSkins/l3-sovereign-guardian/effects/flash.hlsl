cbuffer Frame:register(b0) {float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V { float3 p:POSITION;float3 mask:NORMAL;float2 uv:TEXCOORD0; };
struct O { float4 p:SV_POSITION;float alpha:TEXCOORD0;};
O vs_main(V i){
 O o;
 float4 p=mul(modelView,float4(i.p,1));
 p.xy+=float2(i.uv.x-.5,.5-i.uv.y)*(.24+.14*saturate(timing.x*18));
 o.p=mul(projection,p);
 o.alpha=i.mask.x;
 return o;
}
float4 ps_main(O i):SV_TARGET{
 float alpha=i.alpha*saturate(1.-timing.x/.105)*timing.z;
 return float4(lerp(tint.rgb,float3(1,.98,.91),i.alpha*i.alpha)*alpha*1.6,1);
}
