float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=1*(ads>.5?.62:1)*(.94+.06*al);q/=z;

 float r=length(q),a=atan2(q.y,q.x)+0.2+al*0.25;float ouv=1-pow(1-saturate(t*5+.35),2),fin=1-smoothstep(.3,1,t);
 float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.5));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float g=0,d=0;
 g+=.5*exp(-r*r/4356);
 {float k=1.0472,h=abs(frac(a/k)-.5)*k;float id=floor(a/k);float lo=84*ouv*(.72+.28*sin(id*2.4+al*9));float w=r*sin(min(h,1.57));float u=saturate(r/lo);g+=1.3*exp(-pow(w/(8*(1-u)+.6),2))*(1-u)*step(cos(h),2);}



 {float b=bruit(q*.0065+al)*.6+bruit(q*.013-t*.2)*.4;float m=smoothstep(.42,.62,b+.35*exp(-r*r/4200)-.12-r*.0035)*(1-smoothstep(50,95,r));d=m*0;g+=m*0.35*.6;}
 float co=exp(-r*r/324);
 float3 c=float3(1,0.12,0.08)*g+float3(1,0.806,0.798)*(1.3*co+.75*smoothstep(.75,1.6,g));
 c*=1-.85*d*(1-co);float bord=1-smoothstep(.8,1,r*z/(ads>.5?99:146));
 return float4(saturate(c)*fin*bord,saturate(d*fin*bord));}
