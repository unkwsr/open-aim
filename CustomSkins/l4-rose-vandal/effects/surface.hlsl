// Gun space is in centimetres. Keep the rose under the outer ribs.
float roseBand(float d,float w){return exp2(-d*d/(w*w));}
float roseField(float3 p,float t){
 float3 q=p*.22+float3(-2.6*t,1.2*t,.9*t);
 q+=.9*sin(q.zxy*1.7+q.yzx*.67);
 return .5+.21*sin(q.x+q.y)+.17*sin(2.3*q.z+1.4*q.x)+.12*cos(3.1*q.y-q.x*1.8);
}
float4 skinShade(Pixel i,float4 base){
 float3 p=i.localPos, n=normalize(i.n);
 float tm=viewTime.x, eq=skinTimes.x, re=skinTimes.y, fi=skinTimes.z, ins=skinState.y;
 // View-space key and softbox reflections move with the gun.
 float3 eye=normalize(-i.p);
 float3 detail=sample_normal(i);
 bool flower=skinState.x>2.5 && skinState.x<3.5;
 bool pointy=skinState.x>1.5 && skinState.x<2.5;
 float3 orm=ormMap.Sample(materialSampler,i.uv).rgb;
 float baked=iridescenceMask.Sample(materialSampler,i.uv).r;
 float occ=saturate(i.t.w);
 float ao=lerp(.36,1.,smoothstep(.03,.98,occ));
 float3 N=flower?n:normalize(lerp(n,detail,.69));
 float rim=1.-saturate(abs(dot(N,eye)));
 float3 refl=reflect(-eye,N);
 float top=dot(N,normalize(float3(-.44,.83,.36)));
 float key=saturate(.27+.73*top);
 float satin=saturate(1.-orm.g);
 float edge=pow(abs(rim),3.);
 float sky=roseBand(refl.y-.55-.17*refl.x,.14+.21*orm.g);
 float strip=roseBand(refl.y-.18*refl.x-.59,.038+.063*orm.g);
 float side=roseBand(dot(refl,float3(.79,.51,-.33))+.32,.115);
 float gloss=(.36*sky+.46*strip+.15*side)*(.38+.62*key);
 float3 reflected=lerp(float3(.68,.76,.91),float3(1.,.98,.93),key);
 
 float spark=step(0.,fi)*exp2(-fi*19.);
 float pulse=.5+.5*sin(tm*3.9+.65*sin(tm*2.2));
 float inspect=smoothstep(.75,1.11,ins)*(1.-smoothstep(2.94,3.21,ins));
 float rest=1.-smoothstep(.03,.29,re)*(1.-smoothstep(1.92,2.36,re));
 float3 dye=float3(0.99,0.004,0.151), hot=float3(1.0,0.32,0.49);
 // Blackthorn sight, with a dark swept base and articulated petal pairs.
 if(skinState.x>4.5){
   float layer=floor(i.uv.x*.5+.001);
   float u=i.uv.x-2.*layer,v=i.uv.y;
   float grow=smoothstep(.18,.93,skinTimes.w);
   if(eq>=0. && eq<.94)clip(eq-.640+.009*sin(p.x*5.+p.z*4.));
   float3 body=lerp(float3(.034,.026,.059),dye*.29,.48)+reflected*(.047*key+.095*gloss);
   float3 enamel=lerp(float3(.012,.009,.035),dye*.18,.40);
   if(layer>4.5 && layer<5.5){
     float arc=v-.69*u+.20*u*u;
     float scallop=v-.89-.29*u*u;
     float lip=roseBand(arc-.025,.024)+.43*roseBand(arc-.24,.02);
     float glint=roseBand(u,.013)*roseBand(v-.82,.053);
     body=enamel+reflected*(.035*key+.065*lip+.17*pow(u,4.)+.14*roseBand(scallop,.14)+.52*glint);
     body+=dye*.069*roseBand(scallop,.22);
   }else if(layer<1.5){
     float3 trim=reflected*.34+dye*.14;
     body+=trim*(.14*edge+.11*key+.06*sky);
     if(layer>.5)body=trim*(.44+.52*key+.76*strip);
   }else{
     clip(.31+.78*grow-u);
     float sideSign=sign(p.y);
     float t=tm*3.4+layer*1.73+sideSign*.75;
     float w=v+.065*sin(8.*u-2.*t)+.054*cos(8.*v+3.*u+t);
     float vein=roseBand(w-.52-.13*sin(4.*u-t),.062);
     float edgeMask=roseBand(abs(v-.5)-.48,.07);
     float shimmer=smoothstep(.28,.95,sin(6.*u-1.84*t+2.1*v));
     float curl=.53+.11*sin(u*7.-t)+.07*sin(v*7.+t+u*3.);
     float plume=smoothstep(.45,.94,u)*step(2.5,layer)*(1.-step(3.5,layer));
     float flame=abs(w-curl)-lerp(.68,.24+.17*sin(7.*u+t),plume);
     clip(-flame);
     float lick=roseBand(flame,.064);
     float c=.23+.15*cos(4.2*w+1.8*u+t)+.12*key+.14*shimmer+.34*roseBand(w-curl,.28);
     float under=step(3.5,layer)*(1.-step(5.5,layer));
     c*=1.-under*.52;
     c*=1.-.42*plume;
     float3 lit=dye*c+hot*(.17*vein+.53*lick+.29*edgeMask+.14*rim+.17*shimmer)*(1.-under*.54);
     float whorl=roseBand(w-curl-.14,.046);
     lit+=hot*(.23*whorl+.17*shimmer+.17*vein)*(1.-under);
     if(layer>5.5){
       clip(.98-.13*sin(t+sideSign+v)-u);
       lit=lit*(.55+.22*vein)+hot*(.34*whorl+.17*shimmer);
     }
     body=lerp(body*.8+dye*.13*edgeMask,lit,grow);
   }
   body=lerp(body,body*.39+dye*(.11+.15*sky),inspect);
   return float4(saturate(body),1.);
 }

 float3 tex=srgb(colorMap.Sample(materialSampler,i.uv).rgb);
 float3 col=base.rgb*1.04+tex*.29;
 // Separate painted recesses, polished bevels and the quieter bark material.
 float metal=saturate(orm.b*1.34);
 // Retain the directional key on exposed ribs, deepen baked intersections.
 float contact=smoothstep(.21,.955,occ);
 float openness=ao*lerp(.52,1.,baked)*(.56+.44*contact);
 float crown=saturate(dot(n,normalize(float3(-.48,.72,.56))));
 float flank=roseBand(dot(refl,normalize(float3(.36,.89,.28)))-.72,.074);
 float facing=saturate(dot(n,eye));
 float sheen=gloss*(.13+.52*metal+.17*satin);
 // Broad highlights distinguish brushed metal from the round vines.
 float3 halfKey=normalize(float3(-.28,.82,.56)+eye);
 float softbox=pow(saturate(dot(N,halfKey)),18.);
 float painted=smoothstep(.4,.82,max(tex.r,max(tex.g,tex.b)));
 float whiteVines=smoothstep(.64,.96,max(dye.g,dye.b));
 float gold=step(.85,dye.r)*step(.3,dye.g);
 float purple=step(.86,dye.b);
 
 float3 specTint=lerp(reflected,saturate(.18+tex*1.13),metal*.65);
 float3 env=specTint*(sheen+.073*edge+(.13+.15*metal)*softbox);
 float3 shaded=col*(.67+.51*key)+env;
 shaded+=gold*painted*float3(.17,.105,.04)*(.22+key+sky);
 float3 fill=lerp(float3(.10,.14,.21),dye,.24);
 float wrap=roseBand(facing-.45,.26);
 shaded*=.78+.21*key+.14*crown;
 shaded+=reflected*(.072*flank+.042*strip+.038*edge)*(.35+.65*satin);
 shaded+=fill*wrap*.104;
 col=shaded*openness;
 float vineZone=(1.-smoothstep(12.,18.,p.x));
 col*=1.-vineZone*(.036+.055*whiteVines+.125*purple+.035*gold);
 col=(col-.28)*float3(1.064,1.061,1.051)+.28;
 // Roll off white reflections before adding the animated emissive layers.
 float peak=max(col.r,max(col.g,col.b));
 float excess=max(0.,peak-.63);
 col*=1.-(excess-excess/(1.+2.95*excess))/max(.001,peak);
 
 
 float depth=dot(p-float3(10,-.5,11),p-float3(10,-.5,11));
 float light=exp2(-depth*.071);
 float scroll=roseField(p,tm);
 float unseal=eq*5.55-3.20-(p.x-12.)*.0135+(scroll-.5)*.37-.215*smoothstep(5.,11.,p.z)+.11*(1.-smoothstep(0.,12.,p.x));
 if(eq>=0. && eq<.94)clip(unseal);
 float reveal=eq>=0.?roseBand(unseal-.04,.092):0.;
 float wind=sin(.38*p.x+.47*p.z+.25*p.y+tm*3.1);
 float flame=roseField(p*1.23,tm*.73);
 if(flower){
   // Curled edges collect light on the moving inner blossom.
   float lip=pow(abs(rim),2.3);
   float crest=1.-smoothstep(.03,.28,abs(frac(i.uv.y*2.)-.49));
   float lightness=.19+.22*scroll+.10*pulse+.22*dot(n,float3(-.33,.83,.42))+.082*crest;
   col=dye*(.85*lightness+.105*spark)+hot*lip*1.08+hot*.13*max(dye.g,dye.b);
   float petalShade=.21+.88*smoothstep(.09,.85,occ);
   col=(col*(.62+.49*key)+hot*(.16*sky+.17*strip+.14*edge))*petalShade;
   col*=.76+.27*contact;
   col+=(dye*.131+hot*.068)*(.55+.23*pulse+.22*scroll)*(.36+.64*ao);
   col=lerp(col*.03,col,rest);
 }else if(pointy){
   col=float3(0.99,0.021,0.128)*(.16+.13*rim+.22*tex.r+.61*key) + hot*(.108*edge+.24*gloss);
   col=(col+reflected*(.077*strip+.047*edge))*ao*(1.-.17*purple)*(.42+.55*crown);
   col+=hot*(.043+.134*flank+.082*strip)*ao+dye*(.056+.036*pulse)*(1.-purple)*ao;
 }else{
   float gem=smoothstep(.13,.35,max(tex.r,max(tex.g,tex.b))-min(tex.r,min(tex.g,tex.b)));
   float conduit=roseBand(p.x-26.,9.)*gem;
   float bolt=smoothstep(1.88,2.68,p.y)*smoothstep(10.72,11.26,p.z)*roseBand(p.x-28.,4.);
   float3 handle=lerp(dye,float3(.43,.38,.53),purple);
   col=lerp(col,handle*(.31+.28*rim+.21*scroll+.27*key)+hot*(.044+.08*sky),bolt);
   col+=hot*(.10*rim+.11*scroll+.025)*conduit;
   
   col*=1.-gem*.37;
   col+=dye*conduit*(.027+.039*scroll+spark*.21);
   float inset=roseBand(p.z-11.4,.63)*roseBand(p.x-23.,5.4)*smoothstep(-.35,1.1,p.y);
   float socket=smoothstep(15.5,18.,p.x)*(1.-smoothstep(26.,28.,p.x))*smoothstep(10.35,10.84,p.z)*(1.-smoothstep(12.03,12.48,p.z))*smoothstep(-.4,.8,p.y)*(1.-smoothstep(2.,2.53,p.y));
   float slotShade=1.-smoothstep(.12,.39,max(col.r,max(col.g,col.b)));
   float plate=smoothstep(14.,17.,p.x)*(1.-smoothstep(27.,31.,p.x))*smoothstep(9.,10.6,p.z)*(1.-smoothstep(12.15,13.02,p.z))*smoothstep(.6,1.4,p.y);
   col*=1.-gold*plate*(1.-slotShade)*float3(.52,.46,.3);
   col+=socket*(dye*.30+hot*.18)*slotShade*(.69+.58*max(dye.g,dye.b)+.45*gold);
   
   col+=dye*inset*(.12+.14*scroll)+hot*inset*spark*.36;
   float under=ao*light*(1.-.46*smoothstep(11.,13.,p.z))*(.34+.6*scroll+.29*pulse+spark*.36)*rest;
   col+=dye*under*(.06+.61*saturate(1.-abs(p.y)*.42));
   col+=hot*rim*rim*under*.09;
   float flare=exp2(-.12*dot(p-float3(10,2,10),p-float3(10,2,10)));
   col+=ao*dye*flare*rest*(.15+.11*wind);
   
   // Colored light falls off from the blossom behind the upper vines.
   float3 delta=(p-float3(10.,-.45,10.9))*float3(.24,.46,.37);
   float scatter=exp2(-dot(delta,delta)*.58);
   float bounce=1.-smoothstep(.63,1.,occ);
   float ember=(.78+.126*pulse+.14*scroll+.14*spark)*rest;
   float halo=scatter*(.20+.73*bounce)*(.52+.48*ao);
   float channel=roseBand(p.z-11.45,1.2)*roseBand(p.x-24.,6.)*gem;
   float bars=roseBand(p.z-6.,1.6)*roseBand(p.x-15.,4.);
   col*=1.-vineZone*(.16+.14*(1.-key))*(1.-.54*whiteVines);
   col*=1.-plate*(.31-.19*gold);
   col+=ember*((dye*.23+hot*.062)*halo+(dye*.07+hot*.04)*channel+(dye*.12+hot*.05)*bars);
   col+=dye*ember*edge*scatter*.071;
   if(skinState.x>3.5 && re>=0.){
      float burn=smoothstep(.32,.69,re)*(1.-smoothstep(1.08,1.33,re));
      float veins=smoothstep(.29,.48,flame+.21*wind);
      col=lerp(col,col*.45+dye*(.03+veins*.57)+hot*smoothstep(.67,.83,flame)*.97,burn);
      if(re>.64 && re<1.32)clip(flame+.38-min(smoothstep(.64,.84,re),1.-smoothstep(1.1,1.32,re)));
   }
 }

 // The dark liquid moves up the rail, folds across the stock, then drains away.
 float turn=smoothstep(1.72,2.15,ins);
 float phase=ins*4.7;
 float3 local=p*float3(.71,1.81,1.64);
 float field=roseField(local+float3(4.*ins,1.,3.),ins*.63);
 float eddy=sin(p.x*.19+field*4.+phase)+.51*sin(.31*p.x+.54*p.y-1.35*phase);
 float track=lerp(p.z-11.1,p.y-1.9,turn)+.93*eddy+.65*(field-.5);
 float ridge=roseBand(track,.48)+.42*roseBand(track,1.62);
 float bank=roseBand(track-2.3-.63*sin(phase+p.x*.12),1.1);
 float travel=roseBand(p.x-27.-12.*sin(phase*.82),14.);
 float gleam=smoothstep(.47,.84,field);
 float3 core=lerp(dye*.93+hot*.14,float3(1.,.48,.69),purple);
 float3 dark=lerp(float3(.012,.003,.021)+dye*.029,float3(.022,.005,.108),purple);
 float3 liquid=dark+col*.099+dye*(.13*gleam+.073*edge+.033*key);
 float receiver=roseBand(p.z-10.5,4.6)*roseBand(p.x-24.,20.);
 float3 glass=lerp(float3(.62,.54,1.),float3(.77,.86,.94),max(gold,whiteVines));
 liquid+=dye*(.096*bank+.15*roseBand(track,3.7))*(.24+.85*field);
 liquid+=core*ridge*(.16+.39*travel+.18*gleam)*receiver;
 liquid+=hot*(.063*strip+.061*edge)*ao;
 liquid*=glass;
 // Branching filaments follow the moving face of the receiver.
 float shear=sin(.193*p.x+.45*p.z+phase*.73+2.6*field);
 float fold=lerp(p.z-9.5,p.y+.45,turn)+1.75*shear+.69*eddy;
 float caustic=roseBand(fold,.26)+.55*roseBand(fold,.96);
 float backlight=roseBand(p.x-27.,25.)*roseBand(p.z-10.,6.);
 float weave=roseBand(fold-2.8*eddy,1.46);
 float radiance=.72+.64*max(whiteVines,gold);
 liquid+=radiance*backlight*(dye*(.23*weave+.26*roseBand(fold,2.02)*gleam)+core*.40*caustic)*(.34+.78*field);
 float ripple=roseBand(track+1.42*sin(.15*p.x+phase+field*3.8),.29);
 float pool=roseBand(track-1.41*eddy,2.12);
 liquid+=receiver*(dye*(.32*pool*gleam+.13*ripple)+core*.19*ripple*travel);
 liquid+=reflected*(.058*strip+.032*edge)*contact;
 liquid+=hot*pow(abs(rim),5.)*.049;
 liquid+=receiver*turn*core*roseBand(p.z-11.2+eddy*.54,.84)*(.18+.38*field);
 float morph=smoothstep(.04,.95,inspect+.32*(field-.5)-.09*roseBand(p.x-55.,17.));
 float active=smoothstep(.015,.25,ins)*(1.-smoothstep(3.37,3.83,ins));
 col*=1.-active*(.39-.18*gold);
 col=lerp(col,liquid*(.64+.36*contact),morph*active);
 float wake=eq<0.?0.:1.-smoothstep(.77,1.09,eq);
 col*=1.-.21*wake;
 col=lerp(col,hot*(.19+.23*key)+dye*(.34+.33*scroll)+col*.36,reveal);
 return float4(saturate(col),base.a);
}


