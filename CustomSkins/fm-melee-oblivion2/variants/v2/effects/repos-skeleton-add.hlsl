cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[175]={float4(-0.0001,1.5,131328.,0.),float4(0.0182034,0.173299,-0.468653,-8.59119e-7),float4(-0.474908,0.151798,0.0376857,13.4582),float4(0.155343,0.443762,0.170129,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.162127,0.,0.,0.00883112),float4(-0.0417667,1.5,131328.,0.),float4(-0.166011,-0.467499,-0.0623289,-8.59119e-7),float4(-0.449678,0.176821,-0.128545,13.4582),float4(0.142231,0.0133762,-0.479157,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0861611,0.,0.,0.390191),float4(-0.0834333,1.5,131328.,0.),float4(0.139744,-0.453339,-0.157972,-8.59119e-7),float4(-0.279263,0.0570642,-0.410799,13.4582),float4(0.390492,0.203045,-0.237253,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0943081,0.,0.,0.341344),float4(-0.1251,1.5,131328.,0.),float4(-0.112622,-0.448029,0.191275,-8.59119e-7),float4(0.480535,-0.0699255,0.11915,13.4582),float4(-0.0800151,0.210666,0.446338,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0266654,0.,0.,0.785873),float4(-0.166767,1.5,131328.,0.),float4(-0.091624,0.33771,-0.357151,-8.59119e-7),float4(-0.491526,-0.0649145,0.0647158,13.4582),float4(-0.0026582,0.362957,0.343882,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.181518,0.,0.,0.0989641),float4(-0.208433,1.5,131328.,0.),float4(-0.0950386,-0.141255,0.470122,-8.59119e-7),float4(0.489512,-0.0630509,0.080014,13.4582),float4(0.0366786,0.47547,0.150276,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0368048,0.,0.,0.113907),float4(-0.2501,1.5,131328.,0.),float4(0.429068,-0.0908352,-0.240103,-8.59119e-7),float4(0.165976,0.45492,0.124497,13.4582),float4(0.195838,-0.186538,0.420537,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.00930263,0.,0.,0.891979),float4(-0.291767,1.5,131328.,0.),float4(0.110302,0.11022,-0.475063,-8.59119e-7),float4(0.469986,0.105989,0.133714,13.4582),float4(0.130179,-0.476044,-0.080222,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0367482,0.,0.,0.506059),float4(-0.333433,1.5,131328.,0.),float4(-0.0494178,0.0922782,0.48892,-8.59119e-7),float4(0.496634,-0.0206763,0.0541,13.4582),float4(0.0302026,0.490976,-0.0896135,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.092771,0.,0.,0.692698),float4(-0.3751,1.5,131328.,0.),float4(0.400417,0.289633,0.076019,-8.59119e-7),float4(0.219414,-0.37017,0.254621,13.4582),float4(0.203773,-0.17055,-0.423544,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.00400107,0.,0.,0.0412137),float4(-0.416767,1.5,131328.,0.),float4(0.457938,-0.190998,-0.0617479,-8.59119e-7),float4(0.00932988,0.173894,-0.468694,13.4582),float4(0.200514,0.428113,0.162829,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0771045,0.,0.,0.655071),float4(-0.458433,1.5,131328.,0.),float4(-0.170779,-0.317601,0.346358,-8.59119e-7),float4(0.467974,-0.081346,0.156152,13.4582),float4(-0.0428384,0.377508,0.325042,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0637083,0.,0.,0.60893),float4(-0.5001,1.5,131328.,0.),float4(0.118597,0.266085,0.406366,-8.59119e-7),float4(0.411862,0.166663,-0.229331,13.4582),float4(-0.257496,0.38913,-0.17965,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.180235,0.,0.,0.445258),float4(-0.541767,1.5,131328.,0.),float4(0.126239,-0.155454,0.458146,-8.59119e-7),float4(0.476491,-0.0420501,-0.145562,13.4582),float4(0.0837866,0.473356,0.137528,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.00546267,0.,0.,0.866282),float4(-0.583433,1.5,131328.,0.),float4(0.17478,-0.274892,0.379324,-8.59119e-7),float4(0.299015,-0.246197,-0.316192,13.4582),float4(0.360614,0.337375,0.0783332,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0172594,0.,0.,0.309574),float4(-0.6251,1.5,131328.,0.),float4(0.254223,0.429926,0.0231183,-8.59119e-7),float4(0.429928,-0.25493,0.0131238,13.4582),float4(0.0230716,0.0132056,-0.499293,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.00508515,0.,0.,0.627211),float4(-0.666767,1.5,131328.,0.),float4(-0.452684,-0.059666,-0.203758,-8.59119e-7),float4(-0.20899,0.209801,0.402873,13.4582),float4(0.0374214,0.449915,-0.214886,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0962523,0.,0.,0.486135),float4(-0.708433,1.5,131328.,0.),float4(0.0877058,-0.386356,0.305019,-8.59119e-7),float4(0.464134,0.168113,0.0794847,13.4582),float4(-0.163974,0.269197,0.388131,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.144223,0.,0.,0.641776),float4(-0.7501,1.5,131328.,0.),float4(0.137941,-0.476511,-0.0625248,-8.59119e-7),float4(0.295741,0.032888,0.401815,13.4582),float4(-0.378826,-0.147836,0.290921,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.192123,0.,0.,0.251109),float4(-0.791767,1.5,131328.,0.),float4(0.0639375,-0.155307,-0.470948,-8.59119e-7),float4(-0.495726,-0.0324339,-0.0566055,13.4582),float4(-0.0129669,0.47416,-0.158126,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.161962,0.,0.,0.114323),float4(-0.833433,1.5,131328.,0.),float4(-0.278512,0.386737,0.151213,-8.59119e-7),float4(-0.415092,-0.264282,-0.0886207,13.4582),float4(0.01138,-0.174899,0.468274,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.109733,0.,0.,0.692211),float4(-0.8751,1.5,131328.,0.),float4(0.408506,0.0548273,-0.283049,-8.59119e-7),float4(-0.250812,0.309662,-0.301998,13.4582),float4(0.142184,0.38872,0.2805,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0648377,0.,0.,0.537091),float4(-0.916767,1.5,131328.,0.),float4(0.186502,-0.269832,-0.377369,-8.59119e-7),float4(0.311238,-0.228829,0.31744,13.4582),float4(-0.344017,-0.35331,0.08261,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.144256,0.,0.,0.533546),float4(-0.958433,1.5,131328.,0.),float4(-0.0274942,-0.494822,-0.0662942,-8.59119e-7),float4(-0.308806,0.0690253,-0.387136,13.4582),float4(0.392279,0.0196561,-0.309404,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0897091,0.,0.,0.041782),float4(-0.0001,1.,262403.,0.),float4(5.84125e-8,0.98,-5.84125e-8,5.77758e-8),float4(-1.16825e-7,5.84125e-8,0.98,1.04811),float4(0.98,-5.84125e-8,1.16825e-7,2.01743),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.344891)};
static const float4 CB[45]={float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,1.,0.),float4(0.625,0.625,1.,0.),float4(0.934547,0.934547,0.936909,0.),float4(0.78125,0.78125,0.78125,0.),float4(0.625,0.625,0.625,0.),float4(0.46875,0.46875,0.46875,0.),float4(0.3125,0.3125,0.3125,0.),float4(0.15625,0.15625,0.15625,0.),float4(8.33333e-8,8.33333e-8,8.33333e-8,0.),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.44681,0.647309,0.713933,0.5),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES V2Oblivion_EnergySphereLight_MAT1|Light
static const float4 KC[8]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.0072,0.3736,0.7372,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,0.44741,0.49345,1.)};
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
