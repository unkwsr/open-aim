cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[42]={float4(0.12,0.6,131328.,32.),float4(2.22045e-16,-1.,-2.22045e-16,0.),float4(0.,-2.22045e-16,1.,3.5),float4(-1.,-2.22045e-16,0.,0.),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.513497),float4(0.12,0.6,131840.,32.),float4(1.,0.,0.,0.),float4(0.,1.,0.,3.5),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.513497),float4(0.4,0.3,394500.,32.),float4(1.11022e-15,-5.,-1.11022e-15,0.),float4(0.,-1.11022e-15,5.,70.),float4(-5.,-1.11022e-15,0.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.594396),float4(0.4,0.3,393988.,32.),float4(5.,0.,0.,0.),float4(0.,5.,0.,70.),float4(0.,0.,5.,0.),float4(0.,0.,0.,1.89991),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.594396),float4(0.22,0.3,133127.,32.),float4(2.22045e-16,-1.,-2.22045e-16,0.),float4(0.,-2.22045e-16,1.,3.5),float4(-1.,-2.22045e-16,0.,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.513497),float4(0.22,0.3,131847.,32.),float4(1.,0.,0.,0.),float4(0.,1.,0.,3.5),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.89991),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.513497)};
static const float4 CB[81]={float4(0.5,0.5,0.5,1.),float4(0.5,0.5,0.5,1.),float4(0.5,0.5,0.5,1.),float4(0.5,0.5,0.5,0.937447),float4(0.5,0.5,0.5,0.645473),float4(0.5,0.5,0.5,0.286163),float4(0.5,0.5,0.5,0.0387867),float4(0.5,0.5,0.5,0.),float4(0.5,0.5,0.5,0.),float4(0.5,1.,0.5,1.),float4(0.5,1.,0.5,1.),float4(0.453325,1.,0.5,1.),float4(0.272497,1.,0.5,1.),float4(-0.0121709,1.,0.5,1.),float4(-0.341216,0.906705,0.5,1.),float4(-0.655177,0.695391,0.5,1.),float4(-0.894592,0.386382,0.5,1.),float4(-1.,0.,0.5,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,5.,1.,1.),float4(1.,3.54883,1.,1.),float4(1.,2.40233,1.,1.),float4(1.,1.52619,1.,1.),float4(1.,0.886094,1.,1.),float4(1.,0.447736,1.,1.),float4(1.,0.176807,1.,1.),float4(1.,0.0389979,1.,1.),float4(1.,9.94412e-9,1.,1.),float4(0.5,0.5,0.5,0.),float4(0.5,0.5,0.5,0.0580043),float4(0.5,0.5,0.5,1.875),float4(0.5,0.5,0.5,1.5625),float4(0.5,0.5,0.5,1.25),float4(0.5,0.5,0.5,0.9375),float4(0.5,0.5,0.5,0.625),float4(0.5,0.5,0.5,0.3125),float4(0.5,0.5,0.5,1.32248e-7),float4(-1.,1.,0.5,1.),float4(-0.928761,1.0019,0.5,1.),float4(-0.57107,1.0075,0.5,1.),float4(-0.207898,0.988678,0.5,1.),float4(0.141038,0.930342,0.5,1.),float4(0.456015,0.817399,0.5,1.),float4(0.717315,0.634757,0.5,1.),float4(0.905217,0.367321,0.5,1.),float4(1.,0.,0.5,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.375,0.),float4(1.,1.,1.75,0.),float4(1.,1.,2.125,0.),float4(1.,1.,2.5,0.),float4(1.,1.,2.875,0.),float4(1.,1.,3.25,0.),float4(1.,1.,3.625,0.),float4(1.,1.,4.,0.),float4(0.5,0.5,0.5,0.),float4(0.5,0.5,0.5,2.73208),float4(0.5,0.5,0.5,3.75),float4(0.5,0.5,0.5,3.125),float4(0.5,0.5,0.5,2.5),float4(0.5,0.5,0.5,1.875),float4(0.5,0.5,0.5,1.25),float4(0.5,0.5,0.5,0.625),float4(0.5,0.5,0.5,3.1746e-7),float4(1.2,1.,0.5,1.),float4(1.2,1.,0.5,1.),float4(1.2,1.,0.5,1.),float4(1.2,1.,0.5,1.),float4(1.2,1.,0.5,1.),float4(1.2,0.906705,0.5,1.),float4(1.2,0.695391,0.5,1.),float4(1.2,0.386382,0.5,1.),float4(1.2,0.,0.5,1.)};
/*greffe*/
float g_h(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float g_n(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(g_h(a),g_h(a+float2(1,0)),f.x),lerp(g_h(a+float2(0,1)),g_h(a+1.),f.x),f.y);}
float g_f(float2 p){return g_n(p)*.55+g_n(p*2.1+3.7)*.3+g_n(p*4.3+9.1)*.15;}
static bool G_ECRAN=false; // G_ECRAN : place rend (x ecran -1..1, y ecran -1..1, distance en cm)
static float G_AGE=0.,G_VIT=0.;static float G_R=1.,G_AVANT=0.; // G_AVANT : cm vers la camera
// direction (repere du modele) perpendiculaire a l'axe et face a la camera : rubans toujours vus de face
float3 g_cote(float3 m,float3 axe){float3x3 M=(float3x3)modelView;float3 P=mul(modelView,float4(m.y,m.z,m.x,G_R)).xyz,A=mul(M,float3(axe.y,axe.z,axe.x)),S=mul(cross(normalize(A),normalize(P)),M);S=normalize(S);return float3(S.z,S.x,S.y);}
float3 g_s(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}

