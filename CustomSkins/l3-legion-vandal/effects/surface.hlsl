#define SKIN_OVERRIDE
static const float3 dusk=float3(0.075,0.025,0.19), ember=float3(0.76,0.105,0.405), flame=float3(1,0.56,0.11), sun=float3(1,0.938,0.685);
float gleam(float t,float peak,float spread) {
 float v=(t-peak)/spread;
 return exp2(-v*v*2.3);
}
float crestPower(){
 float q=skinState.y,r=skinTimes.y;
 return max(gleam(q,2.94,.21),max(gleam(r,1.68,.25),gleam(skinTimes.x,.68,.22)));
}
float edgePower(){
 return max(gleam(skinTimes.x,.64,.35),max(gleam(skinTimes.y,.49,.51),gleam(skinState.y,1.05,1.12)));
}
float blastAge(){
 return skinTimes.z<0.?0.:saturate(1.-skinTimes.z/.104);
}
bool skinOverride(Pixel i,out float4 result){
 result=0;
 float t=viewTime.x;
 float crest=crestPower(),sweep=edgePower(),shot=blastAge();
 if(skinState.x<1.5){
  float a=.55+.09*sin(3.1*t+i.localPos.x*.28)+max(crest,shot)*.56;
  result=float4(lerp(flame,sun,saturate(a)),1.);
  return true;
 }
 if(skinState.x<3.5)return false;
 float tag=round(i.uv.y*.25);
 float2 v=i.uv-float2(0.,4.*tag);
 float dist=length(v),alpha=0.;
 float3 col=sun;
 if(tag>20.5){
  float2 l=float2(abs(v.x)-.383,v.y-.005);
  float2 a=float2(l.x*.82-.57*l.y*.33,l.x*.57+.82*l.y*.33);
  float beam=exp2(-42.*abs(a.x)-10.*abs(a.y-.04));
  float gleam1=exp2(-225.*dot(a,a));
  float lamp=exp2(-540.*a.y*a.y-88.*a.x*a.x);
  float3 tint=lerp(float3(1,0.255,0.06),flame,saturate(lamp+gleam1*.38));
  col=lerp(tint,sun,lamp*.84);
  alpha=saturate(.65*beam+.86*gleam1+lamp)*smoothstep(.74,.98,skinTimes.w);
  result=float4(col,alpha);return true;
 }
 if(tag>19.5){
  float2 p=v*1.27;
  float gap=smoothstep(-.937,-.70,p.y);
  float r=length(p)-1.;
  float d=abs(r);
  float spur=abs(p.y)+abs(abs(p.x)-1.035)*(.26+.72*step(abs(p.x),1.035));
  float arc=1.-smoothstep(.021,.056,d/max(.18,gap));
  float tip=1.-smoothstep(.035,.071,spur);
  float hot=max(1.-smoothstep(.005,.024,abs(r+.018)),1.-smoothstep(.006,.025,spur));
  float3 band=lerp(float3(0.86,0.145,0.038),flame,1.-smoothstep(-.02,.032,r));
  float glow=exp2(-d*20.)*.64+exp2(-spur*19.)*.65;
  col=lerp(lerp(float3(0.86,0.145,0.038),band,max(arc,tip)),float3(1,0.94,0.48),hot);
  alpha=max(max(arc,tip),glow)*smoothstep(-.90,-.72,p.y)*smoothstep(.65,.94,skinTimes.w);
  result=float4(col,saturate(alpha));return true;
 }
 if(tag<1.5){
  float falloff=saturate(1.-abs(v.y)*1.19);
  alpha=falloff*falloff*(.44+.32*sweep+.18*shot);
  col=lerp(ember,flame,falloff);
 }else if(tag<3.5){
  float a=max(gleam(skinTimes.x,.83,.13),max(gleam(skinTimes.y,2.21,.19),gleam(skinState.y,3.74,.2)));
  alpha=(tag<2.5?.48*pow(saturate(1.-dist),2.):saturate(1.-dist))*(.13+a);
 }else if(tag<6.5){
  float z=saturate(1.-dist);
  alpha=shot*(tag<4.5?z*z*1.48:(tag<5.5?z:.76*z));
  col=lerp(lerp(dusk,ember,.86),sun,z*z*(tag<4.5?.27:1.));
 }else if(tag<9.5){
  float radius=saturate(1.-dist);
  float a=crest*sqrt(radius);
  col=lerp(flame,sun,radius);
  alpha=tag<7.5?.32*a*radius:a;
 }else{
  float seed=tag-10.;
  float age=frac(t*(1.26+seed*.087)+seed*.437+seed*seed*.3127);
  alpha=(.46+.94*sweep)*sin(age*3.14159)*saturate(1.-abs(v.x));
  col=lerp(sun,flame,age*.33);
 }
 clip(alpha-.006);
 result=float4(col,saturate(alpha));return true;
}
float4 skinShade(Pixel i,float4 base){
 float3 p=i.localPos;
 float t=viewTime.x,crest=crestPower(),sweep=edgePower(),shot=blastAge();
 if(skinState.x>2.5 && skinState.x<3.5){
  // The blade is lit along its lower bevel and chisel tip.
  float x=p.x;
  float rim=min(p.z+6.02-.078*(x-60.),(p.z+3.08-1.56*(x-98.))*.54);
  float flow=.48+.24*sin(x*.36-t*2.8+p.z*.65)+.19*sin(x*.55+t*2.6-p.z*.67)+.09*sin(x*1.56+p.z*1.5-t*1.3);
  float glow=saturate(.35+.93*flow+.4*sweep+.36*shot);
  float3 plasma=lerp(dusk,ember,saturate(.04+.17*flow+exp2(-max(0.,rim)*.65)*glow+.24*gleam(x,65.+rim*.74,5.)));
  plasma=lerp(plasma,flame,saturate(exp2(-max(0.,rim)*1.54)*1.48+gleam(x,98.,3.)*.21));
  plasma=lerp(plasma,sun,.7*gleam(rim,.09,.24));
  float mask=smoothstep(56.,62.,x)*(1.-smoothstep(4.7,6.,p.z));
  base.rgb=lerp(base.rgb,plasma+base.rgb*.18,mask);
 }else if(abs(skinState.x-2.)<.1){
  float2 face=p.xz+float2(p.x< -48.?91.505:0.,p.x< -48.?13.819:0.);
  float d=length((face-float2(24.5,-5.7))*float2(.8,1.));
  float shine=crest*exp2(-.13*d*d)*smoothstep(1.8,2.9,abs(p.y));
  float plate=smoothstep(.28,.76,max(base.r,max(base.g,base.b)));
  float top=gleam(p.z,13.1,2.2)*gleam(p.x,6.,12.);
  float glint=max(gleam(skinTimes.x,.83,.12),gleam(skinTimes.y,2.15,.2));
  base.rgb+=sun*(shine*.35+plate*(.195+top*glint*.85));
  base.rgb+=ember*shot*.35*smoothstep(29.,76.,p.x);
 }
 return base;
}
