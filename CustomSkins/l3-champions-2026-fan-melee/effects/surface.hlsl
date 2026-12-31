// Champions 2026 Fan. Layers: 1 blades, 2 fan, 3 seal, 4 lettering, 5 rim fire, 6 blade aura, 7 swipe, 8 stab, 9 sparks.
static const float LROW=0.;            // row of the season gradient: dragon gold or snake red
static const float3 TEAM=float3(1.0,0.62,0.16);
static const float3 HOT=float3(1.,.97,.80);
static const float LEVEL=1.;
float ss(float a,float b,float x){return smoothstep(a,b,x);}
float3 lut(float x,float r){return iridescenceMask.SampleLevel(clampedSampler,float2(clamp(x,.01,.99),(r+.5)*.25),0.).rgb;}
float pulse(float t,float w){return t<0.?0.:exp(-t/w)*ss(0.,.03,t);}
// How hard the fan is glowing right now: draw, hit, then the opening flourish of the inspect and its fanning loop.
float energy(){
 float E=skinTimes.x,F=skinTimes.z,I=skinState.y,e=0.;
 if(E>=0.)e+=1.1*pulse(E-.06,.28);
 if(F>=0.)e+=1.1*pulse(F-.14,.24)+.55*pulse(F-.90,.22);
 if(I>=0.)e+=1.2*pulse(I-1.66,.45)+(I>2.75?.45*pulse(fmod(I-2.75,.5833),.20):0.);
 return min(e,1.5);
}
float4 normalMapFx(float2 u){return float4(.5,.5+.5*sin(u.x*7.+3.*sin(u.y*4.)),.5+.5*sin(u.y*9.+2.6*sin(u.x*6.+1.)),0.);}
float4 metalShade(Pixel i,float4 base,bool cloth){
 float3 n=sample_normal(i),v=normalize(-i.p); if(dot(n,v)<0.)n=-n;
 float ndv=saturate(dot(n,v)),fr=pow(1.-ndv,4.); float3 mr=ormMap.Sample(materialSampler,i.uv).rgb;
 float3 tex=srgb(colorMap.Sample(materialSampler,i.uv).rgb),W=float3(.3,.55,.15);
 float k=clamp(dot(base.rgb,W)/max(dot(tex,W),.06),.35,1.2),metal=ss(.25,.75,mr.b),gl=1.-mr.g;
 float form=saturate(.62+.36*n.y+.12*n.x),ao=lerp(.55,1.,mr.r);
 float3 r=reflect(-v,n); float strip=exp(-22.*pow(r.y-.42+.25*r.x,2.))+.5*exp(-40.*pow(r.x+.55,2.))*saturate(.6+r.y);
 float3 c=pow(tex,1.18)*(.50+.44*k)*lerp(.80,1.10,form)*ao;
 c+=tex*strip*(.05+.40*gl)*lerp(.35,1.,metal)*ao+lerp(float3(.55,.60,.68),tex,.5)*fr*lerp(.10,.24,gl)*ao;
 if(LEVEL<1.5)return float4(saturate(c),1.);
 float2 pv=i.localPos.xz-float2(0.,-10.9); float r_=length(pv),t=viewTime.x,e=energy(); float4 T1=normalMapFx(float2(pv.x*.021+t*.10,pv.y*.021-t*.22));
 if(cloth){ // black band and ivory paper; the painted lines glow and light sheets run across it when it snaps open
  float m=saturate(glowMap.Sample(materialSampler,i.uv).b*1.3-.05); float g=m*(.04+.08*(.5+.5*sin(i.uv.x*16.-t*2.1))+.75*e);
  c=c*(1.-.45*saturate(g))+TEAM*g;
  float d=iridescenceGradient.Sample(materialSampler,float2(atan2(pv.x,pv.y)*.42+t*.12,r_*.010-t*.35)).a,fl=skinState.y>=0.?0.:ss(.70,.86,d+.16*saturate(e)-.14)*ss(.30,.85,e);
  c=lerp(c,lerp(lut(.46,LROW),HOT,.60),fl*.85); c+=TEAM*.10*e*(1.-fl);
 }else{ // the season light lives on the edge and the point: always on a little, flooding the blade while it moves
  float ed=glowMap.Sample(materialSampler,i.uv).r*ss(20.,27.,r_),I=skinState.y,F=skinTimes.z;
  float spin=I<0.?0.:ss(.22,.36,I)*(1.-ss(1.45,1.62,I)),hit=F<0.?0.:ss(.10,.18,F)*(1.-.75*ss(.35,1.3,F))*(1.-ss(1.3,1.6,F)),w=max(spin,.42*hit);
  float point_=ss(45.,61.,r_)*step(.01,ed),rim=pow(ed,14.),n=T1.b*.6+T1.g*.5;
  float gm=saturate(pow(ed,7.)*(.85+.15*point_)+pow(ed,3.)*(.06+.26*point_)+w*ss(.10,.75,ed*.75+.35*ss(26.,40.,r_)+.25*(n-.5)));
  float rib=ed>.005?0.:ss(40.,60.,r_)*(.18+.50*saturate(n*1.1)*(I>1.7?1.:.45+.55*saturate(e))); // inner ribs: brown heat towards the point
  float k2=saturate(max(gm,rib)); c*=float3(.95,.97,1.05); c=lerp(c,lut(.13+.35*k2,LROW)*lerp(.45+.75*dot(c,.3333),1.,k2),ss(.02,.60,k2)*.94);
  c=lerp(c,HOT,saturate(pow(ed,11.)*(.80+.20*w)+w*.60*pow(ed,3.5)+(ed>.005?0.:.55*ss(50.,61.,r_)*(.6+.4*n))));
 }
 return float4(saturate(c),1.);
}
float4 fireOut(float x,float a,float row,float gain){return float4(saturate(lut(x,row)*gain),saturate(a));}
float4 skinShade(Pixel i,float4 base){
 int L=(int)(skinState.x+.5); float t=viewTime.x; float2 uv=i.uv;
 if(L<3)return metalShade(i,base,L==2);
 if(L==3){float3 c=srgb(colorMap.Sample(materialSampler,uv).rgb); float sat_=max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b)); return float4(saturate(lerp(c*.75,c*1.25+.15*c*energy(),ss(.15,.5,sat_))),1.);}
 if(L==4){float3 c=srgb(colorMap.Sample(materialSampler,uv).rgb); return float4(saturate(c*float3(1.15,1.05,.85)+TEAM*(.06+.35*energy())),1.);}
 if(L==5){ // rim fire: thin tongues, dark at the tip, white hot where they leave the fan
  float n=normalMap.Sample(materialSampler,float2(uv.x*5.,uv.y*.6-t*.6)).g,T=normalMap.Sample(materialSampler,float2(uv.x*3.,uv.y*.55-t*.35)).r;
  float h=saturate(1.-uv.y),f=saturate(T*1.25+n*1.5-.30)*(1.-h)*1.5-h*.55+pow(1.-h,5.)*.55;
  float3 c=lut(.16+.40*saturate(f),LROW); c=lerp(c,HOT,ss(.80,1.35,f+.45*pow(1.-h,6.))*.75);
  return float4(saturate(c*(1.+.2*energy())),ss(.10,.62,f)*.88);
 }
 if(L==6){ // flame outline: only the far side of a slightly larger blade, so it never tints the metal
  if(dot(normalize(i.n),normalize(i.p))<0.)return float4(0.,0.,0.,0.);
  float2 q=i.localPos.xz*.035; float s=normalMap.Sample(materialSampler,q*float2(1.2,.6)+float2(0.,-t*.18)).b*.65+normalMap.Sample(materialSampler,q*2.3+float2(t*.05,-t*.33)).b*.55;
  float f=(.35+.9*s)*(1.+.5*energy()); return fireOut(.20+.36*saturate(f),ss(.25,.95,f)*.75,LROW,1.);
 }
 float F=skinTimes.z,E=skinTimes.x,I=skinState.y;
 if(L==7){
  float k0=floor(uv.x),u=(uv.x-k0-.01)/.98,v=uv.y;
  if(k0<2.5){ // cut: a crisp hairline on the outer edge, a torn flame hanging from it close to the head
   float age=F-(.145+.135*(1.-u)); if(F<0.||age<0.)return float4(0.,0.,0.,0.);
   float ends=ss(0.,.05,u)*ss(0.,.22,1.-u);
   if(LEVEL<1.5){float a=.80*saturate(1.-age/.10)*(1.-ss(.02,.75,v))*ends*ss(0.,.03,v); return float4(lerp(float3(.62,.63,.64),float3(.93,.93,.92),1.-ss(0.,.2,v)),a);}
   float k=saturate(age/.40),sd=k0*.31,n1=normalMap.Sample(materialSampler,float2(u*1.5+sd-F*.5,v*.9+sd)).a,n2=normalMap.Sample(materialSampler,float2(u*2.6-F*1.2,v*1.3+sd)).g;
   float x=(v-.07)/lerp(.085,.030,k),ln_=exp(-x*x)*pow(1.-k,.8);
   float fl=saturate((n1*.9+n2*.6-.25-v*1.15)*2.4-age*11.)*(1.-ss(.10,.20,age))*ss(.02,.06,v);
   float a=ends*saturate(ln_*.95+fl*.85); return float4(saturate(lerp(lut(.26+.30*fl,LROW),HOT,saturate(exp(-x*x)*.9+ss(.6,1.,fl)*.5))),a);
  }
  if(k0<5.5){ // sheet behind the moving point: white rim, liquid light inside, thinning out to a thread
   float A=k0<3.5?ss(.24,.36,I)*(1.-ss(1.34,1.48,I)):(E>=0.&&E<.8?ss(.02,.06,E)*(1.-ss(.30,.62,E)):ss(.09,.14,F)*(1.-ss(.18,.36,F))*.8);
   float n1=normalMap.Sample(materialSampler,float2(u*1.1-t*.9,v*.42+k0*.3)).a,n2=normalMap.Sample(materialSampler,float2(u*1.7-t*1.3,v*.7+k0*.2)).b;
   float len=k0<3.5?1.:1.15,x=v/lerp(.085,.014,ss(0.,.75,u)),ln_=exp(-x*x)*(1.-ss(.70,.98,u));
   float soft=(1.-ss(.45,.98,v+.35*u))*(1.-ss(.20,.72,u/len)),cl=ss(.40,.85,n1*.75+n2*.45);
   float a=A*saturate(ln_+soft*(.52+.48*cl)); return float4(saturate(lerp(lut(.25+.14*cl+.10*(1.-u)*(1.-v),LROW),HOT,saturate(ln_*1.1+cl*cl*.42*(1.-v)))),a);
  }
  // opening of the inspect: a ring of light teeth that runs from the pivot over the rim and breaks up
  float g=saturate((I-1.72)/.20),q=(v-.16)/.84,sec=abs(frac(u*7.+.5)*2.-1.),n1=normalMap.Sample(materialSampler,float2(u*2.,q*.6-g*.5)).a;
  float x=(q-.045)/.05,ln_=exp(-x*x),teeth=1.-ss(.02+.60*pow(sec,7.),.06+.84*pow(sec,7.),q),br=1.-ss(.62,1.,g),spots=ss(.52,.70,n1);
  float a=ss(0.,.06,g)*(1.-ss(.90,1.25,(I-1.72)/.20))*saturate((ln_+teeth*(.9-.5*q)+.80*(1.-q*.6)*br)*lerp(spots,1.,br));
  return float4(saturate(lerp(lut(.16+.06*(1.-q)+.26*teeth,LROW),HOT,saturate(ln_*1.1+teeth*.7*(1.-q)))),a*ss(0.,.03,u)*ss(0.,.03,1.-u));
 }
 if(L==8){
  float k0=floor(uv.x),u=uv.x-k0;
  if(k0>1.5){ // four frame starburst where the point stops
   float2 q=float2(u-.5,uv.y-.5)*2.; float age=F-.205,r=length(q),an_=atan2(q.y,q.x)+k0; if(F<0.||age<0.||age>.12||r>1.)return float4(0.,0.,0.,0.);
   float k=age/.12,ray=pow(abs(cos(an_*3.5)),26.)+.7*pow(abs(cos(an_*2.5+1.1)),40.),len=lerp(.75,1.,k);
   float a=saturate(exp(-r*r*40.)*1.2+ray*(1.-ss(.25,len,r))*1.1)*(1.-k*k); return float4(saturate(lerp(lut(.46,LROW),HOT,exp(-r*r*14.))),a);
  }
  float age=F-.20-.05*(1.-u); if(F<0.||age<0.||age>.11)return float4(0.,0.,0.,0.); // thrust: a few thin streaks
  float k=age/.11,a1=normalMap.Sample(materialSampler,float2(uv.y*7.+k0*.4,.21)).g,a2=normalMap.Sample(materialSampler,float2(uv.y*3.3,.63+k0*.2)).r;
  float ray=ss(.50,.88,a1*.75+a2*.65),a=ss(0.,.45,u)*ss(0.,.25,1.-u)*ray*(1.-k)*.75;
  return float4(saturate(lerp(lut(.42,LROW),HOT,ss(.5,1.,ray)*.6)),saturate(a));
 }
 float2 su=float2(frac(uv.x),uv.y); float w=(1.-abs(su.x*2.-1.))*(1.-abs(su.y*2.-1.)); float a=ss(.02,.22,w)*i.t.w; return float4(saturate(lerp(lut(.42,LROW),HOT,ss(.15,.6,w))),a);
}
