cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
// Souffle de givre au tir : brume + cristaux sur les deux flancs de l'arme (video officielle : ~0,45 s). n = (graine, genre, taille) ; genre 0 brume, 1 cristal, 2 eclat.
struct G{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float4 q:TEXCOORD1;float w:TEXCOORD2;};
G vs_droite(V v){G o;float s=v.n.x,g=v.n.y,t=timing.x;float3 a=float3(hs(float2(s,1.3)),hs(float2(s,2.7)),hs(float2(s,4.1)));float cote=v.p.x<0?-1:1;
 // vise = 1 quand l'arme est centree a l'ecran : effet leger sur les cotes, centre degage (video ADS)
 float4 m=mul(modelView,float4(0,0,20,1));float vise=1-smoothstep(.06,.16,abs(m.x/m.z));
 float3 d=g<.5?float3(cote*.8,-2+a.y*2,-3+a.z*4):g<1.5?float3(cote*(1+5*a.x),-5+10*a.y,-7+12*a.z):float3(cote*(3+16*a.x),2+34*a.y,-46+30*a.z);
 float f=g<.5?t:(1-exp(-5*t))/5*(g<1.5?1.6:2.2);float3 p=v.p+d*f*(g>1.5?1-.55*vise:1);p.x+=cote*vise*(g<.5?1:.3);p.y+=vise*(g<.5?0:-.5);p.y-=(g<.5?0:g<1.5?9:34)*t*t;
 float vie=g<.5?.46+.12*a.x:g<1.5?.32+.28*a.x:.35+.25*a.x,x=saturate(t/vie);
 float4 c=mul(modelView,float4(p,1));float r=v.n.z*(g<.5?1+.7*x:g<1.5?1-.5*x:1)*(1-vise*(g<.5?.55:.4));float an=s*6.28+(g>1.5?t*16:0);float2 k=float2(v.uv.x*(g>1.5?.55:1),v.uv.y);k=float2(k.x*cos(an)-k.y*sin(an),k.x*sin(an)+k.y*cos(an));
 float u=length(mul(modelView,float4(0,0,1,0)).xyz);c.xy+=k*r*u;c.xyz*=lerp(cote>0?.6:.97,.99,vise);o.p=mul(projection,c);o.uv=v.uv;o.q=float4(s,g,x,t);o.w=vise;if(x>=1||(g>.5&&hs(float2(s,7.7))>.08))o.p=float4(0,0,-2,1);return o;}
float4 ps_main(G i):SV_TARGET{float r=length(i.uv),x=i.q.z;
 [branch]if(i.q.y<.5){float n=fb(i.uv*1.7+i.q.x*37+float2(0,-i.q.w*2));float a=saturate((1-r)*1.25)*smoothstep(.22,.75,n+.28*(1-r));a*=a*(3-2*a);a*=.07*(.52-.06*i.w)*pow(1-x,1.5+i.w);if(a<.004)discard;return float4(srgb(lerp(float3(.42,.62,.68),float3(.86,.96,1),saturate(a*2.2))),a);}
 if(i.q.y<1.5){float a=(exp(-r*r*5)+.35*exp(-r*r*1.5))*smoothstep(1,.75,r)*(1-x*x);a*=.65+.35*sin(i.q.w*45+i.q.x*50);if(a<.01)discard;return float4(srgb(float3(.80,.97,1)),saturate(a)*(1-.35*i.w));}
 float a=(1-smoothstep(.75,1,x))*.95;return float4(srgb(lerp(float3(.35,.5,.56),float3(.95,1,1),step(i.uv.x*.7+i.uv.y,.1))),a);}
G vs_main(V v){G o=vs_droite(v);o.p.x*=MIR;return o;}
