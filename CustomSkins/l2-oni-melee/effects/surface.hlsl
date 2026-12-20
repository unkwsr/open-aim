float4 skinShade(Pixel i,float4 base){
 float3 p=i.localPos;
 float t=viewTime.x;
 float age=skinTimes.z;
 float slash=smoothstep(.04,.155,age)*(1.-smoothstep(.29,.49,age));
 float equip=smoothstep(.23,.48,skinTimes.x)*(1.-smoothstep(.66,.96,skinTimes.x));
 float show=smoothstep(.16,.46,skinState.y)*(1.-smoothstep(2.4,2.87,skinState.y));
 float3 mint=float3(.055,1.,.42);
 float3 N=normalize(i.n),V=normalize(-i.p);
 float edge=pow(saturate(1.-abs(dot(N,V))),2.);
 if(skinState.x<1.5){
  float k=saturate((abs(p.x)-3.2)/4.);
  return float4(lerp(float3(.025,.7,.48),float3(1.,1.,.48),k)+.24*slash,1.);
 }
 float3 color=base.rgb*1.25;
 float radiance=exp(-.092*dot(float3(abs(p.x)-6.,p.y+8.2,p.z),float3(abs(p.x)-6.,p.y+8.2,p.z)));
 color+=radiance*float3(.1,.38,.145)*(.6+.08*sin(5.*t)+slash);
 float blade=smoothstep(10.5,13.,p.z);
 if(blade>0.){
  float3 L=normalize(i.localNrm);
  float side=saturate(abs(L.x)*.67+L.y*.37);
  float glint=pow(saturate(abs(dot(N,normalize(V+float3(.34,.78,.22))))),16.);
  float3 metal=lerp(float3(.025,.023,.108),float3(.425,.295,.56),side*side);
  metal+=float3(.17,.119,.24)*pow(saturate(1.-abs(dot(L,float3(0,1,0))-.46)),6.);
  metal+=glint*float3(.81,.69,1.)+.13*base.rgb;
  float shine=.72*pow(edge,1.7)+.23*pow(saturate(abs(L.x)),12.)+.018;
  metal=lerp(metal,float3(.002,.061,.051)+.09*metal,show*.94);
  metal+=mint*(shine*(1.15+show*.25)+float3(.09,.82,.56)*slash+.105*equip);
  color=lerp(color,metal,blade);
 }else{
  float red=smoothstep(.055,.26,base.r-base.g);
  color+=red*float3(.082,.012,.014);
  color+=mint*edge*.14*smoothstep(5.,9.,abs(p.x));
 }
 return float4(color,1.);
}