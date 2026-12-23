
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
  float fly=saturate((t-11.310)/max(.001,14.510-11.310));
  float release=saturate((t-14.510)/17.050);
  float sweep=smoothstep(.0,1.,release);
  float lead=lerp(-.04,1.,fly);
  float s=lead-x*(.86+.31*fly-.12*sweep)+.017*sweep;
  float d=1.-s;
  float2 cp0=float2(0.7843137,-0.4409449),cp1=float2(0.2521008,-0.1811024),cp2=float2(-0.2941176,0.1968504),cp3=float2(-0.5812325,0.2858268);
  float2 center=d*d*d*cp0+3.*d*d*s*cp1+3.*d*s*s*cp2+s*s*s*cp3;
  float2 velocity=d*d*(cp1-cp0)+2.*s*d*(cp2-cp1)+s*s*(cp3-cp2);
  float2 N=normalize(float2(-velocity.y,velocity.x)+.000001);
  N*=-1.0;
  float expand=lerp(.54,1.085,fly)*(1.-.62*sweep);
  float profile=.19+.81*smoothstep(.0,.148,x)*(1.-.81*smoothstep(.36,.98,x));
  float scale=0.07854*expand*profile;
  float bend=sweep*(.22+.25*sin(5.*x+release*3.));
  float wave=.044*sin(8.*x-6.*age)+.027*sin(11.*x-10.*age);
  center+=N*scale*(y+bend+wave);
  center+=sweep*(1.-x)*float2(-0.0420000,0.0320000);
  float offset=t<11.310?-1.:release;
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
  // Vary only the stars emitted during card flight.
  if(v.n.x>=2. && v.n.x<3. && v.n.y*60.>=53. && v.n.y*60.<83.){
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
 bool cardWindow=cardFrame>=53. && cardFrame<127.;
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
   float rim=exp(-abs(q.y+.08*cos(4.*q.x)-q.x*.4)*17.);
   float pulse=saturate(age*7.)*a;
   float flare=exp(-6.*dot(q,q))+.65*rim*saturate(1.-r);
   return float4(hue+.33,saturate(pulse*flare)*.81);
  }
  if(kind>=12.){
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
  float s=-1.-kind;
  float band=1.-smoothstep(.62,1.,abs(y));
  float border=smoothstep(-.03,.10,s)*smoothstep(.0,.061,x);
  float erase=smoothstep(.20,1.,age);
  float lace=.5+.5*sin(14.*x+3.*sin(6.*y+age*4.)-age*8.);
  float u=x+.08*lace+.036*sin(27.*x+age*10.);
  float tail=1.-smoothstep(.91-.87*erase,1.24-.87*erase,u);
  float dissolve=1.-smoothstep(.23+.14*(1.-x),.91,age+.055*lace+.05*x);
  float edge=y-.56+.092*cos(4.*x-age*4.)+.034*sin(10.*x-7.*age);
  float bevel=exp(-abs(edge)*26.)+.34*exp(-abs(edge)*4.3);
  float flow=exp(-abs(y-.36+.16*sin(x*8.-age*6.))*31.);
  float gleam=exp(-abs(x-.72+age*1.04)*11.);
  float filament=exp(-abs(edge+.20+.08*sin(7.*x-5.*age))*38.);
  float plate=saturate(i.mask.g*1.01);
  float cut=smoothstep(.11,.92,i.mask.r);
  float light=(1.-smoothstep(.20,.74,age))*(.245+.43*gleam);
  float strands=pow(saturate(.5+.5*cos(y*29.+8.*x+3.*lace-12.*age)),12.);
  float3 base=deep*(.44+.16*lace+.10*strands)+hue*(.04+.14*gleam);
  float3 color=base+(hue+.34)*(cut*.64+plate*light+bevel*(.91+.29*gleam)+.17*flow+filament*(.11+.38*gleam));
  color+=gleam*plate*.31+(.12+.23*gleam)*cut;
  float alpha=saturate(band*(.66+.49*plate+.74*bevel+.24*cut));
  return float4(color,timing.z*border*alpha*dissolve*tail*(1.-.32*smoothstep(.56,1.,x)));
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
