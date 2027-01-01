cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[140]={float4(0.425,0.229203,131328.,1.),float4(0.,0.,0.,50.2287),float4(-0.969217,0.,0.,-4.7763),float4(0.24621,0.,0.,10.2206),float4(0.,-60.3703,15.3359,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.203536),float4(0.425,0.113368,131328.,1.),float4(0.,0.,0.,128.148),float4(-0.989647,0.,0.,41.324),float4(0.143522,0.,0.,10.0181),float4(0.,-97.8267,14.1872,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.648217),float4(0.425,0.133982,131328.,1.),float4(0.,0.,0.,119.735),float4(-0.982186,0.,0.,45.9404),float4(0.187914,0.,0.,9.63795),float4(0.,-97.7984,18.711,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.00767318),float4(0.425,0.217466,131328.,1.),float4(0.,0.,0.,50.9293),float4(-0.999979,0.,0.,-9.59525),float4(0.00647154,0.,0.,10.124),float4(0.,-54.1467,0.35042,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.862947),float4(0.425,0.109431,131328.,1.),float4(0.,0.,0.,140.836),float4(-0.999948,0.,0.,-28.851),float4(-0.0102197,0.,0.,9.77913),float4(0.,-97.8786,-1.00034,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.508761),float4(0.425,0.202337,131328.,1.),float4(0.,0.,0.,147.15),float4(-0.99486,0.,0.,16.6397),float4(-0.101261,0.,0.,10.1504),float4(0.,-56.0793,-5.70796,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.212787),float4(0.425,0.153427,131328.,1.),float4(0.,0.,0.,127.914),float4(-0.998259,0.,0.,-41.4825),float4(0.0589841,0.,0.,10.4241),float4(0.,-58.3382,3.44702,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.492688),float4(0.425,0.246653,131328.,1.),float4(0.,0.,0.,51.4228),float4(-0.999411,0.,0.,11.8431),float4(0.0343149,0.,0.,9.8617),float4(0.,-93.7299,3.21823,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.7817),float4(0.425,0.197284,131328.,1.),float4(0.,0.,0.,60.8959),float4(-0.99531,0.,0.,31.1588),float4(0.0967339,0.,0.,10.4472),float4(0.,-97.8402,9.50906,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.152633),float4(0.425,0.219561,131328.,1.),float4(0.,0.,0.,50.194),float4(-0.993135,0.,0.,4.39998),float4(-0.116971,0.,0.,10.041),float4(0.,-75.8473,-8.93327,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.70089),float4(0.1,0.19645,131328.,1.),float4(0.,0.,0.,56.3389),float4(-0.96829,0.,0.,-24.3661),float4(0.249829,0.,0.,55.113),float4(0.,-60.9769,15.7327,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.719129),float4(0.1,0.246089,131328.,1.),float4(0.,0.,0.,57.7999),float4(-0.9999,0.,0.,26.817),float4(-0.0141463,0.,0.,55.0606),float4(0.,-66.0271,-0.934132,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.430108),float4(0.1,0.256988,131328.,1.),float4(0.,0.,0.,131.056),float4(-0.992312,0.,0.,-39.186),float4(0.123763,0.,0.,54.8351),float4(0.,-78.9692,9.84919,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.819875),float4(0.1,0.147022,131328.,1.),float4(0.,0.,0.,149.988),float4(-0.999976,0.,0.,-1.07568),float4(-0.00699583,0.,0.,54.5053),float4(0.,-99.435,-0.695647,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.897568),float4(0.1,0.282084,131328.,1.),float4(0.,0.,0.,108.353),float4(-0.959604,0.,0.,49.2973),float4(0.281355,0.,0.,55.3617),float4(0.,-61.6595,18.0785,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.649701),float4(0.1,0.266531,131328.,1.),float4(0.,0.,0.,82.2041),float4(-0.986141,0.,0.,46.7259),float4(-0.165912,0.,0.,55.3711),float4(0.,-64.5445,-10.8592,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.393547),float4(0.1,0.232709,131328.,1.),float4(0.,0.,0.,102.043),float4(-0.995416,0.,0.,-49.9583),float4(-0.0956381,0.,0.,55.3189),float4(0.,-98.4704,-9.4609,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.494327),float4(0.1,0.298667,131328.,1.),float4(0.,0.,0.,98.3143),float4(-0.957713,0.,0.,49.9716),float4(-0.287724,0.,0.,54.5967),float4(0.,-52.0766,-15.6453,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.546295),float4(0.1,0.242499,131328.,1.),float4(0.,0.,0.,74.552),float4(-0.996976,0.,0.,-43.0395),float4(0.07771,0.,0.,55.1284),float4(0.,-90.7423,7.07298,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.378669),float4(0.1,0.221554,131328.,1.),float4(0.,0.,0.,124.136),float4(-0.993977,0.,0.,43.789),float4(-0.10959,0.,0.,54.7797),float4(0.,-82.1194,-9.05397,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.324401)};
static const float4 CB[27]={float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(16.,3.,1.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.416667,0.416667,0.416667,0.),float4(0.833333,0.833333,0.833333,0.),float4(0.892857,0.892857,0.892857,0.),float4(0.714286,0.714286,0.714286,0.),float4(0.535714,0.535714,0.535714,0.),float4(0.357143,0.357143,0.357143,0.),float4(0.178571,0.178571,0.178571,0.),float4(9.07027e-8,9.07027e-8,9.07027e-8,0.)};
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
static const float4 KC[4]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.5,0.09375,0.03125,1.)};
static const int2 TP[1]={int2(0,0)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[1]={int4(1616,80,64,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,0)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,3)];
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
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
