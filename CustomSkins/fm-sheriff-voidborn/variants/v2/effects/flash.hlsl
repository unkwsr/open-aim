static const float3 cS=float3(0.13,0.008,0.004),cM=float3(0.93,0.13,0.04),cH=float3(1,0.36,0.14),cN=float3(0.006,0.001,0.001);
float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=(ads>.5?.62:1)*(.94+.06*al);q/=z;float r=length(q),a=atan2(q.y,q.x);
 float fin=1-smoothstep(.35,1,t),b=bruit(q*.0045+al)*.6+bruit(q*.011-t*.2)*.4;
 float H=290*(1-.25*t),ev=saturate(1-abs(q.y)/H),x=q.x+(b-.5)*16*ev;float w=(4+46*pow(ev,1.6)*lerp(1,.55,t));float g=pow(saturate(1-abs(x)/w),.8)*smoothstep(0,.25,ev)*(.72+.5*b);
 float eh=saturate(1-abs(q.x)/90),gh=pow(saturate(1-abs(q.y+(b-.5)*14)/(2+15*pow(eh,1.8))),.8)*eh;
 float k=6.2832/9,f=frac(a/k+b*.35+al)-.5;float et=smoothstep(1.,.2,r/(34+30*pow(1-2*abs(f),2.)));
 g=saturate(max(max(g,gh*.9),et));
 float enc=smoothstep(.42,.60,b+.42*exp(-pow((r-52)/26,2))-.1)*(1-smoothstep(60,92,r))*.85;
 float3 C=lerp(cM,cH,smoothstep(.35,1,g+.35*exp(-r*r/1500)));float A=saturate(g*1.35)*fin;float N=enc*(1-A)*(1-smoothstep(.5,1,t));
 float bord=1-smoothstep(.85,1,r*z/(ads>.5?195:310));return float4(C*A*bord,saturate(A+N)*bord);}
