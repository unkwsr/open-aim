#define CYRAX_FLASH 1
// Cyrax: refractive star, in 1080p display units at the animated socket.
// Signed distances are negative inside. The native pass uses premultiplied alpha.
#if CYRAX_FLASH == 1
static const float3 heart=float3(1.,.018,.045),stroke=float3(.063,.008,.034),mist=float3(.35,.009,.048);
#elif CYRAX_FLASH == 2
static const float3 heart=float3(1.,.69,.333),stroke=float3(.16,.061,.052),mist=float3(.94,.49,.24);
#elif CYRAX_FLASH == 3
static const float3 heart=float3(1.,.377,1.),stroke=float3(.184,.056,.325),mist=float3(.735,.159,.98);
#else
static const float3 heart=float3(.04,.037,.059),stroke=float3(.994,.993,1.),mist=float3(.826,.832,.90);
#endif

float shardD(float2 p,float2 axis,float len,float width){
 float2 u=float2(dot(p,axis),dot(p,float2(-axis.y,axis.x)));
 float w=saturate(1.-u.x/len);
 return max(max(-u.x,u.x-len),abs(u.y)-width*w*(.57+.43*w));
}
float4 skinFlash(float2 q){
 float t=params.x,seed=params.z;
 bool ads=params.y>.5;
 float late=smoothstep(.18,1.,t);
 float reach=1.-.75*late;
 float opacity=1.-smoothstep(.58,.996,t);
 float2 uv=q*float2(.0013,.0027)+float2(.5+.06*seed,.52-.097*t);
 float2 grain=image.SampleLevel(imageSampler,uv,0).rg-.5;
 float dist,light,haze;
 if(ads){
  // Two thin lateral fans emerge from behind the housing.
  float x=abs(q.x),u=(x-82.)/(reach*(1.+.09*seed));
  float y=(q.y+3.+.052*(x-94.)+sign(q.x)*.04*seed*x)/(1.-.54*late);
  float wing=abs(y)-max(0.,21.5-.066*u-.00092*max(0.,u-148.)*max(0.,u-148.));
  dist=max(wing,.46*(u-234.));
  dist=min(dist,shardD(float2(u-25.,y-9.),float2(.953,.303),66.,11.));
  dist=min(dist,shardD(float2(u-18.,-y-10.),float2(.93,.368),57.,12.));
  dist=max(dist,-u-42.);
  light=1.-smoothstep(19.,255.,u);
  haze=exp2(-.000047*u*u-.0018*y*y)*smoothstep(39.,82.,x);
 }else{
  float2 p=float2(-q.x-17.,q.y-3.);
  p.y+=p.x*(.042+.069*seed);
  p/=float2(reach*.92,.87-.57*late);
  float radius=length(p);
  dist=radius-21.;
  dist=min(dist,shardD(p,float2(1.,0.),97.+14.*seed,22.));
  dist=min(dist,shardD(p,float2(.638,.770),65.-10.*seed,18.));
  dist=min(dist,shardD(p,float2(-.31,.951),57.+10.*seed,22.));
  dist=min(dist,shardD(p,float2(.218,-.976),59.,19.));
  dist=min(dist,shardD(p,float2(-.795,-.606),53.,18.));
  dist=min(dist,shardD(p,float2(-.948,.317),42.,18.));
  light=1.-smoothstep(6.,93.,radius);
  haze=exp2(-dot(p,p)*.00053);
 }
 dist+=2.75*grain.r+1.1*grain.g;
 float rim=1.-smoothstep(.38,.96,t);
 float rimWidth=lerp(1.65,4.05,rim);
 float cut=1.-smoothstep(-3.1,3.5,dist);
 float outline=1.-smoothstep(.05,rimWidth+2.1,abs(dist));
 float bloom=exp2(-.128*abs(dist))*rim;
 float strength=light*(.87+.24*grain.r+.074*grain.g);
 float3 center=lerp(stroke,heart,.16+.84*strength);
 #if CYRAX_FLASH == 0
 center=lerp(float3(.43,.425,.458),heart,.15+.85*strength);
 #endif
 float3 color=lerp(center,stroke,outline*rim*.91);
 #if CYRAX_FLASH == 0
 if(ads)color=lerp(color,float3(.65,.64,.68),.57*(1.-light));
 #endif
 float fog=saturate((.56*haze+.32*bloom)*(.91+.45*grain.g));
 float alpha=saturate(.90*cut+.59*outline*rim);
 float3 rgb=color*alpha+mist*fog*(1.-alpha);
 float2 edge=abs(q)/(ads?float2(382.,97.):float2(184.,126.));
 float mask=(1.-smoothstep(.85,1.,max(edge.x,edge.y)))*opacity;
 if(ads) mask*=1.-smoothstep(265.,354.,abs(q.x));
 // Keep the burst clear of the sight center and let the front crystals show.
 if(ads) mask*=smoothstep(55.,76.,abs(q.x));
 else mask*=(1.-smoothstep(-14.,18.,q.x+.19*abs(q.y)))*(1.-.63*smoothstep(15.,52.,abs(q.y))*smoothstep(-44.,-9.,q.x));
 return float4(rgb,alpha+fog*(1.-alpha))*mask;
}
