// Sculta torus. Orient its XZ plane around the front shards in the Root frame.
cbuffer Frame : register(b0) {
 float4x4 projection, modelView, normalView;
 float4 tint, timing;
};
struct Input {float3 pos:POSITION; float3 normal:NORMAL; float2 uv:TEXCOORD0;};
struct Pixel {float4 pos:SV_POSITION; float3 view:TEXCOORD0; float3 n:TEXCOORD1; float2 clock:TEXCOORD2;};
Pixel vs_main(Input v){
 Pixel p;
 float t=timing.x;
 float2 a=normalize(v.pos.xz);
 float size=.73+.26*smoothstep(.01,.32,t)-.15*smoothstep(1.39,1.65,t);
 float3 q=float3(v.pos.x*size,8.93+v.pos.z*size,-(66.6+v.pos.y+1.25*sin(4.2*t)+.43*a.x));
 float4 view=mul(modelView,float4(q,1));
 p.pos=mul(projection,view);
 p.view=view.xyz;
 p.n=mul((float3x3)normalView,v.normal.xzy*float3(1.,1.,-1.));
 p.clock=a;
 return p;
}
float4 ps_main(Pixel p):SV_TARGET {
 float t=timing.x;
 float s=atan2(p.clock.y,p.clock.x);
 float twirl=.5+.5*cos(3.*s+7.6*t);
 float sparkle=pow(twirl,7.);
 float grazing=1.-abs(dot(normalize(-p.view),normalize(p.n)));
 float intensity=.51+.38*twirl+.25*grazing;
 return float4(tint.rgb*intensity+.38*sparkle,timing.z*(.58+.37*twirl)*tint.a);
}
