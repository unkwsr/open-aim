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
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*2.0716*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 return float4(aj(base.rgb*.6,lerp(float3(0.8351,0.4291,0),float3(0.8281,0,0.0626),saturate(pow(1-nv,1)))*.8+float3(0,0.123,0.8281)*.05),1);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float hs2(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn2(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);return lerp(lerp(lerp(hs2(a),hs2(a+float3(1,0,0)),f.x),lerp(hs2(a+float3(0,1,0)),hs2(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs2(a+float3(0,0,1)),hs2(a+float3(1,0,1)),f.x),lerp(hs2(a+float3(0,1,1)),hs2(a+1),f.x),f.y),f.z);}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float plaques(float2 p){float2 c=floor(p);float a=9,b=9;for(int y=-1;y<2;y++)for(int x=-1;x<2;x++){float2 q=c+float2(x,y);float2 o=q+float2(hs2(float3(q,1)),hs2(float3(q,5)))-p;float l=dot(o,o);if(l<a){b=a;a=l;}else b=min(b,l);}return sqrt(b)-sqrt(a);}
float3 metal(float3 b,float g,float s,float3 n,float3 V){float3 c=lin(b);float x=max(c.r,max(c.g,c.b)),q=(x-min(c.r,min(c.g,c.b)))/max(x,.001);c*=lerp(g,s,smoothstep(.35,.7,q));c=max(0,lerp(dot(c,float3(.3,.6,.1)).xxx,c,lerp(1,1.25,smoothstep(.2,.6,q))));float e=env(n,V);return srgb(saturate(c*(.65+.8*e)+(c*1.6+.02)*pow(e,4)));}
static const float3 LAME[16]={float3(0.0003,0.0018,0.0116),float3(0.0012,0.004,0.0212),float3(0.0024,0.008,0.0356),float3(0.0033,0.0123,0.0529),float3(0.0048,0.0185,0.0762),float3(0.0065,0.0262,0.1022),float3(0.0086,0.0356,0.1356),float3(0.0097,0.0452,0.162),float3(0.011,0.0595,0.162),float3(0.0887,0.0762,0.0844),float3(0.3864,0.0953,0.0203),float3(0.5841,0.1559,0.0369),float3(0.8632,0.2462,0.0648),float3(1,0.4508,0.0648),float3(1,0.8714,0.0931),float3(0.9823,0.9216,0.5583)};float3 LAMEc(float u){u=saturate(u)*15;int a=min((int)u,14);return lerp(LAME[a],LAME[a+1],u-a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 if(l==1)r.rgb=metal(r.rgb,0.15,0.36,n,V);
 else if(l==2)r=float4(srgb(saturate(float3(.05,.42,1)*(.75+.5*pow(nv,2))+.25*pow(nv,6))),1);
 else if(l==3){float3 p=i.localPos;float t0=viewTime.x,u=saturate((p.x-15)/36),h=saturate((p.z+1)/7);
  float w=vn2(float3(p.x*.30-t0*.22,p.z*.5,t0*.15)),cr=pow(1-smoothstep(0,.55,plaques(float2(p.x*.22-t0*.04,p.z*.40)+1.3*float2(w,vn2(float3(p.x*.45+9,p.z*.7,t0*.12))))),1.6);
  float bd=1-saturate(abs(p.y)/.6);bd=max(smoothstep(.10,.80,bd),max(smoothstep(5.1,5.9,p.z),smoothstep(48.5,50,p.x)));
  float x=.05+.46*pow(u,1.3)+(w-.5)*.34+cr*(.12+.40*u)*(.45+1.1*w);x=lerp(x,lerp(.62,.90,smoothstep(.1,.8,u)),bd*.95);
  float3 c=LAMEc(x);float st=step(.994,hs2(floor(float3(p.x*2.4-t0*1.5,p.z*3,p.y>0?1:0))));c+=st*.35;c*=1+.10*act();
  float off=saturate(pl(skinTimes.x,.001,.01,.45,.75)+pl(skinTimes.y,.25,.45,1.75,2.05));
  float3 ac=lin(metal(base.rgb,.35,.5,n,V));float seuil=smoothstep(u-.15,u+.15,(1-off)*1.4-.2+(w-.5)*.2);r=float4(srgb(saturate(lerp(ac,c,off>0?seuil:1))),1);}
 if(l<3){float tf=skinTimes.z;[unroll]for(int j=0;j<4;j++){float s=skinShots[j];if(s>=0&&(tf<0||s<tf))tf=s;}float k=(tf<0?0:smoothstep(.09,.105,tf)*(1-smoothstep(.145,.18,tf)))*smoothstep(15,25,i.localPos.x);float3 q=lin(r.rgb),K=float3(1,0.4533,0.0867);r.rgb=lerp(r.rgb,srgb(saturate(K*(.40+1.3*dot(q,float3(.3,.6,.1)))+q*.35)),k*.8);}
 return r;}