cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float3 N:TEXCOORD1;float3 P:TEXCOORD2;};


OutV vs_main(InV v){
 OutV o;float k=v.pos.x,t=timing.x;
 float r=frac(sin(k*24.67)*773.1);
 bool eject=t<1.5;
 float age=t-(eject?1.02:1.81)-r*.092;
 float u=saturate(age/(eject?.44:.32));
 float h=eject?u:1-u;
 float a=k*2.4+u*2;
 float rad=h*(3+frac(k*.413)*8);
 float3 q=float3(26+rad*cos(a),3+rad*.65,8+rad*sin(a)-h*(6+11*r));
 float sz=.32+r*.65;
 float opacity=step(0,age)*sin(u*3.14159);
 if(k<1){q=float3(27,3,10);sz=7;opacity=1-smoothstep(0,.18,abs(t-2.15));}
 float4 p=mul(modelView,float4(q.yzx,1));
 p.xy+=v.uv*sz*length(modelView[0].xyz);
 o.pos=mul(projection,p);o.P=float3(k,r,opacity);o.N=v.n;o.uv=v.uv;return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float f=saturate(1-length(i.uv));
 return float4(float3(.1,.93,1)*f*f*i.P.z*(i.P.x<1?.85:3),1);
}