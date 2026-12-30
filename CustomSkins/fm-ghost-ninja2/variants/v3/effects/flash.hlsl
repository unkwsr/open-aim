static const float3 fG=float3(0.05,0.05,0.07),fK=float3(0.55,0.57,0.66);float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){float t=params.x,ads=params.y,al=params.z;float z=ads>.5?.62:1;q/=z;float r=length(q),a=atan2(q.y,q.x);
 float e=1.-smoothstep(.12,.45,t);float p=pow(abs(cos(a*2.5+al*6.)),9.)*(.5+.5*sin(a*3.+al*9.));float co=exp(-pow(r/(8.+24.*p),2.)*1.6)*e*0.3;
 float ha=exp(-r*r/900.)*.50*(1.-smoothstep(.1,.7,t))*0.3;
 float b=bruit(float2(a*.09+al,t*.25)),b2=bruit(float2(a*.21+al*3.,.4+t*.3));float R=lerp(13.,33.,1.-pow(1.-t,1.7))*(1.+.40*(b-.5));float w=lerp(5.5,1.4,t)*(.35+1.3*b2);
 float an=exp(-pow((r-R)/w,2.))*smoothstep(.02,.15,t)*(1.-smoothstep(.55,1.,t))*smoothstep(.22,.5,b2+.15);float vo=smoothstep(R,R*.35,r)*smoothstep(R*.25,R*.8,r)*.30*(1.-smoothstep(.2,.7,t))*smoothstep(.02,.15,t);
 float bord=1.-smoothstep(.8,1.,r*z/(ads>.5?60.:88.));float A=saturate(co+ha+(an*.85+vo)*0.55)*bord;float3 C=lerp(fG,fK,saturate(co*1.1+an*.55));return float4(C*A,A);}
