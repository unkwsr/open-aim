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
float fmEm(int l){return (l==1||l==3)?0:1;}
float3 fmTon(float3 c){float m=max(c.r,max(c.g,c.b));float k=m<=.6?1:(.6+.4*(1-exp(-(m-.6)/.4)))/m;return c*k;}
float3 fmLum(float3 a,Pixel i,float3 n,float3 v,float3 c,float ro,float me,float ao,float3 gl){
 if(skinState.x<=0)return a;
 float m=saturate(me*2.5);float3 up=normalize(skyUp.xyz);float nv=saturate(dot(n,v));ro=clamp(ro,.16,1);
 float3 L=normalize(up*.9+float3(-.45,.1,.55)),L2=normalize(up*.35+float3(.8,0,.25));
 float h=dot(n,up)*.5+.5;float3 dif=c*(1-.82*m)*(lerp(float3(.13,.125,.13),float3(.36,.38,.42),h)+.48*saturate(dot(n,L))*float3(1,.97,.92)+.10*saturate(dot(n,L2)));
 float3 cs=c*pow(saturate(c/max(max(c.r,max(c.g,c.b)),.001)),.55*m);float3 f0=lerp(.03,cs,m),R=reflect(-v,n);float y=dot(R,up),w=lerp(.12,.75,ro);
 float e=lerp(.05,.62,smoothstep(-w,w,y-.05))+.75*(1-ro)*exp(-pow((y-.32)/(.10+.3*ro),2));
 float3 H=normalize(v+L);float p=exp2(9*(1-ro)+1);float s=pow(saturate(dot(n,H)),p)*lerp(.18,1.5,1-ro);
 float3 r=(dif+(e*lerp(.45,.42,m)*env_brdf_approx(f0,ro,nv)+f0*s))*lerp(1,ao,.85);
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
float ru(float t,float a,float b){return saturate((t-a)/(b-a));}
// Compteur 0..1 et phase du voyant droit, mesures sur la video officielle
float vitesse(){float t=skinTimes.x;if(t>=0&&t<1.3)return t<.6?ru(t,.42,.6):t<.85?1-.2*ru(t,.6,.85):.8*(1-ru(t,.85,1.25));
 t=skinTimes.y;if(t>=0&&t<2.7)return t<2?ru(t,1.62,1.85)*(.93+.06*sin(viewTime.x*31)):.95*(1-ru(t,2.1,2.65));
 t=skinTimes.z;if(t>=0&&t<.6)return 1-ru(t,.12,.6);return 0;}
float ralenti(){float t=skinTimes.y;if(t>=0&&t<2.9)return smoothstep(1.37,1.5,t);t=skinTimes.x;if(t>=0&&t<1.6)return smoothstep(.42,.5,t);return 1;}
float rouge(){float t=skinTimes.y;if(t>=0&&t<1.72)return .55+.45*cos(t*6.2831853/.45);t=skinTimes.x;if(t>=0&&t<.5)return 1;return 0;}
float4 voyant(Pixel i,float3 n,float3 V,float3 allume,float3 eteint,float o){
 float nv=saturate(dot(n,V)),r=smoothstep(.2,.9,dot(reflect(-V,n),skyUp.xyz));float3 c=eteint*(.5+1.6*r*r);
 c=lerp(c,allume*(.55+.5*nv)+pow(nv,5)*.22*(.3+allume),o);return float4(srgb(saturate(c)),1);}
// Plastique transparent (1P_Weapon_Glass_DFColored) : couleur et masque de Riot (R occlusion, G rugosite, B opacite)
float4 verreFume(Pixel i,float4 base,float3 n,float3 V){
 float3 d=iridescenceGradient.Sample(materialSampler,i.uv).rgb;float r=env(n,V),f=pow(1-saturate(abs(dot(n,V))),4),p=saturate(d.b*2-1),g=1-d.g;
 float3 c=lin(base.rgb)*lerp(.4,1,d.r)*lerp(.3,.8,p)*(.6+.6*r)*1+g*(.05*r+.12*r*r)+f*.08*r;return float4(srgb(saturate(c)),saturate(.05+.9*pow(d.b,1.5)+f*.15));}
float4 ecran(Pixel i,float3 n,float3 V){
 float2 u=i.uv*float2(1.045258,1.126876)+float2(-.019048,-.05119);float s=vitesse();float3 m=iridescenceGradient.Sample(materialSampler,u).rgb;m*=step(0,u.x)*step(u.x,1)*step(0,u.y)*step(u.y,1);
 float h=1-iridescenceMask.Sample(materialSampler,u).r;float3 c=float3(0.109,0,0)*.12*pow(saturate(length(i.uv-.5)*1.3),3);
 c+=float3(1,0.369,0)*m.r*1.25;c+=m.g*lerp(float3(0.146,0.047,0)*1.1,lerp(float3(1,0.497,0),float3(1,0.051,0),h*h)*1.3,step(h,s*1.02-.01));
 float N=floor(s*99+.5),dz=floor(N/10),un=N-10*dz;float2 q=float2((u.x-.085)/.185,(u.y-.225)/.27);float ch=q.x<1?dz:un;q.x=q.x<1?q.x:q.x-1.06;
 if(q.x>0&&q.x<1&&q.y>0&&q.y<1&&u.x<.49){float a=iridescenceGradient.SampleLevel(materialSampler,float2((ch+saturate(q.x))*.0985+.003,.19+q.y*.64),0).b;c+=lerp(float3(1,0.153,0.009),float3(1,0.497,0),s)*smoothstep(.25,.7,a)*1.3;}
 c*=.88+.12*sin(i.uv.y*260-viewTime.x*6);float f=pow(1-saturate(dot(n,V)),4);c+=.004+f*.12;return float4(srgb(saturate(c)),1);}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*4.3158*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 return verreFume(i,base,n,V);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*4.3158*(1+.6*act())),1);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 return voyant(i,n,V,float3(1,.03,.015),float3(.05,.003,.002),rouge());
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 if(iridescenceGradient.Sample(materialSampler,i.uv).r<.4)discard;return base;
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 return voyant(i,n,V,float3(1,0.62,0.01),float3(1,0.62,0.01)*.07,ralenti());
}
float4 mat7(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat8(Pixel i,float4 base,float3 n,float3 V,float nv){
 return ecran(i,n,V);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float rid(float3 p){return 1-abs(2*vn(p)-1);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 else [branch]if(l==5)r=mat5(i,base,n,V,nv);
 else [branch]if(l==6)r=mat6(i,base,n,V,nv);
 else [branch]if(l==7)r=mat7(i,base,n,V,nv);
 else [branch]if(l==8)r=mat8(i,base,n,V,nv);
 return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 float4 base=float4(0,0,0,1);
 [branch]if(!(l==4||l==6||l==8)){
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
