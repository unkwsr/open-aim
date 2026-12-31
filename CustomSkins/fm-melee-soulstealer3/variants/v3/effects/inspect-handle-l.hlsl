cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;};
static const float4 ENT[63]={float4(0.15,0.45,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,0.),float4(-1.,-2.22045e-16,-2.71926e-32,0.),float4(0.,1.22465e-16,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.492594),float4(0.05,0.2,131840.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.699559),float4(0.5,0.23,132096.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.699559),float4(1.,0.6,132352.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.699559),float4(2.4,0.35,132096.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.699559),float4(3.4,0.55,132608.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.699559),float4(0.75,0.25,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,0.),float4(-1.,-2.22045e-16,-2.71926e-32,0.),float4(0.,1.22465e-16,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.492594),float4(2.8,0.4,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,0.),float4(-1.,-2.22045e-16,-2.71926e-32,0.),float4(0.,1.22465e-16,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.492594),float4(1.5,0.7,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,0.),float4(-1.,-2.22045e-16,-2.71926e-32,0.),float4(0.,1.22465e-16,-1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.492594)};
static const float4 CB[63]={float4(20.,20.,20.,0.0062073),float4(20.,20.,20.,0.887746),float4(20.,20.,20.,0.902587),float4(20.,20.,20.,0.902506),float4(20.,20.,20.,0.902536),float4(20.,20.,20.,0.90258),float4(20.,20.,20.,0.902544),float4(20.,20.,20.,0.838371),float4(20.,20.,20.,0.000995555),float4(1.,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.016129,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(0.875,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.625,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.125,1.,1.,1.),float4(0.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.0333333,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.00236219,1.,1.,1.),float4(0.375,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.00488951,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.375,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.6875,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.0625001,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(1.,1.,1.,1.)};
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
static const float3 LT[32]={float3(0.01176,0.02353,0.01961),float3(0.01176,0.02353,0.01961),float3(0.01176,0.02353,0.01961),float3(0.06667,0.1725,0.1608),float3(0.06667,0.1686,0.1647),float3(0.07843,0.1608,0.1843),float3(0.1608,0.2863,0.2706),float3(0.2353,0.4353,0.4118),float3(0.3059,0.5725,0.5529),float3(0.3686,0.7216,0.698),float3(0.2667,0.9922,0.9922),float3(0.2588,0.9529,0.949),float3(0.251,0.9176,0.9098),float3(0.2392,0.8784,0.8745),float3(0.2314,0.8431,0.8314),float3(0.2235,0.8039,0.7882),float3(0.2118,0.7647,0.749),float3(0.2039,0.7294,0.7098),float3(0.1961,0.6902,0.6706),float3(0.1882,0.651,0.6275),float3(0.1765,0.6157,0.5882),float3(0.1686,0.5804,0.549),float3(0.1608,0.5412,0.5098),float3(0.149,0.502,0.4667),float3(0.1412,0.4627,0.4275),float3(0.1333,0.4275,0.3882),float3(0.1255,0.3882,0.3451),float3(0.1137,0.349,0.3059),float3(0.1059,0.3137,0.2667),float3(0.09804,0.2784,0.2275),float3(0.08627,0.2392,0.1843),float3(0.08235,0.2078,0.1529)};
float3 LU(float x){x=saturate(x*2.)*31.;int i=min((int)x,30);return lerp(LT[i],LT[i+1],x-i);}
float3 HU(float x){float3 c=LU(x);return c/max(max(c.r,max(c.g,c.b)),1e-3);}
float3 PR(float x){return pow(LU(x),2.);}
float un(float y){return smoothstep(0.,.02,y)*(1.-smoothstep(.98,1.,y));}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),.3);return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
Texture2D<float4> ATL:register(t4);
static const int4 TI[1]={int4(3008,96,96,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 [branch] switch(i.id){case 0:{t.x=0;k0=uv*float2(1.5,0.4)+float2(-0.2,-3.5801)*inf.y+float2(0.,d.x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(i.id){case 0:{float n=s.x;float b=bord(float4(0.,.05,0.,.5),float4(0.,.15,0.,1.3),uv);float a=saturate(smoothstep(.062746,.9,n*b)*2.);R=float4(pow(HU(.1),1.4)*(.1+.75*n),saturate(a*b*1.1*saturate(c.a)));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 return float4(ecran(R.rgb),R.a);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
