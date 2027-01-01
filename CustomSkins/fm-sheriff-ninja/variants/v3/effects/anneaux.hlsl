cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
static const float2 TL[10]={float2(0.22,0.45),float2(0.37,0.4),float2(0.46,0.4),float2(0.58,0.42),float2(1.3,0.38),float2(1.4,0.4),float2(1.5,0.45),float2(0.5,0.24),float2(0.64,0.3),float2(1.66,0.32)};struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 n:TEXCOORD1;nointerpolation float2 k:TEXCOORD2;};
float3 lin3(float3 c){return pow(c,2.2);}
Q vs_droite(V v){Q o;float id=floor(v.uv.y/4.+.2);float fin=id>6.5?1.:0.;float2 T=TL[int(id+.1)];float k=(timing.x-T.x)/(T.y+.10);o.p=(k<0.||k>1.)?float4(0,0,-9,1):mul(projection,mul(modelView,float4(v.p,1)));o.uv=float2(v.uv.x,v.uv.y-4.*id);o.n=normalize(mul((float3x3)modelView,v.n));o.k=float2(k,fin);return o;}
float4 ps_main(Q i,bool av:SV_IsFrontFace):SV_TARGET{if(MIR<0.)av=!av;float k=i.k.x;if(k<0.||k>1.)discard;float u=saturate((i.uv.x-.1)/.8),v=saturate(i.uv.y);
 float tete=smoothstep(-.12,.46,k)*1.25,queue=smoothstep(.45,1.,k)*1.12;float n=vn(float2(u*5.,v*1.5+timing.x*2.));
 float pr=smoothstep(0.,.22,tete-u)*smoothstep(0.,.22,u-queue+.06);float la=(i.k.y>.5?.48:.60)*pow(pr,.6)*(.90+.2*n);float e=la-abs(v-.5);float a=smoothstep(0.,.035,e);if(a<.02)discard;
 if(i.k.y>.5)return float4(srgb(lerp(lin3(wM),lin3(wN),.35+.5*wR)),a*.62);
 float w=saturate((v-.5)/max(la,.01)*.5+.5);float bord=1.-smoothstep(0.,.10,e);float re=exp(-pow((w-.72+.08*sin(u*9.+n*3.))/.055,2.))*(.35+.65*smoothstep(.45,.8,n));float re2=exp(-pow((w-.30)/.04,2.))*.45*smoothstep(.5,.8,1.-n);
 float nv=abs(i.n.z);float cyl=sqrt(saturate(1.-pow(2.*w-1.,2.)));float3 o=lerp(lin3(wA),lin3(wB),saturate(-.04+.86*cyl*(.35+.75*w)+.20*n*nv));o=lerp(o,lerp(lin3(wN),lin3(wH),.7),saturate(re+re2+bord*.55*(.35+.65*wR)+smoothstep(.80,1.,u/max(tete,.01))*.45*wR));
 return float4(srgb(saturate(o)),a*lerp(.90,1.,bord));}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
