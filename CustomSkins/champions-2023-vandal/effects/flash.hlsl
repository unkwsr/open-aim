float bell23(float2 p) { return exp(-dot(p,p)); }

// Local units are 1080p pixels. Keep the dotted spine visible after
// the gold petals collapse, with a soft violet fringe on either side.
float4 skinFlash(float2 q) {
    float t=params.x, ads=params.y, seed=params.z;
    float span=lerp(150.,312.,ads)*(1.+.07*seed)*(1.-.55*smoothstep(.08,.95,t));
    float width=lerp(8.4,19.,ads)*(1.-.62*smoothstep(.24,.95,t));
    float x=abs(q.x)/span, y=abs(q.y)/width;
    float2 st=clamp(float2(.5+q.y/(width*3.6),x),.005,.995);
    float violet=image.SampleLevel(imageSampler,float2((params.w+st.x)/3.,st.y),0).a;
    float spike=auxiliary.SampleLevel(imageSampler,float2(.5+q.y/(width*7.),st.y),0).a;
    float bar=1.-smoothstep(.74,1.08,y+x*.88);
    float strand=(.63*bar+.38*spike+.14*violet)*(1.-smoothstep(.8,1.,x))*(1.-smoothstep(1.,1.8,y));
    float2 cell=q/lerp(5.4,3.85,ads), uv=frac(cell+.5);
    float aa=1.-smoothstep(.35,.77,fwidth(cell.x));
    float dots=diode23.SampleLevel(imageSampler,uv,0).r;
    float3 rgb=rgb23.SampleLevel(imageSampler,uv,0).rgb;
    float3 grid=lerp(float3(.87,.87,.87),(.26+.74*dots)*(.78+.22*rgb),aa);
    float sn,cs;
    sincos(.33+.28*seed,sn,cs);
    float2 spin=float2(cs*q.x-sn*q.y,sn*q.x+cs*q.y);
    float radius=lerp(53.,117.,ads)*(1.-.46*smoothstep(.2,.84,t));
    float crest=crest23.SampleLevel(imageSampler,spin/(2.*radius)+.5,0).b
                *(1.-smoothstep(.83,1.,length(q)/radius));
    float core=bell23(q/lerp(float2(22.,21.),float2(69.,39.),ads));
    float gold=1.-smoothstep(.24,.80,t);
    float3 amber=ramp23.SampleLevel(imageSampler,float2(.56+.42*core,.5),0).rgb;
    float3 petals=lerp(amber,float3(1.,.90,.36),.70)*(lerp(1.4,.77,ads)*crest+core*1.38);
    float3 beam=float3(1.,.69,.85)*strand*saturate(1.-.62*x)
         +float3(.195,.03,.475)*violet*(1.-smoothstep(.28,.97,x))*(1.-smoothstep(.72,1.7,y));
    float3 light=(beam*(1.-smoothstep(.40,.98,t))+gold*petals)*grid*lerp(1.-smoothstep(8.,35.,q.x),1.,ads);
    light+=float3(1.,.82,.44)*core*.26*gold;
    float sx=lerp(93.,199.,ads)*(1.-t*.36);
    float glint=bell23(q/float2(sx,lerp(9.,16.,ads)));
    float halo=bell23(q/float2(.81*sx,lerp(23.,32.,ads)));
    float wings=bell23((abs(q)-float2(85.,45.))/float2(23.,29.));
    float mask=lerp(1.-smoothstep(4.,39.,q.x),smoothstep(42.,74.,abs(q.x)),ads);
    float3 spill=(float3(.47,.09,1.)*halo*.36+float3(.64,.24,1.)*glint*.32)*mask;
    spill+=lerp(float3(1.,.72,.19)*(.53*bell23(q/float2(36.,34.))+
          .18*bell23((q-float2(23.,0.))/float2(64.,44.))),float3(1.,.75,.24)*wings*.37,ads);
    float2 edge=abs(q)/lerp(float2(188.,80.),float2(342.,138.),ads);
    return float4(light+spill*(1.-smoothstep(.15,.97,t))*(1.-smoothstep(.76,1.,max(edge.x,edge.y))),0.);
}

