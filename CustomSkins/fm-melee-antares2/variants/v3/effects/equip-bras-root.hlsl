cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[28]={float4(0.34,0.3,131328.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.171369),float4(0.315,0.3,132099.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,3.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.724418),float4(0.01,0.25,132613.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.345313),float4(0.12,0.25,132869.,0.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.550474)};
static const float4 CB[72]={float4(1.,1.,1.,1.),float4(1.00758,1.00758,1.00758,1.),float4(1.02177,1.02177,1.02177,1.),float4(1.03462,1.03462,1.03462,1.),float4(1.03816,1.03816,1.03816,1.),float4(1.02443,1.02443,1.02443,0.753633),float4(0.985464,0.985464,0.985464,0.452857),float4(0.913309,0.913309,0.913309,0.175653),float4(0.8,0.8,0.8,0.),float4(-0.05,1.,1.,1.),float4(-0.0264048,1.,1.,1.),float4(0.0987959,1.,1.,1.),float4(0.223997,1.,1.,1.),float4(0.349197,1.,1.,1.),float4(0.474398,1.,1.,1.),float4(0.599599,1.,1.,1.),float4(0.724799,1.,1.,1.),float4(0.85,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,1.),float4(1.5,1.5,1.5,0.729443),float4(1.5,1.5,1.5,0.426746),float4(1.5,1.5,1.5,0.160676),float4(1.5,1.5,1.5,0.),float4(-0.2,1.,1.,1.),float4(-0.153954,1.,1.,1.),float4(0.0762769,1.,1.,1.),float4(0.306508,1.,1.,1.),float4(0.44041,1.,1.,1.),float4(0.550231,1.,1.,1.),float4(0.630103,1.,1.,1.),float4(0.665051,1.,1.,1.),float4(0.7,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.982729,0.982729,0.982729,1.),float4(0.965459,0.965459,0.965459,1.),float4(0.9343,0.9343,0.9343,1.),float4(0.875365,0.875365,0.875365,1.),float4(0.816429,0.816429,0.816429,0.75),float4(0.722588,0.722588,0.722588,0.5),float4(0.611294,0.611294,0.611294,0.25),float4(0.5,0.5,0.5,0.),float4(-0.5,1.,1.,1.),float4(-0.443511,1.,1.,1.),float4(-0.161066,1.,1.,1.),float4(0.116329,1.,1.,1.),float4(0.323032,1.,1.,1.),float4(0.529736,1.,1.,1.),float4(0.611978,1.,1.,1.),float4(0.68533,1.,1.,1.),float4(0.7,1.,1.,1.),float4(-0.5,1.,1.,1.),float4(-0.443983,1.,1.,1.),float4(-0.163896,1.,1.,1.),float4(0.108896,1.,1.,1.),float4(0.279551,1.,1.,1.),float4(0.450206,1.,1.,1.),float4(0.52214,1.,1.,1.),float4(0.587023,1.,1.,1.),float4(0.6,1.,1.,1.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float3 an_x(){float3 S=normalize(mul(float3(1,0,0),(float3x3)modelView));return float3(S.z,S.x,S.y);}
float3 an_y(){float3 S=normalize(mul(float3(0,1,0),(float3x3)modelView));return float3(S.z,S.x,S.y);}
float an_e(float t,float a,float b,float c,float d){return smoothstep(a,b,t)*(1.-smoothstep(c,d,t));}
float bh(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}float bn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(bh(a),bh(a+float2(1,0)),f.x),lerp(bh(a+float2(0,1)),bh(a+1.),f.x),f.y);}
static const float NB=1.;static const float3 VI=float3(0.8600,0.8800,0.9200),CL=float3(1.0000,1.0000,1.0000),VO=float3(0.4200,0.4400,0.4800);

