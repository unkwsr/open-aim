cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[35]={float4(0.52,0.22,131328.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.605308),float4(0.017,0.35,131840.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.226203),float4(1.1,0.55,132356.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,-1.5),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.847097),float4(0.84,0.44,132608.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,-2.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.812273),float4(1.3,1.,132868.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,-1.5),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.433167)};
static const float4 CB[72]={float4(0.67723,2.1626,5.,0.249577),float4(0.67723,2.1626,5.,0.249577),float4(0.67723,2.1626,5.,0.249577),float4(0.67723,2.1626,5.,0.249577),float4(0.67723,2.1626,5.,0.235763),float4(0.67723,2.1626,5.,0.21447),float4(0.67723,2.1626,5.,0.178266),float4(0.67723,2.1626,5.,0.149659),float4(0.67723,2.1626,5.,0.127582),float4(1.,0.5,1.,1.27306),float4(1.,0.216331,1.,1.27306),float4(1.,-0.123859,1.,1.27306),float4(1.,-0.547202,1.,1.27306),float4(1.,-1.04786,1.,1.27306),float4(1.,-1.5915,1.,1.27306),float4(1.,-2.12979,1.,1.27306),float4(1.,-2.61442,1.,1.27306),float4(1.,-2.99418,1.,1.27306),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,0.5,1.,1.27306),float4(1.,0.1708,1.,1.27306),float4(1.,-0.287181,1.,1.27306),float4(1.,-0.776889,1.,1.27306),float4(1.,-1.27818,1.,1.27306),float4(1.,-1.77091,1.,1.27306),float4(1.,-2.23494,1.,1.27306),float4(1.,-2.65012,1.,1.27306),float4(1.,-2.99472,1.,1.27306),float4(0.67723,2.1626,5.,0.175277),float4(0.67723,2.1626,5.,0.193498),float4(0.67723,2.1626,5.,0.224233),float4(0.67723,2.1626,5.,0.243209),float4(0.67723,2.1626,5.,0.238771),float4(0.67723,2.1626,5.,0.213635),float4(0.67723,2.1626,5.,0.178824),float4(0.67723,2.1626,5.,0.145673),float4(0.67723,2.1626,5.,0.12737),float4(1.,1.00023,1.,1.27306),float4(1.,0.653246,1.,1.27306),float4(1.,0.185625,1.,1.27306),float4(1.,-0.364121,1.,1.27306),float4(1.,-0.957487,1.,1.27306),float4(1.,-1.55596,1.,1.27306),float4(1.,-2.12105,1.,1.27306),float4(1.,-2.61423,1.,1.27306),float4(1.,-2.99417,1.,1.27306),float4(1.,0.5,1.,1.27306),float4(1.,0.177219,1.,1.27306),float4(1.,-0.233534,1.,1.27306),float4(1.,-0.704598,1.,1.27306),float4(1.,-1.20832,1.,1.27306),float4(1.,-1.71703,1.,1.27306),float4(1.,-2.20308,1.,1.27306),float4(1.,-2.63881,1.,1.27306),float4(1.,-2.99455,1.,1.27306),float4(1.,0.639808,1.,1.27306),float4(1.,0.194241,1.,1.27306),float4(1.,-0.653511,1.,1.27306),float4(1.,-1.79612,1.,1.27306),float4(1.,-3.06953,1.,1.27306),float4(1.,-4.35371,1.,1.27306),float4(1.,-5.50975,1.,1.27306),float4(1.,-6.40052,1.,1.27306),float4(1.,-6.91061,1.,1.27306)};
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
// COUCHES MI_Karambit_Inspect01|MI_Karambit_Inspect04|MI_Karambit_Inspect06
static const float4 KC[21]={float4(0.,2.,0.009523,0.5),float4(0.,0.,0.05,0.),float4(0.9,0.,0.3,0.),float4(0.1,1.,1.,1.),float4(0.8,1.3,0.8,1.6),float4(1.,1.,0.16,0.42),float4(1.,0.6,1.15,1.7),float4(0.,0.78587,1.0073,0.5),float4(0.,0.,0.9,0.),float4(0.05,0.,0.5,0.),float4(0.1,1.,1.,1.),float4(0.8,1.3,0.8,1.6),float4(1.,1.,0.16,0.42),float4(1.,0.6,1.15,1.7),float4(0.,3.9293,1.007,0.5),float4(0.,0.,0.9,0.),float4(0.05,0.,0.2,0.),float4(0.15,1.,1.,1.),float4(0.8,1.3,0.8,1.6),float4(1.,1.,0.16,0.42),float4(1.,0.6,1.15,1.7)};
static const int2 TP[3]={int2(0,0),int2(1,7),int2(1,14)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[1]={int4(1344,64,64,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[7];[loop]for(int g9=0;g9<7;g9++)K9[g9]=KC[min(ko+g9,20)];
 [branch] switch(tp){case 0:{t.x=(int)(K9[0].x);k0=float2(uv.y*K9[0].y+-K9[0].z+d.y,uv.x*K9[0].w+K9[1].x);break;}
case 1:{t.x=(int)(K9[0].x);k0=float2(uv.y*-K9[0].y+K9[0].z+d.y,uv.x*K9[0].w+K9[1].x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float a=s.x*bord(float4(K9[1].y,K9[1].z,K9[1].w,K9[2].x),float4(K9[2].y,K9[2].z,K9[2].w,K9[3].x),uv);float4 wr=float4(c.rgb*float3(K9[3].y,K9[3].z,K9[3].w)*K9[4].x*(.35+K9[4].y*a),saturate(lerp(.30,1.,smoothstep(.55,.88,s.x))*a*c.a*K9[4].z*K9[4].w));{float gm=max(wr.r,max(wr.g,wr.b));wr.rgb*=min(K9[5].x,K9[5].y/max(gm,1e-4));}wr.rgb=lerp(wr.rgb,float3(K9[5].z,K9[5].w,K9[6].x),K9[6].y);wr.a=pow(max(1e-4,saturate(wr.a)),K9[6].z);wr.a=saturate(wr.a*K9[6].w);R=wr;break;}
case 1:{float a=s.x*bord(float4(K9[1].y,K9[1].z,K9[1].w,K9[2].x),float4(K9[2].y,K9[2].z,K9[2].w,K9[3].x),uv);float4 wr=float4(c.rgb*float3(K9[3].y,K9[3].z,K9[3].w)*K9[4].x*(.35+K9[4].y*a),saturate(lerp(.30,1.,smoothstep(.55,.88,s.x))*a*c.a*K9[4].z*K9[4].w));{float gm=max(wr.r,max(wr.g,wr.b));wr.rgb*=min(K9[5].x,K9[5].y/max(gm,1e-4));}wr.rgb=lerp(wr.rgb,float3(K9[5].z,K9[5].w,K9[6].x),K9[6].y);wr.a=pow(max(1e-4,saturate(wr.a)),K9[6].z);wr.a=saturate(wr.a*K9[6].w);R=wr;break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
