if (skinState.x == 2. || skinState.x >= 6.) {
 uint joint = v.joints.x;
 float tip = 0.;
 if(joint==14) tip=dot(pos,float3(-0.171859,0.025357,0.148271)) + (-1.152532);
 if(joint==15) tip=dot(pos,float3(-0.145907,0.108311,0.138364)) + (-1.177889);
 if(joint==16) tip=dot(pos,float3(-0.151903,-0.108585,0.131528)) + (-1.162704);
 if(joint==17) tip=dot(pos,float3(-0.178942,-0.030143,0.138707)) + (-1.288232);
 if(joint==18) tip=dot(pos,float3(-0.151518,0.142105,0.094924)) + (-0.893838);
 if(joint==19) tip=dot(pos,float3(-0.176574,0.073994,0.124537)) + (-1.272373);
 if(joint==20) tip=dot(pos,float3(-0.192999,-0.102687,0.066091)) + (-0.545581);
 if(joint==33) tip=dot(pos,float3(-0.171779,0.140149,0.054929)) + (-0.435295);
 if(joint==22) tip=dot(pos,float3(0.031968,0.000075,-0.000139)) + (-1.965246);
 if(joint==24) tip=dot(pos,float3(0.063241,-0.000268,-0.000051)) + (-3.934715);
 if(joint==26) tip=dot(pos,float3(0.063238,-0.000324,-0.000061)) + (-3.763429);
 if(joint==28) tip=dot(pos,float3(0.063241,-0.000268,-0.000051)) + (-5.724453);
 if(joint==30) tip=dot(pos,float3(0.063241,-0.000268,-0.000051)) + (-4.622472);
 // Four outer shards leave independently. The long center crystal retains its
 // gunFire track. Transform in bind space before the animated joint is applied.
 if (skinState.x >= 6. && (joint==24 || joint==30 || joint==28 || joint==26)) {
  float age;
  #ifdef FOLDER_SHOT_CLOCKS
   age=joint==24?skinShots.x:joint==30?skinShots.y:joint==28?skinShots.z:skinShots.w;
  #else
   age=joint==24?skinTimes.z:-1.;
  #endif
  if(age>=0. && age<.68 && skinState.y<0.){
   float3 pivot=joint==24?float3(63.95,2.77,7.06):
                joint==30?float3(74.83,2.85,8.77):
                joint==28?float3(92.24,-.92,11.):float3(61.25,.25,13.35);
   float3 radial=normalize(float3(0.,pivot.y+.22,pivot.z-8.94));
   float launch=smoothstep(0.,.042,age);
   float spent=smoothstep(.008,.042,age);
   float grow=smoothstep(.35,.466,age);
   float settle=1.-smoothstep(.46,.68,age);
   float kick=sin(3.141593*saturate((age-.35)/.16));
   float size=1.-spent+grow;
   float3 d=pos-pivot;
   d.x*=1.+.7*launch*(1.-spent);
   pos=pivot+d*size;
   pos.x+=launch*(1.-spent)*32.+grow*settle*2.3;
   pos+=radial*(.6*launch*(1.-spent)+grow*settle*1.42+.42*kick);
   if(size<.001)pos=pivot;
  }
 }
 v.tangent.w=saturate(tip);
}
if(skinState.x==5.) pos.z-=.14;