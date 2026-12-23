
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};

OutV vs_main(InV v){
 OutV o;
 float4 p=mul(modelView,float4(v.pos,1.));
 float unit=length(mul(modelView,float4(0.,1.,0.,0.)).xyz);
 float k=v.n.z;
 float t=60.*timing.x;
 float hot=exp(-.34*(t-45.1)*(t-45.1));
 float fade=smoothstep(.0,2.,t)*(1.-smoothstep(55.5,57.,t));
 float intensity=v.n.y*fade;
 float radius=v.n.x;
 if(k<.5){ intensity*=hot*1.15; radius*=.78+.22*hot; }
 else if(k<1.5)intensity*=.43+.36*exp(-.1*abs(20.-t));
 else if(k<2.5)intensity*=smoothstep(13.,17.,t);
 else if(k<3.5){
  float sweep=smoothstep(44.,55.3,t);
  p=mul(modelView,float4(0.,0.,157.-132.*sweep,1.));
  intensity*=smoothstep(45.,47.,t)*(1.-smoothstep(53.,55.,t));
  radius*=1.-.47*sweep;
 }
 else if(k<5.5)intensity*=.66+.18*cos(5.*timing.x+.14*v.pos.z);
 else if(k<6.5)intensity*=smoothstep(53.5,55.5,t);
 else intensity*=.28+.72*exp(-.033*(t-16.)*(t-16.));
 p.xy+=unit*v.uv*radius;
 p.z+=unit*min(2.7,v.n.x*.46);
 o.pos=mul(projection,p);o.uv=v.uv;o.data=float2(k,intensity);return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float k=i.data.x;
 float2 q=i.uv;
 float r=length(q);
 float falloff=1.-smoothstep(.62,1.,r);
 float3 c=tint.rgb;
 if(c.r>.94 && c.g>.25)c=float3(1.,.47,.71);
 else if(c.g<.05)c=float3(1.,.15,.08);
 else if(c.g<.35)c=float3(.70,.015,.96);
 float3 core=lerp(c,1.,c.g<.05?.23:.87);
 float power=exp(-4.3*r);
 if(k<.5){
  float ray=exp(-72.*abs(q.x-q.y*.98))*saturate(1.-r);
  power=1.94*exp(-29.*r*r)+3.5*ray;
  c=lerp(c,core,saturate(power));
 }else if(k<1.5){
  power=exp(-4.*r);
 }else if(k<2.5){
  float2 m=abs(float2(q.x+.19*q.y,q.y-.19*q.x));
  float star=1.-smoothstep(.33,.61,pow(sqrt(m.x)+sqrt(m.y),2.));
  power=star+.36*exp(-4.*r);c=lerp(c,core,star);
 }else if(k<3.5){
  power=1.3*exp(-9.*r)+.60*exp(-4.2*r*r);c=lerp(c,core,saturate(power));
 }else if(k>=6.5){
  float body=exp(-r*4.3);power=body*(.48+.98*exp(-.048*(timing.x*60.-15.)*(timing.x*60.-15.))); c=lerp(c,core,power);
 }else if(k>=5.5){
  power=exp(-3.5*r*r);c+=.35;
 }
 return float4(c,saturate(power*i.data.y*falloff)*tint.a*timing.z);
}
