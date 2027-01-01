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

float pCEL(int x,int y){int i=y*64+x;return lgB(9216u+(uint)i);}
float CEL(float2 u){float2 q=u*float2(64.,64.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&63,y1=(y0+1)&63;return lerp(lerp(pCEL(x0,y0),pCEL(x1,y0),f.x),lerp(pCEL(x0,y1),pCEL(x1,y1),f.x),f.y);}

float pFLOU(int x,int y){int i=y*32+x;return lgB(4096u+(uint)i);}
float FLOU(float2 u){float2 q=u*float2(32.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&31,x1=(x0+1)&31,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pFLOU(x0,y0),pFLOU(x1,y0),f.x),lerp(pFLOU(x0,y1),pFLOU(x1,y1),f.x),f.y);}

float pVENT(int x,int y){int i=y*128+x;return lgB(13312u+(uint)i);}
float VENT(float2 u){float2 q=u*float2(128.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&127,x1=(x0+1)&127,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pVENT(x0,y0),pVENT(x1,y0),f.x),lerp(pVENT(x0,y1),pVENT(x1,y1),f.x),f.y);}
#define K float2(1./projection[0][0],1./projection[1][1])
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float t=timing.x;o.p=float4(2,2,2,1);if(length(mul(modelView,float4(0,0,0,1)).xyz)>50.)return o;float a0=o.id==0?1.26:o.id==1?.66:o.id==2?2.08:.72,a1=o.id==0?3.0:o.id==1?.95:o.id==2?2.42:3.3;if(t<a0||t>a1)return o;
 float2 c=0,z=1,q=v.uv;float r=0.,d=2.3;
 if(o.id==0){float w=smoothstep(1.26,1.46,t);c=lerp(float2(-.33,-.0),float2(-.112,-.144),w);z=float2(.86,.62);r=lerp(-.68,-.700,w);}
 if(o.id==1){z=1.;}
 if(o.id==2){c=float2(-.078,-.194);z=.26;d=1.02;}
 if(o.id==3){float n=v.p.x,f0=t<1.6?.78:2.2;float b=f0+al(n)*.25,l=.35+.7*al(n+3.),g=(t-b)/l;if(g<0.||g>1.)return o;c=(f0<1.?float2(-.40,.12):float2(-.10,-.15))+(float2(al(n+5.),al(n+7.))-.5)*float2(.5,.55)*(.35+g*.65);z=.0075*lerp(.5,1.3,al(n+9.))*(1.-g*.6);d=1.0;}
 float cs=cos(r),sn=sin(r);float2 w=q*z;w=float2(w.x*cs-w.y*sn,w.x*sn+w.y*cs);float2 s=o.id==1?q:c*float2(1.7778,1.)+w;o.uv=q;o.k=float4(t,z,0);o.p=mul(projection,float4(s.x*K.y*d,s.y*K.y*d,-d,1.));if(o.id==1)o.p=mul(projection,float4(s.x*K.x*d,s.y*K.y*d,-d,1.));return o;}
