cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[77]={float4(0.85,0.557477,131328.,1.),float4(0.,0.,0.,0.383901),float4(0.,0.,0.,1.26534),float4(0.,0.,0.,-1.62618),float4(16.4333,9.55568,-0.94153,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.300738),float4(0.85,0.731496,131328.,1.),float4(0.,0.,0.,-1.81942),float4(0.,0.,0.,1.18711),float4(0.,0.,0.,-2.6375),float4(32.0054,0.95758,0.219538,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.546524),float4(0.85,0.417102,131328.,1.),float4(0.,0.,0.,0.870199),float4(0.,0.,0.,3.29576),float4(0.,0.,0.,-1.72509),float4(37.1102,3.54689,0.271271,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.392121),float4(0.85,0.803881,131328.,1.),float4(0.,0.,0.,0.0955902),float4(0.,0.,0.,3.50663),float4(0.,0.,0.,-1.76866),float4(37.9608,0.233718,0.170016,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.75287),float4(0.85,0.525667,131328.,1.),float4(0.,0.,0.,-0.373764),float4(0.,0.,0.,2.88022),float4(0.,0.,0.,-2.1146),float4(31.0063,2.21611,1.51716,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.462893),float4(0.79,0.4,132099.,0.),float4(1.02,0.,0.,0.),float4(0.,2.26485e-16,0.306,0.),float4(0.,-1.02,6.79456e-17,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.429128),float4(0.9,0.5,132613.,0.),float4(0.96,0.,0.,0.),float4(0.,2.13163e-16,0.96,0.),float4(0.,-0.96,2.13163e-16,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.429128),float4(0.8,0.25,132103.,0.),float4(0.306,0.,0.,-1.),float4(0.,2.22045e-16,0.6,0.),float4(0.,-1.,1.33227e-16,0.),float4(8.64665,0.,0.,3.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.429128),float4(1.35,2.7,131336.,0.),float4(0.96,0.,0.,0.),float4(0.,2.13163e-16,0.96,0.),float4(0.,-0.96,2.13163e-16,0.),float4(0.,0.,0.,4.89991),float4(0.,0.,0.,0.25),float4(0.,0.,0.,0.429128),float4(4.23,0.4,131337.,0.),float4(0.665,0.,0.,0.),float4(0.,1.4766e-16,0.665,0.),float4(0.,-0.665,1.4766e-16,0.),float4(4.98761,0.,0.,5.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.429128),float4(0.8,0.5,131337.,0.),float4(0.665,0.,0.,0.),float4(0.,1.4766e-16,0.665,0.),float4(0.,-0.665,1.4766e-16,0.),float4(3.99779,0.,0.,5.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.429128)};
static const float4 CB[90]={float4(10.,10.,10.,1.),float4(8.875,8.875,8.875,0.875),float4(7.75,7.75,7.75,0.75),float4(6.625,6.625,6.625,0.625),float4(5.5,5.5,5.5,0.5),float4(4.375,4.375,4.375,0.375),float4(3.25,3.25,3.25,0.25),float4(2.125,2.125,2.125,0.125),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.,6.,5.4356,0.),float4(0.,6.,5.4356,0.773432),float4(0.,6.,5.4356,0.666667),float4(0.,6.,5.4356,0.555556),float4(0.,6.,5.4356,0.444444),float4(0.,3.32972,3.01651,0.333333),float4(0.,1.82134,1.65002,0.222222),float4(0.,1.15229,1.0439,0.111111),float4(0.,1.,0.905933,0.),float4(1.,1.,1.,1.),float4(0.893512,1.,1.,1.),float4(0.90385,1.,1.,1.),float4(0.95799,1.,1.,1.),float4(0.992682,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(4.7916,179.559,200.,1.),float4(4.37233,163.847,182.5,1.),float4(3.95307,148.136,165.,1.),float4(3.53381,132.425,147.5,1.),float4(3.11454,116.713,130.,1.),float4(2.69528,101.002,112.5,1.),float4(2.27601,85.2904,95.,1.),float4(1.85675,69.579,77.5,1.),float4(1.43748,53.8676,60.,1.),float4(0.6,1.,1.,1.),float4(0.585397,1.,1.,1.),float4(0.853004,1.,1.,1.),float4(1.28773,1.,1.,1.),float4(1.77449,1.,1.,1.),float4(2.19818,1.,1.,1.),float4(2.44371,1.,1.,1.),float4(2.5,1.,1.,1.),float4(2.5,1.,1.,1.),float4(0.,100.,90.5933,0.),float4(0.,100.,90.5933,0.966789),float4(0.,100.,90.5933,0.833333),float4(0.,100.,90.5933,0.694444),float4(0.,100.,90.5933,0.555556),float4(0.,66.9945,60.6925,0.416667),float4(0.,38.2134,34.6188,0.277778),float4(0.,17.8257,16.1489,0.138889),float4(0.,10.,9.05933,0.),float4(0.004689,1.5,1.5,0.),float4(0.00806007,2.5784,2.5784,0.625),float4(0.0144464,4.62136,4.62136,1.),float4(0.0206298,6.59944,6.59944,1.),float4(0.0234164,7.49084,7.49084,1.),float4(0.023445,7.5,7.5,1.),float4(0.023445,7.5,7.5,1.),float4(0.023445,7.5,7.5,0.995111),float4(0.023445,7.5,7.5,0.),float4(15.,15.,15.,1.),float4(13.375,13.375,13.375,1.),float4(11.75,11.75,11.75,0.932737),float4(10.125,10.125,10.125,0.745373),float4(8.5,8.5,8.5,0.494751),float4(6.875,6.875,6.875,0.260985),float4(5.25,5.25,5.25,0.114618),float4(3.625,3.625,3.625,0.0306291),float4(2.,2.,2.,5.09826e-8)};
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
// COUCHES 0_Antares2_Glow_MI|M_Antares2_Melee_LightBeam|M_Antares2_Melee_Body1|M_Antares2_Melee_LightBeam_Inst|M_Antares2_Melee_Body_Inst(lum)|Melee_Antares2_Light_04_MI1(lum)
static const float4 KC[30]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.02528,0.35832,0.3236,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.,1.,0.90593,1.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(1.,1.,0.0019166,0.071824),float4(0.08,1.,0.,0.),float4(3.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.08,0.072475,1.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,5.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(0.001563,0.5,0.5,1.),float4(6.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.,1.8999,2.,1.3343),float4(15.,11.897,2.,1.),float4(1.,0.,0.,0.)};
static const int2 TP[6]={int2(0,0),int2(1,4),int2(2,8),int2(1,13),int2(3,17),int2(4,24)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[7]={int4(2900,40,40,2),int4(6670,40,40,2),int4(3000,64,80,2),int4(3320,40,40,2),int4(6770,40,40,2),int4(6870,40,40,2),int4(3520,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,5)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[7];[loop]for(int g9=0;g9<7;g9++)K9[g9]=KC[min(ko+g9,29)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);break;}
case 3:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;t.y=(int)(K9[2].w);k1=float2(z.x*K9[3].x-z.y*K9[3].y,z.x*K9[3].z+z.y*K9[3].w)*float2(K9[4].x,K9[4].y)+.5+float2(K9[4].z,K9[4].w)+float2(K9[5].x,K9[5].y)*inf.y;break;}
case 4:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w)-saturate(d.x));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].z,K9[3].w,K9[4].x)*lu,saturate(a*c.a*K9[4].y));break;}
case 3:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[5].z)*pow(saturate(s.y),K9[5].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[6].x,K9[6].y,K9[6].z)*lu,saturate(a*c.a*K9[6].w));break;}
case 4:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));R=float4(lerp(float3(K9[3].x,K9[3].y,K9[3].z),float3(K9[3].w,K9[4].x,K9[4].y),pow(max(a,1e-4),K9[4].z))*c.rgb*K9[4].w,saturate(a*c.a*K9[5].x));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 if(i.id==4||i.id==5){float3 E=ecran(R.rgb*R.a);float m=max(max(E.r,max(E.g,E.b)),1e-3);return float4(E/m,m*i.fo);}
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.03,0.85,0.72),pow(float3(0.03,0.85,0.72),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
