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
static const float3 DG[17]={float3(0,0,0),float3(0,0,0),float3(0,0,0),float3(0.0745,0,0),float3(0.3843,0,0),float3(0.6902,0,0),float3(0.8706,0.098,0.0118),float3(0.9333,0.2863,0.0353),float3(0.9922,0.4745,0.0588),float3(0.8824,0.3765,0.0392),float3(0.7922,0.2549,0.0824),float3(0.7412,0.1333,0.1333),float3(0.6863,0,0),float3(0.5647,0.0314,0.0314),float3(0.4471,0.0588,0.0588),float3(0.3255,0.0863,0.0863),float3(0.2039,0.1176,0.1176)};
float3 deg(float x){x=saturate(x)*16;int a=int(x);return lin(lerp(DG[a],DG[min(a+1,16)],frac(x)));}
// Intensite des lumieres : courbes FXC "LED Emissive Intensity Boost" (sortie, recharge, inspection), tir
float ledE(float t){if(t<0||t>0.8)return 1;float r=1;if(t>=0)r=lerp(1,0.15,saturate((t-0)/0.1400));if(t>=0.14)r=lerp(0.15,5,saturate((t-0.14)/0.3470));if(t>=0.487)r=lerp(5,1,saturate((t-0.487)/0.3130));return r;}
float ledR(float t){if(t<0||t>2)return 1;float r=1;if(t>=0)r=lerp(1,0.15,saturate((t-0)/0.4000));if(t>=0.4)r=lerp(0.15,0.15,saturate((t-0.4)/1.3150));if(t>=1.715)r=lerp(0.15,5,saturate((t-1.715)/0.1000));if(t>=1.815)r=lerp(5,1,saturate((t-1.815)/0.1850));return r;}
float ledI(float t){if(t<0||t>2)return 1;float r=1;if(t>=0)r=lerp(1,1,saturate((t-0)/0.5370));if(t>=0.537)r=lerp(1,1,saturate((t-0.537)/0.0370));if(t>=0.574)r=lerp(1,0.15,saturate((t-0.574)/0.0900));if(t>=0.664)r=lerp(0.15,1,saturate((t-0.664)/0.0420));if(t>=0.706)r=lerp(1,1,saturate((t-0.706)/0.2940));if(t>=1)r=lerp(1,5,saturate((t-1)/0.1540));if(t>=1.154)r=lerp(5,1,saturate((t-1.154)/0.8460));return r;}
float led(){float t=skinState.y>=0?ledI(skinState.y):1;if(skinTimes.x>=0)t=ledE(skinTimes.x);if(skinTimes.y>=0)t=ledR(skinTimes.y);if(skinTimes.z>=0&&skinTimes.z<.5)t=max(t,lerp(4.5,1,skinTimes.z*2));return t;}
float inte(){float k=led();return k>1?1+(k-1)*.32:lerp(.35,1,k);}
float4 bande(float x,float nv){float w=min(fwidth(x)*1.1,.5);float3 d=0;for(int k=-4;k<=4;k++)d+=deg(x+w*k*.22)/9;/* lignes fines lissees au pixel */float3 c=(float3(1,.045,.03)*max(d.r,d.g)*1.7+float3(.10,0,0))*inte();return float4(srgb(saturate(c)),1);}
float vb(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3-2*f);float4 h=frac(sin(float4(dot(a,float2(12.99,78.23)),dot(a+float2(1,0),float2(12.99,78.23)),dot(a+float2(0,1),float2(12.99,78.23)),dot(a+1,float2(12.99,78.23))))*43758.55);return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);}
// Decor reflechi : sol sombre, horizon clair, ciel ; nappes larges pour casser les faces plates
float ciel(Pixel i,float3 n,float3 V){float3 q=reflect(-V,n);float y=dot(q,skyUp.xyz);float w=vb(q.xy*2.6+float2(i.localPos.x*.035,i.localPos.z*.06)+3.)-.5;y+=w*.7+.45*smoothstep(.62,.95,saturate(dot(n,V)));return saturate(smoothstep(-.55,.30,y)*.62+.38*smoothstep(.10,.75,y)-.18*smoothstep(.35,.55,y)*(1-smoothstep(.6,.85,y)));}
float3 metal(Pixel i,float3 b,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float3 o=ormMap.Sample(materialSampler,i.uv).rgb,al=lin(colorMap.Sample(materialSampler,i.uv).rgb),c=lin(b);float r=ciel(i,n,V),nv=saturate(dot(n,V)),fr=pow(1-nv,4);
 float3 me=al*(.38+2.1*r*r+1.5*pow(r,7.)*1+0)+fr*(.05+.18*r*r);float3 di=al*clamp(dot(c,1)/max(dot(al,1),.04),.2,1.2)*.62+.02*r*r;float3 x=lerp(di,me,saturate(o.b*1.15))*lerp(.55,1,o.r)*1;
 return srgb(saturate(x));}
float4 vitre(Pixel i,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float r=ciel(i,n,V),f=pow(1-saturate(dot(n,V)),3);float3 c=float3(.011,.011,.017)+float3(.021,.026,.093)*f+r*r*.05+pow(r,9.)*.12;return float4(srgb(saturate(c)),saturate(.50+f*.35+pow(r,9.)*.1));}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=metal(i,base.rgb,V);return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 return vitre(i,V);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 return bande(i.uv.x,nv);
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 return bande(i.uv.x,nv);
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=metal(i,base.rgb,V);return base;
}
float4 mat7(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=metal(i,base.rgb,V);return base;
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==5)r=mat5(i,base,n,V,nv);
 else [branch]if(l==6)r=mat6(i,base,n,V,nv);
 else [branch]if(l==7)r=mat7(i,base,n,V,nv);
 return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 if(!(l==2||l==3||l==5))return false;
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 result=skinShade(i,float4(0,0,0,1));return true;}
