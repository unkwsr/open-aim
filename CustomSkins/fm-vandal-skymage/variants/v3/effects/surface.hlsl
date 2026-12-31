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
 /*TEINTE*/{float pa=1-smoothstep(.5,.75,ormMap.Sample(materialSampler,i.uv).b);float3 l=lin(base.rgb);base.rgb=srgb(saturate(lerp(l,l*float3(.26,.22,.72)+float3(.003,.001,.028),pa)));}base.rgb=aj(base.rgb,reflet(i,V));return base;
}
float pl(float t,float a,float b,float c,float d);/*CARTES*/
float cBord(float2 u,float4 r,float w){float2 a=u-r.xy,b=r.zw-u;float d=min(min(a.x,a.y),min(b.x,b.y));return d<-.02?0:exp(-d*d/(w*w));}
float3 cartes(Pixel i,float3 b,float3 n,float3 V){float2 u=i.uv;float3 T=float3(0.6200,0.0200,1.0000),l=lin(b);float3 t=srgb(colorMap.Sample(materialSampler,u).rgb);
 bool tr=u.y<.120||u.x>.905;float w=max(.0055,.8*max(fwidth(u.x),fwidth(u.y)));
 float4 R[5]={float4(.034,.482,.876,.978),float4(.034,.126,.441,.470),float4(.472,.126,.879,.470),float4(.03,.012,.905,.120),float4(.918,.018,.970,.978)};
 float li=0,ha=0;[unroll]for(int k=0;k<3;k++){li=max(li,cBord(u,R[k],w));ha=max(ha,cBord(u,R[k],.035));}
 float mo=tr?0:smoothstep(.42,.56,max(t.r,t.b));
 float tp=viewTime.x;float pu=.82+.18*sin(tp*1.7);float gl=pow(saturate(1-abs(frac(tp*.22)*2.4-.7-(1-u.x)-.25*u.y)*4.5),2); // reflet qui glisse sur les bords
 float eq=pl(skinTimes.x,.40,.52,.62,1.25),re=pl(skinTimes.y,1.28,1.36,1.5,2.05);float ins=.3*pl(skinState.y,.8,.95,7.3,7.8);float f=pu+1.3*gl+2.6*(eq+re+ins);
 float3 c=l*float3(0.8000,0.6000,1.5000)*(1-mo);c+=mo*float3(0.2000,0.0300,0.3600)*(.75+.35*f);
 if(tr){float e=max(cBord(u,float4(.03,.012,.905,.068),w*1.2),max(cBord(u,float4(.03,.068,.905,.120),w*1.2),cBord(u,R[4],w*1.2)));li=pow(e,1.5)*2.;ha=0;c*=.3;}
 c+=T*(li*2.4*f+ha*.12*f)+li*li*.30*f+(eq+re)*.13*(T+.25);
 return srgb(saturate(c));}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){base.rgb=cartes(i,base.rgb,n,V);
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*3.1137*(1+.6*act())),1);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 /*TEINTE*/{float pa=1-smoothstep(.5,.75,ormMap.Sample(materialSampler,i.uv).b);float3 l=lin(base.rgb);base.rgb=srgb(saturate(lerp(l,l*float3(.26,.22,.72)+float3(.003,.001,.028),pa)));}base.rgb=aj(base.rgb,reflet(i,V));return base;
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
 {float3 T=float3(0.4854,0.0021,1.0000);float ts=skinTimes.x,zs=i.localPos.x-420*(ts-.13);float tr=skinTimes.y,zr=abs(i.localPos.x-3)-240*(tr-1.32);float nuitR=tr<0||tr>1.95?0:smoothstep(.1,.35,tr)*(tr<1.3?1:smoothstep(-8,6,zr));float nuitS=ts<0||ts>.75?0:smoothstep(-7,5,zs);float voile=ts<0?0:pl(ts,.11,.15,.42,.55)*exp(-pow(zs/9,2));voile+=tr<0?0:.8*pl(tr,1.30,1.34,1.62,1.75)*exp(-pow(zr/9,2));float nuit=max(max(nuitS,nuitR),1.*pl(skinState.y,.45,.85,7.3,7.65));float ti=skinState.y;if(ti>.82&&ti<7.3){float u=(ti-.85)/1.7,n=floor(u),w=(u-n)*1.7,ou=vn(float3(i.localPos.xy*.22,n))*9;float zi=abs(i.localPos.x-3)-(n<.5?95.:62.)*w+ou;voile+=(n<.5?1.3:.75)*smoothstep(0,.08,w)*exp(-w*1.3)*exp(-pow(zi/(zi<0?11:3.5),2));}float ec=max(.08*pl(skinTimes.x,.3,.45,.5,.95),0.);float3 c=lin(r.rgb);float M=dot(c,.333);float3 N=lerp(T*.35+.02,.06,.35)*(M*.7+.35*pow(1-nv,3));if(l==2)N+=c*.7;c=lerp(c,N,nuit);float q=vn(i.localPos*.4);c+=(T*.55+.22)*voile*.8;c+=(T*.7+.1)*ec*(.1+.6*pow(1-nv,2)+.5*pow(q,4));r.rgb=srgb(saturate(c));}return r;}
