// Onimaru Kunitsuna. Layers: 1 metal, 2 eyes, 3 spirit shell (skull, blade, blade root), 4 tendrils, 5 glow and sprites, 6 cuts, 7 drips, 8 petals of light.
static const float3 DEEP=float3(0.,0.42,0.17),GLOW=float3(0.08,0.93,0.33),TEND=float3(0.05,0.93,0.5),HOT=float3(0.66,1.,0.84),EDGE=float3(0.42,1.,0.58),BODY=float3(0.1,0.84,0.25);
static const float LEVEL=1.;
float ss(float a,float b,float x){return smoothstep(a,b,x);}
float4 nz4(float2 u){return normalMap.Sample(materialSampler,u);} // r flowing smoke, g tendril, b soft tendril, a clouds
float pk(float t){return ss(-.05,.03,t)*exp(-max(t,0.)*7.);}
// x: how solid the spirit is, y: burst when the blade clicks home, z: tendrils pulled in
float3 state(int s){
 float E=skinTimes.x,F=skinTimes.z,I=skinState.y;
 if(s==1)return float3(F<2.26?max(lerp(1.,.05,saturate(F/.2)),lerp(.05,.5,saturate((F-.23)/2.03))):1.,pk(F-2.30),ss(.2,.46,F)*(1.-ss(2.24,2.6,F)));
 if(s==2)return float3(F<1.87?max(lerp(1.,.05,saturate(F/.14)),lerp(.05,.5,saturate((F-.14)/1.73))):1.,pk(F-1.88),ss(.2,.3,F)*(1.-ss(1.87,2.05,F)));
 if(s==3)return float3(ss(.60,.63,E),pk(E-.64),1.-ss(.6,.85,E));
 if(s==4){
  float a=I<1.06?lerp(1.,.45,ss(.97,1.06,I)):(I<2.71?lerp(.45,.55,saturate((I-1.6)/1.1)):(I<3.49?lerp(.55,.95,(I-2.71)/.78):(I<3.69?lerp(.95,.14,(I-3.49)/.2):(I<5.38?lerp(.14,.02,ss(3.7,4.5,I)):lerp(.02,1.,ss(6.4,6.57,I))))));
  return float3(max(a,.5*ss(5.3,5.6,I)),pk(I-1.0)*.8+1.4*pk(I-6.57),ss(2.36,2.44,I)*(1.-ss(6.55,6.85,I)));
 }
 return float3(1.,0.,0.);
}
float4 metalShade(Pixel i,float4 base){
 float3 n=sample_normal(i),v=normalize(-i.p); if(dot(n,v)<0.)n=-n;
 float ndv=saturate(dot(n,v)),fr=pow(1.-ndv,4.); float3 mr=ormMap.Sample(materialSampler,i.uv).rgb;
 float3 tex=srgb(colorMap.Sample(materialSampler,i.uv).rgb),W=float3(.3,.55,.15);
 float k=clamp(dot(base.rgb,W)/max(dot(tex,W),.06),.35,1.2),metal=ss(.25,.75,mr.b),gl=1.-mr.g,ch=ss(.10,.35,max(tex.r,max(tex.g,tex.b))-min(tex.r,min(tex.g,tex.b)));
 float form=saturate(.52+.46*n.y+.14*n.x),ao=lerp(.42,1.,pow(mr.r,2.)); float3 r=reflect(-v,n);
 float hi=exp(-18.*pow(r.y-.42+.25*r.x,2.)),side=exp(-34.*pow(r.x+.55,2.))*saturate(.6+r.y),lowR=exp(-14.*pow(r.y+.30,2.));
 float steel=metal*(1.-ch);
 float3 c=pow(tex,lerp(1.15,1.65,metal*ch))*(.44+.44*k)*lerp(lerp(.62,.34,metal),lerp(1.06,.92,metal),form)*ao;
 c=lerp(c,tex*(.13+.72*ss(.20,1.,r.y))*lerp(1.,.62,ss(.35,.95,r.z))*ao,steel*.85); c=lerp(c,float3(.90,.90,.89),steel*.80*ss(.80,.98,dot(r,float3(-.161,.912,-.376)))*ss(.12,.5,dot(tex,W))); c*=lerp(float3(1.,1.,1.),float3(.86,.84,.72),metal*ch); // polished steel mirrors a dark room with a bright ceiling
 c+=tex*(hi*float3(1.02,1.,.98)+.55*side*float3(.92,.98,1.10)+.40*lowR*float3(1.15,.90,.70))*(.05+.52*gl)*lerp(.30,1.,metal)*ao;
 c+=lerp(float3(.50,.56,.64),tex,.55)*fr*lerp(.08,.26,gl)*ao;
 return float4(saturate(c),1.);
}
float4 skinShade(Pixel i,float4 base){
 int L=(int)(skinState.x+.5); float t=viewTime.x; float2 uv=i.uv;
 if(L==1)return metalShade(i,base);
 float3 n=normalize(i.n),v=normalize(-i.p); float ndv=abs(dot(n,v));
 if(L==2){float3 c=lerp(GLOW,HOT,.55+.25*sin(t*2.3)*.4); return float4(saturate(c*(LEVEL<1.5?.55:1.)*(.75+.35*ndv)),1.);}
 if(LEVEL<1.5&&L!=6)return float4(0.,0.,0.,0.);
 int s=(int)floor(uv.y*.25+.001); float y=uv.y-4.*s,k0=floor(uv.x),x=uv.x-k0; float3 st=state(s); float E=skinTimes.x,F=skinTimes.z,I=skinState.y,A=st.x,B=st.y;
 if(L==3){
  float fz=pow(1.-ndv,2.2),u=saturate((i.localPos.z-23.)/97.);
  if(k0<.5){ // the skull burns from inside: light on the rims, a veil over the metal, dark on the flats
   float3 q=i.localPos; float sm=nz4(float2(q.z*.05-t*.22,q.x*.06+q.y*.05)).a; float a=A*(.05+.80*fz+.16*ss(.45,.9,sm))+B*(.22+.65*fz);
   return float4(saturate(lerp(GLOW,HOT,saturate(fz*.45+B*.7))),saturate(a*.92));
  }
  if(k0<1.5){
   float a=0.,h=0.;
   if(s==4){ float d=(I-.80)/1.0; // drawn from the scabbard: the light sits at its mouth and thins out towards the guard
    if(d>0.&&d<1.25){float c=saturate(d*1.12-.04),g=ss(c-.40,c+.02,u)*(1.-ss(.98,1.2,d)); a=g*.92; h=g*g*.8;}
    float w=ss(.95,1.35,I)*(1.-ss(1.95,2.40,I)); // the demon looks back from the steel
    if(w>.001){float dz=(i.localPos.z-30.)*.1; float2 m=float2(.5+(i.localPos.z-40.)/60.,  .70-(i.localPos.x+.14+dz*(.22+.18*dz))/30.+.012*(nz4(float2(u*3.,t*.5)).r-.5)); if(m.x>0.&&m.x<1.&&m.y>0.&&m.y<1.){float4 q=colorMap.Sample(clampedSampler,m); float3 mc=srgb(q.rgb); float ey=ss(1.,.45,length((m-float2(m.x<.5?.405:.595,.630+.10*abs(m.x-.5)*-1.+.0095))/float2(.040,.017))); float ma=q.a*w*.60*ss(.02,.22,m.x)*(1.-ss(.78,.98,m.x)); float3 cc=lerp(lerp(mc*.75,GLOW*.5,.35),lerp(GLOW,HOT,.35),ey); ma=saturate(max(ma,ey*w*.95)); a=saturate(a); float oa=1.-(1.-a)*(1.-ma); if(oa>.003)return float4(saturate((lerp(GLOW,EDGE,h)*a+cc*ma*(1.-a))/oa),oa);}}
   }
   float T=s==1?F-1.22:(s==2?F-.75:(s==4?I-5.36:-1.)); // light poured down the blade before it goes back in
   if(T>0.&&T<1.4){float c=lerp(-.15,1.25,T/.6),g=T<.62?exp(-pow((u-c)/.30,2.)):0.,bs=exp(-u*6.)*ss(0.,.12,T)*(1.-ss(1.15,1.38,T))*.75; a=max(a,g*(s==4?.62+.38*fz:.12+.80*fz)+bs*(.35+.65*fz)); h=max(h,g*(s==4?.5:.25));}
   a=max(a,A*fz*.30*ss(.85,.05,u)); a=max(a,(A*.55+B)*pow(1.-saturate((i.localPos.z-23.)/21.),1.6)*(.45+.55*fz)); return float4(saturate(lerp(GLOW,EDGE,saturate(h+fz*.25))),saturate(a));
  }
  float a=(A*.55+B)*pow(1.-saturate((i.localPos.z-23.)/21.),1.6)*(.45+.55*fz); return float4(saturate(lerp(GLOW,HOT,B*.6)),saturate(a));
 }
 if(L==4){ // two thick strands and their glow, waving out of the eye sockets
  float wide=k0>1.5?1.:0.,sd=k0*.37; float w=sin(x*9.+t*2.6+sd*9.)*.12*(1.-x),d=abs(y-.5-w)*2.;
  float tx=nz4(float2(x*.7+t*.22+sd,y*.9+.05)).b,str=.5+.5*cos((y-w)*19.+x*2.5),prof=lerp((1.-ss(.25,.72,d))*(.32+.68*str*str)*(.85+.15*tx),pow(saturate(1.-d),1.5)*.16,wide);
  float ends=ss(0.,.45,x)*(1.-ss(.95,1.,x)),a=pow(A,.4)*(1.-st.z)*prof*ends*(1.3+.6*B); float core=str*str*(1.-ss(.05,.60,d))*(1.-wide)*ss(.2,1.,x);
  return float4(saturate(lerp(TEND,HOT,saturate(core*.62+B*.5))),saturate(a));
 }
 if(L==5){
  if(k0<.5){float f=saturate(dot(n,v)); return float4(GLOW,saturate((A*.16+B*.35)*f*f*ss(0.,.4,f)));}
  float S=s==1?F-2.30:(s==2?F-1.88:(s==3?E-.62:I-6.55)); float2 q=float2(x-.5,y-.5)*2.; float r=length(q),an_=atan2(q.y,q.x);
  if(k0<1.5){float k=saturate(S/.30),ray=pow(abs(cos(an_*2.5+.4)),18.)+.7*pow(abs(cos(an_*3.5+1.3)),30.)+.6*pow(abs(cos(an_*1.5+2.1)),40.); float a=(exp(-r*r*16.)*1.3+ray*pow(saturate(1.-r),1.6)*1.2)*pow(1.-k,1.3); return float4(saturate(lerp(GLOW,HOT,exp(-r*r*9.)+.35*(1.-k))),saturate(a));}
  if(k0<2.5){float g=saturate(1.-r); return float4(GLOW,saturate(g*g*.62*(1.-saturate(S/.40))));}
  float g=saturate(1.-r); float w=s==1?ss(1.22,1.4,F)*(1.-ss(1.5,1.95,F)):(s==2?ss(.75,.93,F)*(1.-ss(1.,1.45,F)):ss(1.,1.2,I)*(1.-ss(1.35,1.7,I))+ss(3.45,3.55,I)*(1.-ss(3.7,4.2,I))+ss(5.2,5.4,I)*(1.-ss(5.5,5.9,I)));
  return float4(GLOW,saturate(g*g*.12*w));
 }
 if(L==6){ // cuts: a white hot upper edge, smoke combed along the stroke underneath
  static const float4 K[16]={float4(0.165,0.290,1.000,0.0),float4(0.220,0.240,0.700,1.0),float4(0.240,0.240,0.700,1.0),float4(0.160,0.320,1.000,0.0),float4(0.190,0.240,0.700,1.0),float4(0.210,0.240,0.700,1.0),float4(0.185,0.260,1.000,0.0),float4(0.230,0.240,0.700,1.0),float4(0.250,0.240,0.700,1.0),float4(0.190,0.280,1.000,0.0),float4(0.260,0.260,0.800,1.0),float4(0.280,0.280,0.500,1.0),float4(0.330,0.260,0.500,1.0),float4(2.360,0.800,1.000,2.0),float4(3.270,0.420,1.000,2.0),float4(4.340,0.860,1.000,2.0)}; float4 p=K[(int)k0]; float clk=k0>12.5?I:F,a0=clk-p.x; if(a0<0.||a0>p.y)return float4(0.,0.,0.,0.); float k=a0/p.y;
  if(LEVEL<1.5){ if(p.w>.5||k0>12.5)return float4(0.,0.,0.,0.); float q=a0/.17; float su=x+lerp(1.05,.02,saturate(q/.22)); float a=ss(0.,.30,su)*(1.-ss(.96,1.03,su))*saturate(pow(saturate(1.-y),1.6)+.6*exp(-pow(y/.05,2.)))*.80*exp(-max(q-.25,0.)*3.6)*(1.-ss(.8,1.,q)); return float4(lerp(float3(.72,.74,.76),float3(1.,1.,1.),1.-ss(0.,.15,y)),saturate(a)); }
  float pan=p.w>.5&&p.w<1.5?lerp(.40,-1.05,k):(k<.12?lerp(1.05,.02,k/.12):lerp(.02,-1.12,saturate((k-.22)/.78)));
  if(p.w>1.5){ // spin trail: x is the moment the tip went by
   float ag=I-(p.x+x*(p.y-.20))-.004,mt=ss(0.,.012,ag)*(1.-ss(.03,.08,ag))*ss(0.,.10,x)*(1.-ss(.90,1.,x)); if(mt<.003)return float4(0.,0.,0.,0.);
   float n1=nz4(float2(x*1.5,y*1.4+.2)).r,ed=exp(-pow((y-.04)/.08,2.))*1.3,a=p.z*mt*saturate(ed*1.1+(.38+.55*n1)*(1.-ss(.55,1.,y))); return float4(saturate(lerp(BODY,EDGE,saturate(.25+ed))),saturate(a));
  }
  float su=x+pan,m=p.w>.5?ss(0.,.16,su)*(1.-ss(.22,.42,su)):ss(.0,.30,su)*(1.-ss(.96,1.03,su)); if(m<.003)return float4(0.,0.,0.,0.);
  float s1=nz4(float2(x*1.1-clk*.9,y*.55+k0*.31)).r,s2=nz4(float2(x*2.1-clk*1.6,y*1.2+k0*.17)).a;
  if(p.w>.5&&p.w<1.5){float d=abs(y-.5)*2.,tx=nz4(float2(x*.8+k0*.2-clk*.6,y)).g; float a=1.25*m*p.z*(1.-ss(.35,.95,d))*(.65+.35*tx)*(1.-ss(.45,.68,k)); return float4(saturate(lerp(GLOW,HOT,.25*tx)),saturate(a));}
  float edge=exp(-pow(y/.085,2.)*1.4),body=ss(.15,.85,1.38-y*1.02+(s1-.5)*.24+(s2-.5)*.22-k*.60),fade=1.-ss(.70,1.,k);
  float a=p.z*m*fade*saturate(edge*.95+body*(.62+.22*s1)*(1.-ss(.82,1.,y))); return float4(saturate(lerp(BODY*(.80+.24*s1+.14*(1.-y)),EDGE,saturate(edge+ss(.70,1.,s1)*.22*(1.-y)))),saturate(a));
 }
 if(L==7){ // what is left on the steel runs off after the slash
  float a0=I-3.42,k=saturate(a0/.42); float s1=nz4(float2(x*1.6,y*.8-I*1.4)).r,s2=nz4(float2(x*3.,y*1.5-I*2.)).g; float a=ss(.35+.45*k,.75+.30*k,s1*.7+s2*.45+.25*(1.-y))*(1.-k)*ss(0.,.08,y)*(1.-ss(.22,.55,y)); return float4(saturate(lerp(GLOW,HOT,.45*s1)),saturate(a*.8)*step(0.,a0));
 }
 float2 q=float2(x-.5,y-.5)*2.; float a=(1.-ss(.55,1.,length(q)))*i.t.w; return float4(saturate(lerp(TEND,HOT,.25+.4*(1.-length(q)))),saturate(a));
}
