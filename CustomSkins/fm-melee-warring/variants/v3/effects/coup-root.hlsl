Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=19968u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=19968u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[21]={float4(0.15,0.30,131328.,32.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,0.225),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.847502),float4(0.2,0.16,132099.,32.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.086771),float4(0.2,0.12,132101.,32.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,2.225),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.086771)};
static const float4 CB[54]={float4(0.,0.239583,0.575001,0.),float4(0.,0.239583,0.575001,1.875),float4(0.,0.239583,0.575001,2.80364),float4(0.,0.239583,0.575001,2.34375),float4(0.,0.239583,0.575001,1.875),float4(0.,0.239583,0.575001,1.40625),float4(0.,0.239583,0.575001,0.9375),float4(0.,0.239583,0.575001,0.46875),float4(0.,0.239583,0.575001,2.5e-7),float4(-2.,1.,1.,1.),float4(-1.7125,1.,1.,1.),float4(-1.425,1.,1.,1.),float4(-1.1375,1.,1.,1.),float4(-0.85,1.,1.,1.),float4(-0.5625,1.,1.,1.),float4(-0.275,1.,1.,1.),float4(0.0125,1.,1.,1.),float4(0.3,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.5,0.5,0.5,1.),float4(0.5,0.5,0.5,1.),float4(0.5,0.5,0.5,0.9375),float4(0.5,0.5,0.5,0.78125),float4(0.5,0.5,0.5,0.625),float4(0.5,0.5,0.5,0.46875),float4(0.5,0.5,0.5,0.3125),float4(0.5,0.5,0.5,0.15625),float4(0.5,0.5,0.5,0.),float4(0.,1.,1.,1.),float4(0.0375,1.,1.,1.),float4(0.075,1.,1.,1.),float4(0.1125,1.,1.,1.),float4(0.15,1.,1.,1.),float4(0.1875,1.,1.,1.),float4(0.225,1.,1.,1.),float4(0.2625,1.,1.,1.),float4(0.3,1.,1.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,1.),float4(6.66668,50.2222,100.,0.833333),float4(6.66668,50.2222,100.,0.416667),float4(6.66668,50.2222,100.,1e-8)};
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

float3 g_place(int g,float2 u,float t){float3 m=0;float3 c0=float3(2.6,0,lerp(15.,25.,saturate((t-.055)/.075))),ax=float3(-.2,0,.98);m=c0+ax*u.y*15.+g_cote(c0,ax)*u.x*8.;G_AVANT=2.;
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(0.14,0.74,1);float3 FO=float3(0.02,0.32,0.52),OR=float3(1,0.88,0.52),CL=float3(0.88,0.98,1);if(g==0){float r=length(u);float s0=exp(-r*r/.05),fl=exp(-abs(u.x)/.05)*exp(-abs(u.y)/.35)+exp(-abs(u.y)/.05)*exp(-abs(u.x)/.35);float k=smoothstep(.045,.07,t)*(1.-smoothstep(.11,.14,t));return float4(lerp(CL,1.,.8),saturate(s0*1.3+fl*.6)*k*smoothstep(1.,.7,r));}if(g<50){float s=t-.195,a=u.x,w=u.y*1.;float w2=max(fwidth(w),1e-4),e=min(frac(w),1.-frac(w)),av=smoothstep(-.02,.0,a-1.+saturate(s/.035)*1.1),re=smoothstep(-.05,.30,a-saturate((s-.14)/.11)),fi=1.-smoothstep(.19,.25,s);if(s<0.)discard;
 float bo=1.-smoothstep(.0,.035+w2,e),o=orbite(float2(a*.9+.1,w*1.+.2))*smoothstep(.05,.075,s)*(1.-smoothstep(.17,.22,s)),ap=smoothstep(.40,.88,a)*smoothstep(.05,.08,s),st=.75+.25*g_n(float2(w*22.,a*3.));
 float3 c=lerp(FO,COUL,saturate(.15+.55*a*a+.6*bo+.55*a*smoothstep(.05,.08,s)));c=lerp(c,OR,saturate(o*1.3)*.8);c=lerp(c,CL,ap*ap);c=lerp(c,1.,smoothstep(.55,.88,a)*smoothstep(.055,.085,s)*.95);
 return float4(c,saturate(max(max(lerp(.86,.70*st,smoothstep(.05,.10,s))*smoothstep(0.,.25,a),bo*.8),max(o*.85,ap)))*av*re*fi);}float s=t-.0,a=u.x,w=u.y*1.;float w2=max(fwidth(w),1e-4),e=min(frac(w),1.-frac(w)),av=smoothstep(-.02,.0,a-1.+saturate(s/.035)*1.1),re=smoothstep(-.05,.30,a-saturate((s-.14)/.11)),fi=1.-smoothstep(.19,.25,s);if(s<0.)discard;
 float bo=1.-smoothstep(.0,.035+w2,e),o=orbite(float2(a*.9+.1,w*1.+.2))*smoothstep(.05,.075,s)*(1.-smoothstep(.17,.22,s)),ap=smoothstep(.40,.88,a)*smoothstep(.05,.08,s),st=.75+.25*g_n(float2(w*22.,a*3.));
 float3 c=lerp(FO,COUL,saturate(.15+.55*a*a+.6*bo+.55*a*smoothstep(.05,.08,s)));c=lerp(c,OR,saturate(o*1.3)*.8);c=lerp(c,CL,ap*ap);c=lerp(c,1.,smoothstep(.55,.88,a)*smoothstep(.055,.085,s)*.95);
 return float4(c,saturate(max(max(lerp(.86,.70*st,smoothstep(.05,.10,s))*smoothstep(0.,.25,a),bo*.8),max(o*.85,ap)))*av*re*fi);
}
OutV vs_b(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=(g<1?16.0:0.);float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;if(g==1){r=4.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/1.,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.inf=float4(0.,1.,0.,t);o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}if(g==2){r=8.;if(abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}float tt=t;o.inf=float4((tt-v.uv.y)/1.,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.inf=float4(0.,1.,0.,t);o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
// COUCHES Melee_Warring_Attack_03_Inst1|Melee_Warring_HuaWen_01_MI4|Melee_Warring_Attack_03Light_Inst1
static const float4 KC[12]={float4(0.,0.,1.,1.),float4(0.,1.5,1.,0.),float4(1.,0.,1.,0.),float4(1.,0.,1.,1.),float4(0.,0.8,0.8,2.),float4(0.,0.,2.,6.),float4(1.,6.,1.6,1.372),float4(5.686,10.,5.,3.9425),float4(0.54688,0.,0.,0.),float4(0.,0.,1.,1.),float4(0.,3.,1.,0.),float4(1.,0.,1.,0.)};
static const int2 TP[3]={int2(0,0),int2(1,3),int2(0,9)};

static const int4 TI[3]={int4(0,96,96,3),int4(576,64,64,0),int4(832,16,64,1)};

float4 ps_main(OutV i):SV_TARGET{ if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}if(i.id!=0)discard;float4 c=g_peint(50,i.uv,0.,i.inf.y);if(c.a<.004)discard;return c;}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
