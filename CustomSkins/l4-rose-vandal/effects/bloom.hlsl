cbuffer Frame : register(b0) {float4x4 projection,modelView,normalView; float4 tint,timing;};
struct V {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P {float4 screen:SV_POSITION;float3 p:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 view:TEXCOORD3;float aux:TEXCOORD4;};
P vs_main(V v){
 P o;float t=timing.x,u=timing.y;float3 p=v.p; o.aux=1.;
 
 float seed=floor(v.uv.x*100.+.001)*.01;
 float f=saturate((u-.32*seed)*1.48);
 float spin=f*(5.+floor(v.uv.y*100.+.001)*.11);
 float2x2 r=float2x2(cos(spin),sin(spin),-sin(spin),cos(spin));
 p.yz=mul(r,p.yz);p.xz=mul(r,p.xz);
 o.aux=smoothstep(.0,.07,f)*(1.-smoothstep(.58,1.,f));
 p*=.63*sqrt(o.aux);
 p+=float3(1,12,23)+(v.n*float3(.72,1.10,.60)+float3(-4.,2.,4.))*(.11+.89*f)+float3(2.*sin(seed*22.+6.*f),-10.*f*f,2.*cos(seed*13.+f*7.));
 
 o.view=mul(modelView,float4(p,1)).xyz;
 o.screen=mul(projection,float4(o.view,1));o.p=p;
 o.n=mul((float3x3)normalView,v.n);o.uv=v.uv;return o;
}
float4 ps_main(P i):SV_TARGET{
 float t=timing.x,u=timing.y;
 float3 p=i.p, dye=tint.rgb;
 float rim=1.-saturate(abs(dot(normalize(i.n),normalize(i.view))));
 float wave=.5+.5*sin(p.z*.37+p.y*.45+sin(p.x*.6+t*4.)-t*6.);
 
 float2 b=frac(i.uv*100.+.001)*2.5-1.;
 b.x*=1.12+.25*b.y; b.y+=.15*exp2(-12.*b.x*b.x);clip(.87-dot(b,b));
 float3 n=normalize(cross(ddx(i.view),ddy(i.view)));
 float k=.14+.67*abs(dot(n,float3(.28,.81,.46)))+.25*i.uv.y;
 return float4(dye*k+float3(.014,.002,.02),saturate(i.aux*2.));
}
