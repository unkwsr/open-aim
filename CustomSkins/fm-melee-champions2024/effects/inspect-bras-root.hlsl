cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[56]={float4(4.22,0.55,131328.,0.),float4(0.939693,-2.46519e-32,-0.34202,4.44089e-15),float4(1.33909e-17,1.,-7.323e-18,20.),float4(0.34202,2.77556e-17,0.939693,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.105736),float4(4.22,0.5,132099.,0.),float4(0.939693,-2.46519e-32,-0.34202,4.44089e-15),float4(1.33909e-17,1.,-7.323e-18,20.),float4(0.34202,2.77556e-17,0.939693,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.898771),float4(0.75,0.7,132613.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.52669),float4(0.8,0.5,133127.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.733655),float4(4.62,0.5,133641.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.207563),float4(4.62,0.35,133891.,0.),float4(0.6,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.586669),float4(0.2,0.5,134412.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.775503),float4(0.2,0.5,134663.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.396398)};
static const float4 CB[135]={float4(1.,1.,1.,1.25),float4(1.,1.,1.,1.25),float4(1.,1.,1.,1.25),float4(1.,1.,1.,1.25),float4(1.,1.,1.,1.25),float4(1.,1.,1.,0.9375),float4(1.,1.,1.,0.625),float4(1.,1.,1.,0.3125),float4(1.,1.,1.,0.),float4(0.5,0.9,0.7,1.5),float4(0.5,0.510113,0.7,1.5),float4(0.5,0.151583,0.7,1.5),float4(0.5,-0.1695,0.7,1.5),float4(0.5,-0.447044,0.7,1.5),float4(0.5,-0.674958,0.7,1.5),float4(0.5,-0.847149,0.7,1.5),float4(0.5,-0.957527,0.7,1.5),float4(0.5,-1.,0.7,1.5),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(0.,0.65,1.,1.),float4(0.,0.425,1.,1.),float4(0.,0.2,1.,1.),float4(0.,-0.01875,1.,1.),float4(0.,-0.225,1.,1.),float4(0.,-0.43125,1.,1.),float4(0.,-0.625,1.,1.),float4(0.,-0.8125,1.,1.),float4(0.,-1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.966789),float4(1.,1.,1.,0.833333),float4(1.,1.,1.,0.694444),float4(1.,1.,1.,0.555556),float4(1.,1.,1.,0.416667),float4(1.,1.,1.,0.277778),float4(1.,1.,1.,0.138889),float4(1.,1.,1.,0.),float4(0.5,0.4,1.,1.5),float4(0.5,-0.125,1.,1.5),float4(0.5,-0.65,1.,1.5),float4(0.5,-1.175,1.,1.5),float4(0.5,-1.67097,1.,1.5),float4(0.5,-1.775,1.,1.5),float4(0.5,-1.85,1.,1.5),float4(0.5,-1.925,1.,1.5),float4(0.5,-2.,1.,1.5),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,1.),float4(20.,2.31304,0.7195,2e-7),float4(0.,0.7,1.,1.),float4(0.,0.4875,1.,1.),float4(0.,0.275,1.,1.),float4(0.,0.0625,1.,1.),float4(0.,-0.15,1.,1.),float4(0.,-0.3625,1.,1.),float4(0.,-0.575,1.,1.),float4(0.,-0.7875,1.,1.),float4(0.,-1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.5,0.9,0.8,1.2),float4(0.5,0.510113,0.8,1.2),float4(0.5,0.151583,0.8,1.2),float4(0.5,-0.1695,0.8,1.2),float4(0.5,-0.447044,0.8,1.2),float4(0.5,-0.674958,0.8,1.2),float4(0.5,-0.847149,0.8,1.2),float4(0.5,-0.957527,0.8,1.2),float4(0.5,-1.,0.8,1.2),float4(0.,1.,0.5,1.),float4(0.,0.8125,0.5,1.),float4(0.,0.625,0.5,1.),float4(0.,0.427083,0.5,1.),float4(0.,0.208333,0.5,1.),float4(0.,-0.0104167,0.5,1.),float4(0.,-0.25,0.5,1.),float4(0.,-0.5,0.5,1.),float4(0.,-0.75,0.5,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.85),float4(1.,1.,1.,0.6),float4(1.,1.,1.,0.35),float4(1.,1.,1.,0.1),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.4,1.,0.5,1.5),float4(0.4,0.875,0.5,1.5),float4(0.4,0.75,0.5,1.5),float4(0.4,0.625,0.5,1.5),float4(0.4,0.5,0.5,1.5),float4(0.4,0.375,0.5,1.5),float4(0.4,0.25,0.5,1.5),float4(0.4,0.125,0.5,1.5),float4(0.4,0.,0.5,1.5),float4(0.,0.9,1.,1.),float4(0.,0.6625,1.,1.),float4(0.,0.425,1.,1.),float4(0.,0.1875,1.,1.),float4(0.,-0.05,1.,1.),float4(0.,-0.2875,1.,1.),float4(0.,-0.525,1.,1.),float4(0.,-0.7625,1.,1.),float4(0.,-1.,1.,1.)};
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
static const float4 KC[10]={float4(1.,1.,1.,0.),float4(0.,1.,1.15,1.6),float4(2.6,1.1,0.,1.3),float4(1.,1.,0.,0.),float4(2.,1.,2.2,5.),float4(2.4,1.1,1.7,0.),float4(1.,1.,1.,0.),float4(0.,1.,1.15,1.6),float4(2.6,1.1,0.,1.3),float4(1.,1.,0.,0.)};
static const int2 TP[3]={int2(0,0),int2(1,4),int2(0,6)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(0,64,4,3),int4(16,96,96,2),int4(592,128,128,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,9)];
 [branch] switch(tp){case 0:{t.x=(int)(K9[0].x);k0=uv*float2(K9[0].y,K9[0].z)+float2(inf.y*.3,K9[0].w);t.y=(int)(K9[1].x);k1=float2(uv.x+d.y,.5);break;}
case 1:{t.x=(int)(K9[0].x);k0=float2(uv.x+d.y,uv.y*(abs(d.w)<.01?K9[0].y:d.w)+d.x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float n=s.x,g=s.y;float w=K9[1].y-uv.y;float t=saturate(w*w*K9[1].z+.35*n-.35*inf.x);float3 k=lerp(float3(.09,.01,.3),float3(K9[1].w,.10,.08),smoothstep(.15,.6,t));k=lerp(k,float3(K9[2].x,.75,.35),smoothstep(.7,K9[2].y,t));R=float4(k,saturate(g*step(K9[2].z,uv.x+d.y)*pow(max(1e-3,w),K9[2].w)*(.45+.7*n)*c.a)*(K9[3].x-smoothstep(.5,K9[3].y,inf.x))*.85);break;}
case 1:{float a=s.x*dans(float2(uv.x+d.y,.5));R=float4(lerp(float3(K9[0].z,.18,.06),float3(K9[0].w,K9[1].x,K9[1].y),a*a),saturate(a*K9[1].z*c.a));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
