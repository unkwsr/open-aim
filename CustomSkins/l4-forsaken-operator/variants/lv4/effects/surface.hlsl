// Forsaken Operator. Layers: 1 body, 2 side gem, 3 scope, 4 scope gem, 5 glowing cracks, 6 light shafts, 7 drifting bits.
static const float3 DEEP=float3(0.000,0.075,0.035),MID=float3(0.010,0.360,0.130),TEAL=float3(0.050,0.500,0.360),WARM=float3(0.600,0.250,0.140),GLOW=float3(0.200,0.920,0.260),HOT=float3(0.720,1.000,0.550);
static const float LEVEL=4.,LUX=0.;
float ss(float a,float b,float x){return smoothstep(a,b,x);}
float4 noiseA(float2 u){return iridescenceMask.Sample(materialSampler,u);}
// one clock per event: draw, reload, shot, kill (seconds, negative when idle)
float crackOn(float3 lp){
 if(LEVEL<2.5)return 0.;
 float d=distance(lp,float3(10.5,3.3,11.5))/48.,E=skinTimes.x,R=skinTimes.y,a=0.;
 if(E>=0.&&E<1.7)a=ss(d*.48+.06,d*.48+.28,E)*(1.-ss(1.05,1.62,E+d*.12));
 if(R>=0.&&R<4.7)a=max(a,ss(d*.80+.12,d*.80+.45,R)*(1.-ss(3.1,4.5,R+d*.35)));
 return a;
}
float shotGlow(){float F=skinTimes.z;return (LEVEL<1.5||F<0.)?0.:exp(-F*7.)*(1.-ss(.09,.19,F));}
float killGlow(){float K=skinAction.z;return (LEVEL<3.5||K<0.)?0.:ss(0.,.05,K)*(1.-ss(.35,1.4,K));}
float burst(){ // the cracks flare into flames twice while reloading and once while drawing
 if(LEVEL<2.5)return 0.; float E=skinTimes.x,R=skinTimes.y,a=0.;
 if(E>=0.)a=lerp(.62,.85,LUX)*ss(.64,.74,E)*(1.-ss(.86,1.04,E));
 if(R>=0.)a=max(a,max(ss(2.02,2.12,R)*(1.-ss(2.28,2.48,R)),ss(2.98,3.08,R)*(1.-ss(3.20,3.42,R))));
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
 }else{ // cream enamel and polished gold
  float kk=lerp(.80,1.06,saturate((k-.35)/.65));
  float3 cream=lerp(tex*float3(.66,.61,.585),tex*float3(1.03,.97,.925),form)*lerp(.50,1.,ss(.50,.66,lum)),gold=lerp(pow(tex,2.9)*float3(.42,.36,.30),pow(tex,1.75)*float3(.85,.77,.64),form*form*(3.-2.*form));
  c=lerp(cream,gold,ch)*kk*ao;
  float sp=saturate((.42*hi+.75*crisp+.36*side)*(.25+1.05*gl))*lerp(.45,1.,ao)*lerp(.35,1.,ss(.25,.70,lum));
  c=lerp(c,lerp(float3(1.,.985,.96),float3(1.,.90,.58),ch),sp*lerp(.72,.84,ch));
  c+=lerp(float3(.10,.07,.05),float3(.34,.17,.05),ch)*floorR*gl*ao+tex*fr*.22*ao;
 }
 float s=shotGlow()*ss(26.,74.,i.localPos.x); c=lerp(c,lerp(GLOW,HOT,.45)*(.42+.75*form)*lerp(.6,1.,ao),s*.86); // muzzle light washes over the front
 float g=1./(1.+.10*dot(i.localPos-float3(10.5,3.3,11.5),i.localPos-float3(10.5,3.3,11.5))); c+=GLOW*g*(.10+.9*killGlow()+.16*burst())*ao*.6;
 return float4(saturate(c),1.);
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
 float ev=.55*crackOn(float3(10.5,3.3,11.5))+.8*shotGlow()+1.2*killGlow();
 c+=GLOW*ss(.03,.6,ln2)*.40+GLOW*ev*.35; float core=ss(.05,.40,ln); c=lerp(c,lerp(GLOW,HOT,saturate(.30+.5*ev))*pulse,core);
 float3 r=reflect(-v,n),L1=normalize(float3(-.30,.78,.55)); float g1=saturate(dot(r,L1)); c+=TEAL*(pow(1.-ndv,2.)*.75+ss(.05,.85,-n.y)*.38); c+=pow(g1,60.)*.60+ss(.80,.95,g1)*.10;
 return float4(saturate(c),1.);
}
float4 skinShade(Pixel i,float4 base){
 int L=(int)(skinState.x+.5); float t=viewTime.x; float2 uv=i.uv;
 if(L==1||L==3)return metalShade(i,base);
 if(L==2||L==4)return gemShade(i);
 if(L==5){ // painted cracks: hot thread, coloured body, soft halo
  float on=crackOn(i.localPos); if(on<.004)return float4(0.,0.,0.,0.);
  float3 m=colorMap.Sample(materialSampler,uv).rgb; float fl=.85+.15*sin(t*7.+i.localPos.x*.6),core=ss(.35,.95,m.r),body=ss(.06,.55,m.r);
  float halo=pow(saturate(m.b),2.)*.36,b=burst(); float4 nz=normalMap.Sample(materialSampler,float2(i.localPos.x*.045+t*.10,i.localPos.z*.06-t*.35));
  float fill=b*ss(.30,.62,m.b*.85+(nz.a-.35)*.45),st=ss(.34,.62,nz.a); float a=saturate(max(max(core,max(body*.95,halo))*on*fl,fill*.88));
  float3 c=lerp(GLOW*(.70+.5*body),HOT,core*.85); return float4(saturate(lerp(c,lerp(lerp(MID,GLOW,.72),HOT,saturate(st*.75+core*.6+body*.25)),fill)),a);
 }
 if(L==6){ // light leaking out of the cracks
  float on=crackOn(i.localPos); if(on<.004)return float4(0.,0.,0.,0.);
  float h=saturate(uv.y),b=burst(); float4 na=normalMap.Sample(materialSampler,float2(i.localPos.x*.030+t*.06,uv.y*.22+t*.55)),nb=normalMap.Sample(materialSampler,float2(i.localPos.x*.055-t*.05,uv.y*.35+t*.80));
  float fx=.6*na.a+.4*nb.r,wisp=on*pow(h,2.2)*ss(.15,.75,na.a)*.24,flame=b*ss(.0,.22,h*1.30-.98+(fx-.38)*1.25-(1.-LUX)*.10);
  return float4(saturate(lerp(lerp(MID,GLOW,saturate(.35+flame)),HOT,flame*ss(.42,.72,fx)*.80)),saturate(max(wisp,flame*.86)));
 }
 float2 su=float2(frac(uv.x),uv.y)*2.-1.; float n=normalMap.Sample(materialSampler,su*.13+i.t.w*.5+uv.x*.2).b,r=length(su)*(.80+.55*n),fade=i.t.w;
 float ring=exp(-pow((r-.62)/.085,2.)),inside=1.-ss(.52,.66,r); if(LEVEL<1.5)return float4(0.,0.,0.,0.);
 return float4(saturate(lerp(DEEP*.6,lerp(GLOW,HOT,.35),ring)),saturate(ring+inside*.12)*ss(0.,.25,fade));
}
