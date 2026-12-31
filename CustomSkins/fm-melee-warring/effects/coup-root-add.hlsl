cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[21]={float4(0.21,0.03,131328.,33.),float4(0.,0.,0.,-2.),float4(0.,0.,0.,35.),float4(0.,0.,0.,-3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.501277,0.,0.647156),float4(0.21,0.05,131331.,33.),float4(0.,0.,0.,-2.),float4(0.,0.,0.,35.),float4(0.,0.,0.,-3.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.294337,0.,0.0882923),float4(0.21,0.08,327940.,33.),float4(0.,0.,0.,-2.),float4(0.,0.,0.,35.),float4(0.,0.,0.,-1.),float4(0.,0.,0.,2.675),float4(0.,0.,0.,0.),float4(0.,0.06,0.,0.650738)};
static const float4 CB[54]={float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.12,1.2,0.12,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(1.25624,1.25624,1.25624,0.),float4(1.20842,1.20842,1.20842,0.),float4(1.16061,1.16061,1.16061,0.),float4(1.11279,1.11279,1.11279,0.),float4(1.06498,1.06498,1.06498,0.),float4(1.01716,1.01716,1.01716,0.),float4(0.969349,0.969349,0.969349,0.),float4(0.921534,0.921534,0.921534,0.),float4(0.87372,0.87372,0.87372,0.),float4(0.075521,0.755208,0.132162,0.0118013),float4(0.075521,0.755208,0.132162,0.21921),float4(0.075521,0.755208,0.132162,0.329515),float4(0.075521,0.755208,0.132162,0.295171),float4(0.075521,0.755208,0.132162,0.230566),float4(0.075521,0.755208,0.132162,0.152713),float4(0.075521,0.755208,0.132162,0.0777178),float4(0.075521,0.755208,0.132162,0.0216886),float4(0.075521,0.755208,0.132162,3.97364e-8),float4(0.352649,3.,0.003,0.00637268),float4(0.352649,3.,0.003,0.118373),float4(0.352649,3.,0.003,0.177938),float4(0.352649,3.,0.003,0.159392),float4(0.352649,3.,0.003,0.124506),float4(0.352649,3.,0.003,0.082465),float4(0.352649,3.,0.003,0.0419677),float4(0.352649,3.,0.003,0.0117119),float4(0.352649,3.,0.003,2.14577e-8),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.)};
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
float4 ps_main(OutV i):SV_TARGET{discard;return 0.;}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
