cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[28]={float4(0.,0.,131328.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.746382),float4(0.,0.,131331.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.746382),float4(0.,0.,131332.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.746382),float4(0.,0.,131333.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.303729)};
static const float4 CB[54]={float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(2.,0.833333,0.6,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(1.,0.466667,0.2,0.5),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(2.,0.5,0.2,2.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.),float4(1.,0.25,0.1,1.)};
OutV vs_droite(InV v){
 OutV o=(OutV)0;int id=(int)(v.n.x+.5);if(id==1||id==2){o.pos=float4(2.,2.,2.,1.);return o;}
 float4 R7[7];[loop]for(int g7=0;g7<7;g7++)R7[g7]=ENT[id*7+g7];float4 a=R7[0],m0=R7[1],m1=R7[2],m2=R7[3],vi=R7[4],ac=R7[5],x=R7[6];
 uint em=(uint)round(a.z),fl=(uint)(a.w+.5);bool sprite=(fl&1)!=0;float ech=length(mul(modelView,float4(0.,0.,1.,0.)).xyz)*100.,rg=(float)(fl>>1);
 float s=timing.x-a.x,age;
 if(a.y<=0.){age=0.;}
 else if(a.x<0.){age=frac(timing.x/a.y-a.x);s=age*a.y;}
 else age=s/a.y;
 if(age<0.||age>1.||s<0.&&a.y>0.||rg>.5&&abs(log2(max(ech,1e-4)/rg))>.5){o.pos=float4(2.,2.,2.,1.);return o;}
 float ax0=saturate(age)*8.;int i0=min((int)ax0,7);float4 L[3];[loop] for(int n0=0;n0<3;n0++){int b0=(int)((em>>(n0*8))&255u)*9+i0;L[n0]=lerp(CB[b0],CB[b0+1],ax0-i0);}
 float4 c=L[0],z=L[2];o.col=c;o.dyn=L[1];float inv=rg>.5?1./rg:1.;o.inf=float4(age,s,a.y,timing.x);o.id=(int)floor(vi.w+.001);o.fo=saturate(1.-(vi.w-o.id)/.9);o.uv=v.pos.yz;o.hz=x.w;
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
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}
// LAME-MIDAS : contour reel de la lame (largeur, longueur), sans texture.
static const float2 PT[13]={float2(-3.72,-1.54),float2(-3.68,-.16),float2(-2.4,-.14),float2(-2.38,.88),float2(-3.32,1.28),float2(-3.,2.54),float2(-2.74,12.32),float2(-1.112,23.02),float2(.5,14.82),float2(.82,2.92),float2(1.16,1.32),float2(.2,.92),float2(.2,-.16)};
float dist(float2 p){float r=1e3;[loop] for(int k=0;k<12;k++){float2 a=PT[k],b=PT[k+1]-a,q=p-a;r=min(r,length(q-b*saturate(dot(q,b)/dot(b,b))));}return r;}
float ha(float x){return frac(sin(x*127.1)*43758.5453);}
float br(float x){float i=floor(x),f=x-i;return lerp(ha(i),ha(i+1.),f*f*(3.-2.*f));}
float4 ps_main(OutV i):SV_TARGET{
 float2 p=i.uv;float d=dist(p),z=p.y,t=timing.x;float4 R;
 if(i.id==0){
  float w=max(.07,fwidth(d)*.9),bout=saturate((z-12.)/11.);
  float l=1.-smoothstep(w,w*2.2,d),g=exp(-d/.3)*lerp(.22,.75,bout),f=pow(bout,2.2)*.6;
  float a=saturate(1.-(1.-l)*(1.-g)*(1.-f));
  R=float4(lerp(float3(1.,.70,.40),float3(1.,.95,.80),saturate(l+.6*g*g+.7*pow(bout,5.))),a);
 }else{
  float c=p.x>-1.112?1.:0.,x=z*.42+c*17.,h=br(x+t*.55)*br(x*1.9-t*.35+7.),k=smoothstep(.5,3.,z)*(1.-smoothstep(16.,22.,z));
  float H=.16+1.35*h*k,fond=exp(-d/(.12+.25*H))*.95,e=(d-H)/.11,fil=exp(-e*e)*smoothstep(.22,.55,H)*.9,H2=H*(.45+.3*br(x*2.3+t*.8)),e2=(d-H2)/.08;fil=max(fil,exp(-e2*e2)*smoothstep(.3,.7,H)*.55);
  float a=saturate(max(fond,fil))*smoothstep(-1.,.8,z)*(1.-smoothstep(1.02,1.2,d));
  a*=1.-.65*smoothstep(17.,22.5,z);
  R=float4(lerp(float3(1.,.10,.04),float3(1.,.55,.30),exp(-d/.09)),a);
 }
 R.a*=timing.z*tint.a*i.fo;if(R.a<.004)discard;return R;}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
