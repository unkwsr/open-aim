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
 if(skinState.x<=0)return a;int l=int(skinState.x+.5);
 float m=saturate(me*2.8);float3 up=normalize(skyUp.xyz);float nv=saturate(dot(n,v));ro=clamp(ro,.16,1);
 float3 L=normalize(up*.9+float3(-.45,.1,.55)),L2=normalize(up*.35+float3(.8,0,.25)),R=reflect(-v,n);
 float h=dot(n,up)*.5+.5,y=dot(R,up),d=saturate(dot(n,L)),d2=saturate(dot(n,L2));float3 H=normalize(v+L);
 float s=pow(saturate(dot(n,H)),exp2(8*(1-ro)+1));float3 r;
 [branch]if(l==2||l==5){// jade : diffusion douce, reflet large
  c=colorMap.Sample(materialSampler,i.uv).rgb;// texture Riot telle quelle (le moteur l'eclaircit)
  r=pow(max(c,0),1)*1.9*(.30+.42*h+.34*d+.06*d2)*lerp(1,ao,.6)+(.012*smoothstep(.1,.95,y)+.05*s*(1-ro)*(1-ro)+.03*pow(1-nv,4))*float3(.92,1,.97);
 }else{
  float w=lerp(.16,.6,ro),e=.12+.42*smoothstep(-w,w,y+.05)+.95*(1-.6*ro)*exp(-pow((y-.42)/(.13+.22*ro),2))+.30*pow(saturate(dot(R,L2)),6);
  float3 dif=c*(lerp(float3(.13,.125,.13),float3(.36,.38,.42),h)+.48*d*float3(1,.97,.92)+.10*d2);
  float3 g=lerp(c,dot(c,float3(.3,.6,.1)),.17);float3 or_=g*lerp(float3(1.05,.94,.72),float3(1,1,1),saturate(e))*e*1.02+g*s*lerp(.1,.9,1-ro);
  r=lerp(dif+.03*s,or_,m)*lerp(1,ao*ao,.8);}
 return fmTon(r)+display_emission(float3(1,1,1),gl)*fmEm(l);}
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
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 static const float3 G[16]={float3(0,0,0),float3(0,0,0),float3(0,0,0),float3(0,0,0),float3(0.0039,0.0078,0.0118),float3(0.0118,0.0275,0.0431),float3(0.0196,0.0392,0.0627),float3(0.0275,0.051,0.0824),float3(0.0235,0.051,0.1059),float3(0.0235,0.051,0.1255),float3(0.0196,0.0471,0.1412),float3(0.0157,0.0431,0.1608),float3(0.0196,0.051,0.1765),float3(0.0235,0.0588,0.1961),float3(0.0275,0.0667,0.2118),float3(0.0314,0.0745,0.2235)};
 float3 e=cristal(i,n,V,G,0.2,float2(0.02,0.05),0.5,0,1.2,float3(0,0,0));
 return float4(aj(base.rgb,e*0.25),1);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 float r=env(n,V);float3 c=(float3(0.0075,0.0095,0.0729)*0.6+float3(0.162,0.2561,0.85)*0.1*pow(nv,1.4))*lerp(.4,1.3,smoothstep(-.7,.9,dot(n,skyUp.xyz)))*(1+.4*act())+(.55*pow(saturate(dot(n,normalize(V+normalize(skyUp.xyz)*1.6))),60)+.10*r*r*r+.12*pow(1-nv,4))*float3(.95,.97,1.05);return float4(srgb(saturate(c)),1);
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l>3){int id=int(floor(i.uv.x)),ps=skinTimes.w<0?0:min(7,int(skinTimes.w*28+.5));if(id>0&&id!=ps+1)discard;}
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;[branch]if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 float4 base=float4(0,0,0,1);
 [branch]if(!(l==3)){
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
