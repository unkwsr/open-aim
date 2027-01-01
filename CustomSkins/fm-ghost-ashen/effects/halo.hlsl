cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};static const float3 K=float3(1.000,0.125,0.220);
Q vs_droite(V v){Q o;float4 a=mul(modelView,float4(0,6.8,2.,1)),b=mul(modelView,float4(0,6.8,58.,1));float2 d=normalize(b.xy/-b.z-a.xy/-a.z+1e-5);float4 m=lerp(a,b,v.uv.y*1.3-.15);m.xy+=float2(d.y,-d.x)*v.p.x*length(b.xyz-a.xyz)*.17;o.p=mul(projection,m);o.uv=v.uv;o.q=v.p;return o;}
float4 ps_main(Q i):SV_TARGET{float t=timing.x/.167;float2 u=i.uv*2.-1.;float a=pow(saturate(1.-u.x*u.x),2.)*pow(saturate(1.-u.y*u.y),1.2)*(1.-t)*smoothstep(0.,.1,t);return float4(K,a*.30);}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
