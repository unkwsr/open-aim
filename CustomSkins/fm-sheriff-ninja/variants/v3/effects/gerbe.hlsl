cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
float3 lin3(float3 c){return pow(c,2.2);}
P vs_droite(V v){P o;float sc=length(modelView[0].xyz);float4 q=mul(modelView,float4(0,7.,10.5,1));float f=abs(q.z)/(540.*projection[1][1]);q.xy+=v.uv*250.*f;float z=abs(q.z),d=(z-7.*sc)/z;q.xyz*=d;o.p=mul(projection,q);o.uv=v.uv;o.q=0;return o;}
float4 ps_main(P i):SV_TARGET{float t=timing.x;float g=t-1.355,pe=0.;if(t<1.){g=t-.435;pe=1.;}float T=pe>.5?.17:.37;if(g<0.||g>T)discard;float k=g/T;float2 p=i.uv;if(pe>.5){p=(p+float2(.10,-.02))/.52;}
 float r=length(p),a=atan2(p.y,p.x)*57.29578;if(a<-90.)a+=360.;static const float3 J[10]={float3(97,.92,24),float3(79,.55,20),float3(118,.34,16),float3(143,.66,17),float3(158,.44,13),float3(178,.80,12),float3(193,.50,13),float3(214,.42,17),float3(238,.24,20),float3(55,.22,24)};
 float gr=pe>.5?smoothstep(0.,.35,k):smoothstep(0.,.16,k);float R=.17;for(int m=0;m<10;m++){float d=abs(a-J[m].x-5.*sin(r*5.+m*2.))/J[m].z;R=max(R,.17+(J[m].y-.03)*gr*pow(saturate(1.-d*.88),3.3));}
 float cre=.19+smoothstep(.50,1.,k)*.62;float e=min(R-r,(r-cre)*.9+.05*vn(p*9.));float ga=smoothstep(-60.,-20.,a)*(1.-smoothstep(245.,268.,a));float al=smoothstep(0.,.022,e)*ga;
 float2 h=floor(p*7.),c=frac(p*7.)-.5;float go=step(.90,hs(h+3.))*smoothstep(.16,.09,length(c*float2(1.,.45)))*step(R,r)*smoothstep(.95,.5,r)*ga*smoothstep(.1,.3,k);
 float hal=exp(-r*r*(pe>.5?9.:7.))*(1.-smoothstep(.10,.42,k))*.95;float3 C=lin3(wE);float A=hal;float s=max(al,go)*(1.-smoothstep(.88,1.,k));float n=s+A*(1.-s);float3 cs=lerp(lin3(wS),lin3(wE),(1.-wR)*.55*smoothstep(.0,.12,e));C=(cs*s+C*A*(1.-s))/max(n,1e-4);if(n<.01)discard;return float4(srgb(C),n);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
