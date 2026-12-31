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
 {float3 al=colorMap.Sample(materialSampler,i.uv).rgb,l=lin(base.rgb);float3 K=float3(.2126,.7152,.0722);float la=dot(al,K),y=dot(l,K);float3 h=al/max(la,.0005);h=lerp(1,h,saturate(la*60));y=pow(max(y,0),1.25)*0.9;
  float3 c=y*lerp(1,h,lerp(0.85,0.85*.32,smoothstep(.02,.22,y)*(1-smoothstep(1.2,2.2,al.r/max(al.b,.0005)))));base.rgb=srgb(saturate(c));}
 base.rgb=aj(base.rgb,reflet(i,V));{float3 g=glowMap.Sample(materialSampler,i.uv).rgb;float m=max(g.r,max(g.g,g.b));float G=saturate(m*9),d=saturate(pow(max(m,0),.42));
  float w=smoothstep(.30,.80,d+.22*nv*nv);float3 e=float3(.03,.30,1)*(.45+.8*d)+float3(.72,.95,1)*(.10+.40*d+.85*w);return float4(aj(base.rgb*(1-.6*G),e*G*(1+.35*act())),1);}
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float a=saturate(iridescenceGradient.Sample(materialSampler,i.uv).r);float k=.035+.20*pow(a,2.5);return float4(srgb(saturate(float3(.03,.30,1)*(.55+.6*a)*(1+.4*act()))),saturate(k*1.5+.02));
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 float k=smoothstep(.35,1,nv);return float4(srgb(saturate((float3(.05,.42,1)*.85+float3(.72,.95,1)*.20*k*k)*k*(1+.3*act()))),k*.9);
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 if(!(l==2||l==3))return false;
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 result=skinShade(i,float4(0,0,0,1));return true;}
