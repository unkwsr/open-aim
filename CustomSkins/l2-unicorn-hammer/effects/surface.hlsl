
float4 skinShade(Pixel i,float4 base){
 float3 p=i.localPos;float t=viewTime.x;
 float3 c=base.rgb;
 float edge=pow(1.-saturate(abs(dot(normalize(i.n),normalize(i.p)))),3.);
 float nozzle=1.-smoothstep(1.65,4.4,length(p-float3(-9.5,0.,52.55)));
 float gleam=pow(saturate(dot(normalize(i.n),normalize(float3(-.38,.69,.65)))),26.);
 float stars=smoothstep(.56,.91,max(c.g,c.r))*smoothstep(.48,.79,c.b);
 c=c*1.12+.025+.09*edge+.12*gleam;
 c+=stars*float3(.19,.24,.29)*(.84+.16*sin(5.*t+p.z));
 c+=float3(.57,.17,.91)*nozzle*(.88+.12*sin(7.*t));
 float mask=glowMap.Sample(materialSampler,i.uv).g;
 float3 luminous=lerp(float3(1.,.48,.98),float3(.45,.94,1.),smoothstep(37.,42.,p.z));
 c=lerp(c,luminous,saturate(mask*1.3));
 return float4(c,base.a);
}
