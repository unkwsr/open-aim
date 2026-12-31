cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[175]={float4(-0.0001,1.5,131328.,0.),float4(0.329062,0.254745,0.27717,-8.59119e-7),float4(0.28127,0.0783063,-0.4059,13.4582),float4(-0.250211,0.423052,-0.0917694,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0274171,0.,0.,0.723495),float4(-0.0417667,1.5,131328.,0.),float4(0.284675,0.0512349,0.407842,-8.59119e-7),float4(0.111857,-0.487035,-0.0168928,13.4582),float4(0.395535,0.100858,-0.288755,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0694184,0.,0.,0.495833),float4(-0.0834333,1.5,131328.,0.),float4(-0.184648,-0.14657,0.440934,-8.59119e-7),float4(0.207493,0.39853,0.219365,13.4582),float4(-0.415755,0.263991,-0.086351,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.00746004,0.,0.,0.286962),float4(-0.1251,1.5,131328.,0.),float4(-0.0670591,-0.27513,0.412076,-8.59119e-7),float4(-0.296905,-0.310595,-0.255691,13.4582),float4(0.396674,-0.278988,-0.121719,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.160525,0.,0.,0.248409),float4(-0.166767,1.5,131328.,0.),float4(-0.235256,-0.197005,0.39477,-8.59119e-7),float4(-0.227506,0.437486,0.0827444,13.4582),float4(-0.378015,-0.140693,-0.295483,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.128153,0.,0.,0.892917),float4(-0.208433,1.5,131328.,0.),float4(0.136442,-0.480738,-0.0165562,-8.59119e-7),float4(0.468345,0.136692,-0.109399,13.4582),float4(0.109711,0.0143452,0.487604,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.180764,0.,0.,0.411413),float4(-0.2501,1.5,131328.,0.),float4(0.253251,-0.392923,0.177413,-8.59119e-7),float4(0.413447,0.279659,0.0291912,13.4582),float4(-0.12217,0.131917,0.466554,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0672567,0.,0.,0.67078),float4(-0.291767,1.5,131328.,0.),float4(0.123234,-0.48447,0.0101068,-8.59119e-7),float4(0.481584,0.12129,-0.0580173,13.4582),float4(0.0537636,0.024034,0.49652,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.180226,0.,0.,0.853994),float4(-0.333433,1.5,131328.,0.),float4(-0.246608,0.0903659,-0.425463,-8.59119e-7),float4(0.212605,-0.401637,-0.208536,13.4582),float4(-0.379452,-0.283764,0.159669,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.107779,0.,0.,0.0428837),float4(-0.3751,1.5,131328.,0.),float4(-0.0183038,-0.259826,0.426797,-8.59119e-7),float4(0.498539,-0.0381547,-0.0018473,13.4582),float4(0.0335286,0.425482,0.260463,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0320178,0.,0.,0.700641),float4(-0.416767,1.5,131328.,0.),float4(0.0415352,-0.387333,0.313446,-8.59119e-7),float4(0.49777,0.0181413,-0.0435426,13.4582),float4(0.0223583,0.315665,0.387112,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.139363,0.,0.,0.678118),float4(-0.458433,1.5,131328.,0.),float4(-0.262709,-0.276152,0.32361,-8.59119e-7),float4(0.226027,0.231615,0.381138,13.4582),float4(-0.36041,0.346547,0.00314113,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.0498514,0.,0.,0.823131),float4(-0.5001,1.5,131328.,0.),float4(0.496572,0.0135619,0.056857,-8.59119e-7),float4(0.0316727,-0.471197,-0.164226,13.4582),float4(0.0491273,0.166702,-0.468825,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.049521,0.,0.,0.0603442),float4(-0.541767,1.5,131328.,0.),float4(0.0873182,-0.488702,-0.0595446,-8.59119e-7),float4(-0.491632,-0.0833685,-0.0367125,13.4582),float4(0.0259547,0.0649593,-0.495082,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.154245,0.,0.,0.239769),float4(-0.583433,1.5,131328.,0.),float4(-0.216477,0.446189,-0.0636655,-8.59119e-7),float4(0.0789398,0.107071,0.481979,13.4582),float4(0.443741,0.198623,-0.116801,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.111728,0.,0.,0.151424),float4(-0.6251,1.5,131328.,0.),float4(-0.15127,0.266663,0.394979,-8.59119e-7),float4(-0.397429,-0.299276,0.0498422,13.4582),float4(0.262997,-0.298873,0.302502,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.126439,0.,0.,0.231385),float4(-0.666767,1.5,131328.,0.),float4(-0.397313,0.300031,0.0460881,-8.59119e-7),float4(0.300824,0.379029,0.125864,13.4582),float4(0.0405885,0.127743,-0.481699,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.149709,0.,0.,0.621894),float4(-0.708433,1.5,131328.,0.),float4(0.382328,0.0460568,-0.318911,-8.59119e-7),float4(-0.0111712,-0.492674,-0.084544,13.4582),float4(-0.322026,0.0717723,-0.375697,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.142127,0.,0.,0.543099),float4(-0.7501,1.5,131328.,0.),float4(-0.444218,0.181069,-0.141013,-8.59119e-7),float4(0.0274591,-0.263076,-0.424308,13.4582),float4(-0.227852,-0.384714,0.223782,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.161838,0.,0.,0.888902),float4(-0.791767,1.5,131328.,0.),float4(-0.10738,0.433916,-0.224024,-8.59119e-7),float4(-0.385646,0.065365,0.311456,13.4582),float4(0.299578,0.239676,0.320638,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.00102228,0.,0.,0.717632),float4(-0.833433,1.5,131328.,0.),float4(-0.442603,0.188561,0.13619,-8.59119e-7),float4(0.0321653,0.33956,-0.365601,13.4582),float4(-0.230365,-0.314871,-0.312711,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.153112,0.,0.,0.803577),float4(-0.8751,1.5,131328.,0.),float4(0.222539,-0.197686,0.401742,-8.59119e-7),float4(0.302987,0.396796,0.0274169,13.4582),float4(-0.329659,0.231243,0.296398,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.0522568,0.,0.,0.712385),float4(-0.916767,1.5,131328.,0.),float4(-0.407033,0.155475,-0.245258,-8.59119e-7),float4(-0.142582,0.260881,0.402009,13.4582),float4(0.252971,0.397201,-0.168039,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.188699,0.,0.,0.830968),float4(-0.958433,1.5,131328.,0.),float4(0.0084915,0.363899,-0.342791,-8.59119e-7),float4(0.493313,-0.0616871,-0.0532655,13.4582),float4(-0.081058,-0.337302,-0.36008,-0.955436),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(-0.196921,0.,0.,0.30114),float4(-0.0001,1.,262403.,0.),float4(5.84125e-8,0.98,-5.84125e-8,5.77758e-8),float4(-1.16825e-7,5.84125e-8,0.98,1.04811),float4(0.98,-5.84125e-8,1.16825e-7,2.01743),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.551856)};
static const float4 CB[45]={float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,1.,0.),float4(0.625,0.625,1.,0.),float4(0.934547,0.934547,0.936909,0.),float4(0.78125,0.78125,0.78125,0.),float4(0.625,0.625,0.625,0.),float4(0.46875,0.46875,0.46875,0.),float4(0.3125,0.3125,0.3125,0.),float4(0.15625,0.15625,0.15625,0.),float4(8.33333e-8,8.33333e-8,8.33333e-8,0.),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.44681,1.44681,1.44681,0.5),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
// COUCHES V3Oblivion_EnergySphereLight_MAT|Light
static const float4 KC[8]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.0072,0.3736,0.7372,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.)};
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
