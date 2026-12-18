#define CYRAX_COLOR 1
// Cyrax. Display-space tints calibrated to the supplied in-hand footage.
#if CYRAX_COLOR == 1
static const float3 shellHi=float3(.486,.038,.066),shellLo=float3(.059,.026,.058);
static const float3 ember=float3(1.,.046,.116),glass=float3(.28,.023,.061),trim=float3(.8,.54,.63);
#elif CYRAX_COLOR == 2
static const float3 shellHi=float3(.553,.365,.225),shellLo=float3(.28,.167,.155);
static const float3 ember=float3(1.,.684,.315),glass=float3(.255,.133,.124),trim=float3(1.,.773,.505);
#elif CYRAX_COLOR == 3
static const float3 shellHi=float3(.388,.376,.834),shellLo=float3(.343,.128,.54);
static const float3 ember=float3(.902,.275,1.),glass=float3(.331,.082,.671),trim=float3(.589,.66,1.);
#else
static const float3 shellHi=float3(.868,.859,.945),shellLo=float3(.682,.674,.78);
static const float3 ember=float3(.945,.97,1.),glass=float3(.151,.152,.2),trim=float3(.91,.92,1.);
#endif
float cyPeak(float t,float center,float halfspan){
 return 1.-smoothstep(0.,halfspan,abs(t-center));
}
float4 skinShade(Pixel i,float4 base){
 float layer=skinState.x;
 float3 p=i.localPos;
 float3 V=normalize(-i.p);
 float3 N=normalize(i.n);
 float3 R=reflect(-V,N);
 float energy=.962+.038*sin(viewTime.x*3.6)+.34*skinAction.w;
 float equip=cyPeak(skinTimes.x,.532,.21);
 float inspectTime=skinState.y;
 float reload=cyPeak(skinTimes.y,2.11,.32);
 float wake=cyPeak(inspectTime,.48,.26)+cyPeak(inspectTime,3.22,.32);
 float swell=equip+reload+wake;
 energy+=.38*swell;
 // Thin inlays and the moving rear socket caps.
 if(layer==1.)return float4(ember*energy*(.9+.08*sin(p.x*.43-viewTime.x*3.)),1.);
 if(layer==5.){
  float open=smoothstep(.32,.55,skinTimes.x)+1.-step(0.,skinTimes.x);
  float raised=1.-smoothstep(.34,.62,skinTimes.y)+smoothstep(1.78,2.13,skinTimes.y);
  return float4(lerp(lerp(shellLo,shellHi,.51)*(.66+.22*saturate(N.y)),ember,open*raised*.88)*energy,1.);
 }
 if(layer==2.||layer>=6.){
  float tip=saturate(i.t.w);
  float rim=pow(1.-saturate(abs(dot(V,N))),2.);
  if(layer>=6.){
   float reveal=smoothstep(.08,.4,inspectTime)*(1.-smoothstep(1.56,1.9,inspectTime));
   energy*=.86+.17*reveal;
  }
  float facet=saturate(.46+.5*dot(N,float3(-.72,.6,.32)));
  float shine=cyPeak(R.y+R.x*.39,.41,.18);
  float core=1.-smoothstep(.02,.61,tip);
  float3 deep=glass*(.37+facet*.79)+trim*(.142*rim+.32*shine+.072*facet);
  float3 heart=ember*(.96+facet*.36)+.21*trim;
  if(layer>=6.){
   // Split reflections on the front crystals, tinted by the current variant.
   float3 fn=normalize(cross(ddx(i.p),ddy(i.p)));
   float face=abs(dot(fn,V));
   float3 refr=reflect(-V,fn);
   float glint=cyPeak(refr.y+.42*refr.x,.34,.19)+.64*cyPeak(refr.x-.33*refr.z,-.44,.115);
   float bands=.5+.5*sin(16.*refr.y+7.*refr.x+11.*tip+1.3*sin(p.x*3.+p.z*4.));
   float vein=smoothstep(.63,.97,bands);
   float edgeLight=smoothstep(.11,.73,face);
   float3 facetColor=glass*(.25+.58*facet)+trim*(.066+.36*vein+.49*glint);
   float3 lit=lerp(deep,facetColor,.78)+ember*(.135+.26*energy)*core;
   #if CYRAX_COLOR == 0
    lit=lerp(lit,dot(lit,float3(.25,.65,.10)).xxx,.86)+.044;
   #endif
   return float4(lit*(.43+.65*edgeLight)+trim*.072*rim,1.);
  }
  float3 shard=lerp(deep,heart,saturate(core*energy));
  shard+=ember*(.123+.145*swell)*cyPeak(tip,.36,.45);
  return float4(shard,1.);
 }
 float3 n=sample_normal(i);
 float3 r=reflect(-V,n);
 float3 masks=iridescenceMask.Sample(materialSampler,i.uv).rgb;
 float3 orm=ormMap.Sample(materialSampler,i.uv).rgb;
 float ao=smoothstep(.08,1.,masks.r);
 float key=saturate(dot(n,normalize(float3(-.32,.9,.45)))*.55+.53);
 float edge=pow(1.-saturate(abs(dot(n,V))),3.);
 float top=smoothstep(.07,.91,r.y+.15*r.x);
 float band=cyPeak(r.y+.24*r.x,.53,.235);
 float under=cyPeak(r.y-.17*r.x,-.61,.24);
 float shiny=1.-smoothstep(.1,.85,orm.g);
 if(layer==3.){
  float3 metal=base.rgb*(.76+.28*key);
  metal+=trim*(.028+.15*band+.056*top+.11*edge+.053*under)*(.43+.57*shiny);
  return float4(metal*lerp(.51,1.04,ao),1.);
 }
 if(layer!=4.)return base;
 // Marbling follows the original shell texture and stays in model space.
 float lum=dot(base.rgb,float3(.24,.66,.1));
 float tintValue=colorMap.Sample(materialSampler,i.uv).g;
 float h=p.z+.31*abs(p.y)+.66*sin(.24*p.x+.3*p.z)+.48*sin(p.x*.39+.9*p.z);
 float veins=.5+.5*sin(h*3.1+.62*sin(.53*p.x+1.27*p.z)+3.4*tintValue);
 float satin=smoothstep(.08,.96,.48*tintValue+.15*masks.g+.33*veins+.25*key);
 float3 albedo=lerp(shellLo,shellHi,satin);
 float3 coat=albedo*(.25+.26*key+.582*lum)*lerp(.61,1.015,ao);
 coat+=trim*(.043*top+.158*band+.064*under+.11*edge)*(.4+.6*shiny)*(.35+.65*ao);
 float socket=length((p-float3(2.,0.,13.25))*float3(.38,.35,.69));
 float scatter=1.-smoothstep(.22,1.3,socket);
 // Delicate veins under the clear coat; leave the recessed edges dark.
 float seam=cyPeak(veins,.88,.094)*smoothstep(.28,.93,ao);
 coat+=trim*seam*(.023+.024*key);
 float ridge=cyPeak(r.y+.24*r.x,.53,.067);
 coat+=trim*ridge*.053*ao;
 float travel=cyPeak(p.x,57.-(inspectTime-.16)*42.,6.)*smoothstep(.04,.2,inspectTime);
 coat+=ember*(scatter*(.059+.06*swell)+.072*travel)*energy;
 return float4(coat,1.);
}
