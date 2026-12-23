
float4 skinShade(Pixel i,float4 base){
 float layer=skinState.x;
 float3 light=float3(1.0,.49,.72),accent=float3(.72,.085,.41);
 float t=viewTime.x, reveal=skinState.y, hit=skinTimes.z, equip=skinTimes.x;
 float busy=saturate(smoothstep(.0,.14,reveal)*(1.-smoothstep(4.1,4.85,reveal))+
 smoothstep(.02,.15,hit)*(1.-smoothstep(.55,1.8,hit))+
 smoothstep(.22,.45,equip)*(1.-smoothstep(.63,1.13,equip)));
 float3 p=i.localPos;
 float rim=pow(1.-saturate(abs(dot(normalize(i.n),normalize(-i.p)))),3.);
 float3 tex=sqrt(abs(colorMap.Sample(materialSampler,i.uv).rgb));
 // Read the normal detail in view space so the reflection follows the turn.
 float3 eye=normalize(-i.p);
 float3 faceN=sample_normal(i);
 float3 reflDir=reflect(-eye,faceN);
 float facing=abs(dot(faceN,eye));
 float slope=dot(reflDir,normalize(float3(-.32,.92,.24)));
 float keyLight=saturate(.48+.52*dot(faceN,normalize(float3(-.48,.77,.42))));
 float stripLight=exp(-58.*(slope-.38)*(slope-.38));
 float softbox=exp(-6.*(slope+.34)*(slope+.34));
 float occlusion=saturate(ormMap.Sample(materialSampler,i.uv).r);
 float ink=max(max(tex.r,tex.g),tex.b);
 float shine=pow(saturate(1.-abs(frac(.055*p.z-.039*p.x+.86*t+.16*layer)-.5)*4.),3.);
 // The left-hand sword has its own slot. Its recovery lasts longer than combo four.
 if(layer>10.5){
  float frameH=hit*60.;
  float3 edgeColor=float3(1.,.52,.76);
  float3 glowColor=float3(1.,.24,.59);
  float3 darkColor=float3(.12,.021,.062);
  float3 specColor=float3(1.,.95,1.);
  float mirror=abs(p.x);
  float3 norm=normalize(lerp(normalize(i.n),faceN,.24));
  float3 reflection=reflect(-eye,norm);
  float angle=dot(reflection,normalize(float3(.36,.8,-.31)));
  float silver=smoothstep(.22,.68,ink);
  float ridge=smoothstep(.54,.91,ink);
  float inlay=1.-smoothstep(.16,.37,ink);
  float bevel=exp(-14.*(angle-.48)*(angle-.48));
  float tipEdge=exp(-abs(p.y)*5.);
  float rimH=pow(1.-saturate(abs(dot(norm,eye))),3.);
  float border=saturate(fwidth(ink)*1.86);
  float polish=exp(-abs(reflection.x+.23*reflection.z-.58)*3.);
  float bladeH=smoothstep(12.,21.,p.z);
  float grip=1.-smoothstep(9.,21.,p.z);
  float cap=1.-smoothstep(-23.,-19.,p.z);
  float bevelGlow=exp(-abs(p.y)*1.5);
  float3 metal=lerp(darkColor,edgeColor,.08+.38*silver+.18*bevel);
  metal+=specColor*(.155*ridge+.14*polish+.2*bevel+.22*rimH)*(.29+.71*silver);
  metal*=.57+.43*occlusion;
  float3 recessed=darkColor*(.65+.38*bevel)+glowColor*(.035+.09*polish);
  float3 color=lerp(metal,recessed,inlay);
  color+=bladeH*(edgeColor*(.10*bevelGlow+.095*border)+specColor*(.063*tipEdge+.145*border));
  // A narrow silver channel runs from the diamond to the tip.
  float spine=smoothstep(42.,59.,p.z)*exp(-abs(p.x)*1.80);
  float core=smoothstep(38.,59.,p.z)*exp(-abs(p.x)*.56);
  float energize=exp(-.046*(frameH-20.)*(frameH-20.));
  color+=core*edgeColor*(.21+.38*energize)+specColor*spine*(.78+.38*energize);
  float gem=1.-smoothstep(2.5,4.7,abs(p.z-38.)+mirror*1.7);
  color+=specColor*gem*.32;
  float tipLight=smoothstep(94.,150.,p.z);
  float guardLine=exp(-abs(p.x)*1.37)*smoothstep(50.,83.,p.z);
  float impact=smoothstep(10.9,12.4,frameH)*(1.-smoothstep(16.2,20.,frameH));
  color+=tipLight*(glowColor*.14+edgeColor*(.28+.32*border));
  color+=impact*tipLight*(specColor+.35)*1.06;
  color+=guardLine*specColor*.21;
  float sweepLight=exp(-abs(frameH-24.+.065*(p.z-30.))*.39);
  float lowerRim=exp(-abs(mirror-19.8+.235*(p.z-20.))*.83)*smoothstep(19.,22.,p.z)*(1.-smoothstep(28.,56.,p.z));
  float2 glintPos=float2(mirror-9.,(p.z-34.)*.37);
  float fluting=exp(-abs(length(glintPos)-6.)*.98);
  float raised=pow(saturate(.46+.54*cos(.49*mirror+.074*p.z-.8*reflection.y)),6.);
  color+=bladeH*silver*(specColor*.27*raised+edgeColor*.18*fluting);
  color+=glowColor*(lowerRim*.46+sweepLight*.15*bladeH);
  color+=specColor*.24*lowerRim;
  color+=edgeColor*bladeH*(.17*exp(-abs(p.y)*2.8)+.16*fluting*silver);
  color+=specColor*bladeH*silver*smoothstep(.74,.94,abs(i.localNrm.y))*.09;
  float3 handle=lerp(tex*.52,base.rgb,.26)+glowColor*(.041+.04*bevel);
  handle+=specColor*(.06*polish+.11*rimH);
  handle=lerp(handle,tex*.27+specColor*(.058*bevel+.08*rimH)+glowColor*.039,cap);
  color=lerp(color,handle,grip);
  // Follow the bevel during the swing. Only the leading edge flashes on impact.
  float approach=exp(-.38*(frameH-14.4)*(frameH-14.4));
  float run=exp(-.016*abs(p.z-147.+(frameH-15.)*12.));
  color+=bladeH*(edgeColor+.23)*(approach*(.069+.88*run)+.10*run*silver);
  // The return light starts at the far end and crosses the guard before the hand closes.
  float sweepPos=158.-145.*smoothstep(46.,55.6,frameH);
  float dist=p.z-sweepPos;
  float melt=smoothstep(-4.,8.,dist)*smoothstep(45.,49.,frameH);
  float edgeWave=exp(-abs(dist)*.18)*smoothstep(43.,48.,frameH);
  float flare=smoothstep(54.1,55.6,frameH);
  color=lerp(color,color*.64+glowColor*.36+specColor*.18,melt*.83);
  color+=edgeWave*(edgeColor+.20)*(.37+.6*rimH+.47*border);
  color+=flare*(glowColor+.53)*(.65+.87*silver)*(1.-.75*grip+.72*cap);
  float channel=max(smoothstep(42.,80.,p.z),bladeH*inlay);
  float strip=exp(-.48*abs(mirror-3.7-.023*p.z))*channel;
  float enamelMask=bladeH*inlay*(1.-.88*tipLight)*(1.-melt);
  color=lerp(color,darkColor*.58+glowColor*.07,.52*enamelMask*(1.-.89*border)*(1.-core));
  color+=glowColor*strip*.083+specColor*inlay*border*.13;
  float darkVariant=step(edgeColor.g,.08);
  float warmVariant=step(.9,edgeColor.r);
  float corner=smoothstep(10.,19.,mirror)*(1.-silver);
  color*=1.-bladeH*(.15*corner+.21*warmVariant*(1.-ridge)+.29*darkVariant);
  color+=specColor*(.07+.29*warmVariant)*spine;
  float gemLight=exp(-.145*abs(p.z-35.))*exp(-.105*mirror);
  color+=specColor*gemLight*silver*.17;
  float lipGlow=exp(-abs(p.y)*4.)*tipLight;
  color+=edgeColor*lipGlow*.22;
  float relief=saturate(.55+.45*cos(mirror*.31+.043*p.z));
  color+=edgeColor*relief*bladeH*silver*.105;
  color=lerp(color,glowColor*.37+color*.52,tipLight*.36*(1.-impact)*(1.-melt));
  return float4(color,base.a);
 }
 if(layer<1.5||layer>4.5){
  // Card glow follows the showcase colorway independently of the blade trail.
  light=float3(1.0,0.43,0.69);
  accent=float3(0.72,0.105,0.46);
  float2 q=abs(p.xz)/float2(4.411,7.31);
  float outer=max(q.x,q.y);
  float trace=exp(-abs(outer-.92)*72.)+.44*exp(-abs(outer-.81)*96.);
  float diamond=exp(-abs(dot(q,float2(1.,1.35))-.53)*36.);
  float3 lit=lerp(accent,light,shine)*(.11+trace*.83+rim*.18+diamond*.37)+shine*.05;
  lit+=(light+.33)*smoothstep(.29,.87,ink)*(.49+shine*.32);
  float age=reveal*60.;
  float flash=smoothstep(98.,102.,age)*(1.-smoothstep(101.8,109.,age));
  float sx=.5+.714*i.p.x/max(.0001,-i.p.z);
  float mark=sx<.22?24.:(sx<.40?30.:(sx<.60?36.:(sx<.79?44.:54.)));
  if(layer>9.5)flash+=1.42*(1.-smoothstep(1.,2.4,abs(age-mark)));
  float clock=t*3.7+sx*9.1;
  float pulse=.5+.5*sin(clock);
  float wave=.52*p.z+.19*p.x-clock;
  float glint=pow(saturate(.5+.5*cos(wave)),14.);
  float2 uv=p.xz/float2(4.411,7.31);
  float borderSweep=pow(saturate(.5+.5*cos(atan2(uv.y,uv.x+1.e-6)*2.-clock*1.8)),6.);
  float3 paper=tex*.38+min(base.rgb,.32)*.08;
  float glyph=smoothstep(.31,.81,ink);
  paper+=lerp(accent,light,pulse)*(.04+.08*glint+.18*glyph*pulse);
  paper+=(light+.32)*(trace*(.24+borderSweep*.84)+glyph*glint*.22);
  // A thin diamond outline and luminous border run around the floating cards.
  float filigree=pow(pow(q.x,.72)+pow(1.13*q.y,.72),1./.72);
  float lineDiamond=exp(-abs(filigree-.565)*70.);
  float inner=1.-smoothstep(.53,.66,filigree);
  float lineOuter=exp(-abs(outer-.933)*73.);
  lit*=.79-.37*inner;
  paper+=(light+.39)*(lineDiamond*(.79+.19*pulse)+lineOuter*(.37+.69*borderSweep));
  float scan=exp(-abs(uv.x-.36*uv.y+1.-frac(clock*.137)*2.1)*7.);
  paper+=glint*.19*light+scan*(light+.23)*(.04+.34*glyph);
  paper+=light*flash*(.34+.33*borderSweep)*(1.-inner);
  // The face carries its own energy sweep even when the card is held still.
  float f=t*1.38+.076*layer;
  float sweepPhase=frac(f)*3.18-1.59;
  float sweepAxis=uv.y+.43*uv.x;
  float dist=abs(sweepAxis-sweepPhase);
  float sweep=exp(-dist*7.)+.45*exp(-abs(dist-.18)*26.);
  float radial=abs(filigree-frac(f+.46)*1.46);
  float spark=exp(-radial*28.)*(1.-smoothstep(.51,.92,filigree));
  float twist=sin(6.283*f+uv.y*3.6+.7*sin(uv.x*4.+t*3.));
  float charge=smoothstep(-.93,.98,twist);
  float sigil=(1.-smoothstep(.39,.58,filigree))*(.72+.28*charge);
  float core=exp(-abs(filigree-.48)*23.);
  float3 energy=lerp(accent,light,charge);
  paper+=energy*(.055*charge+.095*sweep+.21*inner*charge);
  paper+=(light+.3)*(sigil*(.27+.39*sweep)+core*(.15+.26*charge)+spark*.33);
  paper+=(light+.42)*sweep*(.22*glyph+.23*borderSweep+.25*trace);
  // Light traces the printed corners when the energy reaches a short edge.
  paper+=light*.48*pow(saturate(.5+.5*cos(uv.y*5.67-f*6.283)),8.)*glyph;
  if(layer>9.5 && age>101. && age<115.){
   float dissolve=smoothstep(102.8,110.2,age);
   float noise=.5+.22*sin(11.*uv.x+age*.45)+.24*sin(8.*uv.y-4.*uv.x);
   float field=min(.99,.46+.09*uv.x+.14*uv.y+.13*noise+.36*trace+.28*glyph);
   clip(field-dissolve);
   paper+=(light+.14)*exp(-abs(field-dissolve)*16.)+light*dissolve*.17;
   flash*=1.-.85*dissolve;
  }
  float3 glow=light*(.30*trace+.07*diamond)+.27*trace;
  float3 color=(paper+lit*(.77+.17*busy)+glow)*float3(1.0,0.9,0.94);
  color+=flash*(light+.18)*.87*(1.-.51*inner);
  // Recess the printed field behind the frame and catch light on the foil.
  float raised=exp(-abs(outer-.952)*79.);
  float inset=exp(-abs(outer-.879)*43.);
  float boss=exp(-abs(filigree-.507)*47.);
  float recess=saturate(inset+.68*boss+.29*inner);
  float roll=saturate(.52+.35*reflDir.x+.39*reflDir.y);
  float foilLight=exp(-7.*abs(uv.x+.46*uv.y+1.5-3.*roll));
  float3 relief=color*(.72+.20*keyLight+.08*facing-.40*recess);
  relief+=(light+.28)*(raised*(.13+.42*roll)+foilLight*(.055+.19*glyph)+.12*boss*roll);
  color=lerp(relief,color,saturate(flash));
  return float4(color,base.a);
 }
 float u=saturate((p.z+2.)/(layer<2.5?45.:(layer<3.5?81.:157.)));
 float w=.5+.5*cos(10.*u-3.5*t+.25*p.x);
 float sweep=exp(-120.*pow(abs(u-frac(t*.48+.025*p.x)),2.));
 float band=smoothstep(.08,.48,u)+1.-smoothstep(-15.,-6.,p.z);
 float silver=smoothstep(.42,.86,ink);
 float3 sheen=lerp(accent,light,w)*(.13+.06*busy+.14*w+.16*sweep)+
  (light+.21)*(.24*rim+.37*silver+.08*shine);
 float edge=exp(-4.7*abs(p.y))*smoothstep(.26,.57,u);
 float core=exp(-1.7*abs(p.y))*(.35+.65*w)*smoothstep(.24,.83,u);
 float focus=layer<2.5?smoothstep(4.65,6.7,p.x)+smoothstep(.77,.95,u):.85;
 float3 lit=base.rgb*.78+sheen*saturate(.14+band);
 lit+=saturate(focus)*((.51+light)*.67*edge+accent*.38*core);
 float collapse=0.;
 if(layer<2.5)collapse=smoothstep(.50,.59,hit)*(1.-smoothstep(.62,.71,hit));
 else if(layer<3.5)collapse=smoothstep(.48,.63,hit)*(1.-smoothstep(.65,.75,hit));
 else collapse=smoothstep(.44,.65,hit)*(1.-smoothstep(.67,.73,hit))+smoothstep(.83,.93,hit)*(1.-smoothstep(.94,1.0,hit));
 if(layer>3.5){
   float peak=1.-smoothstep(.021,.054,abs(hit-.226));
   lit+=peak*(.29+silver*.54+rim*.32)*(light+.17);
  }
 lit+=collapse*(.36+silver*.71+rim*.54)*(light+.21);
 float form=0.;
 if(layer<2.5){
  form=smoothstep(1.635,1.696,reveal)*(1.-smoothstep(1.78,1.97,reveal));
 }
 lit+=form*(light+.16)*(.31+.46*silver+.23*rim);
 float sharpen=smoothstep(2.,2.26,reveal)*(1.-smoothstep(3.42,3.68,reveal));
 lit+=(light+.48)*exp(-3.*abs(p.y))*(.42+.46*sharpen)*smoothstep(.07,.27,u);
 lit+=accent*(.10+.14*sharpen)*smoothstep(.11,.85,u);
 if(layer<2.5){
  // The broad face stays dark behind two travelling edge highlights.
  float z=p.z;
  float xEdge=7.98-.0061*(z-21.)*(z-21.)-.0104*pow(max(0.,z-23.),2.);
  float reach=saturate((z-6.)/36.);
  float crest=(xEdge-p.x)/max(1.1,6.9-5.6*pow(reach,3.));
  float phase=6.283185*(.61*t-1.16*reach);
  float tide=.5+.5*cos(phase+.6*cos(.35*z-2.*t));
  float surge=pow(saturate(tide),4.);
  float groove=exp(-abs(crest-.20-.047*sin(phase))*6.1);
  float ridge=exp(-abs(crest-.065-.035*sin(phase+1.))*29.);
  float wisp=exp(-abs(crest-.48-.11*sin(phase+2.))*42.);
  float foil=smoothstep(5.,14.,z)*(1.-smoothstep(39.,43.,z));
  float3 dark=lerp(accent*accent*.48,light*light,.09+.11*tide);
  lit=lerp(lit,dark*.64,foil*saturate(groove*1.88));
  lit+=(light+.27)*foil*(ridge*(.65+.77*surge)+.56*wisp*surge);
  lit+=accent*foil*(.05+.18*surge)*smoothstep(.1,.77,crest);
  lit+=light*pow(saturate(.5+.5*cos(.72*z+t*4.5)),6.)*
       (1.-smoothstep(-14.,-8.,z))*(.15+.48*silver);
 }
 // Keep the rose midtones visible under the cool map reflections.
 float rose=saturate(max(lit.g,lit.b)-lit.r+.1);
 lit=lit*float3(1.05,.80,.91)+float3(.33,.03,.055)*rose;
 // Retain the enamel recesses beneath the moving light on the polished bevels.
 float metal=smoothstep(.24,.67,ink);
 float cavity=(1.-smoothstep(.13,.41,ink))*.72+.28*(1.-occlusion);
 float glancing=pow(1.-saturate(facing),3.);
 float edgeLight=saturate(1.-abs(p.y)*2.2)*smoothstep(.13,.41,u);
 float3 reflected=lerp(light,float3(1.,1.,1.),.58);
 float3 shaded=lit*(.68+.26*keyLight+.12*metal+.07*softbox);
 shaded*=1.-.58*saturate(cavity)*(1.-.63*edgeLight);
 shaded+=reflected*(.16*stripLight+.07*softbox+.12*glancing)*(.14+.86*metal);
 shaded+=light*edgeLight*(.113+.16*stripLight);
 if(layer<2.5){
  float reach=saturate((p.z-6.)/36.);
  float outerX=7.98-.0061*(p.z-21.)*(p.z-21.)-.0104*pow(max(0.,p.z-23.),2.);
  float bevel=(outerX-p.x)/max(1.1,6.9-5.6*pow(reach,3.));
  float bladeMask=smoothstep(4.,14.,p.z)*(1.-smoothstep(37.,43.,p.z));
  float trough=smoothstep(.04,.12,bevel)*(1.-smoothstep(.25,.39,bevel));
  shaded*=1.-.73*trough*bladeMask;
  float crestLight=exp(-350.*(bevel-.033)*(bevel-.033));
  float flatLight=smoothstep(.32,.50,bevel)*(1.-smoothstep(.74,.97,bevel));
  shaded+=bladeMask*(reflected*(.41+.26*stripLight)*crestLight+light*(.085+.081*softbox)*flatLight);
  float heel=1.-smoothstep(-14.,-8.,p.z);
  float sweepBack=smoothstep(.18,.46,abs(p.y));
  shaded*=1.-heel*(.23+.22*sweepBack);
  shaded+=heel*light*(.16*glancing+.14*stripLight);
  shaded+=reflected*bladeMask*exp(-abs(bevel-.35)*34.)*(.40+.31*softbox);
  float grip=1.-smoothstep(1.8,8.3,abs(p.z+1.8));
  shaded*=1.-.26*grip;
  shaded+=light*.09*metal*(1.-smoothstep(-12.,-4.,p.z));
 }
 // Warm reflected light on the red and rose bevels.
 if(layer<2.5){
  float ramp=saturate((p.z-6.)/36.);
  float ridgeX=7.98-.0061*(p.z-21.)*(p.z-21.)-.0104*pow(max(0.,p.z-23.),2.);
  float distanceToRidge=(ridgeX-p.x)/max(1.1,6.9-5.6*pow(ramp,3.));
  float bevelLight=exp(-170.*(distanceToRidge-.043)*(distanceToRidge-.043));
  float lowerLip=exp(-abs(distanceToRidge-.35)*31.);
  float plane=smoothstep(.32,.58,distanceToRidge)*(1.-smoothstep(.85,1.,distanceToRidge));
  float span=smoothstep(3.,14.,p.z)*(1.-smoothstep(38.,43.,p.z));
  float3 warmth=lerp(float3(1.,.79,.63),float3(1.,.78,.88),smoothstep(.05,.42,light.g));
  shaded+=warmth*span*(bevelLight*.68+lowerLip*.35+edgeLight*.26+plane*(.12+.09*softbox));
  shaded+=warmth*.12*stripLight*metal;
 }
 lit=lerp(shaded,lit,saturate(collapse+form));
 return float4(lit,base.a);
}
