cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float3 N:TEXCOORD1;float3 P:TEXCOORD2;};
OutV vs_main(InV v){OutV o;float sn,cs;sincos(timing.x*1.8,sn,cs);float2x2 rot=float2x2(cs,-sn,sn,cs);v.pos.yz=mul(rot,v.pos.yz);v.n.yz=mul(rot,v.n.yz);float3 q=float3(27.4,0,10.047)+2.1*v.pos;float4 p=mul(modelView,float4(q-float3(22.959,0,5.315),1));o.pos=mul(projection,p);o.P=p.xyz;o.N=mul((float3x3)normalView,v.n);o.uv=v.uv;return o;}
float4 ps_main(OutV i):SV_TARGET{
float f=dot(normalize(i.N),normalize(-i.P));clip(f);
float3 u=float3(i.uv,1-i.uv.x-i.uv.y);u/=max(fwidth(u),0.001);
float a=smoothstep(0,.62,min(min(u.x,u.y),u.z));
return float4(lerp(float3(.07,.43,.9),lerp(float3(.02,.52,1),float3(.96,1,1),saturate(f*1.5+.07*sin(timing.x*3))),a),1);}