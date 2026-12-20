cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float k:TEXCOORD1;};
P vs_main(V v){
 P o;
 float3 a=mul(modelView,float4(-9.35,1.65,-4.24,1.)).xyz;
 float3 b=mul(modelView,float4(6.2,1.65,-4.24,1.)).xyz;
 float3 side=normalize(cross(a,b)+float3(1e-7,0.,0.));
 float u=v.uv.x*.5+.5;
 float3 pos=lerp(a,b,u)+side*v.uv.y*length(modelView[0].xyz)*1.6;
 o.p=mul(projection,float4(pos,1.));o.uv=float2(u,v.uv.y);o.k=1.;return o;
}
float4 ps_main(P i):SV_TARGET{
 float x=i.uv.x,y=abs(i.uv.y);
 float core=1.-smoothstep(.025,.135,y);
 float halo=exp(-y*4.9);
 float a=(1.-smoothstep(.58,1.,x))*(.93*core+.62*halo);
 return float4(tint.rgb+.26*core,timing.z*saturate(a));
}
