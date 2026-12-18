// Soulstealer. The host supplies a shot-stable seed and a normalized clock.
// Output is premultiplied display color, including a dark central silhouette.
float soulFall(float2 v){return exp2(-dot(v,v));}
float4 skinFlash(float2 q){
 float t=params.x, ads=params.y, seed=params.z;
 float2 p=q;
 float side=lerp(-p.x,abs(p.x)-34.,ads);
 float reach=lerp(1.,.37,smoothstep(.20,.93,t))*(1.+.075*seed);
 float x=side/reach, y=(p.y+x*(.026+.047*seed))/lerp(1.,.65,smoothstep(.34,.97,t));
 float2 st=float2(x*.0029-.17*t,y*.0061)+float2(.28+.105*seed,.48);
 float2 n=image.SampleLevel(imageSampler,st,0).rg-.5;
 y+=n.r*15.+3.2*sin(x*.052+seed*4.-t*5.);
 float u=x+n.g*22.;
 float grain=image.SampleLevel(imageSampler,st*1.52+float2(-.17,.07),0).r-.5;
 float strength=(1.-smoothstep(.22,.96,t));
 float cloud=soulFall(float2((u-47.)/109.,y/56.))*(.77+.57*n.r+.18*grain);
 float plume=soulFall(float2((u-80.)/87.,y/23.))*(.84+.53*n.g);
 float outer=cloud*.74+.44*plume;
 float spike=abs(y)*(.92+.1*seed)+max(0.,u)*.15;
 float blade=1.-smoothstep(13.,27.,spike+8.*n.g+4.*grain);
 float forks=1.-smoothstep(3.,16.,abs(abs(y)-.32*u-4.*seed)+max(u-47.,0.)*.46+n.r*9.+grain*3.);
 float star=1.-smoothstep(5.,18.,abs(u-13.+y*.29)+abs(y)*.29);
 float core=max(blade,max(forks,star*.87))*(1.-smoothstep(.12,.89,t));
 float trim=saturate(.79*outer+.45*plume);
 float alpha=saturate(trim+core);
 float3 halo=float3(.62,.013,.065);
 float3 heart=float3(.041,.002,.014);
 float3 rgb=lerp(halo*(.56*cloud+.60*plume),heart,core);
 float gate=lerp(smoothstep(-31.,9.,side),smoothstep(35.,67.,abs(q.x))*.64,ads);
 float2 edge=abs(q)/lerp(float2(257.,133.),float2(280.,132.),ads);
 gate*=(1.-smoothstep(.78,1.,max(edge.x,edge.y)))*strength;
 return float4(rgb,alpha)*gate;
}
