cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[70]={float4(2.905,1.4,131328.,0.),float4(2.24265e-16,1.,-2.22045e-16,0.),float4(0.,2.22045e-16,1.,-1.35),float4(1.01,-2.22045e-16,0.,0.),float4(0.,0.,0.,0.405),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.887838),float4(2.905,1.4,131331.,0.),float4(2.24265e-16,1.,-2.22045e-16,0.),float4(0.,2.22045e-16,1.,-1.35),float4(1.01,-2.22045e-16,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.887838),float4(3.095,1.,394500.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,17.),float4(0.,0.,0.,-2.5),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.5),float4(0.,0.,0.,0.887838),float4(2.985,1.2,394500.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,13.),float4(0.,0.,0.,-2.6),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.5),float4(0.,0.,0.,0.887838),float4(2.825,1.4,394500.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,9.),float4(0.,0.,0.,-2.75),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.8),float4(0.,0.,0.,0.887838),float4(0.,2.4,133127.,0.),float4(2.24265e-16,1.,-2.22045e-16,0.),float4(0.,2.22045e-16,1.,-1.35),float4(1.01,-2.22045e-16,0.,0.),float4(0.,0.,0.,0.405),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.099027),float4(0.,2.4,133129.,0.),float4(2.24265e-16,1.,-2.22045e-16,0.),float4(0.,2.22045e-16,1.,-1.35),float4(1.01,-2.22045e-16,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.099027),float4(0.,2.1,722186.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,17.),float4(0.,0.,0.,-2.5),float4(0.,0.,0.,3.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.099027),float4(0.,2.15,722186.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,13.),float4(0.,0.,0.,-2.6),float4(0.,0.,0.,3.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.099027),float4(0.,2.2,722186.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,9.),float4(0.,0.,0.,-2.75),float4(0.,0.,0.,3.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.099027)};
static const float4 CB[108]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.520833),float4(1.,1.,1.,0.985274),float4(1.,1.,1.,1.00059),float4(1.,1.,1.,1.00113),float4(1.,1.,1.,1.00167),float4(1.,1.,1.,0.835),float4(1.,1.,1.,0.4175),float4(1.,1.,1.,0.),float4(0.0254484,0.577818,1.,0.997104),float4(0.261969,0.577818,1.,0.997104),float4(0.497776,0.577818,1.,0.997104),float4(0.497776,0.577818,1.,0.997104),float4(0.497776,0.577818,1.,0.997104),float4(0.497776,0.577818,1.,0.997104),float4(0.497776,0.524715,1.,0.997104),float4(0.497776,0.262357,1.,0.997104),float4(0.497776,2.7039e-8,1.,0.997104),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.15625),float4(1.,1.,1.,0.295582),float4(1.,1.,1.,0.300176),float4(1.,1.,1.,0.300339),float4(1.,1.,1.,0.300502),float4(1.,1.,1.,0.2505),float4(1.,1.,1.,0.12525),float4(1.,1.,1.,0.),float4(101.5,4.5,150.,0.),float4(101.5,4.5,150.,0.833333),float4(101.5,4.5,150.,1.),float4(101.5,4.5,150.,1.),float4(101.5,4.5,150.,0.983871),float4(101.5,4.5,150.,0.75),float4(101.5,4.5,150.,0.5),float4(101.5,4.5,150.,0.25),float4(101.5,4.5,150.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0334229,0.0334229,0.0334229,0.),float4(2.0022,2.0022,2.0022,0.),float4(1.59155,1.59155,1.59155,0.),float4(1.08851,1.08851,1.08851,0.),float4(0.996232,0.996232,0.996232,0.),float4(0.997409,0.997409,0.997409,0.),float4(0.998587,0.998587,0.998587,0.),float4(0.999764,0.999764,0.999764,0.),float4(5.96046e-7,5.96046e-7,5.96046e-7,0.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.00015),float4(1.,1.,1.,1.00059),float4(1.,1.,1.,1.00113),float4(1.,1.,1.,0.983758),float4(1.,1.,1.,0.835),float4(1.,1.,1.,0.4175),float4(1.,1.,1.,2.38571e-7),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.577818,1.,0.997104),float4(0.5,0.524715,1.,0.997104),float4(0.5,0.262357,1.,0.997104),float4(0.5,2.7039e-8,1.,0.997104),float4(1.,1.,1.,0.3),float4(1.,1.,1.,0.3),float4(1.,1.,1.,0.300045),float4(1.,1.,1.,0.300176),float4(1.,1.,1.,0.300339),float4(1.,1.,1.,0.295127),float4(1.,1.,1.,0.2505),float4(1.,1.,1.,0.12525),float4(1.,1.,1.,7.15714e-8),float4(135.333,5.99999,200.,1.),float4(135.333,5.99999,200.,1.),float4(135.333,5.99999,200.,1.),float4(135.333,5.99999,200.,1.),float4(135.333,5.99999,200.,0.966667),float4(135.333,5.99999,200.,0.75),float4(135.333,5.99999,200.,0.5),float4(135.333,5.99999,200.,0.25),float4(135.333,5.99999,200.,1.33333e-7),float4(0.999979,0.999979,0.999979,0.),float4(0.998739,0.998739,0.998739,0.),float4(0.997499,0.997499,0.997499,0.),float4(0.996259,0.996259,0.996259,0.),float4(0.996232,0.996232,0.996232,0.),float4(0.997409,0.997409,0.997409,0.),float4(0.998587,0.998587,0.998587,0.),float4(0.999764,0.999764,0.999764,0.),float4(5.96046e-7,5.96046e-7,5.96046e-7,0.)};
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
// COUCHES Melee_Hypedragon_FireGlowing_FakeLight_02_MI|Melee_Hypedragon_FakeLight_02_MI|Melee_Hypedragon_Glow_MAT|Melee_Hypedragon_Glow_MAT
static const float4 KC[18]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.456,0.023999,0.6,1.6708),float4(0.0125,2.5,2.,1.),float4(1.,0.,0.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,2.6),float4(0.180443,0.008,0.266667,1.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,2.6),float4(0.0902233,0.004,0.133333,1.)};
static const int2 TP[4]={int2(0,0),int2(1,4),int2(0,10),int2(0,14)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(9556,80,80,2),int4(7513,80,80,2),int4(7113,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[6];[loop]for(int g9=0;g9<6;g9++)K9[g9]=KC[min(ko+g9,17)];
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
 static const float FO[4]={1.,1.,1.,1.};static const float EC[4]={1.,1.,1.,1.};static const float QU[4]={0.,0.,0.,0.};static const float FI[4]={0.,0.,.85,.85};int cc=clamp(i.id,0,3);R.rgb*=EC[cc];if(QU[cc]>0.)R.a*=pow(saturate(k0.x),1.5);if(FI[cc]>0.)R.rgb=lerp(R.rgb,max(R.r,max(R.g,R.b))*lerp(R.rgb/max(max(R.r,max(R.g,R.b)),1e-4),1.,FI[cc]),saturate(R.a*1.6));R.a*=FO[cc]*timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
