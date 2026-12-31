static const float3 kA=float3(1.000,0.059,0.118),kB=float3(0.549,0.039,0.094),kC=float3(1.000,0.275,0.408);
float bru(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){float t=params.x,ads=params.y,al=params.z;float z=ads>.5?.62:1.;q/=z;float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.52));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float n=bru(float2(x*.004+al,y*.02));float L=lerp(92.,124.,saturate(t/.25)),u=saturate(x/L),w=(1.-u)*lerp(22.,12.,saturate(t/.3))*(.75+.5*n)*smoothstep(-6.,8.,x);
 float d=smoothstep(w+1.5,w-2.5,abs(y)+4.*pow(abs(frac(u*3.+al)-.5),2.))*step(-6.,x)*(1.-smoothstep(.9,1.,u));float pA=d*(1.-smoothstep(.26,.44,t));
 float nerv=exp(-y*y/2.2)*smoothstep(.0,.2,u)*(1.-smoothstep(.3,.85,u))*pA;
 float r=length(q),a=atan2(q.y,q.x)+al*6.28,g=smoothstep(.16,.40,t),R=0;[unroll]for(int i=0;i<5;i++){float h=frac(sin(i*12.99+al*31.)*437.5),h1=frac(sin(i*78.2+al*17.)*237.1);float da=a-(i*1.2566+h*.6);da=atan2(sin(da),cos(da));R=max(R,lerp(24.,62.,h1)*exp(-pow(abs(da)/(.16+.10*h),1.5)));}
 R=max(R,15.)*(.45+.65*g)*(.86+.3*bru(q*.006+al));float so=lerp(3.,15.,smoothstep(.45,1.,t));float pB=smoothstep(R+so*.5,R-so,r)*smoothstep(.14,.24,t)*(1.-smoothstep(.55,1.,t));
 float3 c=lerp(kC,lerp(kA,kB,smoothstep(.25,.95,u)),pA)+float3(1,1,1)*nerv*.55;float A=saturate(max(pA,pB*.88))*(1.-smoothstep(.85,1.,r*z/(ads>.5?68.:128.)));return float4(saturate(c)*A,A);}
