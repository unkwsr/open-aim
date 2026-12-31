static const float3 fB=float3(0.02,0,0.07),fH=float3(0.27,0.09,0.95);float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=(ads>.5?.60:1)*(.96+.06*al);q/=z;float r=length(q);
 float b=bruit(float2(q.x*.010+al,q.y*.0022-t*.2)),b2=bruit(q*.011+al*3.1);
 float c1=1.-smoothstep(.40,.62,t);float pt=smoothstep(.45,.62,t);// lame puis petite etoile
 float H=lerp(278.,62.,pt),y=abs(q.y)/H,ev=saturate(1.-y);float w=(2.+19.*pow(ev,1.3)*(.35+1.3*b))*lerp(1.,.6,smoothstep(.12,.5,t));float x=q.x+(b2-.5)*14.*ev;
 float lame=smoothstep(w+3.,w*.35,abs(x))*smoothstep(0.,.25,ev);
 float X=-(q.x*.97+q.y*.24)/lerp(125.,60.,pt),Y=q.y*.97-q.x*.24,eh=saturate(1.-X)*step(0.,X);float wl=1.+9.*eh*(.4+b);float lan=smoothstep(wl+2.,wl*.4,abs(Y+(b2-.5)*8.))*smoothstep(0.,.15,eh);
 float X2=(q.x*.8+q.y*.6)/60.,e2=saturate(1.-X2)*step(0.,X2),w2=1.+6.*e2;lan=max(lan,smoothstep(w2+2.,w2*.4,abs(q.y*.8-q.x*.6))*smoothstep(0.,.2,e2)*.8);
 float co=smoothstep(26.,8.,r+(b-.5)*16.);float A=saturate(max(max(lame,lan),co)*.95)*(1.-smoothstep(.62,.95,t));
 float fr=smoothstep(.40,.62,bruit(float2(q.x*.018,q.y*.002+al)))*smoothstep(75.,20.,abs(q.x))*smoothstep(230.,60.,abs(q.y));A=max(A,fr*.55*c1*(1.-smoothstep(.1,.4,t)));
 float2 h=q/float2(150.,205.);float ha=pow(saturate(1.-dot(h,h)),1.6)*(.80+.25*b2)*(1.-smoothstep(.12,.40,t));ha=saturate(ha*1.05);
 float K=A+ha*(1.-A);float3 col=lerp(fH,fB,A/max(K,.001));float bord=1.-smoothstep(.85,1.,r*z/(ads>.5?180:300));K*=bord;return float4(col*K,K);}
