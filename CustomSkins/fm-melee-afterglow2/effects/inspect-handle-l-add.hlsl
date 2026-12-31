cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[63]={float4(0.15,0.45,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,6.66134e-17),float4(-1.,-2.22045e-16,-2.71926e-32,-0.3),float4(0.,1.22465e-16,-1.,1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.649891),float4(0.05,0.2,131840.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.442926),float4(0.5,0.23,132096.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.442926),float4(1.,0.6,132352.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.442926),float4(2.4,0.35,132096.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.442926),float4(3.4,0.55,132608.,0.),float4(2.22045e-16,1.,0.,0.),float4(-1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.442926),float4(0.75,0.25,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,6.66134e-17),float4(-1.,-2.22045e-16,-2.71926e-32,-0.3),float4(0.,1.22465e-16,-1.,1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.649891),float4(2.8,0.4,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,6.66134e-17),float4(-1.,-2.22045e-16,-2.71926e-32,-0.3),float4(0.,1.22465e-16,-1.,1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.649891),float4(1.5,0.7,131328.,0.),float4(2.22045e-16,-1.,-1.22465e-16,6.66134e-17),float4(-1.,-2.22045e-16,-2.71926e-32,-0.3),float4(0.,1.22465e-16,-1.,1.3),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.649891)};
static const float4 CB[63]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.973263),float4(1.,1.,1.,0.871429),float4(1.,1.,1.,0.764286),float4(1.,1.,1.,0.657143),float4(1.,1.,1.,0.55),float4(1.,1.,1.,0.442857),float4(1.,1.,1.,0.25),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.016129,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.),float4(0.875,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.625,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.125,1.,1.,1.),float4(0.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.75,1.,1.,1.),float4(0.5,1.,1.,1.),float4(0.25,1.,1.,1.),float4(0.0333333,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.00236219,1.,1.,1.),float4(0.375,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.00488951,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.375,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.6875,1.,1.,1.),float4(0.375,1.,1.,1.),float4(0.0625001,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.,1.,1.,1.),float4(0.166667,1.,1.,1.),float4(0.583333,1.,1.,1.),float4(1.,1.,1.,1.)};
OutV vs_droite(InV v){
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
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// COUCHES Melee_Afterglow2_Knifelight_B_Mat
static const float4 KC[4]={float4(0.,1.,2.,4.),float4(1.,0.691,0.15888,3.),float4(2.5625,0.51773,50.,24.64),float4(4.8899,0.,0.,0.)};
static const int2 TP[1]={int2(0,0)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(4851,96,96,3),int4(5427,32,32,3),int4(5491,32,32,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,0)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,3)];
 [branch] switch(tp){case 0:{t.x=(int)(K9[0].x);k0=uv;t.y=(int)(K9[0].y);k1=uv;t.z=(int)(K9[0].z);k2=uv;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float st=saturate(s.x*K9[0].w),b=s.y,e=s.z;float a=saturate(b*(.35+.65*st)+e);R=float4(lerp(float3(K9[1].x,K9[1].y,K9[1].z),float3(K9[1].w,K9[2].x,K9[2].y),st*b)*c.rgb+float3(K9[2].z,K9[2].w,K9[3].x)*.12*e*c.rgb,saturate(a*c.a));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 if(i.id==0){float T=timing.x;float3 H=saturate(abs(frac(1.-(T-.1)/.6+float3(0.,2./3.,1./3.))*6.-3.)-1.);H=lerp(H*H,1.,.06);H=lerp(float3(1.,.35,.02),H,smoothstep(.03,.12,T)*(1.-smoothstep(3.95,4.15,T)));R.rgb=H*max(R.r,max(R.g,R.b));}
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);return float4(E*i.fo,1.);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
