// Two barbed branches pulse outwards from the dark flower at the muzzle.
float4 skinFlash(float2 q){
 float t=params.x, ads=params.y, rand=params.z;
 float side=lerp(-q.x,abs(q.x)-31.,ads);
 float d=side/(1.+.1*rand-.24*smoothstep(.52,1.,t));
 float y=q.y+side*(.023+.048*rand);
 float2 v=float2(.5-d/119.,.5-y/117.);
 float2 core=image.SampleLevel(imageSampler,v,0).rg;
 float ring=auxiliary.SampleLevel(imageSampler,v,0).r;
 float2 uv=float2(1.-d/204.,.5-y/177.);
 float a=crest23.SampleLevel(imageSampler,uv,0).r;
 float b=diode23.SampleLevel(imageSampler,float2(uv.x*1.12,1.-uv.y+.068),0).r;
 float thorn=max(a,b)*smoothstep(0.,17.,d)*(1.-smoothstep(165.,203.,d));
 float fog=exp2(-d*d/3690.-y*y/1360.);
 float heat=exp2(-d*d/410.-y*y/260.);
 thorn=max(thorn,diode23.SampleLevel(imageSampler,float2(uv.x,uv.y+.057),0).r*.88*smoothstep(25.,60.,d));
 float alpha=saturate(.58*fog+thorn*1.38+core.g*1.7);
 float fade=(1.-smoothstep(.34,1.,t))*lerp(smoothstep(-47.,-3.,d),smoothstep(32.,63.,abs(q.x)),ads);
 float3 light=float3(0.047,0.002,0.057)+float3(0.99,0.004,0.151)*(.13*fog+.03*thorn+.16*ring+.79*heat)+float3(1.0,0.32,0.49)*.34*heat;
 return float4(light*alpha,alpha)*fade;
}
