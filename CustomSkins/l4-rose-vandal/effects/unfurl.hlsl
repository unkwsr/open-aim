cbuffer Frame : register(b0) {float4x4 projection,modelView,normalView; float4 tint,timing;};
struct V {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P {float4 screen:SV_POSITION;float3 p:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 view:TEXCOORD3;float aux:TEXCOORD4;};
P vs_main(V v){
 P o;float t=timing.x,u=timing.y;float3 p=v.p; o.aux=1.;
 

 // Each stem has a distinct travel time and an authored longitudinal UV.
 float shell=floor(v.uv.x*.1+.01); float branch=v.uv.x-shell*10.;
 float start=branch<.5?.337:branch<1.5?.15:branch<2.5?0.:branch<3.5?.312:.426;
 float rate=branch<.5?287.:branch<1.5?254.:branch<2.5?169.:branch<3.5?195.:144.;
 float reach=(t-start)*rate-5.;
 if(branch>1.5 && branch<2.5){
    reach=lerp(-.6+118.*t,11.+111.*(t-.1),smoothstep(.085,.134,t));
    reach+=14.*smoothstep(.247,.412,t)-4.6*smoothstep(.105,.165,t)*(1.-smoothstep(.20,.31,t));
 }
 float h=87.-v.uv.y*130.;
 float life=1.-smoothstep(.46,.74,t);
 float head=min(reach-h, (t-start)*240.+2.);
 if(branch>1.5 && branch<2.5)head=min(head,h+17.+90.*smoothstep(.16,.46,t));
 float pulse=sin(.15*h+branch*2.7+t*6.);
 p.xy+=life*float2(.36*pulse,.44*cos(.1*h+branch+t*4.8));
 if(branch>3.5) head=min(head,15.-h);
 p.z*=.974;
 p.z-=3.4*smoothstep(.17,.29,t)*(1.-smoothstep(.53,.7,t));
 p.y-=max(-h,0.)*.07*(1.-smoothstep(.03,.20,t));
 p.xy+=v.n.xy*shell*(.36+.17*pulse)+float2(.16*sin(h*.55+t*14.),.19*cos(h*.5-t*8.))*shell;
 p-=v.n*(.077+.107*(1.-smoothstep(.0,5.,head)));
 o.aux=head;
 o.view=mul(modelView,float4(p,1)).xyz;
 o.screen=mul(projection,float4(o.view,1));o.p=p;
 o.n=mul((float3x3)normalView,v.n);o.uv=v.uv;return o;
}
float4 ps_main(P i):SV_TARGET{
 float t=timing.x,u=timing.y;
 float3 p=i.p, dye=tint.rgb;
 float rim=1.-saturate(abs(dot(normalize(i.n),normalize(i.view))));
 float wave=.5+.5*sin(p.z*.37+p.y*.45+sin(p.x*.6+t*4.)-t*6.);
 

 clip(i.aux);
 float along=saturate((p.z+10.)/95.);
 float front=.579+.10*along;
 float a=1.-smoothstep(front-.044,front+.036,t);
 if(i.uv.x>9.){
   float density=i.uv.x>19.?.058:.133;
   return float4(.008,.001,.016,a*density*(.43+.78*wave)*smoothstep(0.,4.,i.aux));
 }
 float other=step(.32,max(dye.g,dye.b));
 float3 accent=lerp(dye,dye+.13*float3(1.,.84,.82),other);
 float crest=exp2(-max(i.aux,0.)*.135)*(1.-.93*step(3.5,i.uv.x));
 a*=1.-step(3.5,i.uv.x)*smoothstep(5.,15.,p.z);
 float edge=pow(abs(rim),2.1);
 float value=.028+.086*wave+.46*edge+.066*along*along+.48*crest;
 float3 ink=float3(.012,.002,.064)*(1.-.83*step(.4,dye.g))+accent*(value+other*(edge*.51+crest*.40));
 return float4(ink,a);

}
