Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=60416u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=60416u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[28]={float4(0.215,0.4,131328.,0.),float4(0.0823254,0.551402,-0.334183,72.281),float4(0.0434368,0.331388,0.55749,-21.5347),float4(0.643301,-0.0929407,0.00512385,159.94),float4(0.,0.,0.,0.675),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.43249),float4(0.63,0.4,132099.,0.),float4(0.0947418,0.474445,-0.403517,78.1939),float4(0.0546992,0.400243,0.483439,-23.2052),float4(0.620429,-0.107736,0.0189968,162.23),float4(0.,0.,0.,1.675),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.506968),float4(0.215,0.4,132613.,0.),float4(0.0823254,0.551402,-0.334183,72.281),float4(0.0434368,0.331388,0.55749,-21.5347),float4(0.643301,-0.0929407,0.00512385,159.94),float4(0.,0.,0.,2.675),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.316625),float4(0.63,0.4,133127.,0.),float4(0.0947418,0.474445,-0.403517,78.1939),float4(0.0546992,0.400243,0.483439,-23.2052),float4(0.620429,-0.107736,0.0189968,162.23),float4(0.,0.,0.,3.675),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.486242)};
static const float4 CB[81]={float4(0.,0.225,0.00227,0.),float4(0.,0.225,0.00227,0.380708),float4(0.,0.225,0.00227,0.909286),float4(0.,0.225,0.00227,0.962853),float4(0.,0.225,0.00227,0.798802),float4(0.,0.225,0.00227,0.553122),float4(0.,0.225,0.00227,0.293183),float4(0.,0.225,0.00227,0.0863522),float4(0.,0.225,0.00227,2.55596e-8),float4(1.,0.26,1.,1.),float4(1.,0.108485,1.,1.),float4(1.,-0.0430303,1.,1.),float4(1.,-0.194545,1.,1.),float4(1.,-0.346061,1.,1.),float4(1.,-0.497576,1.,1.),float4(1.,-0.649091,1.,1.),float4(1.,-0.800606,1.,1.),float4(1.,-0.952121,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.,0.325,0.003278,0.),float4(0.,0.325,0.003278,0.),float4(0.,0.325,0.003278,0.),float4(0.,0.325,0.003278,0.32757),float4(0.,0.325,0.003278,0.987079),float4(0.,0.325,0.003278,0.843213),float4(0.,0.325,0.003278,0.499894),float4(0.,0.325,0.003278,0.159257),float4(0.,0.325,0.003278,0.),float4(1.,0.7,1.,1.),float4(1.,0.561111,1.,1.),float4(1.,0.422222,1.,1.),float4(1.,0.284253,1.,1.),float4(1.,0.146537,1.,1.),float4(1.,0.00638529,1.,1.),float4(1.,-0.202227,1.,1.),float4(1.,-0.415131,1.,1.),float4(1.,-0.628947,1.,1.),float4(1.59609,20.,0.666666,0.),float4(1.59609,20.,0.666666,0.607042),float4(1.59609,20.,0.666666,1.4627),float4(1.59609,20.,0.666666,1.45099),float4(1.59609,20.,0.666666,0.799551),float4(1.59609,20.,0.666666,0.157742),float4(1.59609,20.,0.666666,0.),float4(1.59609,20.,0.666666,0.),float4(1.59609,20.,0.666666,0.),float4(1.,0.26,1.,1.),float4(1.,0.117143,1.,1.),float4(1.,-0.0257143,1.,1.),float4(1.,-0.168571,1.,1.),float4(1.,-0.311429,1.,1.),float4(1.,-0.454286,1.,1.),float4(1.,-0.597143,1.,1.),float4(1.,-0.74,1.,1.),float4(1.,-0.882857,1.,1.),float4(1.0408,20.,0.083336,0.),float4(1.0408,20.,0.083336,0.),float4(1.0408,20.,0.083336,0.),float4(1.0408,20.,0.083336,0.323039),float4(1.0408,20.,0.083336,0.960482),float4(1.0408,20.,0.083336,0.442076),float4(1.0408,20.,0.083336,0.),float4(1.0408,20.,0.083336,0.),float4(1.0408,20.,0.083336,0.),float4(1.,0.7,1.,1.),float4(1.,0.561111,1.,1.),float4(1.,0.422222,1.,1.),float4(1.,0.285357,1.,1.),float4(1.,0.152511,1.,1.),float4(1.,0.0259957,1.,1.),float4(1.,-0.182227,1.,1.),float4(1.,-0.395131,1.,1.),float4(1.,-0.608947,1.,1.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}

float mp(int2 p){p&=127;int j=p.y*128+p.x;uint4 w=lgC(0u+4u*(uint)(j>>4));uint y=(j>>2)&3,z=y==0?w.x:y==1?w.y:y==2?w.z:w.w;return float((z>>((j&3)*8))&255u)/255.;}
float filet(float2 q){q=q*128.-.5;int2 a=(int2)floor(q);float2 f=q-a;return lerp(lerp(mp(a),mp(a+int2(1,0)),f.x),lerp(mp(a+int2(0,1)),mp(a+int2(1,1)),f.x),f.y);}
float3 sombre(float3 c){return c.b>.9?float3(0.,.09,.50):c.r>.9?float3(.42,.004,.004):c.r>.4?float3(.22,.46,0.):float3(0.,.26,.05);}

float3 g_place(int g,float2 u,float t){float3 m=0;
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(.015,1.,.06);float W=smoothstep(.20,.29,u.y)*(1.-smoothstep(.40,.46,u.y))+smoothstep(.67,.76,u.y)*(1.-smoothstep(.95,1.02,u.y));if(W<.01)return 0;float a=G_AGE,x=u.x,v=smoothstep(150.,300.,G_VIT);if(v<.01)return 0;
 float b=lerp(.40,.05,smoothstep(0.,.72,a)),k=1.-smoothstep(.20,.80,a);float li=smoothstep(.25,.75,filet(float2(u.y*6.5+.13*g,x*.85+u.y*1.7)));
 float bd=smoothstep(b,b*.30,x),ep=lerp(.034,.012,a),fil=smoothstep(ep,ep*.35,x);
 float al=max(fil*(1.-smoothstep(.35,.95,a)),bd*(.30+.62*li)*k);al=max(al,.15*smoothstep(1.,.15,x)*smoothstep(1.,.3,a));
 float3 c=lerp(sombre(COUL),COUL,saturate(max(fil,li*1.1*bd+.25*(1.-a))));c=lerp(c,1.,.22*fil*(1.-a));return float4(g_s(saturate(c)),al*v*W*smoothstep(1.,.88,x));
}
OutV vs_b(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=0.0;float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;if(g==0){float tt=t;o.inf=float4((tt-v.uv.y)/0.19,1.,v.n.y,t);float4 ps=mul(modelView,float4(v.pos*(r>.5?1./r:1.),1.));o.vp=ps.xyz;o.pos=mul(projection,ps);return o;}float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
// COUCHES Inspect_Swipe_Mat_Inst2|Inspect_Swipe_Mat_Inst2|Inspect_LightSwipe_Mat_Inst3|Inspect_LightSwipe_Mat_Inst3
static const float4 KC[20]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,0.,0.225),float4(0.00227,1.,0.,0.),float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,0.,0.325),float4(0.003278,1.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,0.63843,8.),float4(0.26667,1.,0.,0.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,0.41632,8.),float4(0.033334,1.,0.,0.)};
static const int2 TP[4]={int2(0,0),int2(0,5),int2(0,10),int2(0,15)};

static const int4 TI[2]={int4(2976,80,80,2),int4(3376,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{if(i.id<900)discard; if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[5];[loop]for(int g9=0;g9<5;g9++)K9[g9]=KC[min(ko+g9,19)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.y-K9[3].x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].z,K9[3].w,K9[4].x)*lu,saturate(a*c.a*K9[4].y));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
