cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[175]={float4(-0.0001,1.5,131328.,0.),float4(-0.365415,-0.306783,-0.149518,-8.59119e-7),float4(-0.282096,0.394803,-0.120632,13.4582),float4(0.192076,-0.00380441,-0.461619,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0751092,0.,0.,0.397802),float4(-0.0417667,1.5,131328.,0.),float4(0.472572,0.156589,-0.0464311,-8.59119e-7),float4(-0.161694,0.468595,-0.065377,13.4582),float4(0.0230401,0.076806,0.493528,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0370888,0.,0.,0.831795),float4(-0.0834333,1.5,131328.,0.),float4(-0.132788,-0.132642,0.463437,-8.59119e-7),float4(0.475975,-0.112124,0.104289,13.4582),float4(0.0762585,0.468865,0.156046,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0945332,0.,0.,0.847334),float4(-0.1251,1.5,131328.,0.),float4(-0.457959,-0.159489,-0.121807,-8.59119e-7),float4(0.195347,-0.423796,-0.179546,13.4582),float4(-0.0459712,-0.212039,0.450473,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.114389,0.,0.,0.69975),float4(-0.166767,1.5,131328.,0.),float4(-0.011041,-0.355848,0.35107,-8.59119e-7),float4(-0.498544,0.0334739,0.0182505,13.4582),float4(-0.0364922,-0.349645,-0.355551,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0885062,0.,0.,0.868701),float4(-0.208433,1.5,131328.,0.),float4(-0.0915752,0.0435943,0.489605,-8.59119e-7),float4(-0.489404,-0.0544909,-0.0866857,13.4582),float4(0.0458001,-0.495106,0.0526505,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.138276,0.,0.,0.645978),float4(-0.2501,1.5,131328.,0.),float4(0.306283,0.213962,0.332281,-8.59119e-7),float4(0.384127,-0.0623128,-0.313948,13.4582),float4(-0.0929353,0.447591,-0.202548,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.196911,0.,0.,0.650544),float4(-0.291767,1.5,131328.,0.),float4(-0.191424,-0.0246436,0.461248,-8.59119e-7),float4(0.459359,-0.0625092,0.187301,13.4582),float4(0.0484329,0.495465,0.0465721,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0730209,0.,0.,0.726347),float4(-0.333433,1.5,131328.,0.),float4(-0.20393,-0.108402,0.443465,-8.59119e-7),float4(0.245524,-0.435519,0.0064464,13.4582),float4(0.384877,0.220392,0.230862,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.041075,0.,0.,0.834125),float4(-0.3751,1.5,131328.,0.),float4(0.481782,-0.00064503,0.133737,-8.59119e-7),float4(0.0445332,0.472234,-0.158151,13.4582),float4(-0.126107,0.1643,0.455085,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0448816,0.,0.,0.165426),float4(-0.416767,1.5,131328.,0.),float4(0.0289939,-0.498682,0.0218023,-8.59119e-7),float4(0.445324,0.0357078,0.224524,13.4582),float4(-0.225489,0.00639848,0.446221,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0718848,0.,0.,0.724317),float4(-0.458433,1.5,131328.,0.),float4(0.152489,-0.461088,0.118934,-8.59119e-7),float4(-0.204893,0.0491976,0.45343,13.4582),float4(-0.429844,-0.187024,-0.173943,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0486657,0.,0.,0.93465),float4(-0.5001,1.5,131328.,0.),float4(0.019708,-0.395673,-0.305049,-8.59119e-7),float4(0.49925,0.0272004,-0.00302641,13.4582),float4(0.0189898,-0.304472,0.396151,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0852678,0.,0.,0.732227),float4(-0.541767,1.5,131328.,0.),float4(-0.186974,-0.267198,0.379006,-8.59119e-7),float4(0.41313,-0.281595,0.00528473,13.4582),float4(0.210628,0.315134,0.326077,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.122011,0.,0.,0.714771),float4(-0.583433,1.5,131328.,0.),float4(0.0661254,0.430592,-0.245394,-8.59119e-7),float4(0.377454,-0.204191,-0.256583,13.4582),float4(-0.321179,-0.151316,-0.352062,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.107068,0.,0.,0.447775),float4(-0.6251,1.5,131328.,0.),float4(-0.462561,-0.117461,-0.14913,-8.59119e-7),float4(-0.188872,0.245274,0.392643,13.4582),float4(-0.0190854,0.419575,-0.271279,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.123279,0.,0.,0.941215),float4(-0.666767,1.5,131328.,0.),float4(-0.00754785,-0.29521,-0.403477,-8.59119e-7),float4(-0.499937,0.0063819,0.00468292,13.4582),float4(0.00238502,0.403498,-0.295269,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0944271,0.,0.,0.245444),float4(-0.708433,1.5,131328.,0.),float4(0.426926,-0.203457,-0.162295,-8.59119e-7),float4(0.0132547,-0.294395,0.403926,13.4582),float4(-0.259921,-0.349195,-0.245976,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0623399,0.,0.,0.874111),float4(-0.7501,1.5,131328.,0.),float4(0.0557746,0.181651,0.462485,-8.59119e-7),float4(-0.44338,-0.191876,0.128834,13.4582),float4(0.224285,-0.424484,0.139677,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.060711,0.,0.,0.135939),float4(-0.791767,1.5,131328.,0.),float4(0.111581,0.441872,0.205666,-8.59119e-7),float4(-0.470853,0.0432333,0.162568,13.4582),float4(0.125886,-0.229956,0.425762,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.153652,0.,0.,0.651363),float4(-0.833433,1.5,131328.,0.),float4(-0.166387,0.471357,-0.0117242,-8.59119e-7),float4(0.283984,0.0902585,-0.401505,13.4582),float4(-0.376389,-0.14027,-0.297751,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0345729,0.,0.,0.503314),float4(-0.8751,1.5,131328.,0.),float4(-0.175291,-0.46649,0.0407472,-8.59119e-7),float4(-0.263116,0.0621307,-0.420607,13.4582),float4(0.387354,-0.1689,-0.267263,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0870681,0.,0.,0.135689),float4(-0.916767,1.5,131328.,0.),float4(0.39538,0.304808,-0.0276881,-8.59119e-7),float4(0.298739,-0.374501,0.143191,13.4582),float4(0.0665531,-0.129773,-0.478257,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.162426,0.,0.,0.723511),float4(-0.958433,1.5,131328.,0.),float4(0.110788,0.388518,-0.294584,-8.59119e-7),float4(0.00228985,0.301675,0.398732,13.4582),float4(0.487566,-0.0896984,0.0650646,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0930997,0.,0.,0.61751),float4(-0.0001,1.,262403.,0.),float4(5.84125e-8,0.98,-5.84125e-8,5.77758e-8),float4(-1.16825e-7,5.84125e-8,0.98,1.04811),float4(0.98,-5.84125e-8,1.16825e-7,2.01743),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.848596)};
static const float4 CB[45]={float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,1.,0.),float4(0.625,0.625,1.,0.),float4(0.934547,0.934547,0.936909,0.),float4(0.78125,0.78125,0.78125,0.),float4(0.625,0.625,0.625,0.),float4(0.46875,0.46875,0.46875,0.),float4(0.3125,0.3125,0.3125,0.),float4(0.15625,0.15625,0.15625,0.),float4(8.33333e-8,8.33333e-8,8.33333e-8,0.),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(0.647309,1.44681,1.,0.5),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES Oblivion_EnergySphereLight_MAT|Light
static const float4 KC[8]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.0072,0.3736,0.7372,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.44741,1.,0.69118,1.)};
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
