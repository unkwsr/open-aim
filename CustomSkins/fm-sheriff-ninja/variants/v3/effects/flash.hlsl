static const float3 fB=float3(0.012,0.012,0.022),fL=float3(0.74,0.78,0.9);float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;float z=(ads>.5?.60:1)*(.95+.07*al);q/=z;float r=length(q);
 float fin=1-smoothstep(.40,1,t),b=bruit(float2(q.x*.004+al,q.y*.0045-t*.25)),b2=bruit(q*.011+al*3.1);
 float H=285*(1-.18*t),y=abs(q.y)/H,ev=saturate(1-y);float w=(3+21*pow(ev,.8)*smoothstep(0,.30,y+.06)*(.55+.9*b))*(1-.35*t);float x=q.x+(b2-.5)*12*ev;
 float lame=smoothstep(w,w*.45,abs(x))*smoothstep(0,.04,ev);
 float X=-q.x/(88*(1-.25*t)),eh=saturate(1-X)*step(0,X);float wl=(3+15*pow(eh,.7)*(.5+b));float lan=smoothstep(wl,wl*.45,abs(q.y+(b2-.5)*12))*smoothstep(0,.06,eh);
 float a=atan2(q.y,q.x),k=6.2832/8,f=abs(frac(a/k+al+b*.3)-.5)*2;float et=smoothstep(1.,.35,r/(20+34*pow(1-f,2.)))*(1-.8*smoothstep(.25,.8,t));
 float ha=exp(-r*r/2600)*.45*(1-t);float A=saturate(max(max(lame,lan)*.94,et));
 float fil=smoothstep(.55,.9,b2)*.45*smoothstep(w,0.,abs(x));float3 C=lerp(fB,fL,saturate(max(et,exp(-r*r/3200)*.8)+fil*0.25));
 float K=saturate(A+ha*(1-A));C=lerp(lerp(fB,fL,.6),C,A/max(K,.001));
 float bord=1-smoothstep(.85,1,r*z/(ads>.5?195:310));K*=fin*bord;return float4(C*K,K);}
