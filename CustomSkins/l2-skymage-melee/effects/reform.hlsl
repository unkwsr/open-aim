
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};

OutV vs_main(InV v){
 OutV o;
 float4 p=mul(modelView,float4(v.pos,1.));
 p.z+=length(mul(modelView,float4(0.,1.,0.,0.)).xyz)*.08;
 o.pos=mul(projection,p);
 o.uv=v.pos.xz;o.data=v.pos.yz;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float f=timing.x*60.;
 float age=f<97.8?f-86.:(f<119.?f-98.:f-124.);
 float amp=smoothstep(-1.,1.4,age)*(1.-smoothstep(9.,16.,age));
 float z=i.uv.y;
 float mask=.52+.43*exp(-abs(i.data.x)*1.7)+.47*exp(-abs(z-age*3.4)*.16);
 return float4(tint.rgb+.2,amp*mask*timing.z);
}
