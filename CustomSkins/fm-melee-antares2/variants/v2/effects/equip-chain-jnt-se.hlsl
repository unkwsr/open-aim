cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[203]={float4(0.2,0.28984,131328.,1.),float4(0.,0.,0.,-0.981377),float4(0.,0.,0.,9.95291),float4(0.,0.,0.,-2.43156),float4(-0.816036,23.661,-2.0219,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.703443,0.00286832,0.0335399),float4(0.2,0.395891,131328.,1.),float4(0.,0.,0.,0.549637),float4(0.,0.,0.,11.0039),float4(0.,0.,0.,-1.16503),float4(0.316665,19.6707,-0.671213,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.904183,0.0893793,0.522544),float4(0.325,0.27892,131328.,1.),float4(0.,0.,0.,0.291623),float4(0.,0.,0.,11.1179),float4(0.,0.,0.,-2.09848),float4(0.354965,25.6334,-2.55428,0.89991),float4(0.,0.,0.,3.),float4(0.,0.462874,-0.0918654,0.0882007),float4(0.45,0.405172,131328.,1.),float4(0.,0.,0.,0.564663),float4(0.,0.,0.,12.1398),float4(0.,0.,0.,-0.0962815),float4(0.535057,20.7862,-0.0912334,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.384863,-0.0370821,0.202632),float4(0.575,0.44792,131328.,1.),float4(0.,0.,0.,1.4001),float4(0.,0.,0.,10.217),float4(0.,0.,0.,1.77054),float4(0.603081,17.432,0.762648,0.89991),float4(0.,0.,0.,3.),float4(0.,0.732582,-0.0834598,0.0302993),float4(0.7,0.283497,131328.,1.),float4(0.,0.,0.,-0.308641),float4(0.,0.,0.,12.0594),float4(0.,0.,0.,-2.14671),float4(-0.281196,25.9064,-1.95582,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.379341,-0.0405455,0.384566),float4(0.825,0.456225,131328.,1.),float4(0.,0.,0.,-1.07932),float4(0.,0.,0.,8.61133),float4(0.,0.,0.,-0.352308),float4(-0.589475,16.3248,-0.192415,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.356997,0.0463054,0.430367),float4(0.95,0.448514,131328.,1.),float4(0.,0.,0.,-1.04539),float4(0.,0.,0.,9.39198),float4(0.,0.,0.,2.6551),float4(-0.762973,16.8762,1.93782,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.169551,-0.0836435,0.296191),float4(1.075,0.283197,131328.,1.),float4(0.,0.,0.,1.21179),float4(0.,0.,0.,9.79664),float4(0.,0.,0.,0.100674),float4(1.43273,23.8054,0.11903,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.565835,-0.0165358,0.681448),float4(0.5,0.0624569,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.689243),float4(0.55,0.0662335,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.128009),float4(0.6,0.0856325,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0209186),float4(0.65,0.0670268,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.591322),float4(0.7,0.0798909,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0674086),float4(0.75,0.0796383,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.897848),float4(0.8,0.0598896,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.941058),float4(0.85,0.0881261,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.58123),float4(0.9,0.098481,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.974243),float4(0.95,0.0687475,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.876582),float4(1.,0.058853,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.760387),float4(1.05,0.0803879,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.167765),float4(1.1,0.0889923,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.507478),float4(1.15,0.0632442,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.747147),float4(1.2,0.0980829,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.704081),float4(1.25,0.0725777,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.88787),float4(1.3,0.0977792,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0978553),float4(1.35,0.0726386,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.228614),float4(1.4,0.0940781,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.986571),float4(1.45,0.0770491,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.470868)};
static const float4 CB[45]={float4(0.3,0.3,0.3,0.),float4(0.3,0.3,0.3,0.199095),float4(0.3,0.3,0.3,0.191401),float4(0.3,0.3,0.3,0.176159),float4(0.3,0.3,0.3,0.153748),float4(0.3,0.3,0.3,0.124547),float4(0.3,0.3,0.3,0.0889362),float4(0.3,0.3,0.3,0.047294),float4(0.3,0.3,0.3,2.52256e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.598006,0.,0.,0.),float4(0.76122,0.,0.,0.),float4(0.924434,0.,0.,0.),float4(0.96566,0.,0.,0.),float4(1.00689,0.,0.,0.),float4(1.00344,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,0.152625,0.132291,0.2),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES M_Antares_Melee_Smoke_v2|MI_Antares2_Glow_MI_V2
static const float4 KC[9]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.8612,0.14496,0.13777,1.)};
static const int2 TP[2]={int2(0,0),int2(1,5)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(4720,80,80,2),int4(5120,80,80,2)};
static const float4 PA[16]={float4(0.10462,0.00060705,0.00060705,0.),float4(0.11697,0.00060705,0.00060705,0.),float4(0.14126,0.00060705,0.00060705,0.),float4(0.16513,0.00060705,0.00060705,0.),float4(0.17789,0.00060705,0.00060705,0.),float4(0.20864,0.00030353,0.00030353,0.),float4(0.24228,0.00030353,0.00030353,0.),float4(0.25818,0.00030353,0.00030353,0.),float4(0.29614,0.00030353,0.00030353,0.),float4(0.33716,0.00030353,0.00030353,0.),float4(0.37626,0.00030353,0.00030353,0.),float4(0.40198,0.00030353,0.00030353,0.),float4(0.4452,0.00030353,0.00030353,0.),float4(0.49693,0.00030353,0.00030353,0.),float4(0.521,0.00030353,0.00030353,0.),float4(0.57758,0.00030353,0.00030353,0.)};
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
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(1,0.02,0.04),pow(float3(1,0.02,0.04),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
