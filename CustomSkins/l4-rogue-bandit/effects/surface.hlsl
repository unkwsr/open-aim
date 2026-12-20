static const float3 neon=float3(1.0,0.022,0.043), heat=float3(1.0,0.028,0.055);
float serialStroke(float2 p,float2 a,float2 b){
 float2 d=b-a;
 return length(p-a-d*saturate(dot(p-a,d)/dot(d,d)));
}
float serialInk(float2 p){
 int index=clamp((int)floor(p.x),0,5);
 float2 q=float2(frac(p.x),p.y);
 float aa=clamp(.46*length(fwidth(p)),.026,.15);
 float d=2.;
 if(index==1){
  d=min(serialStroke(q,float2(.16,.03),float2(.16,.97)),
    min(serialStroke(q,float2(.16,.55),float2(.83,.03)),serialStroke(q,float2(.37,.41),float2(.84,.97))));
 }else if(index==2){
  d=length(q-float2(.5,.91))*.66;
 }else{
  uint flags=index==0?91:(index==3?125:(index==4?79:127));
  d=min(serialStroke(q,float2(.16,.05),float2(.84,.05)),min(serialStroke(q,float2(.16,.5),float2(.84,.5)),serialStroke(q,float2(.16,.95),float2(.84,.95))));
  if(flags&2)d=min(d,serialStroke(q,float2(.84,.05),float2(.84,.5)));
  if(flags&4)d=min(d,serialStroke(q,float2(.84,.5),float2(.84,.95)));
  if(flags&16)d=min(d,serialStroke(q,float2(.16,.5),float2(.16,.95)));
  if(flags&32)d=min(d,serialStroke(q,float2(.16,.05),float2(.16,.5)));
 }
 return (1.-smoothstep(.068-aa,.068+aa,d))*step(0.,p.x)*step(p.x,6.);
}
float4 skinShade(Pixel i,float4 base){
 float3 p=i.localPos, v=normalize(-i.p),n=normalize(i.n);
 float rim=pow(1.-saturate(abs(dot(n,v))),3.);
 float key=pow(saturate(dot(n,normalize(v+float3(-.4,.78,.27)))),22.);
 float3 c=base.rgb*1.17+.027+(key*.17+rim*.084);
 float intensity=skinAction.w;
 if(skinState.x<1.5){
  float3 orm=ormMap.Sample(materialSampler,i.uv).rgb;
  float3 N=normalize(lerp(n,sample_normal(i),.68));
  float3 R=reflect(-v,N);
  float ao=iridescenceMask.Sample(materialSampler,i.uv).r;
  float upper=smoothstep(.85,4.,p.z);
  float machined=lerp(.26,1.,upper)*(.48+.52*orm.b)*(.58+.42*ao);
  float3 face=abs(normalize(i.localNrm));
  float bevel=smoothstep(.04,.24,1.-max(face.x,max(face.y,face.z)));
  float facing=saturate(dot(N,v));
  float strip=exp2(-abs(R.y+.36*R.x-.5)*(15.-8.*orm.g));
  float sky=smoothstep(-.34,.82,R.y);
  float band=exp2(-abs(R.x+.14*R.y+.54)*13.);
  float polish=pow(1.-facing,3.);
  float3 steel=float3(.94,.96,1.);
  float3 paint=base.rgb*1.12+.019;
  c=paint+machined*(steel*(.114*sky+.07*polish+.145*band)+
       float3(1.,.97,.93)*(.33*strip+.135*key)+.032);
  c+=bevel*machined*(.046+.124*sky+.068*polish);
  c+=float3(.75,.82,1.)*.038*rim;
  c*=.76+.24*ao;
  float rear=1.-smoothstep(-6.4,-3.4,p.x);
  c=lerp(c,paint*.9+(c-paint)*.45,rear);
  c+=.052*upper*exp(-abs(p.z-7.64)*4.)*smoothstep(-3.,0.,p.x);
  float mask=iridescenceMask.Sample(materialSampler,i.uv).g;
  float halo=iridescenceMask.SampleLevel(materialSampler,i.uv,4).g;
  // The two recessed indicators sit on the slide and rear plate.
  float2 tail=float2(p.y,p.z-5.15);
  float back=1.-smoothstep(-6.20,-5.91,p.x);
  float rearBar=(1.-smoothstep(.34,.47,abs(tail.x)))*(1.-smoothstep(.065,.145,abs(tail.y)))*back;
  float rearAura=exp2(-dot(tail*float2(1.48,2.25),tail*float2(1.48,2.25)))*back;
  float2 sidePos=float2(p.x-6.38,p.z-5.02);
  float sideWall=smoothstep(1.3,1.61,abs(p.y))*(1.-smoothstep(1.94,2.32,abs(p.y)));
  float sideBar=(1.-smoothstep(.73,.83,abs(sidePos.x)))*(1.-smoothstep(.06,.15,abs(sidePos.y)))*sideWall;
  float sideAura=exp2(-dot(sidePos*float2(.85,2.35),sidePos*float2(.85,2.35)))*sideWall;
  float3 post=(p-float3(28.43,0.,9.11))*float3(.94,1.9,1.16);
  float sightGlow=exp2(-dot(post,post));
  float bar=max(rearBar,sideBar);
  float led=max(mask,bar);
  float bloom=rearAura*.39+sideAura*.59+sightGlow*.34+halo*2.8;
  c=lerp(c,.055+.18*neon,led*.82);
  c+=neon*(led*1.04+bloom)+(.242+.035*neon)*led;
  c+=heat*intensity*smoothstep(18.,35.,p.x)*.53;
 }else if(skinState.x<2.5){
  c=base.rgb*.31+.042;
  if(p.x< -6.) {
   float2 mark=float2((p.y+.275)/.915,(p.z-5.905)/.145);
   float label=(1.-smoothstep(.50,.82,abs(mark.y)))*(1.-smoothstep(.70,.98,abs(mark.x)));
   c+=.54*label*(.79+.21*cos(38.*mark.x));
  }
  if(p.x>1. && p.x<8.){
   float2 uv=float2((7.08-p.x)/5.08,(6.57-p.z)/1.19);
   c+=.7*serialInk(float2(uv.x*6.22-.11,uv.y*1.2-.1));
  }
  if(p.x<0. && p.x> -6.){
   float2 u=float2((p.x+4.04)/1.025,(p.z-5.84)/.8);
   float wing=1.-smoothstep(.08,.18,abs(u.x+.37-.49*u.y));
   float fin=smoothstep(-.1,.03,u.x+.49*u.y)*(1.-smoothstep(.88,1.,u.x))*
     smoothstep(.01,.13,u.y-.53*u.x+.12);
   c+=.68*max(wing,fin);
  }
 }else{
  c=.068+base.rgb*.29+rim*.21+key*.55;
  c+=neon*.76*exp(-abs(p.y)*3.7-abs(p.z-9.8)*4.5);
 }
 return float4(c,base.a);
}
