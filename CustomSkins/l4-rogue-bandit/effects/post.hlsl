cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float k:TEXCOORD1;};
P vs_main(V v){
 P o;
 float4 origin=mul(modelView,float4(-7.32,0.,2.04,1.));
 float unit=length(modelView[0].xyz);
 origin.xy+=unit*float2(1.58,1.93)*v.uv;
 origin.z+=unit*.41;
 o.p=mul(projection,origin);
 o.uv=v.uv;
 o.k=1.-.67*timing.w;
 return o;
}
float4 ps_main(P i):SV_TARGET{
 float r2=dot(i.uv,i.uv);
 float light=(.32*exp2(-6.6*r2)+.14*exp2(-27.*r2))*(1.-smoothstep(.52,1.,r2));
 return float4(tint.rgb,light*i.k*timing.z);
}