float3 g_place(int g,float2 u,float t){float3 m=0;float3 w=g==0?float3(84.,-16.,139.)+float3(0.,0.,3.5):float3(110.5,15.,150.6);m=w.zxy+(an_x()*u.x+an_y()*u.y)*(g==0?17.:19.);if(g==0)m+=an_x()*3.+an_y()*2.;
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){if(g>1)return 0;float r=length(u);if(r>=1.)return 0;
 if(g==0){float A=smoothstep(.84,.94,t)*(1.-.8*smoothstep(1.0,1.18,t));float h=exp(-r*2.3)*smoothstep(1.,.3,r);return float4(lerp(VI,CL,h*h*.8),saturate(h*1.15)*A);}
 float2 d=normalize(float2(.86,.50)),q=float2(dot(u,d),dot(u,float2(-d.y,d.x)));float A=smoothstep(.66,.76,t)*(1.-smoothstep(.82,1.0,t));float h=exp(-abs(q.y)*6.)*smoothstep(.85,.1,abs(q.x))*.95;return float4(lerp(VI,CL,h*.7),h*A);
}
OutV vs_droite(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=0.0;float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;if(g==2){float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==3){float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==4){float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));float2 oc=float2(fmod(v.n.z,2048.),floor(v.n.z/2048.))/2047.*2.-1.;float3 tn=float3(oc,1.-abs(oc.x)-abs(oc.y));if(tn.z<0.)tn.xy=(1.-abs(tn.yx))*(step(0.,tn.xy)*2.-1.);float3 sd=cross(mul((float3x3)modelView,tn),ps.xyz);ps.xyz+=sd/max(length(sd),1e-6)*(v.uv.x-.5)*3.*.01*e/max(r,1.);o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==5){float tt=t;o.inf=float4((tt-v.uv.y)/0.2,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));float2 oc=float2(fmod(v.n.z,2048.),floor(v.n.z/2048.))/2047.*2.-1.;float3 tn=float3(oc,1.-abs(oc.x)-abs(oc.y));if(tn.z<0.)tn.xy=(1.-abs(tn.yx))*(step(0.,tn.xy)*2.-1.);float3 sd=cross(mul((float3x3)modelView,tn),ps.xyz);ps.xyz+=sd/max(length(sd),1e-6)*(v.uv.x-.5)*3.*.01*e/max(r,1.);o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
// COUCHES M_Antares2_Melee_Equip_Inst1_v3|M_Antares2_Melee_Equip_Inst1_v3|M_Antares2_Melee_Equip_Inst1_v3
static const float4 KC[24]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(1.,0.99999,0.99999,0.99999),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.),float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(1.,1.,1.,1.),float4(1.,0.,0.,0.)};
static const int2 TP[3]={int2(0,0),int2(0,8),int2(0,16)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(1700,80,80,0),int4(2100,80,80,0)};
static const float4 PA[16]={float4(0.50888,0.50888,0.50888,0.),float4(0.50888,0.50888,0.50888,0.),float4(0.50888,0.50888,0.50888,0.),float4(0.50888,0.50888,0.50888,0.),float4(0.36131,0.36131,0.36131,0.),float4(0.2462,0.2462,0.2462,0.),float4(0.14413,0.14413,0.14413,0.),float4(0.08022,0.08022,0.08022,0.),float4(0.031896,0.031896,0.031896,0.),float4(0.0091341,0.0091341,0.0091341,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
static const float2 HT[168]={float2(0.150,0.060),float2(0.180,0.250),float2(0.210,0.390),float2(0.250,0.650),float2(0.280,0.910),float2(0.295,1.000),float2(0.300,1.100),float2(0.310,1.200),float2(0.150,0.000),float2(0.170,0.130),float2(0.190,0.310),float2(0.210,0.420),float2(0.240,0.530),float2(0.260,0.680),float2(0.280,0.850),float2(0.300,1.100),float2(0.170,0.000),float2(0.190,0.040),float2(0.210,0.120),float2(0.240,0.400),float2(0.270,0.630),float2(0.300,0.880),float2(0.315,1.000),float2(0.320,1.100),float2(0.150,0.080),float2(0.170,0.110),float2(0.190,0.220),float2(0.205,0.400),float2(0.220,0.620),float2(0.240,0.830),float2(0.260,0.920),float2(0.280,1.100),float2(1.030,0.000),float2(1.050,0.010),float2(1.080,0.170),float2(1.110,0.270),float2(1.150,0.370),float2(1.180,0.530),float2(1.210,0.850),float2(1.230,1.100),float2(1.400,0.210),float2(1.440,0.300),float2(1.490,0.390),float2(1.510,0.460),float2(1.525,0.550),float2(1.540,0.710),float2(1.560,0.920),float2(1.570,1.100),float2(1.010,0.060),float2(1.040,0.160),float2(1.070,0.300),float2(1.100,0.460),float2(1.120,0.570),float2(1.150,0.720),float2(1.180,0.870),float2(1.215,1.100),float2(1.320,0.140),float2(1.340,0.180),float2(1.360,0.270),float2(1.390,0.360),float2(1.410,0.470),float2(1.430,0.530),float2(1.470,0.800),float2(1.500,1.100),float2(0.870,0.000),float2(0.890,0.020),float2(0.920,0.200),float2(0.940,0.360),float2(0.960,0.520),float2(0.975,0.780),float2(0.985,1.000),float2(0.990,1.100),float2(1.120,0.010),float2(1.150,0.110),float2(1.180,0.210),float2(1.210,0.320),float2(1.260,0.500),float2(1.290,0.600),float2(1.320,0.760),float2(1.355,1.100),float2(0.950,0.000),float2(0.970,0.120),float2(1.000,0.380),float2(1.030,0.540),float2(1.060,0.630),float2(1.110,0.750),float2(1.140,0.890),float2(1.160,1.100),float2(1.260,0.000),float2(1.290,0.170),float2(1.320,0.430),float2(1.340,0.540),float2(1.360,0.630),float2(1.390,0.790),float2(1.420,1.000),float2(1.430,1.100),float2(0.100,0.040),float2(0.120,0.160),float2(0.140,0.460),float2(0.155,0.650),float2(0.170,0.940),float2(0.180,1.000),float2(0.185,1.050),float2(0.190,1.100),float2(0.180,0.000),float2(0.200,0.040),float2(0.220,0.120),float2(0.240,0.320),float2(0.250,0.430),float2(0.280,0.780),float2(0.300,0.950),float2(0.320,1.100),float2(0.340,0.000),float2(0.370,0.080),float2(0.390,0.220),float2(0.420,0.390),float2(0.450,0.570),float2(0.480,0.760),float2(0.510,0.920),float2(0.530,1.100),float2(0.420,0.100),float2(0.440,0.260),float2(0.470,0.390),float2(0.500,0.520),float2(0.530,0.680),float2(0.550,0.800),float2(0.580,0.920),float2(0.620,1.100),float2(5.190,0.030),float2(5.210,0.200),float2(5.230,0.280),float2(5.260,0.380),float2(5.290,0.620),float2(5.310,0.740),float2(5.330,1.000),float2(5.340,1.100),float2(5.240,0.000),float2(5.280,0.070),float2(5.320,0.170),float2(5.340,0.300),float2(5.360,0.440),float2(5.390,0.710),float2(5.410,0.900),float2(5.430,1.100),float2(5.510,0.020),float2(5.540,0.110),float2(5.580,0.280),float2(5.610,0.410),float2(5.640,0.540),float2(5.670,0.730),float2(5.700,0.960),float2(5.720,1.100),float2(5.580,0.100),float2(5.600,0.260),float2(5.630,0.390),float2(5.660,0.550),float2(5.680,0.700),float2(5.710,0.820),float2(5.740,0.940),float2(5.780,1.100),float2(1.500,0.010),float2(1.540,0.160),float2(1.590,0.280),float2(1.610,0.410),float2(1.630,0.530),float2(1.650,0.670),float2(1.670,0.780),float2(1.730,1.100)};
float tete(int n,float t){n*=8;if(t<HT[n].x)return HT[n].y-.02-(HT[n].x-t)*8.;float r=HT[n+7].y;[loop] for(int k=0;k<7;k++){float2 a=HT[n+k],b=HT[n+k+1];if(t>=a.x&&t<b.x)r=lerp(a.y,b.y,(t-a.x)/(b.x-a.x));}return r;}
float4 bande(int n,float fi,float h,float x,float T,float3 VI,float3 CL,float3 VO){float H=tete(n,T),b=H-h;if(b<0.)return 0.;float bd=smoothstep(0.,.05,x);x=max(0.,x-.05)/.95;float Q=lerp(-.45,1.05,saturate((T-fi+.075)/.20)),vie=smoothstep(Q-.05,Q+.40,h),r=bn(float2(h*3.5,x*34.)),r2=bn(float2(h*7.+3.,x*80.)),l=bn(float2(h*5.,x*5.+7.));
 float w=lerp(.45,1.,vie)*lerp(.55,1.,smoothstep(0.,.10,b)),k=x/w;float co=smoothstep(.95,.35,k+(l-.5)*.35),pl=smoothstep(.62,.15,k+(r-.5)*.35);float3 c=lerp(VO,VI,saturate(pl*.95+.25*r));c=lerp(c,CL,smoothstep(.30,.0,k)*.55+smoothstep(.80,.98,r2)*.35*pl);
 float A=bd*co*lerp(.62,1.,pl)*vie*smoothstep(0.,.03,b)*(.88+.14*r)*(1.-.75*smoothstep(fi,fi+.12,T));return float4(c,saturate(A));}
float4 voile(int n,float fi,float h,float x,float T,float3 VI,float3 CL,float3 VO){float H=tete(n,T),b=H-h;if(b<0.)return 0.;float bd=smoothstep(.0,.12,x);x=max(0.,x-.10)/.90;float m=1.-smoothstep(fi-.02,fi+.10,T),v=exp(-b*2.6),r=bn(float2(h*5.,x*16.)),r2=bn(float2(h*4.+2.,x*42.));float d=smoothstep(1.,.1,x/lerp(.35,1.,v));
 float3 c=lerp(VI,CL,smoothstep(.75,.98,r2)*.6+exp(-x*6.)*.4);float A=(d*(.30+.50*r)*v+smoothstep(.80,.95,r2)*d*.5*v+exp(-x*9.)*.45*v)*m*bd*smoothstep(0.,.02+.22*x,b)*.9;return float4(c,saturate(A));}
float4 trait(int n,float fi,float h,float w,float T,float3 VI,float3 CL,float gros){float H=tete(n,T),b=H-h;if(b<0.)return 0.;float m=1.-smoothstep(fi-.01,fi+(gros>.5?.07:.14),T),Q=lerp(-.45,1.05,saturate((T-fi+.075)/.20)),v=gros>.5?exp(-b*1.7):smoothstep(Q-.05,Q+.40,h),tt=gros>.5?exp(-b*7.)*smoothstep(0.,.05,b):0.;
 float bw=smoothstep(1.,.75,abs(w));w-=.5;float e=lerp(.05,.17,v)+tt*.35,px=fwidth(w);float co=smoothstep(e+px,e*.45,abs(w)),ha=exp(-abs(w)*(gros>.5?lerp(4.5,1.6,tt):5.5))*bw*(gros>.5?lerp(.3,.85,v)+tt*.4:.55*v);
 float3 c=lerp(lerp(VI,CL,ha*.6),lerp(CL,1.,.75),co);if(gros>1.5){float Z=lerp(-.35,1.15,saturate((T-fi+.10)/.16));m*=smoothstep(Z-.05,Z+.45,h);}return float4(c,saturate(max(co*lerp(gros>.5?.55:.15,1.,v),ha))*m*smoothstep(0.,.012,b));}
float4 point_(float2 uv,float g,float3 VI,float3 CL,float gr){float2 q=(uv-.5)*2.;float d=length(q)/gr;float co=smoothstep(.16,.07,d),ha=exp(-d*6.)*.55*smoothstep(1.,.6,length(q));return float4(lerp(VI,lerp(CL,1.,.4),co),max(co,ha)*(1.-smoothstep(.55,1.,g))*smoothstep(0.,.08,g));}
float4 filet(float2 uv,float g,float3 VI,float3 CL){float2 q=(uv-.5)*2.;float y=q.y+.28*sin(q.x*3.5+1.)+.08*sin(q.x*9.),l=smoothstep(.09,.02,abs(y)/max(.08,1.-abs(q.x)));return float4(lerp(VI,CL,.6),l*smoothstep(1.,.6,abs(q.x))*(1.-smoothstep(.4,1.,g))*.85);}
float4 ps_main(OutV i):SV_TARGET{if(i.id<900){float2 uv=i.uv;float T=i.inf.w,t0=T-i.inf.y;float4 R=0.;int LT[3]={22,22,22};int LI=i.id>=0&&i.id<3?LT[i.id]:99;float te=i.inf.w-i.inf.y;if(LI==22)LI=te>.3&&te<.33?1:te>.33?0:1;
int n80=-1;float f80=0.;if(LI==1&&t0<.05){n80=12;f80=0.190;}if(LI==1&&t0>.05&&t0<.2){n80=13;f80=0.320;}if(LI==1&&t0>.25){n80=14;f80=0.530;}if(LI==0&&true){n80=15;f80=0.620;}[branch]if(n80>=0)R=voile(n80,f80,uv.y,uv.x,T,VI,CL,VO);int n81=-1;float f81=0.;if(LI==2&&t0<.1){n81=12;f81=0.190;}if(LI==2&&t0>.1&&t0<.3){n81=13;f81=0.320;}if(LI==2&&t0>.3){n81=15;f81=0.620;}if(LI==3&&true){n81=14;f81=0.530;}[branch]if(n81>=0)R=trait(n81,f81,uv.x,(uv.y-.5)/.5,T,VI,CL,2.);
R.a*=timing.z*tint.a;if(R.a<.006)discard;return float4(saturate(R.rgb),saturate(R.a));} if(i.id>=900){if(i.inf.y>.5)discard;if(0){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[8];[loop]for(int g9=0;g9<8;g9++)K9[g9]=KC[min(ko+g9,23)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;t.y=(int)(K9[2].w);k1=float2(z.x*K9[3].x-z.y*K9[3].y,z.x*K9[3].z+z.y*K9[3].w)*float2(K9[4].x,K9[4].y)+.5+float2(K9[4].z,K9[4].w)+float2(K9[5].x,K9[5].y)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[5].z)*pow(saturate(s.y),K9[5].w));float lu=max(c.r,max(c.g,c.b));R=float4(P0(pow(a,K9[6].x))*float3(K9[6].y,K9[6].z,K9[6].w)*lu,saturate(a*c.a*K9[7].x));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 /*teinte-paires*/{float q=max(R.r,max(R.g,R.b));float w=smoothstep(.9,6.,q)*0.35;float vif=1.;R.rgb=lerp(R.rgb*.2,lerp(float3(0.75,0.85,0.95),pow(float3(0.75,0.85,0.95),.38),w)*min(max(q,0.6),1.2),vif);R.a*=1;}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
