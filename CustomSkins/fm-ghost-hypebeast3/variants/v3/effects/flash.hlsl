float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=1*(ads>.5?.62:1)*(.94+.06*al);q/=z;

 float r=length(q),a=atan2(q.y,q.x)+0.2+al*1;float ouv=1-pow(1-saturate(t*5+.35),2),fin=1-smoothstep(.3,1,t);
 float2 axe=ads>.5?float2(0,1):normalize(float2(-1,.5));float x=dot(q,axe),y=dot(q,float2(axe.y,-axe.x));
 float g=0,d=0;
 g+=.5*exp(-r*r/1936);
 {float k=1.2566,h=abs(frac(a/k)-.5)*k;float id=floor(a/k);float lo=58*ouv*(.72+.28*sin(id*2.4+al*9));float w=r*sin(min(h,1.57));float u=saturate(r/lo);g+=1.3*exp(-pow(w/(3*(1-u)+.6),2))*(1-u)*step(cos(h),2);}


 [unroll]for(int i=0;i<7;i++){float h=frac(sin(i*12.99+al*3)*437.5);float an=i*.9+al*2;float2 c=float2(cos(an),sin(an))*(14+60*h)*(.3+t*1.1);float2 e=abs(q-c);g+=0.5*smoothstep(4.5,1.5,e.x*1.2+e.y)*(.5+h*.5);}

 float co=exp(-r*r/196);
 float3 c=float3(1,0.72,0.1)*g+float3(1,0.938,0.802)*(1.3*co+.75*smoothstep(.75,1.6,g));
 c*=1-.85*d*(1-co);float bord=1-smoothstep(.8,1,r*z/(ads>.5?68:100));
 return float4(saturate(c)*fin*bord,saturate(d*fin*bord));}
