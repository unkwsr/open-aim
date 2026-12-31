#define midasMode float4(0,0,0,0)
#define midasScroll float4(0,0,0,0)
#define reconCamo float4(0,0,0,0)
#define kuronami float4(0,0,0,0)
#define champsParams float4(0,0,0,0)
#define champions_source_emission(a,b,c,d,e,f,g) float3(0,0,0)
#define soulstrife_emission(a,b,c,d) (d)
#define gaia_blue_emission(a,b,c,d) float3(0,0,0)
#define apply_kuronami_after_lighting(a,b,c,d) (a)
#define apply_champions_blade(a,b) (a)
float3 lin(float3 c){return lerp(c/12.92,pow(max((c+.055)/1.055,0),2.4),step(.04045,c));}
// Lueur : couleur pure ajoutee a la lumiere recue, coupee a 1 (comme a l'ecran dans Valorant).
float3 aj(float3 b,float3 e){return srgb(saturate(lin(b)+max(e,0)));}
// Activite 0..1 : sortie, recharge, tir, inspection.
float pic(float t,float a,float b,float c){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(b,c,t));}
float act(){return saturate(.8*pic(skinTimes.x,0,.35,1.1)+.6*pic(skinTimes.y,.1,.9,2.4)+.7*skinAction.w+.5*pic(skinState.y,.1,.8,3.5));}
// Reflet du decor : sol sombre, ciel clair.
float env(float3 n,float3 V){float y=dot(reflect(-V,n),skyUp.xyz);return lerp(.08,1,smoothstep(-.25,.95,y));}
float3 reflet(Pixel i,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float s=lerp(.1,.85,iridescenceMask.Sample(materialSampler,i.uv).g),r=env(n,V);float ao=ormMap.Sample(materialSampler,i.uv).r;return s*ao*(.11*r*r+.10*pow(1-saturate(dot(n,V)),4))*float3(.95,.97,1.05);}
float4 verre(Pixel i,float3 b,float3 n,float3 V,float3 t,float op,float br,float3 e){
 float f=pow(1-saturate(abs(dot(n,V))),4),r=env(n,V);
 float3 c=lin(b)*.6+t*br*(.12+.55*r*r)+f*.25*r+e;
 return float4(srgb(saturate(c)),saturate(op*.85+f*.4+max(e.r,max(e.g,e.b))));}
float3 cristal(Pixel i,float3 n,float3 V,float3 G[16],float til,float2 pan,float m1,float m2,float fum,float3 crack){
 float2 p=V.xy*.06;
 float raw=srgb(iridescenceGradient.Sample(materialSampler,i.uv*til+p+viewTime.x*pan).rrr).r;
 float x=saturate(raw)*15;int a=int(floor(x));float3 g=lerp(G[a],G[min(a+1,15)],frac(x));
 float m=srgb(iridescenceMask.Sample(materialSampler,i.uv).rrr).r;
 float s=m1>m2?smoothstep(m2,max(m1,m2+.01),raw):1;
 float cr=pow(saturate(iridescenceMask.Sample(materialSampler,i.uv).r),.66);
 return (g*s*fum+cr*crack)*(1+.8*act());}
// Nuages (M_MonkeyKing_Cloud_Flat) : k = 0 fond, 1 brume, 2 bandes, 3 grand nuage ; reglages et degrade officiels de Riot
static const float3 LN[8]={float3(0.6038,0.5972,0.552),float3(0.491,0.521,0.5333),float3(0.4564,0.5089,0.4851),float3(0.4452,0.4793,0.4397),float3(0.4397,0.4397,0.3968),float3(0.305,0.3325,0.3372),float3(0.3095,0.3095,0.3231),float3(0.2623,0.2664,0.2789)};
float3 degr(float t){t=saturate(t)*7;int a=int(floor(t));return lerp(LN[a],LN[min(a+1,7)],frac(t));}
float2 forme(int k,float2 u){if(k==3)return iridescenceGradient.Sample(materialSampler,u).rg;float3 b=iridescenceMask.Sample(materialSampler,u).rgb;if(k==2)return b.rg;float2 c=glowMap.Sample(materialSampler,u).rg;return k==0?float2(b.b,c.r):c.gg;}
// Presence 0..1 : pousse a la sortie, rentre puis repousse a la recharge (courbes FXC de Riot)
float pousse(float a,float b){float e=skinTimes.x,r=skinTimes.y,k=1;if(e>=0&&e<b)k=smoothstep(a,b,e);if(r>=0&&r<2.6)k*=max(1-smoothstep(.12,.40,r),smoothstep(1.5,2.0,r));return k;}
float perl(float2 u){return iridescenceGradient.Sample(materialSampler,u).b;}
float4 nuage(Pixel i,float3 n,float3 V){
 float t=viewTime.x;int k=int(floor(i.uv.x*.5+.0001));float2 u=i.uv-float2(2*k,0);
 float4 pa=k==3?float4(2,-1,-.07,0):k==2?float4(.5,-1,-.05,0):k==1?float4(.7,1.2,-.02,-.05):float4(3,-1,-.1,0);
 float4 di=k==3?float4(.7,.28,-.01,-.04):k==2?float4(.6,.1,-.01,.05):k==1?float4(.6,2,.05,-.05):float4(1,.28,-.01,.05);
 float4 tm=k==3?float4(.5,.1,-.06,-.02):k==2?float4(.35,.1,-.02,.01):float4(.25,.25,-.04,-.02);float2 th=k==3?float2(.2,.45):k==2?float2(.4,.4):float2(.3,.3);
 float2 fu=k==3?float2(.2,.2):k==2?float2(.35,.45):k==1?float2(.2,.4):float2(.25,.3);
 float2 q=u*pa.xy+t*pa.zw+(perl(u*di.xy+t*di.zw)-.72)*(k==1?.1:.08);float m=smoothstep(th.x,th.x+th.y,perl(u*tm.xy+t*tm.zw));
 float2 f0=forme(k,q),fx=forme(k,q+float2(.012,0)),fy=forme(k,q+float2(0,.03));float h=lerp(f0.r,f0.g,m),hx=lerp(fx.r,fx.g,m)-h,hy=lerp(fy.r,fy.g,m)-h;
 float a=k==1?.35*smoothstep(.1,1.1,h)*smoothstep(0,.1,u.y):smoothstep(0,k==2?.22:.3,h)*(k==0?.6:k==2?.45:.74);
 a*=smoothstep(0,fu.x,u.x)*smoothstep(0,fu.y,1-u.x);
 float o=k==2?.5*(1-smoothstep(0,.8,h)):saturate(.20+(hx+hy)*2.4-.22*h);
 a*=lerp(1.,.22,smoothstep(.55,.92,abs(dot(normalize(cross(ddx(i.p),ddy(i.p))+1e-9),V))));a*=pousse(.36,.85);if(k==0)return float4(srgb(float3(.002,.003,.008)),.55*smoothstep(0,.4,u.y)*smoothstep(0,.6,1-u.y)*pousse(1.,1.78));
 return float4(srgb(degr(o)*.55),saturate(a));}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){float k=pousse(.36,1.1);if(k<1){float3 q=i.localPos;float b=.5+.25*sin(q.x*3.1+q.z*2.3)+.25*sin(q.y*2.7-q.z*1.9);if(b>=k)discard;}return base;}
