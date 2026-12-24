cbuffer Frame : register(b0) {float4x4 projection,modelView,normalView; float4 tint,timing;};
struct V {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P {float4 screen:SV_POSITION;float3 p:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 view:TEXCOORD3;float aux:TEXCOORD4;};

P vs_main(V v){
 P o;
 float t=timing.x+.94;
 float s=v.uv.x,h=v.uv.y*2.-1.;
 float second=step(2.14,t);
 float phase=t-lerp(1.49,2.94,second);
 float side=1.-2.*v.p.x;
 float f=phase-.042*s+.016*side;
 float arc=saturate(abs(f)*3.66);
 float travel=1.-smoothstep(.076,.258,abs(phase));
 float ramp=smoothstep(.0,.48,s);
 float spread=lerp(.85,.65,second);
 float reach=lerp(47.,31.,v.p.x)*spread;
 float angle=lerp(.072,.66,second)+1.09*arc*arc+.072*sin(f*14.+s*4.);
 float3 base=mul(modelView,float4(3.1,10.6,28.,1.)).xyz;
 float width=(.084+.82*ramp)*(1.-smoothstep(.68,1.,s))*travel;
 float along=side*s*reach*travel;
 float bend=1.02*sin(s*5.4-phase*12.)*s+1.26*s*s;
 float2 dir=float2(cos(angle),-sin(angle));
 float2 up=float2(-dir.y,dir.x);
 float3 p=base;
 p.xy+=(dir*along+up*(h*width+bend))*abs(base.z)*.023;
 p.xy+=abs(base.z)*float2(.018+.221*second,.013+.028*second);
 p.z+=abs(base.z)*(.031+.133*second+.044*sin(s*4.+phase*9.));
 // Curve the outgoing half toward the eye as the hand turns.
 float lift=second*(1.-v.p.x)*smoothstep(.0,.25,s);
 p*=1.-.49*lift;
 o.screen=mul(projection,float4(p,1.));o.view=p;o.p=p;o.n=float3(0,1,0);o.uv=v.uv;o.aux=travel;return o;
}
float4 ps_main(P i):SV_TARGET{
 float s=i.uv.x,h=i.uv.y*2.-1.,t=timing.x;
 float3 dye=tint.rgb;
 float violet=step(.89,dye.b);
 float3 core=lerp(dye*1.18+float3(.09,.045,.084),float3(1.,.55,.92),violet);
 float edge=abs(h);
 float band=h+.32+.14*sin(5.*s-7.*t);
 float glow=exp2(-5.5*band*band)*(.73+.23*sin(s*7.-t*8.));
 float glint=exp2(-175.*(band+.25)*(band+.25));
 float3 body=dye*(.036+.093*glow)+core*((.39+.38*step(.28,max(dye.g,dye.b)))*glow+.49*glint);
 body*=1.-smoothstep(.69,.99,edge)*.84;
 return float4(body,smoothstep(.0,.15,s)*(1.-smoothstep(.82,1.,s))*(1.-smoothstep(.83,1.,edge))*i.aux*timing.z);
}
