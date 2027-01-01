cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[175]={float4(-0.0001,1.5,131328.,0.),float4(0.289321,0.384415,0.136083,-8.59119e-7),float4(-0.218573,0.287047,-0.346165,13.4582),float4(-0.344266,0.140818,0.334143,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.179099,0.,0.,0.256859),float4(-0.0417667,1.5,131328.,0.),float4(-0.163297,-0.125911,-0.4555,-8.59119e-7),float4(0.213039,0.410567,-0.189865,13.4582),float4(0.42184,-0.256087,-0.0804404,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.18418,0.,0.,0.23731),float4(-0.0834333,1.5,131328.,0.),float4(-0.36555,0.274345,0.20275,-8.59119e-7),float4(-0.151524,-0.396826,0.263761,13.4582),float4(0.305636,0.131393,0.373259,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0552493,0.,0.,0.528068),float4(-0.1251,1.5,131328.,0.),float4(-0.107016,-0.346625,0.344091,-8.59119e-7),float4(0.487787,-0.0936867,0.0573297,13.4582),float4(0.0247297,0.347957,0.35821,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.171815,0.,0.,0.755022),float4(-0.166767,1.5,131328.,0.),float4(-0.0538185,0.480584,-0.127053,-8.59119e-7),float4(0.320397,0.131245,0.360722,13.4582),float4(0.380065,-0.0425878,-0.322083,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.14097,0.,0.,0.53227),float4(-0.208433,1.5,131328.,0.),float4(0.282,0.15767,0.381596,-8.59119e-7),float4(-0.359476,0.321078,0.132989,13.4582),float4(-0.203108,-0.349355,0.294445,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0731944,0.,0.,0.0088415),float4(-0.2501,1.5,131328.,0.),float4(0.338006,-0.0937121,0.356328,-8.59119e-7),float4(0.216511,-0.34074,-0.29499,13.4582),float4(0.298119,0.353715,-0.189765,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.127955,0.,0.,0.365979),float4(-0.291767,1.5,131328.,0.),float4(0.228685,0.43386,0.097307,-8.59119e-7),float4(-0.376081,0.130361,0.302604,13.4582),float4(0.237205,-0.211593,0.385956,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.126848,0.,0.,0.214584),float4(-0.333433,1.5,131328.,0.),float4(0.331741,0.0794673,0.365558,-8.59119e-7),float4(-0.249562,0.410991,0.137132,13.4582),float4(-0.278687,-0.273443,0.312349,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0137001,0.,0.,0.0297286),float4(-0.3751,1.5,131328.,0.),float4(0.258363,0.376365,-0.203956,-8.59119e-7),float4(-0.424938,0.254279,-0.069066,13.4582),float4(0.0517353,0.209025,0.451256,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.06596,0.,0.,0.720182),float4(-0.416767,1.5,131328.,0.),float4(-0.311338,0.0675866,-0.385358,-8.59119e-7),float4(-0.351397,0.168219,0.313404,13.4582),float4(0.172013,0.465977,-0.0572465,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.151611,0.,0.,0.582875),float4(-0.458433,1.5,131328.,0.),float4(0.32916,0.333895,-0.173688,-8.59119e-7),float4(0.219776,0.0167978,0.448795,13.4582),float4(0.305536,-0.371795,-0.135706,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.193754,0.,0.,0.873035),float4(-0.5001,1.5,131328.,0.),float4(-0.336523,0.166131,-0.330383,-8.59119e-7),float4(0.325338,0.345371,-0.157716,13.4582),float4(0.175806,-0.321122,-0.340547,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0420029,0.,0.,0.546592),float4(-0.541767,1.5,131328.,0.),float4(0.407625,-0.207297,0.202163,-8.59119e-7),float4(-0.0651359,-0.405792,-0.284763,13.4582),float4(0.282134,0.205817,-0.357827,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.115842,0.,0.,0.426627),float4(-0.583433,1.5,131328.,0.),float4(-0.310001,0.376307,0.110871,-8.59119e-7),float4(-0.318202,-0.323845,0.209456,13.4582),float4(0.22945,0.0593043,0.440268,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0105325,0.,0.,0.510484),float4(-0.6251,1.5,131328.,0.),float4(0.413192,-0.128394,0.250575,-8.59119e-7),float4(-0.196718,-0.450003,0.0938027,13.4582),float4(0.201432,-0.176102,-0.42239,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.142926,0.,0.,0.0800298),float4(-0.666767,1.5,131328.,0.),float4(-0.249919,0.383315,-0.20152,-8.59119e-7),float4(0.432348,0.207517,-0.141463,13.4582),float4(-0.0248123,-0.244962,-0.435176,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.192669,0.,0.,0.368012),float4(-0.708433,1.5,131328.,0.),float4(-0.132047,-0.0989064,-0.471997,-8.59119e-7),float4(0.385126,-0.316158,-0.0414935,13.4582),float4(-0.290243,-0.374515,0.159679,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0184112,0.,0.,0.436301),float4(-0.7501,1.5,131328.,0.),float4(-0.000873091,0.385062,0.318946,-8.59119e-7),float4(0.499993,-0.000879464,0.00243047,13.4582),float4(0.00243277,0.318946,-0.385055,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.127079,0.,0.,0.786537),float4(-0.791767,1.5,131328.,0.),float4(0.164485,-0.205312,0.425196,-8.59119e-7),float4(-0.383723,0.204245,0.247064,13.4582),float4(-0.275138,-0.407592,-0.0903758,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.109311,0.,0.,0.162874),float4(-0.833433,1.5,131328.,0.),float4(0.39727,-0.0853211,-0.291371,-8.59119e-7),float4(0.302856,0.145065,0.370451,13.4582),float4(0.0213209,-0.470825,0.16694,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0732793,0.,0.,0.971954),float4(-0.8751,1.5,131328.,0.),float4(-0.274014,0.14285,-0.393078,-8.59119e-7),float4(-0.411618,-0.00888008,0.283711,13.4582),float4(0.074075,0.479077,0.122465,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.181436,0.,0.,0.251255),float4(-0.916767,1.5,131328.,0.),float4(0.446839,0.00333719,0.22433,-8.59119e-7),float4(-0.223156,0.0582187,0.443635,13.4582),float4(-0.0231594,-0.496588,0.0535182,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0778271,0.,0.,0.577852),float4(-0.958433,1.5,131328.,0.),float4(-0.0669815,0.156823,0.470021,-8.59119e-7),float4(0.459439,-0.157957,0.118176,13.4582),float4(0.185552,0.447723,-0.122941,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0616179,0.,0.,0.317332),float4(-0.0001,1.,262403.,0.),float4(5.84125e-8,0.98,-5.84125e-8,5.77758e-8),float4(-1.16825e-7,5.84125e-8,0.98,1.04811),float4(0.98,-5.84125e-8,1.16825e-7,2.01743),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.137926)};
static const float4 CB[45]={float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,1.,0.),float4(0.625,0.625,1.,0.),float4(0.934547,0.934547,0.936909,0.),float4(0.78125,0.78125,0.78125,0.),float4(0.625,0.625,0.625,0.),float4(0.46875,0.46875,0.46875,0.),float4(0.3125,0.3125,0.3125,0.),float4(0.15625,0.15625,0.15625,0.),float4(8.33333e-8,8.33333e-8,8.33333e-8,0.),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(0.647309,1.44681,0.780559,0.5),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES V1Oblivion_EnergySphereLight_MAT1|Light
static const float4 KC[8]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.0072,0.3736,0.7372,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.44741,1.,0.5395,1.)};
static const int2 TP[2]={int2(0,0),int2(0,4)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[2]={int4(2624,80,80,2),int4(3024,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,1)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[4];[loop]for(int g9=0;g9<4;g9++)K9[g9]=KC[min(ko+g9,7)];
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
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);return float4(saturate(E*i.fo*1.9),1.);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
