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

float pNOI(int x,int y){int i=y*64+x;return lgB(10240u+(uint)i);}
float NOI(float2 u){float2 q=u*float2(64.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pNOI(x0,y0),pNOI(x1,y0),f.x),lerp(pNOI(x0,y1),pNOI(x1,y1),f.x),f.y);}
float3 pmk(int x,int y){x=clamp(x,0,63);y=clamp(y-32,0,19);// seule la bande des yeux est gardee
int i=y*64+x;uint w=lgC(8960u+4u*(uint)(i>>2))[i&3];return float3(w&255u,(w>>8)&255u,(w>>16)&255u)/255.;}
float3 MK(float2 u){if(any(u<0.)||any(u>1.))return 0;float2 q=u*64.-.5,a=floor(q),f=q-a;int x=(int)a.x,y=(int)a.y;return lerp(lerp(pmk(x,y),pmk(x+1,y),f.x),lerp(pmk(x,y+1),pmk(x+1,y+1),f.x),f.y);}
static const float KDP[4]={0.596,0.157,-0.277,-0.492};float CDP(float x){x=saturate(x)*3.;int i=min((int)x,2);return lerp(KDP[i],KDP[i+1],x-i);}
static const float KDA[16]={1.,0.942,0.883,0.828,0.696,0.474,0.303,0.26,0.223,0.181,0.137,0.096,0.058,0.028,0.007,0.};float CDA(float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(KDA[i],KDA[i+1],x-i);}
static const float3 IA=float3(0.445,5.976,12.),EY=float3(1.679,6.392,18.),DR=float3(0.28,1.065,3.),DQ=float3(0.05,0.212,0.9),DT=float3(1.399,5.327,15.),GL=float3(0.083,0.353,1.5);
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float t=timing.x;o.uv=v.uv;o.k=float4(t,0,0,0);o.m=v.p;o.p=float4(2,2,2,1);float a0=o.id==0?0.:o.id==1?.8:o.id==2?3.4:o.id==3?3.45:o.id==4?1.:3.45,L=o.id==0?2.:o.id==1?1.:o.id==2?.6:o.id==3?.35:o.id==4?.7:o.id==5?1.:.5;float q=(t-a0)/L;if(q<0.||q>1.)return o;o.k.y=q;
 float3 m=v.p;float4 p;if(o.id==2)m.z*=.9;if(o.id==3){m.y-=0.;m.z-=3.;m.xy*=lerp(1.,.92,q);}
 if(o.id<4){p=mul(modelView,float4(m,1.));float3 n=normalize(mul((float3x3)modelView,oct(v.n.yz))),d=normalize(-p.xyz);o.nv=dot(n,d);if(o.id<2)p.xyz+=d*.01*(o.id==0?.10:.18);}
 else if(o.id<6){float3 C=o.id==4?float3(0.,20.+(t-1.)*120.,0.):float3(0.,80.,0.);p=mul(modelView,float4(C,1.));p.xy+=v.uv*(o.id==4?float2(30.,24.):float2(44.,34.))*.01;p.xyz+=normalize(-p.xyz)*.03;o.nv=.16*sin(3.14159*pow(q,.6));}
 else{float n=v.p.x;float vi=lerp(.15,.5,al(n+3.));float g=(t-3.45)/vi;if(g>1.)return o;float an=al(n)*6.283;float3 C=float3(cos(an)*6.,25.+90.*al(n+9.),sin(an)*6.-8.);C.y+=lerp(20.,60.,al(n+5.))*g*vi;p=mul(modelView,float4(C,1.));p.xy+=v.uv*lerp(.25,.9,al(n+7.))*(1.-g)*.01;o.nv=lerp(.5,1.,al(n+2.));}
 o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{float t=i.k.x,q=i.k.y;float2 u=i.uv;float nv=saturate(abs(i.nv));
 if(i.id==0){float yc=37.+(t-1.33)*15.;float2 w=float2(.508+(i.m.y-yc)/47.+.012*(NOI(float2(i.m.y*.03,t*.3))-.4),.64+(i.m.z+4.-(i.m.y-23.)*-.02)/47.);w.y=.64+(u.x-.5)*.16;float3 k=MK(w);float g=max(k.g-max(k.r,k.b)*.8,0.);float vis=smoothstep(.9,1.25,t)*smoothstep(2.0,1.65,t);
  float2 l=(w-float2(.38,.64))/float2(.035,.028),r=(w-float2(.635,.64))/float2(.035,.028);float y=max(exp(-dot(l,l)),exp(-dot(r,r)));float a=max(.62*smoothstep(.02,.25,max(k.r,max(k.g,k.b))),y)*vis;if(a<.01)discard;return float4(ecran(k*k*.55+EY*y*.8),saturate(a));}
 if(i.id==1){float x=u.y-(.47+lerp(.772,-.6,q));float x1=x+.10;float b=smoothstep(x1>0.?.17:.24,.02,abs(x1));if(b<.01)discard;float cc=CAU(float2(u.x,u.y*5.)+t*float2(.1,.4));return float4(ecran(IA*(.10+.90*b)*(.75+.35*cc)),saturate(b*1.05));}
 if(i.id==2||i.id==3){bool b=i.id==3;float n=NOI(u*float2(.4,.2)+t*float2(.02,-.02));float c0=CAU(u*(b?float2(2.,.3):float2(1.3,.8))+t*float2(.05,-.02)+n*.12);float pan=b?0.:CDP(q);float x=(b?u.y:u.x)-(.47+(b?0.:pan));float s=b?smoothstep(0.,.6,u.y)*smoothstep(0.,.2,1.-u.y):smoothstep(.55,.0,abs(x));
  float e=smoothstep(0.,.2,u.x)*smoothstep(0.,.2,1.-u.x)*(b?1.:smoothstep(0.,.05,u.y)*smoothstep(0.,.4,1.-u.y));float th=lerp(.15,.85,q);float a=s*e*smoothstep(th,th+.25,c0)*(b?1.-q*q:CDA(q)*.75)*smoothstep(15.,4.,abs(i.m.z+6.))*smoothstep(119.,108.,i.m.y);if(a<.01)discard;return float4(ecran(lerp(DQ,b?DT:DR,smoothstep(.3,.9,c0))),saturate(a));}
 float a=pow(saturate(1.-length(u)),i.id<6?2.2:.8)*i.nv;if(a<.004)discard;return float4(ecran(GL*(i.id<6?1.2:4.)),saturate(a));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
