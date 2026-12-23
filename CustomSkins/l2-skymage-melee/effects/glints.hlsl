
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float2 data:TEXCOORD1;};

OutV vs_main(InV v){
 OutV o;
 float k=v.pos.x;
 float seed=frac(k*.618034+.137);
 float age=frac(timing.x*(.57+.54*seed)+frac(k*.3187));
 float z=lerp(12.,42.,frac(k*.754877+age*.17));
 float x=7.98-.0061*(z-21.)*(z-21.)-.0104*pow(max(0.,z-23.),2.);
 float3 local=float3(x+.55+2.4*age,1.22*sin(6.28*seed),z);
 float sparkle=sin(3.141593*age);
 float size=(.28+.52*seed)*sparkle;
 if(k<2.){
   z=k<.5?41.95:-15.7;
   local=float3(k<.5?.74:3.68,0.,z);
   sparkle=pow(saturate(.5+.5*cos(3.1*timing.x+2.71*k)),7.);
   size=1.88+sparkle*1.68;
 }
 float4 p=mul(modelView,float4(local,1.));
 float unit=length(mul(modelView,float4(0.,1.,0.,0.)).xyz);
 p.xy+=v.uv*unit*size;
 p.z+=unit*(k<2.?1.5:.35);
 o.pos=mul(projection,p);
 o.uv=v.uv;o.data=float2(sparkle,k);return o;
}
float4 ps_main(OutV i):SV_TARGET{
 float2 q=abs(i.uv);
 float r=length(q);
 float h=exp(-5.4*r);
 float filament=exp(-37.*min(q.x,q.y))*pow(saturate(1.-r),2.);
 float flicker=i.data.y<2.?i.data.x:pow(saturate(i.data.x),4.);
 return float4(tint.rgb+.53,(h+.76*filament)*flicker*tint.a*timing.z);
}
