#define SWING 1
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;};
OutV vs_main(InV v){
 OutV o; float u=v.uv.x,w=v.uv.y;
 float4 p;
 #ifdef LINK
 float a=u*.604;
 float r=19.+4.*w;
 p=mul(modelView,float4(r*cos(a)-18.,r*sin(a),0.,1.));
 #elif defined(SWING)
 float a=u*(.45+1.14*smoothstep(.012,.195,timing.x));
 float r=36.+w*(1.-u*.76)*10.;
 p=mul(modelView,float4(r*cos(a)-18.,-r*sin(a),-u*8.,1.));
 #else
 float4 center=mul(modelView,float4(10.,0.,0.,1.));
 float3 axis=mul((float3x3)modelView,float3(1,0,0));
 float2 dir=normalize(axis.xy+float2(.000001,0));
 p=center;
 p.xy+=length(axis)*(dir*((u-.5)*36.)+float2(-dir.y,dir.x)*w*9.);
 p.z+=length(axis)*2.4;
 #endif
 o.pos=mul(projection,p);o.uv=v.uv;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float u=i.uv.x,w=i.uv.y;
 #ifdef LINK
 float pulse=.6+.4*cos(6.*u-8.*timing.x);
 float a=(.26+.16*pulse)*exp(-3.8*w*w)+.34*exp(-38.*abs(w-.12*sin(3.*u+4.*timing.x)));
 #elif defined(SWING)
 float fall=(1.-u)*(1.-smoothstep(.67,1.,abs(w)));
 float wire=exp(-95.*abs(w-.61+.1*u))+.6*exp(-62.*abs(w+.34-.21*u));
 float a=fall*(.195+.65*wire+.077*cos(12.*w+u*3.));
 #else
 float a=.128*exp(-4.4*w*w-15.*(u-.44)*(u-.44))*(1.-smoothstep(.77,1.,abs(w)))*(.9+.1*sin(4.*timing.x));
 #endif
 return float4(tint.rgb,timing.z*tint.a*a);
}