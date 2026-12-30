float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float ha(float2 c,float k){return frac(sin(dot(c,float2(12.9898,78.233))+k*3.7)*43758.55);}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;q/=ads>.5?.62:1;float2 q0=q;if(ads<.5)q-=float2(-20,11);float3 c=0;float d=0;
 float r=length(q),an=atan2(q.y,q.x);float o=1-pow(1-saturate(t*3+.35),2);float rayon=.5+.5*cos(an*9+al*2);float cale=smoothstep(.25,.75,rayon+.18*(bruit(float2(an*.8,al))-.5));
 float trou=smoothstep(lerp(-6,52,smoothstep(.2,.65,t)),lerp(10,66,smoothstep(.2,.65,t)),r);float g=smoothstep(62*o,24*o,r)*(.35+.65*cale)*trou*(1-smoothstep(.35,.7,t));
 float coeur=exp(-r*r/420)*(1-smoothstep(.05,.3,t));float R=lerp(44,68,t),an2=exp(-pow((r-R)/2.6,2))*smoothstep(.25,.45,t)*(1-smoothstep(.7,1,t));
 c=float3(.55,.08,1)*g*1.15+float3(1,.62,1)*(coeur+g*g*.35)+float3(.50,.12,1)*an2;d=.35*g+.35*an2;
 float bord=1-smoothstep(.90,1,length(q0)/(ads>.5?111:101));if(ads<.5){float2 ax=float2(.823,.568);float lo=dot(q0,ax),tr=abs(dot(q0,float2(-ax.y,ax.x)));bord*=1-smoothstep(-6,2,lo)*smoothstep(27,23,tr);} /* le canon passe devant */return float4(saturate(c)*bord,saturate(d)*bord);}
