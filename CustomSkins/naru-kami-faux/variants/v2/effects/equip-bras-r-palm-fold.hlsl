cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[105]={float4(0.15,0.55,131328.,0.),float4(-0.67821,-0.38788,0.,0.),float4(-0.492749,0.893759,0.,0.),float4(0.787229,0.225264,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,5.),float4(0.,0.,0.,0.303668),float4(0.25,0.315048,328707.,1.),float4(0.0405036,0.,0.,0.),float4(0.824743,0.,0.,0.),float4(-0.564056,0.,0.,0.),float4(1.05288,21.4389,-14.6624,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.414408),float4(0.25,0.475214,328707.,1.),float4(-0.0646468,0.,0.,0.),float4(0.027176,0.,0.,0.),float4(0.997538,0.,0.,0.),float4(-9.88258,4.15441,152.494,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.926983),float4(0.25,0.357525,328707.,1.),float4(0.078521,0.,0.,0.),float4(-0.170312,0.,0.,0.),float4(0.982257,0.,0.,0.),float4(16.3441,-35.4504,204.457,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.484857),float4(0.25,0.362015,328707.,1.),float4(-0.0794605,0.,0.,0.),float4(0.0452645,0.,0.,0.),float4(-0.99581,0.,0.,0.),float4(-13.3933,7.62947,-167.847,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.65998),float4(0.25,0.370735,328707.,1.),float4(0.150344,0.,0.,0.),float4(0.173963,0.,0.,0.),float4(-0.973208,0.,0.,0.),float4(11.6227,13.4486,-75.2363,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.602377),float4(0.25,0.328419,328707.,1.),float4(0.0770109,0.,0.,0.),float4(-0.0657916,0.,0.,0.),float4(0.994857,0.,0.,0.),float4(15.3957,-13.1528,198.888,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.072372),float4(0.25,0.4524,328707.,1.),float4(-0.134974,0.,0.,0.),float4(-0.590718,0.,0.,0.),float4(-0.795509,0.,0.,0.),float4(-8.31848,-36.4062,-49.0275,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.652527),float4(0.25,0.780475,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(7.07021,4.9369,-4.12528,2.),float4(0.,0.,0.,0.),float4(0.,0.22165,-0.279588,0.383865),float4(0.25,0.706963,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(6.43608,-5.45628,154.845,2.),float4(0.,0.,0.,0.),float4(0.,0.236874,0.331138,0.033548),float4(0.25,0.786523,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(8.42162,6.93151,-100.233,2.),float4(0.,0.,0.,0.),float4(0.,0.11197,0.520222,0.141397),float4(0.25,0.704206,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(2.42042,5.06785,-23.3972,2.),float4(0.,0.,0.,0.),float4(0.,0.951881,0.512623,0.424727),float4(0.25,0.71301,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-1.81957,-8.68474,131.206,2.),float4(0.,0.,0.,0.),float4(0.,0.0481367,0.695331,0.495514),float4(0.25,0.59839,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(13.0271,-11.2977,-21.2055,2.),float4(0.,0.,0.,0.),float4(0.,0.464227,0.210737,0.481213),float4(0.25,0.776588,526086.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-12.195,-6.91262,28.9704,2.),float4(0.,0.,0.,0.),float4(0.,0.301774,-0.260388,0.680312)};
static const float4 CB[81]={float4(1.,1.,1.,6.5),float4(0.875,0.875,0.875,6.18486),float4(0.75,0.75,0.75,5.44341),float4(0.625,0.625,0.625,4.41775),float4(0.5,0.5,0.5,3.25),float4(0.375,0.375,0.375,2.08225),float4(0.25,0.25,0.25,1.05659),float4(0.125,0.125,0.125,0.315143),float4(0.,0.,0.,1.80082e-7),float4(0.,0.,1.,1.),float4(0.0535714,0.,1.,1.),float4(0.107143,0.,1.,1.),float4(0.160714,0.,1.,1.),float4(0.214286,0.,1.,1.),float4(0.267857,0.,1.,1.),float4(0.3,0.,1.,1.),float4(0.3,0.,1.,1.),float4(0.3,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(2.5,2.5,2.5,1.),float4(2.1875,2.1875,2.1875,0.875),float4(1.875,1.875,1.875,0.75),float4(1.5625,1.5625,1.5625,0.625),float4(1.25,1.25,1.25,0.5),float4(0.9375,0.9375,0.9375,0.375),float4(0.625,0.625,0.625,0.25),float4(0.3125,0.3125,0.3125,0.125),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.1875,0.625,0.),float4(0.936909,1.24882,0.934547,0.),float4(0.78125,1.125,0.78125,0.),float4(0.625,1.,0.625,0.),float4(0.46875,0.875,0.46875,0.),float4(0.3125,0.75,0.3125,0.),float4(0.15625,0.625,0.15625,0.),float4(8.33333e-8,0.5,8.33333e-8,0.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,1.),float4(1.15,1.15,1.15,1.),float4(0.275,0.275,0.275,1.),float4(0.1,0.1,0.1,1.),float4(0.1,0.1,0.1,0.838626),float4(0.1,0.1,0.1,0.503001),float4(0.1,0.1,0.1,0.165874),float4(0.1,0.1,0.1,2.89906e-8),float4(1.,1.,1.,1.),float4(0.875,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.625,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.125,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.33,1.,1.,0.),float4(0.595056,0.649537,0.649537,0.),float4(0.949393,0.121536,0.121536,0.),float4(0.943968,-0.0572286,-0.0572286,0.),float4(0.765734,-0.100207,-0.100207,0.),float4(0.522632,-0.0923942,-0.0923942,0.),float4(0.274251,-0.0573693,-0.0573693,0.),float4(0.0801774,-0.0187116,-0.0187116,0.),float4(2.36587e-8,-5.76023e-9,-5.76023e-9,0.)};
OutV vs_b(InV v){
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
OutV vs_droite(InV v){OutV o=vs_b(v);o.cd=1.;if(o.id<900&&o.col.a<=0.)o.cd.z=-1.;return o;}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// COUCHES Coven_Melee_Equip_Pulse_MI|Coven_Melee_Embers_MI|Coven_Melee_Ash_MI
static const float4 KC[20]={float4(0.,1.,0.,0.),float4(1.,1.,0.1,0.),float4(1.,0.,0.,0.),float4(0.,1.,1.,0.),float4(0.,1.,3.,0.5),float4(0.,0.,0.,1.),float4(1.,0.5,0.,0.),float4(0.,0.,0.,0.3),float4(0.,0.3,1.,3.),float4(3.,3.,1.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,1.,0.,0.)};
static const int2 TP[3]={int2(0,0),int2(1,10),int2(2,15)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(2364,80,80,1),int4(2764,48,48,0),int4(740,80,80,0)};
static const float4 PA[48]={float4(0.026241,0.045186,0.093059,0.),float4(0.056128,0.061246,0.095307,0.),float4(0.14996,0.11193,0.097587,0.),float4(0.2705,0.17789,0.10224,0.),float4(0.43415,0.26636,0.10702,0.),float4(0.59062,0.35153,0.11193,0.),float4(0.75294,0.43966,0.11697,0.),float4(0.87137,0.50888,0.12214,0.),float4(0.96469,0.55834,0.12477,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(1.,0.57758,0.12744,0.),float4(0.0018212,0.030713,0.17465,0.),float4(0.0018212,0.030713,0.17465,0.),float4(0.0018212,0.030713,0.17465,0.),float4(0.0018212,0.030713,0.17465,0.),float4(0.0021247,0.039546,0.18447,0.),float4(0.0021247,0.039546,0.18447,0.),float4(0.0021247,0.039546,0.18447,0.),float4(0.0021247,0.039546,0.18447,0.),float4(0.0021247,0.049707,0.19462,0.),float4(0.0021247,0.049707,0.19462,0.),float4(0.0021247,0.049707,0.19462,0.),float4(0.0021247,0.049707,0.19462,0.),float4(0.0024282,0.061246,0.20508,0.),float4(0.0024282,0.061246,0.20508,0.),float4(0.0024282,0.061246,0.20508,0.),float4(0.0024282,0.061246,0.20508,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.00060705,0.),float4(0.,0.00030353,0.0015176,0.),float4(0.,0.00030353,0.0033465,0.),float4(0.,0.0012141,0.0069954,0.),float4(0.00030353,0.0036765,0.020289,0.),float4(0.00091058,0.007499,0.045186,0.),float4(0.0012141,0.013702,0.082283,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
#define P1(x) pal(1,x)
#define P2(x) pal(2,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[10];[loop]for(int g9=0;g9<10;g9++)K9[g9]=KC[min(ko+g9,19)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);t.y=(int)(K9[3].y);k1=(float2(z.x*K9[3].z-z.y*K9[3].w,z.x*K9[4].x+z.y*K9[4].y)+.5)*float2(K9[4].z,K9[4].w)+float2(K9[5].x,K9[5].y)+float2(K9[5].z,K9[5].w)*inf.y;break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[6].x)*pow(saturate(s.y),K9[6].y)*bord(float4(K9[6].z,K9[6].w,K9[7].x,K9[7].y),float4(K9[7].z,K9[7].w,K9[8].x,K9[8].y),uv));float lu=max(c.r,max(c.g,c.b));R=float4(P0(pow(a,K9[8].z))*float3(K9[8].w,K9[9].x,K9[9].y)*lu,saturate(a*c.a*K9[9].z));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(P1(pow(a,K9[3].x))*float3(K9[3].y,K9[3].z,K9[3].w)*lu,saturate(a*c.a*K9[4].x));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w)-saturate(K9[3].x-d.x));float lu=max(c.r,max(c.g,c.b));R=float4(P2(pow(a,K9[3].y))*float3(K9[3].z,K9[3].w,K9[4].x)*lu,saturate(a*c.a*K9[4].y));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
