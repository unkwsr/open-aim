cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;};
static const float4 ENT[42]={float4(0.12,0.4,131328.,2.),float4(1.01,0.,0.,0.),float4(0.,2.24265e-16,1.41,8.),float4(0.,-1.01,3.13083e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.816646),float4(0.104,0.776,132099.,2.),float4(2.22045e-16,1.,-2.70777e-16,0.),float4(0.,2.22045e-16,1.21947,11.617),float4(1.,-2.22045e-16,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.636026),float4(0.12,0.4,131328.,4.),float4(1.01,0.,0.,0.),float4(0.,2.24265e-16,1.41,8.),float4(0.,-1.01,3.13083e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.816646),float4(0.104,0.776,132099.,4.),float4(2.22045e-16,1.,-2.70777e-16,0.),float4(0.,2.22045e-16,1.21947,11.617),float4(1.,-2.22045e-16,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.636026),float4(0.12,0.4,131328.,8.),float4(1.01,0.,0.,0.),float4(0.,2.24265e-16,1.41,8.),float4(0.,-1.01,3.13083e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.816646),float4(0.104,0.776,132099.,8.),float4(2.22045e-16,1.,-2.70777e-16,0.),float4(0.,2.22045e-16,1.21947,11.617),float4(1.,-2.22045e-16,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.636026)};
static const float4 CB[45]={float4(10.,10.,10.,0.),float4(8.75,8.75,8.75,0.977261),float4(7.5,7.5,7.5,0.902308),float4(6.25,6.25,6.25,0.751923),float4(5.,5.,5.,0.601539),float4(3.75,3.75,3.75,0.451154),float4(2.5,2.5,2.5,0.300769),float4(1.25,1.25,1.25,0.150385),float4(0.,0.,0.,1.44355e-7),float4(1.,743.472,1.,1.),float4(1.,208.149,1.,1.),float4(1.,91.1217,1.,1.),float4(1.,58.4018,1.,1.),float4(1.,34.4204,1.,1.),float4(1.,17.9335,1.,1.),float4(1.,7.69708,1.,1.),float4(1.,2.46724,1.,1.),float4(1.,1.00001,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.0460156,14837.9,1.00898,1.),float4(0.56902,36.8619,1.11152,1.),float4(0.941999,3.79357,1.48711,1.),float4(1.20141,2.38053,1.77519,1.),float4(1.36807,1.52549,1.96885,1.),float4(1.46281,1.09417,2.09124,1.),float4(1.50644,0.952324,2.16108,1.),float4(1.51979,0.965685,2.1926,1.),float4(1.52116,1.,2.2,1.)};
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
static const int4 TI[1]={int4(832,96,96,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 [branch] switch(i.id){case 0:{t.x=0;k0=uv*float2(1.897,0.4)+float2(0.032,-0.344)*inf.y+float2(0.,d.y);break;}
case 1:{t.x=0;k0=uv*float2(0.9,0.5)+float2(0.,-0.52054)*inf.y+float2(0.,d.x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(i.id){case 0:{float n=s.x;float b=1.*bord(float4(0.,0.4,0.,0.25),float4(0.,0.18,0.,1.3),uv);float a=smoothstep(0.,0.99158,saturate(n*b));a=saturate(a*2.);R=float4(lerp(float3(0.020834,0.0002422,0.00019065),float3(0.002604,0.000030273,0.00002383),smoothstep(0.7,1.5652,1.-n))*c.rgb*2.,saturate(a*b*0.764*saturate(c.a)));break;}
case 1:{float n=s.x;float b=1.*bord(float4(0.,0.4,0.,0.25),float4(0.,0.18,0.,1.3),uv);float a=smoothstep(0.,0.5,saturate(n*b)-saturate(d.z));a=saturate(a*2.);R=float4(lerp(float3(0.13543,0.0018413,0.00069319),float3(0.0061554,0.000083689,0.000031507),smoothstep(0.7,1.7,1.-n))*c.rgb*2.,saturate(a*b*0.9*saturate(c.a)));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 return float4(ecran(R.rgb),R.a);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
