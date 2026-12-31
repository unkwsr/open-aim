// Forsaken Vandal. Layers: 1 body, 2 gems, 3 reflex sight (uv.x + 4 marks its gem), 5 glowing cracks, 6 light shafts, 7 drifting bits, 8 projector beams.
static const float3 DEEP=float3(0.000,0.075,0.035),MID=float3(0.010,0.360,0.130),TEAL=float3(0.050,0.500,0.360),WARM=float3(0.600,0.250,0.140),GLOW=float3(0.200,0.920,0.260),HOT=float3(0.720,1.000,0.550);
static const float LEVEL=2.,LUX=0.;
static const float3 SPILL=float3(0.150,0.930,0.500); // light leaking from the cracks
float ss(float a,float b,float x){return smoothstep(a,b,x);}
float4 noiseA(float2 u){return iridescenceMask.Sample(materialSampler,u);}
// one clock per event: draw, reload, shot, kill (seconds, negative when idle)
float crackOn(float3 lp){
 if(LEVEL<2.5)return 0.;
 float d=distance(lp,float3(1.8,0.,12.5))/45.,E=skinTimes.x,R=skinTimes.y,a=0.;
 if(E>=0.&&E<1.25)a=ss(d*.10+.08,d*.10+.24,E)*(1.-ss(.92,1.10,E));
 if(R>=0.&&R<2.55)a=max(a,ss(d*.35+.15,d*.35+.55,R)*(1.-ss(2.25,2.48,R)));
 return a;
}
float shotGlow(){float F=skinTimes.z;return (LEVEL<1.5||F<0.)?0.:exp(-F*7.)*(1.-ss(.09,.19,F));}
float killGlow(){float K=skinAction.z;return (LEVEL<3.5||K<0.)?0.:ss(0.,.05,K)*(1.-ss(.35,1.4,K));}
float burst(){ // the cracks flare into flames twice while reloading and once while drawing
 if(LEVEL<2.5)return 0.; float E=skinTimes.x,R=skinTimes.y,a=0.;
 if(E>=0.)a=.92*ss(.36,.46,E)*(1.-ss(.62,.80,E));
 if(R>=0.)a=max(a,max(.85*ss(1.34,1.42,R)*(1.-ss(1.50,1.62,R)),ss(1.64,1.76,R)*(1.-ss(2.10,2.36,R))));
 return a;
}
float4 metalShade(Pixel i,float4 base){
 float3 n=sample_normal(i),v=normalize(-i.p); if(dot(n,v)<0.)n=-n;
 float ndv=saturate(dot(n,v)),fr=pow(1.-ndv,4.); float3 mr=ormMap.Sample(materialSampler,i.uv).rgb;
 float3 tex=srgb(colorMap.Sample(materialSampler,i.uv).rgb),W=float3(.3,.55,.15);
 float k=clamp(dot(base.rgb,W)/max(dot(tex,W),.06),.35,1.2),metal=ss(.25,.75,mr.b),gl=1.-mr.g;
 float lum=dot(tex,W),ch=LUX*ss(.12,.28,max(tex.r,max(tex.g,tex.b))-min(tex.r,min(tex.g,tex.b)));
 float form=saturate(.52+.46*n.y+.16*n.x),ao=lerp(lerp(.25,.45,LUX),1.,pow(mr.r,2.5))*(i.uv.x>1.5?lerp(.24,.38,LUX):1.);
 float3 r=reflect(-v,n); float hi=exp(-16.*pow(r.y-.42+.25*r.x,2.)),side=exp(-30.*pow(r.x+.55,2.))*saturate(.6+r.y),floorR=exp(-14.*pow(r.y+.30,2.)),crisp=ss(.55,.92,hi);
 float3 c;
 if(LUX<.5){ // pewter and dark teal
  tex=lerp(tex,lum*float3(1.,.99,1.),.42*metal);
  c=pow(tex,1.25)*lerp(1.45,1.,metal)*(.44+.42*k)*lerp(lerp(.62,.30,metal)*float3(1.06,.97,.90),lerp(1.05,.98,metal)*float3(.98,1.,1.05),form)*ao;
  c+=tex*(hi*float3(1.02,1.,1.)+.30*crisp+.60*side*float3(.90,.97,1.14)+.62*floorR*float3(1.22,.90,.66))*(.04+.52*gl)*lerp(.34,1.,metal)*ao;
  c+=lerp(float3(.50,.58,.66),tex,.5)*fr*lerp(.10,.26,gl)*ao;
  float lc=dot(c,W); c*=lerp(float3(1.,1.,1.),lerp(float3(1.08,.97,.90),float3(1.03,1.,.97),ss(.45,.85,lc)),metal)*lerp(1.,lerp(.92,1.30,ss(.15,.80,n.z)),metal); c=lerp(c,float3(.38,.46,.42)*(.35+.75*k)*ao,(1.-metal)*.55*ss(.30,.90,form));
 }else{ // cream enamel and polished gold
  float kk=lerp(.80,1.06,saturate((k-.35)/.65)),fz=ss(.15,.80,n.z);
  float3 cream=lerp(tex*float3(.66,.61,.585),tex*float3(1.03,.97,.925),form)*lerp(.50,1.,ss(.50,.66,lum)),gold=lerp(pow(tex,2.9)*float3(.42,.36,.30),pow(tex,1.75)*float3(.85,.77,.64),form*form*(3.-2.*form));
  gold=lerp(dot(gold,W).xxx*float3(1.06,.98,.88),gold,.58)*float3(.96,1.,1.10)*lerp(float3(.90,.80,.74),float3(1.24,1.25,1.16),fz); cream*=float3(.93,.89,.87);
  c=lerp(cream,gold,ch)*kk*ao;
  float sp=saturate((.42*hi+.75*crisp+.36*side)*(.25+1.05*gl))*lerp(.45,1.,ao)*lerp(.35,1.,ss(.25,.70,lum));
  c=lerp(c,lerp(float3(1.,.985,.96),float3(1.,.90,.58),ch),sp*lerp(.55,lerp(.55,.86,fz),ch));
  c+=lerp(float3(.10,.07,.05),float3(.34,.17,.05),ch)*floorR*gl*ao+tex*fr*.22*ao;
 }
 float s=shotGlow()*ss(40.,84.,i.localPos.x)*.6; c=lerp(c,lerp(GLOW,HOT,.45)*(.42+.75*form)*lerp(.6,1.,ao),s*.86); // muzzle light washes over the front
 float g=1./(1.+.10*dot(i.localPos-float3(1.8,0.,12.5),i.localPos-float3(1.8,0.,12.5))); c+=GLOW*g*(.10+.9*killGlow()+.16*burst())*ao*.6;
 return float4(saturate(c),1.);
}
float4 sightShade(Pixel i,float4 base){ // the projector lights the dragon head while aiming, more so on every shot
 float A=ss(.55,.95,skinTimes.w);
 if(i.uv.x>3.){float3 gn=normalize(i.n),gv=normalize(-i.p);float k=saturate(dot(gn,gv));return float4(saturate(lerp(DEEP,TEAL,1.-k*k)+GLOW*(.25+.75*A)*pow(1.-k,2.)+pow(saturate(dot(reflect(-gv,gn),normalize(float3(-.3,.78,.55)))),40.)*.5),1.);}
 float4 m=metalShade(i,base); float3 n=normalize(i.n),v=normalize(-i.p); float rim=1.-saturate(dot(n,v)),l=dot(m.rgb,float3(.3,.55,.15)); float3 lit=lerp(GLOW,HOT,.80);
 m.rgb=lerp(m.rgb,lit*(l*1.25+.02),A*(.16+.30*rim)); m.rgb=saturate(m.rgb+lit*A*(.12*rim+.40*shotGlow()*(.4+.6*saturate(n.y))));
 return m;
}
float4 gemShade(Pixel i){
 float3 n=sample_normal(i),v=normalize(-i.p); if(dot(n,v)<0.)n=-n; float t=viewTime.x,ndv=saturate(dot(n,v));
 float3 gn=normalize(i.n),tg=dot(i.t.xyz,i.t.xyz)>1e-8?normalize(i.t.xyz):float3(1.,0.,0.),bt=cross(gn,tg)*i.t.w; float2 eye=float2(dot(v,tg),dot(v,bt));
 float2 q=i.uv-eye*.10; float mv=LEVEL>1.5?1.:.25;
 float a=noiseA(q*.55+float2(.011*t,-.017*t)*mv).b,b=noiseA(q*.90+float2(-.02*t,.013*t)*mv+.37).b,w=noiseA(q*.70+(a-.5)*.25+float2(.015*t,.02*t)*mv).r;
 float cl=ss(.30,.72,a*.65+w*.55),am=ss(.46,.72,b)*ss(.15,.55,w+.15);
 float3 c=lerp(DEEP,MID,cl); c=lerp(c,TEAL,ss(.42,.72,w)*.80); c=lerp(c,WARM,am*.74);
 c*=.55+.75*ss(.05,.95,ndv)*saturate(.65+.45*n.y);
 float ln=glowMap.Sample(materialSampler,i.uv).g,ln2=glowMap.Sample(materialSampler,i.uv-eye*.018).g,pulse=.90+.10*sin(t*2.1+i.uv.x*6.);
 float ev=.55*crackOn(float3(1.8,0.,12.5))+.8*shotGlow()+1.2*killGlow();
 c+=GLOW*ss(.03,.6,ln2)*.40+GLOW*ev*.35; float core=ss(.05,.40,ln); c=lerp(c,lerp(GLOW,HOT,saturate(.30+.5*ev))*pulse,core);
 float3 r=reflect(-v,n),L1=normalize(float3(-.25,.77,-.60)); float low=ss(.30,.78,n.z); c*=lerp(.50,.92,low); c+=GLOW*low*low*lerp(.13,.02,LUX)+TEAL*low*low*float3(.4,1.15,1.)*.42*LUX; float g1=saturate(dot(r,L1)); c+=TEAL*(pow(1.-ndv,2.)*.75+ss(.05,.85,-n.y)*.38); c+=ss(.935,.982,g1)*.80+ss(.70,.92,g1)*.10;
 return float4(saturate(c),1.);
}
float4 skinShade(Pixel i,float4 base){
 int L=(int)(skinState.x+.5); float t=viewTime.x; float2 uv=i.uv;
 if(L==1)return metalShade(i,base);
 if(L==3)return sightShade(i,base);
 if(L==2)return gemShade(i);
 if(L==8){ // beams from the open wings
  float A=ss(.80,.98,skinTimes.w); if(A<.01)return float4(0.,0.,0.,0.);
  float x=frac(uv.x)*2.-1.,h=uv.y,k=floor(uv.x),fl=normalMap.Sample(materialSampler,float2(k*.37+x*.06,h*.25-t*.6)).a,top=.62+.38*fl;
  float w=abs(x)/max(1.-h/top,.02),a=(1.-ss(.35,1.,w))*(1.-ss(top*.55,top,h));
  return float4(saturate(lerp(lerp(GLOW,TEAL*1.25,LUX),HOT,.25+.45*(1.-h)*(1.-saturate(w)))),saturate(a*.85*A));
 }
 if(L==5){ // painted cracks: hot thread, coloured body, soft halo
  float on=crackOn(i.localPos); if(on<.004)return float4(0.,0.,0.,0.);
  float3 m=colorMap.Sample(materialSampler,uv).rgb; float fl=.85+.15*sin(t*7.+i.localPos.x*.6),core=ss(.35,.95,m.r),body=ss(.06,.55,m.r);
  float halo=pow(saturate(m.b),2.)*.36,b=burst(); float4 nz=normalMap.Sample(materialSampler,float2(i.localPos.x*.045+t*.10,i.localPos.z*.06-t*.35));
  float fill=b*ss(.30,.62,m.b*.85+(nz.a-.35)*.45),st=ss(.34,.62,nz.a); float a=saturate(max(max(core,max(body*.95,halo))*on*fl,fill*.88));
  float3 c=lerp(SPILL*(.70+.5*body),HOT,core*.85); return float4(saturate(lerp(c,lerp(lerp(MID,SPILL,.72),HOT,saturate(st*.75+core*.6+body*.25)),fill)),a);
 }
 if(L==6){ // light leaking out of the cracks
  float on=crackOn(i.localPos); if(on<.004)return float4(0.,0.,0.,0.);
  float h=saturate(uv.y),b=burst(); float4 na=normalMap.Sample(materialSampler,float2(i.localPos.x*.030+t*.06,uv.y*.22+t*.55)),nb=normalMap.Sample(materialSampler,float2(i.localPos.x*.055-t*.05,uv.y*.35+t*.80));
  float fx=.6*na.a+.4*nb.r,wisp=on*pow(h,2.2)*ss(.15,.75,na.a)*.24,flame=b*ss(.0,.22,h*1.30-.98+(fx-.38)*1.25-(1.-LUX)*.10);
  return float4(saturate(lerp(lerp(MID,SPILL,saturate(.35+flame)),HOT,flame*ss(.42,.72,fx)*.80)),saturate(max(wisp,flame*.86)));
 }
 float2 su=float2(frac(uv.x),uv.y)*2.-1.; float n=normalMap.Sample(materialSampler,su*.13+i.t.w*.5+uv.x*.2).b,r=length(su)*(.80+.55*n),fade=i.t.w;
 float ring=exp(-pow((r-.62)/.085,2.)),inside=1.-ss(.52,.66,r); if(LEVEL<1.5)return float4(0.,0.,0.,0.);
 return float4(saturate(lerp(DEEP*.6,lerp(SPILL,HOT,.35),ring)),saturate(ring+inside*.12)*ss(0.,.25,fade));
}
