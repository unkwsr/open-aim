cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
P vs_droite(V v){P o;float4 c=mul(modelView,float4(v.p,1));c.xyz*=.985;o.p=mul(projection,c);o.uv=v.uv;o.q=float3(v.n.x,timing.x,0);return o;}
// piece 0 poignee avant, 1 milieu, 2 dessus, 3 grand panneau. v=1 : base contre l'arme, v=0 : pointe.
static const float4 REG[4]={float4(1,2,-.75,1.35),float4(1.4,1.2,.9,1.2),float4(1.5,.8,-.24,.96),float4(1.8,1.2,.22,1.08)}; // echelle, defilement (Riot : PanningSpeed x Speed)
static const float2 VIE[4]={float2(1.6,.4),float2(1.5,.55),float2(1,.45),float2(1.3,.8)}; // duree, force
float4 ps_main(P i):SV_TARGET{int k=int(i.q.x+.5);float t=i.q.y,u=saturate(i.uv.x),v=saturate(i.uv.y),h=1-v;
 float x=t/VIE[k].x;if(x>=1)discard;float vie=smoothstep(0,.06,x)*(1-smoothstep(.35,1,x));
 float2 p=float2(u*REG[k].x*3,v*REG[k].y*2)+float2(REG[k].z,REG[k].w*2)*t;p.x+=(fb(p*1.3+float2(0,t*1.5))-.5)*1.3;
 static const float HAUT[4]={2.9,1.5,2.0,1.35};       // la piece avant depasse beaucoup l'arme : rongee plus tot
 float n=fb(p*float2(1.5,.8)),cote=smoothstep(0,.28,u)*smoothstep(1,.72,u)*smoothstep(1,.72,v);
 float f=(n*1.5+.50-h*HAUT[k])*cote*lerp(.6,1,vie);       // la flamme se ronge vers la pointe
 float a=smoothstep(.36,.62,f),c=smoothstep(.62,.95,f);
 float3 col=float3(.75,.055,.03)*a+float3(.35,.30,.03)*smoothstep(.48,.75,f)+float3(.1,.36,.06)*c;
 col*=vie*VIE[k].y;if(max(col.r,col.g)<.004)discard;return float4(srgb(saturate(col)),1);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
