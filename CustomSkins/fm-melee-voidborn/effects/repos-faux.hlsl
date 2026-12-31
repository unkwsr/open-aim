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

float pFAUX(int x,int y){int i=y*64+x;return lgB(17408u+(uint)i);}
float FAUX(float2 u){u.x=saturate(u.x);u.y=saturate(u.y);float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=clamp((int)a.x,0,63),x1=min(x0+1,63),y0=clamp((int)a.y,0,63),y1=min(y0+1,63);return lerp(lerp(pFAUX(x0,y0),pFAUX(x1,y0),f.x),lerp(pFAUX(x0,y1),pFAUX(x1,y1),f.x),f.y);}

float pVENT(int x,int y){int i=y*128+x;return lgB(13312u+(uint)i);}
float VENT(float2 u){float2 q=u*float2(128.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&127,x1=(x0+1)&127,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pVENT(x0,y0),pVENT(x1,y0),f.x),lerp(pVENT(x0,y1),pVENT(x1,y1),f.x),f.y);}

float pCEL(int x,int y){int i=y*64+x;return lgB(9216u+(uint)i);}
float CEL(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pCEL(x0,y0),pCEL(x1,y0),f.x),lerp(pCEL(x0,y1),pCEL(x1,y1),f.x),f.y);}

float pFLOU(int x,int y){int i=y*32+x;return lgB(4096u+(uint)i);}
float FLOU(float2 u){float2 q=u*float2(32.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&31,x1=(x0+1)&31,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pFLOU(x0,y0),pFLOU(x1,y0),f.x),lerp(pFLOU(x0,y1),pFLOU(x1,y1),f.x),f.y);}
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);o.uv=v.uv;o.m=v.p;o.k=timing.x;float4 p=mul(modelView,float4(v.p,1.));p.xyz+=normalize(-p.xyz)*.01*(o.id==5?.25:0.);o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{float T=i.k.x;float2 u=i.uv;
 bool fu=i.id<5;float dd=FLOU(fu?u*float2(1.1,.8)+float2(T*.12,T*.07):u*1.3+T*float2(.05,.09));float2 wf=u+(dd-.35)*float2(.10,.30);float cc=CEL(fu?wf*float2(1.3,.9)+float2(-T*.25,i.id*.4):u*float2(1.8,1.5)+float2(T*.05,-T*.16));
 if(fu){float d=dd-.35;float2 w=u+d*float2(.10,.30);float h=i.m.y;
  // les meches partent de la lame et filent vers l'arriere
  float n=VENT(float2(w.x*.9-T*.22+i.id*.31,saturate(.5+(w.y-.5)*.95))),c=cc;
  float b=smoothstep(0.,.16,u.x)*smoothstep(0.,.16,1.-u.x)*smoothstep(0.,.14,u.y)*smoothstep(0.,.14,1.-u.y);
  float coeur=1.-smoothstep(.2,1.,length((float2(i.m.z,h)-float2(-1.,49.))/float2(21.,15.)));
  float a=smoothstep(.30,.62,n*.62+c*.33+coeur*.42-.12)*b;a*=lerp(.45,1.,smoothstep(0.,.5,coeur));if(a<.012)discard;return float4(0,0,0,a*.97);}
 float g=FAUX(u),c=cc,d=dd;
  // bord interieur blanc, dos noir ronge
  // 0 bord interieur, 1 dos
  float x=smoothstep(.74,.04,g+(c-.35)*.42+(d-.35)*.55)*smoothstep(-1.,8.,i.m.z);float a=smoothstep(1.16,1.0,g+(c-.4)*.35);x*=smoothstep(1.02,.90,g+(c-.35)*.35+(d-.35)*.4);if(a<.01)discard;return float4(pal(pow(x,1.15)*1.06),a);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
