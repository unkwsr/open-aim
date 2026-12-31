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
float b2(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3-2*f);float4 h=frac(sin(float4(dot(a,float2(12.99,78.23)),dot(a+float2(1,0),float2(12.99,78.23)),dot(a+float2(0,1),float2(12.99,78.23)),dot(a+1,float2(12.99,78.23))))*43758.55);return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);}
float sg(float t,float a,float x,float b,float y){return lerp(x,y,saturate((t-a)/(b-a)));}
// fissures : aretes de cellules
float cel(float2 p){float2 g=floor(p),f=frac(p);float a=9,b=9;for(int y=-1;y<2;y++)for(int x=-1;x<2;x++){float2 o=float2(x,y),h=frac(sin(float2(dot(g+o,float2(127.1,311.7)),dot(g+o,float2(269.5,183.3))))*43758.5);float d=length(o+h-f);if(d<a){b=a;a=d;}else b=min(b,d);}return 1-smoothstep(.02,.16,b-a);}
// Bois : texture Riot sans teinte ajoutee, ombre et lumiere du decor
float3 bois(Pixel i,float3 b,float3 V){float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float3 al=lin(colorMap.Sample(materialSampler,i.uv).rgb),c=lin(b);float L=dot(c,1)/max(dot(al,1),.03),ha=saturate(dot(n,skyUp.xyz)*.5+.5);float3 am=lerp(float3(1.0,.98,.96),float3(1.07,1,.90),ha);float r=env(n,V),lu=dot(al,float3(.3,.6,.1));return srgb(saturate((al*clamp(L*2.1,.16,2.2)+lu*.05+.012*r)*lerp(.55,1.08,ha)*am));}
// Eclat blanc qui parcourt les cristaux (Sweep Position de Riot)
float eclat(float x){float e=skinTimes.x,r=skinTimes.y,a=0;
 if(e>=0&&e<.85){float F=sg(e,.34,-22,.62,66),B=sg(e,.42,-22,.74,74);a=smoothstep(x-3,x+3,F)*(1-smoothstep(x-8,x+8,B));}
 if(r>=0&&r<1.0){float F=sg(r,.72,-22,.80,66),B=sg(r,.78,-22,.92,74);a=smoothstep(x-3,x+3,F)*(1-smoothstep(x-8,x+8,B));}
 if(r>=1.&&r<1.5)a=smoothstep(1.21,1.26,r)*(1-smoothstep(1.29,1.37,r))*smoothstep(4,30,x)*.72;return a;}
float4 gemme(Pixel i,float4 base,float3 V){float3 p=i.localPos;float t=viewTime.x;
 float3 N=normalize(cross(ddx(i.p),ddy(i.p))+1e-9);if(dot(N,V)<0)N=-N;float r=env(N,V),fr=pow(1-saturate(dot(N,V)),3);
 float2 q=float2(p.x*.11,(p.y+p.z)*.24)+V.xy*.9+N.xy*.5;
 float a=b2(q*1.3+float2(t*.05,0)),b=b2(q*2.9+float2(3,-t*.08)),h=saturate((a*.65+b*.35-.22)*1.75);
 float3 c=h<.5?lerp(lin(float3(0.604,0.110,0.149)),lin(float3(0.910,0.251,0.220)),smoothstep(0,.5,h)):lerp(lin(float3(0.910,0.251,0.220)),lin(float3(1.000,0.478,0.173)),smoothstep(.5,1,h));
 float lu=dot(lin(colorMap.Sample(materialSampler,i.uv).rgb),float3(.3,.5,.2));c*=.62+.80*saturate(lu*2.2);
 float k=cel(q*2.1+N.yz*.7);c=lerp(c,lin(float3(1.000,0.478,0.173))*1.05,k*0.38);
 float fc=frac(sin(dot(round(cross(ddx(p),ddy(p))/max(length(cross(ddx(p),ddy(p))),1e-9)*5),float3(12.9,78.2,37.7)))*4375.5);c*=.74+.50*fc;float fa=saturate(smoothstep(.55,1,r)*(.25+.75*fc)*.75+fr*.25);c=lerp(c,lin(float3(1.000,0.737,0.682)),fa*.62);
 float e1=iridescenceGradient.Sample(materialSampler,i.uv*3+V.xy*.10).g,e2=iridescenceGradient.Sample(materialSampler,i.uv*2+V.xy*.22+.37).g;c+=(e1*.8+e2*.45)*lin(float3(1.000,0.737,0.682))*.9;
 float g=eclat(p.x);float3 w=lerp(lin(float3(1.000,0.737,0.682)),float3(1,1,1),smoothstep(.45,1.15,g*(.50+.40*fc+.35*h)));c=lerp(c,w,g*.93);
 return float4(srgb(saturate(c)),1);}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=bois(i,base.rgb,V);return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*9.9216*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 return gemme(i,base,V);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 return gemme(i,base,V);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=bois(i,base.rgb,V);return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*10*(1+.6*act())),1);
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 else [branch]if(l==4)r=mat4(i,base,n,V,nv);
 return r;}
