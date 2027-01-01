cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float4 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float x){return frac(sin(x*12.9898)*43758.5453);}
float h2(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(h2(a),h2(a+float2(1,0)),f.x),lerp(h2(a+float2(0,1)),h2(a+1.),f.x),f.y);}
static const float3 CT=float3(0,11,4.6);static const float K=.64,DEB=.80,FIN=7.25;
// axe du faisceau : entre le cote de la carte et le haut de l'arme (cercle presque couche, comme Riot)
static const float3 AX=float3(cos(.54),sin(.54),0),AY=float3(-sin(.54),cos(.54),0);
float4 vue(float3 p){return mul(modelView,float4(p,1));}
// plan perpendiculaire a la carte : h = hauteur au-dessus de la carte
float4 anneau(float2 d,float r,float h,float w){float c=cos(w),s=sin(w);float2 e=float2(d.x*c-d.y*s,d.x*s+d.y*c)*r;return vue(CT+(AX*h+AY*e.y+float3(0,0,e.x))*K);}
P vs_droite(V v){P o;float t=timing.x-DEB,fin=timing.x-FIN;int l=int(v.p.z+.5);float k=length(modelView[0].xyz),a=0.;float4 c=0;float s=v.n.y;
 float g=saturate(t/.28);g=1.-pow(1.-g,3.);float vie=smoothstep(0.,.10,t)*(1.-smoothstep(-.02,.10,fin));float r=lerp(.35,1.,g)*(1.+.12*smoothstep(-.1,.1,fin));
 if(l==1){c=anneau(v.p.xy,31.*r,5.*g,.22*t);a=1.;}
 else if(l==0){c=anneau(v.p.xy,50.*r,1.*g,-.13*t+.5);a=.72;}
 else if(l==3){c=anneau(v.p.xy,36.*r,-5.*g,.09*t+.3);a=.16;}
 else if(l==2){c=anneau(v.p.xy,13.5*r,17.*g,-.16*t);a=1.;}
 else if(l==10){c=anneau(v.p.xy,33.*r,2.5,0.);c.xyz*=.5;a=1.;}
 else if(l==11){float3 b0=vue(CT+AX*.8).xyz,b1=vue(CT+AX*16.*g*K).xyz;float2 d=normalize(b1.xy-b0.xy+1e-5);float y=v.p.y*.5+.5;float3 m=lerp(b0,b1,y);m.xy+=float2(-d.y,d.x)*v.p.x*k*lerp(2.5,.8,y);c=float4(m,1);a=1.;}
 else if(l==12){c=vue(CT+AX*1.2);float e=smoothstep(-.12,.03,fin)*(1.-smoothstep(.05,.42,fin));c.xy+=v.p.xy*k*float2(8.+14.*e,5.5+9.5*e);c.xyz*=.5;a=max(vie*(.62+.06*sin(t*5.)),e);vie=1.;}
 else if(l==13){c=vue(CT+AX*17.*g*K);c.xy+=v.p.xy*k*3.1;a=1.;}
 else if(l==14){c=vue(CT+AX*17.*g*K);c.xy+=(v.p.xy*1.1+float2(0,s<1.5?3.4:-3.4))*k;a=.95;}
 else{float per=1.3+1.3*hs(s),u=t/per+hs(s+2.);float cy=floor(u),f=u-cy,q=s+cy*17.3;float an=hs(q+1.)*6.2832,ra=6.+27.*sqrt(hs(q+4.));c=vue(CT+(AX*(-2.+20.*hs(q+6.)+3.*f)+AY*sin(an)*ra+float3(0,0,cos(an)*ra))*K);c.xy+=v.p.xy*k*(.28+.95*pow(hs(q+9.),3.));a=sin(3.1416*f);a*=a;}
 a*=vie;bool ko=a<=.003||t<=0.;o.p=ko?float4(0,0,-1,1):mul(projection,c);o.uv=v.uv;o.q=float4(v.n.x,ko?0.:a,l,t);return o;}
float etoile(float2 p){p=abs(p);float m=pow(p.x,.62)+pow(p.y,.62);return m;}
float4 ps_main(P i):SV_TARGET{float3 T=float3(1.0000,0.1000,0.0500);float a=i.q.y,t=i.q.w;int l=int(i.q.z+.5);float I=0.;float3 c=T;
 if(l<4){float x=i.q.x;float plein=smoothstep(.04,.22,x),bord=smoothstep(.45,.95,x);
  if(l==0){c=lerp(T*1.05,1.,.05+.35*bord);I=.62*plein+.38*bord;}
  else if(l==3){c=lerp(T,1.,.35);I=.7*plein+.3*bord;}
  else{c=lerp(T*1.1,1.,.42+.55*bord);I=.80*plein+.3*bord;}
  I=saturate(I)*a;}
 else if(l==10){float r=length(i.uv);if(r>1.)discard;float2 d=i.uv/max(r,1e-3);float n=vn(d*3.1+float2(t*.13,-t*.1))*.6+vn(d*7.+float2(-t*.2,t*.17))*.4;float ray=smoothstep(.36,.95,n+.12*vn(float2(r*6.-t*1.6,n*5.)));
  float brume=ray*exp(-r*2.1)*.95+exp(-r*r*7.)*.35;float voile=.17*smoothstep(1.,.75,r);I=saturate(brume*.72+voile*1.5)*a;c=lerp(T*.35,lerp(T,1.,.32),saturate(brume*1.5));}
 else if(l==11){float y=i.uv.y*.5+.5,x=abs(i.uv.x);float w=exp(-x*x*16.),h=exp(-x*x*3.5)*(1.-x);I=saturate(w+h*.55)*a*smoothstep(0.,.04,y)*lerp(1.,.72,y);c=lerp(T,1.,saturate(w*1.05));}
 else if(l==12){float r=length(i.uv);if(r>1.)discard;float k=exp(-r*r*6.5);I=saturate(k*1.5+.25*exp(-r*2.5))*(1.-smoothstep(.75,1.,r))*a;c=lerp(T,1.,saturate(k*1.7));}
 else if(l==13){float m=etoile(i.uv);float f=1.-smoothstep(.80,.88,m),b=f*smoothstep(.55,.82,m);float hal=exp(-dot(i.uv,i.uv)*7.)*.45;I=saturate(f+hal)*a;c=lerp(lerp(T,1.,.15),1.,saturate(b+f*exp(-dot(i.uv,i.uv)*30.)));}
 else if(l==14){float2 p=abs(i.uv);float m=pow(p.x*1.7,.75)+pow(p.y,.75);I=(1.-smoothstep(.78,.92,m))*a;c=lerp(T,1.,.8);}
 else{float2 p=abs(i.uv);float r=dot(p,p);I=saturate(exp(-(p.x*p.y*70.+r*6.))*1.4-.05)*a*smoothstep(1.,.7,max(p.x,p.y));c=lerp(T,1.,.75);}
 if(I<.012)discard;return float4(srgb(saturate(c)),saturate(I));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
