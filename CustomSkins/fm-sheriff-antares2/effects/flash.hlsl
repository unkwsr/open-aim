float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=1*(ads>.5?.62:1)*(.94+.06*al);q/=z;

 float r=length(q),a=atan2(q.y,q.x)+0.2+al*0.25;float ouv=1-pow(1-saturate(t*5+.35),2),fin=1-smoothstep(.3,1,t);
 float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.5));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float g=0,d=0;
 g+=.5*exp(-r*r/1156);





 float ev=saturate(1-abs(q.y)/(200*ouv)),eh=saturate(1-abs(q.x)/(95*ouv)),e1=exp(-pow(abs(q.x)/(.8+8.*ev*ev*ev),1.6))*ev,e2=exp(-pow(abs(q.y)/(.8+6.*eh*eh*eh),1.6))*eh;g+=1.15*e1+1.0*e2;
 float co=exp(-r*r/81);
 float3 c=float3(.04,.95,.80)*g+lerp(float3(.04,.95,.80),1,.6)*(1.3*co+.75*smoothstep(.75,1.6,g));
 c*=1-.85*d*(1-co);float bord=1-smoothstep(.8,1,r*z/(ads>.5?130:205));
 return float4(saturate(c)*fin*bord,saturate(d*fin*bord));}