float b2(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3-2*f);float4 h=frac(sin(float4(dot(a,float2(12.99,78.23)),dot(a+float2(1,0),float2(12.99,78.23)),dot(a+float2(0,1),float2(12.99,78.23)),dot(a+1,float2(12.99,78.23))))*43758.55);return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);}
float cle(float t,float a,float b,float c,float v){return t<a||t>c?0:v*(t<b?(t-a)/(b-a):(c-t)/(c-b));}
// Baton qui s'embrase : courbes AppearSK / Staff "Emissive" de Riot (sortie, 4 pulsations a la recharge)
float3 lueur(Pixel i,float nv,float or1){float e=skinTimes.x,r=skinTimes.y,f=skinTimes.z,a=0;
 if(e>=0)a=max(cle(e,.09,.52,.78,1.)*step(e,.78),e<.78?.153:cle(e,.77,.78,1.12,.153));if(e>=0&&e<.09)a=0;if(e>=0)a=max(a,cle(e,.09,.52,.86,1.));
 if(r>=0)a=max(max(cle(r,.09,.25,.48,.62),cle(r,.68,.84,1.02,1.)),max(cle(r,1.08,1.23,1.30,.86),cle(r,1.26,1.39,1.75,.96)));if(f>=0)a=max(a,.5*(1-smoothstep(.03,.30,f)));
 float2 q=float2(i.localPos.x*.22-viewTime.x*5.,i.localPos.y*.45+i.localPos.z*.3);float o=smoothstep(.30,.75,b2(q)*.65+b2(q*2.3+4.)*.35),ao=ormMap.Sample(materialSampler,i.uv).r,al=dot(lin(colorMap.Sample(materialSampler,i.uv).rgb),float3(.3,.6,.1));
 float gr=or1*(1-smoothstep(.06,.20,al))*(.55+.45*o),tu=(1-or1)*smoothstep(.15,.85,nv)*(.55+.45*o),bord=pow(1-nv,2.5)*(.35+.5*o); // gravures du metal, tube du baton, contour
 float k=saturate(a*(gr*1.3+tu*1.35+bord*.8+.10*o));return k*lerp(float3(1,.16,.03),float3(1,.60,.13),saturate(k*1.25-.15))+pow(k,4)*.22;}
// Metal comme dans Valorant : la texture Riot sans teinte ajoutee, seulement l'ombre et le reflet du decor
float3 prof(Pixel i,float3 b,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float m=ormMap.Sample(materialSampler,i.uv).b;float3 al=lin(colorMap.Sample(materialSampler,i.uv).rgb),c=lin(b);float r=env(n,V);float3 me=lerp(al,dot(al,float3(.3,.6,.1)).xxx,.18)*(.10+1.05*r*r+.9*pow(r,8.));return srgb(saturate(lerp(al*clamp(dot(c,1)/max(dot(al,1),.04),.2,1.75)*.95,me,m*.85)));}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){return nuage(i,n,V);}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=prof(i,base.rgb,V);
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=prof(i,base.rgb,V);
 {float o1=ormMap.Sample(materialSampler,i.uv).b;base.rgb=aj(base.rgb,lueur(i,nv,o1));} base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 return r;}
