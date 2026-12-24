#define IMPACT 1
cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InV {float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV {float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 channel:TEXCOORD1;};
OutV vs_main(InV i) {
    OutV o;
    float3 pos=i.p;
    float4 center=mul(modelView,float4(0.,0.,pos.z,1.));
    float side=dot(-center.xyz,mul((float3x3)modelView,float3(0.,1.,0.)))>=0.?1.:-1.;
    pos.y*=side;
    o.p=mul(projection,mul(modelView,float4(pos,1.)));
    o.uv=i.uv;
    o.channel=i.n;
    return o;
}
float rand1(float x){return frac(sin(x*34.17+2.036)*4354.55);}
float bolt(float x,float k){
    float j=floor(x);
    return lerp(rand1(k+j),rand1(k+j+1.),frac(x))-.5;
}
float4 ps_main(OutV i):SV_TARGET {
    float u=i.uv.x, w=i.uv.y, t=timing.x;
    float3 rgb=pow(max(.00001,tint.rgb),.455);
    float3 whiteHot=lerp(rgb,1.,.5);
    float envelope=1.;
#if REVEAL
    envelope=smoothstep(.03,.22,t)*(1.-smoothstep(1.05,1.61,t));
#elif IGNITE
    envelope=smoothstep(.0,.11,t)*(1.-smoothstep(.41,.89,t));
#elif IMPACT
    envelope=smoothstep(.0,.06,t)*(1.-smoothstep(.1,.45,t));
#endif
    float strength=envelope*timing.z;
    float d=abs(w-.5);
    float vignette=smoothstep(0.,.042,u)*(1.-smoothstep(.964,1.,u));
    float3 col=0.;
    if(i.channel.x<1.5){
        float pulse=pow(saturate(1.-abs(u-frac(.87*t+.15))*4.),3.);
        float bloom=.86*exp(-14.*d)+.14*exp(-6.*d);
        float filament=exp(-92.*d);
        float core=i.channel.x<.5?1.:.55;
#if STEADY
        col=(rgb*bloom*(.31+.095*pulse)+whiteHot*.115*filament)*core;
#else
        col=(rgb*bloom*(.26+.44*pulse)+whiteHot*(.36+pulse)*filament)*core;
#if REVEAL
        if(i.channel.x>.5){
            float dist=u-saturate((t-.53)*1.12);
            float sweep=exp(-98.*dist*dist)*smoothstep(.42,.64,t);
            col+=sweep*(1.15*whiteHot*exp(-16.*d)+rgb*1.04*exp(-6.3*d));
        }
#endif
#endif
    }else{
        float k=floor(t*16.);
        float n=bolt(11.*u,k*53.)+.41*bolt(34.*u,k*41.)+.12*bolt(137.*u,k*78.);
        float jag=.19*n+.092*sin(12.1*u+4.*t);
        float delta=abs(w-.5-jag);
        float arc=exp(-delta*157.)+.32*exp(-delta*32.);
        float branch=exp(-abs(w-.5-jag*.74-.073*sin(21.*u+k))*177.);
        float flash=pow(saturate(1.-abs(u-frac(1.21*t+.1))*2.2),2.);
        float flicker=.67+.33*rand1(k);
#if STEADY
        col=arc*whiteHot*.63*flash*flicker;
#else
        col=whiteHot*arc*flicker*(.64+.57*flash)+rgb*(.47*branch*flash+.57*exp(-delta*11.)*flash);
#endif
    }
    return float4(col*strength*vignette,1.);
}
