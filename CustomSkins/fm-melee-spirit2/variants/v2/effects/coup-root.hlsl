cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[84]={float4(1.6,1.2,131328.,2.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,-0.5),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.986129),float4(1.6,0.9,132099.,2.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,2.),float4(0.,-1.,2.22045e-16,-2.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.883638),float4(1.4,1.3,132613.,2.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,-1.5),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.676673),float4(1.4,1.3,133127.,2.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.770577),float4(1.37,0.85,133641.,4.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,-1.2),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.910571),float4(1.42,1.12,134155.,4.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.544871),float4(1.4,1.2,131328.,4.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,-0.5),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.945395),float4(1.4,0.9,132099.,4.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,2.),float4(0.,-1.,2.22045e-16,-2.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.703606),float4(1.6,1.2,132613.,8.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,-1.5),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.883483),float4(1.6,1.2,133127.,8.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.9332),float4(1.7,1.2,131328.,8.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,-0.5),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.020799),float4(1.7,0.9,132099.,8.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,2.),float4(0.,-1.,2.22045e-16,-2.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.01),float4(0.,0.,0.,0.0904478)};
static const float4 CB[117]={float4(3.,3.,3.,2.13354),float4(3.,3.,3.,2.98572),float4(3.,3.,3.,3.06505),float4(3.,3.,3.,3.05321),float4(3.,3.,3.,2.69479),float4(3.,3.,3.,1.62388),float4(3.,3.,3.,0.398009),float4(3.,3.,3.,0.0483248),float4(3.,3.,3.,0.0452785),float4(0.,1.,-1.05701,2.),float4(0.,1.,-0.899248,2.),float4(0.,1.,-0.741487,2.),float4(0.,1.,-0.586186,2.),float4(0.,1.,-0.435536,2.),float4(0.,1.,-0.284886,2.),float4(0.,1.,-0.158403,2.),float4(0.,1.,-0.0437244,2.),float4(0.,1.,0.0709546,2.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(3.,3.,3.,2.13281),float4(3.,3.,3.,2.98563),float4(3.,3.,3.,3.06904),float4(3.,3.,3.,3.05941),float4(3.,3.,3.,2.70898),float4(3.,3.,3.,1.6347),float4(3.,3.,3.,0.404701),float4(3.,3.,3.,0.00189257),float4(3.,3.,3.,-0.00607564),float4(0.,1.,-1.05687,2.),float4(0.,1.,-0.892221,2.),float4(0.,1.,-0.72757,2.),float4(0.,1.,-0.565386,2.),float4(0.,1.,-0.407945,2.),float4(0.,1.,-0.250504,2.),float4(0.,1.,-0.111042,2.),float4(0.,1.,0.019341,2.),float4(0.,1.,0.149724,2.),float4(1.,1.,1.,0.423177),float4(1.,1.,1.,0.594013),float4(1.,1.,1.,0.605336),float4(1.,1.,1.,0.611066),float4(1.,1.,1.,0.597176),float4(1.,1.,1.,0.433082),float4(1.,1.,1.,0.143125),float4(1.,1.,1.,0.00338085),float4(1.,1.,1.,0.0017194),float4(0.,1.,-1.1289,2.),float4(0.,1.,-1.05765,2.),float4(0.,1.,-0.925447,2.),float4(0.,1.,-0.746399,2.),float4(0.,1.,-0.534215,2.),float4(0.,1.,-0.302634,2.),float4(0.,1.,-0.0733608,2.),float4(0.,1.,0.133739,2.),float4(0.,1.,0.304957,2.),float4(1.,1.,1.,0.677084),float4(1.,1.,1.,0.948629),float4(1.,1.,1.,0.964299),float4(1.,1.,1.,0.972959),float4(1.,1.,1.,0.952225),float4(1.,1.,1.,0.701377),float4(1.,1.,1.,0.237178),float4(1.,1.,1.,0.00553757),float4(1.,1.,1.,0.00275103),float4(0.,1.,-1.12857,2.),float4(0.,1.,-1.03997,2.),float4(0.,1.,-0.896957,2.),float4(0.,1.,-0.712249,2.),float4(0.,1.,-0.498585,2.),float4(0.,1.,-0.268756,2.),float4(0.,1.,-0.0433479,2.),float4(0.,1.,0.159784,2.),float4(0.,1.,0.327905,2.),float4(1.,1.,1.,0.423177),float4(1.,1.,1.,0.59759),float4(1.,1.,1.,0.614125),float4(1.,1.,1.,0.622532),float4(1.,1.,1.,0.612417),float4(1.,1.,1.,0.465824),float4(1.,1.,1.,0.164024),float4(1.,1.,1.,0.00370848),float4(1.,1.,1.,0.0017194),float4(0.,1.,-1.05621,2.),float4(0.,1.,-0.857133,2.),float4(0.,1.,-0.658057,2.),float4(0.,1.,-0.442968,2.),float4(0.,1.,-0.197974,2.),float4(0.,1.,0.0470204,2.),float4(0.,1.,0.245015,2.),float4(0.,1.,0.420652,2.),float4(0.,1.,0.59513,2.),float4(1.,1.,1.,0.677084),float4(1.,1.,1.,0.957334),float4(1.,1.,1.,0.985594),float4(1.,1.,1.,0.999952),float4(1.,1.,1.,0.984432),float4(1.,1.,1.,0.743207),float4(1.,1.,1.,0.252601),float4(1.,1.,1.,0.00575441),float4(1.,1.,1.,0.00275103),float4(0.,1.,-1.05622,2.),float4(0.,1.,-0.857852,2.),float4(0.,1.,-0.659481,2.),float4(0.,1.,-0.445383,2.),float4(0.,1.,-0.201698,2.),float4(0.,1.,0.0419877,2.),float4(0.,1.,0.239311,2.),float4(0.,1.,0.414243,2.),float4(0.,1.,0.588892,2.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}

float3 g_place(int g,float2 u,float t){float3 m=0;if(g==0){float a=(u.y+1.)*.5,s=smoothstep(.17,.23,t);G_AVANT=7.;float y=lerp(-27.,-27.+88.*s,a);m=float3(0,y,0);float l=lerp(3.2,6.5,a)*smoothstep(0,.12,a+.03);m+=g_cote(m,float3(0,1,0))*u.x*l;}
   else{float a=(u.y+1.)*.5,s=smoothstep(.3,.62,t);float an=a*4.4+.8;float r=6.5+3.5*a;float y=-2.+(30.+10.*s)*a;float3 c=float3(cos(an)*r,y,sin(an)*r);m=c;float3 tg=normalize(float3(-sin(an),.45,cos(an)));m+=g_cote(m,tg)*u.x*2.1;}
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(1,.33,.1);float3 clair=pow(COUL,.35);if(g==0){float a=(u.y+1.)*.5,x=abs(u.x);float A=smoothstep(.17,.2,t)*(1.-smoothstep(.42,.68,t));if(A<=0)return 0;
    float debut=1.-smoothstep(.24,.32,t);float n=g_f(float2(u.x*3.2+2.,m.y*.035+t*9.));float fil=smoothstep(.45,.75,g_n(float2(u.x*9.,m.y*.03+t*7.)));
    float corps=smoothstep(1.,.35,x)*(.35+.9*n)*smoothstep(.82,.35,a)*smoothstep(0,.05,a);float coeur=max(exp(-x*x*9.)*smoothstep(.75,.0,a),exp(-x*x*lerp(8.,45.,a))*debut*1.4);
    float3 or_=float3(1.,.66,.28);float3 c=lerp(COUL,clair,saturate(fil*.7+coeur*.6));c=lerp(c,or_*lerp(1.,1.25,coeur),saturate(debut+coeur*smoothstep(.42,.05,a)*.8));
    return float4(g_s(saturate(c)),saturate(max(corps*(1.-debut*.8)*.85,coeur))*A);}
   float a=(u.y+1.)*.5,x=u.x;float A=smoothstep(.3,.36,t)*(1.-smoothstep(.55,.74,t));if(A<=0)return 0;float tete=smoothstep(.3,.5,t)*1.15;float q=smoothstep(tete,tete-.12,a)*smoothstep(-.1+smoothstep(.45,.75,t)*.9,.15+smoothstep(.45,.75,t)*.9,a);
   float l=.55+.45*g_n(float2(x*4.+7.,a*5.-t*4.));float e=smoothstep(1.,.5,abs(x));float bord=exp(-pow((x-.45)*4.,2.));return float4(g_s(saturate(lerp(COUL,clair,saturate(bord+.25*l)))),e*q*A*l*.9);
}
OutV vs_b(InV v){
 OutV o=(OutV)0;if(v.n.x>899.){int g=(int)(v.n.x-900.+.5);float e=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,r=16.0;float t=timing.x;if(r>.5&&abs(log2(max(e,1e-4)/r))>.5){o.pos=float4(2.,2.,2.,1.);return o;}G_R=max(r,1.);float3 m=g_place(g,v.uv,t);o.uv=v.uv;o.vp=m;o.inf=float4(0,0,0,t);o.id=900+g;float4 p=mul(modelView,float4(m.y,m.z,m.x,1.)*float4((r>.5?1./r:1.).xxx,1.));float un=e*.01/max(r,1.);if(G_ECRAN)p=float4(m.x*m.z*un/projection[0][0],m.y*m.z*un/projection[1][1],m.z*un*projection[3][2],1.);p.xyz+=normalize(-p.xyz)*G_AVANT*e*.01/max(r,1.);o.pos=mul(projection,p);return o;}int id=(int)(v.n.x+.5);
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
OutV vs_droite(InV v){OutV o=vs_b(v);o.cd=1.;if(o.id>=900&&o.inf.y>.5)o.cd.xy=float2(o.inf.x,1.-o.inf.x);if(o.id<900&&o.col.a<=0.)o.cd.z=-1.;return o;}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// COUCHES MI_Melee_Spirit2_Trail001A2|MI_Melee_Spirit2_Trail001A|MI_Melee_Spirit2_Trail001A5|MI_Melee_Spirit2_Trail001A11
static const float4 KC[28]={float4(0.,1.,0.,0.),float4(1.,2.,1.,0.),float4(0.,0.23,0.,1.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(2.,0.34413,0.22587,1.),float4(2.,1.,0.,0.),float4(1.,2.,1.,0.),float4(0.,0.12,0.,1.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(2.,0.50567,0.22587,1.),float4(2.,1.,0.,0.),float4(1.,2.,1.,0.),float4(0.,0.08,0.,3.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(2.,0.5057,0.2259,1.),float4(2.,1.,0.,0.),float4(1.,2.,1.,0.),float4(0.,0.08,0.,3.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(2.,0.5057,0.2259,1.)};
static const int2 TP[4]={int2(0,0),int2(0,7),int2(0,14),int2(0,21)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[4]={int4(3601,40,40,2),int4(3701,40,40,2),int4(3801,80,80,2),int4(4201,80,80,2)};

float4 ps_main(OutV i):SV_TARGET{ if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,3)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[7];[loop]for(int g9=0;g9<7;g9++)K9[g9]=KC[min(ko+g9,27)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=(float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)+.5)*float2(K9[1].y,K9[1].z)+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;t.y=(int)(K9[2].w);k1=float2(z.x*K9[3].x-z.y*K9[3].y,z.x*K9[3].z+z.y*K9[3].w)*float2(K9[4].x,K9[4].y)+.5+float2(K9[4].z,K9[4].w)+float2(K9[5].x,K9[5].y)*inf.y;break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[5].z)*pow(saturate(s.y),K9[5].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[6].x,K9[6].y,K9[6].z)*lu,saturate(a*c.a*K9[6].w));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
