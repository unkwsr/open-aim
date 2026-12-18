cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float3 N:TEXCOORD1;float3 P:TEXCOORD2;};

OutV vs_main(InV v){
 OutV o;float k=v.pos.x,t=timing.x;
 float r=frac(sin(k*24.67)*773.1),a=k*2.4+t*15;
 float u=saturate(t/.16),d=k<1?0:k<20?(k-1)/19: r;
 float radius=k<1?0:k<20?1.7*d: (1+frac(k*.413)*12)*sqrt(t*4);
 float3 q=float3(133.3+d*(16+23*u),radius*cos(a),12.65+radius*sin(a));
 float4 p=mul(modelView,float4(q.yzx,1));
 float sz=k<1?10:k<20?(4.4-2*d)*(1-.54*u):.18+r*.57;
 p.xy+=v.uv*sz*length(modelView[0].xyz);
 o.pos=mul(projection,p);o.P=float3(k,r,d);o.N=v.n;o.uv=v.uv;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float t=timing.x,k=i.P.x,d=i.P.z;
 float f=saturate(1-length(i.uv));
 float fade=1-smoothstep(.025,k<1?.13:k<20?.16:.17+.1*i.P.y,t);
 float glow=k<1?f*f*1.6:k<20?f*f*(1-.65*d)*.57:f*2;
 return float4(lerp(float3(.005,.48,1),float3(.43,1,1),f*f)*glow*fade,1);
}