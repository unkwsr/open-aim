cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 kN=float3(0.9,0.25,0.02),kE=float3(0.44,0.06,0.01),kT=float3(0.46,0.06,0.01),kF=float3(0.44,0.06,0.01),kV=float3(1,0.22,0.04);
float3 lin3(float3 c){return pow(max(c,0.),2.2);}
void mel(inout float3 C,inout float A,float3 c,float a){a=saturate(a);float n=a+A*(1.-a);C=(c*a+C*A*(1.-a))/max(n,1e-4);A=n;}
P vs_droite(V v){P o;float3 p=float3(lerp(5.8,13.6,v.uv.x*.5+.5),0,lerp(2.6,10.9,v.uv.y*.5+.5));o.p=mul(projection,mul(modelView,float4(p.yzx,1)));o.uv=v.uv;o.q=p;return o;}
float4 ps_main(P i):SV_TARGET{float t=timing.x;if(t<.40||t>1.12)discard;float n=fb(float2(i.q.x*.5-t*1.5,i.q.z*.7+t*2.));float f=smoothstep(.40,.50,t)*(1.-smoothstep(.0,.35,smoothstep(.88,1.12,t)*1.35-n*.5));float r=length(i.uv);
 float a=f*lerp(1.,.80,smoothstep(.6,1.3,r));if(a<.01)discard;return float4(srgb(lerp(lin3(kF)*.2,lin3(kF)*.95,n*n)),a*.96);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
