cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float4 col:TEXCOORD1;float4 dyn:TEXCOORD2;float4 inf:TEXCOORD3;float3 nv:TEXCOORD4;nointerpolation int id:TEXCOORD5;float3 vp:TEXCOORD6;float hz:TEXCOORD7;float fo:TEXCOORD8;};
static const float4 ENT[56]={float4(0.265,0.27,131328.,0.),float4(-0.0961847,0.643308,-0.360095,87.6341),float4(-0.107202,0.37616,0.598725,-24.171),float4(0.685023,0.149194,0.0431352,155.188),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.263538),float4(0.73,0.4,132099.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,1.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.977918),float4(0.265,0.27,131333.,0.),float4(-0.0961847,0.643308,-0.360095,87.6341),float4(-0.107202,0.37616,0.598725,-24.171),float4(0.685023,0.149194,0.0431352,155.188),float4(0.,0.,0.,2.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.642643),float4(0.73,0.4,132102.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,3.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.770953),float4(0.265,0.27,131335.,0.),float4(-0.0961847,0.643308,-0.360095,87.6341),float4(-0.107202,0.37616,0.598725,-24.171),float4(0.685023,0.149194,0.0431352,155.188),float4(0.,0.,0.,4.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.642643),float4(0.73,0.4,132104.,0.),float4(-0.0961847,0.528894,-0.448352,82.9396),float4(-0.107202,0.435859,0.537154,-21.737),float4(0.685023,0.142472,0.0211076,159.345),float4(0.,0.,0.,5.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.770953),float4(0.21,0.3,133641.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,-3.),float4(0.,0.,0.,6.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.638601),float4(0.75,0.3,134155.,0.),float4(2.22045e-16,-1.,0.,0.),float4(1.,2.22045e-16,0.,0.),float4(0.,0.,1.,1.),float4(0.,0.,0.,7.),float4(0.,0.,0.,0.),float4(0.,0.,0.,0.638601)};
static const float4 CB[117]={float4(1.,1.,1.,0.),float4(1.,1.,1.,0.57591),float4(1.,1.,1.,0.82713),float4(1.,1.,1.,0.711751),float4(1.,1.,1.,0.596372),float4(1.,1.,1.,0.458898),float4(1.,1.,1.,0.305932),float4(1.,1.,1.,0.152966),float4(1.,1.,1.,8.15818e-8),float4(0.72309,0.,1.,1.),float4(0.539622,0.021052,1.,1.),float4(0.352683,0.0422693,1.,1.),float4(0.187626,0.0556452,1.,1.),float4(0.0644442,0.0529656,1.,1.),float4(-0.058738,0.050286,1.,1.),float4(-0.205687,0.0370755,1.,1.),float4(-0.362581,0.0185378,1.,1.),float4(-0.509,0.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.214796),float4(1.,1.,1.,0.442841),float4(1.,1.,1.,0.739642),float4(1.,1.,1.,0.616462),float4(1.,1.,1.,0.462346),float4(1.,1.,1.,0.308231),float4(1.,1.,1.,0.154115),float4(1.,1.,1.,0.),float4(0.918691,0.,1.,1.),float4(0.68804,0.094043,1.,1.),float4(0.393605,0.17272,1.,1.),float4(0.11726,0.236843,1.,1.),float4(-0.176301,0.270175,1.,1.),float4(-0.412936,0.281332,1.,1.),float4(-0.836466,0.279357,1.,1.),float4(-1.34077,0.22503,1.,1.),float4(-1.88844,1.28588e-7,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.833333),float4(1.,1.,1.,1.66492),float4(1.,1.,1.,2.),float4(1.,1.,1.,1.93333),float4(1.,1.,1.,1.375),float4(1.,1.,1.,0.75),float4(1.,1.,1.,0.125),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,1.25),float4(1.,1.,1.,2.),float4(1.,1.,1.,2.),float4(1.,1.,1.,1.97491),float4(1.,1.,1.,1.375),float4(1.,1.,1.,0.75),float4(1.,1.,1.,0.125),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0396666),float4(1.,1.,1.,0.0550017),float4(1.,1.,1.,0.0604299),float4(1.,1.,1.,0.065858),float4(1.,1.,1.,0.0712861),float4(1.,1.,1.,0.0765888),float4(1.,1.,1.,0.0548992),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.0755373),float4(1.,1.,1.,0.0765075),float4(1.,1.,1.,0.0774776),float4(1.,1.,1.,0.0784478),float4(1.,1.,1.,0.0794179),float4(1.,1.,1.,0.0666667),float4(1.,1.,1.,0.0333333),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.994609),float4(1.,1.,1.,1.),float4(1.,1.,1.,1.),float4(1.,1.,1.,0.922405),float4(1.,1.,1.,0.549606),float4(1.,1.,1.,0.174277),float4(1.,1.,1.,-0.0199544),float4(1.5,1.,1.,1.),float4(1.36076,1.,1.,1.),float4(1.22153,1.,1.,1.),float4(1.08229,1.,1.,1.),float4(0.943054,1.,1.,1.),float4(0.805663,1.,1.,1.),float4(0.673453,1.,1.,1.),float4(0.50038,1.,1.,1.),float4(0.0522828,1.,1.,1.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.5),float4(1.,1.,1.,0.96134),float4(1.,1.,1.,0.995426),float4(1.,1.,1.,0.834827),float4(1.,1.,1.,0.337906),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.,1.,1.,0.),float4(1.45895,1.,1.,1.),float4(1.40228,1.,1.,1.),float4(1.3456,1.,1.,1.),float4(1.28893,1.,1.,1.),float4(1.201,1.,1.,1.),float4(1.04547,1.,1.,1.),float4(0.870536,1.,1.,1.),float4(0.490688,1.,1.,1.),float4(0.0616185,1.,1.,1.)};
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
// COUCHES Melee_Hypedragon_Swipes_MI_Inspect01A|Melee_Hypedragon_Swipes_MI_Inspect02A|Melee_Hypedragon_Swipes_MI_Inspect01C|Melee_Hypedragon_Swipes_MI_Inspect02C|Melee_Hypedragon_Swipes_MI_Inspect01B|Melee_Hypedragon_Swipes_MI_Inspect02B|Melee_Hypedragon_Equip_Inspect_Line001|Melee_Hypedragon_Equip_Inspect_Line002
static const float4 KC[42]={float4(1.,1.8,1.25,-0.83328),float4(0.12698,1.,1.8,1.25),float4(-0.83328,0.12698,0.12,0.),float4(0.030922,1.1,0.013722,0.011),float4(2.2,1.,1.,0.),float4(1.,1.8,1.2,-0.49524),float4(0.00635,1.,1.8,1.2),float4(-0.49524,0.00635,0.07,0.),float4(0.018038,1.1,0.013722,0.011),float4(3.,1.,1.,0.),float4(3.,2.,2.,-0.980953),float4(0.22222,1.,2.,2.),float4(-0.980953,0.22222,0.1,0.00206),float4(0.011855,300.,2.1462,0.89999),float4(2.,1.,1.,0.),float4(3.,1.8,2.,-0.4573),float4(0.,1.,1.8,2.),float4(-0.4573,0.,0.1,0.00206),float4(0.011855,300.,2.1462,0.89999),float4(2.,1.,1.,0.),float4(4.,1.5,1.05,-0.423),float4(0.05,1.,1.5,1.05),float4(-0.423,0.05,1.,0.),float4(0.033332,10.,0.33233,0.3),float4(2.,1.,1.,0.),float4(4.,1.8,1.,-0.29303),float4(0.,1.,1.8,1.),float4(-0.29303,0.,1.,0.),float4(0.033332,10.,0.33233,0.3),float4(2.,1.,1.,0.),float4(6.,0.6,1.,-0.47),float4(0.,0.,1.,0.6),float4(1.,-0.47,0.,0.),float4(20.,0.,0.,300.),float4(2.1462,0.89999,6.,1.),float4(1.,0.,0.,0.),float4(8.,0.6,1.2,-0.47),float4(0.,0.,1.,0.6),float4(1.2,-0.47,0.,0.),float4(20.,0.,0.,300.),float4(2.1462,0.89999,6.,1.),float4(1.,0.,0.,0.)};
static const int2 TP[8]={int2(0,0),int2(1,5),int2(0,10),int2(1,15),int2(0,20),int2(1,25),int2(2,30),int2(2,36)};
Texture2D<float4> ATL:register(t4);
static const int4 TI[9]={int4(7913,20,20,2),int4(9956,56,56,3),int4(7938,20,20,2),int4(10152,56,56,3),int4(8772,112,112,3),int4(7963,20,20,2),int4(7988,112,112,3),int4(10348,20,20,2),int4(10373,112,112,3)};

