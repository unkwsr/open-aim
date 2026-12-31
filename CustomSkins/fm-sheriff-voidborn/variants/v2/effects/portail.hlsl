cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float3 cS=float3(0.13,0.008,0.004),cM=float3(0.93,0.13,0.04),cH=float3(1,0.36,0.14),cN=float3(0.006,0.001,0.001);
static const float A=1.02,B=1.98;
P vs_droite(V v){P o;float sc=length(modelView[0].xyz);float s=modelView[2][3]<0.?-1.:1.;float t=timing.x;float g=smoothstep(A,A+.10,t);
 float4 p=float4((9.4+v.uv.x*11.*g)*4.4*sc,(-3.9+v.uv.y*10.6*g)*4.4*sc,s*132.*sc,1);o.p=mul(projection,p);o.uv=v.uv*1.12;o.q=float3(t,g,0);return o;}
float ligne(float x,float l){return exp(-x*x/(l*l));}
float4 ps_main(P i):SV_TARGET{float t=i.q.x;if(t<A||t>B+.13)discard;float r=length(i.uv);float2 d=i.uv/max(r,1e-3);float a=atan2(d.y,d.x)/6.2831853;
 float fe=smoothstep(B-.10,B+.03,t),n=fb(d*2.3+float2(t*1.1,-t*.8)),m=vn(d*5.+float2(-t*2.,t*1.5)+3.);
 float pt=pow(vn(d*3.7+float2(t*1.7,t*.9)+9.),4.)*.32+pow(1.-abs(2.*vn(d*4.1-t*1.3)-1.),9.)*.05;
 float forme=.60+.26*(n-.5)+.07*(m-.5)+pt;float bord=lerp(forme,.09+.24*pow(1.-abs(2.*frac(a*9.+m*.5+n*.6)-1.),1.6)*(.3+1.2*m),fe)*(1.-smoothstep(B+.04,B+.11,t));
 float x=bord-r;float voile=.5+.5*vn(d*9.+r*5.-t*3.);
 // halo d'encre dehors, disque noir a la fermeture
 float halo=(1.-smoothstep(0.,.075+.05*n,-x))*.92;float ta=pow(1.-abs(2.*fb(d*3.1+float2(r*1.7-t*.8,t*.5+r))-1.),6.)*(1.-smoothstep(.06,.24,-x))*.5;
 float fd=.42+.42*fb(i.uv*2.4+3.)+.10*vn(i.uv*9.);float disque=(1.-smoothstep(fd-.09,fd+.05,r))*smoothstep(B-.10,B-.02,t)*(1.-smoothstep(B+.05,B+.13,t));
 if(x<0.){float k=saturate(max(max(halo*(1.-fe),ta*(1.-fe)),disque));if(k<.01)discard;float3 e=pow(cM,2.2)*.35*ligne(x,.018);return float4(srgb(e+pow(cS,2.2)*.02),k);}
 float stries=.55+.45*vn(d*7.+float2(r*2.-t*3.,t)),ne=fb(i.uv*2.6+float2(t*.9,-t*.6));
 float3 H=pow(cH,2.2),M=pow(cM,2.2),Sb=pow(cS,2.2);
 float3 c=Sb*.10+M*.13*stries*smoothstep(.30,.75,ne)*smoothstep(-.35,.35,i.uv.x-i.uv.y*.5+.15);
 c+=M*(.95*exp(-x/.055)*(.65+.5*m)+.22*exp(-x/.15)*stries);c=lerp(c,H,ligne(x-.022,.017+.012*n)*.95);
 float2 g=floor(i.uv*13.+float2(t*1.2,-t*1.6));float2 fr=frac(i.uv*13.+float2(t*1.2,-t*1.6))-.5;c+=H*step(.955,hs(g))*smoothstep(.10,.03,length(fr));
 return float4(srgb(saturate(c)),1.);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
