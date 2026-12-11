let shared;
async function load(){
 if(!shared)shared=Promise.all([fetch('/aim-viewmodel/native-held-rifles.json').then(r=>{if(!r.ok)throw Error('Native rifle pose manifest unavailable');return r.json();}),fetch('/aim-viewmodel/native-held-rifles.bin').then(r=>{if(!r.ok)throw Error('Native rifle pose data unavailable');return r.arrayBuffer();})]);
 return shared;
}
export async function applyNativeRifleHold(stem,pack){
 if(pack.manifest.vandalMotion)return pack;
 const family=stem==='viewmodel'?'vandal':stem==='phantom'?'phantom':null;if(!family)return pack;
 // Skins with their own authored idle grip (Rogue Vandal Lv3, Recon's vertical foregrip) keep it.
 const own=pack.manifest.anims?.armsIdle?.source;if(own&&own!==(family==='vandal'?'FP_Core_AK_S0_IdlePose':'FP_Core_Carbine_S0_IdlePose'))return pack;
 const [source,bytes]=await load(),clip=source.clips[family],names=pack.manifest.arms.skeleton.names;
 const bones=clip.bones.map(n=>names.indexOf(n));if(bones.some(i=>i<0))throw Error('Native rifle holding pose: incompatible arm skeleton');
 const [from,length]=source.offsets[family+'.anim'],at=(pack.blob.byteLength+3)&~3,blob=new Uint8Array(at+length);blob.set(new Uint8Array(pack.blob));blob.set(new Uint8Array(bytes,from,length),at);
 const manifest={...pack.manifest,anims:{...pack.manifest.anims,armsIdle:{...clip.spec,bones}},offsets:{...pack.manifest.offsets,'armsIdle.anim':[at,length]},nativeHeldPose:{family,source:clip.source,sha256:clip.sha256}};
 return {...pack,manifest,blob:blob.buffer};
}
