cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InV {float3 p:POSITION; float3 eventData:NORMAL; float2 uv:TEXCOORD0;};
struct OutV {float4 p:SV_POSITION; float2 uv:TEXCOORD0; float3 cue:TEXCOORD1;};
OutV vs_main(InV i){
    OutV o;
    float age=timing.x-i.eventData.x;
    float4 p=mul(modelView,float4(i.p,1));
    float seed=i.eventData.z-1.;
    if(seed<-2.) {
        float a=seed+6.;
        float2 normal=float2(cos(a),sin(a));
        if(determinant((float3x3)modelView)<0.) normal.x=-normal.x;
        p.xy+=normal*i.uv.y*.062;
    }else if(seed>=0.) {
        float a=seed*35.4;
        float2 dir=float2(cos(a),sin(a));
        float t=clamp(age,0.,.34);
        float speed=.22+frac(seed*34.8)*.72;
        float2 vel=dir*speed-float2(0,2.7*t);
        p.xy+=dir*speed*t-float2(0,1.35*t*t);
        float2 forward=normalize(vel+float2(.001,.001));
        p.xy+=(i.uv.x-.5)*(.012+.048*length(vel))*forward+
              (i.uv.y-.5)*float2(-forward.y,forward.x)*.004;
    }
    o.p=mul(projection,p);
    o.uv=i.uv;
    o.cue=float3(age,i.eventData.y,seed);
    return o;
}
float4 ps_main(OutV i):SV_TARGET {
    float t=i.cue.x, s=i.cue.z;
    clip(t);
    float3 rgb=pow(max(.00001,tint.rgb),.455);
    float2 uv=i.uv;
    if(s<-2.){
        float fade=saturate(1.-t/.204);
        float d=abs(uv.y);
        float wobble=.105*sin(uv.x*18.+.4)+.04*sin(uv.x*65.);
        float core=exp(-19.*abs(uv.y-wobble));
        float mist=exp(-4.3*d)*(1.-d);
        float3 energy=lerp(rgb,1.,.34);
        return float4((rgb*.66*mist+energy*.82*core)*fade*i.cue.y*timing.z,1.);
    }
    if(s>=0.){
        float shape=saturate(1.-abs(uv.y*2.-1.))*smoothstep(0.,.38,uv.x)*(1.-smoothstep(.72,1.,uv.x));
        return float4((rgb+.51)*shape*pow(saturate(1.-t/(.12+.19*s)),1.6)*i.cue.y,1.);
    }
    float u=uv.x, v=uv.y;
    float fade=saturate(1.-t/.214);
    float lead=exp(-19.*t);
    float noise=sin(u*43.7)+.4*sin(u*133.+2.)+.125*sin(369.*u);
    float a=abs(v-.89-.027*noise);
    float filament=exp(-a*62.)+.28*exp(-a*17.);
    float secondary=exp(-abs(v-.68-.054*noise-.04*cos(73.*u))*66.);
    float body=smoothstep(.02,.85,v)*(1.-smoothstep(.88,1.,v));
    float3 col=rgb*(1.12*body*lead+.62*filament*fade+.4*secondary*lead);
    col+=float3(1.,.96,.81)*(.94*filament*fade+.36*body*lead*lead);
    return float4(col*fade*i.cue.y*timing.z,1.);
}
