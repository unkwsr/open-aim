cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[35]={float4(0.1,0.4,131328.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.980092),float4(0.32,0.15,132099.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.783383),float4(0.1,0.4,132613.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.278139),float4(0.12,0.4,133127.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.248858),float4(0.2,0.4,133641.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,0.),float4(0.,0.,0.,4.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.990348)};
static const float4 CB[99]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.292936),float4(1.,1.,1.,0.295115),float4(1.,1.,1.,0.294869),float4(1.,1.,1.,0.294622),float4(1.,1.,1.,0.294376),float4(1.,1.,1.,0.198406),float4(1.,1.,1.,0.0552353),float4(1.,1.,1.,0.00409866),float4(2.03806,0.,1.,1.),float4(1.55918,0.176815,1.,1.),float4(1.24942,0.196075,1.,1.),float4(0.995352,0.0154391,1.,1.),float4(0.875571,0.0965968,1.,1.),float4(0.64484,0.198289,1.,1.),float4(0.513815,0.228535,1.,1.),float4(0.364375,0.0996485,1.,1.),float4(0.24792,3.34477e-8,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.10142),float4(1.,1.,1.,2.20284),float4(1.,1.,1.,2.68283),float4(1.,1.,1.,1.81797),float4(1.,1.,1.,1.06447),float4(1.,1.,1.,0.493291),float4(1.,1.,1.,0.129963),float4(1.,1.,1.,3.65948e-8),float4(2.,0.02,1.,1.),float4(1.67988,0.02,1.,1.),float4(1.35953,0.02,1.,1.),float4(1.07783,0.02,1.,1.),float4(0.826622,0.02,1.,1.),float4(0.595456,0.02,1.,1.),float4(0.388714,0.02,1.,1.),float4(0.223615,0.02,1.,1.),float4(0.118492,0.02,1.,1.),float4(30.,30.,30.,0.00958498),float4(30.,30.,30.,0.00958498),float4(30.,30.,30.,0.965583),float4(30.,30.,30.,1.01958),float4(29.7744,29.7744,29.7744,0.777067),float4(22.5,22.5,22.5,0.394561),float4(15.,15.,15.,0.101616),float4(7.5,7.5,7.5,-0.0229056),float4(0.,0.,0.,-0.0242582),float4(2.46975,1.,1.,1.),float4(2.2132,1.,1.,1.),float4(1.90643,1.,1.,1.),float4(1.59469,1.,1.,1.),float4(1.41783,1.,1.,1.),float4(1.15001,1.,1.,1.),float4(0.94395,1.,1.,1.),float4(0.884035,1.,1.,1.),float4(0.870606,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0272121),float4(1.,1.,1.,0.438779),float4(1.,1.,1.,1.62455),float4(1.,1.,1.,0.645625),float4(1.,1.,1.,0.274559),float4(1.,1.,1.,0.0673006),float4(1.,1.,1.,1.20781e-9),float4(1.,1.,1.,1.20781e-9),float4(0.262262,1.,1.,1.),float4(0.369035,1.,1.,1.),float4(0.57099,1.,1.,1.),float4(0.684151,1.,1.,1.),float4(0.793217,1.,1.,1.),float4(0.917249,1.,1.,1.),float4(0.994853,1.,1.,1.),float4(1.00206,1.,1.,1.),float4(1.00206,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,4.06515),float4(1.,1.,1.,4.96564),float4(1.,1.,1.,4.9613),float4(1.,1.,1.,0.104803),float4(1.,1.,1.,0.0313336),float4(1.,1.,1.,0.00165023),float4(1.,1.,1.,-0.00265739),float4(1.,1.,1.,0.),float4(2.,0.02,1.,1.),float4(1.67811,0.02,1.,1.),float4(1.35558,0.02,1.,1.),float4(1.07372,0.02,1.,1.),float4(0.823128,0.02,1.,1.),float4(0.592755,0.02,1.,1.),float4(0.387149,0.02,1.,1.),float4(0.223097,0.02,1.,1.),float4(0.118486,0.02,1.,1.)};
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
// COUCHES Melee_Ego2_Swipes_Alt_02_Lawyer_B_MI1|Melee_Word_01_C_MI_Lawyer1|Melee_Ego2_Swipes_Light_Equip_Raja_MI1|Ego2_Reload_SwirlRenegade_MI_B_Lawyer|Melee_Word_01_B_MI_Lawyer1
static const float4 KC[33]={float4(1.,1.5,1.2,0.),float4(0.,1.,0.,1.),float4(1.5,1.2,0.,0.),float4(1.,0.,0.3,0.062499),float4(0.015002,0.3,0.144,0.06),float4(1.8,1.,1.,0.),float4(1.7,2.,0.08,0.3),float4(1.,1.,0.5,1.),float4(0.,1.,0.5,1.),float4(0.,10.,1.7,2.),float4(0.08,0.3,1.,0.46528),float4(0.19792,1.5,0.50977,0.17969),float4(3.,1.,1.,0.),float4(0.,0.,1.,0.),float4(1.,1.,1.,0.),float4(0.,0.,1.,0.),float4(1.,0.4525,0.27,10.),float4(4.3,1.,5.,1.),float4(1.,0.,0.,0.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.7,2.,0.08,0.3),float4(1.,1.,1.,1.),float4(0.,5.,1.,0.),float4(1.,1.,1.7,2.),float4(0.08,0.3,1.,1.),float4(1.,0.,10.,1.7),float4(2.,0.08,0.3,2.5),float4(0.83333,0.5,2.5,1.1067),float4(0.3,0.,0.,0.)};
static const int2 TP[5]={int2(0,0),int2(1,6),int2(2,12),int2(3,19),int2(4,24)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[6]={int4(6664,40,40,2),int4(4036,112,112,3),int4(6764,40,40,0),int4(6864,112,112,1),int4(7648,40,40,2),int4(7748,256,56,1)};
static const float4 PA[16]={float4(0.004777,0.0027317,0.13014,0.),float4(0.0091341,0.0033465,0.13843,0.),float4(0.016807,0.0036765,0.14703,0.),float4(0.025187,0.0040247,0.15593,0.),float4(0.038204,0.004777,0.16827,0.),float4(0.051269,0.0051815,0.17789,0.),float4(0.07036,0.0060488,0.18782,0.),float4(0.088656,0.0065121,0.19807,0.),float4(0.11193,0.0069954,0.20508,0.),float4(0.13014,0.007499,0.16513,0.),float4(0.14996,0.007499,0.12477,0.),float4(0.17144,0.0080232,0.095307,0.),float4(0.19462,0.0080232,0.066626,0.),float4(0.21586,0.0085681,0.046665,0.),float4(0.2462,0.0085681,0.028426,0.),float4(0.2705,0.0085681,0.016807,0.)};
float3 pal(int k,float x){x=saturate(x)*15.;int i=min((int)x,14);return lerp(PA[k*16+i].rgb,PA[k*16+i+1].rgb,x-i);}
#define P0(x) pal(0,x)
float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,4)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[9];[loop]for(int g9=0;g9<9;g9++)K9[g9]=KC[min(ko+g9,32)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=((uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,K9[1].x)+float2(d.x,d.y))-float2(K9[1].y,K9[1].z));break;}
case 1:{float2 q=(uv*float2(K9[0].x,K9[0].y)-float2(K9[0].z,K9[0].w));t.x=(int)(K9[1].x);k0=(uv*float2(K9[1].y,K9[1].z)+float2(d.x-K9[1].w,K9[2].x));break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=((uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,K9[1].x)+float2(d.x,K9[1].y))-float2(K9[1].z,K9[1].w));break;}
case 3:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);break;}
case 4:{float2 q=(uv*float2(K9[0].x,K9[0].y)-float2(K9[0].z,K9[0].w));t.x=(int)(K9[1].x);k0=(uv*float2(K9[1].y,K9[1].z)+float2(d.x-K9[1].w,K9[2].x));t.y=(int)(K9[2].y);k1=float2(K9[2].z,K9[2].w)+float2(-K9[3].x,K9[3].y)*(uv*float2(K9[3].z,K9[3].w)-float2(K9[4].x,K9[4].y));break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(min(K9[1].w,s.x*dans(((uv*float2(K9[2].x,K9[2].y)+float2(K9[2].z,K9[2].w)+float2(d.x,d.y))-float2(K9[3].x,K9[3].y)))));R=float4(lerp(float3(K9[3].z,K9[3].w,K9[4].x),float3(K9[4].y,K9[4].z,K9[4].w),pow(max(a,1e-4),K9[5].x))*c.rgb*K9[5].y,saturate(a*c.a*K9[5].z));break;}
case 1:{float g=saturate(s.x*dans((uv*float2(K9[2].y,K9[2].z)+float2(d.x-K9[2].w,K9[3].x)))*K9[3].y);float2 q=(uv*float2(K9[3].z,K9[3].w)-float2(K9[4].x,K9[4].y));float t=smoothstep(.2,.26,q.y)*smoothstep(.82,.76,q.y)*.3;R=float4(lerp(float3(K9[4].z,K9[4].w,K9[5].x),float3(K9[5].y,K9[5].z,K9[5].w),g*g)*c.rgb,saturate(g*t*c.a));break;}
case 2:{float2 z=uv-.5;float a=saturate(min(K9[2].x,s.x*dans(((uv*float2(K9[2].y,K9[2].z)+float2(K9[2].w,K9[3].x)+float2(d.x,K9[3].y))-float2(K9[3].z,K9[3].w)))));R=float4(lerp(float3(K9[4].x,K9[4].y,K9[4].z),float3(K9[4].w,K9[5].x,K9[5].y),pow(max(a,1e-4),K9[5].z))*c.rgb*K9[5].w,saturate(a*c.a*K9[6].x));break;}
case 3:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[3].y));float lu=max(c.r,max(c.g,c.b));R=float4(P0(pow(a,K9[3].z))*float3(K9[3].w,K9[4].x,K9[4].y)*lu,saturate(a*c.a*K9[4].z));break;}
case 4:{float g=saturate(s.x*dans((uv*float2(K9[4].z,K9[4].w)+float2(d.x-K9[5].x,K9[5].y)))*K9[5].z);float2 q=(uv*float2(K9[5].w,K9[6].x)-float2(K9[6].y,K9[6].z));float t=smoothstep(.3,.7,s.y)*dans(q);R=float4(lerp(float3(K9[6].w,K9[7].x,K9[7].y),float3(K9[7].z,K9[7].w,K9[8].x),g*g)*c.rgb,saturate(g*t*c.a));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
