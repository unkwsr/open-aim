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
float fmEm(int l){return (l==1)?0:1;}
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
static const float3 CR[32]={float3(0.0222,0.0027,0.0976),float3(0.0704,0.0060,0.1946),float3(0.1529,0.0110,0.2705),float3(0.2623,0.0284,0.3095),float3(0.4342,0.0844,0.3231),float3(0.6308,0.1683,0.3372),float3(0.8963,0.3005,0.3515),float3(1.0000,0.4125,0.4125),float3(0.5210,0.0666,0.0060),float3(0.5776,0.1274,0.0040),float3(0.6445,0.2122,0.0060),float3(0.6939,0.2789,0.0262),float3(0.7529,0.3663,0.0723),float3(0.8070,0.4564,0.1356),float3(0.8714,0.5711,0.2384),float3(0.9301,0.6867,0.3564),float3(0.1413,0.0908,0.5776),float3(0.3050,0.1878,0.7305),float3(0.1946,0.2423,0.8308),float3(0.1144,0.3515,0.8714),float3(0.1070,0.5149,0.9131),float3(0.2051,0.6584,0.9560),float3(0.4020,0.7758,0.9734),float3(0.7157,0.8963,1.0000),float3(0.0144,0.1845,0.0103),float3(0.0160,0.2122,0.0110),float3(0.0296,0.2502,0.0212),float3(0.0578,0.2961,0.0437),float3(0.1046,0.3515,0.0823),float3(0.1590,0.4072,0.1274),float3(0.2384,0.4735,0.1946),float3(0.3231,0.5395,0.2664)};
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
// Inspection : l'arme eclate vers 1,75 s dans la couleur suivante, comme dans Valorant ; retour en douceur a la fin.
float swap(){return pl(skinState.y,1.68,1.80,8.55,9.0);}
float3 cris(int k,float x){x=saturate(x)*7;int a=int(floor(x));return lerp(CR[k*8+a],CR[k*8+min(a+1,7)],frac(x));}
float3 teinte(float x){return lerp(cris(3,x),cris(0,x),swap());}
// Pierre : texture de Riot sans teinte ; pendant l'inspection elle passe dans l'ombre et recoit la lumiere du cristal
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 q=iridescenceMask.Sample(materialSampler,i.uv).rgb;if(skinState.x>2.5)q.g=.1+.35*saturate(n.y);float d=dot(srgb(colorMap.Sample(materialSampler,i.uv).rgb),float3(.3,.4,.3)),u=dot(lin(base.rgb),.333)/max(.02,dot(lin(d.xxx),.333));
 float3 c=lerp(float3(.022,.115,.36),float3(.012,.25,.29),smoothstep(.12,.42,q.g))*(.7+1.8*d*d)*clamp(u,.55,1.5);
 c=lerp(c,float3(.34,.66,.9),smoothstep(.58,.80,d)*.85);float r=env(n,V);c+=float3(.03,.14,.2)*pow(1-nv,3)+float3(.2,.26,.3)*pow(r,8);
 float s=pl(skinState.y,.05,.45,8.35,8.9);float3 h=teinte(.45);h*=h*1.6;
 c=lerp(c,c*.75+h*.10*pow(saturate(1-nv),2)+h*.45*pow(saturate(dot(n,normalize(float3(0,0,i.p.z*1.05)-i.p))),1.6)*pl(skinState.y,1.7,1.9,8.1,8.7),s);
 return float4(srgb(saturate(c)),1);}
// Cristal : clarte de la texture -> palette, nervures = canal vert du masque
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 m=iridescenceMask.Sample(materialSampler,i.uv).rgb;float d=srgb(colorMap.Sample(materialSampler,i.uv).rgb).r;
 float f=srgb(iridescenceGradient.Sample(materialSampler,i.uv+V.xy*.06+viewTime.x*float2(.03,.05)).rrr).r;
 float r=env(n,V);float x=saturate((d-.32)*1.25+(f-.5)*.35+(r-.5)*.25);
 float3 c=teinte(x)*(.92+.3*r)+teinte(.95)*pow(saturate(m.g),2.2)*.55+.05*pow(r,5);
 c*=1+.45*pl(skinState.y,.9,1.7,7.9,8.6)+.5*skinAction.w+.35*pl(skinTimes.y,.3,.8,1.6,2.2)+.35*pl(skinTimes.x,0,.2,.6,1.1);
 return float4(srgb(saturate(c)),1);}
float4 skinShade(Pixel i,float4 base){
 int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==2)return mat2(i,base,n,V,nv);
 return mat1(i,base,n,V,nv);}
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
