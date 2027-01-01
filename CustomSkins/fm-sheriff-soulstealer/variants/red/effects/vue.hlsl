cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 kN=float3(0.9,0.25,0.02),kE=float3(0.44,0.06,0.01),kT=float3(0.46,0.06,0.01),kF=float3(0.44,0.06,0.01),kV=float3(1,0.22,0.04);
float3 lin3(float3 c){return pow(max(c,0.),2.2);}
void mel(inout float3 C,inout float A,float3 c,float a){a=saturate(a);float n=a+A*(1.-a);C=(c*a+C*A*(1.-a))/max(n,1e-4);A=n;}
float px(float t){static const float2 K[16]={float2(0.752,612),float2(0.768,630),float2(0.785,647),float2(0.801,702),float2(0.818,748),float2(0.835,786),float2(0.851,809),float2(0.868,815),float2(0.885,818),float2(0.901,817),float2(0.935,802),float2(0.985,779),float2(1.018,771),float2(1.051,763),float2(1.085,768),float2(1.165,772)};float r=K[0].y;for(int i=1;i<16;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float py(float t){static const float2 K[16]={float2(0.752,1165),float2(0.768,1100),float2(0.785,1045),float2(0.801,982),float2(0.818,905),float2(0.835,821),float2(0.851,760),float2(0.868,725),float2(0.885,705),float2(0.901,692),float2(0.935,682),float2(0.985,703),float2(1.018,706),float2(1.051,710),float2(1.085,709),float2(1.165,712)};float r=K[0].y;for(int i=1;i<16;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float pr(float t){static const float2 K[16]={float2(0.752,78),float2(0.768,80),float2(0.785,83),float2(0.801,88),float2(0.818,87),float2(0.835,84),float2(0.851,80),float2(0.868,75),float2(0.885,75),float2(0.901,77),float2(0.935,82),float2(0.985,90),float2(1.018,94),float2(1.051,95),float2(1.085,92),float2(1.165,90)};float r=K[0].y;for(int i=1;i<16;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float pa(float t){static const float2 K[16]={float2(0.752,50),float2(0.768,50),float2(0.785,48),float2(0.801,44),float2(0.818,38),float2(0.835,20),float2(0.851,-15),float2(0.868,-62),float2(0.885,-80),float2(0.901,-85),float2(0.935,-80),float2(0.985,-75),float2(1.018,-90),float2(1.051,-100),float2(1.085,-110),float2(1.165,-110)};float r=K[0].y;for(int i=1;i<16;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float pb_(float t){static const float2 K[16]={float2(0.752,0.75),float2(0.768,0.75),float2(0.785,0.75),float2(0.801,0.78),float2(0.818,0.85),float2(0.835,0.8),float2(0.851,0.62),float2(0.868,0.5),float2(0.885,0.48),float2(0.901,0.42),float2(0.935,0.4),float2(0.985,0.35),float2(1.018,0.3),float2(1.051,0.22),float2(1.085,0.2),float2(1.165,0.2)};float r=K[0].y;for(int i=1;i<16;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float th(float t){static const float2 K[9]={float2(0.84,150),float2(0.851,160),float2(0.868,178),float2(0.885,205),float2(0.901,234),float2(0.918,246),float2(0.935,246),float2(0.951,242),float2(0.975,236)};float r=K[0].y;for(int i=1;i<9;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float tq(float t){static const float2 K[9]={float2(0.84,60),float2(0.851,60),float2(0.868,68),float2(0.885,80),float2(0.901,101),float2(0.918,118),float2(0.935,136),float2(0.951,152),float2(0.975,180)};float r=K[0].y;for(int i=1;i<9;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float te(float t){static const float2 K[9]={float2(0.84,40),float2(0.851,100),float2(0.868,112),float2(0.885,122),float2(0.901,124),float2(0.918,106),float2(0.935,78),float2(0.951,60),float2(0.975,34)};float r=K[0].y;for(int i=1;i<9;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}

float sh(float t){static const float2 K[8]={float2(1.7,0),float2(1.718,1.2),float2(1.752,4.4),float2(1.785,5.8),float2(1.818,7.6),float2(1.852,10),float2(1.885,11),float2(1.985,11)};float r=K[0].y;for(int i=1;i<8;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float sq(float t){static const float2 K[8]={float2(1.718,-0.6),float2(1.752,0),float2(1.785,1),float2(1.818,3),float2(1.852,4.8),float2(1.885,7.6),float2(1.935,8.5),float2(1.985,9.5)};float r=K[0].y;for(int i=1;i<8;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}

static const float2 SP[12]={float2(1336,567),float2(1336,465),float2(1380,362),float2(1438,298),float2(1485,318),float2(1476,401),float2(1419,478),float2(1342,542),float2(1265,631),float2(1227,721),float2(1246,823),float2(1265,900)};
P vs_droite(V v){P o;int k=int(v.p.z+.5);float4 B=k==0?float4(480,1160,540,1090):float4(1130,1560,240,960);float d=k==0?62.:40.;float sc=length(modelView[0].xyz),s=modelView[2][3]<0.?-1.:1.;
 float2 q=float2(lerp(B.x,B.y,v.uv.x*.5+.5),lerp(B.z,B.w,.5-v.uv.y*.5));float f=d*sc/(540.*projection[1][1]);o.p=mul(projection,float4((q.x-960.)*f,(540.-q.y)*f,s*d*sc,1));o.uv=q;o.q=float3(k,0,0);return o;}
float2 cat(float2 a,float2 b,float2 c,float2 d,float t){return .5*(2.*b+(c-a)*t+(2.*a-5.*b+4.*c-d)*t*t+(3.*b-a-3.*c+d)*t*t*t);}
float4 ps_main(P i):SV_TARGET{float t=timing.x,T=t+2.715;float2 q=i.uv;int k=int(i.q.x+.5);float3 C=0;float A=0.;
 if(k==0){if(T<3.46||T>3.89)discard;
  // trainee : arc de cercle, epaisse a la queue, avec stries grises qui se dissipent
  {float2 p=q-float2(905.+72.*(1.-smoothstep(3.56,3.605,T)),860.);float r=length(p),a=atan2(p.y,p.x)*57.29578;if(a<0.)a+=360.;float h=th(t),b=tq(t);float u=(a-b)/max(h-b,1.);float n=vn(float2(r*.05,a*.015-t*3.)),n2=vn(float2(r*.11,a*.02+t*4.));
   float W=te(t);float e=min(211.-r,r-(211.-W*lerp(1.12,.42,saturate(u))));float ap=smoothstep(3.553,3.566,T)*(1.-smoothstep(3.665,3.70,T));
   float al=smoothstep(-6.,9.,e+(n-.5)*10.)*smoothstep(-.05,.12,u+(n2-.5)*.25)*smoothstep(1.05,.93,u);
   float ga=smoothstep(3.585,3.625,T)*(1.-smoothstep(3.675,3.74,T))*smoothstep(80.,100.,a)*(1.-smoothstep(185.,235.,a))*smoothstep(214.,200.,r)*smoothstep(70.,150.,r)*smoothstep(.15,.95,vn(float2(r*.022+3.,a*.012))*.75+n2*.25);
   mel(C,A,lerp(lin3(kT),lin3(float3(.30,.30,.38)),.55),ga*.55);mel(C,A,lin3(kT)*(.45+.9*n2),al*ap*.97);}
  // portail : boule sombre au bord violet, creusee d'un croissant qui tourne
  {float2 c=float2(px(t),py(t));float R=pr(t);float2 p=(q-c)/R;float r=length(p);float a=atan2(p.y,p.x);float g=pa(t)*.0174533,b=pb_(t);float2 d=float2(cos(g),sin(g));
   float n=vn(float2(a*2.5,t*7.)+p*1.5);float2 w=p+float2(-p.y,p.x)*.25*r;float cr=length(w-d*1.06)-b*(.92+.26*n);float al=smoothstep(1.12,.90,r+(n-.5)*.16)*smoothstep(-.05,lerp(.06,.22,smoothstep(3.57,3.62,T)),cr);
   float vis=T<3.80?1.:1.-smoothstep(3.79,3.875,T);if(T>3.558&&T<3.575)vis=.75;float ha=smoothstep(1.45,.95,r)*.16*smoothstep(-.3,.2,cr);
   float3 o=lerp(lin3(kN),lin3(kE),smoothstep(.45,1.,r+(n-.5)*.25)*lerp(.6,1.,saturate(.5+.5*dot(p,float2(-.6,-.5)))));mel(C,A,o,max(al*.97,ha)*vis);}
 }else{if(T<4.415||T>4.70)discard;float h=sh(t),b=sq(t);float f=1.-smoothstep(4.60,4.70,T);
  for(int m=0;m<3;m++){float bd=1e5,bs=0;float2 pv=0;for(int j=0;j<44;j++){float x=j/4.;int g=min(int(x),10);float2 a=cat(SP[max(g-1,0)],SP[g],SP[min(g+1,11)],SP[min(g+2,11)],x-g);
    a+=float2(m*13.-9.+5.*sin(x*1.3+m*2.),m*9.-8.+6.*cos(x*1.1+m));if(j>0){float2 ab=a-pv,ap=q-pv;float u=saturate(dot(ap,ab)/max(dot(ab,ab),1.));float d=length(ap-ab*u);if(d<bd){bd=d;bs=x-.25+u*.25;}}pv=a;}
   float u=(bs-b-m*.35)/max(h-b,.1);float w=(m==1?6.5:4.)*pow(saturate(4.*u*(1.-u)),.7)*(.6+.7*vn(float2(bs*3.,m*4.+t*5.)));mel(C,A,lin3(kF)*(.8+.5*m*.5),smoothstep(w+2.,w-1.,bd)*step(0.,u)*step(u,1.)*step(.3,w)*f*(m==1?.95:.75));}
 }
 if(A<.01)discard;return float4(srgb(saturate(C)),A);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
