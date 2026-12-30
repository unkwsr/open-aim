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
// coeur de la lame : fond noir, eclats (InnerGlowMask), veines qui coulent (Caustics), plus denses vers la pointe. K = eclats, C = lueur, W = veine vive
float vei(float2 p){return iridescenceGradient.Sample(materialSampler,p).r;}
float3 coeur(Pixel i,float e,float3 K,float3 C,float3 W){float2 q=frac(i.uv);bool dr=q.y+(q.x-.36)*.9>.56;float T=viewTime.x;
 float l=dr?saturate((.93-q.y)/.41):saturate((q.y-.05)/.57);
 float2 p=dr?float2(q.x*3.6+q.y*.9,l*.62):float2(q.x*4.2+q.y*.7,l*.85);
 float v=max(vei(p-float2(T*.05,T*.17)),.8*vei(p*float2(.8,.7)+float2(.37+T*.03,.61-T*.11)));
 float gr=smoothstep(.12,.85,l),fu=saturate((v*1.25+.16*gr)*lerp(.38,1.25,gr)+(dr?.34:.55)*gr*gr);
 float3 k=C*fu+W*pow(saturate(v*1.25-.28),2.)*lerp(.35,1.,gr);
 k=max(k,K*smoothstep(.30,.72,e))+C*.22*smoothstep(.05,.45,e);return saturate(k);}
float mh(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}float mn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(mh(a),mh(a+float2(1,0)),f.x),lerp(mh(a+float2(0,1)),mh(a+1.),f.x),f.y);}
float2 montre(){float e=skinTimes.x,s=skinState.y;float2 r=0;if(e>=0&&e<s)s=-1;if(skinTimes.z>=0&&skinTimes.z<s)s=-1;[loop]for(int q=0;q<4;q++)if(skinShots[q]>=0&&skinShots[q]<s)s=-1;/*inspection coupee par un coup ou une sortie*/if(e>=0&&e<1.)r=float2(1-smoothstep(.56,.72,e),smoothstep(.08,.16,e)*(1-smoothstep(.22,.56,e)));if(s>=0&&s<2.6)r=max(r,float2(1-smoothstep(2.25,2.45,s),.42*smoothstep(.15,.3,s)*(1-smoothstep(2.1,2.4,s))));return r;}
float4 plume(Pixel i,float4 b,float3 K,float3 C,float bas,float pointe){float2 m=montre();if(m.x<=0&&m.y<=0)return b;float3 p=i.localPos;float z=p.z,an=atan2(p.y,p.x);
 float n=mn(float2(an*2.6+3.,z*.16+viewTime.x*2.2))*.62+mn(float2(an*6.+9.,z*.45+viewTime.x*3.5))*.38,h=(z-bas)/11.;
 if(m.x>.02&&h<n*m.x*1.05-.02)discard;
 float3 c=lin(b.rgb);float k=saturate((z-bas-10.)/(pointe-bas-10.)),noir=m.x*(1.-smoothstep(.2,1.9,h));
 c=lerp(c,C*.06*n*n,noir*.95);c*=1.-.45*m.y*(1.-k);
 float fr=1.-saturate(abs(dot(normalize(i.n),normalize(i.p))));float lu=dot(c,float3(.3,.5,.2));c=lerp(c,C*(.30+.9*lu+.55*fr+.35*k*k)+K*.30*fr*k,saturate(m.y*(k*1.15+.25*fr)*.92));
 b.rgb=srgb(saturate(c));return b;}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 float2 a=iridescenceMask.Sample(materialSampler,i.uv).rg;float m=smoothstep(.35,.65,a.g);
 base.rgb=lerp(base.rgb,srgb(coeur(i,a.r,lin(float3(0.86,0.05,0.12)),lin(float3(0.72,0.02,0.07)),lin(float3(1,0.14,0.2)))+lin(base.rgb)*.06),m);return plume(i,float4(base.rgb,1),lin(float3(1,0.14,0.2)),lin(float3(0.72,0.02,0.07)),-9.8,38.9);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 return plume(i,float4(srgb(saturate(lin(base.rgb)*.5+float3(1,0.01,0.03)*(.16+.5*nv*nv+.25*act()))),1),lin(float3(1,0.14,0.2)),lin(float3(0.72,0.02,0.07)),-9.8,38.9);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 float2 a=iridescenceMask.Sample(materialSampler,i.uv).rg;float m=smoothstep(.35,.65,a.g);
 base.rgb=lerp(base.rgb,srgb(coeur(i,a.r,lin(float3(0.86,0.05,0.12)),lin(float3(0.72,0.02,0.07)),lin(float3(1,0.14,0.2)))+lin(base.rgb)*.06),m);return plume(i,float4(base.rgb,1),lin(float3(1,0.14,0.2)),lin(float3(0.72,0.02,0.07)),-4.7,44.2);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 return plume(i,float4(srgb(saturate(lin(base.rgb)*.5+float3(1,0.01,0.03)*(.16+.5*nv*nv+.25*act()))),1),lin(float3(1,0.14,0.2)),lin(float3(0.72,0.02,0.07)),-4.7,44.2);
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
