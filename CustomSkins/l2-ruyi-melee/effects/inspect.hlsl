#define INSPECT 1
cbuffer Frame:register(b0) { float4x4 projection,modelView,normalView; float4 tint,timing; };
struct InputV {float3 p:POSITION; float3 eventData:NORMAL; float2 uv:TEXCOORD0;};
struct OutputV {float4 p:SV_POSITION; float2 uv:TEXCOORD0; float3 cue:TEXCOORD1;};
OutputV vs_main(InputV i){
    OutputV o;
    float clockTime=timing.x;
#ifdef INSPECT
    const float start=76./60.;
    const float period=313./60.;
    if(clockTime>=start+period) clockTime=start+fmod(clockTime-start,period);
#endif
    float age=clockTime-i.eventData.x;
    float4 p=mul(modelView,float4(i.p,1));
    float seed=i.eventData.z-1.;
    if(seed<=-2.) {
        float life=saturate(age/i.eventData.y);
        float size=abs(i.uv.x);
        float scale=seed==-4. ? .15+sqrt(life) : .6+.4*life;
        p.xy+=i.uv*.01*scale;
        o.p=mul(projection,p);
        o.uv=i.uv/size;
        o.cue=float3(age/i.eventData.y,1.,seed);
        return o;
    }
    if(seed>=0.) {
        float a=seed*42.;
        float2 radial=float2(cos(a),sin(a));
        float t=clamp(age,0.,.36);
        float2 velocity=radial*(.16+frac(seed*34.8)*.72);
        p.xy+=velocity*t-float2(0,.72*t*t);
        p.xy+=(i.uv.x-.5)*.045*radial+(i.uv.y-.5)*float2(-radial.y,radial.x)*.012;
    }
    o.p=mul(projection,p);
    o.uv=i.uv;
    o.cue=float3(age,i.eventData.y,seed);
    return o;
}
float4 ps_main(OutputV i):SV_TARGET {
    float t=i.cue.x, s=i.cue.z;
    clip(t);
    float3 rgb=pow(max(.00001,tint.rgb),.455);
    float3 hot=lerp(rgb,float3(1.,.98,.8),.6);
    float2 uv=i.uv;
    float gain=i.cue.y*timing.z;
    if(s<=-2.){
        float r=length(uv);
        float fade=pow(saturate(1.-t),2.);
        float halo=exp(-4.6*r)*(1.-saturate(r));
        float ring=exp(-44.*abs(r-.76))+.25*exp(-16.*abs(r-.75));
        float ray=exp(-45.*abs(uv.y))*pow(saturate(1.-abs(uv.x)),2.);
        float3 c=s==-4. ? rgb*(ring+.42*halo) : rgb*halo*1.6+hot*(ray+exp(-14.*r));
        return float4(c*fade*gain*(s==-3.?1.35:.85),1.);
    }
    if(s>=0.) {
        float2 pt=abs(uv*2.-1.);
        float sparkle=saturate(1.-pt.x-pt.y);
        return float4(hot*sparkle*pow(saturate(1.-t/(.19+.15*s)),1.45)*gain,1.);
    }
    float u=uv.x, v=uv.y;
    float fade=saturate(1.-t/.245);
    float coil=.018*sin(u*22.+t*7.)+.013*cos(39.*u);
    float edge=exp(-abs(v-.94-coil)*86.);
    float threads=exp(-abs(v-.77+coil*2.)*92.)+.64*exp(-abs(v-.58+coil)*112.);
    float veil=smoothstep(.04,.77,v)*(1.-smoothstep(.85,1.,v));
    float clouds=.5+.5*cos(30.*v+3.*sin(u*14.+4.*v)+t*18.);
    float3 col=hot*(edge*1.1+threads*.63)+rgb*veil*(.29+.58*clouds)*fade;
    return float4(col*fade*fade*gain,1.);
}
