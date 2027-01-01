Texture2D<float4> ATL:register(t4);uint lg1(uint r){uint4 q=(uint4)(ATL.Load(int3(r%512u,r/512u,0))*255.+.5);return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);}float lgB(uint b){uint r=103936u+(b>>2);return ATL.Load(int3(r%512u,r/512u,0))[b&3u];}uint4 lgC(uint r){r+=103936u;return uint4(lg1(r),lg1(r+1u),lg1(r+2u),lg1(r+3u));}
cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[28]={float4(0.35,0.55,131328.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.198207),float4(0.,0.55,131328.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.198207),float4(0.35,0.2,132099.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.888311),float4(0.,0.2,132101.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.888311)};
static const float4 CB[54]={float4(5.,5.,5.,0.),float4(5.,5.,5.,0.416667),float4(5.,5.,5.,0.833333),float4(5.,5.,5.,0.910867),float4(5.,5.,5.,0.762312),float4(5.,5.,5.,0.613758),float4(5.,5.,5.,0.463516),float4(5.,5.,5.,0.176757),float4(5.,5.,5.,0.),float4(0.094472,1.01454,-0.735543,1.),float4(0.50932,1.01454,-0.629753,1.),float4(0.808406,1.01454,-0.520056,1.),float4(0.876854,1.01454,-0.405576,1.),float4(0.916638,1.01454,-0.280712,1.),float4(0.954367,1.01454,-0.155848,1.),float4(0.986163,0.737606,-0.0685275,1.),float4(1.00815,0.368803,-0.00000593768,1.),float4(1.01649,0.,0.0673275,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(50.,50.,50.,0.),float4(50.,50.,50.,0.720167),float4(50.,50.,50.,0.988465),float4(50.,50.,50.,0.998402),float4(50.,50.,50.,0.784644),float4(50.,50.,50.,0.506461),float4(50.,50.,50.,0.255),float4(50.,50.,50.,0.0721995),float4(50.,50.,50.,2.10152e-8),float4(2.,1.,1.,1.),float4(1.83896,1.,1.,1.),float4(1.67793,1.,1.,1.),float4(1.51676,1.,1.,1.),float4(1.35536,1.,1.,1.),float4(1.19396,1.,1.,1.),float4(1.07119,1.,1.,1.),float4(0.966,1.,1.,1.),float4(0.864057,1.,1.,1.),float4(50.,50.,50.,1.),float4(50.,50.,50.,1.22484),float4(50.,50.,50.,1.00391),float4(50.,50.,50.,1.),float4(50.,50.,50.,0.860663),float4(50.,50.,50.,0.822615),float4(50.,50.,50.,0.877015),float4(50.,50.,50.,0.958042),float4(50.,50.,50.,1.)};
OutV vs_droite(InV v){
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
float3 ecran(float3 c){c=max(c,0.)*tint.rgb;c=lerp(c,dot(c,1./3.).xxx,.06);float g=max(c.r,max(c.g,c.b));g=max(g,1e-4);c=lerp(c*(1.-exp(-1.2*g))/g,1.-exp(-1.2*c),lerp(.3,.85,saturate((g-1.)*.4)));return lerp(12.92*c,1.055*pow(max(c,1e-6),1./2.4)-.055,step(.0031308,c));}
float dans(float2 q){float2 a=step(0.,q)*step(q,1.);return a.x*a.y;}
float bord(float4 u,float4 v,float2 q){return (u.y>u.x?smoothstep(u.x,u.y,q.x):1.)*(u.w>u.z?smoothstep(u.z,u.w,1.-q.x):1.)*(v.y>v.x?smoothstep(v.x,v.y,q.y):1.)*(v.w>v.z?smoothstep(v.z,v.w,1.-q.y):1.);}

float2 cxp(int2 p){if(p.x<0||p.y<0||p.x>=288||p.y>=88)return 0.;uint k=(p.y*288+p.x)*2;uint4 w=lgC(0u+4u*(uint)(k>>4));uint y=(k>>2)&3;uint z=y==0?w.x:y==1?w.y:y==2?w.z:w.w;z>>=(k&2)*8;return float2(z&255u,(z>>8)&255u)/255.;}
float2 circuit(float2 q){q=float2(q.x,q.y/.64)*float2(288,88)-.5;int2 a=(int2)floor(q);float2 f=q-a;return lerp(lerp(cxp(a),cxp(a+int2(1,0)),f.x),lerp(cxp(a+int2(0,1)),cxp(a+1),f.x),f.y);}
float4 exo(float2 u,float s,int g){float uf=(g==0?1.-(s-.14)*4.1:1.-(s-.13)*4.),d=(u.x-uf)/.65;if(d<0.||d>1.)discard;float fr=smoothstep(0.,.02,d)*pow(saturate(1.-d),.8)*(1.-smoothstep(.36,.52,s));
 #define TL(p,w) exp(-(u.y-(p))*(u.y-(p))/((w)*(w)))
 float2 k=circuit(float2(frac(u.x*1.6),u.y*.75));float li=max(TL(.06,.034),max(TL(.17,.014)*.85,max(TL(.30,.014)*.85,TL(.62,.008)*.6)))+k.x*.5;float vo=smoothstep(0.,.04,u.y)*(.52*step(u.y,.34)+.22)*smoothstep(1.,.6,u.y);
 float3 V=float3(0.62,0.24,0.66),M=float3(0.98,0.46,0.88),B=float3(1,0.92,1);float3 E=lerp(V,lerp(lerp(V,M,.6),B,.65),saturate(li));float A=saturate(li*1.2+vo*1.35+exp(-abs(u.y-.05)/.05)*.25)*fr;if(A<.01)discard;return float4(E,A);}
float4 ps_main(OutV i):SV_TARGET{if(i.id>1)discard;return exo(i.uv,i.inf.y,i.id);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
