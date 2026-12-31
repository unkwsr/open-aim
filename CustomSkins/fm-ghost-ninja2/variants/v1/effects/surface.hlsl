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
float fmEm(int l){return (l==4)?0:1;}
float3 fmTon(float3 c){float m=max(c.r,max(c.g,c.b));float k=m<=.6?1:(.6+.4*(1-exp(-(m-.6)/.4)))/m;return c*k;}
float3 fmLum(float3 a,Pixel i,float3 n,float3 v,float3 c,float ro,float me,float ao,float3 gl){
 if(skinState.x<=0)return a;{int q=int(skinState.x+.5);if(q==2||q==5)return c;}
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
 {float3 l=lin(base.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);base.rgb=srgb(saturate(l*lerp(lerp(0.3,0.45,smoothstep(0.2,0.7,x))*float3(1,1,1),1,smoothstep(.35,.7,s))));}base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 //NU
static const float3 G[16]={float3(0.0006,0.0018,0.0033),float3(0.0006,0.0037,0.0048),float3(0.0006,0.006,0.0065),float3(0.0006,0.0091,0.008),float3(0.0009,0.013,0.0103),float3(0.0009,0.0176,0.013),float3(0.0009,0.0222,0.0152),float3(0.0009,0.0284,0.0185),float3(0.0009,0.0356,0.0222),float3(0.0012,0.0685,0.0395),float3(0.0015,0.1529,0.0865),float3(0.0021,0.2831,0.1559),float3(0.003,0.2961,0.1651),float3(0.004,0.2623,0.15),float3(0.0052,0.2307,0.1356),float3(0.0065,0.2016,0.1221)};
 float3 e=cristal(i,n,V,G,1.2,float2(0.02,0.06),0.5,0.002,1,float3(0,0.1313,0.098));
 float q=max(e.r,max(e.g,e.b));return float4(srgb(saturate(float3(0.1,0.2,1)*(q*0.9+0.03))+saturate(q*0.9-.75)*.35),1);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 {float3 l=lin(base.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);base.rgb=srgb(saturate(l*lerp(lerp(0.3,0.45,smoothstep(0.2,0.7,x))*float3(1,1,1),1,smoothstep(.35,.7,s))));}base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*0.1827*(1+.6*act())),1);
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 //NU
static const float3 G[16]={float3(0.0009,0.0033,0.006),float3(0.0018,0.011,0.0168),float3(0.0024,0.0232,0.0343),float3(0.003,0.0409,0.0595),float3(0.0037,0.0648,0.0931),float3(0.0052,0.0823,0.1356),float3(0.007,0.1022,0.1878),float3(0.0091,0.1248,0.2502),float3(0.0116,0.15,0.3231),float3(0.0144,0.1779,0.4072),float3(0.0144,0.227,0.4969),float3(0.0097,0.3095,0.5776),float3(0.0065,0.4125,0.6724),float3(0.004,0.5271,0.7758),float3(0.0018,0.6654,0.8796),float3(0,0.8148,1)};
 float3 e=cristal(i,n,V,G,1.2,float2(0.02,0.08),0.5,0.001,1,float3(0,0.0791,0.0593));
 float q=max(e.r,max(e.g,e.b));return float4(srgb(saturate(float3(0.1,0.2,1)*(q*0.9+0.03))+saturate(q*0.9-.75)*.35),1);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}

