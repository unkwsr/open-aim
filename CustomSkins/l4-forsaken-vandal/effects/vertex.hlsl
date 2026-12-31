 float lay=skinState.x; bool hide=false;
 if(lay>4.5&&lay<6.5)hide=!((skinTimes.x>=0.&&skinTimes.x<1.25)||(skinTimes.y>=0.&&skinTimes.y<2.55)); // cracks only exist while they glow
 if(lay>7.5)hide=skinTimes.w<.75; // projector beams only while aiming
 if(lay>6.5&&lay<7.5){ // drifting bits: centre in p, plane offset in n, velocity in the tangent, birth time in its w; uv.x tells the clock
  float kk=floor(v.uv.x); float clk=kk<.5?skinTimes.z:(kk<1.5?skinTimes.y:(kk<2.5?skinTimes.x:skinAction.z)); float a=clk-v.tangent.w,life=kk<.5?.55:(kk<1.5?1.2:.9); float k=saturate(a/life);
  if(clk<0.||a<0.||a>life)hide=true;
  else{pos=v.p+v.tangent.xyz*(1.-exp(-3.*a))*.33+v.n*(1.2-.9*k);v.tangent=float4(1.,0.,0.,1.-k);}
  v.n=float3(0.,1.,0.);
 }
 if(hide){skin=(float4x4)0;pos=float3(0.,0.,0.);}