float rub(float2 q,float y0,float cb,float xv,float xa,float xb,float w){float x=(q.x-xa)/(xb-xa);if(x<0.||x>1.)return 0;float y=q.y-(y0+cb*(q.x-xv)*(q.x-xv));float l=w*lerp(1.,.12,x);return exp(-y*y/(l*l))*smoothstep(1.,.75,x);}
float4 ps_main(P i):SV_TARGET{float t=i.k.x;float2 q=i.uv;
 if(i.id==0){float2 p=q*i.k.yz;float ou=smoothstep(1.36,1.47,t);float h=lerp(.012,.236,ou),L=lerp(.42,.545,ou);
  float jag=lerp(.02,.11,smoothstep(1.4,2.2,t));float an=atan2(p.y/h,p.x/L);float n1=VENT(float2(an*.42+t*.06,.62))-.4,n2=CEL(p*3.+t*.12)-.35;
  float2 pq=float2(p.x-p.y*.15,p.y);float r=pow(pow(abs(pq.x)/L,1.22)+pow(abs(pq.y)/h,1.22),1./1.22)+(n1*.8+n2*.55)*jag;float ep=lerp(.05,.022,saturate(h*5.))/h*.70;
  float fin=smoothstep(2.52,2.86,t),e=saturate(FLOU(p*1.6+.2)*.75+p.x*.55-p.y*.25+.28);float mg=smoothstep(fin*1.2-.12,fin*1.2,e+.02);if(fin>.98)discard;
  float lis=exp(-pow((r-1.)/max(ep,.045),2.));float ded=smoothstep(1.02,.97,r);float x=lerp(.42,.28,smoothstep(1.45,1.9,t))*smoothstep(.12,.62,FLOU(p*1.7+float2(t*.12,-t*.05))*1.1+FLOU(p.yx*3.1-t*.07)*.35);
  x=max(x,exp(-max(1.-r,0.)*9.)*.42);x=lerp(x,1.,lis*(1.-smoothstep(2.635,2.68,t))*(ou<.2?1.:.95));
  // halo noir et longues pointes de fumee dans l'axe
  float hal=smoothstep(1.38,1.05,r+(FLOU(p*2.6+t*.1)-.35)*.5)*ou;float pt=smoothstep(.075,.0,abs(p.y+(FLOU(p*2.+t*.2)-.35)*.05)-.055*(1.-smoothstep(L*.75,.84,abs(p.x))))*smoothstep(.85,.55,abs(p.x))*smoothstep(.36,.5,abs(p.x))*ou;pt*=smoothstep(.15,.5,CEL(float2(p.x*1.1+t*.3*sign(p.x),p.y*5.))+.25);
  float a=max(max(ded*.985,lis),max(hal,pt*.92)*step(.5,1.-ded));a*=mg*smoothstep(1.26,1.29,t);if(a<.012)discard;return float4(pal(lerp(0.,x,max(ded,lis))),saturate(a));}
 if(i.id==1){// deux rubans dores et leur voile noir (7,27-7,40 s de la video)
  float g=t-.70;float xa=-1.05,xb=lerp(1.0,.55,smoothstep(.05,.2,g)),tete=lerp(.75,-1.1,smoothstep(0.,.045,g));float vis=smoothstep(tete-.05,tete+.12,q.x)*(1.-smoothstep(.07,.21,g));
  float b=rub(q,-.04,.44,-.3,xa,xb,lerp(.050,.10,smoothstep(.04,.09,g)));float c=rub(q,.20,.47,-.36,-.40,1.,.045)*(1.-smoothstep(.02,.07,g));
  float f=saturate(b*1.7)*vis,h=c*vis*.9,no=rub(q,.42,.40,-.36,-1.35,.95,.22)*vis*.75*(1.-smoothstep(.03,.075,g))*(.4+.9*FLOU(q*float2(.8,1.6)));float a=max(max(f,h),no);if(a<.012)discard;float G=max(f,h);a=G+no*(1.-G);return float4(pal(lerp(.50,.84,max(f,h*.6)))*G/a,saturate(a));}
 float r=length(q);if(i.id==2){float g=bosse(t,2.08,2.16,2.25,2.42);float an=atan2(q.y,q.x);float ray=0.;[unroll]for(int k=0;k<4;k++){float b=k*.7854+.25;float2 d=float2(cos(b),sin(b));float x=abs(dot(q,d)),y=abs(dot(q,float2(-d.y,d.x)));ray+=exp(-y*y*2600.)*pow(saturate(1.-x*(k==1?1.05:1.5)),2.);}float a=saturate(exp(-r*r*55.)*1.6+ray*.85+exp(-r*r*14.)*.30)*g;if(a<.01)discard;return float4(pal(.55+.5*a),a);}
 float a=smoothstep(1.,.35,r);if(a<.02)discard;return float4(pal(.9),a);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
