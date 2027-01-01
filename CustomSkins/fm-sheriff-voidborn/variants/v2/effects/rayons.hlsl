cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 cS=float3(0.13,0.008,0.004),cM=float3(0.93,0.13,0.04),cH=float3(1,0.36,0.14),cN=float3(0.006,0.001,0.001);
P vs_droite(V v){P o;o.p=mul(projection,mul(modelView,float4(v.p,1)));o.uv=v.uv;o.q=v.p;return o;}
float4 ps_main(P i):SV_TARGET{float u=saturate((i.uv.x-.38)/.7),v=saturate(i.uv.y);float t=timing.x;float cr=1.-smoothstep(.0,.075,abs(u-.86+.55*(v-.5)*(v-.5)));float k=(cr+.04*smoothstep(.2,.9,u))*smoothstep(0.,.15,v)*(1.-smoothstep(.72,1.,v));k*=.75+.35*vn(float2(v*5.-t*.4,i.q.z*.3+t*.2));
 float3 c=pow(lerp(cM,cH,k*k*.6),2.2);return float4(srgb(c),saturate(k*.62));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
