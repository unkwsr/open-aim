
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;float2 mask:TEXCOORD2;};

OutV vs_main(InV v){
 OutV o;
 float age=(timing.x-v.n.y)/max(.001,v.n.z);
 float3 p=v.pos;
 o.mask=0.;
 if(v.n.x<.5){
  // The mask rides a curved surface. Advance the leading edge, then fold the pattern into the tip.
  float x=v.uv.x,y=v.uv.y;
  float t=timing.x*60.;
  // The moving edge of the fan stays on the sword point as the swing opens out.
  float impactTick=tint.g<.05?15.:(tint.r>.74?15.94:12.7);
  float rise=smoothstep(11.75,13.67,t);
  float2 head=lerp(float2(.25,-.19),float2(.014,-.008),rise);
  head+=float2(-.025,.013)*smoothstep(14.,17.,t)+float2(.028,-.02)*smoothstep(17.,23.,t);
  float lineU=x*.86;
  float spread=.11+.89*smoothstep(.0,.45,x);
  float fan=exp(-3.*abs(t-impactTick));
  spread=lerp(spread,.026+1.54*x,fan);
  head+=step(14.6,impactTick)*fan*float2(.056,-.038);
  float height=spread*(.103+.017*smoothstep(13.,17.,t)+.274*fan)*(1.-.6*smoothstep(17.,32.,t));
  float tilt=-.144-.035*fan;
  float2 center=head+float2(lineU,tilt*lineU+.011*sin(3.14159*x));
  center.y+=height*(y-.75);
  float s=1.-x;
  float offset=t<11.45?-1.:saturate((t-11.45)/25.);
  o.pos=mul(projection,mul(modelView,float4(center*28.,-28.,1.)));
  o.uv=float2(x,y);o.mask=v.pos.xy*v.pos.z;
  o.data=float2(-1.-s,offset);return o;
 }
 if(v.n.x>=15.){
  // Card coordinates are expressed in the hilt skeleton's Y/Z plane.
  float sec=timing.x-v.n.y;
  float offset=v.n.x<15.5?v.pos.y:v.pos.x;
  float phase=sec*1.12+offset;
  float2 coord=v.uv;
  float2 corners=0.;
  float pulse=1.;
  if(v.n.x>=15.5){
   float sampleTime=frac(phase+v.pos.y);
   float life=frac(sec*1.52+v.pos.y*2.17+offset);
   float loc=v.n.x<16.5?sampleTime:(v.n.x<17.5?v.pos.y:frac(v.pos.y+.07*sin(offset+life)));
   float edge=loc*4.;
   float s=frac(edge)*2.-1.;
   coord=(edge<1.?float2(s,1.):edge<2.?float2(1.,-s):edge<3.?float2(-s,-1.):float2(-1.,s));
   float size=1.35*v.pos.z;
   float theta=phase*1.9;
   if(v.n.x<16.5){
    pulse=.58+.42*cos(phase*12.566+v.pos.y*6.283);
    size*=.66+.42*pulse;
   }else if(v.n.x<17.5){
    pulse=pow(saturate(.5+.5*cos((phase+v.pos.y)*6.283)),10.);
    size=1.88;
   }else{
    pulse=sin(life*3.14159);
    size=.44*(1.-.62*life);
    coord*=1.+life*float2(.46,.26);
    coord.x+=life*.13*sin(phase*5.+v.pos.y*19.);
   }
   corners=size*float2(cos(theta)*v.uv.x-sin(theta)*v.uv.y,sin(theta)*v.uv.x+cos(theta)*v.uv.y);
  }
  float unit=length(mul(modelView,float4(1.,0.,0.,0.)).xyz);
  float4 plane=mul(modelView,float4(0.,7.31*coord.y,4.411*coord.x,1.));
  plane.z+=unit*.245;
  plane.xy+=corners*unit;
  o.pos=mul(projection,plane);
  o.data=float2(v.n.x,age);
  o.mask=float2(v.n.x<15.5?v.pos.x:pulse,phase);
  o.uv=v.uv;
  return o;
 }
 if(v.n.x>.5 && v.n.x<1.5) o.mask.x=v.n.z;
 if(v.n.x>2.1 && v.n.x<2.5){
  int indexH=int(round((v.n.x-2.2)/.03));
  float2 speeds[8]={float2(13.6,.02),float2(7.98,6.14),float2(30.1,5.58),float2(25.6,1.3),float2(5.5,-.55),float2(22.2,-.72),float2(4.,6.),float2(13.,1.6)};
  float2 pt=v.pos.xy+speeds[clamp(indexH,0,7)]*((timing.x-v.n.y)*60.);
  float twinkle=sin(3.14159*saturate(age));
  pt+=v.uv*v.pos.z*(.71+.41*twinkle);
  p.xy=(pt-float2(432.,243.))*float2(28./617.,-28./617.);
  p.z=-28.;
  o.pos=mul(projection,mul(modelView,float4(p,1.)));
  o.uv=v.uv;o.data=float2(v.n.x,age);
  return o;
 }
 if(v.n.x>=14.){
  float dissolve=saturate(age);
  p.z=-28.;
  p.y+=.48*dissolve*dissolve;
  p.x+=.16*sin(7.*v.uv.y+age*7.)*dissolve*dissolve;
  o.mask.x=v.pos.z;
 } else if(v.n.x>=2.){
  float seed=frac(sin(dot(v.pos.xy,float2(14.539,19.663)))*493.3);
  float size=(v.n.x>=3.?5.2:.22+.33*seed)*(1.-.4*saturate(age));
  if(v.n.x>=4.)size=4.;
  if(v.n.x>=5.)size=6.2;
  if(v.n.x>=6.)size=9.;
  if(v.n.x>=7.)size=4.6;
  if(v.n.x>=8.)size=2.7;
  float clock=saturate(age);
  float2 corners=v.uv;
  if(v.n.x>=10.){
   if(v.n.x<11.){
    size=4.1+2.3*clock;
    corners.x*=.74;
    p.y+=1.32*clock;
   } else if(v.n.x<12.){
    size=4.8+clock*2.9;
   } else if(v.n.x<13.){
    size=.51+.55*sin(3.141593*clock);
    float theta=-.78+clock*.60;
    corners=float2(cos(theta)*v.uv.x-sin(theta)*v.uv.y,sin(theta)*v.uv.x+cos(theta)*v.uv.y);
   } else {
    size=5.4;
   }
  } else if(v.n.x>=9.){
   float theta=frac(v.n.x)*6.283185;
   p.xy+=float2(cos(theta),sin(theta))*(1.-pow(1.-clock,2.))*(.43+1.64*seed);
   p.y+=.92*clock-.63*clock*clock;
   float a=theta+clock*(.62+seed)*4.;
   corners=float2(cos(a)*v.uv.x-sin(a)*v.uv.y,sin(a)*v.uv.x+cos(a)*v.uv.y);
   size=(.13+.24*seed)*(1.-.68*clock);
  }
  if(v.n.x<2.9 && timing.x<.55)size*=1.32;
  // Vary only the stars emitted during card flight.
  if(v.n.x>=2. && v.n.x<3. && v.n.y*60.>=61. && v.n.y*60.<87.){
   float twinkle=sin(3.14159*saturate(clock*(1.12+.31*seed)));
   size*=1.15+1.24*twinkle;
   o.mask=float2(twinkle,1.);
  }
  p.xy+=corners*size;
  if(v.n.x<3.){
   p.xy+=float2((seed-.5)*2.4,.64+.98*seed)*clock;
   p.x+=.18*sin(6.*clock+seed*6.)*clock;
  }
 }
 o.pos=mul(projection,mul(modelView,float4(p,1.)));
 o.data=float2(v.n.x,age);
 o.uv=v.uv;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float age=i.data.y, kind=i.data.x+.001; // Keep integer sprite types stable under perspective interpolation.
 if(age<0.||age>=1.)discard;
 float2 q=i.uv;
 float3 hue=tint.rgb;
 // The native tint identifies the colorway. Use independent hues for the card effects.
 float cardFrame=60.*timing.x;
 bool cardWindow=cardFrame>=61. && cardFrame<124.;
 if((kind>8.9 && kind<11.) || kind>13.9 || (kind>.5 && kind<1.9) || (cardWindow && kind>=1.9 && kind<3.)){
   if(hue.g>.80)hue=float3(1.,.47,.72);
   else if(hue.g<.05)hue=float3(1.,.28,.21);
   else if(hue.g<.35)hue=float3(.69,.055,.92);
 }
 float3 deep=hue*hue*float3(.78,.57,1.);
 float a=1.-age;
 if(kind>=14.9){
  float phase=i.mask.y;
  float on=smoothstep(.0,.044,age)*(1.-smoothstep(.90,1.,age));
  if(kind>=15.9){
   float d=length(q);
   float spikes=exp(-31.*min(abs(q.x),abs(q.y)))*pow(saturate(1.-d),1.7);
   float star=exp(-5.7*d)+spikes;
   float a=saturate(i.mask.x*star*1.64);
   return float4(hue+.55,on*a);
  }
  float2 m=abs(q);
  float outside=length(max((m-1.)*float2(1.,1.65),0.));
  float dist=abs(max(m.x,m.y)-.986);
  // Perimeter in the same direction as the moving glints.
  float per=(m.x>=m.y?(q.x>0.?3.-q.y:7.+q.y):(q.y>0.?1.+q.x:5.-q.x))*.125;
  float trail=frac((phase-per)*2.);
  float wave=exp(-trail*6.)*smoothstep(.0,.052,trail);
  float border=saturate(1.65*i.mask.x);
  float ink=border*(.34+.51*sin(phase*4.+q.y*3.5+q.x*1.3)*.5+.52*wave);
  float rim=exp(-dist*42.)*(.27+.61*wave);
  float edgeGlow=exp(-dist*9.)*(.15+.39*wave);
  float sheen=pow(saturate(.5+.5*cos(6.283*phase-3.2*q.y-1.4*q.x)),7.);
  float halo=exp(-outside*10.)*smoothstep(.91,1.,max(m.x,m.y));
  float brightness=saturate(ink+rim+edgeGlow+.22*halo);
  float3 color=lerp(deep*1.09,hue+.35,saturate(.18+wave*1.3+border*.4+sheen*.39));
  return float4(color,brightness*on*.91*(1.-smoothstep(.12,.26,outside)));
 }
 if(kind>=1.9){
  float r=length(q);
  if(kind>=14.){
   float fade=smoothstep(.0,.31,age)*(1.-smoothstep(.38,.98,age));
   float burn=.5+.5*cos(q.y*6.-age*11.+q.x);
   float shine=saturate(2.32*i.mask.x);
   float outline=exp(-abs(max(abs(q.x),abs(q.y))-.953)*69.);
   float ink=saturate(shine+.46*outline);
   return float4(hue+.49,fade*ink*(.65+.34*burn));
  }
  if(kind>=13.){
   if(timing.x<.48)return float4(0,0,0,0);
   float rim=exp(-abs(q.y+.08*cos(4.*q.x)-q.x*.4)*17.);
   float pulse=saturate(age*7.)*a;
   float flare=exp(-6.*dot(q,q))+.65*rim*saturate(1.-r);
   return float4(hue+.33,saturate(pulse*flare)*.81);
  }
  if(kind>=12.){
   if(timing.x<.45)return float4(0,0,0,0);
   float streak=exp(-42.*min(abs(q.x),abs(q.y)))*saturate(1.-r);
   return float4(hue+.52,(exp(-7.*r)+.81*streak)*sin(age*3.14159));
  }
  if(kind>=11.){
   float2 v=float2(q.x+.28*q.y,q.y);
   float ray=exp(-abs(v.x)*14.)*exp(-abs(v.y)*2.6);
   float flare=exp(-dot(q,q)*7.5);
   float flash=(ray+.63*flare)*smoothstep(.0,.24,age)*smoothstep(.0,.74,a);
   return float4(lerp(deep,hue+.36,flare+.17),saturate(flash*.76));
  }
  if(kind>=10.){
   float y=q.y;
   float x=q.x+.08*y+.09*(age-.4);
   float lines=exp(-abs(x)*30.)+.72*exp(-abs(x+.31)*37.)+.48*exp(-abs(x-.28)*31.);
   float rays=lines*smoothstep(-.51,.04,y)*(1.-smoothstep(.32,.97,y));
   float f=smoothstep(.0,.24,age)*smoothstep(.0,.69,a);
   return float4(hue+.29,f*(.62*rays+.14*exp(-2.7*r*r)));
  }
  if(kind>=9.){
   float shard=1.-smoothstep(.36,.71,abs(q.x)*1.75+abs(q.y)*.74);
   return float4(hue+.56,shard*saturate(age*10.)*a);
  }
  if(kind>=7.9){
   float fade=saturate(age*4.)*smoothstep(.0,.38,a);
   float edge=abs(q.y+.34*q.x)+abs(q.x)*.28;
   float3 c=lerp(hue,hue+.52,exp(-5.9*edge));
   return float4(c,fade*.4*exp(-2.1*edge));
  }
  if(kind>=6.9){
   float fade=smoothstep(.0,.11,age)*(1.-smoothstep(.9,.99,age));
   float halo=exp(-2.2*r*r)*smoothstep(.21,.49,r)*(1.-smoothstep(.78,1.,r));
   return float4(hue+.19,.52*halo*fade*timing.z*(.8+.20*sin(age*12.+q.y*4.)));
  }
  if(kind>=5.9){
   float2 d=float2(dot(q,float2(.716,-.698)),dot(q,float2(.698,.716)));
   float ray=exp(-abs(d.y)*104.)*saturate(1.-abs(d.x));
   float a1=exp(-abs(q.x)*80.)*saturate(.8-abs(q.y));
   float a2=exp(-abs(q.y)*84.)*saturate(.75-abs(q.x));
   float blast=2.55*exp(-21.*r*r)+2.57*ray+2.5*(a1+a2);
   return float4(hue+.47,saturate(blast)*saturate(12.*age)*smoothstep(.0,.56,a)*timing.z);
  }
  if(kind>=3.9){
   float p=saturate(8.*age)*smoothstep(.0,.52,a);
   float fill=exp(-10.*dot(q,q));
   float3 energy=lerp(deep*1.1,hue+.63,saturate(1.68*fill));
   return float4(energy,saturate(1.14*fill+.38*exp(-3.2*r))*p*timing.z);
  }
  if(kind>2.1 && kind<2.5){
   float spark=exp(-6.*r)+exp(-24.*min(abs(q.x),abs(q.y)))*pow(saturate(1.-r),2.);
   float energy=smoothstep(.0,.22,age)*(1.-smoothstep(.66,1.,age));
   if(hue.g<.35 && hue.g>.05)energy*=.33;
   float3 starTint=hue.g<.35 && hue.g>.06?float3(1.,.27,1.):lerp(hue,1.,.84);
   return float4(starTint,saturate(2.1*spark+.4*exp(-3.*r))*energy);
  }
  if(kind<2.9 && i.mask.y>.5){
   float arms=exp(-32.*min(abs(q.x),abs(q.y)))*pow(saturate(1.-r),1.45);
   float glow=exp(-6.*r);
   float light=saturate(age*12.)*(1.-smoothstep(.41,1.,age))*(.32+.68*i.mask.x);
   return float4(lerp(hue,hue+.65,saturate(arms*2.+glow*3.)),timing.z*light*saturate(2.1*glow+1.28*arms));
  }
  float rays=exp(-42.*min(abs(q.x),abs(q.y)))*saturate(1.-r);
  float flare=exp(-9.*r)+rays;
  float pulse=saturate(age*14.)*a*(.73+.27*cos(age*18.+q.y*.4));
  float halo=kind>=2.9?exp(-4.9*r):.17*exp(-4.*r);
  return float4(hue+.5,saturate(2.*flare+halo)*pulse*tint.a*timing.z);
 }
 float y=q.y;
 if(kind<.5){
  float x=q.x;
  float t=timing.x*60.;
  float warm=step(hue.g,.05);
  bool pink=hue.r>.94 && hue.g>.22;
  bool purple=hue.g>=.05 && hue.g<.35;
  if(pink)hue=float3(1.,.49,.77);
  if(purple)hue=float3(.68,.015,1.);
  if(warm>.5)hue=float3(1.,.13,.065);
  
  float shift=warm*2.3+(pink||purple?3.24:0.);
  float phaseT=t-shift*(1.-smoothstep(18.,32.,t));
  float fan=smoothstep(11.26,12.44,phaseT);
  float strength=fan*(1.-smoothstep(21.,33.+warm*4.5+(pink?2.:0.),t));
  float cut=exp(-abs(phaseT-12.7)*2.8);
  float lineFade=1.-smoothstep(17.,26.+warm*3.,phaseT);
  float sweep=1.-smoothstep(14.,17.,phaseT);
  float border=smoothstep(0.,.019,x)*(1.-smoothstep(.84,1.,x));
  float side=1.-smoothstep(.65,1.,abs(y));
  float ridge=abs(y-.75);
  float rim=exp(-ridge*(24.-19.*sweep));
  float aura=exp(-ridge*5.);
  float sheet=exp(-abs(y-.31+.13*sin(x*5.+t*.23))*1.77);
  float flow=exp(-abs(y-.18+.49*sin(x*3.-.22*t))*24.);
  float mask=saturate(i.mask.g*1.21+i.mask.r*.8);
  float veil=exp(-abs(y-.48+.88*sin(3.8*x-.31*(t-14.)))*3.1);
  float cusp=exp(-abs(y-.55+1.55*x+.27*sin(3.9*x-.2*phaseT))*20.);
  float trace=(.21*veil+.37*cusp)*exp(-.14*(phaseT-16.)*(phaseT-16.));
  float3 paper=lerp(hue*hue*.60,hue,.17+.30*sheet);
  if(!purple && !pink && warm<.1)paper=lerp(float3(.125,.10,.59),float3(.47,.55,1.),.19+.51*sheet);
  float3 sun=lerp(hue,float3(1.,1.,1.),purple?.35:.91);
  // Separate the leading flash into two tapers and a softer connecting sheet.
  float nearPoint=1.-smoothstep(.0,.39,x);
  float middle=abs(y-.38+.19*x);
  float leading=exp(-ridge*(8.+12.*x));
  float lower=exp(-abs(y+.25-.084*sin(7.*x))*(4.+7.*x));
  float strand=exp(-middle*28.);
  float beam=saturate(1.23*leading+lower+.86*strand+nearPoint*.9);
  float opening=smoothstep(.16,.83,cut);
  float cool=1.-step(.3,shift);
  float flash=saturate(1.11*rim*lineFade+.53*sweep*mask+.24*flow*sweep+trace+.38*cut*(.14+nearPoint));
  float3 color=lerp(paper,sun,flash)+hue*(.20*aura+.11*cut+.14*sheet);
  float alpha=.15*side+.12*sheet+.11*mask+.23*aura+flash+.35*cut+.07*flow+.16*sweep+trace;
  float3 hotEdge=lerp(hue,1.,smoothstep(.33,1.,beam)*(.95-.16*x));
  float3 first=lerp(hue*.76,hotEdge,.40+.60*beam)+hue*(.11+.08*nearPoint);
  color=lerp(color,first,opening);
  alpha=lerp(alpha,.48+.57*beam+.12*cool,opening);
  float afterglow=exp(-abs(phaseT-15.65)*.61);
  color+=hue*afterglow*(.12+.24*mask);
  alpha+=afterglow*(.17*side+.19*mask);
  return float4(color,saturate(alpha)*strength*border*(1.-smoothstep(.86,1.,abs(y)))*timing.z);
 }
 // Two edge lines follow the card. Fade subpixel coverage at the narrow ends.
 float x=q.x;
 float phase=6.28*x-3.4*age;
 float bend=.045*sin(phase)+.021*sin(2.*phase+.8);
 float span=.71*(1.-.48*smoothstep(.18,1.,age))*(.82+.18*sin(3.14159*x));
 float center=y+bend;
 float outer=center+span;
 float inner=center-span*(.91+.04*cos(phase));
 float pixel=clamp(fwidth(y),.015,1.);
 float w1=max(.047,.65*pixel);
 float w2=max(.031,.55*pixel);
 float lineA=exp2(-1.6*outer*outer/(w1*w1))*min(1.,.105/w1);
 float lineB=exp2(-1.6*inner*inner/(w2*w2))*min(1.,.071/w2);
 float glow=.43*exp(-5.6*abs(outer))+exp(-4.8*abs(inner));
 float wash=exp(-2.2*center*center/(span+.09));
 float pulse=exp(-52.*(age-.22)*(age-.22));
 float shine=(.21+.12*pulse)*lineA+(.63+.23*pulse)*lineB;
 float ends=smoothstep(.0,.053,x)*(1.-smoothstep(.91,1.,x));
 float corner=1.-smoothstep(.152,.159,i.mask.x);
 float life=smoothstep(.0,.044,age)*(1.-smoothstep(.14,.96,age))*(1.-.66*corner);
 float3 color=lerp(lerp(deep,hue,.65)+hue*(.25*glow+.14*pulse),hue+.34,saturate(shine+.14*glow));
 // Card trail intensity differs by colorway in the supplied footage.
 bool redTrail=hue.r>.94 && hue.g<.35;
 bool darkTrail=hue.g<.12;
 float hot=redTrail?1.:hue.r>.94?.54:darkTrail?.15:.31;
 float core=exp(-8.*inner*inner)*(.3+.7*pulse);
 color+=hot*(hue+.38)*core;
 if(darkTrail)color*=float3(.60,.31,.80);
 float alpha=(.44+.26*hot)*wash+.27*glow+shine+.25*hot*core;
 return float4(color,timing.z*tint.a*ends*life*saturate(alpha)*(1.-smoothstep(.83,1.,abs(y))));
}
