cbuffer Frame : register(b0) {float4x4 projection,modelView,normalView; float4 tint,timing;};
struct V {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P {float4 screen:SV_POSITION;float3 p:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 view:TEXCOORD3;float aux:TEXCOORD4;};
P vs_main(V v){
 P o;float t=timing.x,u=timing.y;float3 p=v.p; o.aux=1.;
  p.xy+=.26*sin(10.*t+p.z*.7); 
 o.view=mul(modelView,float4(p,1)).xyz;
 o.screen=mul(projection,float4(o.view,1));o.p=p;
 o.n=mul((float3x3)normalView,v.n);o.uv=v.uv;return o;
}
float4 ps_main(P i):SV_TARGET{
 float t=timing.x,u=timing.y;
 float3 p=i.p, dye=tint.rgb;
 float rim=1.-saturate(abs(dot(normalize(i.n),normalize(i.view))));
 float wave=.5+.5*sin(p.z*.37+p.y*.45+sin(p.x*.6+t*4.)-t*6.);
  float f=sin(.6*p.z+p.x*.8+t*9.);
 float hot=saturate(.47+.37*f+.4*rim);
 float3 col=dye*hot+float3(.63,.35,.29)*pow(abs(hot),6.);
 return float4(col,timing.z*.92);
}
