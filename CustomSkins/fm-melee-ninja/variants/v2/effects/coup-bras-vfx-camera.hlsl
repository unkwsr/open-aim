cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[28]={float4(0.1,0.8,131328.,32.),float4(1.,0.,0.,-7.5),float4(0.,0.0104718,0.999945,0.),float4(0.,-0.999945,0.0104718,-3.),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.801011),float4(0.05,0.3,132099.,32.),float4(1.,0.,0.,-7.),float4(0.,0.0104718,0.999945,-0.146541),float4(0.,-0.999945,0.0104718,-5.79616),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.330322),float4(0.05,0.4,132613.,32.),float4(1.,0.,0.,-7.),float4(0.,0.0104718,0.999945,-0.146541),float4(0.,-0.999945,0.0104718,-5.79616),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.330322),float4(0.13,0.26,133127.,32.),float4(1.,0.,0.,-7.),float4(0.,0.0104718,0.999945,-0.146541),float4(0.,-0.999945,0.0104718,-5.79616),float4(0.,0.,0.,3.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.815571)};
static const float4 CB[81]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.15),float4(1.,1.,1.,0.3),float4(1.,1.,1.,0.45),float4(1.,1.,1.,0.589286),float4(1.,1.,1.,0.4125),float4(1.,1.,1.,0.225),float4(1.,1.,1.,0.09375),float4(1.,1.,1.,4.76189e-8),float4(-1.85,0.371447,0.0255697,1.),float4(-0.729461,0.313753,0.0255697,1.),float4(-0.049836,0.25606,0.0255697,1.),float4(0.0833679,0.198366,0.0255697,1.),float4(0.164574,0.140672,0.0255697,1.),float4(0.17588,0.0829789,0.0255697,1.),float4(0.171228,0.0252853,0.0255697,1.),float4(0.16553,-0.0324082,0.0255697,1.),float4(0.161925,-0.0878833,0.0255697,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(5.16623,5.16623,5.16623,1.),float4(5.16623,5.16623,5.16623,1.),float4(5.16623,5.16623,5.16623,1.),float4(5.16623,5.16623,5.16623,1.),float4(5.16623,5.16623,5.16623,1.),float4(4.19757,4.19757,4.19757,1.),float4(3.2289,3.2289,3.2289,0.997638),float4(2.26023,2.26023,2.26023,0.625),float4(1.29156,1.29156,1.29156,3.33333e-7),float4(-1.50022,1.,1.,1.),float4(-1.37659,0.995811,1.,1.),float4(-1.15001,0.991622,1.,1.),float4(-0.754674,0.943152,1.,1.),float4(-0.361336,0.811724,1.,1.),float4(-0.150491,0.680295,1.,1.),float4(-0.0236036,0.540087,1.,1.),float4(0.00738261,0.396045,1.,1.),float4(-0.00282682,0.258347,1.,1.),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(0.8125,0.8125,0.8125,2.),float4(0.625,0.625,0.625,1.99528),float4(0.4375,0.4375,0.4375,1.25),float4(0.25,0.25,0.25,6.66666e-7),float4(-1.50022,1.,1.,1.),float4(-1.37659,0.995811,1.,1.),float4(-1.0686,0.991622,1.,1.),float4(-0.444194,0.943152,1.,1.),float4(-0.0406531,0.811724,1.,1.),float4(0.00175251,0.680295,1.,1.),float4(0.04414,0.540087,1.,1.),float4(0.0691088,0.396045,1.,1.),float4(0.0882848,0.258347,1.,1.),float4(9.,9.,9.,1.),float4(9.,9.,9.,1.),float4(9.,9.,9.,1.),float4(9.,9.,9.,0.9625),float4(9.,9.,9.,0.9),float4(9.,9.,9.,0.836769),float4(9.,9.,9.,0.665204),float4(9.,9.,9.,0.333333),float4(9.,9.,9.,0.),float4(2.01172,0.,1.,1.),float4(1.94301,-0.00555556,1.,1.),float4(1.73338,-0.0333333,1.,1.),float4(1.23589,-0.0611111,1.,1.),float4(0.984533,-0.0888889,1.,1.),float4(0.942913,-0.116667,1.,1.),float4(0.901292,-0.144444,1.,1.),float4(0.859671,-0.172222,1.,1.),float4(0.819351,-0.2,1.,1.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}

float3 g_place(int g,float2 u,float t){float3 m=0;
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(.80,.88,1);float a=G_AGE,b=u.x;float v=smoothstep(700.,1300.,G_VIT);if(v<.01)return 0;float n=g_f(float2(b*3.5,u.y*13.)),n2=g_f(float2(b*11.+4.,u.y*30.+n*3.));
 float reflet=smoothstep(.56,.70,n2)*(1.-a*.8);float arete=smoothstep(.085,.02,b);float bas=smoothstep(.93,.99,b)*.6;float corps=(.46+.40*smoothstep(.35,.65,n))*smoothstep(1.02,.80,b);
 float queue=smoothstep(0.,.35,1.-a-(n-.5)*.35)*smoothstep(0.,.05,a)*smoothstep(-.001,.012,b);float al=max(max(corps,arete*.95),max(reflet*.85,bas*.5));
 float3 c=lerp(COUL*(.8+.4*n),pow(COUL,.22),saturate(max(arete*.85,reflet*.8)+bas*.4));return float4(g_s(saturate(c)),al*queue*v);
}
OutV vs_b(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=0.0;float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;if(g==0){r=1.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.17,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==1){r=2.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.17,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==2){r=4.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.17,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==3){r=8.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.17,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==4){r=16.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.17,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==5){r=16.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==6){r=16.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==7){r=16.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
OutV vs_droite(InV v){OutV o=vs_b(v);o.cd=1.;if(o.id>=900&&o.inf.y>.5)o.cd.xy=float2(o.inf.x,1.-o.inf.x);return o;}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// COUCHES MI_Ninja_Attack_tailing_06_Chromas_V2|MI_Ninja_Alt_tailing_01_Chromas_V2|MI_Ninja_Attack_tailing_04_Chromas_V2_ALT|MI_Melee_NinJa_Highlight_Attack
static const float4 KC[20]={float4(1.,0.,0.,2.),float4(0.,0.,1.,1.),float4(2.3,1.,2.7625,2.9427),float4(3.,1.,0.,0.),float4(3.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,1.,0.4368),float4(0.7667,0.9323,1.,0.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,1.,1.),float4(5.,5.,5.,1.),float4(1.,1.,0.,1.),float4(6.,1.,1.,0.),float4(0.,5.,1.,1.),float4(0.,1.,1.,2.),float4(2.,2.,0.056103,0.17708),float4(0.15163,1.8,0.,0.)};
static const int2 TP[4]={int2(0,0),int2(1,4),int2(2,9),int2(3,14)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[7]={int4(100,40,40,2),int4(4616,112,112,3),int4(6380,112,112,3),int4(7764,40,40,2),int4(0,40,40,2),int4(600,32,32,2),int4(664,64,96,2)};
static const float4 PA[32]={float4(0.20156,0.2384,0.47932,0.),float4(0.30054,0.33716,0.58408,0.),float4(0.35153,0.39157,0.6376,0.),float4(0.38643,0.42869,0.67244,0.),float4(0.42327,0.46778,0.70838,0.),float4(0.47353,0.51492,0.73791,0.),float4(0.53328,0.56471,0.76815,0.),float4(0.57758,0.6105,0.7913,0.),float4(0.62396,0.65837,0.82279,0.),float4(0.67244,0.7011,0.8388,0.),float4(0.71569,0.7454,0.86316,0.),float4(0.76052,0.78354,0.88792,0.),float4(0.80695,0.82279,0.9131,0.),float4(0.84687,0.86316,0.93011,0.),float4(0.88792,0.90466,0.94731,0.),float4(0.93011,0.93869,0.96469,0.),float4(0.30947,0.33245,0.47932,0.),float4(0.41254,0.43966,0.5972,0.),float4(0.46208,0.49102,0.65837,0.),float4(0.49693,0.52712,0.7011,0.),float4(0.54572,0.57758,0.73046,0.),float4(0.59062,0.61721,0.76052,0.),float4(0.6376,0.65837,0.7913,0.),float4(0.67244,0.69387,0.81485,0.),float4(0.71569,0.73791,0.8388,0.),float4(0.75294,0.76815,0.85499,0.),float4(0.78354,0.7991,0.87962,0.),float4(0.82279,0.83077,0.89627,0.),float4(0.85499,0.86316,0.92158,0.),float4(0.88792,0.89627,0.93869,0.),float4(0.92158,0.92158,0.95597,0.),float4(0.94731,0.95597,0.97345,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
#define P1(x) pal(1,x)
float4 ps_main(OutV i):SV_TARGET{ if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[6];[loop]for(int g9=0;g9<6;g9++)K9[g9]=KC[min(ko+g9,19)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=uv+float2(K9[0].y,d.x-K9[0].z);t.y=(int)(K9[0].w);k1=(uv-float2(K9[1].x,K9[1].y))/float2(K9[1].z,K9[1].w);break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);break;}
case 3:{float2 q=uv*float2(K9[0].x,K9[0].y)+float2(K9[0].z,d.x-K9[0].w);t.x=(int)(K9[1].x);k0=uv*float2(K9[1].y,K9[1].z)+float2(K9[1].w,K9[2].x)*inf.y;t.y=(int)(K9[2].y);k1=q;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate((s.x*pow(max(1e-4,s.y),K9[2].x)));float lu=max(c.r,max(c.g,c.b));R=float4(P0(pow(a,K9[2].y))*float3(K9[2].z,K9[2].w,K9[3].x)*lu,saturate(a*c.a*K9[3].y));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y)-saturate(K9[3].z-d.y));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].w,K9[4].x,K9[4].y)*lu,saturate(a*c.a*K9[4].z));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y)-saturate(K9[3].z-d.y));float lu=max(c.r,max(c.g,c.b));R=float4(P1(pow(a,K9[3].w))*float3(K9[4].x,K9[4].y,K9[4].z)*lu,saturate(a*c.a*K9[4].w));break;}
case 3:{float2 q=uv*float2(K9[2].z,K9[2].w)+float2(K9[3].x,d.x-K9[3].y);float n=pow(saturate(s.x),K9[3].z);float a=s.y;R=float4(lerp(float3(K9[3].w,K9[4].x,K9[4].y),float3(K9[4].z,K9[4].w,K9[5].x),saturate(n))*c.rgb*(.1+n),smoothstep(.2,.85,a*c.a*saturate(n*K9[5].y)));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.6;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.95,0.96,1),pow(float3(0.95,0.96,1),.38),w)*min(max(q,0.6),1.25),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