float4 ps_main(OutV i):SV_TARGET{
 float nv=dot(normalize(i.nv+1e-6),normalize(-i.vp));float2 uv=i.uv;float4 c=i.col,d=i.dyn,inf=i.inf;float hz=i.hz;int3 t=0;float2 k0=0.,k1=0.,k2=0.;
 int2 tk=TP[clamp(i.id,0,7)];int tp=tk.x;int ko=(int)(i.id<0?0:tk.y);float4 K9[6];[loop]for(int g9=0;g9<6;g9++)K9[g9]=KC[min(ko+g9,41)];
 [branch] switch(tp){case 0:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=(uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,-K9[1].x)+float2(d.x,d.y));break;}
case 1:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=(uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,K9[1].x)+float2(d.x,d.y));break;}
case 2:{float2 z=uv-.5;t.x=(int)(K9[0].x);k0=(uv*float2(K9[0].y,K9[0].z)+float2(K9[0].w,K9[1].x)+float2(d.x,K9[1].y));break;}default:break;}
 float3 s=0.;
 [loop] for(int n=0;n<3;n++){
  int4 T=TI[n==0?t.x:n==1?t.y:t.z];float2 q=n==0?k0:n==1?k1:k2;bool cl=(T.w&1)!=0;q=cl?saturate(q):frac(q);
  float2 p=q*float2(T.yz)-.5;int2 a=(int2)floor(p),m=T.yz-1;float2 f=p-a;float4 v=0.;
  [loop] for(int e=0;e<4;e++){int2 b=a+int2(e&1,e>>1);if(cl)b=clamp(b,0,m);else{b=b<0?m:b;b=b>m?0:b;}uint j=b.y*T.y+b.x;uint J=T.x*16+j;v.x+=ATL.Load(int3(J%512u,J/512u,0)).r*(e&1?f.x:1.-f.x)*(e>>1?f.y:1.-f.y);}
  float r=v.x;if(T.w&2)r=r<=.04045?r/12.92:pow(abs(r+.055)/1.055,2.4);if(n==0)s.x=r;else if(n==1)s.y=r;else s.z=r;
 }
 float4 R=0.;
 [branch] switch(tp){case 0:{float2 z=uv-.5;float a=saturate(min(K9[1].y,s.x*dans((uv*float2(K9[1].z,K9[1].w)+float2(K9[2].x,-K9[2].y)+float2(d.x,d.y)))));R=float4(lerp(float3(K9[2].z,K9[2].w,K9[3].x),float3(K9[3].y,K9[3].z,K9[3].w),pow(max(a,1e-4),K9[4].x))*c.rgb*K9[4].y,saturate(a*c.a*K9[4].z));break;}
case 1:{float2 z=uv-.5;float a=saturate(min(K9[1].y,s.x*dans((uv*float2(K9[1].z,K9[1].w)+float2(K9[2].x,K9[2].y)+float2(d.x,d.y)))));R=float4(lerp(float3(K9[2].z,K9[2].w,K9[3].x),float3(K9[3].y,K9[3].z,K9[3].w),pow(max(a,1e-4),K9[4].x))*c.rgb*K9[4].y,saturate(a*c.a*K9[4].z));break;}
case 2:{float2 z=uv-.5;float a=saturate(min(K9[1].z,s.x*dans((uv*float2(K9[1].w,K9[2].x)+float2(K9[2].y,K9[2].z)+float2(d.x,K9[2].w)))));R=float4(lerp(float3(K9[3].x,K9[3].y,K9[3].z),float3(K9[3].w,K9[4].x,K9[4].y),pow(max(a,1e-4),K9[4].z))*c.rgb*K9[4].w,saturate(a*c.a*K9[5].x));break;}default:break;}
 static const float FO[8]={0.27,0.27,1.,1.,1.,1.,0.75,0.75};static const float EC[8]={1.,1.,1.,1.,1.,1.,1.,1.};static const float QU[8]={1.,1.,0.,0.,0.,0.,0.,0.};static const float FI[8]={0.,0.,.5,.5,0.,0.,.55,.55};int cc=clamp(i.id,0,7);R.rgb*=EC[cc];if(QU[cc]>0.)R.a*=pow(saturate(k0.x),1.5);if(FI[cc]>0.)R.rgb=lerp(R.rgb,max(R.r,max(R.g,R.b))*lerp(R.rgb/max(max(R.r,max(R.g,R.b)),1e-4),1.,FI[cc]),saturate(R.a*1.6));R.a*=FO[cc]*timing.z*tint.a;if(R.a<.002)discard;
 
 
 float3 E=R.rgb*R.a;float g=max(E.r,max(E.g,E.b));float bl=saturate(log2(max(g,1.)/25.)*.22)*.6;E=E*min(1.,(3.+.02*min(g,60.))/max(g,1e-4));E=lerp(E,max(E.r,max(E.g,E.b))*lerp(E/max(max(E.r,max(E.g,E.b)),1e-4),float3(1.,1.,1.),.5),bl);E=ecran(E);float A=saturate(max(R.a,max(E.r,max(E.g,E.b))));return float4(E/max(A,1e-3),A*i.fo);}
OutV vs_main(InV v){OutV o=vs_droite(v);o.pos.x*=MIR;return o;}
