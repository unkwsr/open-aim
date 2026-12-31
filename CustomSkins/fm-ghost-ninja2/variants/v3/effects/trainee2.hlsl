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
P vs_droite(V v){P o;float d=95.;float4 B=float4(1060,1640,240,680);float sc=length(modelView[0].xyz),s=modelView[2][3]<0.?-1.:1.;float2 q=float2(lerp(B.x,B.y,v.uv.x*.5+.5),lerp(B.z,B.w,.5-v.uv.y*.5));float f=d*sc/(540.*projection[1][1]);o.p=mul(projection,float4((q.x-960.)*f,(540.-q.y)*f,s*d*sc,1));o.uv=q;o.q=0;return o;}
float4 ps_main(P i):SV_TARGET{float t=timing.x-1.50;if(t<0.||t>.17)discard;float2 q=i.uv-float2(1158.,590.);q=float2(q.x*.88+q.y*.48,-q.x*.48+q.y*.88);float vis=smoothstep(0.,.015,t)*(1.-smoothstep(.07,.165,t));
 float a=0;float3 C=0;float L=lerp(430.,260.,smoothstep(.06,.16,t));for(int m=0;m<5;m++){float R=285.+m*13.;float2 p=q-float2(R*.985,34.);float r=length(p),an=atan2(-p.y,-p.x)+.12;float s=an*R;if(s<-14.||an>1.75)continue;float ec=(m-2.)*9.*smoothstep(0.,260.,s);float w=(m==1||m==3?3.:1.8)+9.*smoothstep(0.,260.,s);float f=smoothstep(-14.,10.,s)*(1.-smoothstep(.30,1.,s/L));float g=exp(-pow((r-R-ec)/w,2.));float hal=exp(-pow((r-R-ec)/(w*2.+14.),2.))*.8;float k=saturate(g*(m==1||m==3?1.2:.7)+hal)*f;C=lerp(C,lerp(lin3(wP),lin3(wM),g*.75),k/max(a+k,.001));a=max(a,k);}
 a*=vis;if(a<.01)discard;return float4(srgb(saturate(C)),saturate(a));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
