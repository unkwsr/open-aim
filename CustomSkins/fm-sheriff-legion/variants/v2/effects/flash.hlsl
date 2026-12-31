float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
static const float3 TIR[16]={float3(0.0003,0.0018,0.0116),float3(0.0012,0.004,0.0212),float3(0.0024,0.008,0.0356),float3(0.0033,0.0123,0.0529),float3(0.0048,0.0185,0.0762),float3(0.0065,0.0262,0.1022),float3(0.0086,0.0356,0.1356),float3(0.0097,0.0452,0.162),float3(0.011,0.0595,0.162),float3(0.0887,0.0762,0.0844),float3(0.3864,0.0953,0.0203),float3(0.5841,0.1559,0.0369),float3(0.8632,0.2462,0.0648),float3(1,0.4508,0.0648),float3(1,0.8714,0.0931),float3(0.9823,0.9216,0.5583)};float3 TIRc(float u){u=saturate(u)*15;int a=min((int)u,14);return lerp(TIR[a],TIR[a+1],u-a);}
// flamme verticale, etoile et pointe basse (videos Riot)
float4 skinFlash(float2 q){float t=params.x,ads=params.y,al=params.z,z=(ads>.5?.8:2.5)*(.92+.08*al);q/=z;float r=length(q);
 float fin=1-smoothstep(.55,.85,t),L=138*(.84+.16*smoothstep(0,.25,t))*(.9+.2*al);float2 p=q;p.x+=p.y*.02*(al-.5);float u=p.y/L;
 float b1=bruit(float2(p.x*.013+al*.37,p.y*.007-t*.55)),b2=bruit(float2(p.x*.03+al,p.y*.016-t*.9));p.x+=(b1-.5)*13*saturate(u*1.6);
 float W=21*pow(saturate(u+.06),.42)*pow(saturate(1-u),1.05)*1.55,a=abs(p.x)/max(W,.5);float m=u>-.05&&u<1?1-smoothstep(.72,1.02,a+(b2-.5)*.75*saturate(u*1.5)):0;
 float v=saturate((1-a)*1.15+(b2-.5)*.5-u*.75+.34);
 float s=saturate(1-abs(p.x)/(3.2*saturate(1+q.y/108)+.01))*step(q.y,0)*step(-108,q.y);if(s>0){m=max(m,smoothstep(0,.4,s));v=max(v,.30+.6*s);}
 m*=fin*smoothstep(-.02,.22,v);float an=atan2(q.y,q.x),R=(15+21*pow(abs(cos(an*3.+.5+al)),7)+22*pow(abs(cos(an)),34))*(1-smoothstep(.35,1,t)),e=1-smoothstep(.75,1,r/max(R,.5));float ve=saturate(1.12-r/max(R,.5)*1.05);
 float3 c=lerp(TIRc(v),lerp(TIRc(0.58+ve*.55),1,smoothstep(.62,.95,ve)),e);float A=max(m,e);
 float g=exp(-r*r/900)*.35*(1-t);c=c*A+TIRc(.35)*g*(1-A)*1;c=pow(saturate(c),1/2.2);float bord=1-smoothstep(.86,1,r*z/(ads>.5?116:350));return float4(saturate(c)*bord,A*bord);}
