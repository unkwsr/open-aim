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

float pTEN(int x,int y){int i=y*128+x;return lgB(17408u+(uint)i);}
float TEN(float2 u){if(u.y<0.||u.y>1.)return 0;float2 q=u*float2(128.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&127,x1=(x0+1)&127,y0=clamp((int)a.y,0,31),y1=min(y0+1,31);return lerp(lerp(pTEN(x0,y0),pTEN(x1,y0),f.x),lerp(pTEN(x0,y1),pTEN(x1,y1),f.x),f.y);}

float pNOI(int x,int y){int i=y*64+x;return lgB(10240u+(uint)i);}
float NOI(float2 u){float2 q=u*float2(64.,32.)-.5,a=floor(q),f=q-a;int x0=((int)a.x)&63,x1=(x0+1)&63,y0=((int)a.y)&31,y1=(y0+1)&31;return lerp(lerp(pNOI(x0,y0),pNOI(x1,y0),f.x),lerp(pNOI(x0,y1),pNOI(x1,y1),f.x),f.y);}
P vs_droite(V v){P o=(P)0;o.id=(int)(v.n.x+.5);float3 e=float3(length(mul(modelView,float4(1,0,0,0)).xyz),length(mul(modelView,float4(0,1,0,0)).xyz),length(mul(modelView,float4(0,0,1,0)).xyz))*100.;
 float al0=saturate(e.x-1.),em=max(e.y-1.,0.)*10.,w=saturate(e.z-1.);o.k=float4(al0,em,w,timing.x);o.uv=v.uv;float3 q=v.p;float T=timing.x;if(o.id<4){float r=1.-v.uv.x;q.z+=r*r*1.1*sin(T*1.1+o.id*1.7+r*3.);q.x+=r*r*.9*sin(T*.9+o.id*2.3+r*2.);}
 float4 p=mul(modelView,float4(q/e,1.));float3 n=normalize(mul((float3x3)modelView,oct(v.n.yz)/(e*e)));float3 d=normalize(-p.xyz);o.nv=dot(n,d);float un=length(p.xyz)>0.?.01:0.;if(o.id>4)p.xyz+=d*un*(o.id==5?.35:.12);o.p=mul(projection,p);return o;}
float4 ps_main(P i):SV_TARGET{float A=i.k.x,em=i.k.y,T=i.k.w;if(A<.015)discard;float2 u=i.uv;float nv=saturate(abs(i.nv));float g=sqrt(max(em,.05));float3 c;float a;
 if(i.id<4){bool b=i.id>1;float s=TEN(float2(u.x*(b?.7:.5)+T*(b?.1:.2)+i.id*.37,u.y+.05*(NOI(u*float2(.3,.2)+T*.05)-.4)));
  float fd=smoothstep(0.,b?.85:.6,u.x)*smoothstep(0.,.04,1.-u.x)*smoothstep(0.,.18,u.y)*smoothstep(0.,.18,1.-u.y);float w=i.k.z*1.25;fd*=i.k.z<.004?1.:smoothstep(w-.25,w,u.x);
  c=lerp(float3(0.01,0.195,0.5),float3(0.006,0.224,0.583),smoothstep(.25,1.,s));if(b)c=lerp(float3(0.028,0.32,0.75),float3(0.,0.174,0.438),smoothstep(.25,1.,s));a=saturate(s*1.15)*fd*(b?.42:.86);a=1.-pow(1.-a,max(1.,g));c*=em;}
 else if(i.id==4){a=.13*pow(nv,2.2)*min(g,2.4);c=float3(0.073,0.503,1.5)*em;}
 else if(i.id==5){float r=pow(1.-nv,2.2);a=saturate((.05+.42*r)*min(g,1.8));c=float3(0.141,0.403,1.3)*(.75+.6*r)*em;}
 else if(i.id==6){a=.75*pow(1.-nv,3.)*smoothstep(0.,.2,u.y)*smoothstep(.95,.70,u.y);c=float3(0.141,0.403,1.3)*em;}
 else{a=saturate(.34*pow(saturate(u.y),2.2)*min(g,2.2));c=float3(0.016,0.216,2.)*em;}
 a*=i.id<4?pow(A,.4):A;if(a<.006)discard;return float4(ecran(c*1.15),saturate(a));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
