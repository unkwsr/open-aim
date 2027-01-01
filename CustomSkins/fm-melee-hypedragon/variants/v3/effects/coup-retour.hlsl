cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;nointerpolation float2 k:TEXCOORD1;float t:TEXCOORD2;};
static const float3 CO=float3(0.012,0.5,0.72);
// place de la lame le long de chaque voile (0 = debut, 1 = fin)
float suite(float t,float2 a,float2 b,float2 c,float2 d,float2 e){if(t<b.x)return lerp(a.y,b.y,(t-a.x)/(b.x-a.x));if(t<c.x)return lerp(b.y,c.y,(t-b.x)/(c.x-b.x));if(t<d.x)return lerp(c.y,d.y,(t-c.x)/(d.x-c.x));return lerp(d.y,e.y,(t-d.x)/(e.x-d.x));}
P vs_droite(V v){P o=(P)0;float ech=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,t=timing.x;int g=(int)(v.n.x+.5);
 float h=g==0?suite(t,float2(.92,0.),float2(1.08,.29),float2(1.18,.42),float2(1.33,.97),float2(1.42,1.25)):g==1?suite(t,float2(1.33,0.),float2(1.40,.32),float2(1.47,.84),float2(1.53,.97),float2(1.62,1.3)):suite(t,float2(1.59,0.),float2(1.65,.09),float2(1.72,.50),float2(1.77,.97),float2(1.85,1.4));
 if(abs(log2(max(ech,1e-4)/16.))>.5||h<0.||h>2.){o.p=float4(2.,2.,2.,1.);return o;}
 o.uv=v.uv;o.k=v.n.xy;o.t=h;o.p=mul(projection,mul(modelView,float4(v.p/16.,1.)));return o;}
float bru(float2 q){float2 a=floor(q),b=q-a;b=b*b*(3.-2.*b);float4 h=frac(sin(float4(dot(a,float2(127.1,311.7)),dot(a+float2(1.,0.),float2(127.1,311.7)),dot(a+float2(0.,1.),float2(127.1,311.7)),dot(a+1.,float2(127.1,311.7))))*43758.5453);return lerp(lerp(h.x,h.y,b.x),lerp(h.z,h.w,b.x),b.y);}
float4 ps_main(P i):SV_TARGET{float d=i.t-i.uv.x;if(d<0.)discard;float q=smoothstep(0.,.02,d),fin=saturate(1.6-i.t*.75);int g=(int)(i.k.y+.5);float a;float3 c;
 if(g==0){float v=saturate(i.uv.y),st=.72+.28*bru(float2(v*26.,i.uv.x*2.));a=q*exp(-d*4.5)*pow(1.-v,1.7)*.58*st;c=lerp(CO*.55,CO,saturate(exp(-d*5.)*(1.-v)));}
 else if(g==1){a=q*exp(-d*5.)*.85;c=lerp(CO,1.,.42*exp(-d*7.));}
 else{float w=saturate(i.uv.y/.15);a=q*exp(-d*3.4)*pow(saturate(1.-w*2.2),1.5)*.95;c=lerp(CO,1.,.45*exp(-d*4.));}
 a*=fin*timing.z*tint.a;if(a<.004)discard;c*=tint.rgb;c=lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));return float4(saturate(c),saturate(a));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
