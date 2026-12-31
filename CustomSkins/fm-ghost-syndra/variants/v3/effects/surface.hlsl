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
 float3 c=float3(0.206,0.1424,0.6377)*srgb(colorMap.Sample(materialSampler,i.uv).rgb);float f=env(n,V);float w=.5+.5*dot(n,normalize(float3(-.3,.8,.5)));float3 t=float3(0.698,0.631,1);return float4(saturate(srgb(c*(.12+.55*w*w))+(f*f*.25+.18*pow(1-nv,3))*t),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 static const float3 G[16]={float3(0.0118,0.0118,0.0431),float3(0.0235,0.0118,0.0549),float3(0.0314,0.0118,0.0706),float3(0.0431,0.0118,0.0863),float3(0.051,0.0118,0.098),float3(0.0588,0.0078,0.1137),float3(0.0706,0.0078,0.1294),float3(0.0784,0.0078,0.1412),float3(0.0902,0.0078,0.1569),float3(0.098,0.0078,0.1725),float3(0.1294,0.0078,0.2078),float3(0.2431,0.0196,0.3412),float3(0.3569,0.0314,0.4706),float3(0.3686,0.0392,0.4314),float3(0.2824,0.051,0.2275),float3(0.2039,0.0588,0.0353)};
 float3 e=cristal(i,n,V,G,3,float2(0.05,0.1),2,0,1,float3(1.6858,0.15,5));
 return float4(aj(base.rgb,e),1);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*7.0838*(1+.6*act())),1);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 static const float3 G[16]={float3(0.0118,0.0118,0.0431),float3(0.0235,0.0118,0.0549),float3(0.0314,0.0118,0.0706),float3(0.0431,0.0118,0.0863),float3(0.051,0.0118,0.098),float3(0.0588,0.0078,0.1137),float3(0.0706,0.0078,0.1294),float3(0.0784,0.0078,0.1412),float3(0.0902,0.0078,0.1569),float3(0.098,0.0078,0.1725),float3(0.1294,0.0078,0.2078),float3(0.2431,0.0196,0.3412),float3(0.3569,0.0314,0.4706),float3(0.3686,0.0392,0.4314),float3(0.2824,0.051,0.2275),float3(0.2039,0.0588,0.0353)};
 float3 e=cristal(i,n,V,G,3,float2(0.05,0.1),2,0,1,float3(1.6858,0.15,5));
 return float4(aj(base.rgb,e),1);
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 return float4(0,0,0,0);
}
float4 mat7(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat8(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*7.6052*(1+.6*act())),1);
}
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
 if(!(l==1||l==6))return false;
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 result=skinShade(i,float4(0,0,0,1));return true;}
