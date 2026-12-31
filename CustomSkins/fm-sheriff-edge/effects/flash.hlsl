float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
// aiguille verticale, eclat rayonnant, fins arcs (videos officielles)
float4 skinFlash(float2 q){float t=params.x,ads=params.y,al=params.z,z=ads>.5?.40:1;q/=z;float r=length(q),an=atan2(q.y,q.x),k=1-smoothstep(.30,1,t),y=abs(q.y);
 float3 T=float3(.72,.36,1);float L=(q.y>0?285:255)*(.75+.25*k);float ai=saturate(1-y/L);float n=exp(-pow(q.x/(8.5*ai*ai+2),2))*ai*(.55+.45*k);
 float b=bruit(float2(an*.45+al,r*.0012+al*.7)),b2=bruit(float2(an*1.3+al*2,.4));float R=(80+70*b+34*pow(b2,3))*(1+.18*sin(an))*(.35+.65*k);float ec=exp(-pow(r/R,2)*2.1)*k;
 float2 D=normalize(float2(-1,.10));float x=dot(q,D),w=dot(q,float2(D.y,-D.x));float ho=exp(-pow(w/3.2,2))*smoothstep(150,20,x)*step(0,x)*k;
 float a1=abs(length(q-float2(38,34))-46);float arc=exp(-pow(a1/1.6,2))*smoothstep(.2,.45,t)*(1-smoothstep(.75,1,t))*step(.1,sin(an*1.5+al*6+t*5))*.55;
 float co=exp(-r*r/(900*(.3+.7*k)))*(.35+.65*k);float g=saturate(ec*.95+n+ho*.6+arc+co);
 float3 c=lerp(T,1,saturate(co*1.25+pow(ec,2)*.55+n*n*.35));float bo=1-smoothstep(.9,1,r*z/(ads>.5?126:315));return float4(saturate(c*g)*bo,saturate(g*.9)*bo);}
