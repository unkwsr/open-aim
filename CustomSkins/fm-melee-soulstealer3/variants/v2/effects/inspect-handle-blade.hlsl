cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;};
static const float4 ENT[84]={float4(0.25,0.2,131328.,0.),float4(-2.22045e-16,-1.,-1.22465e-16,0.),float4(1.,-2.22045e-16,-1.22465e-16,0.),float4(1.22465e-16,-1.22465e-16,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.740521),float4(0.55,0.1,131840.,0.),float4(-2.22045e-16,1.,-2.46519e-32,0.),float4(1.,2.22045e-16,1.22465e-16,0.),float4(1.22465e-16,0.,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.361416),float4(3.3,0.6,132096.,0.),float4(-2.22045e-16,1.,-2.46519e-32,0.),float4(1.,2.22045e-16,1.22465e-16,0.),float4(1.22465e-16,0.,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.361416),float4(0.75,0.2,131328.,0.),float4(-2.22045e-16,-1.,-1.22465e-16,0.),float4(1.,-2.22045e-16,-1.22465e-16,0.),float4(1.22465e-16,-1.22465e-16,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.740521),float4(1.6,0.55,131328.,0.),float4(-2.22045e-16,-1.,-1.22465e-16,0.),float4(1.,-2.22045e-16,-1.22465e-16,0.),float4(1.22465e-16,-1.22465e-16,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.740521),float4(2.3,0.45,131840.,0.),float4(-2.22045e-16,1.,-2.46519e-32,0.),float4(1.,2.22045e-16,1.22465e-16,0.),float4(1.22465e-16,0.,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.361416),float4(2.8,0.55,131328.,0.),float4(-2.22045e-16,-1.,-1.22465e-16,0.),float4(1.,-2.22045e-16,-1.22465e-16,0.),float4(1.22465e-16,-1.22465e-16,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.740521),float4(4.17,0.3,132613.,0.),float4(3.55271e-16,1.6,0.,0.),float4(-3.55271e-16,7.88861e-32,2.5,-28.9677),float4(1.6,-3.55271e-16,5.55112e-16,-2.22045e-15),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.250239),float4(4.18,0.19,132615.,0.),float4(4.44089e-16,1.4,0.,0.),float4(-4.44089e-16,6.90253e-32,1.4,-18.9677),float4(2.,-3.10862e-16,3.10862e-16,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.558641),float4(4.2,0.26,657672.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,14.0323),float4(0.,0.,0.,7.32747e-15),float4(0.,0.,0.,3.),float4(0.,0.,0.,4.),float4(0.,0.840306,0.,0.838195),float4(4.2,0.5,855051.,0.),float4(3.10862e-16,-1.4,0.,0.),float4(3.10862e-16,6.90253e-32,1.4,-18.9677),float4(-1.4,-3.10862e-16,3.10862e-16,0.),float4(0.,0.,0.,4.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.982823),float4(4.1,0.42,1052430.,0.),float4(3.10862e-16,-1.4,0.,0.),float4(3.10862e-16,6.90253e-32,1.4,-18.9677),float4(-1.4,-3.10862e-16,3.10862e-16,0.),float4(0.,0.,0.,5.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.775858)};
static const float4 CB[153]={float4(100.,100.,100.,0.00620685),float4(100.,100.,100.,0.887746),float4(100.,100.,100.,0.902587),float4(100.,100.,100.,0.902506),float4(100.,100.,100.,0.902536),float4(100.,100.,100.,0.902581),float4(100.,100.,100.,0.902544),float4(100.,100.,100.,0.838369),float4(100.,100.,100.,0.000993982),float4(1.,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.016129,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.00488947,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.00488947,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.,1.,1.,10.),float4(1.92348,1.,1.,1.),float4(1.5251,1.,1.,1.),float4(1.17558,1.,1.,1.),float4(0.9056,1.,1.,1.),float4(0.693762,1.,1.,1.),float4(0.518675,1.,1.,1.),float4(0.358947,1.,1.,1.),float4(0.193186,1.,1.,1.),float4(1.03377e-7,1.,1.,1.),float4(10.,10.,10.,1.),float4(10.,10.,10.,1.),float4(88.2892,88.2892,88.2892,1.),float4(54.6252,54.6252,54.6252,1.),float4(20.9611,20.9611,20.9611,1.),float4(13.5189,13.5189,13.5189,1.),float4(9.85601,9.85601,9.85601,1.),float4(6.19309,6.19309,6.19309,1.),float4(2.53016,2.53016,2.53016,1.),float4(1.,1.,1.,0.),float4(0.8875,0.8875,0.8875,0.244443),float4(0.775,0.775,0.775,0.508635),float4(0.6625,0.6625,0.6625,0.520767),float4(0.55,0.55,0.55,0.492346),float4(0.4375,0.4375,0.4375,0.375),float4(0.325,0.325,0.325,0.25),float4(0.2125,0.2125,0.2125,0.125),float4(0.1,0.1,0.1,1.07365e-7),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.969231,1.,1.,1.),float4(0.815385,1.,1.,1.),float4(0.661538,1.,1.,1.),float4(0.507692,1.,1.,1.),float4(0.353846,1.,1.,1.),float4(0.2,1.,1.,1.),float4(0.5,1.,1.,0.),float4(0.542398,1.,1.,0.),float4(0.645963,1.,1.,0.),float4(0.776691,1.,1.,0.),float4(0.900513,1.,1.,0.),float4(0.983403,1.,1.,0.),float4(1.0051,0.921574,0.921574,0.),float4(0.879573,0.37707,0.37707,0.),float4(0.1,0.,0.,0.),float4(50.,50.,50.,2.5),float4(2.52527,2.52527,2.52527,2.5),float4(0.277529,0.277529,0.277529,2.5),float4(0.27245,0.27245,0.27245,2.5),float4(0.267371,0.267371,0.267371,2.5),float4(0.242209,0.242209,0.242209,2.5),float4(0.197077,0.197077,0.197077,2.5),float4(0.117761,0.117761,0.117761,2.5),float4(0.,0.,0.,2.5),float4(1.78361,1.,1.,1.),float4(1.00032,1.,1.,1.),float4(0.479132,1.,1.,1.),float4(0.102801,1.,1.,1.),float4(-0.212806,1.,1.,1.),float4(-0.475573,1.,1.,1.),float4(-0.679962,1.,1.,1.),float4(-0.829626,1.,1.,1.),float4(-0.927552,1.,1.,1.),float4(1.,1.,0.774972,0.),float4(1.01203,1.,0.812648,0.),float4(1.02406,1.,0.850324,0.),float4(1.03609,1.,0.888,0.),float4(1.04812,1.,0.925677,0.),float4(1.06016,1.,0.963353,0.),float4(1.07219,1.,1.00103,0.),float4(1.08422,1.,1.03871,0.),float4(1.09625,1.,1.07638,0.),float4(1.,1.,1.,2.5),float4(1.7889,1.7889,1.7889,2.5),float4(0.733392,0.733392,0.733392,2.5),float4(0.1643,0.1643,0.1643,2.5),float4(0.100162,0.100162,0.100162,2.5),float4(0.0272992,0.0272992,0.0272992,2.5),float4(0.,0.,0.,2.5),float4(0.,0.,0.,2.5),float4(0.,0.,0.,2.5),float4(1.85583,1.,1.,1.),float4(1.45541,1.,1.,1.),float4(1.05398,1.,1.,1.),float4(0.704238,1.,1.,1.),float4(0.44702,1.,1.,1.),float4(0.279203,1.,1.,1.),float4(0.17057,1.,1.,1.),float4(0.085114,1.,1.,1.),float4(0.0178046,1.,1.,1.),float4(1.,1.,0.898616,0.),float4(1.0191,1.,0.94626,0.),float4(1.0382,1.,0.993904,0.),float4(1.0573,1.,1.04155,0.),float4(1.07639,1.,1.08919,0.),float4(1.09549,1.,1.13684,0.),float4(1.11459,1.,1.18448,0.),float4(1.13369,1.,1.23212,0.),float4(1.15279,1.,1.27977,0.)};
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
static const float3 LT[32]={float3(0.01176,0.003922,0.003922),float3(0.01176,0.003922,0.003922),float3(0.01176,0.003922,0.003922),float3(0.2471,0.007843,0.03529),float3(0.5804,0.01569,0.07843),float3(0.5176,0.01569,0.07059),float3(0.4549,0.01176,0.06275),float3(0.3882,0.01176,0.0549),float3(0.3294,0.01176,0.04706),float3(0.2667,0.007843,0.03922),float3(0.2039,0.007843,0.03137),float3(0.1373,0.003922,0.02353),float3(0.1373,0.003922,0.02353),float3(0.2431,0.003922,0.02353),float3(0.3529,0.003922,0.02745),float3(0.4627,0.003922,0.03137),float3(0.5686,0.003922,0.03529),float3(0.6745,0,0.03922),float3(0.7843,0,0.04314),float3(0.8941,0,0.04706),float3(1,0,0.05098),float3(0.9176,0,0.04706),float3(0.8353,0,0.04314),float3(0.749,0,0.03529),float3(0.6706,0,0.03137),float3(0.5922,0,0.02745),float3(0.5059,0,0.02353),float3(0.4196,0,0.01961),float3(0.3412,0,0.01569),float3(0.2627,0,0.01176),float3(0.1765,0,0.007843),float3(0.09412,0,0.003922)};
float3 LU(float x){x=saturate(x*2.)*31.;int i=min((int)x,30);return lerp(LT[i],LT[i+1],x-i);}
float3 HU(float x){float3 c=LU(x);return c/max(max(c.r,max(c.g,c.b)),1e-3);}
float3 PR(float x){return pow(LU(x),2.);}
float un(float y){return smoothstep(0.,.02,y)*(1.-smoothstep(.98,1.,y));}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),.3);return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
Texture2D<float4> ATL:register(t4);
static const int4 TI[5]={int4(3008,96,96,2),int4(2304,32,32,2),int4(64,96,96,2),int4(2944,32,32,2),int4(2368,96,96,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 [branch] switch(i.id){case 0:{t.x=0;k0=uv*float2(1.5,0.4)+float2(-0.2,-3.5801)*inf.y+float2(0.,d.x);break;}
case 1:{float2 q=uv*float2(1.,0.5)+float2(0.,d.x-1.);t.x=2;k0=uv*float2(1.,2.)+float2(-1.,0.2)*inf.y;t.y=1;k1=q;break;}
case 2:{float2 q=uv*float2(1.,0.5)+float2(0.,d.x-1.);t.x=2;k0=uv*float2(1.,2.)+float2(-1.,0.2)*inf.y;t.y=1;k1=q;break;}
case 3:{t.x=3;k0=uv;break;}
case 4:{float2 q=uv*float2(2.,0.5)+float2(0.,d.x-1.);t.x=4;k0=uv*float2(2.,1.)+float2(1.,0.)*inf.y;t.y=1;k1=q;break;}
case 5:{float2 q=uv*float2(1.2,0.5)+float2(0.,d.x-1.);t.x=4;k0=uv*float2(1.,1.)+float2(1.,0.)*inf.y;t.y=1;k1=q;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(i.id){case 0:{float n=s.x;float b=bord(float4(0.,.03,0.,.7),float4(0.,.15,0.,.5),uv);float a=saturate(smoothstep(.02,.7,n*b)*2.);R=float4(pow(HU(.1),1.5-.6*n)*(.35+.8*n),saturate(a*b*1.5*saturate(c.a)));break;}
case 1:{float2 q=uv*float2(1.,0.5)+float2(0.,d.x-1.);float n=pow(saturate(s.x),0.8);float a=s.y;R=float4(lerp(float3(0.03125,0.000040375,0.0018868),float3(0.013121,0.000016952,0.00079219),saturate(n))*c.rgb*(.1+n),smoothstep(.2,.85,a*c.a*saturate(n*1.8))*bord(float4(0.,0.5,0.,0.5),float4(0.,0.,0.,0.),uv));break;}
case 2:{float2 q=uv*float2(1.,0.5)+float2(0.,d.x-1.);float n=pow(saturate(s.x),0.8);float a=s.y;R=float4(lerp(float3(0.03125,0.000040375,0.0018868),float3(0.013121,0.000016952,0.00079219),saturate(n))*c.rgb*(.1+n),smoothstep(.2,.85,a*c.a*saturate(n*1.8))*bord(float4(0.,0.5,0.,0.5),float4(0.,0.,0.,0.),uv));break;}
case 3:{float a=s.x;R=float4(lerp(float3(0.00625,0.000008075,0.00037736),float3(0.05,0.0000646,0.0030189),a)*c.rgb,saturate(a*c.a));break;}
case 4:{float2 q=uv*float2(2.,0.5)+float2(0.,d.x-1.);float n=pow(saturate(s.x),2.);float a=s.y;R=float4(lerp(float3(0.034287,0.00031899,0.0020572),float3(0.12001,0.0011165,0.0072003),saturate(n))*c.rgb*(.1+n),smoothstep(.2,.85,a*c.a*saturate(n*1.8))*bord(float4(0.,0.2,0.,0.2),float4(0.,0.,0.,0.),uv));break;}
case 5:{float2 q=uv*float2(1.2,0.5)+float2(0.,d.x-1.);float n=pow(saturate(s.x),1.8);float a=s.y;R=float4(lerp(float3(0.31179,0.000070351,0.018717),float3(0.32489,0.000073307,0.019503),saturate(n))*c.rgb*(.1+n),smoothstep(.2,.85,a*c.a*saturate(n*1.8))*bord(float4(0.,0.2,0.,0.2),float4(0.,0.,0.,0.),uv));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 return float4(ecran(R.rgb),R.a);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
