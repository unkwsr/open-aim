static const float3 neon=float3(1.0,0.022,0.043), heat=float3(1.0,0.028,0.055);
float4 skinFlash(float2 q){
 float t=params.x;
 float2 p=(q+float2(7.,0.))/(.93+.16*sin(t*3.14)-.33*smoothstep(.32,.83,t));
 float d=length(p);
 float angle=atan2(p.y,p.x+.0001)+.52+params.z*.08;
 float spike=pow(saturate(.5+.5*cos(6.*angle)),2.05);
 float r=d/(29.+58.*spike+5.*sin(angle*17.+d*.087)+3.*cos(angle*29.));
 float core=(1.-smoothstep(.18,.85,r))*(1.-smoothstep(.30,.62,t));
 float lobe=(1.-smoothstep(.39,1.12,r))*(1.-smoothstep(.36,.77,t));
 float haze=exp(-d*d*.00043)*(1.-smoothstep(.26,1.,t));
 float spark=exp(-abs(p.y+6.)*.46-abs(p.x-16.+t*138.)*.077)*smoothstep(.19,.39,t)*(1.-smoothstep(.45,.87,t));
 float cover=(1.-smoothstep(-7.,13.,p.x-.48*p.y))*(1.-smoothstep(86.,103.,d));
 float3 c=lerp(heat,float3(1.,.96,.92),core*.99);
 return float4(c*cover*saturate(core+lobe+.72*haze+spark) ,cover*saturate(core+.44*lobe+.21*haze));
}
