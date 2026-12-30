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
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*10*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 e=0; return verre(i,base.rgb,n,V,float3(0.65,0.7375,1),0.6,1,e);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*10*(1+.6*act())),1);
}
float ha(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vb(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3-2*f);return lerp(lerp(ha(a),ha(a+float2(1,0)),f.x),lerp(ha(a+float2(0,1)),ha(a+1),f.x),f.y);}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float bo(float2 p,float2 b){float2 d=abs(p)-b;return max(d.x,d.y);}
// plan de la face : flanc = (long, hauteur), dessus = (long, travers)
float2 plan(Pixel i,float3 V){float3 a=abs(normalize(cross(ddx(i.localPos),ddy(i.localPos))+1e-9));return a.z>.72?i.localPos.xy:i.localPos.xz;}
float4 im(float2 u){return iridescenceMask.SampleLevel(materialSampler,u,0);}
float4 sp(float2 p,float4 r){return any(abs(p-.5)>.5)?0:im(r.xy+p*r.zw);}
float3 sur(float3 c,float4 s){return lerp(c,lin(s.rgb),s.a);}
float3 ecran(float2 p,float T,float I,float F){float3 c=lin(im(float2(.25*(.05+.9*p.x),.5*(.05+.9*p.y))).rgb)*1.35;float4 s;bool ins=I>=0&&I<60;
 if(F>.02){float n=floor(saturate(1-F)*3.99);float2 q=(p-float2(.62,.57))/float2(.93,.93)+.5;s=sp(q,float4(.25+fmod(n,4.)*.125,0,.125,.5));}
 else{float2 q=(p-float2(.52,.56))/float2(.55,.97)+.5;float n=floor(fmod(T*9.,7.));float4 r=float4(n*.0714,.5,.0714,.25);if(ins){float w=fmod(I,2.2);r=w<.8?r:w<1.5?float4(.5+floor((w-.8)*9.99)*.0714,.5,.0714,.25):float4(n*.0714,.75,.0714,.25);}s=sp(q,r);}
 return sur(c,s)*1.2;}
float4 arcade(Pixel i,float4 b,float nv,float3 V,int mat){float I=skinState.y,R=skinTimes.y,Q=skinTimes.x,T=viewTime.x,F=saturate(skinAction.w);
 if(mat==2){float2 p=float2(.5+1.*i.localPos.y/2.92,1-(i.localPos.z-5.99)/2.32);float3 e=ecran(p,T,I,F);if(Q>=0&&Q<.32)e*=smoothstep(.26,.32,Q);
  float r=smoothstep(.10,0.,abs(p.x-.46+.22*p.y*p.y-.06*sin(p.y*7.)))*.10+smoothstep(.55,0.,length(p-float2(.12,.10)))*.16;e+=r*float3(.75,.8,1);float2 q=abs(p-.5);float bd=max(max(q.x,q.y),(q.x+q.y)*.545);e=lerp(e,float3(.55,.58,.68),smoothstep(.468,.480,bd)*(1-smoothstep(.488,.497,bd))*.55);e*=1-.8*smoothstep(.492,.50,bd);return float4(srgb(saturate(e)),1);}
 float3 m=iridescenceMask.Sample(materialSampler,i.uv).rgb;float g=m.r;float3 l=lin(b.rgb),al=lin(colorMap.Sample(materialSampler,i.uv).rgb);float2 c=plan(i,V);
 float w=smoothstep(.35,.7,m.b)*smoothstep(.42,.22,al.g)*smoothstep(.12,.35,ormMap.Sample(materialSampler,i.uv).r);
 float k=clamp(dot(l,1)/max(dot(al,1),.03),.15,1.25);l=lerp(l,al*min(k,.95),w*.85);
 float3 nu=lerp(.40,.085,smoothstep(9.,13.,i.localPos.x))*k*float3(1,1,1.03);
 float fin=smoothstep(3.98,4.05,I),vide=I>=0&&I<4.02?1-fin:0;if(I>=0&&I<.45)vide*=.0+smoothstep(.12,.42,I);float eclat=max(pl(I,3.98,4.04,4.12,4.6),max(pl(R,-.02,.05,.25,.45),pl(R,.95,1.05,1.3,1.6)*.6));eclat=max(max(eclat,pl(Q,.30,.45,.65,.95)),F*.8);if(R>=.12&&R<1.)vide=max(vide,smoothstep(.12,.25,R)*(1-smoothstep(.9,1.,R)));
 float niv=(1-vide)*(1+.6*eclat);l=lerp(l,float3(.20,.006,.004)*(.4+.8*nv)+l*.55,w*saturate(niv*(.38+.35*eclat)));l=lerp(l,float3(1.,.075,.004)*(.6+.5*nv),w*saturate(pow(g,1.15)*1.5*niv));
 float2 u=c/.64,kk=floor(u),f=abs(frac(u)-.5);float re=vb(float2(kk.x*.17,kk.y*.10-T*1.1))+.35*vb(float2(kk.x*.5,kk.y*.35-T*1.6))+.10*ha(kk);float feu=smoothstep(1.05,1.06,re+.24*eclat-.6*vide-(mat==3?.10:0)+.36*step(4.,I)*step(I,60)*smoothstep(1.2,-.4,i.localPos.z));float bri=step(max(f.x,f.y),.42);
 float3 orr=lerp(float3(1.,.13,.004),float3(1.,.60,.05),saturate((re-1.03)*3.+eclat*.8+step(4.,I)*step(I,60)*smoothstep(1.2,-.4,i.localPos.z)));l=lerp(l,orr*(bri>.5?1.:.06),w*feu*.92);
 if(Q>=0&&Q<.75&&w>.01){float2 zc=floor(c/.64);float s=.36+.16*saturate((i.localPos.x+4.)/60.)+.05*ha(zc);float o=smoothstep(s,s+.012,Q);l=lerp(l,lerp(nu,l,o),w);l=lerp(l,float3(1.,.34,.02)*(.7+.3*nv)*(.8+.5*ha(zc+floor(Q*30.)))+float3(0,.25,.02)*step(.6,ha(zc+floor(Q*24.))),w*pl(Q,s-.03,s,s+.09,s+.17));}
 return float4(srgb(saturate(l)),b.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
 return arcade(i,r,nv,V,l);}
