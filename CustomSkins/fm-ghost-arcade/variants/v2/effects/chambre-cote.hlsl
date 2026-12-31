cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
// lueur vue de cote entre les deux bagues, allumee a 3.98 s de l'inspection (comme dans les videos)
P vs_droite(V v){P o;float3 q=float3(0,7.7+v.p.y*1.7,13.9-v.p.x*3.5);o.p=mul(projection,mul(modelView,float4(q,1)));o.uv=float2(-v.p.x,v.p.y);o.q=v.p;return o;}
float4 ps_main(P i):SV_TARGET{float T=timing.x;float2 u=i.uv;float a=(1-u.x)*3.5,b=(1+u.x)*3.5;float e=exp(-a*a*.55-u.y*u.y*3.)+.9*exp(-b*b*.55-u.y*u.y*3.);float3 C=lerp(float3(1.,.09,.006),float3(1.,.62,.10),saturate(e));float A=saturate(e*.95)*(1-smoothstep(.75,1.,abs(u.y)));float2 x=float2(u.x*3.5,u.y*1.7);
 float t=smoothstep(.12,.22,abs(frac(x.x*2.4-T*2.)-.5));float k=step(x.y,.55+.22*t)*step(-.75,x.y);C=lerp(C,lerp(float3(1.,.07,.004),float3(1.,.42,.05),t*step(.1,abs(frac(x.y*2.2)-.5))),k*.9);A=max(A,k*.9);
 return float4(srgb(saturate(C)),saturate(A)*saturate(timing.x*12.));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
