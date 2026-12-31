float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float hf(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float2 eclat(float2 q,float2 d,float L,float W,float br,float s){float u=dot(q,d)/L,x=dot(q,float2(d.y,-d.x));if(br>0){float c=floor(u*4.5+s);x+=(hf(float2(c,s))-.5)*W*1.5*br;u+=(hf(float2(c,s+3))-.5)*.10*br;}
 if(u<0||u>1)return 0;float w=W*min(u/.32,(1-u)/.68);float a=1-smoothstep(.86,1,abs(x)/max(w,.01));if(br>0){float f=frac(dot(q,d)/L*4.5+s+x*.012);a*=smoothstep(0,.05+.22*br,min(f,1-f));}
 return float2(a,x>0?.62:1);}
float4 skinFlash(float2 q){float t=params.x,ads=params.y,al=params.z,z=ads>.5?.42:1.15;q/=z;float r=length(q),br=smoothstep(.38,.72,t),ou=.82+.18*smoothstep(0,.35,t),fin=1-smoothstep(.70,.80,t);
 float2 A=0;float2 D[7]={float2(0,1),float2(0,-1),normalize(float2(-1,.16)),normalize(float2(-1,-.28)),normalize(float2(-.6,.8)),normalize(float2(-.45,-.9)),normalize(float2(.8,.3))};float2 N[7]={float2(258,27),float2(212,23),float2(118,24),float2(80,16),float2(70,15),float2(60,12),float2(48,12)};
 [loop]for(int k=0;k<7;k++){float2 e=eclat(q,D[k],N[k].x*ou*(.92+.16*frac(al*7.3+k*.37)),N[k].y*(1-.35*br),br,k*2.7+al*5);if(e.x>A.x)A=e;}
 float m=A.x*fin;float3 c=lerp(float3(.06,.80,.92),float3(.55,1,1),A.y*(.45+.55*exp(-r/110)));
 float y=q.y,o=(bruit(float2(y*.004+al,.3))-.5)*34+(bruit(float2(y*.017+al*3,.7))-.5)*14;float ec=exp(-pow((q.x-o*saturate(abs(y)/60))/2.6,2))*step(abs(y),300)*smoothstep(.45,.6,t)*(1-smoothstep(.9,1,t))*step(.22,hf(float2(floor(y/70),floor(al*9))));
 float co=exp(-r*r/950)*fin,ha=exp(-r*r/6500)*.6*fin;c=lerp(c,float3(.45,.9,1),saturate(ec));m=max(m,ec*.9);
 c=lerp(c,1,saturate(co*1.2));m=max(m,saturate(co*1.3));float3 pre=c*m+float3(.10,.42,1)*ha*(1-m);float b=1-smoothstep(.9,1,r*z/(ads>.5?138:356));return float4(saturate(pre)*b,saturate(m)*b);}
