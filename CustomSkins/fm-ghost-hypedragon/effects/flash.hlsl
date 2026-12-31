float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
// eclat pointu : base b, direction u, longueur l, largeur w -> x couverture, y facette claire, z arete
float3 eclat(float2 q,float2 b,float2 u,float l,float w){float2 p=q-b;float x=dot(p,u)/l,y=dot(p,float2(u.y,-u.x));float h=x<.28?x/.28:(1-x)/.72;float d=w*h-abs(y);float c=saturate(d+.5)*step(0,x)*step(x,1);return float3(c,c*step(0,y+(x-.4)*w*.3),c*(1-smoothstep(.6,2.2,d)));}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;bool v=ads>.5;float z=(v?.62:1)*(.94+.1*al);q/=z;float r=length(q);float2 axe=v?float2(0,1):normalize(float2(-1,.42));
 float ouv=1-pow(1-saturate(t*4+.35),2),fin=1-smoothstep(.45,1,t);float3 s=0;
 {float3 e=eclat(q,axe*(6+22*t),axe,76*ouv,15*(1-.5*t));e*=1-smoothstep(.55,.85,t);s=max(s,e);}
 for(int k=0;k<9;k++){float h=frac(sin(k*12.9898+al*78.23)*43758.5453),a=(k-4)*.42+(h-.5)*.25;float2 u=float2(axe.x*cos(a)-axe.y*sin(a),axe.x*sin(a)+axe.y*cos(a)),n=float2(-u.y,u.x)*(k%2?1:-1);float2 g=normalize(u*.75+n*.8);float3 e=eclat(q,u*(15+13*ouv+5*t)-n*7,g,(30+14*h)*(1-.2*t),13+4*h);e*=(.62+.38*h)*(1-smoothstep(.5+.4*h,.7+.4*h,t));s=max(s,e);}
 float lu=.62*exp(-r*r/1300)*(1-smoothstep(.05,.75,t));float a=saturate(s.x*.60+s.y*.20+s.z*.45+lu);
 float3 c=lerp(float3(1,.045,.045),float3(1,.36,.30),saturate(s.y*.22+s.z*.75+.5*exp(-r*r/160)*(1-t)));
 float bord=1-smoothstep(.8,1,r*z/(v?90:132));a*=fin*bord;return float4(c*a,a*.85);}
