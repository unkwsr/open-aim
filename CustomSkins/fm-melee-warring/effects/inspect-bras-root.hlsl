Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=19968u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=19968u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[70]={float4(0.265,0.27,131328.,0.),float4(-0.0961847,0.60366,-0.414258,87.6341),float4(-0.107202,0.435665,0.563462,-24.171),float4(0.685023,0.152939,0.0300118,155.188),float4(0.,0.,0.,0.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.731695),float4(0.73,0.4,132099.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,1.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0173147),float4(0.265,0.27,131333.,0.),float4(-0.0961847,0.60366,-0.414258,87.6341),float4(-0.107202,0.435665,0.563462,-24.171),float4(0.685023,0.152939,0.0300118,155.188),float4(0.,0.,0.,2.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.52473),float4(0.73,0.4,132102.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,3.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.39642),float4(0.25,0.27,133127.,0.),float4(-0.0961847,0.60366,-0.414258,73.1109),float4(-0.107202,0.435665,0.563462,-23.3299),float4(0.685023,0.152939,0.0300118,156.925),float4(0.,0.,0.,4.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.317766),float4(0.8,0.4,133383.,0.),float4(-0.0961847,0.528894,-0.448352,75.9347),float4(-0.107202,0.435859,0.537154,-25.1111),float4(0.685023,0.142472,0.0211076,162.743),float4(0.,0.,0.,4.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.603385),float4(0.265,0.27,131338.,0.),float4(-0.0961847,0.60366,-0.414258,73.1109),float4(-0.107202,0.435665,0.563462,-23.3299),float4(0.685023,0.152939,0.0300118,156.925),float4(0.,0.,0.,5.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.1568),float4(0.265,0.27,131339.,0.),float4(-0.0961847,0.60366,-0.414258,87.6341),float4(-0.107202,0.435665,0.563462,-24.171),float4(0.685023,0.152939,0.0300118,155.188),float4(0.,0.,0.,6.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.52473),float4(0.73,0.4,132108.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,7.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.39642),float4(0.78,0.4,132106.,0.),float4(-0.0961847,0.528894,-0.448352,75.9347),float4(-0.107202,0.435859,0.537154,-25.1111),float4(0.685023,0.142472,0.0211076,162.743),float4(0.,0.,0.,5.162),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.363765)};
static const float4 CB[117]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.57591),float4(1.,1.,1.,0.82713),float4(1.,1.,1.,0.711751),float4(1.,1.,1.,0.596372),float4(1.,1.,1.,0.458898),float4(1.,1.,1.,0.305932),float4(1.,1.,1.,0.152966),float4(1.,1.,1.,8.15818e-8),float4(0.628768,0.,1.,1.),float4(0.436372,0.021052,1.,1.),float4(0.243597,0.0422693,1.,1.),float4(0.0569758,0.0556452,1.,1.),float4(-0.129476,0.0529656,1.,1.),float4(-0.315929,0.050286,1.,1.),float4(-0.506521,0.0370755,1.,1.),float4(-0.88321,0.0185378,1.,1.),float4(-1.35779,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.214796),float4(1.,1.,1.,0.442841),float4(1.,1.,1.,0.739642),float4(1.,1.,1.,0.616462),float4(1.,1.,1.,0.462346),float4(1.,1.,1.,0.308231),float4(1.,1.,1.,0.154115),float4(1.,1.,1.,0.),float4(0.918691,0.,1.,1.),float4(0.68804,0.094043,1.,1.),float4(0.393605,0.17272,1.,1.),float4(0.11726,0.236843,1.,1.),float4(-0.176301,0.270175,1.,1.),float4(-0.412936,0.281332,1.,1.),float4(-0.836466,0.279357,1.,1.),float4(-1.34077,0.22503,1.,1.),float4(-1.88844,1.28588e-7,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.833333),float4(1.,1.,1.,1.66492),float4(1.,1.,1.,2.),float4(1.,1.,1.,1.93333),float4(1.,1.,1.,1.375),float4(1.,1.,1.,0.75),float4(1.,1.,1.,0.125),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.25),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(1.,1.,1.,1.97491),float4(1.,1.,1.,1.375),float4(1.,1.,1.,0.75),float4(1.,1.,1.,0.125),float4(1.,1.,1.,0.),float4(0.525,3.,0.3,0.),float4(0.525,3.,0.3,0.495832),float4(0.525,3.,0.3,0.687522),float4(0.525,3.,0.3,0.755373),float4(0.525,3.,0.3,0.823225),float4(0.525,3.,0.3,0.891076),float4(0.525,3.,0.3,0.95736),float4(0.525,3.,0.3,0.68624),float4(0.525,3.,0.3,0.498791),float4(-0.738718,1.22398,0.,1.),float4(-0.974114,1.05703,0.228955,1.),float4(-1.16763,0.890084,0.457909,1.),float4(-1.29441,0.732797,0.686864,1.),float4(-1.39711,0.596172,0.915818,1.),float4(-1.49562,0.459547,1.00641,1.),float4(-1.57721,0.312556,0.675201,1.),float4(-1.63102,0.159661,0.34399,1.),float4(-1.68426,0.00676594,0.0127791,1.),float4(-0.738718,1.22398,0.,1.),float4(-0.974114,1.05703,0.228955,1.),float4(-1.17687,0.890085,0.457909,1.),float4(-1.32678,0.732797,0.686864,1.),float4(-1.45762,0.596172,0.915818,1.),float4(-1.58623,0.459547,1.00641,1.),float4(-1.70582,0.312556,0.675201,1.),float4(-1.8106,0.159661,0.34399,1.),float4(-1.91427,0.00676655,0.0127791,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.334849),float4(1.,1.,1.,0.588859),float4(1.,1.,1.,0.86007),float4(1.,1.,1.,1.03025),float4(1.,1.,1.,1.11234),float4(1.,1.,1.,1.11929),float4(1.,1.,1.,1.06404),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.014875),float4(1.,1.,1.,0.0206257),float4(1.,1.,1.,0.0226612),float4(1.,1.,1.,0.0246967),float4(1.,1.,1.,0.0267323),float4(1.,1.,1.,0.0287208),float4(1.,1.,1.,0.0205872),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0283265),float4(1.,1.,1.,0.0286903),float4(1.,1.,1.,0.0290541),float4(1.,1.,1.,0.0294179),float4(1.,1.,1.,0.0297817),float4(1.,1.,1.,0.025),float4(1.,1.,1.,0.0125),float4(1.,1.,1.,0.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}

