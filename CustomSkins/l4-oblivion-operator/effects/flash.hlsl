float4 skinFlash(float2 q){
 float t=params.x;
 float2 axis=normalize(float2(-1,.46));
 float x=dot(q,axis),y=dot(q,float2(axis.y,-axis.x));
 float r=length(q);
 float core=exp(-r*r/255);
 float ax=(x-25-35*t)/42;float jet=exp(-ax*ax-y*y/108)*smoothstep(-10,8,x);
 float rim=exp(-abs(length(q/float2(.68,1))-9-19*t)*.5);
 float halo=exp(-r*r/1100);
 float3 rgb=float3(.02,.94,1)*(halo*.55+rim*.85+jet*1.65)+float3(.68,1,1)*(core+jet*.66);
 return float4(rgb,0)*(1-smoothstep(.17,1,t));}