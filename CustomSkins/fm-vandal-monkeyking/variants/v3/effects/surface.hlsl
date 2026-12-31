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
float fmEm(int l){return 1;}
float3 fmTon(float3 c){float m=max(c.r,max(c.g,c.b));float k=m<=.6?1:(.6+.4*(1-exp(-(m-.6)/.4)))/m;return c*k;}
float3 fmLum(float3 a,Pixel i,float3 n,float3 v,float3 c,float ro,float me,float ao,float3 gl){
 if(skinState.x<=0)return a;
 float m=saturate(me*2.5);float3 up=normalize(skyUp.xyz);float nv=saturate(dot(n,v));ro=clamp(ro,.16,1);
 float3 L=normalize(up*.9+float3(-.45,.1,.55)),L2=normalize(up*.35+float3(.8,0,.25));
 float h=dot(n,up)*.5+.5;float3 dif=c*(1-.82*m)*(lerp(float3(.13,.125,.13),float3(.36,.38,.42),h)+.48*saturate(dot(n,L))*float3(1,.97,.92)+.10*saturate(dot(n,L2)));
 float3 cs=c*pow(saturate(c/max(max(c.r,max(c.g,c.b)),.001)),.55*m);float3 f0=lerp(.03,cs,m),R=reflect(-v,n);float y=dot(R,up),w=lerp(.12,.75,ro);
 float e=lerp(.05,.62,smoothstep(-w,w,y-.05))+.75*(1-ro)*exp(-pow((y-.32)/(.10+.3*ro),2));
 float3 H=normalize(v+L);float p=exp2(9*(1-ro)+1);float s=pow(saturate(dot(n,H)),p)*lerp(.18,1.5,1-ro);
 float3 r=(dif+(e*lerp(.45,1.45,m)*env_brdf_approx(f0,ro,nv)+f0*s))*lerp(1,ao,.85);
 return fmTon(r)+display_emission(float3(1,1,1),gl)*fmEm(int(skinState.x+.5));}
#undef apply_champions_blade
#define apply_champions_blade(a,b) fmLum(a,i,n,v,color.rgb,roughness,metalness,orm.r,glow)
#define champsRef (skinState.x>0?float4(0,0,0,1):champsRef)
float3 lin(float3 c){return lerp(c/12.92,pow(max((c+.055)/1.055,0),2.4),step(.04045,c));}
// Lueur : couleur pure ajoutee a la lumiere recue, coupee a 1 (comme a l'ecran dans Valorant).
float3 aj(float3 b,float3 e){return srgb(saturate(lin(b)+max(e,0)));}
// Activite 0..1 : sortie, recharge, tir, inspection.
float pic(float t,float a,float b,float c){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(b,c,t));}
float act(){return saturate(.8*pic(skinTimes.x,0,.35,1.1)+.6*pic(skinTimes.y,.1,.9,2.4)+.7*skinAction.w+.5*pic(skinState.y,.1,.8,3.5));}
// Reflet du decor : sol sombre, ciel clair.
float env(float3 n,float3 V){float y=dot(reflect(-V,n),skyUp.xyz);return lerp(.08,1,smoothstep(-.25,.95,y));}
float3 reflet(Pixel i,float3 V){return 0;}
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
static const float3 LN[8]={float3(0.117,0.5776,0.9301),float3(0.147,0.3564,0.4564),float3(0.1559,0.2307,0.2384),float3(0.117,0.1878,0.2086),float3(0.0865,0.1529,0.1812),float3(0.0595,0.1195,0.159),float3(0.0395,0.0908,0.1356),float3(0.0262,0.063,0.117)};
float3 degr(float t){t=saturate(t)*7;int a=int(floor(t));return lerp(LN[a],LN[min(a+1,7)],frac(t));}
float2 forme(int k,float2 u){if(k==3)return iridescenceGradient.Sample(materialSampler,u).rg;float3 b=iridescenceMask.Sample(materialSampler,u).rgb;if(k==2)return b.rg;float2 c=glowMap.Sample(materialSampler,u).rg;return k==0?float2(b.b,c.r):c.gg;}
// Presence 0..1 : pousse a la sortie, rentre puis repousse a la recharge (courbes FXC de Riot)
float pousse(float a,float b){float e=skinTimes.x,r=skinTimes.y,k=1;if(e>=0&&e<b)k=smoothstep(a,b,e);if(r>=0&&r<2.8)k*=max(1-smoothstep(.2,.7,r),smoothstep(1.95,2.45,r));return k;}
float perl(float2 u){return iridescenceGradient.Sample(materialSampler,u).b;}
float4 nuage(Pixel i,float3 n,float3 V){
 float t=viewTime.x;int k=int(floor(i.uv.x*.5+.0001));float2 u=i.uv-float2(2*k,0);
 float4 pa=k==3?float4(2,-1,-.07,0):k==2?float4(.5,-1,-.05,0):k==1?float4(.7,1.2,-.02,-.05):float4(3,-1,-.1,0);
 float4 di=k==3?float4(.7,.28,-.01,-.04):k==2?float4(.6,.1,-.01,.05):k==1?float4(.6,2,.05,-.05):float4(1,.28,-.01,.05);
 float4 tm=k==3?float4(.5,.1,-.06,-.02):k==2?float4(.35,.1,-.02,.01):float4(.25,.25,-.04,-.02);float2 th=k==3?float2(.2,.45):k==2?float2(.4,.4):float2(.3,.3);
 float2 fu=k==3?float2(.2,.2):k==2?float2(.35,.45):k==1?float2(.2,.4):float2(.25,.3);
 float2 q=u*pa.xy+t*pa.zw+(perl(u*di.xy+t*di.zw)-.72)*(k==1?.1:.08);float m=smoothstep(th.x,th.x+th.y,perl(u*tm.xy+t*tm.zw));
 float2 f0=forme(k,q),fx=forme(k,q+float2(.012,0)),fy=forme(k,q+float2(0,.03));float h=lerp(f0.r,f0.g,m),hx=lerp(fx.r,fx.g,m)-h,hy=lerp(fy.r,fy.g,m)-h;
 float a=k==1?.35*smoothstep(.1,1.1,h)*smoothstep(0,.1,u.y):smoothstep(0,k==2?.22:.3,h)*(k==0?.6:.92);
 a*=smoothstep(0,fu.x,u.x)*smoothstep(0,fu.y,1-u.x);
 float o=k==2?.6*(1-smoothstep(0,.8,h)):saturate(.32+(hx+hy)*2.2-.25*h);
 a*=pousse(.35,1.0);
 return float4(srgb(degr(o)*.95),saturate(a));}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){float k=pousse(.45,1.1);if(k<1){float3 q=i.localPos;float b=.5+.25*sin(q.x*3.1+q.z*2.3)+.25*sin(q.y*2.7-q.z*1.9);if(b>=k)discard;}base.rgb=aj(base.rgb,float3(.206,.427,.787)*1.5*pow(1-nv,3));return base;}
