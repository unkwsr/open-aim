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
float fmEm(int l){return (l==2)?0:1;}
float3 fmTon(float3 c){float m=max(c.r,max(c.g,c.b));float k=m<=.6?1:(.6+.4*(1-exp(-(m-.6)/.4)))/m;return c*k;}
float3 fmLum(float3 a,Pixel i,float3 n,float3 v,float3 c,float ro,float me,float ao,float3 gl){
 if(skinState.x<=0)return a;
 float m=saturate(me*2.5);float3 up=normalize(skyUp.xyz);float nv=saturate(dot(n,v));ro=clamp(ro,.16,1);
 float3 L=normalize(up*.9+float3(-.45,.1,.55)),L2=normalize(up*.35+float3(.8,0,.25));
 float h=dot(n,up)*.5+.5;float3 dif=c*(1-.82*m)*(lerp(float3(.13,.125,.13),float3(.36,.38,.42),h)+.48*saturate(dot(n,L))*float3(1,.97,.92)+.10*saturate(dot(n,L2)));
 float3 cs=c*pow(saturate(c/max(max(c.r,max(c.g,c.b)),.001)),.55*m);float3 f0=lerp(.03,cs,m),R=reflect(-v,n);float y=dot(R,up),w=lerp(.12,.75,ro);
 float e=lerp(.05,.62,smoothstep(-w,w,y-.05))+.75*(1-ro)*exp(-pow((y-.32)/(.10+.3*ro),2));
 float3 H=normalize(v+L);float p=exp2(9*(1-ro)+1);float s=pow(saturate(dot(n,H)),p)*lerp(.18,1.5,1-ro);
 float3 r=(dif+(e*lerp(.45,1.45,m)*env_brdf_approx(f0,ro,nv)+f0*s))*lerp(1,ao,.85);
 if(skinState.x>3.5)return lerp(dot(a,float3(.2126,.7152,.0722)).xxx,dot(fmTon(r),float3(.2126,.7152,.0722)).xxx,.5);
 return fmTon(r)+display_emission(float3(1,1,1),gl)*fmEm(int(skinState.x+.5));}
#undef apply_champions_blade
#define apply_champions_blade(a,b) fmLum(a,i,n,v,color.rgb,roughness,metalness,orm.r,glow)
#define champsRef (skinState.x>0?float4(0,0,0,1):champsRef)
float3 lin(float3 c){return lerp(c/12.92,pow(max((c+.055)/1.055,0),2.4),step(.04045,c));}
// Lueur : couleur pure ajoutee a la lumiere recue, coupee a 1 (comme a l'ecran dans Valorant).
float3 aj(float3 b,float3 e){return srgb(saturate(lin(b)+max(e,0)));}
// Activite 0..1 : sortie, recharge, tir, inspection.
float pic(float t,float a,float b,float c){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(b,c,t));}
float act(){return saturate(.8*pic(skinTimes.x,0,.35,1.1)+.6*pic(skinTimes.y,.1,.9,2.4)+.7*skinAction.w+.5*pic(skinState.y,.1,.8,3.5));}
// Reflet du decor : sol sombre, ciel clair.
float env(float3 n,float3 V){float y=dot(reflect(-V,n),skyUp.xyz);return lerp(.08,1,smoothstep(-.25,.95,y));}
float3 reflet(Pixel i,float3 V){return 0;}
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
 static const float3 P[9]={float3(0.5333,0,0.03922),float3(0.6,0,0.03137),float3(0.7216,0,0.007843),float3(0.851,0,0.01569),float3(0.9216,0.05882,0.1608),float3(0.9373,0.1961,0.2824),float3(0.9451,0.2706,0.349),float3(0.9451,0.3098,0.3843),float3(0.9451,0.3098,0.3882)};
 float x=1-abs(2*frac(i.uv.x)-1),k=clamp(x*8.5-.5,0,8);int a=min(int(k),7);
 return float4(lerp(P[a],P[a+1],k-a),1);
}
float pl(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 if(l!=2){float3 l=lin(r.rgb);float x=max(l.r,max(l.g,l.b)),s=(x-min(l.r,min(l.g,l.b)))/max(x,.001);r.rgb=srgb(l*lerp(.8,1,smoothstep(.35,.7,s)));}return r;}
