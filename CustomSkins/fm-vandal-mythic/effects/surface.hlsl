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
float fmEm(int l){return (l==1||l==2)?0:1;}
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
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*3*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*3*(1+.6*act())),1);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float3 alb(Pixel i){return lin(colorMap.Sample(materialSampler,i.uv).rgb);}
// Panneaux Riot (1P_Mythic_MAT_v2) : dragon peint sur un plan dans l'arme (echelle 27, decalage 20 / 20.2), feu qui defile sur un plan plus profond.
float4 atlas(float2 q,float d,float2 gx,float2 gy){return iridescenceGradient.SampleGrad(materialSampler,float2(q.x*.5+d*.5,q.y),gx*float2(.5,1),gy*float2(.5,1));}
float2 tuile(float2 q){return frac(q)*.99+.005;}
float4 panneau(Pixel i,float4 r,float3 V){
 {float3 c=lin(r.rgb);float q=smoothstep(.1,.28,c.r)*smoothstep(.45,.7,(c.r-c.b)/max(c.r,.001));r.rgb=srgb(c*lerp(.62,1,q));} // corps : teinte inchangee ; braises : plein eclat
 float3 p1=ddx(i.p),p2=ddy(i.p),l1=ddx(i.localPos),l2=ddy(i.localPos);float2 gx=float2(-l1.x,-l1.z)/27,gy=float2(-l2.x,-l2.z)/27;
 float m=smoothstep(.35,.75,srgb(iridescenceMask.Sample(materialSampler,i.uv).rrr).r);
 float3 df=colorMap.Sample(materialSampler,i.uv).rgb;m*=smoothstep(.45,.75,(df.r-df.b)/max(df.r,.001));
 [branch]if(m<=.002)return r;
 // regard dans le repere de l'arme
 float3 N=cross(p1,p2),M=cross(l1,l2);N/=max(length(N),1e-12);M/=max(length(M),1e-12);float3 D=-V;float a11=dot(p1,p1),a12=dot(p1,p2),a22=dot(p2,p2),b1=dot(D,p1),b2=dot(D,p2),de=max(a11*a22-a12*a12,1e-20);
 float3 d=l1*((b1*a22-b2*a12)/de)+l2*((b2*a11-b1*a12)/de)+M*dot(D,N)*(length(l1)/max(length(p1),1e-9));d=normalize(d);
 float2 g=d.xz/max(abs(d.y),.22);
 float2 A=i.localPos.xz+g*(abs(i.localPos.y)-1.75),B=i.localPos.xz+g*(abs(i.localPos.y)-1.75+3);
 float2 u=float2(20-A.x,20.2-A.y)/27,w=float2(20-B.x,20.2-B.y)/27;u.y+=.004*sin(viewTime.x*2.5);
 // feu Riot : FireCrawlA01 deforme par Noise_01, colorie par la table a paliers Mythic_Gradient_Steps
 float t=viewTime.x,no=srgb(atlas(tuile(w*2+float2(0,-.1*t)),1,gx*2,gy*2).ggg).g-.6;
 float2 q=w*float2(.9,1)+float2(-.02,.08)*t+no*float2(.22,.30);float fe=atlas(tuile(q),1,gx,gy).r;
 float3 pas=float3(.30,.03,.004)*smoothstep(.018,.03,fe);pas=lerp(pas,float3(.30,.17,.02),smoothstep(.05,.075,fe));pas=lerp(pas,float3(.42,.35,.13),smoothstep(.15,.19,fe));
 float3 fond=df*1.3+pas;
 // dragon : 4 points par pixel pour des bords nets sans escalier
 float4 dr=0;float de2=0;
 [unroll]for(int e=0;e<4;e++){float2 h=e==0?float2(.125,.375):e==1?float2(-.375,.125):e==2?float2(.375,-.125):float2(-.125,-.375);
  float2 x=u+h.x*gx+h.y*gy,xc=clamp(x,.003,.997);float s=step(abs(x.x-.5),.497)*step(abs(x.y-.5),.497);
  float4 y=atlas(xc,0,gx*.6,gy*.6);y.a*=s;dr+=float4(y.rgb*y.a,y.a)*.25;de2+=atlas(xc,1,gx*.6,gy*.6).b*y.a*.25;}
 float3 o=fond*(1-dr.a)+dr.rgb*(1.05+2.2*de2)+de2*float3(.25,.2,.1);
 return float4(srgb(saturate(lerp(lin(r.rgb),o,m))),r.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 r=panneau(i,r,V);return r;}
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