float ox1(int2 p){p=((p%144)+144)%144;uint k=p.y*144+p.x;uint4 w=lgC(0u+4u*(uint)(k>>4));uint y=(k>>2)&3;uint z=y==0?w.x:y==1?w.y:y==2?w.z:w.w;return float((z>>((k&3)*8))&255u)/255.;}
float orbite(float2 q){q=q*144.-.5;int2 a=(int2)floor(q);float2 f=q-a;return lerp(lerp(ox1(a),ox1(a+int2(1,0)),f.x),lerp(ox1(a+int2(0,1)),ox1(a+1),f.x),f.y);}

float3 g_place(int g,float2 u,float t){float3 m=0;
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(0.16,1,0.26);float3 FO=float3(0.02,0.5,0.14),OR=float3(1,0.9,0.3),CL=float3(0.88,1,0.86);float b=u.x*1.9,a=1.-G_AGE,px=max(fwidth(b),1e-4),vt=smoothstep(260.,560.,G_VIT);
 float bo=smoothstep(.0,.02+px,b)*(1.-smoothstep(.045,.09+px,b)),ha=exp(-b/.12)*.55,vo=(1.-smoothstep(.35,.92,b))*(.30+.30*a);
 float o=orbite(float2(u.y*4.,b*.62+.12))*(1.-smoothstep(.7,.95,b))*(1.-smoothstep(.75,1.,G_AGE));
 float3 c=lerp(lerp(FO,COUL,saturate(.25+ha+.5*a)),COUL,bo);c=lerp(c,CL,bo*a*a*.75);c=lerp(c,OR,saturate(o*1.2)*.9);
 return float4(c,saturate(max(max(bo*1.15,ha),max(vo*.85,o*.95)))*pow(a,.6)*vt*.95);
}
OutV vs_b(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=0.0;float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;if(g==0){float tt=t;o.inf=float4((tt-v.uv.y)/0.085,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
OutV vs_droite(InV v){OutV o=vs_b(v);o.cd=1.;if(o.id>=900&&o.inf.y>.5)o.cd.xy=float2(o.inf.x,1.-o.inf.x);return o;}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
float4 ps_main(OutV i):SV_TARGET{ if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}discard;return 0.;}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
