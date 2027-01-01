cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};static const float3 K=float3(1.000,0.227,0.471);
Q vs_droite(V v){Q o;float z=v.p.z;float3 p=v.p+v.n*.22*sin(3.14*saturate(v.uv.x));o.p=mul(projection,mul(modelView,float4(p,1)));o.uv=v.uv;o.q=v.p;return o;}
float4 ps_main(Q i):SV_TARGET{float t=timing.x,z=i.q.z;float F=lerp(4.,78.,saturate(t/.34)),B=F-lerp(26.,34.,saturate(t/.3));
 float a=smoothstep(B,B+12.,z)*(1.-smoothstep(F-5.,F,z))*(1.-smoothstep(.30,.40,t));float al=saturate((z-B)/(F-B)),pr=pow(sin(3.14*pow(al,1.35)),.8)*(.72+.5*vn(float2(z*.22,t*7.)));float ac=abs(i.uv.y*2.-1.);a*=1.-smoothstep(pr-.25,pr,ac);if(a<.01)discard;float n=.80+.35*vn(i.q.xz*.35+t*9.);
 float3 c=lerp(K,float3(1,1,1),.32*a);return float4(c,saturate(a*n*.88));}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
