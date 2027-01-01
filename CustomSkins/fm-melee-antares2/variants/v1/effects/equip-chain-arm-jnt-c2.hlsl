cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[77]={float4(0.85,0.314868,131328.,1.),float4(0.,0.,0.,3.75103),float4(0.,0.,0.,-0.921155),float4(0.,0.,0.,0.923534),float4(12.1742,4.00709,1.93856,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.32952),float4(0.85,0.446234,131328.,1.),float4(0.,0.,0.,5.08898),float4(0.,0.,0.,-0.236118),float4(0.,0.,0.,0.891433),float4(17.636,4.32391,0.500342,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.827053),float4(0.85,0.296143,131328.,1.),float4(0.,0.,0.,4.13059),float4(0.,0.,0.,0.10957),float4(0.,0.,0.,0.348827),float4(40.3986,2.03532,-0.340449,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.0220474),float4(0.85,0.204826,131328.,1.),float4(0.,0.,0.,5.53372),float4(0.,0.,0.,-0.47469),float4(0.,0.,0.,-0.11735),float4(105.809,1.64829,-1.77103,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.792187),float4(0.85,0.295332,131328.,1.),float4(0.,0.,0.,6.77859),float4(0.,0.,0.,0.635603),float4(0.,0.,0.,0.390838),float4(60.9578,7.78451,2.57702,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.147857),float4(0.85,0.464018,131328.,1.),float4(0.,0.,0.,5.02671),float4(0.,0.,0.,-0.744261),float4(0.,0.,0.,0.82578),float4(48.3403,3.74586,-1.30078,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.774582),float4(0.85,0.238867,131328.,1.),float4(0.,0.,0.,3.63905),float4(0.,0.,0.,0.37644),float4(0.,0.,0.,0.00141421),float4(23.7306,6.4268,-2.32405,0.89991),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.731239),float4(0.9,0.5,132099.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.0949767),float4(0.81,0.25,132613.,0.),float4(0.306,0.,0.,-3.),float4(0.,2.22045e-16,0.4,0.),float4(0.,-1.,8.88178e-17,0.),float4(8.64665,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.17672),float4(0.9,0.1,132103.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.89991),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.0949767),float4(0.805,0.5,131336.,0.),float4(0.7,0.,0.,0.),float4(0.,1.4766e-16,0.7,-0.3),float4(0.,-0.665,1.55431e-16,0.),float4(3.99779,0.,0.,4.89991),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.17672)};
static const float4 CB[81]={float4(10.,10.,10.,1.),float4(8.875,8.875,8.875,0.875),float4(7.75,7.75,7.75,0.75),float4(6.625,6.625,6.625,0.625),float4(5.5,5.5,5.5,0.5),float4(4.375,4.375,4.375,0.375),float4(3.25,3.25,3.25,0.25),float4(2.125,2.125,2.125,0.125),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(34.121,16.6847,200.,1.),float4(31.1354,15.2248,182.5,1.),float4(28.1498,13.7649,165.,1.),float4(25.1642,12.305,147.5,1.),float4(22.1787,10.8451,130.,1.),float4(19.1931,9.38514,112.5,1.),float4(16.2075,7.92523,95.,1.),float4(13.2219,6.46532,77.5,1.),float4(10.2363,5.00541,60.,1.),float4(0.6,1.,1.,1.),float4(0.585397,1.,1.,1.),float4(0.853004,1.,1.,1.),float4(1.28773,1.,1.,1.),float4(1.77449,1.,1.,1.),float4(2.19818,1.,1.,1.),float4(2.44371,1.,1.,1.),float4(2.5,1.,1.,1.),float4(2.5,1.,1.,1.),float4(81.3644,28.125,200.,0.),float4(81.3644,28.125,200.,0.966789),float4(81.3644,28.125,200.,0.833333),float4(81.3644,28.125,200.,0.694444),float4(81.3644,28.125,200.,0.555556),float4(54.5096,18.8422,133.989,0.416667),float4(31.0921,10.7475,76.4269,0.277778),float4(14.5038,5.01348,35.6514,0.138889),float4(8.13644,2.8125,20.,0.),float4(1.,1.,1.,1.),float4(0.893512,1.,1.,1.),float4(0.90385,1.,1.,1.),float4(0.95799,1.,1.,1.),float4(0.992682,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(2.24715,4.167,15.,1.),float4(2.13479,3.95865,14.25,1.),float4(2.02243,3.7503,13.5,1.),float4(1.91008,3.54195,12.75,1.),float4(1.79772,3.3336,12.,1.),float4(1.68536,3.12525,11.25,1.),float4(1.573,2.9169,10.5,1.),float4(1.46065,2.70855,9.75,1.),float4(1.34829,2.5002,9.,1.),float4(15.,15.,15.,1.),float4(7.87834,7.87834,7.87834,1.),float4(5.5337,5.5337,5.5337,0.932737),float4(4.57985,4.57985,4.57985,0.745373),float4(3.89614,3.89614,3.89614,0.49475),float4(3.43943,3.43943,3.43943,0.260985),float4(3.16659,3.16659,3.16659,0.114618),float4(3.03449,3.03449,3.03449,0.0306291),float4(3.,3.,3.,5.09824e-8)};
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
// COUCHES MI_Antares2_Glow_MI|M_Antares2_Melee_Body1|M_Antares2_Melee_LightBeam_Inst|M_Antares2_Melee_CenterGlowColumn1|Melee_Antares2_Light_04_MI_v1(lum)
static const float4 KC[22]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.18915,0.095344,0.34195,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(1.,1.,0.013648,0.0066739),float4(0.08,1.,0.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.016273,0.005625,0.04,1.),float4(3.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(1.,1.,0.11985,0.22224),float4(0.8,1.,0.,0.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.087976,0.1086,0.53333,1.)};
static const int2 TP[5]={int2(0,0),int2(1,4),int2(2,9),int2(1,13),int2(0,18)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[5]={int4(2900,40,40,2),int4(3000,64,80,2),int4(3320,40,40,2),int4(3420,40,40,2),int4(3520,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,4)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[5];[loop]for(int g9=0;g9<5;g9++)K9[g9]=KC[min(ko+g9,21)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].z,K9[3].w,K9[4].x)*lu,saturate(a*c.a*K9[4].y));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w)-saturate(d.x));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 if(i.id==4){float3 E=ecran(R.rgb*R.a);float m=max(max(E.r,max(E.g,E.b)),1e-3);return float4(E/m,m*i.fo);}
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.35,0.12,1),pow(float3(0.35,0.12,1),.38),w)*min(q,1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
