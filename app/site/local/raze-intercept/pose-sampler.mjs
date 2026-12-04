import {razeHitPoses} from './hit-poses.mjs';
import {razeLocalPose,razeSkeleton} from './anim.mjs';
import {anchors} from './hit-anchors.mjs';
// Layered animation state (actor.razeAnim): the hitboxes hang from the same skeleton the body is drawn with.
const LT=new Float32Array(88*3),LQ=new Float32Array(88*4),BONES=new Float32Array(117*12),LAST=new Float32Array(anchors.length*7);let lastState=null;
function live(state,out){
 if(state!==lastState){
  razeLocalPose(state,LT,LQ);razeSkeleton(LT,LQ,BONES);lastState=state;
  for(let i=0;i<anchors.length;i++){
   const a=anchors[i],b=a.bone*12,m=BONES,c=a.c,k=a.k,o=i*7,r=new Array(9);
   for(let y=0;y<3;y++){LAST[o+y]=m[b+y*4]*c[0]+m[b+y*4+1]*c[1]+m[b+y*4+2]*c[2]+m[b+y*4+3];for(let x=0;x<3;x++)r[y*3+x]=m[b+y*4]*k[x]+m[b+y*4+1]*k[3+x]+m[b+y*4+2]*k[6+x];}
   for(let x=0;x<3;x++){const l=1/(Math.hypot(r[x],r[3+x],r[6+x])||1);r[x]*=l;r[3+x]*=l;r[6+x]*=l;}
   const t=r[0]+r[4]+r[8];let qx,qy,qz,qw;
   if(t>0){const s=.5/Math.sqrt(t+1);qw=.25/s;qx=(r[7]-r[5])*s;qy=(r[2]-r[6])*s;qz=(r[3]-r[1])*s;}
   else if(r[0]>r[4]&&r[0]>r[8]){const s=2*Math.sqrt(1+r[0]-r[4]-r[8]);qw=(r[7]-r[5])/s;qx=.25*s;qy=(r[1]+r[3])/s;qz=(r[2]+r[6])/s;}
   else if(r[4]>r[8]){const s=2*Math.sqrt(1+r[4]-r[0]-r[8]);qw=(r[2]-r[6])/s;qx=(r[1]+r[3])/s;qy=.25*s;qz=(r[5]+r[7])/s;}
   else{const s=2*Math.sqrt(1+r[8]-r[0]-r[4]);qw=(r[3]-r[1])/s;qx=(r[2]+r[6])/s;qy=(r[5]+r[7])/s;qz=.25*s;}
   const l=1/(Math.hypot(qx,qy,qz,qw)||1);LAST[o+3]=qx*l;LAST[o+4]=qy*l;LAST[o+5]=qz*l;LAST[o+6]=qw*l;
  }
 }
 out.set(LAST);return true;
}
const cache=new Map();
export function sampleRazePose(actor,out){
 if(actor.razeAnim)return live(actor.razeAnim,out);
 const c=razeHitPoses[actor.razeMotion];if(!c)return false;
 let data=cache.get(actor.razeMotion);if(!data){const raw=atob(c.packed),bytes=Uint8Array.from(raw,x=>x.charCodeAt(0));data=new Float32Array(bytes.buffer);cache.set(actor.razeMotion,data);}
 const frames=c.frames,frame=c.duration?Math.min(frames-1,Math.max(0,(actor.razeTime||0)/c.duration*frames)):0;
 const a=Math.floor(frame),b=Math.min(frames-1,a+1),u=frame-a,N=out.length;
 for(let i=0;i<N;i+=7){for(let k=0;k<3;k++)out[i+k]=data[a*N+i+k]+(data[b*N+i+k]-data[a*N+i+k])*u;let dot=0;for(let k=3;k<7;k++)dot+=data[a*N+i+k]*data[b*N+i+k];const sign=dot<0?-1:1;let len=0;for(let k=3;k<7;k++){out[i+k]=data[a*N+i+k]+(sign*data[b*N+i+k]-data[a*N+i+k])*u;len+=out[i+k]**2;}len=Math.sqrt(len)||1;for(let k=3;k<7;k++)out[i+k]/=len;}
 return true;
}
