Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=0u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=0u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float4 k:TEXCOORD1;float nv:TEXCOORD2;float3 m:TEXCOORD3;nointerpolation int id:TEXCOORD4;};
float3 srgb(float3 c){c=saturate(c);return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
// lumiere HDR de Riot -> ecran : garde la teinte, le tres vif tire vers le blanc
float3 ecran(float3 c){float k=max(c.r,max(c.g,c.b));if(k<1e-4)return 0;c=c/k*(1.-exp(-k*1.6));return srgb(lerp(c,1.,.03*saturate(k)+.05*smoothstep(3.,40.,k)));}
float3 oct(float2 e){float3 n=float3(e,1.-abs(e.x)-abs(e.y));if(n.z<0.)n.xy=(1.-abs(n.yx))*(n.xy>=0.?1.:-1.);return normalize(n);}
float al(float x){return frac(sin(x*91.17)*43758.5453);}

float pCAU(int x,int y){int i=y*64+x;return lgB(6144u+(uint)i);}
float CAU(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pCAU(x0,y0),pCAU(x1,y0),f.x),lerp(pCAU(x0,y1),pCAU(x1,y1),f.x),f.y);}

float pECL(int x,int y){int i=y*64+x;return lgB(21504u+(uint)i);}
float ECL(float2 u){if(u.x<=0.||u.x>=1.)return 0;if(u.y<0.||u.y>1.)return 0;float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=clamp((int)a.x,0,63),x1=min(x0+1,63),y0=clamp((int)a.y,0,63),y1=min(y0+1,63);return lerp(lerp(pECL(x0,y0),pECL(x1,y0),f.x),lerp(pECL(x0,y1),pECL(x1,y1),f.x),f.y);}
static const float3 SA=float3(2.798,10.654,30.),SB=float3(1.277,2.704,20.),KA=float3(0.044,0.139,0.568),KB=float3(0.076,0.367,0.927),BU=float3(0.14,0.533,1.5),GL=float3(0.083,0.353,1.5);
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float3 e=float3(length(mul(modelView,float4(1,0,0,0)).xyz),length(mul(modelView,float4(0,1,0,0)).xyz),length(mul(modelView,float4(0,0,1,0)).xyz))*100.;float ts=e.x-1.,te=e.y-1.,pop=e.z-1.;o.uv=v.uv;o.k=float4(ts,te,pop,timing.x);o.m=v.p;o.p=float4(2,2,2,1);
 if(max(ts,te)<.002)return o;float4 p;
 if(o.id<2){if(ts<.002||ts>1.3)return o;p=mul(modelView,float4(v.p/e,1.));float3 n=normalize(mul((float3x3)modelView,oct(v.n.yz)/(e*e))),d=normalize(-p.xyz);o.nv=dot(n,d);p.xyz+=d*.01*(o.id==0?.16:.22);}
 else{float2 z=0;float3 C=float3(1.,20.,0.);float an=0.,av=3.,a=0.;
  if(o.id==2){if(ts>1.08||ts<.002)return o;z=lerp(15.,8.,saturate(ts));a=.55*saturate(ts*4.);C=float3(2.5,21.5,0.);}
  else if(o.id==3||o.id==4){if(ts>1.08||ts<.002)return o;float f0=.17,k=ts/f0+(o.id==4?.5:0.),n=floor(k),q=frac(k);z=float2(26.,26.)*lerp(1.0,.12,q);an=al(n+o.id*7.)*6.283;a=lerp(.15,.7,al(n*1.7+o.id))*smoothstep(0.,.5,q);C=float3(2.5,21.,0.);av=6.;}
  else if(o.id==5){float q=(ts-1.08)/.1;if(q<0.||q>1.)return o;z=float2(50.,pop>.5?3.:5.)*lerp(1.6,.6,q)*1.4;a=.75*pow(1.-q,1.5);C=float3(2.5,21.,0.);}
  else if(o.id==6){float q=(ts-1.08)/.3;if(q<0.||q>1.)return o;z=float2(46.,18.)*lerp(1.3,.6,q);a=.22*(1.-q*q);C=float3(2.5,21.,0.);}
  else if(o.id==7){float q=te/.3;if(te<.002||q>1.)return o;z=float2(30.,24.)*lerp(1.2,.7,q);an=1.1;a=.75*(1.-smoothstep(0.,1.,q));C=float3(1.,18.,0.);av=5.;}
  else if(o.id==8){float q=te/.6;if(te<.002||q>1.)return o;z=26.;a=.32*pow(1.-q,3.);C=float3(1.,18.,0.);av=5.;}
  else{float q=ts/.7;if(ts<.002||q>1.)return o;z=float2(30.,60.);a=.16*sin(3.14159*q);C=float3(0.,80.-ts*80.,0.);av=2.;}
  p=mul(modelView,float4(C/e,1.));float2 w=v.uv*z*.5;float cs=cos(an),sn=sin(an);w=float2(w.x*cs-w.y*sn,w.x*sn+w.y*cs);p.xy+=w*.01;p.xyz+=normalize(-p.xyz)*av*.01;o.nv=a;}
 o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{float ts=i.k.x;float2 u=i.uv;
 if(i.id<2){float L=i.id==0?.6:1.3,pan=lerp(-.6,.809,ts/L);float nv=saturate(abs(i.nv));float x=u.y-(.47+pan);
  if(i.id==0){if(ts>.6)discard;float b=smoothstep(.26,.04,abs(x)),cc=CAU(float2(u.x,u.y*5.)+i.k.w*float2(.1,.4));float a=saturate(b*(1.05-.25*cc));if(a<.01)discard;return float4(ecran(lerp(SB,SA,smoothstep(.45,1.,b))*(.35+.65*b)),a);}
  float cc=CAU(float2(u.x*2.,u.y*2.)+i.k.w*float2(.05,-.5)),b=smoothstep(.55,.02,x<0.?-x*1.2:x*1.6)*smoothstep(.35,.85,cc+.25*(1.-nv));float a=saturate(b*(.25+.75*(1.-nv)))*smoothstep(1.3,1.0,ts);if(a<.01)discard;return float4(ecran(lerp(KA,KB,cc)*2.),a*.8);}
 float r=length(u);float s=i.nv;
 if(i.id==2||i.id==6||i.id==8||i.id==9){float a=pow(saturate(1.-r),2.2)*s;if(a<.004)discard;return float4(ecran(GL*lerp(1.,4.,a)),saturate(a));}
 float a=ECL(u*.5+.5)*s;if(i.id==5)a=saturate(pow(saturate(1.-abs(u.x)),1.3)*pow(saturate(1.-abs(u.y)),2.)*1.6)*s;if(a<.006)discard;return float4(ecran(BU*lerp(1.,7.,a)),saturate(a*1.2));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