// Evite l'eclairage du moteur quand cette matiere le remplace : memes etapes que ps_main, sans le calcul inutile.
#define SKIN_OVERRIDE
bool skinOverride(Pixel i,out float4 result){
 result=0;if(armMaskInfo.w>.5)return false;int l=int(skinState.x+.5);
 float4 color=colorMap.Sample(materialSampler,i.uv)*tint;
 if(glowMask.x>2.5)color.a*=iridescenceMask.Sample(materialSampler,i.uv).g;
 clip(color.a-emissive.w);
 float4 base=float4(0,0,0,1);
 [branch]if(true){
 color.rgb=glowMask.w+(1.0-glowMask.w)*pow(max(color.rgb,0),surface.x);
 if(glowMask.y>.5&&glowMask.y<1.5)color.rgb=pow(max(color.rgb,0),.75)*float3(1.12,1.05,.99);
 if(armTint.w>0&&armMaskInfo.y<=0)color.rgb=lerp(color.rgb,color.rgb*armTint.rgb*1.4,.45);
 float3 n=sample_normal(i),orm=ormMap.Sample(materialSampler,i.uv).rgb,glow=glowMap.Sample(materialSampler,i.uv).rgb;
 if(surface.w>.5){orm=float3(glow.r,orm.g,orm.r);glow=color.rgb*glow.g;}
 if(iridescence.w>1.5)color.rgb=saturate(color.rgb+iridescence.z*blend_iridescence_grad(n,i.p));
 else if(iridescence.z>0){
  float facing=saturate(dot(n,-normalize(i.p))),q=facing+color.r*iridescence.x;
  float3 gradient=iridescenceGradient.Sample(materialSampler,float2(q,q)).rgb;
  float weight=saturate(pow(max(iridescenceMask.Sample(materialSampler,i.uv).r,0),iridescence.y)*iridescence.z);
  color.rgb=saturate(lerp(color.rgb,gradient,weight));}
 float roughness=max(.06,material.z*orm.g),metalness=saturate(material.w*orm.b);float3 v=-normalize(i.p);
 if(surface.z<.5&&iridescence.w>1.5)glow*=blend_iridescence_grad(n,i.p);
 float3 rgb=fmLum(float3(0,0,0),i,n,v,color.rgb,roughness,metalness,orm.r,glow);
 if(lightingFlags.x>0&&champsRef.w<.5){rgb=aces(rgb);float gray=dot(rgb,float3(.2126,.7152,.0722));rgb=lerp(rgb,gray,.08*smoothstep(.65,1,gray));}
 float brightness=glowMask.z>0?glowMask.z:1.0;
 base=float4(srgb(rgb)*brightness,1);}
 result=skinShade(i,base);return true;}
// ps_main ne passe plus jamais ici pour cette matiere : copies mortes retirees (chargement plus rapide)
#define skinShade(a,b) (b)
#undef apply_champions_blade
#define apply_champions_blade(a,b) (a)
#undef champsRef
