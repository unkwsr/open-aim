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
// Cristaux Riot : mi = Gradient Mid Position, ve = Cracks Value (courbes officielles).
float sg(float t,float a,float b,float x,float y){return lerp(x,y,saturate((t-a)/(b-a)));}
void etatCristal(out float mi,out float ve){mi=.5;ve=.75;
 float t=skinTimes.x;if(t>=0&&t<1){mi=sg(t,0,1,.637,.5);ve=t<.4?sg(t,0,.4,.75,3):sg(t,.4,1,3,.75);}
 t=skinTimes.y;if(t>=0&&t<2.25){mi=t<1.347?sg(t,1.222,1.347,.5,.522):t<1.546?sg(t,1.347,1.546,.522,.625):t<1.994?sg(t,1.546,1.994,.625,.584):sg(t,1.994,2.25,.584,.5);ve=t<.497?sg(t,.187,.497,.72,0):t<1.744?sg(t,1.518,1.744,0,25):sg(t,1.744,2.248,25,.75);}
 t=skinTimes.z;if(t>=0&&t<.2){mi=t<.1?sg(t,0,.1,.5,.63):sg(t,.1,.2,.63,.5);ve=sg(t,0,.2,25,.75);}}
float3 cristalSol(Pixel i,float3 b,float3 n,float3 V,float nv,float3 G[16],float3 C,float3 K,float ex,float fo,float pt,float pg,float dx,float3 pa,float x0){
 float mi,ve;etatCristal(mi,ve);float3 l=lin(b);float lu=dot(l,float3(.3,.6,.1));float ref=env(n,V),fr=pow(1-nv,4);
 float raw=srgb(iridescenceGradient.Sample(materialSampler,i.uv*3+V.xy*.10+viewTime.x*float2(-.02,-.004)).rrr).r;
 float cr=pow(saturate(iridescenceMask.Sample(materialSampler,i.uv).r),.8);
 float x=saturate(raw*.5+lu*.35+dx)*15;int a=int(floor(x));float3 g=lin(lerp(G[a],G[min(a+1,15)],frac(x)));
 float3 cl=l*l*pt*1.6+g*pg*(.55+.75*lu)+(.10*ref*ref+.16*fr)+(g*.4+.35)*smoothstep(.62,.95,raw)*.45;cl=(cl+pa)*(1+.18*act());
 float r2=srgb(iridescenceGradient.Sample(materialSampler,float2(i.localPos.x*.06,(i.localPos.y+i.localPos.z)*.075)+V.xy*.12).rrr).r;
 ve=min(ve,2.5+ve*.1);float v=fo*ve*(pow(saturate(r2),ex*lerp(1,.8,saturate((ve-2.5)/2.5)))+.22*cr);
 float3 no=C*(.30+1.3*lu)*lerp(.75,1.1,r2)+.05*lu*lu+.16*fr*ref+.05*ref*ref;no=no*(1-saturate(v)*.6)+K*saturate(v)+(1-K)*.5*saturate((v-1)*.08);
 // frontiere en biais : les cristaux du haut sont fonces a l'arriere, ceux du bas clairs presque partout
 float s=i.localPos.x-2*(min(i.localPos.z,9)-10)-x0-7*smoothstep(7.6,8.3,i.localPos.z)*(1-smoothstep(9.8,10.5,i.localPos.z))-(mi-.5)*60+(r2-.5)*3;
 if(i.localPos.x<10&&x0<23)s=10; // petit cristal arriere : clair, sauf v2
 return lerp(no,cl,smoothstep(-3.5,3.5,s));}
float4 mat1(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 static const float3 G[16]={float3(0.902,0.5922,0.9843),float3(0.8941,0.5686,0.9725),float3(0.8902,0.5451,0.9608),float3(0.8863,0.5216,0.9451),float3(0.8824,0.498,0.9333),float3(0.8745,0.4745,0.9216),float3(0.8706,0.451,0.9059),float3(0.8667,0.4314,0.8941),float3(0.8627,0.4078,0.8824),float3(0.8588,0.3843,0.8706),float3(0.8549,0.3608,0.8549),float3(0.8471,0.3373,0.8431),float3(0.8431,0.3137,0.8314),float3(0.8392,0.2902,0.8157),float3(0.8353,0.2667,0.8039),float3(0.8353,0.2627,0.8039)};
 return float4(srgb(saturate(cristalSol(i,base.rgb,n,V,nv,G,float3(.80,.33,.82),float3(.95,.55,1),3,0.35,0.4,0.8,-0.3,float3(.06,.17,.06),21))),1);
}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 return r;}
