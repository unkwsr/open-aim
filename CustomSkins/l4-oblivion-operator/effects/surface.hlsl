float4 skinShade(Pixel i,float4 base){
float l=skinState.x;float3 p=i.localPos;
if(l>2.5 && l<4.5 && p.x<40)discard;



float t=viewTime.x;
float shot=skinTimes.z<0?0:1-smoothstep(.02,.23,skinTimes.z);
float wave=0;
float3 ages=float3(skinTimes.x,skinState.y,skinTimes.y);
float3 phases=(ages-float3(.1,.32,2.03))*float3(1.36,.43,.93);
float3 dist=(p.x-16)/117-phases;
wave=dot(exp(-dist*dist*85)*step(0,ages),float3(1,1,1));
float pulse=.93+.07*sin(t*3)+wave*.42;
float3 delta=p-float3(27.4,0,10.047);
float d=dot(delta,delta);
if(l<1.5 || abs(l-6)<.1)return float4(lerp(float3(.49,.82,1),float3(.94,1,1),saturate(.42+wave+shot+.12*sin(t*4))),1);
base.rgb+=pulse*(1-.87*smoothstep(.92,1.12,skinTimes.y)*(1-smoothstep(1.86,2.14,skinTimes.y)))*float3(.055,.37,1)*(exp(-d*.055)+.21*exp(-d*.012));
base.rgb+=float3(.025,.42,.71)*(shot*exp(-abs(p.x-133)*.1)+wave*.18);
return base;}