cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 cS=float3(0.13,0.008,0.004),cM=float3(0.93,0.13,0.04),cH=float3(1,0.36,0.14),cN=float3(0.006,0.001,0.001);
P vs_droite(V v){P o;float sc=length(modelView[0].xyz);float4 p=float4(modelView[0][3]+v.uv.x*16.*sc,modelView[1][3]+(v.uv.y*34.+20.)*sc,modelView[2][3],1);o.p=mul(projection,p);o.uv=v.uv;o.q=float3(v.uv.x*16.,v.uv.y*34.+20.,0);return o;}
float4 ps_main(P i):SV_TARGET{float t=timing.x;float x=i.q.x,y=i.q.y;float3 c=0;float k=0.;
 float tc=saturate((t-.02)/.11);if(t>.02&&t<.13){float R=5.+7.*tc;for(int s=-1;s<=1;s+=2){float q=abs(y)/9.;float w=1.5*saturate(1.-q*q);float e=x*s-(R-3.*q*q);k=max(k,smoothstep(w,0.,abs(e))*step(q,1.)*.55*(1.-tc));}}
 if(k<.01)discard;return float4(srgb(pow(cM,2.2)*.85),saturate(k));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
