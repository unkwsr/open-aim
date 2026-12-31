cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 kN=float3(0.9,0.25,0.02),kE=float3(0.44,0.06,0.01),kT=float3(0.46,0.06,0.01),kF=float3(0.44,0.06,0.01),kV=float3(1,0.22,0.04);
float seg(float t,float a,float A,float b,float B){return lerp(A,B,saturate((t-a)/(b-a)));}
float front(float t){return t<.45?seg(t,.38,34.,.45,25.):t<.55?seg(t,.45,25.,.55,12.):t<.66?seg(t,.55,12.,.66,0.):seg(t,.66,0.,.74,-7.);}
struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 l:TEXCOORD1;};float3 lin3(float3 c){return pow(max(c,0.),2.2);}
void mel(inout float3 C,inout float A,float3 c,float a){a=saturate(a);float n=a+A*(1.-a);C=(c*a+C*A*(1.-a))/max(n,1e-4);A=n;}

Q vs_droite(V v){Q o;o.p=mul(projection,mul(modelView,float4(v.p,1)));o.uv=v.uv;o.l=v.p;return o;}
float4 ps_main(Q i):SV_TARGET{float t=timing.x;if(t<.36||t>.80)discard;float3 p=i.l.zxy;float a=vn(float2(i.uv.x*13.,p.x*.10+t*5.)),b=vn(float2(i.uv.x*31.,p.x*.16+t*8.));
 float d=p.x-front(t)+(a-.5)*13.;float o=smoothstep(-5.,-3.,d)*(1.-smoothstep(3.5,9.,d));o*=smoothstep(.34,.60,a*.6+b*.4)*smoothstep(.36,.42,t)*(1.-smoothstep(.70,.80,t));if(o<.01)discard;
 return float4(srgb(lin3(kF)*(.6+.6*b)),o*.93);}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