float3 g_place(int g,float2 u,float t){float3 m=0;G_ECRAN=true;if(g==0){float k=u.x*.5+.5,a=k*4.2*6.28318+1.5,e=saturate((t-.375)/.06),w=.009*(1.+.8*sin(a*1.7))*sin(3.14159*k);float R0=(.65+.35*k)*lerp(.6,1.,e)+u.y*w*7.;m=float3(lerp(-.44,-.14,k)+cos(a)*.085*R0+.10*smoothstep(.45,.55,t),-.18+.07*k+sin(a)*.21*R0,55.);}
else if(g==2){float2 A=float2(-.25,-.20),B=float2(.01,.02),D=B-A;m=float3(lerp(A,B,u.x*.5+.5)+float2(-D.y*.5,D.x*1.2)*u.y*.09,50.);}
else{float p=saturate((t-.44)/.028),q=saturate((t-.464)/.026);float2 c=lerp(lerp(float2(-.07,-.03),float2(-.17,-.05),p),float2(-.78,-.15),q),h=lerp(lerp(float2(.07,.10),float2(.17,.16),p),float2(.46,.20),q);m=float3(c+u*h,50.);}
return m;}
float4 g_peint(int g,float2 u,float3 m,float t){float3 COUL=float3(0.6000,0.2800,1.0000);float3 SO=float3(0.1400,0.0500,0.3400),CL=float3(0.9000,0.6600,1.0000),PU=float3(0.1700,0.0500,0.5800);if(g==0){float k=u.x*.5+.5,te=saturate((t-.375)/.07)*1.1,al=(1.-smoothstep(te-.12,te,k))*(1.-smoothstep(.46,.56,t))*step(.375,t);if(al<.01)discard;return float4(lerp(SO*.35,COUL*.50,pow(.5+.5*sin(k*40.),2.)),al*.9*smoothstep(1.,.5,abs(u.y)));}
 if(g==2){float k=u.x*.5+.5,a=saturate((t-.36)/.02)*(1.-smoothstep(.392,.412,t)),w=abs(u.y)/(.15+.85*k);if(w>1.||a<.01)discard;return float4(lerp(COUL,1.,smoothstep(.8,.2,w)*.95),a*smoothstep(1.,.6,w)*smoothstep(0.,.3,k));}
 float s=t-.435;if(s<0.||s>.10)discard;float x=u.x,n=g_f(float2(x*1.5-s*22.,u.y*3.+s*9.)),n2=g_f(float2(x*1.6-s*26.+7.,u.y*5.+sin(x*4.)*.5)),b=abs(u.y+.10*sin(x*5.-s*60.))/(.80*sqrt(saturate(1.-x*x*.96))*lerp(.55,1.,smoothstep(1.,.2,x)));
 float co=1.-smoothstep(.45,1.,b+(n-.5)*.7),v=smoothstep(.40,.62,n2*.85+.22*(1.-b));{float xb=lerp(.15,-1.3,saturate((s-.03)/.025));v*=smoothstep(-.12,.12,x-xb+(.45-abs(u.y))*.35);v*=1.-.85*smoothstep(.055,.065,s)*smoothstep(.35,.75,x);}float3 c=lerp(PU*.18,COUL,v);c=lerp(c,CL,smoothstep(.62,.85,n2)*(1.-b)*.5);return float4(c,saturate(co)*smoothstep(-1.,-.55,x)*smoothstep(0.,.012,s)*(1.-smoothstep(.06,.10,s))*.95);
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
OutV vs_droite(InV v){OutV o=vs_b(v);o.cd=1.;if(o.id>=900&&o.inf.y>.5)o.cd.xy=float2(o.inf.x,1.-o.inf.x);return o;}
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
float4 ps_main(OutV i):SV_TARGET{ if(i.id>=900){if(i.inf.y>.5){if(i.inf.x<0.||i.inf.x>1.)discard;G_AGE=i.inf.x;G_VIT=i.inf.z;}float4 c=g_peint(i.id-900,i.uv,i.vp,i.inf.w);if(c.a<.004)discard;return float4(saturate(c.rgb),saturate(c.a));}discard;return 0.;}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
