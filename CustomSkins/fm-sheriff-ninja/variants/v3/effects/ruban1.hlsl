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
float4 ps_main(Q i):SV_TARGET{float t=timing.x,u=saturate(i.uv.x),v=saturate(i.uv.y);float vis=smoothstep(.09,.13,t)*(1.-smoothstep(.56,.63,t));if(vis<.01)discard;
 float lg=smoothstep(0.,.06,u)*(1.-smoothstep(.22,.80,u));float ep=lerp(.85,.18,smoothstep(0.,.7,u))*RL;float d=v-.03;if(d<0.||v>ep)discard;
 float b=exp(-pow(d/.022,2.));float li=pow(vn(float2(v*26.,u*1.5-t*2.)),5.)*1.6;float vo=(1.-smoothstep(.10,ep,v))*(.50+.25*vn(float2(v*9.,u*2.-t*3.)))*lerp(.55,1.,RL);
 float a=saturate(b*.95+vo+li*.35*(1.-v))*lg*vis;float3 o=lerp(lin3(wP),lin3(wQ),saturate(.25+li*.6+(1.-u)*.25));o=lerp(o,lin3(wN),saturate(b*(.35+.65*wR)+li*.35));return float4(srgb(o),a);}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
