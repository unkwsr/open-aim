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
 if(skinState.x<=0)return a;{int q=int(skinState.x+.5);if(q==2)return c;}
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
 {float3 l=lin(base.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);base.rgb=srgb(saturate(l*lerp(lerp(0.22,0.3,smoothstep(0.2,0.7,x))*float3(1,1,1),1,smoothstep(.35,.7,s))));}base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float E(float t,float a,float A,float b,float B,float c,float C,float d,float D){return t<b?lerp(A,B,saturate((t-a)/(b-a))):t<c?lerp(B,C,(t-b)/(c-b)):lerp(C,D,saturate((t-c)/(d-c)));}
static const float3 wD=float3(0.015,0.016,0.028),wM=float3(0.05,0.055,0.08),wH=float3(0.66,0.7,0.8),wK=float3(0.75,0.85,1),wE=float3(0.035,0.037,0.06),wS=float3(0.3,0.32,0.4),wA=float3(0.012,0.013,0.022),wB=float3(0.07,0.075,0.105),wN=float3(0.42,0.45,0.54),wP=float3(0.012,0.013,0.022),wQ=float3(0.09,0.095,0.13);static const float wO=0.93,wR=0.35;
// Eau : fond nuance, veines claires fines, bord clair. n=bruit lent, r=rasance
float3 eauC(float n,float n2,float r,float g){float fil=pow(1-abs(2*n-1),7)*.42+pow(1-abs(2*n2-1),12)*.38;
 float3 o=lerp(lin(wD),lin(wM),saturate(.02+.55*n2+.6*n*n+g));return lerp(o,lin(wH),saturate(fil*lerp(.35,.8,wR)*lerp(.45,1,n2)+r*.45*wR+max(g,0)*.35*wR));}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){float3 p=i.localPos;
 float a=vn(p*float3(.16,.5,.42)+float3(-viewTime.x*.55,0,viewTime.x*.12)),b=vn(p*float3(.34,.9,.8)+float3(-viewTime.x*.9,4,0));
 float k=.5+.5*smoothstep(-.4,.9,dot(n,normalize(skyUp.xyz)));float3 o=eauC(a,b,pow(1-nv,6)*.12,-.2);return float4(srgb(saturate(o*lerp(1,k,.35)*(1+.35*act()))),1);}
