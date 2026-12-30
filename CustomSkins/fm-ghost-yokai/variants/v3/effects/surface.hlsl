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
float fmEm(int l){return (l==2||l==3)?0:1;}
float3 fmTon(float3 c){float m=max(c.r,max(c.g,c.b));float k=m<=.6?1:(.6+.4*(1-exp(-(m-.6)/.4)))/m;return c*k;}
float3 fmLum(float3 a,Pixel i,float3 n,float3 v,float3 c,float ro,float me,float ao,float3 gl){
 if(skinState.x<=0)return a;{int q=int(skinState.x+.5);if(q==1||q==6)return c;}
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
 //NU
static const float3 G[16]={float3(0.0006,0.0018,0.0033),float3(0.0006,0.0037,0.0048),float3(0.0006,0.006,0.0065),float3(0.0006,0.0091,0.008),float3(0.0009,0.013,0.0103),float3(0.0009,0.0176,0.013),float3(0.0009,0.0222,0.0152),float3(0.0009,0.0284,0.0185),float3(0.0009,0.0356,0.0222),float3(0.0012,0.0685,0.0395),float3(0.0015,0.1529,0.0865),float3(0.0021,0.2831,0.1559),float3(0.003,0.2961,0.1651),float3(0.004,0.2623,0.15),float3(0.0052,0.2307,0.1356),float3(0.0065,0.2016,0.1221)};
 float3 e=cristal(i,n,V,G,1,float2(0.02,0.05),1,0,2,float3(0.0256,0.57,0.3267));
 e+=float3(0.0256,0.57,0.3267)*(.45+.5*pow(nv,2))*(1+act());float q=max(e.r,max(e.g,e.b));return float4(srgb(saturate(float3(0.08,0.3,1)*(q*1.3+0.25))+saturate(q*1.3-.75)*.35),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 {float3 l=lin(base.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);base.rgb=srgb(saturate(l*lerp(lerp(0.12,0.3,smoothstep(0.35,0.95,x))*float3(1,1,1),1,smoothstep(.35,.7,s))));}base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*7.4688*(1+.6*act())),1);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 {float3 l=lin(base.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);base.rgb=srgb(saturate(l*lerp(lerp(0.3,1,smoothstep(0.08,0.4,x))*float3(1,1,1),1,smoothstep(.35,.7,s))));}base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*7.4688*(1+.6*act())),1);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 return float4(srgb(float3(0.046,0.0459,0.0469)*.35),1);
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 //NU
static const float3 G[16]={float3(0.0056,0.0015,0.0015),float3(0.0331,0.0048,0.0048),float3(0.0185,0.0033,0.0033),float3(0.0086,0.0021,0.0021),float3(0.0027,0.0009,0.0009),float3(0.0009,0,0),float3(0.0037,0,0),float3(0.007,0,0),float3(0.0123,0,0),float3(0.0185,0,0),float3(0.0578,0,0.0009),float3(0.1946,0,0.003),float3(0.4397,0,0.0056),float3(0.7682,0,0.0086),float3(0.1413,0,0.0033),float3(0,0,0)};
 float3 e=cristal(i,n,V,G,1,float2(0,0.2),1,0,2,float3(0.57,0.02,0.0262));
 e+=float3(0.57,0.02,0.0262)*(.45+.5*pow(nv,2))*(1+act());float q=max(e.r,max(e.g,e.b));return float4(srgb(saturate(float3(0.08,0.3,1)*(q*1.3+0.25))+saturate(q*1.3-.75)*.35),1);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float4 fumee(Pixel i,float4 b,float nv){
 float a=max(pl(skinTimes.x,-.02,.0,.35,.9),pl(skinTimes.y,.08,.28,.75,1.25));if(a<=0)return b;
 float3 p=i.localPos*.28+float3(0,viewTime.x*1.1,viewTime.x*2.3);float n=vn(p)*.62+vn(p*2.3+7)*.38;
 float x=saturate(i.localPos.x/60+.5)*.6+n*.4,s=smoothstep(1-a*1.12,1.1-a*1.12,x),br=pow(saturate(s*(1-s)*4),3)*step(.02,a);
 float3 f=lerp(.004,.085,pow(n,2.2)).xxx*(.6+.6*nv);
 return float4(srgb(saturate(lerp(lin(b.rgb),f,s*.96)+float3(.05,.35,1)*br*.7)),b.a);}
float hs2(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn2(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);return lerp(lerp(lerp(hs2(a),hs2(a+float3(1,0,0)),f.x),lerp(hs2(a+float3(0,1,0)),hs2(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs2(a+float3(0,0,1)),hs2(a+float3(1,0,1)),f.x),lerp(hs2(a+float3(0,1,1)),hs2(a+1),f.x),f.y),f.z);}
float3 metal(float3 b,float g,float s,float3 n,float3 V,float k){float3 c=lin(b);float x=max(c.r,max(c.g,c.b)),q=(x-min(c.r,min(c.g,c.b)))/max(x,.001);c*=lerp(g,s,smoothstep(.3,.7,q));c=max(0,lerp(dot(c,float3(.3,.6,.1)).xxx,c,1.3));float e=env(n,V);return srgb(saturate(c*(.55+.75*e)+k*pow(e,5)*(.12+c*1.6)));}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 else [branch]if(l==5)r=mat5(i,base,n,V,nv);
 else [branch]if(l==6)r=mat6(i,base,n,V,nv);
 if(l==1||l==6){float3 p=i.localPos;float a=vn2(float3(p.x*.16-viewTime.x*.5,p.y*.6,p.z*1.1)),b=vn2(float3(p.x*.4-viewTime.x*1.1,p.y,p.z*2.6)+9);float f=smoothstep(.22,.75,a*.65+b*.45);float3 T=float3(.05,.22,1);
  r=float4(srgb(saturate(lerp(float3(.002,.006,.05),T,f*(1+.4*act()))+float3(.65,.87,1)*pow(saturate(f),7)*.45)),1);}
 else if(l==3){float3 c=lin(base.rgb);float3 g=glowMap.Sample(materialSampler,i.uv).rgb;float G=saturate(max(g.r,max(g.g,g.b))*30);r.rgb=metal(base.rgb,0.12,0.32,n,V,.9);r.rgb=srgb(saturate(lin(r.rgb)+float3(.05,.22,1)*G*1.3+float3(.65,.87,1)*G*G*.7));}
 else if(l==5||l==4)r.rgb=metal(base.rgb,.07,.4,n,V,.4);
 if(l!=3)r=fumee(i,r,nv);return r;}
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
