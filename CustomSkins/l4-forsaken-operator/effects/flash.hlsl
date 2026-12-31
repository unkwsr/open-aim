// Fallen_MuzzleFlash_1P: blade shaped spikes to both sides and down, a dark hearted star, a short glow. Units are pixels at 1080p.
static const float3 FG=float3(1.000,0.600,0.200),FH=float3(1.000,0.950,0.780),FD=float3(0.850,0.320,0.060);
float4 blade(float2 p,float2 d,float len,float wid,float cell){ // image: r = blade, g = inner cut, b = far tail
 float2 q=float2(dot(p,float2(-d.y,d.x))/wid+.5,dot(p,d)/len+.02);
 if(q.x<=0.||q.x>=1.||q.y<=0.||q.y>=1.)return float4(0.,0.,0.,0.);
 float2 u=float2((q.x+cell)/3.,q.y); float m=image.SampleLevel(imageSampler,u,0).r; float3 c=auxiliary.SampleLevel(imageSampler,u,0).rgb;
 float l=dot(c,float3(.3,.6,.1)); return float4(lerp(FD,lerp(FG,FH,smoothstep(0.55,0.95,l)),smoothstep(.05,.40,l)),smoothstep(0.12,0.45,m)*(1.-0.0*smoothstep(.45,1.,q.y)));
}
// the sheet is drawn on top of the gun, so cut out the silhouette that would cover it: barrel wedge, then receiver and scope
float gunMask(float2 p){
 float along=dot(p,float2(.944,-.33)),off=abs(dot(p,float2(.33,.944))),w=8.+.30*along;
 float barrel=along>-2.?1.-smoothstep(w,w+3.,off):0.; return max(barrel,smoothstep(74.,82.,p.x)*(1.-smoothstep(462.,470.,p.x)));
}
void over(inout float3 e,inout float a,float4 s,float k){float w=saturate(s.a*k);e=e*(1.-w)+s.rgb*w;a=a+(1.-a)*w;}
float4 skinFlash(float2 p){
 float age=params.x,seed=params.z,pick=params.w; if(params.y>.5)return float4(0.,0.,0.,0.);
 float grow=lerp(1.,1.28,smoothstep(0.,.3,age)),thin=lerp(1.,.42,smoothstep(.12,1.,age)),fade=1.-smoothstep(.55,1.,age);
 float3 e=0.;float a=0.; float r=length(p),see=1.-gunMask(p);
 float g=saturate(1.-r/230.); g*=g*(1.-smoothstep(0.,.45,age))*.85; e=FG*g*.85; a=g*.55;
 over(e,a,blade(p,float2(-.998,-.06),.42*510.*grow*lerp(1.,.50,age),150.*thin,fmod(pick,3.)),fade*1.6*see);
 over(e,a,blade(p,float2(.998,.03),.42*545.*grow*lerp(1.,.5,age),110.*thin,fmod(pick+1.,3.)),fade*1.4*see*(1.-smoothstep(.18,.38,age)));
 over(e,a,blade(p,float2(.08,-.997),150.*grow,84.*thin,fmod(pick+2.,3.)),fade*1.2*see);
 float s,c;sincos(seed*3.14159,s,c); float2 st=float2(c*p.x-s*p.y,s*p.x+c*p.y)/(290.*lerp(1.,.55,age))+.5;
 if(all(st>0.)&&all(st<1.)){float m=diode23.SampleLevel(imageSampler,st,0).r,l=dot(crest23.SampleLevel(imageSampler,st,0).rgb,float3(.3,.6,.1)); over(e,a,float4(lerp(FD,lerp(FG,FH,smoothstep(0.55-.1,0.95-.05,l)),smoothstep(.05,.4,l)),smoothstep(0.12,0.45+.05,m)),fade*1.5*see);}
 return float4(e*1.15,saturate(a));
}
