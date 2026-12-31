cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 q:TEXCOORD0;nointerpolation float4 a:TEXCOORD1;nointerpolation float4 b:TEXCOORD2;nointerpolation float4 r:TEXCOORD3;nointerpolation float o:TEXCOORD4;};
// profil de la lame dans l'os Center_Mass_A : pointe, large, base (y, z milieu, demi-largeur)
static const float3 L[4]={float3(18.35,1.9,.05),float3(12.5,2.04,1.13),float3(6.,2.28,1.65),float3(0.,2.3,2.3)};
P vs_droite(V v){P o=(P)0;float3 cx=mul(modelView,float4(1.,0.,0.,0.)).xyz,cz=mul(modelView,float4(0.,0.,1.,0.)).xyz;
 o.o=smoothstep(.1,.9,length(cx)/max(length(cz),1e-6));float2 e=float2(540.*projection._m11/projection._m00,540.);float2 S[4];float R[4];float z0=0.,z3=0.;bool ko=o.o<.02;
 [loop] for(int k=0;k<4;k++){float3 a=mul(modelView,float4(0.,L[k].x,L[k].y,1.)).xyz,b=mul(modelView,float4(0.,L[k].x,L[k].y+L[k].z,1.)).xyz;float4 A=mul(projection,float4(a,1.)),B=mul(projection,float4(b,1.));
  if(A.w<=.001||B.w<=.001)ko=true;S[k]=A.xy/max(A.w,.001)*e;R[k]=length(B.xy/max(B.w,.001)*e-S[k]);if(k==0||k==3){float4 F=mul(projection,float4(a*1.03,1.));float z=F.z/max(F.w,.001);if(k==0)z0=z;else z3=z;}}
 float2 d=S[3]-S[0];float l=max(length(d),1.);d/=l;float m=95.;float2 u=v.uv;float s=lerp(-m,l+m,u.y);o.q=S[0]+d*s+float2(-d.y,d.x)*(u.x*2.-1.)*(m+R[1]);
 o.a=float4(S[0],S[1]);o.b=float4(S[2],S[3]);o.r=float4(R[0],R[1],R[2],R[3]);o.p=ko?float4(2.,2.,2.,1.):float4(o.q/e,lerp(z0,z3,s/l),1.);return o;}
float2 seg(float2 q,float2 a,float2 b,float ra,float rb){float2 u=b-a;float h=saturate(dot(q-a,u)/max(dot(u,u),1e-3));return float2(length(q-a-u*h)-lerp(ra,rb,h),h);}
float4 ps_main(P i):SV_TARGET{float2 x=seg(i.q,i.a.xy,i.a.zw,i.r.x,i.r.y),y=seg(i.q,i.a.zw,i.b.xy,i.r.y,i.r.z),z=seg(i.q,i.b.xy,i.b.zw,i.r.z,i.r.w);
 float f=lerp(1.,.8,x.y),d=x.x;if(y.x<d){d=y.x;f=lerp(.8,.55,y.y);}if(z.x<d){d=z.x;f=lerp(.55,.3,z.y);}d=max(d,0.);
 float g=f*(.71*exp(-d/20.)+.29*exp(-d/5.))*(1.-smoothstep(60.,92.,d));float3 h=float3(0.142,0.026,0.475)*g*i.o*timing.z*tint.a;
 float3 c=pow(.18+h,.4545)-.4587;return float4(c,1.);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
