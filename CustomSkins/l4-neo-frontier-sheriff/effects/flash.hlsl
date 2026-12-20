static const float3 neon=float3(0.12,1.0,0.21), heat=float3(1.0,0.125,0.21);
float4 skinFlash(float2 q){
 float t=params.x;
 float a=1.-smoothstep(.47,1.,t);
 float angle=params.z*.065;
 q=float2(q.x+angle*q.y,q.y-angle*q.x);
 float2 p=q/(1.04-.32*t);
 float d=length(p);
 float2 b=abs(p);
 float3 hue=lerp(heat,float3(1.,.52,.12),.32*t);
 float vertical=exp(-b.x/(2.5+11.*saturate(1.-b.y/96.)))*exp(-b.y*.009);
 float crossRay=exp(-b.y*.163-b.x*.037);
 float diag=exp(-abs(b.y-b.x)*.37-d*.062);
 float haze=exp(-d*.047);
 float f=vertical*1.58+crossRay*1.13+diag+2.4*exp(-d*d*.0025);
 float core=smoothstep(.78,1.96,f);
 float3 radiance=lerp(hue,float3(1.,.98,.91),core)*saturate(f+.42*haze);
 float edge=1.-smoothstep(.67,1.,max(b.x/91.,b.y/136.));
 return float4(radiance,saturate(f+.28*haze))*edge*a;
}