static const float3 wD=float3(0.045,0.04,0.2),wM=float3(0.12,0.11,0.44),wH=float3(0.62,0.62,1),wK=float3(0.8,0.76,1),wE=float3(0.12,0.12,0.47),wS=float3(0.52,0.52,0.95),wA=float3(0.05,0.045,0.22),wB=float3(0.17,0.16,0.58),wN=float3(0.55,0.55,1),wP=float3(0.045,0.04,0.23),wQ=float3(0.18,0.17,0.58);static const float wO=0.93,wR=0.6;
// Eau : fond nuance, veines claires fines, bord clair. n=bruit lent, r=rasance
float3 eauC(float n,float n2,float r,float g){float fil=pow(1-abs(2*n-1),7)*.42+pow(1-abs(2*n2-1),12)*.38;
 float3 o=lerp(lin(wD),lin(wM),saturate(.02+.55*n2+.6*n*n+g));return lerp(o,lin(wH),saturate(fil*lerp(.35,.8,wR)*lerp(.45,1,n2)+r*.45*wR+max(g,0)*.35*wR));}
// Chronologie relevee image par image sur la video officielle. u = rang le long de l'arme : crosse -11..-1, arriere 0, bouche 42
#define S2(a,b,x) smoothstep(a,b,x)
float seg(float t,float a,float A,float b,float B){return lerp(A,B,saturate((t-a)/(b-a)));}
float ks(float t,float2 k[12]){float r=k[0].y;for(int i=1;i<12;i++)if(t>=k[i-1].x)r=lerp(k[i-1].y,k[i].y,saturate((t-k[i-1].x)/max(k[i].x-k[i-1].x,.001)));return r;}
static const float2 KA[12]={float2(.095,-14),float2(.12,9),float2(.18,15),float2(.24,26),float2(.29,33),float2(.32,48),float2(.35,34),float2(.42,24),float2(.53,30),float2(.60,44),float2(.66,34),float2(.74,38)};
float4 eau(Pixel i,float4 b,float nv){float3 p=i.localPos;float te=skinTimes.x,tr=skinTimes.y,ti=skinState.y;
 [branch]if(!((te>=0&&te<1.15)||(tr>=0&&tr<1.75)||(ti>.15&&ti<2.85)))return b;
 bool cr=p.z<1.&&p.x<9.;float u=cr?-1.-(1.-p.z)*.85:p.x;
 float w0=vn(p*.20+viewTime.x*.8);float n=vn(p*float3(.10,.32,.30)+w0*1.5+float3(-viewTime.x*1.3,0,viewTime.x*.6)),n2=vn(p*float3(.19,.6,.5)+w0+float3(-viewTime.x*2.,3,0));
 float j=(n-.5);float ec=0,nu=0,so=0,re=0,cl=0;// eclat, nuage, eau de sortie, voile
 if(te>=0&&te<1.15){
  float xb=te<.74?ks(te,KA):seg(te,.80,34.,1.08,66.);so=S2(xb-4.,xb+9.,u+j*7.);cl=S2(xb,xb+22.,u);
  float g=te<.28?-20.:te<.62?seg(te,.28,-7.,.40,-3.):seg(te,.68,-3.,.78,-14.);if(cr)so=max(so,1-S2(g-1.5,g+3.,u+j*3.));
  float f=te<.72?seg(te,.655,-14.,.70,3.):seg(te,.70,3.,.75,38.),k=seg(te,.655,-14.,.79,40.);ec=(1-S2(f-3.,f+3.,u+j*3.))*S2(k-16.,k+10.,u+j*3.)*S2(.65,.67,te)*(1-.5*S2(.74,.80,te));}
 if(ti>.15&&ti<2.85){
  float a=ti<.42?seg(ti,.27,-14.,.42,14.):ti<.60?seg(ti,.42,14.,.60,38.):seg(ti,.60,38.,.70,64.),k=ti<.55?seg(ti,.43,-14.,.55,12.):ti<.66?seg(ti,.55,12.,.66,38.):seg(ti,.66,38.,.84,68.);
  ec=(1-S2(a-2.5,a+2.5,u+j*4.))*S2(k-5.,k+6.,u+j*5.)*S2(.25,.30,ti);
  float q0=seg(ti,1.78,42.,1.97,-6.),q1=seg(ti,1.86,54.,2.07,-3.);ec=max(ec,.72*S2(q0-8.,q0+8.,u+j*6.)*(1-S2(q1-10.,q1+10.,u+j*6.))*S2(1.77,1.81,ti)*(1-S2(2.03,2.08,ti)));
  float h=ti<.50?seg(ti,.20,-13.,.36,1.):ti<2.05?seg(ti,.9,1.,1.15,5.):seg(ti,2.05,5.,2.72,-13.);nu=1-S2(h-2.,h+5.,u+(n-.5)*8.+(n2-.5)*4.);
  re=S2(.42,.70,ti)*(1-S2(2.10,2.45,ti))*.62;}
 if(tr>=0&&tr<1.75){
  float xb=tr<.28?seg(tr,.12,30.,.28,64.):90.;xb=tr>1.28?seg(tr,1.44,30.,1.53,66.):xb;so=S2(xb-4.,xb+9.,u+j*7.)*S2(.0,.03,tr);cl=S2(xb,xb+22.,u)*.8;
  if(cr)so=max(so,(1-S2(-9.,-5.,u+j*3.))*pl(tr,.0,.05,.24,.30));re=max(re,.55*pl(tr,.0,.03,.20,.30));
  float r=length(float2(p.x-7.,p.z-1.)),o=seg(tr,.885,1.,.965,62.),k=tr<1.00?-8.:seg(tr,1.00,4.,1.11,70.);ec=(1-S2(o-4.,o+4.,r+j*4.))*S2(k-8.,k+8.,(r)+j*6.)*S2(.875,.90,tr);
  re=max(re,.6*pl(tr,1.02,1.06,1.10,1.32));if(cr)so=max(so,pl(tr,.98,1.04,1.10,1.26)*(1-S2(-4.,1.,u)));}
 float3 o=lin(b.rgb);float lu=dot(o,float3(.3,.5,.2)),ra=pow(1-nv,2.6);
 float fa=pow(1-abs(2*n-1),6),fb=pow(1-abs(2*n2-1),9);
 // voile : le metal reste visible, bleute, avec reflets doux
 o=lerp(o,o*.45+lin(wQ)*(.12+.85*smoothstep(.35,.85,n)+1.1*lu)+lin(wM)*fb*.35*wR+ra*lin(wN)*.40,re);
 // eau : translucide, bleu profond puis clair vers le bout, facettes
 float3 e=lerp(lin(wP),lin(wQ),saturate(.42+.45*n2+.35*cl))+(lin(wM)*.35+lin(wQ)*.65)*cl*(.20+.34*nv)*wR+lin(wH)*(fa*.22+ra*.40)*wR+lu*lin(wQ)*.8;o=lerp(o,e,so*.92);
 // nuage : bleu fonce, bleu clair, blanc
 float n3=vn(p*float3(.30,.55,.42)+w0*2.2+float3(-viewTime.x*1.6,1.,viewTime.x*.9));float c=saturate((n3*.75+n2*.55-.65)*1.5+.50-(1-wR)*.42+saturate(-(u+6.)*.13)*(cr?1.:0.)*wR);float3 m=c<.5?lerp(lin(wA),lin(wB),S2(.0,.5,c)):lerp(lin(wB),lin(wN),S2(.50,.98,c));o=lerp(o,m*(.80+.3*nv)+ra*lin(wN)*.25,nu*.95);
 float3 k=lerp(lin(wE),lin(wQ),(te>=0&&te<1.15)?.40:.34*n2)*(.70+.30*nv+.26*n)*lerp(.42,1.,saturate(wR*1.6-.6))+lin(wH)*(ra*.35+lu*.55)*wR+lu*lin(wM)*.4*(1-wR);o=lerp(o,k,saturate(ec)*.92);
 return float4(srgb(saturate(o)),b.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==3)return float4(wK,base.a);
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 else [branch]if(l==5)r=mat5(i,base,n,V,nv);
 r=eau(i,r,nv);return r;}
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
