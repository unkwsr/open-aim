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
 float3 e=0; return verre(i,base.rgb,n,V,float3(0.65,0.7375,1),0.6,1,e);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*25*(1+.6*act())),1);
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
float3 ecran(float2 p,float T,float I,float F){float2 b=float2(p.x*.36,lerp(.14,.98,p.y));
 float3 c=lin(im(float2(.5+.5*frac(b.x+T*.012),.25+.1875*b.y)).rgb)*1.6;c=sur(c,im(float2(.5+.5*frac(b.x+T*.035),.4375+.1875*b.y)));c=sur(c,im(float2(.5+.5*frac(b.x+T*.075),.625+.1875*b.y)));
 float bal=.012*sin(T*3.);float2 h=(p-float2(.5,.90+bal))/float2(.52,.25)+.5;c=sur(c,sp(h,float4(0,.625,.25,.125))*float4(1.5,1.5,1.5,1));
 bool ins=I>.0&&I<60;float n=ins?floor(fmod(T*12.,6.)):floor(fmod(T*5.,4.));float2 q=(p-float2(.60,.53+bal))/float2(1.08,.70)+.5;
 float4 s=ins?sp(q,float4(fmod(n,2.)*.25,.25+floor(n/2.)*.125,.25,.125)):F>.02?sp(q,float4(.5+(F>.7||F<.25?0:.25),F>.45?0:.125,.25,.125)):sp(q,float4(fmod(n,2.)*.25,floor(n/2.)*.125,.25,.125));
 return sur(c,s)*1.35;}
float4 arcade(Pixel i,float4 b,float nv,float3 V,int mat){float I=skinState.y,R=skinTimes.y,Q=skinTimes.x,T=viewTime.x,F=saturate(skinAction.w);
 if(mat==2){float2 p=float2(.5+1.*i.localPos.y/2.92,1-(i.localPos.z-5.99)/2.32);float3 e=ecran(p,T,I,F);if(Q>=0&&Q<.32)e*=smoothstep(.26,.32,Q);
  float r=smoothstep(.10,0.,abs(p.x-.46+.22*p.y*p.y-.06*sin(p.y*7.)))*.10+smoothstep(.55,0.,length(p-float2(.12,.10)))*.16;e+=r*float3(.75,.8,1);float2 q=abs(p-.5);float bd=max(max(q.x,q.y),(q.x+q.y)*.545);e=lerp(e,float3(.55,.58,.68),smoothstep(.468,.480,bd)*(1-smoothstep(.488,.497,bd))*.55);e*=1-.8*smoothstep(.492,.50,bd);return float4(srgb(saturate(e)),1);}
 float3 m=iridescenceMask.Sample(materialSampler,i.uv).rgb;float g=m.r;float3 l=lin(b.rgb),al=lin(colorMap.Sample(materialSampler,i.uv).rgb);float2 c=plan(i,V);
 float w=smoothstep(.35,.7,m.b)*smoothstep(.0,.05,al.b-max(al.r,al.g)*1.15)*smoothstep(.12,.35,ormMap.Sample(materialSampler,i.uv).r);
 float k=clamp(dot(l,1)/max(dot(al,1),.03),.15,1.25);l=lerp(l,al*min(k,.95),w*.85);
 float3 nu=lerp(.40,.085,smoothstep(9.,13.,i.localPos.x))*k*float3(1,1,1.03);
 float P=max(pl(I,-.02,.02,.62,1.05),pl(R,-.02,.05,.17,.30)),pause=I>=0&&I<4.02?1-smoothstep(.75,1.05,I)*(1-smoothstep(3.98,4.05,I)):1;if(R>=0&&R<.80)pause=min(pause,max(1-smoothstep(.24,.40,R),smoothstep(.72,.80,R)));
 float eclat=max(pl(I,3.98,4.06,4.15,4.7),max(pl(R,.72,.82,1.15,1.5)*.8,pl(Q,.30,.45,.6,.9)*.6));eclat=max(eclat,F*.55);
 float3 H=lerp(lerp(float3(.03,.70,.80),float3(.05,1.,.55),saturate(eclat)),float3(1.,.018,.10),saturate(P*1.4));float niv=pause*(1+.9*eclat);
 float flux=smoothstep(.35,.85,vb(c*float2(.11,.22)+float2(-T*.55,T*.2)));
 l=lerp(l,(P>.05?lerp(float3(.55,.008,.26),float3(1.,.012,.09),smoothstep(3.5,7.,i.localPos.z)):float3(.012,.30,.62))*(.45+.75*nv),w*pause*saturate(.03+.14*flux+.95*P*(.55+.45*flux)+.45*eclat));
 l=lerp(l,H*(.55+.55*nv),w*saturate(pow(g,1.25)*1.35*niv*(.75+.5*flux)));
 float2 u=c/1.7,kk=floor(u),f=frac(u);float d=min(min(f.x,1-f.x)+3*step(ha(kk),.45),min(f.y,1-f.y)+3*step(ha(kk+7),.45));float tr=smoothstep(.075,.02,d)*smoothstep(.55,.8,vb(c*.17+float2(T*.5,-T*.35)));l+=H*tr*w*niv*.55;
 float2 z=floor(c/float2(2.1,1.8));float ca=step(.978,ha(z+floor(T*1.6+ha(z)*3)*.37));l=lerp(l,H*1.05,ca*w*pause*(1-P));
 if(Q>=0&&Q<.75&&w>.01){float2 zc=floor(c/1.5);float s=.29+.20*ha(zc)+.13*saturate(1-abs(i.localPos.x-30.)/30.);float o=smoothstep(s,s+.012,Q);l=lerp(l,lerp(nu,l,o),w);l=lerp(l,float3(.10,1.,.80)*(.7+.3*nv),w*pl(Q,s-.03,s,s+.035,s+.10)*step(.25,ha(zc+3.)));}
 return float4(srgb(saturate(l)),b.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
return arcade(i,r,nv,V,l);}
