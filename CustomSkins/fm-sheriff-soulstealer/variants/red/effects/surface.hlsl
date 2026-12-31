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
float3 lin(float3 c){return lerp(c/12.92,pow(max((c+.055)/1.055,0),2.4),step(.04045,c));}
// Lueur : couleur pure ajoutee a la lumiere recue, coupee a 1 (comme a l'ecran dans Valorant).
float3 aj(float3 b,float3 e){return srgb(saturate(lin(b)+max(e,0)));}
// Activite 0..1 : sortie, recharge, tir, inspection.
float pic(float t,float a,float b,float c){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(b,c,t));}
float act(){return saturate(.8*pic(skinTimes.x,0,.35,1.1)+.6*pic(skinTimes.y,.1,.9,2.4)+.7*skinAction.w+.5*pic(skinState.y,.1,.8,3.5));}
// Reflet du decor : sol sombre, ciel clair.
float env(float3 n,float3 V){float y=dot(reflect(-V,n),skyUp.xyz);return lerp(.08,1,smoothstep(-.25,.95,y));}
float3 reflet(Pixel i,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float s=lerp(.1,.85,iridescenceMask.Sample(materialSampler,i.uv).g),r=env(n,V);float ao=ormMap.Sample(materialSampler,i.uv).r;return s*ao*(.11*r*r+.10*pow(1-saturate(dot(n,V)),4))*float3(.95,.97,1.05);}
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
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
static const float3 kN=float3(0.9,0.25,0.02),kE=float3(0.44,0.06,0.01),kT=float3(0.46,0.06,0.01),kF=float3(0.44,0.06,0.01),kV=float3(1,0.22,0.04);
float seg(float t,float a,float A,float b,float B){return lerp(A,B,saturate((t-a)/(b-a)));}
float front(float t){return t<.45?seg(t,.38,34.,.45,25.):t<.55?seg(t,.45,25.,.55,12.):t<.66?seg(t,.55,12.,.66,0.):seg(t,.66,0.,.74,-7.);}
float3 pilleur(float zv,float3 c,float3 p,float3 n,float3 V,float nv){float3 l=lin(c);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001),z=max(smoothstep(.16,.36,s),zv);
 // metal : fond d'acier sombre, bande de ciel claire et reflet chaud ; parties teintees plus claires et douces
 float y=dot(reflect(-V,n),skyUp.xyz);float lu=dot(l,float3(.3,.5,.2));
 float3 m=l*lerp(.22+.62*smoothstep(.03,.45,lu),.85,z);float re=smoothstep(.42,.95,y),so=smoothstep(-.35,-.9,y)*.35;
 m+=(re*float3(1,.95,.87)+so*float3(1,.88,.74))*lerp(.012+lu*.42,.012+lu*.22,z);
 m=lerp(pow(max(m,0.),1.1)*float3(1.12,1.05,.96),m*lerp(float3(.88,.80,.86),.822,smoothstep(0,.1,zv)),z);
 // lueur des creux graves : sortie et fermeture
 float g=max(pl(skinTimes.x,.57,.63,.76,.95),pl(skinTimes.y,1.72,1.78,2.02,2.3));float3 K=lin(kV);m+=K*z*g*.05*(.4+.8*nv);
 // fumee qui descend de la bouche au chien
 float te=skinTimes.x;[branch]if(te>.36&&te<.74){float a=vn(p*float3(.16,1.1,1.)+float3(te*6.,0,0)),b=vn(p*float3(.35,2.2,2.)+float3(te*9.,3.,0));float d=p.x-front(te)+(a-.5)*13.+(b-.5)*4.;
  float o=smoothstep(-4.2,-3.,d)*(1.-smoothstep(4.,8.,d))*smoothstep(6.6,8.6,p.z+(a-.5)*5.+(b-.5)*3.+max(0.,8.-p.x)*.12)*smoothstep(.36,.42,te)*(1.-smoothstep(.68,.74,te));o*=smoothstep(.16,.42,a*.55+b*.45);m=lerp(m,lin(kF)*(.45+.9*b)*(.55+.55*nv),o*.94);}
 // chambre remplie d'ombre
 // tir : l'arme prend la lumiere du coup
 float tf=skinTimes.z;if(tf>=0.&&tf<.09){float q=(1.-smoothstep(.035,.09,tf))*smoothstep(-3.,17.,p.x);m=lerp(m,m*.25+K*(lu*2.6+.10+re*.5)+lu*.35,q*.85);}
 return srgb(saturate(m));}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=sample_normal(i);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 if(l==1){r.rgb=pilleur(iridescenceMask.Sample(materialSampler,i.uv).b,r.rgb,i.localPos,n,V,nv);return r;}
 // balles : bronze sombre, reflet net sur l'arete haute
 float3 b=lin(r.rgb);float y=dot(reflect(-V,n),skyUp.xyz);b=pow(max(b,0.),1.35)*.43+smoothstep(.55,.98,y)*(.02+b*.55);r.rgb=srgb(saturate(b));return r;}
