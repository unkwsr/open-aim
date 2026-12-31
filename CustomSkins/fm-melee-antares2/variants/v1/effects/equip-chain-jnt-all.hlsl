cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[63]={float4(0.45,0.295763,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.553387,0.,0.94616),float4(0.45,0.281742,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.59767,0.,0.417641),float4(0.616667,0.155413,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.19274,0.,0.401694),float4(0.783333,0.161125,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.174199,0.,0.0389233),float4(0.95,0.212081,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.209735,0.,0.174904),float4(1.11667,0.285485,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.978606,0.,0.921618),float4(1.28333,0.207309,131328.,1.),float4(0.,0.,0.,0.),float4(1.,0.,0.,31.5378),float4(0.,0.,0.,0.000001),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,5.),float4(0.,0.653284,0.,0.452098),float4(0.84,1.2,132099.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.417001),float4(0.83,1.3,132101.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.417001)};
static const float4 CB[54]={float4(0.,0.,0.,0.),float4(3.67119,3.46206,19.6233,0.625),float4(1.05416,0.994106,5.63468,0.934547),float4(1.72423,1.62601,9.21633,0.78125),float4(3.1148,2.93736,16.6492,0.625),float4(2.39065,2.25446,12.7785,0.46875),float4(1.86871,1.76226,9.98862,0.3125),float4(2.61897,2.46977,13.9989,0.15625),float4(0.,0.,0.,8.33333e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(24.0163,12.5195,80.,0.4),float4(22.3237,11.6371,74.3617,0.4),float4(15.0692,7.85545,50.1966,0.337115),float4(9.68939,5.051,32.2761,0.258509),float4(5.8986,3.07489,19.6487,0.185272),float4(3.42878,1.7874,11.4215,0.116734),float4(2.01136,1.04851,6.7,0.0586528),float4(1.35934,0.708614,4.52807,0.0293264),float4(1.20081,0.625975,4.,4.32076e-8),float4(0.5,1.,1.,1.),float4(0.979466,1.,1.,1.),float4(0.979439,1.,1.,1.),float4(0.975056,1.,1.,1.),float4(0.884241,1.,1.,1.),float4(0.714455,1.,1.,1.),float4(0.522549,1.,1.,1.),float4(0.365455,1.,1.,1.),float4(0.3,1.,1.,1.),float4(18.0122,9.38962,60.,0.5),float4(16.7427,8.72786,55.7713,0.5),float4(11.3019,5.89158,37.6474,0.421394),float4(7.26704,3.78825,24.207,0.323136),float4(4.42395,2.30617,14.7365,0.23159),float4(2.57159,1.34055,8.56614,0.145918),float4(1.50852,0.786381,5.025,0.0733161),float4(1.01951,0.53146,3.39605,0.0366581),float4(0.900611,0.469481,3.,5.40095e-8)};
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
// COUCHES M_Antares2_BaseFlare_Inst1|M_Antares2_Melee_LightBeam1_Inst|M_Antares2_Melee_LightBeam1_Inst1
static const float4 KC[14]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.73628,0.69434,3.9356,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.03002,0.015649,0.1),float4(1.,0.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.040027,0.020866,0.13333),float4(1.,0.,0.,0.)};
static const int2 TP[3]={int2(0,0),int2(1,4),int2(1,9)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(3920,80,80,2),int4(4320,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[5];[loop]for(int g9=0;g9<5;g9++)K9[g9]=KC[min(ko+g9,13)];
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
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w)-saturate(K9[3].x-d.x));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].y,K9[3].z,K9[3].w)*lu,saturate(a*c.a*K9[4].x));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.35,0.12,1),pow(float3(0.35,0.12,1),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
