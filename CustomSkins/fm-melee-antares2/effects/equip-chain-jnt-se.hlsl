cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[203]={float4(0.2,0.447223,131328.,1.),float4(0.,0.,0.,1.5685),float4(0.,0.,0.,8.34872),float4(0.,0.,0.,-1.92664),float4(1.38626,15.9008,-1.70279,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.680531,0.0358467,0.579349),float4(0.2,0.256882,131328.,1.),float4(0.,0.,0.,-0.00630562),float4(0.,0.,0.,12.2817),float4(0.,0.,0.,-0.556749),float4(-0.0094354,28.909,-0.83309,0.89991),float4(0.,0.,0.,3.),float4(0.,0.904672,-0.0925762,0.351486),float4(0.325,0.32736,131328.,1.),float4(0.,0.,0.,-2.75274),float4(0.,0.,0.,9.51389),float4(0.,0.,0.,-0.383405),float4(-3.39478,21.2858,-0.472828,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.273078,0.0827132,0.0100223),float4(0.45,0.486399,131328.,1.),float4(0.,0.,0.,0.543282),float4(0.,0.,0.,7.44046),float4(0.,0.,0.,-0.168227),float4(0.245507,15.0505,-0.0760211,0.89991),float4(0.,0.,0.,3.),float4(0.,0.81933,-0.022808,0.255261),float4(0.575,0.442193,131328.,1.),float4(0.,0.,0.,-2.4506),float4(0.,0.,0.,10.9011),float4(0.,0.,0.,-0.112416),float4(-2.18599,18.3221,-0.100277,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.740588,0.00622747,0.0728684),float4(0.7,0.309017,131328.,1.),float4(0.,0.,0.,-1.58428),float4(0.,0.,0.,10.6075),float4(0.,0.,0.,-2.4674),float4(-1.77095,23.4234,-2.75813,0.89991),float4(0.,0.,0.,3.),float4(0.,0.814465,-0.0495693,0.0335333),float4(0.825,0.413042,131328.,1.),float4(0.,0.,0.,-0.842799),float4(0.,0.,0.,7.41511),float4(0.,0.,0.,-0.366742),float4(-0.838667,15.9108,-0.364944,0.89991),float4(0.,0.,0.,3.),float4(0.,-0.325508,-0.0417305,0.949273),float4(0.95,0.314491,131328.,1.),float4(0.,0.,0.,0.632382),float4(0.,0.,0.,9.12285),float4(0.,0.,0.,-2.23249),float4(0.605296,21.6429,-2.13687,0.89991),float4(0.,0.,0.,3.),float4(0.,0.572739,-0.0364964,0.703399),float4(1.075,0.43166,131328.,1.),float4(0.,0.,0.,0.223708),float4(0.,0.,0.,11.0247),float4(0.,0.,0.,2.05079),float4(0.210381,18.8206,1.92862,0.89991),float4(0.,0.,0.,3.),float4(0.,0.416148,-0.0360497,0.130729),float4(0.5,0.0604724,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.802934),float4(0.55,0.0793845,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.788035),float4(0.6,0.0975013,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.369026),float4(0.65,0.0538836,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.526832),float4(0.7,0.0627828,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.232799),float4(0.75,0.0656671,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.873072),float4(0.8,0.0960474,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.767698),float4(0.85,0.0717287,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.175084),float4(0.9,0.0775914,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.422426),float4(0.95,0.0954279,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0527438),float4(1.,0.0731916,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.129143),float4(1.05,0.069898,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0869243),float4(1.1,0.0971872,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.774174),float4(1.15,0.0672461,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.571451),float4(1.2,0.0857774,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.731208),float4(1.25,0.0945315,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.327554),float4(1.3,0.0802465,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.457003),float4(1.35,0.0621706,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.58082),float4(1.4,0.0653871,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.149591),float4(1.45,0.0976472,262403.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,15.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.900649)};
static const float4 CB[45]={float4(0.3,0.3,0.3,0.),float4(0.3,0.3,0.3,0.199095),float4(0.3,0.3,0.3,0.191401),float4(0.3,0.3,0.3,0.176159),float4(0.3,0.3,0.3,0.153748),float4(0.3,0.3,0.3,0.124547),float4(0.3,0.3,0.3,0.0889362),float4(0.3,0.3,0.3,0.047294),float4(0.3,0.3,0.3,2.52256e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.598006,0.,0.,0.),float4(0.76122,0.,0.,0.),float4(0.924434,0.,0.,0.),float4(0.96566,0.,0.,0.),float4(1.00689,0.,0.,0.),float4(1.00344,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.,0.,0.,0.),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(0.311458,0.983966,1.,0.2),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES M_Antares2_Melee_Smoke|0_Antares2_Glow_MI
static const float4 KC[9]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.31146,0.98397,1.,1.)};
static const int2 TP[2]={int2(0,0),int2(1,5)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(4720,80,80,2),int4(5120,80,80,2)};
static const float4 PA[16]={float4(0.0021247,0.31855,0.26636,0.),float4(0.0033465,0.32778,0.27468,0.),float4(0.0065121,0.3467,0.29614,0.),float4(0.01033,0.36625,0.31855,0.),float4(0.012983,0.37626,0.32778,0.),float4(0.019382,0.39676,0.35153,0.),float4(0.026241,0.41789,0.37124,0.),float4(0.030713,0.42869,0.38643,0.),float4(0.040915,0.45079,0.40724,0.),float4(0.051269,0.47353,0.43415,0.),float4(0.064803,0.49102,0.46208,0.),float4(0.072272,0.50289,0.47353,0.),float4(0.0865,0.52712,0.50289,0.),float4(0.10462,0.55201,0.53328,0.),float4(0.11444,0.56471,0.54572,0.),float4(0.13287,0.59062,0.57758,0.)};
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
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.03,0.85,0.72),pow(float3(0.03,0.85,0.72),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
