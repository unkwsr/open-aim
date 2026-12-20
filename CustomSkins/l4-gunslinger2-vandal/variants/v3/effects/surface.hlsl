#define SKIN_OVERRIDE
float glWindow(float t,float a,float b,float ramp) {
    return smoothstep(a,a+ramp,t)*(1-smoothstep(b-ramp,b,t));
}
bool skinOverride(Pixel i,out float4 result) {
    result=0;
    float e=skinTimes.x,r=skinTimes.y,q=skinState.y;
    float flash=max(max(glWindow(e,.38,.93,.15),glWindow(q,3.35,3.97,.14)),
                    max(glWindow(r,1.25,1.57,.10),glWindow(r,1.8,2.22,.11)));
    float spark=glWindow(q,1.53,1.98,.13);
    float3 accent=float3(1.00000,0.27350,0.00000);
    if(skinState.x>5.5) {
        float2 uv=i.uv;
        if(uv.y>26. && uv.y<38.) {
            float v=round(uv.y/4);
            float power=glWindow(q,1.48+(v-7)*.065,1.93+(v-7)*.045,.12);
            float arc=saturate(1-abs(length(float2(uv.x,uv.y-4*v))-1)*25);
            result=float4(accent,power*.99*arc);
        } else if(uv.y>38.) {
            float hit=max(spark,max(flash,glWindow(q,2.65,3.1,.14)));
            float lit=(uv.y<40.5?.75:.060)+hit*(uv.y<40.5?.25:.52);
            result=float4(accent+float3(0.00000,0.11624,0.16000)*hit,lit*pow(saturate(1.-4.*abs(uv.y-round(uv.y))),uv.y<40.5?.34:1.65));
        } else if(uv.y<2.) {
            float t=max(max(glWindow(e,.34,1.1,.25)*(e-.34),glWindow(q,3.29,4.14,.28)*(q-3.29)),
                        max(glWindow(r,1.2,1.66,.19)*(r-1.2),glWindow(r,1.78,2.32,.21)*(r-1.78)));
            float a=flash*(.25+.75*saturate(1-abs(uv.x-1.8*t)*1.42));
            a*=smoothstep(0.,.16,min(uv.x,1-uv.x));
            a*=pow(saturate(1.-4.*abs(uv.y-round(uv.y))),uv.y>.5?1.85:.23);
            result=float4(accent,a*(uv.y>.5?.66:1.));
        } else {
            bool spare=uv.y>14;
            float layer=round(uv.y/4);
            float2 v=float2(uv.x,uv.y-4*layer);
            float t=spare?r:q;
            float a=spare?glWindow(r,.57,1.16,.16):max(glWindow(q,.86,1.38,.16),max(glWindow(q,2.01,2.36,.12),glWindow(q,2.7,3.24,.13)));
            float phase=atan2(v.y,v.x)*.159155-t*1.95;
            float tail=frac(phase+.07*layer);
            a*=smoothstep(spare?.23:.06,.78,tail)*(1-smoothstep(.92,1.,tail));
            a*=saturate(1-abs(length(v)-1)*22.);
            float band=layer-(spare?3:0);
            result=float4(accent,a*(band==2?.25:(band==1?.98:.77)));
        }
        // Brighter core, with hue preserved on the softer outer edges.
        float core = smoothstep(.35,.95,result.a);
        result.rgb = lerp(result.rgb,float3(1.,1.,1.),.16*core);
        clip(result.a-.005);
        return true;
    }
    if(abs(skinState.x-3)<.1 && max(spark,flash)>.002) {
        result=float4(lerp(float3(0.67000,0.18325,0.00000),float3(1.00000,0.56410,0.40000),max(spark,flash)),1);
        return true;
    }
    return false;
}
float4 skinShade(Pixel i,float4 base) {return base;}

