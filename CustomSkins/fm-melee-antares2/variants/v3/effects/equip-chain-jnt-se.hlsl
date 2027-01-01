cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[203]={float4(0.2,0.422358,131328.,1.),float4(0.,0.,0.,-1.3829),float4(0.,0.,0.,7.88506),float4(0.,0.,0.,1.5463),float4(-0.756182,17.0088,0.845528,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.682007,0.0566082,0.227531),float4(0.2,0.488262,131328.,1.),float4(0.,0.,0.,2.51642),float4(0.,0.,0.,9.66854),float4(0.,0.,0.,-0.240591),float4(1.21353,15.9958,-0.116023,0.89991),float4(0.,0.,0.,3.),float4(0.,0.209927,-0.076166,0.54737),float4(0.325,0.470017,131328.,1.),float4(0.,0.,0.,1.79002),float4(0.,0.,0.,10.7834),float4(0.,0.,0.,2.089),float4(1.30885,17.246,1.52746,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.670179,-0.0725778,0.165775),float4(0.45,0.270239,131328.,1.),float4(0.,0.,0.,-1.01765),float4(0.,0.,0.,12.3963),float4(0.,0.,0.,1.14577),float4(-1.19694,27.5616,1.34763,0.89991),float4(0.,0.,0.,3.),float4(0.,0.563385,-0.0581365,0.539827),float4(0.575,0.307215,131328.,1.),float4(0.,0.,0.,0.203082),float4(0.,0.,0.,10.7623),float4(0.,0.,0.,0.378977),float4(0.271878,23.8521,0.50736,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.93265,-0.0744073,0.332927),float4(0.7,0.461177,131328.,1.),float4(0.,0.,0.,-1.88918),float4(0.,0.,0.,8.66968),float4(0.,0.,0.,1.14529),float4(-1.17795,16.1046,0.714122,0.89991),float4(0.,0.,0.,3.),float4(0.,0.532945,0.0805012,0.185857),float4(0.825,0.408913,131328.,1.),float4(0.,0.,0.,-0.904235),float4(0.,0.,0.,9.12459),float4(0.,0.,0.,1.47567),float4(-0.465529,18.1761,0.759721,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.358089,-0.0898169,0.930189),float4(0.95,0.368314,131328.,1.),float4(0.,0.,0.,2.58722),float4(0.,0.,0.,10.8412),float4(0.,0.,0.,0.560772),float4(3.08444,21.1461,0.668542,0.89991),float4(0.,0.,0.,3.),float4(0.,0.886192,-0.0130991,0.137211),float4(1.075,0.450239,131328.,1.),float4(0.,0.,0.,-2.87418),float4(0.,0.,0.,9.37951),float4(0.,0.,0.,-0.56308),float4(-1.78929,16.8803,-0.350538,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.0365399,0.0905746,0.689515),float4(0.5,0.0728052,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.967044),float4(0.55,0.0769222,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.200712),float4(0.6,0.0616058,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0391158),float4(0.65,0.0912269,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.525594),float4(0.7,0.0773501,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.742793),float4(0.75,0.0821451,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.386462),float4(0.8,0.0650123,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.699597),float4(0.85,0.0550536,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.407557),float4(0.9,0.08288,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.544786),float4(0.95,0.0655925,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.313763),float4(1.,0.0617763,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.366801),float4(1.05,0.0639235,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.151318),float4(1.1,0.0721603,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.209222),float4(1.15,0.0847521,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.571009),float4(1.2,0.099842,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.635223),float4(1.25,0.0770917,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.173884),float4(1.3,0.0988756,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.354523),float4(1.35,0.0744327,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.919446),float4(1.4,0.0521516,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.91284),float4(1.45,0.0865011,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.596364)};
static const float4 CB[45]={float4(0.3,0.3,0.3,0.),float4(0.3,0.3,0.3,0.199095),float4(0.3,0.3,0.3,0.191401),float4(0.3,0.3,0.3,0.176159),float4(0.3,0.3,0.3,0.153748),float4(0.3,0.3,0.3,0.124547),float4(0.3,0.3,0.3,0.0889362),float4(0.3,0.3,0.3,0.047294),float4(0.3,0.3,0.3,2.52256e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.598006,0.,0.,0.),float4(0.76122,0.,0.,0.),float4(0.924434,0.,0.,0.),float4(0.96566,0.,0.,0.),float4(1.00689,0.,0.,0.),float4(1.00344,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.2),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES M_Antares_Melee_Smoke_v3|MI_Antares2_Glow_MI_v3
static const float4 KC[9]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.)};
static const int2 TP[2]={int2(0,0),int2(1,5)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(4720,80,80,2),int4(5120,80,80,2)};
static const float4 PA[16]={float4(0.074214,0.074214,0.074214,0.),float4(0.068478,0.068478,0.068478,0.),float4(0.057805,0.057805,0.057805,0.),float4(0.048172,0.048172,0.048172,0.),float4(0.043735,0.043735,0.043735,0.),float4(0.036889,0.036889,0.036889,0.),float4(0.029557,0.029557,0.029557,0.),float4(0.026241,0.026241,0.026241,0.),float4(0.020289,0.020289,0.020289,0.),float4(0.015209,0.015209,0.015209,0.),float4(0.01096,0.01096,0.01096,0.),float4(0.0091341,0.0091341,0.0091341,0.),float4(0.0060488,0.0060488,0.0060488,0.),float4(0.0036765,0.0036765,0.0036765,0.),float4(0.0027317,0.0027317,0.0027317,0.),float4(0.00091058,0.00091058,0.00091058,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,1)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[5];[loop]for(int g9=0;g9<5;g9++)K9[g9]=KC[min(ko+g9,8)];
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
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(P0(pow(a,K9[3].x))*float3(K9[3].y,K9[3].z,K9[3].w)*lu,saturate(a*c.a*K9[4].x));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.75,0.85,0.95),pow(float3(0.75,0.85,0.95),.38),w)*min(max(q,0.6),1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
