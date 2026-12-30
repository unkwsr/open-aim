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
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 e=0; return verre(i,srgb(lin(base.rgb)*float3(.1,.22,.75)),n,V,float3(0.012,0.09,0.75),0.95,1.5,e);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 return float4(srgb(saturate(lerp(float3(0.03,0.24,1),float3(0.02,0.08,.9),pow(1-nv,1.5)))),1);
}
float4 mat4(Pixel i,float4 base,float3 n,float3 V,float nv){
 float g=srgb(iridescenceGradient.Sample(materialSampler,i.uv).rrr).r;return float4(aj(srgb(lin(base.rgb)*float3(.03,.13,.6)),float3(.03,.2,1)*(g*1.1+.25*pow(1-nv,2))*(1+act())),1);
}
float3 grilleIon(float2 uv,float nv,float x){float g=srgb(iridescenceGradient.Sample(materialSampler,uv).rrr).r;float w=smoothstep(.55,.92,g);float k=pow(nv,1.4)*1.45*exp(-pow((x-10.5)/3,2));float3 c=float3(.001,.006,.07)+float3(.006,.08,.55)*smoothstep(.2,.65,g)*(.4+k)+float3(.03,.36,.85)*k;return lerp(c,lerp(float3(.01,.12,.75),float3(.55,.95,1),saturate(k*1.3)),w);}
// Coeur d'energie du barillet : rayon dans la vitre, sphere quadrillee au centre (repere de l'arme : x canon, z haut, axe du barillet z=6.857).
// Taille du coeur : s'eteint quand les balles tombent, renait avec le chargeur (courbe reload-emitter + video 2,75-3,9 s).
float plein(){float t=skinTimes.y;return t<0?1:max(1-smoothstep(.42,.84,t),smoothstep(.94,1.34,t));}
float3 coeurIon(Pixel i,float3 V,float3 l1,float3 l2,float3 v1,float3 v2){
 float3 e1=normalize(l1),e2=normalize(l2-e1*dot(l2,e1)),e3=normalize(cross(l1,l2)),f1=normalize(v1),f2=normalize(v2-f1*dot(v2,f1)),f3=normalize(cross(v1,v2));
 float pl=plein();float3 O=i.localPos,C=float3(11.6-1.6*(1-pl),0,6.857),R=float3(0,O.y,O.z-C.z);if(dot(e3,R)<0)e3=-e3;if(dot(f3,V)<0)f3=-f3;
 float3 D=-(e1*dot(V,f1)+e2*dot(V,f2)+e3*dot(V,f3));
 float b=dot(C-O,D);float3 q=O+D*b-C;float d=length(q);float a=1+.3*act();
 float pe=max(pl,.02);float3 c=lerp(float3(.004,.008,.012),float3(.002,.012,.075),pl)+(float3(.004,.065,.56)*exp(-d*d/(4.3*pe))+float3(.04,.50,1)*exp(-d*d/(2.9*pe))*1.15*a)*smoothstep(0,.12,pl);
 float ti=abs(dot(O-C,normalize(cross(D,float3(1,0,0)))));c+=float3(.03,.30,.62)*exp(-ti*ti/.35)*(1-pl)*.55;
 float g0=srgb(iridescenceGradient.Sample(materialSampler,i.uv*2).rrr).r,r=2.5*sqrt(pe),h=r*r-d*d;
 float2 N=float2(q.x,dot(q,normalize(cross(D,float3(1,0,0)))))/r;N*=1+.12*dot(N,N);float t=viewTime.x*.012;
 float g=srgb(iridescenceGradient.SampleLevel(materialSampler,N*.30+float2(.31+t,.42),1).rrr).r;
 float dans=smoothstep(0,.5,h),k=exp(-d*d/5)*pl;
 c*=lerp(1,.55+.95*g,dans);c+=float3(.10,.55,1)*smoothstep(.6,.85,g)*dans*(.12+.8*k);
 c+=float3(.02,.20,.85)*smoothstep(.75,.95,g0)*.16*pl;return c;}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 l1=ddx(i.localPos),l2=ddy(i.localPos),v1=ddx(i.p),v2=ddy(i.p);
 float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V)),e=env(n,V);float3 p=i.localPos;
 if(l==1){float3 c=lin(base.rgb);float x=max(c.r,max(c.g,c.b));float cl=smoothstep(.06,.35,x),g=pow(iridescenceMask.Sample(materialSampler,i.uv).b,1.7);
  c=lerp(x*float3(.85,.88,1.05),c*float3(1.05,1,.955),cl)*lerp(.20,.74,cl);
  c=c*(.76+.36*e)+(.02+c*.28)*pow(e,4);
  c+=(float3(.012,.075,1)*.42*(1-.45*cl)+float3(.05,.25,.6)*.35*g)*g*(1+.3*act());r=float4(srgb(saturate(c)),1);}
 else if(l==3){float k=iridescenceMask.Sample(materialSampler,i.uv).r;float3 c=lerp(float3(.012,.075,1),float3(.10,.42,1),smoothstep(0,.22,k));c=lerp(c,float3(.66,.90,1),smoothstep(.10,.42,k));r=float4(srgb(saturate(c)),1);}
 else if(p.x>21){float ba=smoothstep(.36,.44,abs(frac(p.x*.8)-.5))*step(26,p.x)*step(p.x,31.5)*step(7.4,p.z)*smoothstep(.25,.5,abs(n.y));
  float3 c=float3(.0016,.0018,.003)+float3(.014,.015,.02)*pow(e,4)+float3(.012,.09,1)*ba+float3(.12,.4,.5)*pow(ba,4);r=float4(srgb(saturate(c)),l==2?.25:1);}
 else if(l==4)r=float4(srgb(saturate(coeurIon(i,V,l1,l2,v1,v2))),1);
 else r=float4(srgb(saturate(float3(.01,.06,.35)+.7*pow(e,6)+float3(.03,.2,1)*pow(1-nv,3))),saturate(.05+.35*pow(e,8)+.35*pow(1-nv,3)));
 return r;}
