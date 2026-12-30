float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float ha(float2 c,float k){return frac(sin(dot(c,float2(12.9898,78.233))+k*3.7)*43758.55);}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;q/=ads>.5?.62:1;float2 q0=q;if(ads<.5)q-=float2(-20,11);float3 c=0;float d=0;
 float2 k=floor(q/13)+.5,p=k*13,e=abs(q-p);float r=length(p),R=lerp(38,68,t);float h=ha(k,floor(al*7));
 float a=smoothstep(10,7,abs(r-R))*step(.42,h)*step(max(e.x,e.y),5.8)*(1-smoothstep(.55,1,t));float face=(q.y-p.y)<-2.2?1:((q.x-p.x)>2.6?.35:.62);
 c=lerp(float3(.10,.20,.72),float3(.42,.56,1),face)*a*.85;d=a*.72;
 float bord=1-smoothstep(.90,1,length(q0)/(ads>.5?111:101));if(ads<.5){float2 ax=float2(.823,.568);float lo=dot(q0,ax),tr=abs(dot(q0,float2(-ax.y,ax.x)));bord*=1-smoothstep(-6,2,lo)*smoothstep(27,23,tr);} /* le canon passe devant */return float4(saturate(c)*bord,saturate(d)*bord);}
