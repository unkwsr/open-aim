cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
struct Q{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};static const float3 A=float3(0.047,0.416,0.290),B=float3(0.247,0.682,0.322);
Q vs_droite(V v){Q o;float k=v.n.x,t=timing.x-k*.012;float h1=hs(float2(k,1.)),h2=hs(float2(k,2.)),h3=hs(float2(k,3.)),d=k<1.5?.34:.45+.65*h1,u=saturate(t/d);
 float g=(k<1.5?1.15:.45+.35*h2)*smoothstep(0.,.08,t)*(1.-smoothstep(.75,1.,u));float an=t*(4.+7.*h3)+h2*6.3;float3 p=v.p*g;float2 r=float2(cos(an),sin(an));p.xy=float2(p.x*r.x-p.y*r.y,p.x*r.y+p.y*r.x);r=float2(cos(an*.7+1.),sin(an*.7+1.));p.yz=float2(p.y*r.x-p.z*r.y,p.y*r.y+p.z*r.x);
 float w=(1.-pow(1.-u,1.7));p+=float3((h2-.5)*7.*w+sin(t*7.+k)*.8,-5.-w*(12.+20.*h1),-3.+(h3-.5)*22.*w);o.p=mul(projection,mul(modelView,float4(p,1)));o.uv=v.uv;o.q=float3(k,u,v.p.x);return o;}
float4 ps_main(Q i):SV_TARGET{float3 c=lerp(A,B,saturate(.25+.5*hs(float2(i.q.x,5.))+.18*i.q.z*.5));if(i.q.y>=.999)discard;return float4(c,1);}
Q vs_main(V v){Q o=vs_droite(v);o.p.x*=MIR;return o;}
