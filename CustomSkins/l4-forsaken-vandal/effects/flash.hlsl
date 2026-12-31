// AK_Fallen_mFlash_1P: short blades out of the muzzle, a dark hearted star, a quick glow; aiming spreads two thin blades behind the sight. Units are pixels at 1080p.
static const float3 FG=float3(1.000,0.600,0.200),FH=float3(1.000,0.950,0.780),FD=float3(0.850,0.320,0.060);
float4 blade(float2 p,float2 d,float len,float wid,float cell){ // image: r = blade; auxiliary: colour ramp
 float2 q=float2(dot(p,float2(-d.y,d.x))/wid+.5,dot(p,d)/len+.02);
 if(q.x<=0.||q.x>=1.||q.y<=0.||q.y>=1.)return float4(0.,0.,0.,0.);
 float2 u=float2((q.x+cell)/3.,q.y); float m=image.SampleLevel(imageSampler,u,0).r; float3 c=auxiliary.SampleLevel(imageSampler,u,0).rgb;
 float l=dot(c,float3(.3,.6,.1)); return float4(lerp(FD,lerp(FG,FH,smoothstep(0.55,0.95,l)),smoothstep(.05,.40,l)),smoothstep(0.12,0.45,m)*(1.-0.0*smoothstep(.45,1.,q.y)));
}
void over(inout float3 e,inout float a,float4 s,float k){float w=saturate(s.a*k);e=e*(1.-w)+s.rgb*w;a=a+(1.-a)*w;}
float4 skinFlash(float2 p){
 float age=params.x,ads=params.y>.5?1.:0.,seed=params.z,pick=params.w; float r=length(p);
 float grow=lerp(1.,1.22,smoothstep(0.,.3,age)),thin=lerp(1.,.40,smoothstep(.15,1.,age)),fade=1.-smoothstep(.55,1.,age); float3 e=0.;float a=0.;
 // the sheet is drawn over the gun: hide what the muzzle, or the sight while aiming, would cover
 float see=ads>.5?smoothstep(74.,98.,abs(p.x)):1.-smoothstep(-14.,6.,p.x+.35*p.y);
 float g=saturate(1.-r/lerp(120.,190.,ads)); g*=g*(1.-smoothstep(0.,.5,age))*.7; e=FG*g; a=g*.5;
 if(ads>.5){
  over(e,a,blade(p,float2(-1.,.0),235.*grow*lerp(1.,.6,age),58.*thin,fmod(pick,3.)),fade*1.4);
  over(e,a,blade(p,float2(1.,.0),235.*grow*lerp(1.,.6,age),58.*thin,fmod(pick+1.,3.)),fade*1.4);
  float ring=exp(-pow((r-128.*lerp(.9,1.15,age))/9.,2.))*smoothstep(.45,.95,abs(p.x)/max(r,1.)); over(e,a,float4(FG,ring*.5),fade);
 }else{
  over(e,a,blade(p,float2(-.997,-.07),190.*grow*lerp(1.,.6,age),74.*thin,fmod(pick,3.)),fade*1.6);
  over(e,a,blade(p,float2(-.80,.60),96.*grow,46.*thin,fmod(pick+1.,3.)),fade*1.2*(1.-smoothstep(.2,.5,age)));
  over(e,a,blade(p,float2(-.55,-.83),84.*grow,42.*thin,fmod(pick+2.,3.)),fade*1.1*(1.-smoothstep(.2,.5,age)));
 }
 float k=saturate(see); return float4(e*1.15*k,saturate(a)*k);
}
