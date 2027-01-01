cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
static const float RL=1.;struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;};float3 lin3(float3 c){return pow(c,2.2);}
Q vs_droite(V v){Q o;o.p=mul(projection,mul(modelView,float4(v.p,1)));o.uv=v.uv;return o;}
float4 ps_main(Q i):SV_TARGET{float t=timing.x,u=saturate(i.uv.x/.76),v=saturate((i.uv.y-.12)/(.86-.12));float vis=smoothstep(0,0.03,t)*(1.-smoothstep(0.22,0.31,t))+smoothstep(1.28,1.32,t)*(1.-smoothstep(1.42,1.52,t));if(vis<.01)discard;
 float lg=smoothstep(0.,.05,u)*(1.-smoothstep(.55,1.,u));float ep=lerp(1.,.45,smoothstep(.1,.9,u));if(v>ep)discard;float w=v/ep;
 float b=exp(-pow((w-.035)/.045,2.)),li=0.;for(int m=0;m<4;m++){float z=.20+m*.20+.07*sin(u*5.+m*2.1)+.05*(vn(float2(u*6.-t*6.,m*4.))-.5);li+=exp(-pow((w-z)/.022,2.))*smoothstep(.25,.7,vn(float2(u*5.-t*7.,m*7.+2.)));}
 float vo=(1.-smoothstep(.55,1.,w))*(.62+.22*vn(float2(w*7.,u*3.-t*4.)));float a=saturate(b+vo+li*.8)*lg*vis*lerp(.75,1.,RL);
 float3 o=lerp(lin3(wP),lin3(wQ),saturate(.12+.5*vn(float2(w*5.+3.,u*4.-t*5.))+.3*(1.-w)));o=lerp(o,lin3(wN),saturate(b+li*.75)*(.35+.65*wR));return float4(srgb(o),a);}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
