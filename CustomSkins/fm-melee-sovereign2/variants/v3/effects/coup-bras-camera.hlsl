cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[84]={float4(0.2,0.6,131328.,2.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-14.8),float4(0.,0.,0.,0.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.528606),float4(0.2,0.6,132099.,4.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-0.2),float4(0.,0.,0.,1.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.924369),float4(0.185,0.55,132355.,8.),float4(1.,0.,0.,0.),float4(0.,1.,0.,15.),float4(0.,0.,1.,-6.125),float4(0.,0.,0.,1.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.176174),float4(0.2,0.6,132099.,16.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-0.2),float4(0.,0.,0.,1.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.924369),float4(0.2,0.6,132870.,2.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-14.7),float4(0.,0.,0.,2.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.457417),float4(0.2,0.6,133384.,4.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-0.2),float4(0.,0.,0.,3.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.954802),float4(0.185,0.55,133640.,8.),float4(1.,0.,0.,0.),float4(0.,1.,0.,15.),float4(0.,0.,1.,-6.125),float4(0.,0.,0.,3.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.132915),float4(0.2,0.6,133384.,16.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-0.2),float4(0.,0.,0.,3.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.954802),float4(0.18,0.7,134155.,2.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,-14.1),float4(0.,0.,0.,4.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.475855),float4(0.19,0.7,134411.,4.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,1.),float4(0.,0.,0.,4.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.36423),float4(0.2,0.7,134667.,8.),float4(1.,0.,0.,0.),float4(0.,1.,0.,15.),float4(0.,0.,1.,-4.8),float4(0.,0.,0.,4.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.812245),float4(0.19,0.7,134411.,16.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,1.),float4(0.,0.,0.,4.135),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.36423)};
static const float4 CB[135]={float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(0.066667,0.,0.164706,1.2),float4(1.,0.8,1.,1.),float4(1.,0.00169385,1.,1.),float4(1.,-0.0723138,1.,1.),float4(1.,-0.249213,1.,1.),float4(1.,-0.47963,1.,1.),float4(1.,-0.714038,1.,1.),float4(1.,-0.902883,1.,1.),float4(1.,-0.996793,1.,1.),float4(1.,-1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(0.069835,0.,0.166667,1.2),float4(1.,1.,1.,1.),float4(1.,-0.259653,1.,1.),float4(1.,-0.296062,1.,1.),float4(1.,-0.393732,1.,1.),float4(1.,-0.533415,1.,1.),float4(1.,-0.68948,1.,1.),float4(1.,-0.83633,1.,1.),float4(1.,-0.948356,1.,1.),float4(1.,-1.,1.,1.),float4(1.,0.95,1.,1.),float4(1.,0.346518,1.,1.),float4(1.,-0.129106,1.,1.),float4(1.,-0.228039,1.,1.),float4(1.,-0.294295,1.,1.),float4(1.,-0.356403,1.,1.),float4(1.,-0.422579,1.,1.),float4(1.,-0.50104,1.,1.),float4(1.,-0.6,1.,1.),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.155265,1.,0.,1.3),float4(0.,0.8,1.,1.77),float4(0.,0.00169386,0.9125,1.56125),float4(0.,-0.0723138,0.825,1.3525),float4(0.,-0.249213,0.7375,1.14375),float4(0.,-0.47963,0.65,0.935),float4(0.,-0.714038,0.5625,0.72625),float4(0.,-0.902883,0.475,0.5175),float4(0.,-0.996793,0.3875,0.30875),float4(0.,-1.,0.3,0.1),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.2),float4(1.,1.,1.,1.7),float4(1.,-0.259653,0.9125,1.525),float4(1.,-0.296062,0.825,1.35),float4(1.,-0.393732,0.7375,1.175),float4(1.,-0.533415,0.65,1.),float4(1.,-0.68948,0.5625,0.825),float4(1.,-0.83633,0.475,0.65),float4(1.,-0.948356,0.3875,0.475),float4(1.,-1.,0.3,0.3),float4(1.,0.95,1.,1.75),float4(1.,0.346518,0.9125,1.67316),float4(1.,-0.129106,0.825,1.4957),float4(1.,-0.228039,0.7375,1.25642),float4(1.,-0.294295,0.65,0.9941),float4(1.,-0.356403,0.5625,0.747552),float4(1.,-0.422579,0.475,0.555568),float4(1.,-0.50104,0.3875,0.456944),float4(1.,-0.6,0.3,0.490476),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(1.,1.,1.,0.7),float4(0.,1.05,1.,1.),float4(0.,0.0531007,1.,1.),float4(0.,-0.18029,1.,1.),float4(0.,-0.376731,1.,1.),float4(0.,-0.568139,1.,1.),float4(0.,-0.740342,1.,1.),float4(0.,-0.879167,1.,1.),float4(0.,-0.970444,1.,1.),float4(0.,-1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,-0.0936169,1.,1.),float4(1.,-0.278852,1.,1.),float4(1.,-0.462277,1.,1.),float4(1.,-0.633829,1.,1.),float4(1.,-0.783441,1.,1.),float4(1.,-0.90105,1.,1.),float4(1.,-0.976591,1.,1.),float4(1.,-1.,1.,1.),float4(1.,1.075,1.,1.),float4(1.,0.0591134,1.,1.),float4(1.,-0.180551,1.,1.),float4(1.,-0.376594,1.,1.),float4(1.,-0.567488,1.,1.),float4(1.,-0.739255,1.,1.),float4(1.,-0.877915,1.,1.),float4(1.,-0.96949,1.,1.),float4(1.,-1.,1.,1.)};
OutV vs_droite(InV v){
 OutV o=(OutV)0;int id=(int)(v.n.x+.5);
 float4 R7[7];[loop]for(int g7=0;g7<7;g7++)R7[g7]=ENT[id*7+g7];float4 a=R7[0],m0=R7[1],m1=R7[2],m2=R7[3],vi=R7[4],ac=R7[5],x=R7[6];
 uint em=(uint)round(a.z),fl=(uint)(a.w+.5);bool sprite=(fl&1)!=0;float ech=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,rg=(float)(fl>>1);
 float s=timing.x-a.x,age;
 if(a.y<=0.){age=0.;}
 else if(a.x<0.){age=frac(timing.x/a.y-a.x);s=age*a.y;}
 else age=s/a.y;
 if(age<0.||age>1.||s<0.&&a.y>0.||rg>.5&&abs(log2(max(ech,1e-4)/rg))>.5){o.pos=float4(2.,2.,2.,1.);return o;}
 float ax0=saturate(age)*8.;int i0=min((int)ax0,7);float4 L[3];[loop] for(int n0=0;n0<3;n0++){int b0=(int)((em>>(n0*8))&255u)*9+i0;L[n0]=lerp(CB[b0],CB[b0+1],ax0-i0);}
 float4 c=L[0],z=L[2];o.col=c;o.dyn=L[1];float inv=rg>.5?1./rg:1.;o.inf=float4(age,s,a.y,timing.x);o.id=(int)floor(vi.w+.001);o.fo=saturate(1.-(vi.w-o.id)/.9);o.uv=v.uv;o.hz=x.w;
 float3 d=vi.xyz*s+.5*ac.xyz*s*s;
 float unit=ech*.01*inv;
 float4 p;
 if(!sprite){
  float an=x.x*s*6.2831853,cs=cos(an),sn=sin(an);
  float3 q=v.pos*z.xyz;q=float3(q.x*cs-q.y*sn,q.x*sn+q.y*cs,q.z);
  float3 w=float3(dot(m0,float4(q,1.)),dot(m1,float4(q,1.)),dot(m2,float4(q,1.)))+d;
  p=mul(modelView,float4(w*inv,1.));
  float3 n=float3(v.n.yz,1.-abs(v.n.y)-abs(v.n.z));if(n.z<0.)n.xy=(1.-abs(n.yx))*(n.xy>=0.?1.:-1.);
  o.nv=mul((float3x3)normalView,float3(dot(m0.xyz,n),dot(m1.xyz,n),dot(m2.xyz,n)));
 }else{
  p=mul(modelView,float4((float3(m0.w,m1.w,m2.w)+d)*inv,1.));
  float2 k=v.pos.xy*z.xy;float an=(x.y+x.z*s)*6.2831853,cs=cos(an),sn=sin(an);k=float2(k.x*cs-k.y*sn,k.x*sn+k.y*cs);
  float3 ax=float3(m0.x,m1.x,m2.x);
  if(dot(ax,ax)>.1){float2 l=mul(modelView,float4(ax,0.)).xy;l=l/max(length(l),1e-5);p.xy+=(l*k.y+float2(l.y,-l.x)*k.x)*unit;}
  else p.xy+=k*unit;
  o.nv=float3(0.,0.,1.);
 }
 p.xyz+=normalize(-p.xyz)*ac.w*unit;
 o.vp=p.xyz;o.pos=mul(projection,p);return o;
}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// COUCHES Melee_Sovereign_Attack_Dark|Melee_Sovereign_Attack_Dark|Melee_Sovereign_Attack_MI_V3|Melee_Sovereign_Attack_MI_V3|Melee_Sovereign_Attack_HighLight_V3
static const float4 KC[12]={float4(0.,0.03,0.04,0.5),float4(0.,0.03,0.04,0.5),float4(0.,0.85,0.15,0.93212),float4(0.019047,1.,1.,0.35476),float4(0.35,0.,1.8,1.1),float4(0.,0.85,0.15,0.93212),float4(0.019047,1.,1.,0.35476),float4(0.35,0.,1.8,1.1),float4(2.,1.1,0.96643,3.6),float4(0.045238,0.,1.125,0.125),float4(3.,0.38599,0.38599,1.2),float4(3.2,0.,0.,0.)};
static const int2 TP[5]={int2(0,0),int2(0,1),int2(1,2),int2(1,5),int2(2,8)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(0,64,64,1),int4(3060,128,128,2),int4(4084,128,128,3)};
static const float4 PA[16]={float4(0.004777,0.,0.023153,0.),float4(0.011243,0.,0.022696,0.),float4(0.043456,0.,0.020289,0.),float4(0.086088,0.,0.0185,0.),float4(0.13214,0.,0.017642,0.),float4(0.18338,0.,0.015996,0.),float4(0.23687,0.,0.015209,0.),float4(0.28976,0.,0.014444,0.),float4(0.34543,0.,0.013702,0.),float4(0.40303,0.,0.012983,0.),float4(0.46399,0.,0.012286,0.),float4(0.52181,0.,0.011612,0.),float4(0.58148,0.,0.011612,0.),float4(0.64494,0.,0.01096,0.),float4(0.70498,0.,0.01033,0.),float4(0.76815,0.,0.01033,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,4)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,11)];
 [branch] switch(tp){case 0:{t.x=(int)(K9[0].x);k0=float2(uv.x*.85+.15+d.y,uv.y*.932+.019);break;}
case 1:{t.x=(int)(K9[0].x);k0=float2(uv.x*K9[0].y+K9[0].z+d.y,uv.y*K9[0].w+K9[1].x);t.y=(int)(K9[1].y);k1=uv*float2(K9[1].z,K9[1].w)+float2(inf.y*(-K9[2].x),K9[2].y);break;}
case 2:{t.x=(int)(K9[0].x);k0=float2(frac(uv.x*K9[0].y+K9[0].z),uv.y*K9[0].w+K9[1].x);t.y=(int)(K9[1].y);k1=float2(uv.x*K9[1].z+(-K9[1].w)+d.y,uv.y);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float a=s.x;R=float4(float3(K9[0].y,K9[0].z,K9[0].w),saturate(a*a*.45*c.a));break;}
case 1:{float a=s.x,n=s.y;R=float4(P0(pow(max(1e-4,n),.1486))*K9[2].z*c.rgb,saturate(a*(.12+K9[2].w*n*n)*c.a*saturate(d.w)));break;}
case 2:{float a=s.x*s.y;R=float4(float3(K9[2].x,K9[2].y,K9[2].z)*(.5+K9[2].w*a),saturate(a*K9[3].x*c.a));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
