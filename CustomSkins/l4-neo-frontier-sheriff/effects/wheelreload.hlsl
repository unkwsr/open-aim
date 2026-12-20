cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float k:TEXCOORD1;};
P vs_main(V v){
 P o;float4 p=mul(modelView,float4(0.,0.,0.,1.));
 p.xy+=v.uv*length(modelView[0].xyz)*5.8;
 o.p=mul(projection,p);o.uv=v.uv;o.k=1.;return o;
}
float4 ps_main(P i):SV_TARGET{
 float r=length(i.uv);
 return float4(tint.rgb,timing.z*(.14*exp(-4.*r*r)+.11*exp(-32.*(r-.38)*(r-.38)))*(1.-smoothstep(.65,1.,r)));
}
