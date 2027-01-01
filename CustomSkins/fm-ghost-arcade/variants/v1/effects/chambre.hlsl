cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
// plans : 0 = halo dans la bague avant (long 16.9), 1 = objets qui flottent (long 14.6)
P vs_droite(V v){P o;float3 q=v.p.z<.5?float3(v.p.x*2.,6.85+v.p.y*2.,16.9):v.p.z<1.5?float3(v.p.x*1.75,6.85+v.p.y*1.75,14.6):float3(0,0,-9999);o.p=mul(projection,mul(modelView,float4(q,1)));o.uv=v.uv;o.q=float3(v.p.z,0,0);return o;}
float4 ps_main(P i):SV_TARGET{float T=timing.x;float3 C=float3(.42,.02,1.);float A=0;
 if(i.q.x<.5){float2 x=i.uv*2.;float r=length(x);float h=exp(-r*r*.75),c=exp(-r*r*2.4);C=lerp(float3(.42,.02,1.),float3(1.,.80,1.),saturate(h*.7+c));C=lerp(C,1.,c*.6);A=saturate(h*1.15)*(1-smoothstep(1.55,2.,r))*(.93+.07*sin(T*7.));}
 else if(i.q.x<1.5){float2 x=i.uv*1.75;
 {float a=-.6+.25*sin(T*1.3);float2 q=x-float2(.25,-.35);q=float2(q.x*cos(a)-q.y*sin(a),q.x*sin(a)+q.y*cos(a))*1.15;if(sin(T*.9)<0)q.y=-q.y;float d=min(max(abs(q.x)-.16,abs(q.y+.25)-.5),max(abs(q.x)*.7071+abs(q.y-.35)*.7071-.52,-(abs(q.x)*.7071+abs(q.y+.02)*.7071-.42)));float o=smoothstep(.13,.08,d);C=lerp(C,float3(.55,.85,1.),o);C=lerp(C,float3(.06,.05,.42),smoothstep(.02,-.03,d));A=max(A,o);}}
 return float4(srgb(saturate(C)),saturate(A));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
