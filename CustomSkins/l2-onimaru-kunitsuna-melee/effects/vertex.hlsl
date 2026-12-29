 float lay=skinState.x,kk=floor(v.uv.x); bool hide=false;
 if(lay>2.5){ // tell the pixel shader which clip is running: the camera space bones only have size while their clip plays
  float base=length(mul((float3x3)bones[1],float3(1.,0.,0.)))*.5; float slot=0.;
  if(length(mul((float3x3)bones[3],float3(1.,0.,0.)))>base||length(mul((float3x3)bones[4],float3(1.,0.,0.)))>base||length(mul((float3x3)bones[6],float3(1.,0.,0.)))>base)slot=1.;
  if(length(mul((float3x3)bones[5],float3(1.,0.,0.)))>base||length(mul((float3x3)bones[7],float3(1.,0.,0.)))>base)slot=2.;
  if(length(mul((float3x3)bones[9],float3(1.,0.,0.)))>base)slot=3.;
  if(length(mul((float3x3)bones[8],float3(1.,0.,0.)))>base)slot=4.;
  float F=skinTimes.z,E=skinTimes.x,I=skinState.y,S=slot<.5?-1.:(slot<1.5?F-2.30:(slot<2.5?F-1.88:(slot<3.5?E-.62:I-6.55))); // S: time since the blade clicked home
  float at=v.tangent.w;
  if(lay>5.5&&lay<6.5)hide=slot<.5||slot>2.5&&slot<3.5;
  if(lay>6.5&&lay<7.5)hide=slot<3.5||I<3.4||I>4.05;
  if(lay>4.5&&lay<5.5&&kk>.5){ // sprites always face the camera
   float show=kk<1.5?.32:.42; if(kk>2.5)hide=!((slot>.5&&slot<1.5&&F>1.22&&F<1.95)||(slot>1.5&&slot<2.5&&F>.75&&F<1.45)||(slot>3.5&&((I>1.&&I<1.7)||(I>3.45&&I<4.2)||(I>5.2&&I<5.9)))); else hide=S<0.||S>show;
   float grow=kk<1.5?lerp(.75,1.15,saturate(S/.12)):(kk<2.5?lerp(1.,.8,saturate(S/.42)):1.);
   float3x3 r=(float3x3)skin; float3 q=float3(v.n.xy*grow,0.); pos=v.p+mul(q,r)/max(length(mul(r,float3(1.,0.,0.))),1e-9); v.n=float3(0.,0.,1.);
  }
  if(lay>7.5){ // petals of light: centre in p, plane offset in n, velocity in the tangent, birth time in its w
   float clk=kk<.5?((slot>.5&&slot<2.5)?F:-1.):(kk<1.5?S:(slot>3.5?I:-1.)),a=clk-at,life=kk<.5?.55:.60,k=saturate(a/life);
   if(clk<0.||a<0.||a>life)hide=true;
   else{float s,c;sincos(a*7.+at*40.,s,c); float2 o=float2(c*v.n.x-s*v.n.y,s*v.n.x+c*v.n.y); float3x3 r=(float3x3)skin; float3 q=float3(o*(1.-k*k),0.); pos=v.p+v.tangent.xyz*(1.-exp(-3.*a))*.33+mul(q,r)/max(length(mul(r,float3(1.,0.,0.))),1e-9); at=1.-k*k;}
   v.n=float3(0.,0.,1.);
  }
  v.tangent=float4(1.,0.,0.,at); v.uv.y+=4.*slot;
 }
 if(hide){skin=(float4x4)0;pos=float3(0.,0.,0.);}
