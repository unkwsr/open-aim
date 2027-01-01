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
 c.xy+=v.uv*190.*abs(k);c.xyz*=.55;o.p=mul(projection,c);o.uv=v.uv*190.;o.q=float3(timing.x/0.13,ads,.37);return o;}

float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=1*(ads>.5?.62:1)*(.94+.06*al);q/=z;

 float r=length(q),a=atan2(q.y,q.x)+0.2+al*0.25;float ouv=1-pow(1-saturate(t*5+.35),2),fin=1-smoothstep(.3,1,t);
 float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.5));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float g=0,d=0;
 g+=.5*exp(-r*r/2500);

 {float lo=82*ouv,u=x/lo;float b=bruit(float2(x*.006-t*.9,y*.009+al)),w=12*(.35+1.5*sqrt(saturate(u+.05)))*(1-.8*saturate(u));float y2=y+(b-.5)*19.2*saturate(u*2);g+=1.25*exp(-pow(y2/max(w,.8),2))*smoothstep(-.12,.02,u)*(1-smoothstep(.55,1.05,u+.35*(b-.5)));}


 {float b=bruit(q*.0065+al)*.6+bruit(q*.013-t*.2)*.4;float m=smoothstep(.42,.62,b+.35*exp(-r*r/4200)-.12-r*.0035)*(1-smoothstep(50,95,r));d=m*0;g+=m*0.35*.6;}
 float co=exp(-r*r/144);
 float3 c=float3(0.2821,0.8817,1)*g+float3(0.8564,0.9763,1)*(1.3*co+.75*smoothstep(.75,1.6,g));
 c*=1-.85*d*(1-co);float bord=1-smoothstep(.8,1,r*z/(ads>.5?75:110));
 return float4(saturate(c)*fin*bord,saturate(d*fin*bord));}

float seg(float2 q,float2 a,float2 b){float2 e=b-a;return (e.x*(q.y-a.y)-e.y*(q.x-a.x))/max(length(e),1e-3);}
float2 eclats0(float2 q){float2 r=float2(-99,0);float d;
 d=min(min(min(min(seg(q,float2(232.5,2.7),float2(226.8,6.4)),seg(q,float2(226.8,6.4),float2(173.5,7.2))),seg(q,float2(173.5,7.2),float2(166.8,-5.1))),seg(q,float2(166.8,-5.1),float2(189.2,-21.3))),seg(q,float2(189.2,-21.3),float2(232.5,2.7)));if(d>r.x)r=float2(d,0.0);
 d=min(min(min(min(seg(q,float2(200.2,17.9),float2(187.2,35.4)),seg(q,float2(187.2,35.4),float2(150.2,22.7))),seg(q,float2(150.2,22.7),float2(154.8,14.9))),seg(q,float2(154.8,14.9),float2(194.2,13.9))),seg(q,float2(194.2,13.9),float2(200.2,17.9)));if(d>r.x)r=float2(d,0.7);
 d=min(min(min(min(min(seg(q,float2(174.2,-25.3),float2(170.2,-17.3)),seg(q,float2(170.2,-17.3),float2(137.2,-0.8))),seg(q,float2(137.2,-0.8),float2(108.5,-4.3))),seg(q,float2(108.5,-4.3),float2(117.2,-33.3))),seg(q,float2(117.2,-33.3),float2(127.0,-40.3))),seg(q,float2(127.0,-40.3),float2(174.2,-25.3)));if(d>r.x)r=float2(d,0.4);
 d=min(min(min(min(seg(q,float2(143.8,25.9),float2(116.2,50.4)),seg(q,float2(116.2,50.4),float2(70.2,18.4))),seg(q,float2(70.2,18.4),float2(75.0,7.7))),seg(q,float2(75.0,7.7),float2(139.0,12.7))),seg(q,float2(139.0,12.7),float2(143.8,25.9)));if(d>r.x)r=float2(d,0.1);
 d=min(min(min(min(min(seg(q,float2(104.5,-39.3),float2(97.2,-8.3)),seg(q,float2(97.2,-8.3),float2(91.5,-2.3))),seg(q,float2(91.5,-2.3),float2(43.8,-4.1))),seg(q,float2(43.8,-4.1),float2(45.8,-14.1))),seg(q,float2(45.8,-14.1),float2(97.0,-45.6))),seg(q,float2(97.0,-45.6),float2(104.5,-39.3)));if(d>r.x)r=float2(d,0.8);
 d=min(min(min(seg(q,float2(58.5,64.4),float2(8.2,27.7)),seg(q,float2(8.2,27.7),float2(11.5,16.2))),seg(q,float2(11.5,16.2),float2(35.8,14.4))),seg(q,float2(35.8,14.4),float2(58.5,64.4)));if(d>r.x)r=float2(d,0.5);
 d=min(min(min(seg(q,float2(48.5,-70.1),float2(38.0,-13.1)),seg(q,float2(38.0,-13.1),float2(0.2,4.2))),seg(q,float2(0.2,4.2),float2(2.2,-11.6))),seg(q,float2(2.2,-11.6),float2(48.5,-70.1)));if(d>r.x)r=float2(d,0.2);
 return r;}
float4 flamme(float2 q,float t){
 float2 p=float2(-q.x,q.y)/.64;p.x+=2;float o=smoothstep(0,.6,t);p/=float2(lerp(.6,1,o),lerp(.8,1,o));float2 r=eclats0(p);r.x+=lerp(3.2,0,o);
 float m=smoothstep(-.7,.9,r.x),fin=1-smoothstep(.75,1,t),lo=length(q),hal=max(exp(-pow(max(-r.x,0)/11,2))*.4+.42*exp(-lo*lo/1500),1-smoothstep(12,24,lo));
 float3 c=lerp(float3(.03,.9,.98),float3(.45,1,1),saturate(.75*(1-p.x/110)+.55*r.y-.2));c=lerp(float3(.03,.9,.98),c,m);
 return float4(c,max(m,hal)*fin);}
float4 ps_main(P i):SV_TARGET{params=i.q;float2 q=float2(i.uv.x,-i.uv.y);if(length(q)>190.)discard;float4 f=i.q.x>=1.||i.q.y<.5?0:skinFlash(q);if(i.q.y<.5&&i.q.x<1.){float2 D[3]={float2(-1,0),float2(-.64,.77),float2(-.87,.5)};float3 L=float3(150,62,95);float g=0;[unroll]for(int k=0;k<3;k++){float u=dot(q,D[k])/L[k],w=dot(q,float2(D[k].y,-D[k].x));if(u>0.&&u<1.)g=max(g,exp(-pow(w/(6.*(1.-u)+2.2),2.))*smoothstep(1.,.75,u));}g*=smoothstep(1.,.85,i.q.x);f.rgb=saturate(f.rgb+float3(0.2821,0.8817,1.0000)*g*1.3);}
 float a=saturate(max(f.a,max(f.r,max(f.g,f.b))));float4 o=float4(a>0.?saturate(f.rgb/max(a,.001)):0,a);if(i.q.y<.5&&i.q.x<1.){float4 k=flamme(q,i.q.x);float ra=saturate(f.a>0?f.a:max(f.r,max(f.g,f.b)));float A=k.a+ra*(1-k.a);o=float4(lerp(float3(.03,.9,.98),k.rgb,k.a/max(A,.001)),A);}if(o.a<.004)discard;return o;}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
