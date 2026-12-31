cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[203]={float4(-0.0001,1.20449,131328.,1.),float4(0.,0.,0.,16.8767),float4(0.,0.,0.,20.9615),float4(0.,0.,0.,-1.9383),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.502139),float4(-0.5001,1.20449,131328.,1.),float4(0.,0.,0.,-6.14203),float4(0.,0.,0.,29.9202),float4(0.,0.,0.,-0.3057),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.871041),float4(-0.0001,0.583594,131328.,1.),float4(0.,0.,0.,-31.6026),float4(0.,0.,0.,18.3886),float4(0.,0.,0.,0.80167),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.48649),float4(-0.5001,0.583594,131328.,1.),float4(0.,0.,0.,-19.9784),float4(0.,0.,0.,35.6732),float4(0.,0.,0.,-1.18271),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.765492),float4(-0.0001,2.2112,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,19.8241),float4(0.,0.,0.,4.98609),float4(0.,4.1282,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.301499,0.017739,0.708647),float4(-0.5001,2.2112,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,11.7501),float4(0.,0.,0.,0.0742739),float4(0.,5.01616,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.0132944,-0.0464402,0.418092),float4(-0.0001,3.36547,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,22.7936),float4(0.,0.,0.,8.63047),float4(0.,3.10093,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.476902,0.0193161,0.698727),float4(-0.333433,3.36547,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,25.0889),float4(0.,0.,0.,7.66054),float4(0.,3.98234,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.258213,0.0619023,0.12928),float4(-0.666767,3.36547,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,32.7305),float4(0.,0.,0.,7.60859),float4(0.,4.03994,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.126002,-0.0374053,0.554556),float4(-0.0001,3.13516,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,31.3828),float4(0.,0.,0.,-1.35586),float4(0.,3.62685,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.418434,0.0548739,0.0353667),float4(-0.333433,3.13516,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,23.5653),float4(0.,0.,0.,6.12179),float4(0.,4.65734,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.509907,0.0241285,0.892217),float4(-0.666767,3.13516,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,34.6318),float4(0.,0.,0.,5.77152),float4(0.,3.92229,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.902257,-0.0221128,0.491956),float4(-0.0001,1.14769,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,11.8867),float4(0.,0.,0.,18.3728),float4(0.,6.0843,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.486997,0.0655332,0.169687),float4(-0.2001,1.14769,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,9.14155),float4(0.,0.,0.,-4.12558),float4(0.,9.81138,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.303566,0.0700635,0.342868),float4(-0.4001,1.14769,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,6.30893),float4(0.,0.,0.,16.4896),float4(0.,13.997,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.640936,-0.0124944,0.0714057),float4(-0.6001,1.14769,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,5.55416),float4(0.,0.,0.,13.5318),float4(0.,11.2557,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.379147,-0.0453195,0.93011),float4(-0.8001,1.14769,262403.,1.),float4(0.,0.,0.,-35.),float4(0.,0.,0.,8.75745),float4(0.,0.,0.,-6.76431),float4(0.,5.23731,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.70725,-0.00539975,0.509374),float4(-0.0001,1.46318,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,19.0422),float4(0.,0.,0.,1.61826),float4(0.,4.35167,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.311594,0.0639561,0.179607),float4(-0.2001,1.46318,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,20.4688),float4(0.,0.,0.,1.30071),float4(0.,7.78595,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.0586479,-0.038279,0.631679),float4(-0.4001,1.46318,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,19.3877),float4(0.,0.,0.,-5.06198),float4(0.,6.56863,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.969701,0.0131395,0.883607),float4(-0.6001,1.46318,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,19.1972),float4(0.,0.,0.,10.305),float4(0.,6.1916,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.860397,0.0488501,0.407082),float4(-0.8001,1.46318,327939.,1.),float4(0.,0.,0.,-11.),float4(0.,0.,0.,24.9158),float4(0.,0.,0.,3.72964),float4(0.,10.2554,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.478479,-0.0459005,0.0701621),float4(-0.0001,0.537318,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,22.7968),float4(0.,0.,0.,8.24701),float4(0.,3.80289,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.370062,0.0202025,0.842967),float4(-0.2001,0.537318,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,19.1255),float4(0.,0.,0.,-3.54656),float4(0.,7.10889,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.806954,0.000475931,0.868742),float4(-0.4001,0.537318,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,16.9113),float4(0.,0.,0.,-8.70761),float4(0.,4.43888,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.193446,0.00619565,0.946207),float4(-0.6001,0.537318,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,16.4189),float4(0.,0.,0.,-6.88708),float4(0.,3.43988,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.366647,0.0170817,0.248091),float4(-0.8001,0.537318,262403.,1.),float4(0.,0.,0.,10.),float4(0.,0.,0.,23.4188),float4(0.,0.,0.,3.56629),float4(0.,4.50771,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.554736,0.0115587,0.549899),float4(0.,0.,393475.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.101096),float4(0.,0.,393479.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.101096)};
static const float4 CB[72]={float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(100.,48.3719,4.95684,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.259436,0.259436,0.259436,0.),float4(0.486507,0.486507,0.486507,0.),float4(0.494452,0.494452,0.494452,0.),float4(0.496586,0.496586,0.496586,0.),float4(0.49872,0.49872,0.49872,0.),float4(0.416667,0.416667,0.416667,0.),float4(0.208333,0.208333,0.208333,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.500182,0.500182,0.500182,0.),float4(0.996995,0.997404,0.996175,0.),float4(0.961981,0.963866,0.958201,0.),float4(0.845941,0.848323,0.841166,0.),float4(0.531322,0.532929,0.528101,0.),float4(0.17181,0.172349,0.170729,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.500182,0.500182,0.500182,0.),float4(0.994084,0.994867,0.994867,0.),float4(0.948638,0.952249,0.952249,0.),float4(0.82963,0.834206,0.834206,0.),float4(0.520825,0.523916,0.523916,0.),float4(0.168371,0.169409,0.169409,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3),float4(1.8,0.51,0.252,0.3)};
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
// COUCHES MI_Spirit2_Pa_MI_V6|MI_Melee_Spirit2_Flower_Par002C1|MI_Melee_Spirit2_Knifelight_5|MI_Melee_Spirit2_Knifelight_14
static const float4 KC[20]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(8.,3.8697,0.39655,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.,0.054508,3.),float4(0.38028,0.11128,2.,1.),float4(1.,0.,0.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.2,0.21,0.12,20.),float4(3.85,3.,1.5,1.),float4(1.,0.,0.,0.),float4(3.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.2,0.34,0.168,1.)};
static const int2 TP[4]={int2(0,0),int2(1,4),int2(1,10),int2(0,16)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[4]={int4(4601,40,40,2),int4(4701,40,40,2),int4(12285,80,80,2),int4(12685,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[6];[loop]for(int g9=0;g9<6;g9++)K9[g9]=KC[min(ko+g9,19)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));R=float4(lerp(float3(K9[3].x,K9[3].y,K9[3].z),float3(K9[3].w,K9[4].x,K9[4].y),pow(max(a,1e-4),K9[4].z))*c.rgb*K9[4].w,saturate(a*c.a*K9[5].x));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
