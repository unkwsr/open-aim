 float lay=skinState.x,kk=floor(v.uv.x); bool hide=false;
 float3 ja=mul((float3x3)bones[2],float3(1.,0.,0.)),jb=mul((float3x3)bones[14],float3(1.,0.,0.));
 bool closed=dot(ja,jb)<-.57*length(ja)*length(jb); // blades stacked: the game then shows a single clean blade
 if(lay<1.5||(lay>2.5&&lay<3.5)||(lay>5.5&&lay<6.5))hide=closed&&v.joints.x>3&&v.joints.x<15;
 else if(lay<5.5)hide=closed;
 if(lay>5.5&&lay<6.5)pos+=normalize(v.n+1e-5)*.50; // the outline sits just outside the blade
 float E=skinTimes.x,F=skinTimes.z,I=skinState.y;
 if(lay>6.5&&lay<7.5){
  if(kk<2.5)hide=F<.1||F>.75;
  else if(kk<3.5)hide=I<.2||I>1.5;
  else if(kk<5.5)hide=closed||!((E>=0.&&E<.7)||(F>.08&&F<.4));
  else{hide=I<1.72||I>1.98;pos=lerp(float3(0.,pos.y,-10.9),pos,lerp(.40,1.18,saturate((I-1.72)/.20)))+float3(0.,5.,0.);}
 }
 if(lay>7.5&&lay<8.5)hide=F<.15||F>.45;
 if(lay>8.5){ // sparks: centre in p, view-plane offset in n, velocity in the tangent, birth time in its w; uv.x tells the clock
  float clk=kk<.5?F:(kk<1.5?I:E),a=clk-v.tangent.w,life=kk<.5?.42:.75; float k=saturate(a/life);
  if(clk<0.||a<0.||a>life)hide=true;
  else{pos=v.p+v.tangent.xyz*(1.-exp(-5.*a))*.2+v.n*(1.-k)*(1.-.35*k);v.tangent=float4(1.,0.,0.,1.-k*k);}
  v.n=float3(0.,0.,1.);
 }
 if(hide){skin=(float4x4)0;pos=float3(0.,0.,0.);}
