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
static const float3 DG[17]={float3(0,0,0),float3(0,0,0),float3(0,0,0),float3(0.0745,0,0),float3(0.3843,0,0),float3(0.6902,0,0),float3(0.8706,0.098,0.0118),float3(0.9333,0.2863,0.0353),float3(0.9922,0.4745,0.0588),float3(0.8824,0.3765,0.0392),float3(0.7922,0.2549,0.0824),float3(0.7412,0.1333,0.1333),float3(0.6863,0,0),float3(0.5647,0.0314,0.0314),float3(0.4471,0.0588,0.0588),float3(0.3255,0.0863,0.0863),float3(0.2039,0.1176,0.1176)};
float3 deg(float x){x=saturate(x)*16;int a=int(x);return lin(lerp(DG[a],DG[min(a+1,16)],frac(x)));}
float ledE(float t){if(t<0||t>0.8)return 1;float r=1;if(t>=0)r=lerp(1,0.3,saturate((t-0)/0.1400));if(t>=0.14)r=lerp(0.3,5,saturate((t-0.14)/0.3470));if(t>=0.487)r=lerp(5,1,saturate((t-0.487)/0.3130));return r;}
float ledR(float t){if(t<0||t>2.0)return 1;float r=1;if(t>=0)r=lerp(1,0.15,saturate((t-0)/0.4000));if(t>=0.4)r=lerp(0.15,0.15,saturate((t-0.4)/1.3150));if(t>=1.715)r=lerp(0.15,5,saturate((t-1.715)/0.1000));if(t>=1.815)r=lerp(5,1,saturate((t-1.815)/0.1850));return r;}
float ledI(float t){if(t<0||t>2.0)return 1;float r=1;if(t>=0)r=lerp(1,1,saturate((t-0)/0.5370));if(t>=0.537)r=lerp(1,1,saturate((t-0.537)/0.0370));if(t>=0.574)r=lerp(1,0.2,saturate((t-0.574)/0.0900));if(t>=0.664)r=lerp(0.2,1,saturate((t-0.664)/0.0420));if(t>=0.706)r=lerp(1,1,saturate((t-0.706)/0.2940));if(t>=1.0)r=lerp(1,5,saturate((t-1.0)/0.1540));if(t>=1.154)r=lerp(5,1,saturate((t-1.154)/0.8460));return r;}
float led(){float t=skinState.y>=0?ledI(skinState.y):1;if(skinTimes.x>=0)t=ledE(skinTimes.x);if(skinTimes.y>=0)t=ledR(skinTimes.y);if(skinTimes.z>=0&&skinTimes.z<.5)t=max(t,lerp(4.5,1,skinTimes.z*2));return t;}
float4 lum(float3 c,float f){float k=led();k=k>1?1+(k-1)*.22:lerp(.35,1,k);return float4(srgb(saturate(c*f*k)),1);}
float4 bande(float x){float3 d=deg(x);return lum(float3(1,.03,.07)*max(d.r,d.g)*1.5+float3(.2,0,.01),1);}
float4 corps(float4 r,float sa,float co,float3 te){float3 l=lin(r.rgb);float m=max(max(l.r,max(l.g,l.b)),1e-4);l=pow(l/m,sa)*m*pow(min(m/.42,1.6),co-1)*te;return float4(srgb(saturate(l)),r.a);}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 e=0; return verre(i,base.rgb,n,V,float3(0.0242,0.0248,0.0333),0.75,1,e);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 return bande(i.uv.x);
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 return lum(deg(i.uv.x),2.2);
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat8(Pixel i,float4 base,float3 n,float3 V,float nv){
 return bande(.46);
}
float4 mat9(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 e=0; return verre(i,base.rgb,n,V,float3(0.0717,0.0824,0.201),0.75,0.03,e);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float4 mat10(Pixel i,float4 base,float3 n,float3 V,float nv){
 discard;return base;
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==5)r=mat5(i,base,n,V,nv);
 else [branch]if(l==6)r=mat6(i,base,n,V,nv);
 else [branch]if(l==8)r=mat8(i,base,n,V,nv);
 else [branch]if(l==10)r=mat10(i,base,n,V,nv);
 else [branch]if(l==9)r=mat9(i,base,n,V,nv);
 if(l==1||l==6||l==11)r=corps(r,2.0,1.3,float3(.6,.6,.6));return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;[branch]if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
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
