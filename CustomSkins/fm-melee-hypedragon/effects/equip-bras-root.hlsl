cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[63]={float4(0.5,0.3,131328.,0.),float4(2.22045e-16,-1.1,0.,4.),float4(1.,2.44249e-16,0.,-1.5),float4(0.,0.,1.,-2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.098625),float4(0.163,0.287,132099.,0.),float4(1.1,0.,0.,9.),float4(0.,1.2,0.,0.),float4(0.,0.,1.2,-34.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.098625),float4(0.05,0.113,132355.,0.),float4(1.1,0.,0.,9.),float4(0.,1.2,0.,0.),float4(0.,0.,1.2,-34.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.89166),float4(0.05,0.4,132870.,0.),float4(1.1,0.,0.,9.),float4(0.,1.2,0.,0.),float4(0.,0.,1.2,-34.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.525499),float4(0.47,0.4,133384.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.346273),float4(0.5,0.3,133898.,0.),float4(2.22045e-16,-1.1,0.,4.),float4(1.,2.44249e-16,0.,-1.5),float4(0.,0.,1.,-2.),float4(0.,0.,0.,4.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.525901),float4(0.5,0.3,133894.,0.),float4(2.22045e-16,-1.1,0.,4.),float4(1.,2.44249e-16,0.,-1.5),float4(0.,0.,1.,-2.),float4(0.,0.,0.,5.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.372679),float4(0.05,0.4,134412.,0.),float4(1.1,0.,0.,9.),float4(0.,1.2,0.,0.),float4(0.,0.,1.2,-34.),float4(0.,0.,0.,6.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.433227),float4(0.21,0.3,134664.,0.),float4(2.22045e-16,-1.,0.,-9.),float4(1.,2.22045e-16,0.,2.),float4(0.,0.,1.,-2.),float4(0.,0.,0.,3.),float4(0.,0.,0.,1.5),float4(0.,0.,0.,0.553237)};
static const float4 CB[135]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.605563),float4(1.,1.,1.,0.65),float4(1.,1.,1.,0.691667),float4(1.,1.,1.,0.733333),float4(1.,1.,1.,0.775),float4(1.,1.,1.,0.666667),float4(1.,1.,1.,0.333333),float4(1.,1.,1.,0.),float4(1.91815,0.,1.,1.),float4(1.66445,0.013286,1.,1.),float4(1.4319,0.026572,1.,1.),float4(1.1965,0.0384942,1.,1.),float4(0.92902,0.047746,1.,1.),float4(0.60571,0.0569979,1.,1.),float4(0.237282,0.0447566,1.,1.),float4(-0.131359,0.0222188,1.,1.),float4(-0.5,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.474478),float4(1.,1.,1.,0.628035),float4(1.,1.,1.,0.763641),float4(1.,1.,1.,0.685614),float4(1.,1.,1.,0.514211),float4(1.,1.,1.,0.342807),float4(1.,1.,1.,0.171404),float4(1.,1.,1.,9.14152e-8),float4(1.4903,0.,1.,1.),float4(1.05573,0.0226471,1.,1.),float4(0.736043,0.0452941,1.,1.),float4(0.468082,0.0608496,1.,1.),float4(0.249113,0.0622219,1.,1.),float4(-0.0051852,0.0635943,1.,1.),float4(-0.308424,0.0480388,1.,1.),float4(-0.5358,0.0240194,1.,1.),float4(-0.792633,0.,1.,1.),float4(2.31503,0.,1.,1.),float4(2.24707,0.0204684,1.,1.),float4(2.03619,0.0409368,1.,1.),float4(1.87464,0.0493061,1.,1.),float4(1.75966,0.033831,1.,1.),float4(1.65304,0.0183559,1.,1.),float4(1.54297,0.00993741,1.,1.),float4(1.44414,0.00494414,1.,1.),float4(1.37626,-1.65163e-9,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.375),float4(1.,1.,1.,1.90086),float4(1.,1.,1.,2.04594),float4(1.,1.,1.,2.06574),float4(1.,1.,1.,1.83333),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.166666),float4(1.,1.,1.,0.),float4(2.23537,0.,1.,1.),float4(1.87264,0.,1.,1.),float4(1.47841,0.,1.,1.),float4(1.05653,0.,1.,1.),float4(0.648495,0.,1.,1.),float4(0.250786,0.,1.,1.),float4(-0.107035,0.,1.,1.),float4(-0.37606,0.,1.,1.),float4(-0.792633,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.961889),float4(1.,1.,1.,1.07735),float4(1.,1.,1.,1.06822),float4(1.,1.,1.,0.936315),float4(1.,1.,1.,0.625),float4(1.,1.,1.,0.3125),float4(1.,1.,1.,1.66667e-7),float4(1.4,1.,1.,1.),float4(1.02293,1.,1.,1.),float4(0.647146,1.,1.,1.),float4(0.287131,1.,1.,1.),float4(-0.0794451,1.,1.,1.),float4(-0.507585,1.,1.,1.),float4(-1.00776,1.,1.,1.),float4(-1.53234,1.,1.,1.),float4(-2.0579,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0104304),float4(1.,1.,1.,0.0211911),float4(1.,1.,1.,0.0380138),float4(1.,1.,1.,0.0572393),float4(1.,1.,1.,0.0740694),float4(1.,1.,1.,0.0733333),float4(1.,1.,1.,0.0366667),float4(1.,1.,1.,2.09524e-8),float4(1.91815,0.,1.,1.),float4(1.66445,0.0117339,1.,1.),float4(1.4319,0.0234678,1.,1.),float4(1.1965,0.0345452,1.,1.),float4(0.92902,0.0443097,1.,1.),float4(0.60571,0.0540742,1.,1.),float4(0.237282,0.0429968,1.,1.),float4(-0.131359,0.0214984,1.,1.),float4(-0.5,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0267879),float4(1.,1.,1.,0.0471087),float4(1.,1.,1.,0.0688056),float4(1.,1.,1.,0.0824199),float4(1.,1.,1.,0.0889873),float4(1.,1.,1.,0.0895432),float4(1.,1.,1.,0.0851232),float4(1.,1.,1.,0.),float4(2.49027,0.,1.,1.),float4(2.25332,0.,1.,1.),float4(2.00733,0.,1.,1.),float4(1.72352,0.,1.,1.),float4(1.3565,0.,1.,1.),float4(0.989485,0.,1.,1.),float4(0.604194,0.,1.,1.),float4(0.209556,0.,1.,1.),float4(-0.180872,0.,1.,1.),float4(1.21303,1.,1.,1.),float4(0.732683,1.,1.,1.),float4(0.252332,1.,1.,1.),float4(-0.228018,1.,1.,1.),float4(-0.683322,1.,1.,1.),float4(-1.07115,1.,1.,1.),float4(-1.38313,1.,1.,1.),float4(-1.6951,1.,1.,1.),float4(-2.00708,1.,1.,1.)};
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
// COUCHES Melee_Hypedragon_Swipes_Equip_02_MI|Melee_Hypedragon_Swipes_Equip_01_MI|Melee_Hypedragon_Swipes_MAT_B_Equip002|Melee_Hypedragon_Line_01_MI|Melee_Hypedragon_Swipes_MAT_B_Equip003|Melee_Hypedragon_Swipes_MAT_B_Equip004|Melee_Hypedragon_Swipes_MAT_B_Equip001
static const float4 KC[42]={float4(1.,2.5,1.5,0.99166),float4(0.095239,1.,0.,1.),float4(2.5,1.5,0.99166,0.095239),float4(1.,0.,0.07,0.),float4(0.018038,1.5,0.018712,0.015),float4(2.,1.,1.,0.),float4(1.,3.5,2.105,1.3902),float4(0.050794,1.,0.,1.),float4(3.5,2.105,1.3902,0.050794),float4(1.,0.,0.12,0.),float4(0.030922,1.5,0.018712,0.015),float4(3.,1.,1.,0.),float4(3.,3.5,3.,1.3673),float4(0.068698,1.,0.,1.),float4(3.5,3.,1.3673,0.068698),float4(1.,0.,0.1,0.00206),float4(0.011855,300.,2.1462,0.89999),float4(2.,1.,1.,0.),float4(5.,2.5,1.,-1.),float4(0.,0.,1.,2.5),float4(1.,-1.,0.,0.),float4(20.,0.,0.,300.),float4(2.1462,0.89999,2.,1.),float4(1.,0.,0.,0.),float4(6.,2.5,1.,0.94195),float4(0.035,1.,0.,1.),float4(2.5,1.,0.94195,0.035),float4(1.,0.,1.,0.),float4(0.033332,10.,0.33233,0.3),float4(2.,1.,1.,0.),float4(3.,2.5,2.,0.94716),float4(0.14429,1.,0.,1.),float4(2.5,2.,0.94716,0.14429),float4(1.,0.,0.1,0.00206),float4(0.011855,300.,2.1462,0.89999),float4(2.,1.,1.,0.),float4(6.,2.7,2.6,1.3643),float4(0.035,1.,0.,1.),float4(2.7,2.6,1.3643,0.035),float4(1.,0.,1.,0.),float4(0.033333,13.,0.43204,0.39),float4(2.,1.,1.,0.)};
static const int2 TP[7]={int2(0,0),int2(0,6),int2(0,12),int2(1,18),int2(0,24),int2(0,30),int2(0,36)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[7]={int4(7913,20,20,2),int4(1684,112,112,3),int4(7938,20,20,2),int4(3452,112,112,3),int4(7963,20,20,2),int4(7988,112,112,3),int4(8772,112,112,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,6)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[6];[loop]for(int g9=0;g9<6;g9++)K9[g9]=KC[min(ko+g9,41)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=((uv*float2(K9[0].y,K9[0].z)+float2(-K9[0].w,-K9[1].x)+float2(d.x,d.y))-float2(K9[1].y,K9[1].z));break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=(uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,K9[1].x)+float2(d.x,K9[1].y));break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(min(K9[1].w,s.x*dans(((uv*float2(K9[2].x,K9[2].y)+float2(-K9[2].z,-K9[2].w)+float2(d.x,d.y))-float2(K9[3].x,K9[3].y)))));R=float4(lerp(float3(K9[3].z,K9[3].w,K9[4].x),float3(K9[4].y,K9[4].z,K9[4].w),pow(max(a,1e-4),K9[5].x))*c.rgb*K9[5].y,saturate(a*c.a*K9[5].z));break;}
case 1:{float2 z=uv-.5;float a=saturate(min(K9[1].z,s.x*dans((uv*float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)+float2(d.x,K9[2].w)))));R=float4(lerp(float3(K9[3].x,K9[3].y,K9[3].z),float3(K9[3].w,K9[4].x,K9[4].y),pow(max(a,1e-4),K9[4].z))*c.rgb*K9[4].w,saturate(a*c.a*K9[5].x));break;}default:break;}
 static const float FO[7]={0.27,0.27,1.,0.75,1.,1.,1.};static const float EC[7]={1.,1.,1.,1.,1.,1.,1.};static const float QU[7]={1.,1.,0.,0.,0.,0.,0.};static const float FI[7]={0.,0.,.5,.55,.5,0.,0.};int cc=clamp(i.id,0,6);R.rgb*=EC[cc];if(QU[cc]>0.)R.a*=pow(saturate(k0.x),1.5);if(FI[cc]>0.)R.rgb=lerp(R.rgb,max(R.r,max(R.g,R.b))*lerp(R.rgb/max(max(R.r,max(R.g,R.b)),1e-4),1.,FI[cc]),saturate(R.a*1.6));R.a*=FO[cc]*timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
