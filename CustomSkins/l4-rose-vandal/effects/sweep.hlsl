cbuffer Frame : register(b0) {float4x4 projection,modelView,normalView; float4 tint,timing;};
struct V {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P {float4 screen:SV_POSITION;float3 p:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 view:TEXCOORD3;float aux:TEXCOORD4;};
P vs_main(V v){
 P o;float t=timing.x,u=timing.y;float3 p=v.p; o.aux=1.;
 
 float k=sin(v.uv.x*3.14159);
 p.xy+=float2(.28*sin(t*4.+p.z*.6),.23*cos(t*3.8+p.z*.34))*k;

 o.view=mul(modelView,float4(p,1)).xyz;
 o.screen=mul(projection,float4(o.view,1));o.p=p;
 o.n=mul((float3x3)normalView,v.n);o.uv=v.uv;return o;
}
float4 ps_main(P i):SV_TARGET{
 float t=timing.x,u=timing.y;
 float3 p=i.p, dye=tint.rgb;
 float rim=1.-saturate(abs(dot(normalize(i.n),normalize(i.view))));
 float wave=.5+.5*sin(p.z*.37+p.y*.45+sin(p.x*.6+t*4.)-t*6.);
 
 float l=i.uv.x,h=i.uv.y;
 float edge=sin(3.14159*saturate(h));
 float flow=sin(10.*l-3.*t+.9*sin(5.*h+t)+p.z*.18);
 float band=h-.52+.1*flow;
 float taper=sin(3.14159*saturate(l));
 float core=exp2(-15.*band*band);
 float glint=exp2(-520.*(band+.12)*(band+.12));
 float a=saturate(edge*edge*taper*2.5);
 float head=sin(l*6.28-t*3.7+2.*sin(3.*l+h)+1.4*wave);
 a*=(.22+.71*smoothstep(-.72,.83,head))*(.54+.41*core);
 
 float3 ink=dye*(.06+(.56+.16*flow+.27*max(dye.g,dye.b))*core+.27*glint)+float3(.014,.001,.028);
 
 float shroud=sin(27.*l+4.*sin(h*5.+t*4.)-8.*t);
 float vein=exp2(-320.*(band-.13)*(band-.13));
 float cut=smoothstep(-.7,.74,shroud);
 float mask=saturate(taper*edge*edge*1.4);
 float3 shadow=float3(.015,.004,.021)+dye*.05;
 return float4(lerp(shadow,ink,cut*.13),mask*(.021+.061*cut+.033*vein)*timing.z);

}
