
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};

OutV vs_main(InV v){
 OutV o;
 float4 p=mul(modelView,float4(v.pos,1.));
 float unit=length(mul(modelView,float4(0.,1.,0.,0.)).xyz);
 float phase=timing.x*2.094395+v.n.z;
 float pulse=1.+.25*cos(phase);
 p.xy+=unit*v.uv*v.n.x*pulse;
 p.z+=unit*min(2.4,v.n.x*.42);
 o.pos=mul(projection,p);
 o.uv=v.uv;
 o.data=float2(v.n.y*pulse*(.61+.87*pow(saturate(.5+.5*cos(.22*v.pos.z-3.7*timing.x)),4.)),v.n.z);return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float r=length(i.uv);
 float f=exp(-4.5*r)*saturate(2.-2.*r);
 float3 color=tint.rgb*tint.rgb*float3(.74,.51,1.)+.12*saturate(1.-10.*r);
 return float4(color,f*i.data.x*timing.z*tint.a);
}
