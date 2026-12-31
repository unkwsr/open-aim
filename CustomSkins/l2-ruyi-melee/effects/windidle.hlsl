cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InV {float3 p:POSITION; float3 info:NORMAL; float2 uv:TEXCOORD0;};
struct OutV {float4 p:SV_POSITION; float2 uv:TEXCOORD0; float2 phase:TEXCOORD1;};
OutV vs_main(InV i){
    OutV o;
    float t=timing.x;
    float u=i.uv.x;
    float spin=i.info.y*2.0943951;
    float angle=spin+u*7.9-10.*t+.37*sin(12.*u+4.*t);
    float radius=3.36+(.48+1.55*sin(3.14159*u))*0.28+.28*sin(16.*u-7.*t)+i.uv.y*.7;
    float3 pos=float3(radius*cos(angle),radius*sin(angle),i.p.z);
    o.p=mul(projection,mul(modelView,float4(pos,1)));
    o.uv=i.uv;
    o.phase=float2(spin,t);
    return o;
}
float4 ps_main(OutV i):SV_TARGET{
    float u=i.uv.x;
    float v=abs(i.uv.y);
    float wave=.52+.48*cos(8.*u-i.phase.y*9.+i.phase.x);
    float edge=smoothstep(.0,.11,u)*(1.-smoothstep(.88,1.,u));
    float glow=exp(-2.2*v)*.55+exp(-12.*v)*.84;
    float3 rgb=pow(max(tint.rgb,.0001),.455);
    return float4(lerp(rgb,1.,.32*exp(-7.*v))*glow*edge*(.23+.77*wave)*timing.z*0.28,1.);
}
