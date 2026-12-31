cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[203]={float4(0.2,0.324449,131328.,1.),float4(0.,0.,0.,0.262446),float4(0.,0.,0.,8.89872),float4(0.,0.,0.,1.56461),float4(0.155075,21.3675,0.924505,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.810053,0.0246982,0.548938),float4(0.2,0.33851,131328.,1.),float4(0.,0.,0.,1.51879),float4(0.,0.,0.,10.2978),float4(0.,0.,0.,-1.33617),float4(0.814032,21.5476,-0.716153,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.800239,-0.0767242,0.696932),float4(0.325,0.339239,131328.,1.),float4(0.,0.,0.,-0.173947),float4(0.,0.,0.,12.2791),float4(0.,0.,0.,-0.119327),float4(-0.108699,22.7802,-0.0745669,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.0665405,0.018178,0.330948),float4(0.45,0.25372,131328.,1.),float4(0.,0.,0.,-0.30247),float4(0.,0.,0.,9.88688),float4(0.,0.,0.,-0.635821),float4(-0.236755,25.5892,-0.497681,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.70018,0.0607843,0.043775),float4(0.575,0.41581,131328.,1.),float4(0.,0.,0.,1.07483),float4(0.,0.,0.,9.99886),float4(0.,0.,0.,-0.957632),float4(0.61707,18.387,-0.549784,0.89991),float4(0.,0.,0.,3.),float4(0.,0.226578,0.0448685,0.65358),float4(0.7,0.393044,131328.,1.),float4(0.,0.,0.,2.48332),float4(0.,0.,0.,10.5476),float4(0.,0.,0.,0.156937),float4(2.20231,19.6823,0.139178,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.814041,0.0833439,0.457204),float4(0.825,0.479059,131328.,1.),float4(0.,0.,0.,-1.04376),float4(0.,0.,0.,10.1276),float4(0.,0.,0.,-1.54948),float4(-0.755213,16.5056,-1.12113,0.89991),float4(0.,0.,0.,3.),float4(0.,0.0345721,0.0546176,0.632205),float4(0.95,0.496531,131328.,1.),float4(0.,0.,0.,-0.751703),float4(0.,0.,0.,9.08257),float4(0.,0.,0.,-2.32021),float4(-0.558208,15.2487,-1.72297,0.89991),float4(0.,0.,0.,3.),float4(0.,0.89154,0.047091,0.308786),float4(1.075,0.402433,131328.,1.),float4(0.,0.,0.,-0.588111),float4(0.,0.,0.,11.7285),float4(0.,0.,0.,1.55638),float4(-0.276829,19.6697,0.732603,0.89991),float4(0.,0.,0.,3.),float4(0.,0.866637,-0.0553931,0.962595),float4(0.5,0.0935017,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.522647),float4(0.55,0.0982996,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.346117),float4(0.6,0.0635523,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0755103),float4(0.65,0.089627,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.394137),float4(0.7,0.0722684,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0935603),float4(0.75,0.0871587,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.36369),float4(0.8,0.0752579,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.216676),float4(0.85,0.0889085,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0602115),float4(0.9,0.051678,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.685872),float4(0.95,0.0592824,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.188126),float4(1.,0.0676231,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.579627),float4(1.05,0.0809945,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.118423),float4(1.1,0.0884963,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.612709),float4(1.15,0.0777679,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.218734),float4(1.2,0.0533603,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.497508),float4(1.25,0.0861199,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.745912),float4(1.3,0.0510685,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.86786),float4(1.35,0.0780209,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.30111),float4(1.4,0.0682985,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.765377),float4(1.45,0.0554051,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.847356)};
static const float4 CB[45]={float4(0.3,0.3,0.3,0.),float4(0.3,0.3,0.3,0.199095),float4(0.3,0.3,0.3,0.191401),float4(0.3,0.3,0.3,0.176159),float4(0.3,0.3,0.3,0.153748),float4(0.3,0.3,0.3,0.124547),float4(0.3,0.3,0.3,0.0889362),float4(0.3,0.3,0.3,0.047294),float4(0.3,0.3,0.3,2.52256e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.598006,0.,0.,0.),float4(0.76122,0.,0.,0.),float4(0.924434,0.,0.,0.),float4(0.96566,0.,0.,0.),float4(1.00689,0.,0.,0.),float4(1.00344,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(0.390092,0.548196,1.,0.2),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES M_Antares_Melee_Smoke_v1|MI_Antares2_Glow_MI
static const float4 KC[9]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.60797,0.30645,1.0991,1.)};
static const int2 TP[2]={int2(0,0),int2(1,5)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(4720,80,80,2),int4(5120,80,80,2)};
static const float4 PA[16]={float4(0.082283,0.078187,0.30499,0.),float4(0.084376,0.08022,0.30947,0.),float4(0.088656,0.08022,0.31855,0.),float4(0.093059,0.082283,0.32314,0.),float4(0.095307,0.084376,0.32778,0.),float4(0.099899,0.0865,0.33716,0.),float4(0.10462,0.088656,0.3467,0.),float4(0.10702,0.088656,0.35153,0.),float4(0.11193,0.090842,0.36131,0.),float4(0.11697,0.093059,0.37124,0.),float4(0.12214,0.095307,0.37626,0.),float4(0.12477,0.097587,0.38133,0.),float4(0.13014,0.099899,0.39157,0.),float4(0.13563,0.10224,0.40198,0.),float4(0.14996,0.10702,0.41789,0.),float4(0.18447,0.12214,0.45641,0.)};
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
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.35,0.12,1),pow(float3(0.35,0.12,1),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
