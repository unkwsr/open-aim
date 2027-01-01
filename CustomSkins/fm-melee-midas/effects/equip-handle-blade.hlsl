cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;float3 cd:SV_CullDistance;};
static const float4 ENT[84]={float4(0.65,0.05,131328.,0.),float4(-3.44509e-16,1.,-4.21902e-32,-4.21885e-16),float4(1.,3.44509e-16,1.22465e-16,1.9),float4(1.22465e-16,0.,-1.,1.5),float4(0.,0.,0.,0.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.280692),float4(0.,0.31,132099.,0.),float4(-2.22045e-16,-1.,0.,-4.21885e-16),float4(1.,-2.22045e-16,0.,1.9),float4(0.,0.,1.,1.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.197231),float4(0.65,0.05,132099.,0.),float4(-3.44509e-16,1.,-4.21902e-32,-4.21885e-16),float4(1.,3.44509e-16,1.22465e-16,1.9),float4(1.22465e-16,0.,-1.,1.5),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.280692),float4(0.,0.325,132352.,0.),float4(-2.22045e-16,-1.,0.,-4.21885e-16),float4(1.,-2.22045e-16,0.,1.9),float4(0.,0.,1.,1.),float4(0.,0.,0.,0.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.805459),float4(0.65,0.6,132870.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.746951),float4(0.65,0.65,133384.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.921196),float4(0.,0.31,132362.,0.),float4(-2.22045e-16,-1.,0.,-4.21885e-16),float4(1.,-2.22045e-16,0.,1.9),float4(0.,0.,1.,1.),float4(0.,0.,0.,4.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.805459),float4(0.65,0.05,134155.,0.),float4(-3.44509e-16,1.,-4.21902e-32,-4.21885e-16),float4(1.,3.44509e-16,1.22465e-16,1.9),float4(1.22465e-16,0.,-1.,1.5),float4(0.,0.,0.,5.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.280692),float4(0.65,0.05,132362.,0.),float4(-3.44509e-16,1.,-4.21902e-32,-4.21885e-16),float4(1.,3.44509e-16,1.22465e-16,1.9),float4(1.22465e-16,0.,-1.,1.5),float4(0.,0.,0.,4.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.280692),float4(0.,0.31,134155.,0.),float4(-2.22045e-16,-1.,0.,-4.21885e-16),float4(1.,-2.22045e-16,0.,1.9),float4(0.,0.,1.,1.),float4(0.,0.,0.,5.36),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.805459),float4(0.65,0.08,134669.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,6.),float4(0.,0.,0.,0.1),float4(0.,0.,0.,0.389778),float4(0.,0.35,134671.,0.),float4(1.,0.,0.,0.),float4(0.,2.22045e-16,1.,0.),float4(0.,-1.,2.22045e-16,0.),float4(0.,0.,0.,7.),float4(0.,0.,0.,0.1),float4(0.,0.,0.,0.596743)};
static const float4 CB[144]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.997853),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.884574),float4(1.,1.,1.,0.467797),float4(1.,1.,1.,0.136126),float4(1.,1.,1.,0.),float4(0.979767,1.,1.,1.),float4(0.346839,1.,1.,1.),float4(-0.0126482,1.,1.,1.),float4(-0.0140676,1.,1.,1.),float4(-0.015487,1.,1.,1.),float4(-0.0169064,1.,1.,1.),float4(-0.0183258,1.,1.,1.),float4(-0.018908,1.,1.,1.),float4(-0.018908,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.166667),float4(1.,1.,1.,0.333333),float4(1.,1.,1.,0.4),float4(1.,1.,1.,0.4),float4(1.,1.,1.,0.4),float4(1.,1.,1.,0.255416),float4(1.,1.,1.,0.0799695),float4(1.,1.,1.,0.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(0.997888,1.52974,1.,1.),float4(1.,1.,1.,1.),float4(0.369884,1.,1.,1.),float4(0.00978821,1.,1.,1.),float4(0.00328137,1.,1.,1.),float4(-0.00322546,1.,1.,1.),float4(-0.00973229,1.,1.,1.),float4(-0.0162391,1.,1.,1.),float4(-0.018908,1.,1.,1.),float4(-0.018908,1.,1.,1.),float4(1.,1.,1.,1.5),float4(1.,1.,1.,1.47587),float4(1.,1.,1.,1.28988),float4(0.957463,0.957463,0.957463,0.912968),float4(0.675399,0.675399,0.675399,0.499978),float4(0.320868,0.320868,0.320868,0.200888),float4(0.133538,0.133538,0.133538,0.0892402),float4(0.0354208,0.0354208,0.0354208,0.0242205),float4(3.85626e-10,3.85626e-10,3.85626e-10,0.),float4(-1.1,0.8,1.,1.),float4(-0.77125,0.929277,1.,1.),float4(-0.4425,0.98854,1.,1.),float4(-0.11375,0.897582,1.,1.),float4(0.215,0.619918,1.,1.),float4(0.54375,0.360341,1.,1.),float4(0.8725,0.17334,1.,1.),float4(1.20125,0.0590086,1.,1.),float4(1.53,0.02,1.,1.),float4(1.,1.,1.,1.50112),float4(0.963634,0.963634,0.963634,1.50111),float4(0.89502,0.89502,0.89502,1.50105),float4(0.775696,0.775696,0.775696,1.50082),float4(0.603487,0.603487,0.603487,1.48743),float4(0.402569,0.402569,0.402569,1.33124),float4(0.210855,0.210855,0.210855,0.724083),float4(0.0645875,0.0645875,0.0645875,0.213111),float4(3.69071e-8,3.69071e-8,3.69071e-8,0.),float4(-1.,0.5,1.,1.),float4(-0.659827,0.4375,1.,1.),float4(-0.319653,0.375,1.,1.),float4(-0.00894254,0.3125,1.,1.),float4(0.244712,0.25,1.,1.),float4(0.498367,0.1875,1.,1.),float4(0.686729,0.125,1.,1.),float4(0.844516,0.0625,1.,1.),float4(0.998893,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.416667),float4(1.,1.,1.,0.833333),float4(1.,1.,1.,0.995921),float4(1.,1.,1.,0.989122),float4(1.,1.,1.,0.583127),float4(1.,1.,1.,0.238147),float4(1.,1.,1.,0.0544475),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.416667),float4(1.,1.,1.,0.833333),float4(1.,1.,1.,1.00279),float4(1.,1.,1.,1.00744),float4(1.,1.,1.,0.981963),float4(1.,1.,1.,0.44696),float4(1.,1.,1.,0.106995),float4(1.,1.,1.,0.),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(0.97898,1.81309,0.815206,1.0616),float4(10.,3.595,1.46,0.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,1.),float4(10.,3.595,1.46,0.34149),float4(10.,3.595,1.46,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(2.,0.719,0.292,0.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,1.),float4(2.,0.719,0.292,0.34149),float4(2.,0.719,0.292,0.)};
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
// COUCHES Melee_Midas_Knifelight_A_MI|Melee_VCT25Season_swordlight_D_01_MI3|Midas_Melee_GunBody_UV1_01_MI1|Midas_AK_GunBody_Crystal_Broken_Inst1_2|Melee_Midas_Knifelight_A_MI1(lum)|Melee_Midas_Knifelight_A_MI2(lum)|Melee_Midas_Knifelight_1_MI2(lum)|Melee_Midas_Knifelight_1_MI1(lum)
static const float4 KC[39]={float4(2.,0.,0.,1.),float4(0.,0.033333,1.,0.11667),float4(0.,6.,6.,1.),float4(3.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(3.,0.0795,0.03,5.),float4(2.75,0.5,6.,1.),float4(1.,0.,0.,0.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(1.,5.,1.,0.),float4(0.,1.,1.,1.),float4(0.,0.,0.,0.),float4(1.,1.,3.,0.625),float4(0.15,8.,2.4688,0.625),float4(2.,1.,1.,0.),float4(4.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,0.),float4(0.,5.,1.,0.),float4(0.,1.,1.,1.),float4(0.,0.,0.,0.),float4(1.,1.,1.,0.34255),float4(0.03,1.,0.44705,0.052083),float4(2.,1.,1.,0.),float4(6.,0.,0.,2.5),float4(0.71875,0.125,5.,1.5333),float4(1.,6.,6.,1.),float4(7.,0.,0.,1.5),float4(0.,0.025,1.5,0.64757),float4(0.22135,4.,6.,1.),float4(8.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(8.,2.876,1.168,1.),float4(10.,0.,0.,2.),float4(0.719,0.292,1.,0.)};
static const int2 TP[8]={int2(0,0),int2(1,3),int2(2,9),int2(2,18),int2(0,27),int2(3,30),int2(4,33),int2(5,37)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[11]={int4(1456,8,8,2),int4(3570,40,40,2),int4(3670,40,40,3),int4(3470,40,40,2),int4(3770,40,40,2),int4(3870,40,40,2),int4(3970,112,112,3),int4(4754,112,112,3),int4(5538,40,40,2),int4(5638,40,40,2),int4(5638,40,40,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,7)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[9];[loop]for(int g9=0;g9<9;g9++)K9[g9]=KC[min(ko+g9,38)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=uv+float2(K9[0].y,d.x-K9[0].z);break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y+float2(K9[2].w,d.x-K9[3].x);t.y=(int)(K9[3].y);k1=float2(z.x*K9[3].z-z.y*K9[3].w,z.x*K9[4].x+z.y*K9[4].y)*float2(K9[4].z,K9[4].w)+.5+float2(K9[5].x,K9[5].y)+float2(K9[5].z,K9[5].w)*inf.y;break;}
case 3:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=uv+float2(K9[0].y,K9[0].z);break;}
case 4:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 5:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=uv+float2(K9[0].y,K9[0].z);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate((s.x));R=float4(lerp(float3(K9[0].w,K9[1].x,K9[1].y),float3(K9[1].z,K9[1].w,K9[2].x),pow(max(a,1e-4),K9[2].y))*c.rgb*K9[2].z,saturate(a*c.a*K9[2].w));break;}
case 1:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));R=float4(lerp(float3(K9[3].x,K9[3].y,K9[3].z),float3(K9[3].w,K9[4].x,K9[4].y),pow(max(a,1e-4),K9[4].z))*c.rgb*K9[4].w,saturate(a*c.a*K9[5].x));break;}
case 2:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[6].x)*pow(saturate(s.y),K9[6].y));R=float4(lerp(float3(K9[6].z,K9[6].w,K9[7].x),float3(K9[7].y,K9[7].z,K9[7].w),pow(max(a,1e-4),K9[8].x))*c.rgb*K9[8].y,saturate(a*c.a*K9[8].z));break;}
case 3:{float2 z=uv-.5;float a=saturate((s.x));R=float4(lerp(float3(K9[0].w,K9[1].x,K9[1].y),float3(K9[1].z,K9[1].w,K9[2].x),pow(max(a,1e-4),K9[2].y))*c.rgb*K9[2].z,saturate(a*c.a*K9[2].w));break;}
case 4:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 5:{float2 z=uv-.5;float a=saturate((s.x));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[0].w,K9[1].x,K9[1].y)*lu,saturate(a*c.a*K9[1].z));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 if(i.id==4||i.id==5||i.id==6||i.id==7){float3 E=ecran(R.rgb*R.a);float m=max(max(E.r,max(E.g,E.b)),1e-3);return float4(E/m,m*i.fo);}
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
