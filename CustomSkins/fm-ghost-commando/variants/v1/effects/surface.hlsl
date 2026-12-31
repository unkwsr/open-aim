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
float hs2(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn2(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);return lerp(lerp(lerp(hs2(a),hs2(a+float3(1,0,0)),f.x),lerp(hs2(a+float3(0,1,0)),hs2(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs2(a+float3(0,0,1)),hs2(a+float3(1,0,1)),f.x),lerp(hs2(a+float3(0,1,1)),hs2(a+1),f.x),f.y),f.z);}
float3 metal(float3 b,float g,float s,float3 n,float3 V){float3 c=lin(b);float x=max(c.r,max(c.g,c.b)),q=(x-min(c.r,min(c.g,c.b)))/max(x,.001);c*=lerp(g,s,smoothstep(.35,.75,q));c=max(0,lerp(dot(c,float3(.3,.6,.1)).xxx,c,1.25));c*=float3(1,1,1);float e=env(n,V);return srgb(saturate(c*(.65+.75*e)+(c*1.3+.02)*pow(e,5)));}
float4 camo(Pixel i,float4 b,float nv){
 float t=skinState.y;if(t<2.1||t>4.4)return b;float3 p=i.localPos*float3(.10,.17,.15);
 float w0=vn2(p*1.1+float3(t*.22,0,-t*.15));float3 q=p+1.6*float3(w0,vn2(p*1.3+7),vn2(p*1.2+float3(3,t*.2,1)));float w=vn2(q*1.7);
 float d=i.localPos.x/60+.10*w0;float m=smoothstep(d-.12,d+.02,(t-2.15)*2.6)*(1-smoothstep(d-.02,d+.12,(t-3.75)*2.4));
 float3 c=lerp(float3(.002,.045,.12),float3(.004,.26,.34),smoothstep(.28,.60,w));float k=abs(frac(w*4+t*.15)-.5);c+=float3(.12,.85,.90)*(pow(1-smoothstep(0,.10,k),2)*.38+smoothstep(.68,.82,w)*.30);
 float l=dot(lin(b.rgb),float3(.3,.5,.2));c=c*(.34+1.5*saturate(l*3.2))+float3(.50,1,1)*pow(1-nv,3)*.75;float br=m*(1-m)*4;
 return float4(srgb(saturate(lerp(lin(b.rgb),c,m)+float3(.12,.85,.90)*br*.8)),lerp(b.a,1,m));}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
return float4(srgb(saturate(lerp(float3(1,0.1422,0),float3(5,0.796,0.651),pow(1-nv,6)))),1);
}
float4 mat5(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
return base;
}
float4 mat6(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*50.0985*(1+.6*act())),1);
}
float4 mat7(Pixel i,float4 base,float3 n,float3 V,float nv){
 //CAMO
base.rgb=aj(base.rgb,reflet(i,V));return base;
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
 float3 T=float3(.05,.60,1);
 if(l==4)r=float4(srgb(saturate(T*(.9+.4*pow(nv,3)))),1);
 else if(l==3){r=float4(srgb(saturate(lin(r.rgb)*.12+T*(.09+.16*pow(nv,2)))),1);}
 else if(l==6){float M=max(r.r,max(r.g,r.b));r.rgb=srgb(saturate(T*lin(M.xxx).x));}
 else{float3 c=lin(r.rgb);bool q=l<=2&&c.r>.45&&c.g<.55*c.r&&c.g>.10*c.r&&c.b<.45*c.r;r.rgb=q?srgb(T):metal(r.rgb,0.22,0.75,n,V);}
 r=camo(i,r,nv);return r;}
