
if(skinState.x>0.5){
 float now=viewTime.x, ins=max(0.,skinState.y), swing=max(0.,skinTimes.z), eq=max(0.,skinTimes.x);
 float k=sin(14.*swing)*exp(-4.*swing);
 float show=sin(3.1*ins)*sin(1.52*ins)+.5*sin(6.1*ins);
 if(v.joints.x==6){
  float angle=now*1.66+1.5*show+6.283185*(smoothstep(.05,.72,swing)+smoothstep(.06,1.09,eq));
  float sn=sin(angle),cs=cos(angle);
  float2x2 turn=float2x2(cs,-sn,sn,cs);
  float2 center=float2(.9316,0.);
  pos.xy=mul(turn,pos.xy-center)+center;
  v.n.xy=mul(turn,v.n.xy);v.tangent.xy=mul(turn,v.tangent.xy);
 }
 if(v.joints.x==3||v.joints.x==5){
  float shake=sin(23.*eq)*exp(-2.*eq);
  float dx=.84*k+.42*shake+.48*show+.12*sin(3.8*now);
  pos.x+=dx-.16;
  pos.z+=.36+abs(dx)*.54+.37*abs(k)+.12*sin(4.1*now);
 }
}
