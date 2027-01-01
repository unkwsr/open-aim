cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[112]={float4(-0.0001,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,61.3961),float4(0.,0.,0.,-0.760138),float4(0.,6.1344,-3.31331,0.),float4(0.,0.,0.,0.),float4(0.,0.229439,0.192899,0.818759),float4(-0.142957,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,62.0028),float4(0.,0.,0.,-0.334043),float4(0.,7.4703,-2.84806,0.),float4(0.,0.,0.,0.),float4(0.,0.850196,-0.0946186,0.346966),float4(-0.285814,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,66.9051),float4(0.,0.,0.,-0.669414),float4(0.,6.97064,-2.91727,0.),float4(0.,0.,0.,0.),float4(0.,0.356409,-0.0132927,0.602537),float4(-0.428671,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,58.1709),float4(0.,0.,0.,-0.727151),float4(0.,5.60872,-2.03211,0.),float4(0.,0.,0.,0.),float4(0.,0.215533,0.101879,0.247986),float4(-0.571529,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,48.9229),float4(0.,0.,0.,2.75698),float4(0.,7.77823,-4.1375,0.),float4(0.,0.,0.,0.),float4(0.,0.830898,-0.130851,0.744768),float4(-0.714386,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,28.9133),float4(0.,0.,0.,1.17781),float4(0.,5.4716,-2.17117,0.),float4(0.,0.,0.,0.),float4(0.,0.517714,0.197784,0.362004),float4(-0.857243,1.,131328.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,54.956),float4(0.,0.,0.,-0.751555),float4(0.,7.65471,-3.84692,0.),float4(0.,0.,0.,0.),float4(0.,0.741787,0.191855,0.580716),float4(-0.0001,1.,196864.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,86.1276),float4(0.,0.,0.,-3.29849),float4(0.,0.00000102695,-4.4722,0.),float4(0.,0.,0.,0.),float4(0.,0.134469,0.131224,0.587777),float4(-0.5001,1.,196864.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,88.939),float4(0.,0.,0.,-3.16387),float4(0.,0.00000132086,-5.7521,0.),float4(0.,0.,0.,0.),float4(0.,0.474482,0.183729,0.966797),float4(0.,0.,327940.,0.),float4(-2.22045e-16,1.22465e-16,1.,0.),float4(1.,-2.2963e-7,2.22045e-16,0.),float4(2.2963e-7,1.,-1.22465e-16,0.),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.32591),float4(0.,0.,327942.,0.),float4(1.,0.,0.,0.),float4(0.,1.,-2.2963e-7,0.),float4(0.,2.2963e-7,1.,0.),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.0169188),float4(0.,0.,327943.,0.),float4(0.,0.,1.,0.),float4(-1.,2.2963e-7,0.,54.2115),float4(-2.2963e-7,-1.,0.,0.0000124486),float4(0.,0.,0.,3.),float4(0.,0.,0.,5.),float4(0.,-0.25,0.,0.560856),float4(0.,0.,327944.,0.),float4(1.,0.,0.,0.),float4(0.,1.,-2.2963e-7,0.),float4(0.,2.2963e-7,1.,0.),float4(0.,0.,0.,4.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.461891),float4(0.,0.,327945.,0.),float4(1.,0.,0.,0.),float4(0.,1.,-2.2963e-7,0.),float4(0.,2.2963e-7,1.,0.),float4(0.,0.,0.,5.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.428022),float4(0.,0.,327946.,0.),float4(1.,0.,0.,0.),float4(0.,1.,-2.2963e-7,0.),float4(0.,2.2963e-7,1.,0.),float4(0.,0.,0.,6.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.262147),float4(0.,0.,327947.,0.),float4(0.,0.,1.,0.),float4(-1.,2.2963e-7,0.,54.2115),float4(-2.2963e-7,-1.,0.,0.0000124486),float4(0.,0.,0.,7.),float4(0.,0.,0.,-1.),float4(0.,-0.25,0.,0.0245946)};
static const float4 CB[108]={float4(0.40455,3.63524,5.,0.),float4(0.40455,3.63524,5.,0.21875),float4(0.40455,3.63524,5.,0.4375),float4(0.40455,3.63524,5.,0.455357),float4(0.40455,3.63524,5.,0.375),float4(0.451862,2.92883,5.,0.28125),float4(0.499174,2.22242,5.,0.1875),float4(0.546487,1.51602,5.,0.09375),float4(0.593799,0.80961,5.,5.35714e-8),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.216667,0.,0.,0.),float4(0.433333,0.,0.,0.),float4(0.65,0.,0.,0.),float4(0.866667,0.,0.,0.),float4(1.08333,0.,0.,0.),float4(1.32857,0.,0.,0.),float4(1.65,0.,0.,0.),float4(2.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.25,0.,0.,0.),float4(0.5,0.,0.,0.),float4(0.75,0.,0.,0.),float4(1.,0.,0.,0.),float4(1.25,0.,0.,0.),float4(1.5,0.,0.,0.),float4(1.75,0.,0.,0.),float4(2.,0.,0.,0.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.,3.,47.,0.2),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.42,2.4,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(0.09,0.865999,3.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(5.,5.,5.,1.),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(0.35,0.35,0.35,0.3),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1),float4(1.,5.5,8.,0.1)};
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
// COUCHES Sov_Melee_Smoke_MI|Melee_Sovereign2_BladeGlow_Inst|Sov2_MeleeLinesMI|Melee_Sovereign2_Glow_MI|Sov2_MeleeHandleLinesMI|MI_Sov2_Melee_Glowline_NewMask_2_Backup|MI_Sov2_Melee_Glowline_NewMask|Sov2_Melee_BladeGlow_MI2
static const float4 KC[27]={float4(0.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(0.08091,0.72705,1.,1.),float4(1.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,1.),float4(1.,1.,1.,1.),float4(3.,10.,2.,2.),float4(5.,6.,4.,1.),float4(1.6,1.6,0.,0.),float4(3.,10.,2.,2.2),float4(7.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,8.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(1.,1.,1.,1.),float4(7.,1.,0.,0.),float4(1.,1.,1.,0.),float4(0.,0.,0.,8.),float4(1.,0.,0.,1.),float4(1.,1.,0.,0.),float4(0.,0.,1.,1.),float4(1.,1.,1.,1.),float4(5.,4.,1.,0.)};
static const int2 TP[8]={int2(0,0),int2(0,4),int2(1,8),int2(2,9),int2(1,11),int2(3,12),int2(3,19),int2(4,26)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[9]={int4(1344,40,40,2),int4(1444,40,40,2),int4(2044,32,32,3),int4(2108,64,64,2),int4(1544,48,48,3),int4(1688,48,48,2),int4(1832,48,48,0),int4(2464,40,40,0),int4(2564,40,40,2)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,7)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[7];[loop]for(int g9=0;g9<7;g9++)K9[g9]=KC[min(ko+g9,26)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;break;}
case 1:{t.x=(int)(K9[0].x);k0=uv*float2(.4,K9[0].y);t.y=(int)(K9[0].z);k1=float2(.5,uv.x);break;}
case 2:{t.x=(int)(K9[0].x);k0=uv+inf.y*float2(-.1,-.1);t.y=(int)(K9[0].y);k1=uv+inf.y*float2(.1,.1);t.z=(int)(K9[0].z);k2=float2(K9[0].w-uv.y,uv.x);break;}
case 3:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=float2(z.x*K9[0].y-z.y*K9[0].z,z.x*K9[0].w+z.y*K9[1].x)*float2(K9[1].y,K9[1].z)+.5+float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)*inf.y;t.y=(int)(K9[2].w);k1=float2(z.x*K9[3].x-z.y*K9[3].y,z.x*K9[3].z+z.y*K9[3].w)*float2(K9[4].x,K9[4].y)+.5+float2(K9[4].z,K9[4].w)+float2(K9[5].x,K9[5].y)*inf.y;break;}
case 4:{t.x=(int)(K9[0].x);k0=uv+inf.y*float2(-.1,-.1);t.y=(int)(K9[0].y);k1=float2(K9[0].z-uv.y,uv.x);break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[2].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[3].x,K9[3].y,K9[3].z)*lu,saturate(a*c.a*K9[3].w));break;}
case 1:{float n=pow(max(1e-4,s.x),.206);float a=pow(max(1e-4,s.y),K9[0].w)*n;R=float4(c.rgb,saturate(a*c.a));break;}
case 2:{float n=s.x*s.y;R=float4(c.rgb*(.4+K9[1].x*n),saturate(s.z*(.12+K9[1].y*n)*c.a));break;}
case 3:{float2 z=uv-.5;float a=saturate(pow(saturate(s.x),K9[5].z)*pow(saturate(s.y),K9[5].w));float lu=max(c.r,max(c.g,c.b));R=float4(float3(K9[6].x,K9[6].y,K9[6].z)*lu,saturate(a*c.a*K9[6].w));break;}
case 4:{float n=pow(max(1e-4,s.x),.2);R=float4(c.rgb,saturate(s.y*n*c.a));break;}default:break;}
 R.a*=timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
