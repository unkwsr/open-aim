cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float4 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float x){return frac(sin(x*12.9898)*43758.5453);}
static const float ZF=110.,YC=9.;
float zc(float t){return 6.+ZF*(t-.13);}
// rayon et opacite de chaque dessin, memes valeurs que Riot mais interpolees en continu
float cle(float x,float4 a,float4 b){x=clamp(x,0.,7.);int k=int(min(floor(x),6.));float v[8]={a.x,a.y,a.z,a.w,b.x,b.y,b.z,b.w};float f=x-k;f=f*f*(3.-2.*f);return lerp(v[k],v[k+1],f);}
P vs_droite(V v){P o;float t=timing.x-1.19;int l=int(v.p.z+.5);float x=(t-.13)/.062+.6;float z=zc(t),r=0.,a=0.;
 if(l==0){r=14.6/.848*cle(x,float4(.408,.525,.617,.610),float4(.593,.572,.549,.525))*.5*2.;a=cle(x,float4(.30,.60,.56,.46),float4(.36,.24,.12,0));}
 else if(l==1){r=cle(x,float4(9.52,12.57,14.2,13.71),float4(13.22,12.73,12.3,12.));a=cle(x,float4(.40,.85,.95,.72),float4(.42,.12,0,0));z-=.5;}
 else if(l==2){r=cle(x,float4(11.9,15.71,17.51,16.29),float4(15.06,13.84,12.61,12.));a=cle(x,float4(.85,.85,.55,.34),float4(.18,.06,0,0));z-=1.;}
 else if(l==3){r=16.45/.96*cle(x,float4(.77,.77,.76,.74),float4(.71,.68,.66,.64));a=cle(x,float4(.85,.80,.58,.38),float4(.22,.10,.03,0));z-=2.;}
 else if(l==4){r=15.;a=cle(x,float4(.55,.75,.5,.28),float4(.12,.04,0,0));z-=3.;}
 a*=smoothstep(.105,.15,t);float3 p=float3(v.p.xy*r,z)+float3(0,YC,0);
 float s=v.n.y;float4 c;
 if(l<5){float w=(l==1||l==2?-.35:.35)*(t-.13);float2 e=float2(v.p.x*cos(w)-v.p.y*sin(w),v.p.x*sin(w)+v.p.y*cos(w))*r;p.xy=e+float2(0,YC);c=mul(modelView,float4(p,1));}
 else{float n=.14+.26*hs(s),d=t-n,vie=.16+.14*hs(s+3.);float g=saturate(d/vie);float an=hs(s+7.)*6.2832;float ra=(5.+9.*hs(s+11.))*(1.+.5*g);p=float3(cos(an)*ra,YC+sin(an)*ra,zc(n)+22.*g);a=d<0.||g>=1.?0.:sin(3.1416*sqrt(g))*.9;c=mul(modelView,float4(p,1));float k=length(modelView[0].xyz);c.xy+=v.p.xy*k*(.35+.55*hs(s+5.));}
 if(a<=.002)c=float4(0,0,0,0);o.p=a<=.002?float4(0,0,-1,1):mul(projection,c);o.uv=v.uv;o.q=float4(v.n.x,a,l,t);return o;}
float4 ps_main(P i):SV_TARGET{float3 T=float3(1.0000,0.1000,0.0500);float a=i.q.y;int l=int(i.q.z+.5);float I;float3 c;
 if(l<4){I=i.q.x;float n=smoothstep(.25,.95,I);c=lerp(T*1.15,1.,.10+.45*n);I=saturate(I*1.9)*saturate(a*1.25);}
 else if(l==4){float r=length(i.uv);if(r>1.)discard;float an=atan2(i.uv.y,i.uv.x);float ray=pow(.5+.5*cos(an*8.),14.)*exp(-r*2.6);float k=exp(-r*r*5.)*.55+ray*.5;c=lerp(T,1.,saturate(k*.75));I=saturate(k*(1.-r))*a;}
 else{float2 p=abs(i.uv);float r=dot(p,p);I=saturate(exp(-(p.x*p.y*70.+r*6.))*1.3-.05)*a*smoothstep(1.,.7,max(p.x,p.y));c=lerp(T,1.,.75);}
 if(I<.012)discard;return float4(srgb(saturate(c)),saturate(I));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
