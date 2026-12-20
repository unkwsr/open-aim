#define SPARKLES 1
#ifdef STARDUST
#define SPARKLES 1
#endif
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct Vin{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct Vout{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};
Vout vs_main(Vin i){
 Vout o;float t=timing.x,u=i.uv.x,w=i.uv.y,id=i.n.x;
 float4 head=mul(modelView,float4(0.,52.43,-9.48,1.));
 float3 dir=mul((float3x3)modelView,float3(0.,0.,-1.));
 float unit=length(dir);
 float2 forward=normalize(dir.xy+1.e-9),across=float2(-forward.y,forward.x);
 float4 q=head;
 o.uv=i.uv;o.data=float2(1.,id);
 #ifdef SPARKLES
 float seed=frac(id*.61803);
 float age=frac(t*(.89+.55*seed)+id*.384);
 #ifdef STARDUST
 age=frac(seed+1.63*t);
 id+=1.;
 #endif
 float2 xy=float2(2.*u-1.,w);
 float r=.27+.57*frac(4.36*id);
 float angle=id*2.4+t*(seed-.5)*4.;
 float2 right=float2(cos(angle),sin(angle));
 #ifdef STARDUST
 q.xyz+=dir*(12.+age*93.*smoothstep(0.,.14,t));
 q.xy+=unit*across*(4.*sin(id*3.2+t*5.));
 #else
 q.xyz+=dir*(1.+age*23.);
 #endif
 q.xy+=unit*(across*(sin(7.4*id+age*2.)*(1.6+age*3.2))+float2(0,-age*age*2.6));
 if(id<.5){q=head;q.xyz+=dir*.48;r=5.6;age=.5;}
 q.xy+=unit*r*(xy.x*right+xy.y*float2(-right.y,right.x));
 o.uv=xy;o.data.x=age;
 #else
 float len=22.,width=3.4;
 #ifdef RUSH
 float burst=smoothstep(0.,.17,t)*(1.-smoothstep(.31,.58,t));
 len+=burst*88.;width+=burst*1.7;
 o.data.x=burst;
 #endif
 q.xyz+=dir*(.14+u*len);
 q.xy+=unit*across*(w*width*(.7+.47*u)+u*(.55*sin(6.*u-5.*t)-.68*u));
 #endif
 o.p=mul(projection,q);return o;
}
float3 rainbow(float v){
 float3 c=lerp(float3(1,.28,.54),float3(1,.85,.17),smoothstep(.05,.28,v));
 c=lerp(c,float3(.36,1,.48),smoothstep(.3,.47,v));
 c=lerp(c,float3(.26,.82,1),smoothstep(.49,.65,v));
 return lerp(c,float3(.83,.41,1),smoothstep(.66,.93,v));
}
float4 ps_main(Vout i):SV_TARGET{
 float2 p=i.uv;float t=timing.x;
 #ifdef SPARKLES
 float a=i.data.x,id=i.data.y,r=length(p);
 if(id<.5)return float4(1.,.53,1.,.78*exp(-4.4*r*r)+.26*exp(-17.*r*r));
 float theta=atan2(p.x,p.y);
 float d=r*(1.32+.44*cos(5.*theta));
 float alpha=(1.-smoothstep(.73,.9,d))*smoothstep(0.,.12,a)*(1.-smoothstep(.53,1.,a));
 return float4(lerp(rainbow(frac(id*.414)),1.,.26),alpha*timing.z);
 #else
 float u=p.x,w=p.y;
 float a=(1.-smoothstep(.6,1.,abs(w)))*(1.-smoothstep(.09,1.,u));
 float3 c=lerp(float3(1.,.81,1.),rainbow(.5+.57*w),smoothstep(.0,.18,u));
 return float4(c,a*.85*timing.z*i.data.x);
 #endif
}
