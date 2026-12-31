#define INSPECT 1
cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InputV {float3 p:POSITION; float3 mask:NORMAL; float2 uv:TEXCOORD0;};
struct OutputV {float4 p:SV_POSITION; float3 mask:TEXCOORD0; float2 uv:TEXCOORD1;};
OutputV vs_main(InputV i){
 OutputV o;
 o.p=mul(projection,mul(modelView,float4(i.p,1)));
 o.mask=i.mask;
 o.uv=i.uv;
 return o;
}
float4 ps_main(OutputV i):SV_TARGET {
 float t=timing.x;
 float age=t-.21;
#ifdef INSPECT
 age=fmod(max(0,t-43./60.),2.2)-.72;
#endif
#ifdef EQUIP
 age=t-.31;
#endif
 float fade=saturate(1.-abs(age)*4.8);
 float pulse=saturate(1.-abs(i.uv.x-.5-age*3.6)*1.95);
 float mask=dot(i.mask,float3(.48,.35,.17));
 float3 rgb=pow(max(.0001,tint.rgb),.455);
 return float4(rgb*mask*(.28+1.05*pulse)*fade*timing.z,1);
}
