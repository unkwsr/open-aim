cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;};
static const float4 ENT[28]={float4(0.,0.,131328.,0.),float4(2.22045e-16,1.,-2.22045e-16,0.),float4(0.,2.22045e-16,1.,-11.25),float4(1.,-2.22045e-16,0.,1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.492783),float4(0.,0.,131331.,0.),float4(2.08722e-16,0.94,-1.77636e-16,0.),float4(0.,2.08722e-16,0.8,1.1),float4(0.94,-2.08722e-16,0.,1.40771),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.1),float4(0.,0.,0.,0.441743),float4(0.,0.,131332.,0.),float4(1.,0.,0.,0.),float4(0.,2.88658e-16,1.39985,-19.),float4(0.,-1.3,3.10829e-16,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.532628),float4(0.,0.,131331.,0.),float4(2.08722e-16,0.94,-1.77636e-16,0.),float4(0.,2.08722e-16,0.8,1.08895),float4(0.94,-2.08722e-16,0.,1.4336),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.626396)};
static const float4 CB[45]={float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(1.,1.,1.,0.9),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9),float4(0.2,0.2,0.2,0.9)};
OutV vs_droite(InV v){
 OutV o=(OutV)0;int id=(int)(v.n.x+.5);
 float4 R7[7];[loop]for(int g7=0;g7<7;g7++)R7[g7]=ENT[id*7+g7];float4 a=R7[0],m0=R7[1],m1=R7[2],m2=R7[3],vi=R7[4],ac=R7[5],x=R7[6];
 uint em=(uint)(a.z+.5),fl=(uint)(a.w+.5);bool sprite=(fl&1)!=0;float ech=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,rg=(float)(fl>>1);
 float s=timing.x-a.x,age;
 if(a.y<=0.){age=0.;}
 else if(a.x<0.){age=frac(timing.x/a.y-a.x);s=age*a.y;}
 else age=s/a.y;
 if(age<0.||age>1.||s<0.&&a.y>0.||rg>.5&&abs(log2(max(ech,1e-4)/rg))>.5){o.pos=float4(2.,2.,2.,1.);return o;}
 float ax0=saturate(age)*8.;int i0=min((int)ax0,7);float4 L[3];[loop] for(int n0=0;n0<3;n0++){int b0=(int)((em>>(n0*8))&255u)*9+i0;L[n0]=lerp(CB[b0],CB[b0+1],ax0-i0);}
 float4 c=L[0],z=L[2];o.col=c;o.dyn=L[1];float inv=rg>.5?1./rg:1.;o.inf=float4(age,s,a.y,timing.x);o.id=(int)(vi.w+.5);o.uv=v.uv;o.hz=x.w;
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
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),.3);return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
Texture2D<float4> ATL:register(t4);
static const int4 TI[6]={int4(3584,2,4,1),int4(3585,48,48,0),int4(832,96,96,2),int4(3729,64,64,3),int4(3985,96,96,2),int4(4561,96,96,3)};
static const float4 PA[32]={float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.00091058,0.00030353,0.00030353,0.),float4(0.025257,0.00060705,0.0020458,0.),float4(0.13608,0.00091058,0.0081646,0.),float4(0.31227,0.0012141,0.018736,0.),float4(0.28658,0.0012141,0.017195,0.),float4(0.2581,0.0012141,0.015486,0.),float4(0.23135,0.0012141,0.013881,0.),float4(0.20629,0.00091058,0.012377,0.),float4(0.18621,0.00091058,0.011173,0.),float4(0.1642,0.00091058,0.0098521,0.),float4(0.5,0.032749,0.052988,0.),float4(0.24551,0.01608,0.026018,0.),float4(0.18065,0.011832,0.019145,0.),float4(0.14807,0.0096981,0.015692,0.),float4(0.092237,0.0060413,0.0097749,0.),float4(0.058485,0.0038306,0.006198,0.),float4(0.036136,0.0023668,0.0038295,0.),float4(0.020458,0.0013399,0.002168,0.),float4(0.0096912,0.00063474,0.001027,0.),float4(0.004567,0.00029913,0.00048399,0.),float4(0.0025908,0.00016969,0.00027456,0.),float4(0.0025908,0.00016969,0.00027456,0.),float4(0.0025908,0.00016969,0.00027456,0.),float4(0.0025908,0.00016969,0.00027456,0.),float4(0.0025908,0.00016969,0.00027456,0.),float4(0.0025908,0.00016969,0.00027456,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
#define P1(x) pal(1,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 [branch] switch(i.id){case 0:{float2 z=uv-.5;t.x=0;k0=float2(z.x*-0.30902-z.y*-0.95106+.5,z.x*-0.95106+z.y*-0.30902+.5)*float2(1.,1.)+float2(0.,0.2);t.y=0;k1=float2(z.x*-0.93873-z.y*-0.34464+.5,z.x*-0.34464+z.y*-0.93873+.5)*float2(1.,1.)+float2(0.,-0.016);break;}
case 1:{t.x=1;k0=uv*float2(1.1721,1.0961)+float2(0.128,-0.54336)*inf.y;break;}
case 2:{t.x=2;k0=uv*float2(1.7,0.6)+float2(-0.2,-0.25)*inf.y;break;}
case 3:{float2 z=(uv-float2(0.029556,0.049835))/float2(0.92113,0.88376);t.x=3;k0=z;t.y=5;k1=z;t.z=4;k2=uv*float2(0.5,0.5)+float2(0.3,0.5)*inf.w;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(i.id){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),0.5)*2.),e=saturate(pow(saturate(s.y),1.)*1.);R=float4(P0(lerp(.45,.57,e))*1.3*c.rgb,saturate(a*c.a));break;}
case 1:{float n=s.x;float b=1.*bord(float4(0.055702,0.24,0.,0.24794),float4(0.,0.,0.,0.28881),uv);float a=smoothstep(0.,1.,saturate(n*b));a=saturate(a*2.);float t=lerp(0.27451,0.70196,pow(saturate(uv.y),.7));a=smoothstep(t,t+0.12824,n)*(1.-smoothstep(.4,.95,uv.y));R=float4(lerp(float3(0.038369,0.00011202,0.002335),float3(0.0034878,0.000010183,0.00021225),smoothstep(0.,1.,1.-n))*c.rgb*2.,saturate(a*b*0.82*saturate(c.a)));break;}
case 2:{float n=s.x;float b=1.*bord(float4(0.,0.5,0.,0.25),float4(0.,0.4,0.,1.3),uv);float a=smoothstep(0.,0.5,saturate(n*b));a=saturate(a*2.);float t=lerp(0.20156,0.81485,pow(saturate(uv.y),.7));a=smoothstep(t,t+0.18399,n)*(1.-smoothstep(.4,.95,uv.y));R=float4(lerp(float3(0.020834,0.00016232,0.0013047),float3(0.002604,0.000020288,0.00016307),smoothstep(0.7,1.7,1.-n))*c.rgb*2.,saturate(a*b*1.*saturate(c.a)));break;}
case 3:{float2 z=(uv-float2(0.029556,0.049835))/float2(0.92113,0.88376);float r=s.x,g=s.y;float n=smoothstep(0.2,0.8,s.z);R=float4(P1(saturate(g*(.75+.5*n)))*c.rgb*2.5,saturate(smoothstep(.25,.6,r)*c.a*1.));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 return float4(ecran(R.rgb),R.a);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
