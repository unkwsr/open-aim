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

float pEPI(int x,int y){int i=y*64+x;return lgB(0u+(uint)i);}
float EPI(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pEPI(x0,y0),pEPI(x1,y0),f.x),lerp(pEPI(x0,y1),pEPI(x1,y1),f.x),f.y);}

float pFLOU(int x,int y){int i=y*32+x;return lgB(4096u+(uint)i);}
float FLOU(float2 u){float2 q=u*float2(32.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&31,x1=(x0+1)&31,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pFLOU(x0,y0),pFLOU(x1,y0),f.x),lerp(pFLOU(x0,y1),pFLOU(x1,y1),f.x),f.y);}

float pCAU(int x,int y){int i=y*64+x;return lgB(5120u+(uint)i);}
float CAU(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pCAU(x0,y0),pCAU(x1,y0),f.x),lerp(pCAU(x0,y1),pCAU(x1,y1),f.x),f.y);}

float4 ruban(int g,float2 u,float t,float T){// u.x travers, u.y long ; t depuis le depart
 float n=EPI(u*float2(.7,1.6)+T*float2(.1,-.3)),d=FLOU(u*float2(.8,1.7)+float2(T*.3,0.))-.35;
 if(g==0){float H=t*8.6,Q=t<.15?t*1.2-.02:t<.20?.16+(t-.15)*5.:.41+(t-.20)*2.7;float s=(H-u.y)/max(H-Q,.05);if(s<0.||s>1.)return 0;float fin=1.-smoothstep(.25,.36,t);
  float w=.27*smoothstep(0.,.45,s)*pow(1.-s,.8)*lerp(1.,.60,smoothstep(.12,.28,t));float y=(u.x-.36-d*.05);float r=y>0.?y/(w*1.35+1e-4):-y/(w*.75+1e-4);
  float a=smoothstep(1.,.70,r)*fin;float x=lerp(1.,1.*.62,smoothstep(.25,.95,r+s*.35))*lerp(1.,.76,smoothstep(.14,.26,t));return float4(pal(x),a*smoothstep(0.,.05,s));}
 if(g==1){float H=t*8.6;if(u.y>H+.06)return 0;float av=saturate(t/.42);float y=u.x-.43-d*.10-.05*av;float w=.18*lerp(1.,.45,av);float wi=smoothstep(.30,.62,n+.25*(1.-abs(y)/w));
  float a=smoothstep(w,w*.25,abs(y))*lerp(wi,1.,.25*(1.-av))*smoothstep(H+.06,H-.12,u.y)*smoothstep(0.,.1,1.-u.y)*smoothstep(0.,.06,u.y);float er=smoothstep(av*1.1-.35,av*1.1+.05,u.y+.12);return float4(pal(.10*(1.-av)),a*.93*er*(1.-smoothstep(.7,1.,av)));}
 float H=min(t*3.9+.05,1.);
 if(g==2){float s=H-u.y;if(s<0.)return 0;float froid=smoothstep(.10,.18,t-.05*smoothstep(.35,.05,s))*lerp(smoothstep(.03,.10,u.x+d*.03),1.,smoothstep(.17,.23,t));
  float larg=lerp(.50,1.,smoothstep(0.,.28,s)),in_=smoothstep(larg+.05,larg-.28,u.x+d*.20);
  float bord=smoothstep(.36,.05,u.x*lerp(.55,1.,smoothstep(0.,.22,s)))*smoothstep(.55,.16,s);float x=lerp(.24,.50,smoothstep(.45,.02,s)*smoothstep(1.,.1,u.x));x=lerp(x,1.,bord);x=lerp(x,.19,froid);
  float mang=smoothstep(.20,.34,t)*1.35;float a=in_*lerp(lerp(.45,.92,smoothstep(.55,.1,s)),1.,max(bord,froid*smoothstep(.15,.5,u.y)*.93))*smoothstep(0.,.05,s)*smoothstep(0.,.12,u.y)*smoothstep(1.,.72,u.y);
  a*=smoothstep(mang-.30,mang+.02,u.y*.8+n*.35);return float4(pal(x),a);}
 // voile noir qui reste apres le passage
 float s=H-u.y;if(s<0.)return 0;float l=smoothstep(.30,.05,abs(u.x-.42-d*.5))*smoothstep(.25,.6,EPI(u*float2(.9,.7)+T*.1)+.15);float a=l*bosse(t,.12,.20,.24,.42)*smoothstep(.1,.45,u.y)*.55;return float4(0,0,0,a);}
static const float4 E0[18]={float4(1.,0.15,0.45,1.),float4(0.,0.145,0.36,1.),float4(3.,0.755,0.45,1.),float4(2.,0.755,0.36,1.),float4(1.,0.14,0.45,2.),float4(0.,0.135,0.36,2.),float4(3.,0.8,0.45,2.),float4(2.,0.8,0.36,2.),float4(1.,0.12,0.45,4.),float4(5.,0.115,0.36,4.),float4(3.,0.865,0.45,4.),float4(2.,0.865,0.36,4.),float4(1.,0.15,0.45,8.),float4(0.,0.145,0.36,8.),float4(3.,0.755,0.45,8.),float4(2.,0.755,0.36,8.),float4(3.,1.04,0.45,16.),float4(2.,1.04,0.36,16.)};
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float4 a=E0[o.id];float T=timing.x,e=length(mul(modelView,float4(0,0,1,0)).xyz)*100.,t=T-a.y;o.p=float4(2,2,2,1);if(t<0.||t>a.z||a.w>.5&&abs(log2(max(e,1e-4)/a.w))>.5)return o;
 o.uv=v.uv;o.k=float4(t,T,0,0);float4 p=mul(modelView,float4(v.p/(a.w>.5?a.w:1.),1.));p.xyz+=normalize(-p.xyz)*.002*a.x;o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{int g=(int)(E0[i.id].x+.5);float4 c=ruban(g>3?0:g,g>3?float2(.36+(i.uv.x-.36)*(g==4?1.8:1.4),i.uv.y):i.uv,i.k.x,i.k.y);if(g==4)c=float4(lerp(PA[2],c.rgb,.55),c.a*.8);if(c.a<.01)discard;return float4(c.rgb,saturate(c.a));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
