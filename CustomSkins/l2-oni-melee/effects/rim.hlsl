cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;};
OutV vs_main(InV v){
 OutV o; float u=v.uv.x,w=v.uv.y;

 float4 p=mul(modelView,float4(v.pos,1.));
 float2 axis=mul((float3x3)modelView,float3(0.,1.,0.)).xy;
 p.xy+=normalize(float2(-axis.y,axis.x)+1.e-7)*w*length(modelView[0].xyz)*.156;
 o.pos=mul(projection,p);o.uv=v.uv;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float u=i.uv.x;
 float a=(1.-abs(i.uv.y))*smoothstep(.0,.11,u)*(1.-smoothstep(.88,1.,u));
 return float4(.19,1.,.68,a*.91);
}