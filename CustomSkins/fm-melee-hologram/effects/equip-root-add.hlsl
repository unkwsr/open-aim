cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[28]={float4(0.58,0.2,131328.,1.),float4(0.,0.,0.,3.),float4(0.,0.,0.,20.),float4(0.,0.,0.,-1.),float4(0.,0.,0.,0.36),float4(0.,0.,0.,1.),float4(0.,-0.05,0.,0.231022),float4(0.605,0.45,262403.,1.),float4(0.,0.,0.,-3),float4(0.,0.,0.,-20),float4(0.,0.,0.,1),float4(0.,0.,0.,1.36),float4(0.,0.,0.,28),float4(0.,0.,0.,0.257615),float4(0.58,0.5,393477.,1.),float4(0.,0.,0.,3.),float4(0.,0.,0.,20.),float4(0.,0.,0.,-1.),float4(0.,0.,0.,2.36),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.341662),float4(0.58,0.1,393479.,1.),float4(0.,0.,0.,3.),float4(0.,0.,0.,20.),float4(0.,0.,0.,-1.),float4(0.,0.,0.,3.36),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.341662)};
static const float4 CB[72]={float4(11.,2.2,55.,1.05329),float4(11.,2.2,55.,1.05329),float4(11.,2.2,55.,0.73136),float4(11.,2.2,55.,0.65239),float4(11.,2.2,55.,0.510503),float4(11.,2.2,55.,0.340009),float4(11.,2.2,55.,0.175221),float4(11.,2.2,55.,0.0504474),float4(11.,2.2,55.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.696969,1.00285,0.630196,0.),float4(0.704306,1.03101,0.900681,0.),float4(0.811054,0.908005,1.1502,0.),float4(0.964153,0.752644,1.4051,0.),float4(1.13403,0.585212,1.67064,0.),float4(1.30198,0.410778,1.92309,0.),float4(1.44932,0.234415,2.13871,0.),float4(1.55655,0.0613099,2.29257,0.),float4(1.60159,-0.102783,2.35633,0.),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(5.59175,1.1,55.,0.2),float4(0.861074,0.861074,0.861074,0.),float4(0.861834,0.861834,0.861834,0.),float4(0.841745,0.841745,0.841745,0.),float4(0.749857,0.749857,0.749857,0.),float4(0.615887,0.615887,0.615887,0.),float4(0.463761,0.463761,0.463761,0.),float4(0.317306,0.317306,0.317306,0.),float4(0.200353,0.200353,0.200353,0.),float4(0.151035,0.151035,0.151035,0.),float4(0.152502,0.03,1.5,0.210658),float4(0.152502,0.03,1.5,0.210489),float4(0.152502,0.03,1.5,0.208108),float4(0.152502,0.03,1.5,0.200933),float4(0.152502,0.03,1.5,0.186303),float4(0.152502,0.03,1.5,0.161556),float4(0.152502,0.03,1.5,0.12403),float4(0.152502,0.03,1.5,0.0710655),float4(0.152502,0.03,1.5,3.91155e-8),float4(1.51848,1.51848,1.51848,0.),float4(1.08651,1.08651,1.08651,0.),float4(0.766576,0.766576,0.766576,0.),float4(0.641627,0.641627,0.641627,0.),float4(0.502924,0.502924,0.502924,0.),float4(0.36632,0.36632,0.36632,0.),float4(0.247029,0.247029,0.247029,0.),float4(0.160896,0.160896,0.160896,0.),float4(0.123441,0.123441,0.123441,0.),float4(0.916668,0.1,5.,1.05329),float4(0.916668,0.1,5.,1.05245),float4(0.916668,0.1,5.,1.04054),float4(0.916668,0.1,5.,1.00467),float4(0.916668,0.1,5.,0.931515),float4(0.916668,0.1,5.,0.807778),float4(0.916668,0.1,5.,0.620151),float4(0.916668,0.1,5.,0.355328),float4(0.916668,0.1,5.,1.95578e-7)};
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
// COUCHES Melee_Hologram_Meleelight01_01_MI|Melee_Hologram_Meleelight01_03_MI|Melee_Hologram_Meleelight01_02_MI|Melee_Hologram_Meleelight01_02_MI
static const float4 KC[16]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.6,0.32,8.,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.81335,0.16,8.,1.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.1525,0.03,1.5,1.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.91667,0.1,5.,1.)};
static const int2 TP[4]={int2(0,0),int2(0,4),int2(0,8),int2(0,12)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(3372,80,80,2),int4(3772,80,80,2),int4(2328,80,80,2)};

float eh(float n){return frac(sin(n*12.9898)*43758.5453);}
float4 exo(float2 u,float s){float2 q=(u-.5)*2.;q.y*=-1.;float r=length(q),an=atan2(q.y,q.x),v=exp(-s/.055);float3 V=float3(0.33,0.16,0.98),M=float3(0.78,0.22,1),B=float3(1,0.84,1);
 float ray=0.;[loop] for(int i=0;i<9;i++){float a=eh(i+1.)*6.283,l=(.22+.30*eh(i+20.))*(.6+.4*saturate(s/.03));float2 e=float2(cos(a),sin(a));float x=dot(q,e),y=abs(dot(q,float2(-e.y,e.x)));ray=max(ray,smoothstep(.045,.0,y/max(1.-x/l,.02))*step(0.,x)*step(x,l));}
 float co=exp(-r*r/(.010+.012*v)),fl=exp(-abs(q.y-q.x*.18)/.010)*exp(-abs(q.x)/.22),et=saturate((co*1.3+ray+fl)*v*1.5),ha=exp(-r/.16)*v*.8;
 float ec=0.,bo=0.;[loop] for(int j=0;j<10;j++){float a=eh(j+41.)*6.283,D=(.14+.75*eh(j+60.))*(1.-exp(-s/.11));float2 p=q-float2(cos(a),sin(a)*.8)*D-float2(0.,-.5*s*s);float t=a+(eh(j+80.)-.5)*3.*s;p=float2(p.x*cos(t)+p.y*sin(t),-p.x*sin(t)+p.y*cos(t));p.x+=p.y*.5;float2 m=float2(.035+.055*eh(j+90.),.012+.014*eh(j+70.));float2 z=abs(p)/m;float x=max(z.x,z.y);float on=step(x,1.)*(1.-smoothstep(.16,.40,s+.12*eh(j+30.)));ec=max(ec,on);bo=max(bo,on*smoothstep(.55,.9,x));}
 float3 E=lerp(V,M,saturate(ec+et));E=lerp(E,B,saturate(et*1.1+bo*.75));float A=saturate(max(max(et,ha),ec*.55+bo*.45));if(A<.01)discard;return float4(E,A);}
float4 ps_main(OutV i):SV_TARGET{if(i.id==1)return exo(i.uv,i.inf.y);if(i.id==0||i.id==2||i.id==3)discard;
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,15)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 /*exo*/float L=max(R.r,max(R.g,R.b))*R.a,l=log2(max(L,1e-4));float3 E=lerp(float3(0.33,0.16,0.98),float3(0.78,0.22,1),smoothstep(-3.,.6,l));E=lerp(E,float3(1,0.84,1),smoothstep(1.,4.5,l));float A=saturate(1.-exp(-1.6*L));if(A<.01)discard;return float4(E,A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
