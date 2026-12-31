cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[28]={float4(0.,0.,131328.,0.),float4(0.3,0.,0.,0.2),float4(0.,-0.0784591,0.996917,-6.34905),float4(0.,-0.996917,-0.0784591,4.53795),float4(0.,0.,0.,0.),float4(0.,0.,0.,10.),float4(0.,0.,0.,0.3292),float4(0.,0.,131331.,0.),float4(0.69,0.,0.,0.),float4(0.,2.22045e-16,1.,-67.4),float4(0.,-1.,2.22045e-16,3.53784),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.952775),float4(0.,0.,131332.,0.),float4(-1.88372,3.08407,0.94918,1.),float4(0.,-9.51057,0.309017,10.8165),float4(29.9408,0.194033,0.0597173,9.64673),float4(0.,0.,0.,2.585),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.821836),float4(0.,0.,131332.,0.),float4(1.88372,3.08407,-0.94918,-1.),float4(1.04083e-16,9.51057,0.309017,10.8265),float4(29.9408,-0.194033,0.0597173,9.64673),float4(0.,0.,0.,2.585),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.440749)};
static const float4 CB[45]={float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(3.,3.,3.,1.),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.5)};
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
// COUCHES MI_Scythe_Coven_IdleSmoke_Wraith|Coven_Melee_Cracks_MI_Blade|Coven_GenGlow_MI
static const float4 KC[8]={float4(0.,1.6,0.,2.9),float4(1.3,0.,1.,0.),float4(1.,2.1,9.,1.1),float4(1.4,0.,0.,0.),float4(2.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.)};
static const int2 TP[3]={int2(0,0),int2(1,2),int2(2,4)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[3]={int4(3308,64,64,2),int4(4220,64,64,3),int4(4476,80,80,2)};
static const float4 PA[32]={float4(0.,0.,0.,0.),float4(0.0022663,0.00030353,0.003839,0.),float4(0.005991,0.00030353,0.0044171,0.),float4(0.012565,0.,0.0010927,0.),float4(0.07272,0.,0.00060705,0.),float4(0.216,0.,0.00050588,0.),float4(0.44978,0.,0.00030353,0.),float4(0.78835,0.,0.,0.),float4(1.,0.0044835,0.0047802,0.),float4(1.,0.023987,0.026061,0.),float4(1.,0.066655,0.072302,0.),float4(1.,0.13677,0.1457,0.),float4(1.,0.23382,0.25339,0.),float4(1.,0.36726,0.39297,0.),float4(1.,0.53418,0.57504,0.),float4(1.,0.73791,0.7991,0.),float4(0.004,0.,0.01,0.),float4(0.0099048,0.00019048,0.022381,0.),float4(0.01581,0.00038095,0.034762,0.),float4(0.021714,0.00057143,0.047143,0.),float4(0.027619,0.0007619,0.059524,0.),float4(0.033524,0.00095238,0.071905,0.),float4(0.112,0.0024,0.108,0.),float4(0.21467,0.0042667,0.152,0.),float4(0.31733,0.0061333,0.196,0.),float4(0.42,0.008,0.24,0.),float4(0.78,0.022,0.26667,0.),float4(1.14,0.036,0.29333,0.),float4(1.5,0.05,0.32,0.),float4(1.8667,0.28333,0.53,0.),float4(2.2333,0.51667,0.74,0.),float4(2.6,0.75,0.95,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
#define P1(x) pal(1,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,2)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,7)];
 [branch] switch(tp){case 0:{t.x=(int)(K9[0].x);k0=uv*float2(K9[0].y,.8)+inf.y*float2(.1,-.34);t.y=(int)(K9[0].z);k1=uv*float2(K9[0].w,K9[1].x)+inf.y*float2(-.05,-.5);break;}
case 1:{t.x=(int)(K9[0].x);k0=uv;break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float a=s.x,e=s.y;float n=saturate(a*a*.6+e*e*.5);float fil=smoothstep(.2,.0,uv.y);float t=saturate(.12+.95*fil*(.55+.6*n)+.55*smoothstep(.62,.95,n)*smoothstep(.75,.1,uv.y));float o=smoothstep(.95-.75*n,.35-.3*n,uv.y)*smoothstep(K9[1].y,.08,uv.x)*smoothstep(K9[1].z,.86,uv.x);R=float4(P1(t),saturate(o*.96*c.a));break;}
case 1:{float a=s.x;float p=.75+.25*sin(inf.y*K9[0].y+uv.y*K9[0].z);R=float4(P0(.55+.35*a)*(K9[0].w+.9*p),saturate(a*K9[1].x*p*c.a));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