float3 lueur(Pixel i,float nv){float e=skinTimes.x,r=skinTimes.y,f=skinTimes.z,a=0;
 if(e>=0)a=smoothstep(.36,.6,e)*(1-smoothstep(.9,2.1,e));if(r>=0)a=max(a,max(.55*smoothstep(1.4,1.55,r)*(1-smoothstep(1.6,1.85,r)),smoothstep(1.92,2.04,r)*(1-smoothstep(2.1,2.8,r))));if(f>=0)a=max(a,.6*(1-smoothstep(.05,.32,f)));
 float o=.5+.5*sin(i.localPos.z*.16+viewTime.x*9);return a*lerp(float3(.02,.3,.4),float3(.1,.85,.95),saturate(o*.6*nv))*(.15+.85*o);}
// Or et rouge plus profonds, comme l'etalonnage de Valorant
float3 prof(float3 b){float3 c=lin(b);return srgb(saturate(lerp(dot(c,float3(.21,.72,.07)).xxx,c,1.3)*.74));}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){return nuage(i,n,V);}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=prof(base.rgb);
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,lueur(i,nv)); base.rgb=prof(base.rgb);
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 float4 base=float4(0,0,0,1);
 [branch]if(true){
 color.rgb=glowMask.w+(1.0-glowMask.w)*pow(max(color.rgb,0),surface.x);
 if(glowMask.y>.5&&glowMask.y<1.5)color.rgb=pow(max(color.rgb,0),.75)*float3(1.12,1.05,.99);
 if(armTint.w>0&&armMaskInfo.y<=0)color.rgb=lerp(color.rgb,color.rgb*armTint.rgb*1.4,.45);
 float3 n=sample_normal(i),orm=ormMap.Sample(materialSampler,i.uv).rgb,glow=glowMap.Sample(materialSampler,i.uv).rgb;
 if(surface.w>.5){orm=float3(glow.r,orm.g,orm.r);glow=color.rgb*glow.g;}
 if(iridescence.w>1.5)color.rgb=saturate(color.rgb+iridescence.z*blend_iridescence_grad(n,i.p));
 else if(iridescence.z>0){
  float facing=saturate(dot(n,-normalize(i.p))),q=facing+color.r*iridescence.x;
  float3 gradient=iridescenceGradient.Sample(materialSampler,float2(q,q)).rgb;
  float weight=saturate(pow(max(iridescenceMask.Sample(materialSampler,i.uv).r,0),iridescence.y)*iridescence.z);
  color.rgb=saturate(lerp(color.rgb,gradient,weight));}
 float roughness=max(.06,material.z*orm.g),metalness=saturate(material.w*orm.b);float3 v=-normalize(i.p);
 if(surface.z<.5&&iridescence.w>1.5)glow*=blend_iridescence_grad(n,i.p);
 float3 rgb=fmLum(float3(0,0,0),i,n,v,color.rgb,roughness,metalness,orm.r,glow);
 if(lightingFlags.x>0&&champsRef.w<.5){rgb=aces(rgb);float gray=dot(rgb,float3(.2126,.7152,.0722));rgb=lerp(rgb,gray,.08*smoothstep(.65,1,gray));}
 float brightness=glowMask.z>0?glowMask.z:1.0;
 base=float4(srgb(rgb)*brightness,1);}
 result=skinShade(i,base);return true;}
// ps_main ne passe plus jamais ici pour cette matiere : copies mortes retirees (chargement plus rapide)
#define skinShade(a,b) (b)
#undef apply_champions_blade
#define apply_champions_blade(a,b) (a)
#undef champsRef