// Chronologie relevee image par image sur la video officielle. u = rang le long de l'arme : crosse -11..-1, arriere 0, bouche 42
#define S2(a,b,x) smoothstep(a,b,x)
float seg(float t,float a,float A,float b,float B){return lerp(A,B,saturate((t-a)/(b-a)));}
float4 eau(Pixel i,float4 b,float nv){float3 p=i.localPos;float te=skinTimes.x,tr=skinTimes.y,ti=skinState.y;
 [branch]if(!((te>=0&&te<1.15)||(tr>.38&&tr<2.)||(ti>.1&&ti<2.5)))return b;
 bool cr=p.z<3.&&p.x<9.;float u=cr?-1.-(3.-p.z)*.62:p.x;
 float w0=vn(p*.20+viewTime.x*.8);float n=vn(p*float3(.10,.32,.30)+w0*1.5+float3(-viewTime.x*1.3,0,viewTime.x*.6)),n2=vn(p*float3(.19,.6,.5)+w0+float3(-viewTime.x*2.,3,0));
 float j=(n-.5);float ec=0,nu=0,so=0,re=0;// eclat, nuage, eau de sortie, voile
 if(te>=0&&te<1.15){
  float xb=te<.55?11.5:te<.80?seg(te,.55,13.,.80,31.):seg(te,.92,30.,1.10,46.);so=S2(xb-3.5,xb+4.5,u+j*4.);
  float g=te<.60?-2.5:seg(te,.68,-3.,.83,-14.);if(cr)so=max(so,1-S2(g-1.5,g+2.5,u+j*3.));
  float f=te<.80?seg(te,.77,-13.,.80,10.):seg(te,.80,10.,.90,40.),k=seg(te,.83,-14.,.96,46.);ec=(1-S2(f-3.,f+3.,u+j*3.))*S2(k-7.,k+4.,u+j*3.)*S2(.765,.785,te);}
 if(ti>.1&&ti<2.5){
  float a=ti<.46?seg(ti,.36,-13.,.46,9.):ti<.58?seg(ti,.46,9.,.58,25.):seg(ti,.58,25.,.80,50.),k=ti<.58?seg(ti,.50,-14.,.58,-3.):ti<.70?seg(ti,.58,-3.,.70,12.):seg(ti,.70,12.,.90,50.);
  ec=(1-S2(a-2.5,a+2.5,u+j*4.))*S2(k-4.,k+4.,u+j*4.)*S2(.34,.38,ti);
  float q0=seg(ti,1.52,46.,1.63,27.);q0=ti<1.63?q0:seg(ti,1.63,27.,1.80,-1.);float q1=ti<1.75?seg(ti,1.62,50.,1.75,25.):seg(ti,1.75,25.,1.87,-3.);
  ec=max(ec,S2(q0-3.,q0+3.,u+j*4.)*(1-S2(q1-4.,q1+4.,u+j*4.))*S2(1.50,1.54,ti)*(1-S2(1.84,1.88,ti)));
  float h=ti<.6?seg(ti,.12,-13.,.34,1.):ti<2.?seg(ti,.6,1.,.8,4.5):seg(ti,2.,3.,2.36,-14.);nu=1-S2(h-1.8,h+2.8,u+(n-.5)*7.+(n2-.5)*4.);
  re=S2(.5,.65,ti)*(1-S2(.95,1.15,ti))*.34;}
 float ba=0;if(tr>.38&&tr<2.){float r=length(float2(p.x-10.,(p.z-6.5)*1.15));
  ec=pl(tr,.43,.46,.53,.62)*(1-S2(5.,8.5,r+j*3.));
  float o=seg(tr,1.345,1.,1.47,42.),k=tr<1.50?-6.:seg(tr,1.50,3.,1.66,44.);ec=max(ec,(1-S2(o-4.,o+4.,r+j*4.))*S2(k-7.,k+5.,r+j*5.)*S2(1.33,1.36,tr));
  ba=pl(tr,1.40,1.48,1.62,1.95)*(1-S2(5.5,9.,r+j*2.));re=max(re,pl(tr,1.45,1.52,1.6,1.85)*.30*(1-S2(16.,34.,r)));}
 float3 o=lin(b.rgb);float lu=dot(o,float3(.3,.5,.2)),ra=pow(1-nv,2.6);
 float fa=pow(1-abs(2*n-1),6),fb=pow(1-abs(2*n2-1),9);
 o=lerp(o,lerp(o*.8,lin(wB),.75)+ra*lin(wN)*.3,re*(.55+.9*n));
 // barillet de glace
 o=lerp(o,lerp(lin(wM),lin(wH),saturate(ra*1.1+fb*.35+lu*1.2)),ba*.82);
 // eau de sortie : translucide, plus claire vers les bouts
 float3 e=lerp(lin(wP),lin(wQ),saturate(.10+.75*n2+.035*(u-14.)*(cr?0:1)))+lin(wH)*(fa*.30+ra*.45)*wR+lu*lin(wQ)*.8;o=lerp(o,e,so*.93);
 // nuage : bleu fonce, bleu clair, blanc
 float n3=vn(p*float3(.30,.75,.42)+w0*2.2+float3(-viewTime.x*1.6,1.,viewTime.x*.9));float c=saturate((n3*.75+n2*.55-.65)*1.5+.5);float3 m=c<.5?lerp(lin(wA),lin(wB),S2(.12,.5,c)):lerp(lin(wB),lin(wN),S2(.52,.82,c));o=lerp(o,m*(.80+.3*nv)+ra*lin(wN)*.25,nu*.95);
 // eclat plein
 float3 k=lin(wE)*(.80+.28*nv+.10*n)+lin(wH)*(ra*.35+lu*.55)*wR+lu*lin(wM)*.4*(1-wR);o=lerp(o,k,saturate(ec)*((te>=0&&te<1.15)?.86:.96));
 return float4(srgb(saturate(o)),b.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==3)return float4(wK,base.a);
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 return eau(i,r,nv);}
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
