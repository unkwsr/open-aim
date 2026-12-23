
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};

OutV vs_main(InV v){
 OutV o; float t=timing.x;
 float3 p=v.pos;
 p.y*=1.09;
 p.x+=.35*sin(.29*p.z-3.*t)*saturate((p.z-10.)/34.)*0.;
 float4 q=mul(modelView,float4(p,1.));q.z+=.015;
 o.pos=mul(projection,q);o.uv=v.uv;o.data=p.xz;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float t=timing.x;float z=i.data.y;
 float fade=smoothstep(3.,16.,z)*(1.-smoothstep(40.,46.,z));
 float a=.5+.5*sin(.25*z-3.3*t);
 float s=sin(3.141593*saturate(i.uv.y));
 float edge=pow(saturate(1.-abs(i.uv.y-.43-.13*sin(z*.22-2.*t))*15.),2.);
 float flow=pow(saturate(cos(.31*z-t*3.+i.uv.y*5.)),6.);
 return float4(tint.rgb+flow*.25,fade*(.12+.13*a+.55*flow+.68*edge)*s*tint.a*timing.z);
}
