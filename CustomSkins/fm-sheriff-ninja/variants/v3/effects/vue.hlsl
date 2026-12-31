cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
float g1(float t){static const float2 K[6]={float2(0.42,1005),float2(0.45,734),float2(0.49,416),float2(0.52,344),float2(0.59,383),float2(0.68,450)};float r=K[0].y;for(int i=1;i<6;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float d1(float t){static const float2 K[7]={float2(0.42,1440),float2(0.46,1440),float2(0.49,1250),float2(0.52,1010),float2(0.55,830),float2(0.6,720),float2(0.7,640)};float r=K[0].y;for(int i=1;i<7;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float tip(float t){static const float2 K[6]={float2(1.17,120),float2(1.2,495),float2(1.24,909),float2(1.27,1215),float2(1.3,1464),float2(1.34,1650)};float r=K[0].y;for(int i=1;i<6;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float que(float t){static const float2 K[9]={float2(1.2,-300),float2(1.24,60),float2(1.27,300),float2(1.3,420),float2(1.34,630),float2(1.37,690),float2(1.4,960),float2(1.44,1100),float2(1.48,1350)};float r=K[0].y;for(int i=1;i<9;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float ah(float t){static const float2 K[10]={float2(0.83,-85),float2(0.89,-45),float2(0.92,-30),float2(0.95,30),float2(0.97,80),float2(1.02,125),float2(1.05,130),float2(1.08,120),float2(1.11,60),float2(1.15,0)};float r=K[0].y;for(int i=1;i<10;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float aq(float t){static const float2 K[8]={float2(0.83,-100),float2(0.89,-150),float2(0.92,-180),float2(0.95,-110),float2(0.97,-50),float2(1.02,-70),float2(1.05,-95),float2(1.15,-110)};float r=K[0].y;for(int i=1;i<8;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}

static const float TG[9]={0.55,0.59,0.62,0.69,0.75,0.82,0.85,0.89,0.93};static const float2 GP[36]={float2(617,478),float2(535,455),float2(517,450),float2(503,448),float2(482,441),float2(409,422),float2(355,410),float2(292,406),float2(222,410),float2(673,625),float2(659,621),float2(648,621),float2(620,614),float2(596,604),float2(542,593),float2(491,576),float2(433,553),float2(376,520),float2(627,728),float2(608,731),float2(587,726),float2(575,724),float2(580,728),float2(563,721),float2(531,710),float2(468,684),float2(393,635),float2(641,850),float2(589,847),float2(556,845),float2(517,836),float2(486,826),float2(435,819),float2(409,812),float2(360,789),float2(320,745)};
float3 lin3(float3 c){return pow(c,2.2);}
P vs_droite(V v){P o;int k=int(v.p.z+.5);float4 B=k==0?float4(300,1480,390,940):k==1?float4(-60,420,330,880):float4(-60,1640,600,880);float d=k==0?62.:k==1?62.:40.;float sc=length(modelView[0].xyz),s=modelView[2][3]<0.?-1.:1.;
 float2 q=float2(lerp(B.x,B.y,v.uv.x*.5+.5),lerp(B.z,B.w,.5-v.uv.y*.5));float f=d*sc/(540.*projection[1][1]);o.p=mul(projection,float4((q.x-960.)*f,(540.-q.y)*f,s*d*sc,1));o.uv=q;o.q=float3(k,0,0);return o;}
void mel(inout float3 C,inout float A,float3 c,float a){a=saturate(a);float n=a+A*(1.-a);C=(c*a+C*A*(1.-a))/max(n,1e-4);A=n;}
float4 ps_main(P i):SV_TARGET{float t=timing.x;float2 q=i.uv;int k=int(i.q.x+.5);float3 C=0;float A=0.;float3 cH=lin3(wH),cM=lin3(wB),cD=lin3(wA),cN=lin3(wS);
 if(k==0){
  if(t>.41&&t<.70){float L=g1(t),R=d1(t),u=(q.x-L)/(R-L);float h=smoothstep(.42,.45,t);float yt=lerp(545.,503.,h)+38.*u*u*.6+5.*vn(float2(q.x*.02,t*9.)),yb=lerp(872.,832.,h)-6.*u+5.*vn(float2(q.x*.02,t*9.+5.));
   float fx=smoothstep(-.02,.07,u)*(1.-smoothstep(.50,1.,u))*(1.-smoothstep(.55,.69,t));float dy=min(q.y-yt,yb-q.y);float in_=smoothstep(-2.,3.,dy);
   mel(C,A,lerp(cD,cM,.18+.35*vn(float2(q.x*.004-t*6.,q.y*.03))),in_*fx*lerp(.74,.88,1.-wR));
   float ed=exp(-abs(dy-2.)/(2.+9.*(1.-saturate(u))))*(1.-smoothstep(.55,1.,u));mel(C,A,cH,ed*fx*1.25);
   for(int m=0;m<4;m++){float y0=m==0?686.:m==1?628.:m==2?742.:575.;float z=y0+26.*(vn(float2(q.x*.009+m*7.,m+t*3.))-.5)+10.*(abs(frac(q.x*.0045+m*.37)-.5)-.25);float w=(m==0?7.:4.)*smoothstep(.30,.75,vn(float2(q.x*.008-t*4.,m*5.)));mel(C,A,cH,smoothstep(w+3.,w*.4,abs(q.y-z))*fx*(m==0?1.:.75)*step(.05,w));}
   float2 e=q-float2(496.,686.);mel(C,A,cN,smoothstep(.505,.53,t)*(1.-smoothstep(.58,.63,t))*1.6*exp(-abs(e.x)/75.-abs(e.y)/(3.5+17.*exp(-abs(e.x)/26.))));}
  if(t>.46&&t<.96){int a=0;for(int m=0;m<8;m++)if(t>=TG[m])a=m;float f=saturate((t-TG[a])/(TG[a+1]-TG[a]));for(int g=0;g<4;g++){float2 c=lerp(GP[g*9+a],GP[g*9+a+1],f);if(t<.55)c.x+=(.55-t)*1700.;
    float et=1.+2.6*(1.-smoothstep(.49,.60,t)),e2=1.+1.9*smoothstep(.85,.93,t);float R=(g==0?35.:g==1?30.:g==2?33.:37.);float2 p=q-c;float an=t<.7?.08:.72+.12*g;p=float2(p.x*cos(an)+p.y*sin(an),-p.x*sin(an)+p.y*cos(an));p/=R;p.x/=et*e2;p.y*=lerp(1.,1.7,saturate(max(et,e2)-1.));
    float poi=1.+.22*smoothstep(.75,1.,p.x/max(length(p),.01));float r=length(p)/poi;float al=smoothstep(1.,.93,r)*smoothstep(.465,.51,t)*(1.-smoothstep(.91,.955,t));if(al<=0.)continue;
    float tn=t*5.+g*1.7;float fac=smoothstep(.02,.10,p.y*cos(tn)+p.x*sin(tn)*.5+.10*sin(p.x*5.+g));float3 o=lerp(lerp(cD,lerp(cM,cH,.25*wR),.30+.45*saturate(p.x*.5+.5)),lerp(cM,cH,.62),fac);o=lerp(o,cN,smoothstep(.70,.86,r));mel(C,A,o,al*.97);}}
 }else if(k==1){if(t<.83||t>1.16)discard;float b=smoothstep(.92,.97,t);float2 c=float2(175.,lerp(550.,656.,b));float R=lerp(180.,150.,b);float2 p=q-c;float r=length(p),a=atan2(p.y,p.x)*57.29578;
  for(int m=0;m<2;m++){if(m==1&&t<.98)continue;float H=ah(t)-(m?18.:0.),T=aq(t)+(m?25.:0.);float aa=a;if(aa>H+90.)aa-=360.;float u=(aa-T)/max(H-T,1.);if(u<0.||u>1.)continue;float R2=m?R*.64:R,w=(m?20.:25.)*pow(saturate(4.*u*(1.-u)),.6)*(.85+.3*vn(float2(a*.05,t*8.)));float e=w-abs(r-R2-6.*sin(u*6.+m));
   float al=smoothstep(0.,3.,e);float bo=1.-smoothstep(2.,8.,e);float li=smoothstep(3.5,.5,abs(r-R2-w*.25));float fi=1.-smoothstep(1.03,1.12,t);float f2=1.-smoothstep(1.08,1.16,t);
   mel(C,A,lerp(cD,cM,.35+.45*vn(float2(a*.03-t*4.,r*.05))),al*.85*fi);mel(C,A,cN,al*max(bo,li*.6)*f2);}
 }else{if(t<1.165||t>1.49)discard;float X=tip(t),Q0=que(t);float yc=790.-85.*pow(saturate(q.x/1464.),1.6);float hw=66.*pow(saturate((X-q.x)/300.),.55)*lerp(1.,.55,smoothstep(1.28,1.40,t));float fq=smoothstep(Q0,Q0+260.,q.x);float e=hw-abs(q.y-yc+8.*(vn(float2(q.x*.01,t*7.))-.5));
   float co=1.-smoothstep(1.32,1.39,t),f=1.-smoothstep(1.42,1.49,t);float al=smoothstep(0.,3.,e)*fq;float a=vn(float2(q.x*.007-t*9.,q.y*.032)),b=vn(float2(q.x*.013-t*12.,q.y*.05+4.));
   mel(C,A,lerp(cD,cM,.15+.55*a),al*lerp(.72,.9,1.-wR)*co);mel(C,A,cH,al*co*saturate(pow(1.-abs(2.*a-1.),9.)+pow(1.-abs(2.*b-1.),13.)*.7));mel(C,A,cN,fq*exp(-abs(e-3.)/3.4)*step(-6.,e)*f*step(1.,hw));
   for(int m=0;m<3;m++){float x=m==0?705.+5000.*(t-1.27):m==1?810.+7200.*(t-1.27):870.+9800.*(t-1.27);float y=(m==0?768.:m==1?737.:676.)-.028*(x-800.);float2 p=float2((q.x-x)/66.,(q.y-y+.05*(q.x-x))/(11.*lerp(.25,1.,saturate((q.x-x)/110.+.5))));mel(C,A,cN,smoothstep(1.,.8,length(p))*(1.-smoothstep(1.36,1.42,t)));}
 }
 if(A<.01)discard;return float4(srgb(saturate(C)),A);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
