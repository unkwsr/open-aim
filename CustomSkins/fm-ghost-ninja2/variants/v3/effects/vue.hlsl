cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
float tip(float t){static const float2 K[5]={float2(0.8,520),float2(0.83,1065),float2(0.87,1392),float2(0.9,1500),float2(0.95,1500)};float r=K[0].y;for(int i=1;i<5;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}
float que(float t){static const float2 K[6]={float2(0.8,300),float2(0.83,440),float2(0.87,600),float2(0.9,860),float2(0.93,1130),float2(0.97,1420)};float r=K[0].y;for(int i=1;i<6;i++)if(t>=K[i-1].x)r=lerp(K[i-1].y,K[i].y,saturate((t-K[i-1].x)/(K[i].x-K[i-1].x)));return r;}

static const float TG[11]={0.33,0.37,0.4,0.43,0.47,0.5,0.53,0.57,0.77,0.8,0.825};static const float2 GP[33]={float2(1240,860),float2(960,744),float2(816,610),float2(552,432),float2(456,384),float2(350,452),float2(374,509),float2(376,520),float2(389,523),float2(400,520),float2(430,518),float2(1290,770),float2(1008,634),float2(792,500),float2(648,384),float2(518,346),float2(442,394),float2(456,456),float2(482,464),float2(485,470),float2(538,490),float2(600,500),float2(1370,900),float2(1094,816),float2(1008,682),float2(744,548),float2(648,490),float2(542,548),float2(576,576),float2(578,584),float2(578,581),float2(624,586),float2(690,588)};float3 lin3(float3 c){return pow(c,2.2);}
P vs_droite(V v){P o;int k=int(v.p.z+.5);float4 B=k==0?float4(180,1560,300,1080):float4(200,1560,440,700);float d=k==0?62.:60.;float sc=length(modelView[0].xyz),s=modelView[2][3]<0.?-1.:1.;
 float2 q=float2(lerp(B.x,B.y,v.uv.x*.5+.5),lerp(B.z,B.w,.5-v.uv.y*.5));float f=d*sc/(540.*projection[1][1]);o.p=mul(projection,float4((q.x-960.)*f,(540.-q.y)*f,s*d*sc,1));o.uv=q;o.q=float3(k,0,0);return o;}
void mel(inout float3 C,inout float A,float3 c,float a){a=saturate(a);float n=a+A*(1.-a);C=(c*a+C*A*(1.-a))/max(n,1e-4);A=n;}
float4 ps_main(P i):SV_TARGET{float t=timing.x;float2 q=i.uv;int k=int(i.q.x+.5);float3 C=0;float A=0.;float3 cH=lin3(wH),cM=lin3(wB),cD=lin3(wA),cN=lin3(wS);
 if(k==0){
  if(t>.27&&t<.54){float2 o=lerp(float2(640,520),float2(560,480),smoothstep(.30,.34,t)),ax=normalize(float2(.905,.425));float2 r=q-o;float x=dot(r,ax),y=dot(r,float2(-ax.y,ax.x));
   float x0=lerp(420.,0.,smoothstep(.27,.33,t)),x1=lerp(930.,760.,smoothstep(.33,.42,t))*lerp(1.,.72,smoothstep(.42,.52,t));float u=saturate((x-x0)/(x1-x0));float hw=lerp(78.,128.,u)*lerp(1.,.8,smoothstep(.36,.46,t));
   float f=smoothstep(0.,.10,(x-x0)/(x1-x0))*(1.-smoothstep(.72,1.02,(x-x0)/(x1-x0)+.12*(vn(float2(y*.05,3.))-.5)))*(1.-smoothstep(.35,.50,t));float yy=y/hw;float in_=smoothstep(1.,.93,abs(yy));
   float fl=t<.42?0.:.5;mel(C,A,lerp(lin3(wP),lin3(wQ),.05+.45*vn(float2(x*.004+t*5.,y*.03))),in_*f*.82);
   mel(C,A,cH,saturate(smoothstep(.05,.0,abs(abs(yy)-.96))+.0)*f*.9);mel(C,A,lin3(wQ),exp(-abs(abs(yy)-.96)*9.)*f*.45);
   for(int m=0;m<4;m++){float z=-.62+m*.42+.22*(vn(float2(x*.007+m*5.,m+t*3.))-.5);float w=(m==1||m==3?.055:.03)*smoothstep(.35,.75,vn(float2(x*.008+t*6.,m*5.)));mel(C,A,lin3(wQ),exp(-abs(yy-z)*11.)*step(.004,w)*f*.5);mel(C,A,cH,smoothstep(w+.03,w*.3,abs(yy-z))*step(.004,w)*f);}
   float g2=(1.-smoothstep(.40,.53,t))*smoothstep(.33,.38,t);for(int m2=0;m2<3;m2++){float z=-.8+m2*.75;mel(C,A,cM,exp(-abs(yy-z)*26.)*smoothstep(0.,.15,u)*(1.-smoothstep(.3,1.,u))*g2*.7);}}
  if(t>.32&&t<.83){int a=0;for(int m=0;m<10;m++)if(t>=TG[m])a=m;float f=saturate((t-TG[a])/(TG[a+1]-TG[a]));
   float ha=smoothstep(.50,.56,t)*(1.-smoothstep(.77,.81,t));
   for(int g=0;g<3;g++){float2 c=lerp(GP[g*11+a],GP[g*11+a+1],f);float et=1.+1.5*(1.-smoothstep(.44,.52,t)),e2=1.+.9*smoothstep(.775,.80,t);float R=(g==1?34.:28.)*lerp(1.,.72,smoothstep(.775,.80,t));c.y+=24.*smoothstep(.45,.52,t);R*=smoothstep(.32,.40,t);float2 p=q-c;float hh=exp(-dot(p,p)/5200.);mel(C,A,lin3(lerp(wP,wQ,.45)),hh*ha*.55);
    float an=t<.46?.55:0.;p=float2(p.x*cos(an)+p.y*sin(an),-p.x*sin(an)+p.y*cos(an))/max(R,1.);p.x/=max(et,e2);p.y*=lerp(1.,1.8,saturate(max(et,e2)-1.));float r=length(p);float al=smoothstep(1.,.90,r)*(1.-smoothstep(.80,.825,t));if(al<=0.)continue;
    float tn=t*5.+g*1.7;float fac=smoothstep(.02,.14,p.y*cos(tn)+p.x*sin(tn)*.5+.12*sin(p.x*5.+g));float3 o=lerp(lerp(cD,cM,.55+.4*p.x),lerp(cM,cH,.55),fac);o=lerp(o,cN,max(smoothstep(.66,.84,r),smoothstep(.772,.80,t)));mel(C,A,o,al*.97);}}
 }else{if(t<.80||t>1.0)discard;float X=tip(t),Q0=que(t);float yc=566.+.055*(q.x-1000.);float hw=62.*pow(saturate((X-q.x)/260.),.5);float fq=smoothstep(Q0,Q0+240.,q.x);float e=hw-abs(q.y-yc+8.*(vn(float2(q.x*.01,t*7.))-.5));
   float f=1.-smoothstep(.93,.99,t);float al=smoothstep(0.,3.,e)*fq*f;float a=vn(float2(q.x*.0030-t*7.,q.y*.034)),b=vn(float2(q.x*.0055-t*10.,q.y*.05+4.));
   mel(C,A,lerp(lin3(wP),lin3(wQ),.05+.5*a),al*.82);mel(C,A,cH,al*saturate(pow(1.-abs(2.*a-1.),9.)+pow(1.-abs(2.*b-1.),13.)*.7));
   mel(C,A,cN,fq*f*exp(-abs(e-4.)/lerp(3.,11.,smoothstep(X-420.,X-60.,q.x)))*step(-7.,e)*step(1.,hw));
   for(int m=0;m<4;m++){float x=lerp(Q0-150.+m*70.,Q0+m*120.,.5),y=yc-46.+m*31.;float2 p=float2((q.x-x)/34.,(q.y-y)/4.5);mel(C,A,cN,smoothstep(1.,.7,length(p))*f*smoothstep(.83,.86,t));}
 }
 if(A<.01)discard;return float4(srgb(saturate(C)),A);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
