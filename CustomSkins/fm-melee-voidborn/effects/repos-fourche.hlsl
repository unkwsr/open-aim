Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=7168u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=7168u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float4 k:TEXCOORD1;float3 m:TEXCOORD2;nointerpolation int id:TEXCOORD3;};
static const float3 PA[5]={float3(0.,0.,0.),float3(0.24314,0.11373,0.01176),float3(0.80784,0.50196,0.17255),float3(1.,0.79608,0.33725),float3(1.,0.99216,0.92549)};
// x : 0 noir, .25 sombre, .5 moyen, .75 vif, 1 coeur
float3 pal(float x){x=saturate(x)*4.;int i=min((int)x,3);return lerp(PA[i],PA[i+1],x-i);}
float al(float x){return frac(sin(x*91.17)*43758.5453);}
float bosse(float t,float a,float b,float c,float d){return smoothstep(a,b,t)*(1.-smoothstep(c,d,t));}

float pLAME(int x,int y){int i=y*32+x;return lgB(21504u+(uint)i);}
float LAME(float2 u){u.x=saturate(u.x);u.y=saturate(u.y);float2 q=u*float2(32.,64.)-.5,a=floor(q),f=q-a;int x0=clamp((int)a.x,0,31),x1=min(x0+1,31),y0=clamp((int)a.y,0,63),y1=min(y0+1,63);return lerp(lerp(pLAME(x0,y0),pLAME(x1,y0),f.x),lerp(pLAME(x0,y1),pLAME(x1,y1),f.x),f.y);}

float pCEL(int x,int y){int i=y*64+x;return lgB(9216u+(uint)i);}
float CEL(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pCEL(x0,y0),pCEL(x1,y0),f.x),lerp(pCEL(x0,y1),pCEL(x1,y1),f.x),f.y);}

float pFLOU(int x,int y){int i=y*32+x;return lgB(4096u+(uint)i);}
float FLOU(float2 u){float2 q=u*float2(32.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&31,x1=(x0+1)&31,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pFLOU(x0,y0),pFLOU(x1,y0),f.x),lerp(pFLOU(x0,y1),pFLOU(x1,y1),f.x),f.y);}

float pVENT(int x,int y){int i=y*128+x;return lgB(13312u+(uint)i);}
float VENT(float2 u){float2 q=u*float2(128.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&127,x1=(x0+1)&127,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pVENT(x0,y0),pVENT(x1,y0),f.x),lerp(pVENT(x0,y1),pVENT(x1,y1),f.x),f.y);}
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float3 e=float3(length(mul(modelView,float4(1,0,0,0)).xyz),length(mul(modelView,float4(0,1,0,0)).xyz),length(mul(modelView,float4(0,0,1,0)).xyz))*100.;o.uv=v.uv;o.m=v.p;o.k=float4(e-1.,timing.x);float4 p=mul(modelView,float4(v.p/e,1.));if(o.id==3){float2 q=v.uv*.5+.5;o.uv=q.yx;p=mul(modelView,float4(float3(0.,lerp(2.,66.,q.x),0.)/e,1.));float3 ax=normalize(mul((float3x3)modelView,float3(0,1,0)));p.xyz+=normalize(cross(ax,normalize(p.xyz)))*v.uv.y*.13*(.75+.5*q.x);}p.xyz+=normalize(-p.xyz)*(o.id<2?.010:o.id==3?.05:.026);o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{float A=i.k.x,F=i.k.y,T=i.k.w;float2 u=i.uv;float s=saturate((i.m.y-22.6)/136.9);// s : 0 garde, 1 pointe
 float c=CEL(float2(u.x*1.3,s*1.5-T*.35)),d=FLOU(float2(u.x*1.1+T*.1,s*2.2-T*.5));
 float fr=1.18-F*1.45,rg=s+(c-.4)*.22+(d-.35)*.18-fr;// fonte : de la pointe vers la garde
 float ap=A*1.45-.15,rp=s+(c-.4)*.22-ap;// formation : de la garde vers la pointe (videos)
 if(rg>0.&&F>.004||rp>0.&&A<.996)discard;float feu=max(F>.004?smoothstep(-.11,-.03,rg):0.,A<.996?smoothstep(-.13,-.03,rp):0.);
 if(i.k.z>.01){// retour du coup 2 : fumee brune rayee autour de la lame gauche
  if(i.id!=3)discard;float y=abs(u.x-.5)*2.;float n=VENT(float2(u.y*.6+T*.9+(u.x>.5?.4:0.),.45-y*.35)),r=CEL(float2(u.x*.9+u.y*1.2,u.y*2.2+T*1.5));float a=smoothstep(.30,.52,n*.45+r*.35+.42*(1.-y))*smoothstep(1.,.65,y)*smoothstep(0.,.22,u.y)*smoothstep(1.,.70,u.y)*i.k.z;if(a<.012)discard;return float4(pal(.34*smoothstep(.40,.72,r)*smoothstep(.9,.3,y)),a*.95);}
 if(i.id==3)discard; if(i.id<2){float n=VENT(float2(s*1.1+T*.28+i.id*.4,saturate(.5+(u.y-.5+(d-.35)*.5)*.9)));float a=smoothstep(.36,.62,n*.45+c*.22+u.y*.62-.20)*smoothstep(.42,.72,u.y)*smoothstep(.02,.22,u.x)*smoothstep(1.,.62,u.x)*(1.-feu);if(a<.012)discard;return float4(0,0,0,a*.95);}
 float x=(i.m.z-5.25)/8.55;// -1..1 en travers (z = y UE)
 float bd=1.-abs(x);float r=smoothstep(.52,.80,s);float lar=lerp(.0,.62,r);float dents=lerp(.42,.08,r)*c;float a=smoothstep(dents*.55,dents*.55+.10,bd+.02);
 float liser=smoothstep(lar+.05,lar*.55,bd+(d-.35)*.55+(c-.4)*.28)*smoothstep(.22,.40,s+(d-.35)*.4);liser=max(liser,smoothstep(.17,.09,bd-dents*.55)*smoothstep(.20,.36,s));
 float ame=smoothstep(.17,.11,abs(x)+max(s-.12,0.)*.30)*smoothstep(.050,.060,s-x*x*1.1)*smoothstep(.60,.36,s);
 float v=max(liser*.99,ame*lerp(.56,.42,smoothstep(.1,.55,s)));v=max(v,feu*1.0*step(.25,a));v+=.05*smoothstep(.35,.8,s)*(1.-liser);a=max(a*smoothstep(.10,.27,s+(c-.4)*.22+(1.-bd)*.10),ame);if(a<.012)discard;return float4(pal(v),a);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
