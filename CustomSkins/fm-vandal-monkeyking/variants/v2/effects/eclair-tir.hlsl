cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
static const float4 params4=float4(0,0,.37,0);
float bruit(float2 p){return fb(p*24.);}
static float3 params;
P vs_droite(V v){P o;float4 c=mul(modelView,float4(0,0,0,1));float4 h=mul(projection,c);float ads=smoothstep(.2,.1,length(h.xy/h.w));float k=c.z/(projection[1][1]*540.);
 c.xy+=v.uv*126.*abs(k);c.xyz*=.55;o.p=mul(projection,c);o.uv=v.uv*126.;o.q=float3(timing.x/0.11,ads,.37);return o;}

float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=1*(ads>.5?.62:1)*(.94+.06*al);q/=z;

 float r=length(q),a=atan2(q.y,q.x)+0.2+al*0.25;float ouv=1-pow(1-saturate(t*5+.35),2),fin=1-smoothstep(.3,1,t);
 float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.5));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float g=0,d=0;
 g+=.5*exp(-r*r/2116);

 {float lo=86*ouv,u=x/lo;float b=bruit(float2(x*.006-t*.9,y*.009+al)),w=12*(.35+1.5*sqrt(saturate(u+.05)))*(1-.8*saturate(u));float y2=y+(b-.5)*19.2*saturate(u*2);g+=1.25*exp(-pow(y2/max(w,.8),2))*smoothstep(-.12,.02,u)*(1-smoothstep(.55,1.05,u+.35*(b-.5)));}

 [unroll]for(int i=0;i<7;i++){float h=frac(sin(i*12.99+al*3)*437.5);float an=i*.9+al*2;float2 c=float2(cos(an),sin(an))*(14+60*h)*(.3+t*1.1);float2 e=abs(q-c);g+=0.4*smoothstep(4.5,1.5,e.x*1.2+e.y)*(.5+h*.5);}
 {float b=bruit(q*.0065+al)*.6+bruit(q*.013-t*.2)*.4;float m=smoothstep(.42,.62,b+.35*exp(-r*r/4200)-.12-r*.0035)*(1-smoothstep(50,95,r));d=m*0;g+=m*0.15*.6;}
 float co=exp(-r*r/169);
 float3 c=float3(0.0531,0.1932,1)*g+float3(0.8106,0.8386,1)*(1.3*co+.75*smoothstep(.75,1.6,g));
 c*=1-.85*d*(1-co);float bord=1-smoothstep(.8,1,r*z/(ads>.5?77:113));
 return float4(saturate(c)*fin*bord,saturate(d*fin*bord));}

float4 ps_main(P i):SV_TARGET{params=i.q;float2 q=float2(i.uv.x,-i.uv.y);if(length(q)>126.)discard;float4 f=i.q.x>=1.?0:skinFlash(q);if(i.q.y<.5&&i.q.x<1.){float2 D[3]={float2(-1,0),float2(-.64,.77),float2(-.87,.5)};float3 L=float3(120,52,50);float g=0;[unroll]for(int k=0;k<3;k++){float u=dot(q,D[k])/L[k],w=dot(q,float2(D[k].y,-D[k].x));if(u>0.&&u<1.)g=max(g,exp(-pow(w/(5.*(1.-u)+1.6),2.))*smoothstep(1.,.75,u));}g*=smoothstep(1.,.6,i.q.x);f.rgb=saturate(f.rgb+float3(0.0531,0.1932,1.0000)*g*1.3);}
 float a=saturate(max(f.a,max(f.r,max(f.g,f.b))));if(a<.004)discard;return float4(a>0.?saturate(f.rgb/max(a,.001)):0,a);}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
