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
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*3*(1+.6*act())),1);
}
float4 mat2(Pixel i,float4 base,float3 n,float3 V,float nv){
 float3 e=0; return verre(i,base.rgb,n,V,float3(0.65,0.7375,1),0.6,1,e);
}
float4 mat3(Pixel i,float4 base,float3 n,float3 V,float nv){
 base.rgb=aj(base.rgb,reflet(i,V));return float4(aj(base.rgb,glowMap.Sample(materialSampler,i.uv).rgb*1*(1+.6*act())),1);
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
float3 ecran(float2 p,float T,float I,float F){float3 c=lin(im(p*.25).rgb)*2.6;
 if(I>4.6&&I<60){float z=1.+.04*sin(T*6.);float4 s=sp((p-.5)/float2(.86,.50)*z+.5,float4(0,.25,.5,.25));return sur(c,s*float4(1.25,1.25,1.25,1));}
 float2 q=float2((p.x-.12)/.76,0);float v=frac(p.y*.34+T*.21);float4 a=q.x>0&&q.x<1?im(float2(.75+.25*q.x,v)):0;float2 z=(p-float2(.5,.25))/float2(.76,.19)+.5;float4 s=sp(z,float4(.25,0,.25,.0625));
 float bord=saturate(s.g*s.b)*step(.35,s.a),dedans=0;float l=smoothstep(.12,.0,abs(p.y-.25))*a.a;
 c=lerp(c,float3(.42,.46,.62),(s.a>.5?(s.r>.55?1.:.10):0));c=sur(c,a);c+=float3(1.2,.5,1.4)*l*a.a;return c;}
float4 arcade(Pixel i,float4 b,float nv,float3 V,int mat){float I=skinState.y,R=skinTimes.y,Q=skinTimes.x,T=viewTime.x,F=saturate(skinAction.w);
 if(mat==2){float2 p=float2(.5+1.*i.localPos.y/2.92,1-(i.localPos.z-5.99)/2.32);float3 e=ecran(p,T,I,F);if(Q>=0&&Q<.32)e*=smoothstep(.26,.32,Q);
  float r=smoothstep(.10,0.,abs(p.x-.46+.22*p.y*p.y-.06*sin(p.y*7.)))*.10+smoothstep(.55,0.,length(p-float2(.12,.10)))*.16;e+=r*float3(.75,.8,1);float2 q=abs(p-.5);float bd=max(max(q.x,q.y),(q.x+q.y)*.545);e=lerp(e,float3(.55,.58,.68),smoothstep(.468,.480,bd)*(1-smoothstep(.488,.497,bd))*.55);e*=1-.8*smoothstep(.492,.50,bd);return float4(srgb(saturate(e)),1);}
 float3 m=iridescenceMask.Sample(materialSampler,i.uv).rgb;float g=m.r;float3 l=lin(b.rgb),al=lin(colorMap.Sample(materialSampler,i.uv).rgb);float2 c=plan(i,V);
 float w=smoothstep(.35,.7,m.b)*smoothstep(.45,.25,al.g)*smoothstep(-.02,.0,al.b-al.g*1.02)*smoothstep(.12,.35,ormMap.Sample(materialSampler,i.uv).r);
 float k=clamp(dot(l,1)/max(dot(al,1),.03),.15,1.25);l=lerp(l,al*min(k,.95),w*.85);
 float3 nu=lerp(.40,.085,smoothstep(9.,13.,i.localPos.x))*k*float3(.16,.07,.24);
 float debut=I>=0&&I<4.02?smoothstep(3.98,4.05,I):1;float eclat=max(pl(I,3.98,4.06,4.2,4.9),max(pl(R,.05,.2,1.1,1.5)*.55,pl(Q,.30,.45,.6,.95)*.7));eclat=max(eclat,F*.5);float niv=lerp(.12,1,debut)*(1+.9*eclat);
 float3 H=lerp(float3(.13,.015,1.),float3(.62,.02,1.),saturate(.5+.5*sin(c.x*.16-T*2.2)));
 l=lerp(l,H*(.5+.5*nv),w*saturate(pow(g,1.2)*1.3*niv));
 float2 e=c/1.9;const float2 s=float2(1,1.7320508);float4 hc=floor(float4(e,e-float2(.5,1))/s.xyxy)+.5;float4 hh=float4(e-hc.xy*s,e-(hc.zw+.5)*s);float2 id=dot(hh.xy,hh.xy)<dot(hh.zw,hh.zw)?hc.xy:hc.zw+50.5;
 float hx=smoothstep(.62,.72,ha(id)+.35*(vb(id*.35+float2(T*.45,0))-.5))*debut;l=lerp(l,float3(.035,.03,.85)*(.5+.5*nv),w*hx*(.34+.45*eclat)*(mat==1?1.:.45));
 // fleches qui montent le long du flanc
 {float2 v=float2(c.x-14.,c.y);float col=floor(v.x/3.6);float2 q=float2(frac(v.x/3.6)-.5,frac(v.y/7.+T*(ha(float2(col,3))>.5?.30:-.30)+ha(float2(col,9)))-.5)*float2(3.6,7.);if(ha(float2(col,3))<=.5)q.y=-q.y;
 q*=1.35;float2 e2=float2(abs(q.x),q.y)-float2(0,.72),dr=float2(.62,-.62);float d=min(bo(q-float2(0,-.18),float2(.17,.72)),length(e2-dr*saturate(dot(e2,dr)/dot(dr,dr)))-.19);float on=step(.72,ha(float2(col,floor(T*.45))))*debut*w*step(0,I)*step(I,60)*(mat==1);l=lerp(l,float3(.95,.85,1),on*smoothstep(.17,.12,d));l=lerp(l,float3(.34,.03,.95),on*smoothstep(.03,-.02,d));}
 if(Q>=0&&Q<.75&&w>.01){float2 zc=floor(c/1.7+float2(.5*fmod(abs(floor(c.y/1.7)),2),0));float s=.20+.16*ha(zc)+.10*saturate((i.localPos.x+4.)/60.);float o=smoothstep(s,s+.012,Q);l=lerp(l,lerp(nu,l,o),w);l=lerp(l,float3(.75,.12,1.)*(.7+.3*nv),w*pl(Q,s-.03,s,s+.035,s+.10)*step(.25,ha(zc+3.)));}
 return float4(srgb(saturate(l)),b.a);}
float4 skinShade(Pixel i,float4 base){
 float4 r=base;int l=int(skinState.x+.5);float3 V=-normalize(i.p),n=normalize(i.n);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));
 [branch]if(l==1)r=mat1(i,base,n,V,nv);
 else [branch]if(l==2)r=mat2(i,base,n,V,nv);
 else [branch]if(l==3)r=mat3(i,base,n,V,nv);
return arcade(i,r,nv,V,l);}
