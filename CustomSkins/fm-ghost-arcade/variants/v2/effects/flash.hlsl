float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float ha(float2 c,float k){return frac(sin(dot(c,float2(12.9898,78.233))+k*3.7)*43758.55);}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;q/=ads>.5?.62:1;float2 q0=q;if(ads<.5)q-=float2(-20,11);float3 c=0;float d=0;
 q=(floor(q/9)+.5)*9;float2 k=floor(q/9);float r=length(q),h=ha(k,floor(al*7));float m=1-smoothstep(.22,.42,t);float L=lerp(34,58,saturate(t*5));
 float2 e=abs(q);float croix=max(step(e.x,9)*step(e.y,L),step(e.y,9)*step(e.x,L))*(1-smoothstep(.25,.6,t)*step(9,e.y));float plein=smoothstep(27,18,r)*m;
 float R=lerp(16,70,1-pow(1-saturate((t-.12)/.88),1.6)),w=lerp(15,8,t);float an=smoothstep(w,w*.55,abs(r-R))*step(.10,t)*step(lerp(-.1,.62,t),h)*(1-smoothstep(.72,1,t));
 float halo=exp(-r*r/1500)*(.25+.75*h)*m;float cr=croix*(1-smoothstep(.3,.62,t));
 float3 feu=lerp(float3(1,.075,.008),float3(1,.52,.03),saturate(1.25-t*1.7+.35*(h-.5)));
 c=float3(1,.17,.01)*halo*.8+feu*an+lerp(float3(1,.60,.06),float3(1,.95,.55),saturate(1.2-r/40))*max(plein,cr);d=.55*max(max(plein,cr),an)+.25*halo;
 float bord=1-smoothstep(.90,1,length(q0)/(ads>.5?111:101));if(ads<.5){float2 ax=float2(.823,.568);float lo=dot(q0,ax),tr=abs(dot(q0,float2(-ax.y,ax.x)));bord*=1-smoothstep(-6,2,lo)*smoothstep(27,23,tr);} /* le canon passe devant */return float4(saturate(c)*bord,saturate(d)*bord);}
